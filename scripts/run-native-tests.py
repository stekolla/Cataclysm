#!/usr/bin/env python3
"""Run the native Catch2 executable in isolated worker processes."""

import argparse
from collections import Counter
import fcntl
import json
import math
import os
from pathlib import Path
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import time


SUITES = ("unit", "data", "integration")


def read_int(path):
    try:
        return int(Path(path).read_text().strip())
    except (OSError, ValueError):
        return None


def automatic_jobs(suite):
    cpus = len(os.sched_getaffinity(0))
    try:
        quota, period = Path("/sys/fs/cgroup/cpu.max").read_text().split()
        if quota != "max":
            cpus = min(cpus, max(1, int(quota) // int(period)))
    except (OSError, ValueError):
        pass
    available = next(
        int(line.split()[1]) * 1024
        for line in Path("/proc/meminfo").read_text().splitlines()
        if line.startswith("MemAvailable:")
    )
    limit = read_int("/sys/fs/cgroup/memory.max")
    usage = read_int("/sys/fs/cgroup/memory.current")
    if limit is not None and usage is not None:
        available = min(available, limit - usage)
    # Integration cases can hold several GiB of world state.
    worker_budget = (5 if suite == "integration" else 1) * 1024**3
    return max(1, min(4, cpus, available // worker_budget))


def load_history(path):
    try:
        entries = json.loads(path.read_text())
        return {
            name: duration
            for name, duration in entries.items()
            if type(duration) in (int, float) and math.isfinite(duration) and duration >= 0
        }
    except (OSError, ValueError, AttributeError):
        return {}


def update_history(path, cases):
    with path.with_suffix(".lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        history = load_history(path)
        for case in cases:
            if case["result"] != "failed":
                name, seconds = case["name"], case["seconds"]
                history[name] = (history.get(name, seconds) + seconds) / 2
        with tempfile.NamedTemporaryFile(mode="w", dir=path.parent, delete=False) as output:
            json.dump(history, output, sort_keys=True)
        os.replace(output.name, path)


def partition(names, jobs, history):
    known = [history[name] for name in names if name in history]
    fallback = statistics.median(known) if known else 1.0
    estimates = {name: max(history.get(name, fallback), 0.001) for name in names}
    shards = [[] for _ in range(min(jobs, len(names)))]
    totals = [0.0] * len(shards)
    for name in sorted(names, key=lambda name: (-estimates[name], name)):
        worker = min(range(len(shards)), key=totals.__getitem__)
        shards[worker].append(name)
        totals[worker] += estimates[name]
    return shards


class Worker:
    def __init__(self, command, names, directory, repo):
        self.names = names
        self.directory = directory
        self.report = directory / "report.jsonl"
        self.log = directory / "console.log"
        self.timed_out = False
        self.duration = None
        self.log_offset = 0
        directory.mkdir()
        tmp = directory / "tmp"
        tmp.mkdir()
        for asset in ("data", "tests", "mods", "gfx", "sound", "lang"):
            if (repo / asset).exists():
                (directory / asset).symlink_to(repo / asset, target_is_directory=True)
        args = [*command, f"--user-dir={directory / 'user'}", f"--test-report={self.report}"]
        manifest = directory / "manifest"
        manifest.write_bytes(b"".join(name.encode() + b"\0" for name in names))
        args.append(f"--test-manifest={manifest}")
        self.started = time.monotonic()
        with self.log.open("wb") as log:
            self.process = subprocess.Popen(
                args,
                cwd=directory,
                env={**os.environ, "TMPDIR": str(tmp), "HOME": str(directory)},
                stdout=log,
                stderr=subprocess.STDOUT,
                start_new_session=True,
            )

    def kill(self, sig):
        try:
            os.killpg(self.process.pid, sig)
        except ProcessLookupError:
            pass

    def read_report(self):
        records = []
        error = None
        try:
            with self.report.open() as report:
                for line in report:
                    records.append(json.loads(line))
        except (OSError, ValueError) as exc:
            error = str(exc)
        cases = [record for record in records if "name" in record]
        if Counter(case["name"] for case in cases) != Counter(self.names):
            error = "executed cases differ from the manifest (missing, duplicate, or unexpected)"
        operations = [record for record in records if "operation" in record]
        memory = [record for record in records if "memory_event" in record]
        return cases, operations, memory, error

    def print_log(self):
        with self.log.open("rb") as log:
            log.seek(self.log_offset)
            shutil.copyfileobj(log, sys.stdout.buffer)
            self.log_offset = log.tell()
        sys.stdout.flush()

    def rss(self):
        try:
            for line in Path(f"/proc/{self.process.pid}/status").read_text().splitlines():
                if line.startswith("VmRSS:"):
                    return int(line.split()[1]) * 1024
        except OSError:
            pass
        return 0


def stop(workers):
    for worker in workers:
        worker.kill(signal.SIGTERM)
    deadline = time.monotonic() + 2
    for worker in workers:
        try:
            worker.process.wait(timeout=max(0, deadline - time.monotonic()))
        except subprocess.TimeoutExpired:
            pass
    for worker in workers:
        worker.kill(signal.SIGKILL)
        worker.process.wait()


def preserve(worker, directory):
    diagnostics = directory / worker.directory.name
    diagnostics.mkdir()
    for entry in worker.directory.iterdir():
        if entry.is_symlink():
            continue
        if entry.is_dir():
            shutil.copytree(entry, diagnostics / entry.name, symlinks=True)
        else:
            shutil.copy2(entry, diagnostics / entry.name)
    return diagnostics


def print_profile(results):
    totals = {}
    for worker in results:
        for operation in worker["operations"]:
            name = operation["operation"]
            counts = totals.setdefault(name, [0, 0.0, 0.0, 0.0])
            counts[0] += operation["calls"]
            counts[1] += operation["inclusive_seconds"]
            counts[2] += operation["exclusive_seconds"]
            counts[3] = max(counts[3], operation["maximum_seconds"])
    if not totals:
        return
    overall = totals["total"][1]
    print("\nAggregate worker performance (seconds)")
    print(f"{'Operation':22} {'Calls':>8} {'Inclusive':>10} {'Exclusive':>10} "
          f"{'Average':>10} {'Maximum':>10} {'Own %':>9}")
    for name, (calls, inclusive, exclusive, maximum) in totals.items():
        percent = 100 * exclusive / overall if overall else 0
        print(f"{name:22} {calls:8} {inclusive:10.4f} {exclusive:10.4f} "
              f"{inclusive / calls:10.4f} {maximum:10.4f} {percent:8.2f}%")
    print()


def run(args, cancelled):
    started = time.monotonic()
    repo = Path.cwd()
    output = repo / "out/test-runs"
    output.mkdir(parents=True, exist_ok=True)
    directory = Path(tempfile.mkdtemp(dir=output, prefix="run-"))
    workspace = tempfile.TemporaryDirectory(prefix="cataclysm-test-")
    with workspace:
        return run_workers(args, cancelled, repo, directory, workspace, started)


def run_workers(args, cancelled, repo, directory, workspace, started):
    history_path = directory.parent / "durations.json"
    jobs = automatic_jobs(args.suite) if args.jobs == "auto" else int(args.jobs)
    command = [str(Path(args.binary).resolve()), "--warn", "NoTests", "--rng-seed", str(args.seed)]
    if args.order:
        command += ["--order", args.order]
    command.append(f"--{args.suite}-tests")
    selection = [args.filter] if args.filter else []
    cpu_started = os.times()
    manifest = directory / "selection.json"
    discovery = subprocess.run([*command, *selection, f"--test-discovery={manifest}"], check=False)
    if cancelled():
        print(f"Interrupted. Run directory: {directory}", flush=True)
        return 130
    if discovery.returncode:
        print(f"Test discovery failed. Run directory: {directory}", flush=True)
        return 1
    names = json.loads(manifest.read_text())
    if not names or len(names) != len(set(names)):
        print(f"Invalid discovery results. Run directory: {directory}", flush=True)
        return 1
    shards = partition(names, jobs, load_history(history_path))
    if args.profile:
        command.append("--profile-tests")
    if args.profile_memory:
        command.append("--profile-memory")
    print(f"Running {len(names)} {args.suite} tests across {len(shards)} worker(s).", flush=True)
    workers = []
    peak_rss = 0
    peak_cgroup_memory = None
    interrupted = False
    worker_root = Path(workspace.name).resolve()
    try:
        for index, shard in enumerate(shards):
            if cancelled():
                raise KeyboardInterrupt
            workers.append(Worker(command, shard, worker_root / f"worker-{index}", repo))
        while any(worker.duration is None for worker in workers):
            if cancelled():
                raise KeyboardInterrupt
            now = time.monotonic()
            peak_rss = max(peak_rss, sum(worker.rss() for worker in workers))
            if args.profile:
                usage = read_int("/sys/fs/cgroup/memory.current")
                if usage is not None:
                    peak_cgroup_memory = max(peak_cgroup_memory or 0, usage)
            for worker in workers:
                if worker.duration is not None:
                    continue
                if worker.process.poll() is not None:
                    worker.duration = now - worker.started
                elif args.timeout and now - worker.started > args.timeout:
                    worker.timed_out = True
                    worker.kill(signal.SIGKILL)
            if len(workers) == 1:
                workers[0].print_log()
            time.sleep(0.1)
    except KeyboardInterrupt:
        interrupted = True
        stop(workers)
    except BaseException:
        stop(workers)
        for worker in workers:
            preserve(worker, directory)
        print(f"Run directory: {directory}", flush=True)
        raise

    results = []
    failed = interrupted
    for worker in workers:
        cases, operations, memory, error = worker.read_report()
        failures = [case["name"] for case in cases if case["result"] == "failed"]
        assertions = sum(case["assertions"] for case in cases)
        unsuccessful = bool(worker.process.returncode or worker.timed_out or error or failures)
        failed |= unsuccessful
        duration = worker.duration
        if duration is None:
            duration = time.monotonic() - worker.started
        print(
            f"{worker.directory.name}: {len(cases)}/{len(worker.names)} cases, "
            f"{len(cases) - len(failures)} without failure, {len(failures)} failed, "
            f"{assertions} assertions, {duration:.2f}s"
        )
        print_details = unsuccessful or len(workers) == 1
        if print_details:
            sys.stdout.flush()
            worker.print_log()
        if unsuccessful:
            for name in failures:
                print(f"Failed test: {name}")
            if error:
                print(error)
            if worker.timed_out:
                print("Worker timed out.")
            diagnostics = preserve(worker, directory)
            print(f"Worker exit status {worker.process.returncode}. Diagnostics: {diagnostics}")
        results.append(
            {
                "worker": worker.directory.name,
                "exit_code": worker.process.returncode,
                "timed_out": worker.timed_out,
                "error": error,
                "seconds": duration,
                "expected": worker.names,
                "cases": cases,
                "operations": operations,
                "memory_timeline": memory,
            }
        )
    cleanup_started = time.monotonic()
    workspace.cleanup()
    cleanup_seconds = time.monotonic() - cleanup_started
    elapsed = time.monotonic() - started
    if args.profile and len(workers) > 1:
        print_profile(results)
    cpu_end = os.times()
    child_cpu = (cpu_end.children_user - cpu_started.children_user
                 + cpu_end.children_system - cpu_started.children_system)
    cases = [case for worker in results for case in worker["cases"]]
    assertions = sum(case["assertions"] for case in cases)
    print(f"Total: {len(cases)}/{len(names)} cases, {assertions} assertions, {elapsed:.2f}s")
    if args.profile:
        print(f"Child CPU time: {child_cpu:.2f}s, sampled peak worker RSS: {peak_rss / 2**20:.0f} MiB")
    summary = directory / "summary.json"
    summary.write_text(
        json.dumps(
            {
                "suite": args.suite,
                "filter": args.filter,
                "seed": args.seed,
                "order": args.order,
                "seconds": elapsed,
                "peak_sampled_worker_rss_bytes": peak_rss,
                "peak_sampled_cgroup_memory_bytes": peak_cgroup_memory,
                "cgroup_memory_limit_bytes": read_int("/sys/fs/cgroup/memory.max"),
                "child_cpu_seconds": child_cpu,
                "workspace_cleanup_seconds": cleanup_seconds,
                "interrupted": interrupted,
                "failed": failed,
                "workers": results,
            },
            indent=2,
        )
        + "\n"
    )
    print(f"Test report: {summary}")
    if not failed:
        update_history(history_path, cases)
    return 130 if interrupted else int(failed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("suite", choices=SUITES)
    parser.add_argument("--filter", default="")
    parser.add_argument("--jobs", default="1")
    parser.add_argument("--profile", action="store_true")
    parser.add_argument("--profile-memory", action="store_true")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--order", choices=("decl", "lex", "rand"))
    parser.add_argument("--timeout", type=float, default=0)
    args = parser.parse_args()
    args.profile |= args.profile_memory
    if args.jobs != "auto" and (not args.jobs.isdecimal() or int(args.jobs) < 1):
        parser.error("--jobs expects a positive integer or auto")
    if not math.isfinite(args.timeout) or args.timeout < 0:
        parser.error("--timeout expects a nonnegative number of seconds")

    interrupted = False

    def interrupt(_signum, _frame):
        nonlocal interrupted
        interrupted = True

    signal.signal(signal.SIGINT, interrupt)
    signal.signal(signal.SIGTERM, interrupt)
    return run(args, lambda: interrupted)


if __name__ == "__main__":
    raise SystemExit(main())
