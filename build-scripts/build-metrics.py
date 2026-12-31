#!/usr/bin/env python3
"""Run a CMake preset and report metrics for this invocation."""

import collections
import fcntl
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import artifact_identity


def read_log(path):
    return path.read_bytes() if path.exists() else b""


def new_entries(before, after):
    # Ninja can replay a historical manifest row with the current manifest mtime.
    def identity(row):
        fields = row.split(b"\t")
        if len(fields) == 5 and fields[3] == b"build.ninja":
            fields[2] = b""
        return tuple(fields)

    historical = {identity(row) for row in before.splitlines()}
    candidates = after[len(before):] if after.startswith(before) else after
    entries = []
    for row in candidates.splitlines():
        key = identity(row)
        if key not in historical:
            entries.append(row)
            historical.add(key)
    return entries


def rebuilt_outputs(directory, before, after):
    for row in new_entries(before, after):
        fields = row.decode(errors="replace").split("\t")
        if len(fields) == 5:
            path = Path(fields[3])
            yield os.path.relpath(path, directory.resolve()) if path.is_absolute() else path.as_posix()


def summarize(before, after):
    compilation = []
    for row in new_entries(before, after):
        fields = row.decode(errors="replace").split("\t")
        if len(fields) != 5 or not fields[0].isdigit() or not fields[1].isdigit():
            continue
        start, end, _, output, _ = fields
        path = Path(output)
        elapsed = (int(end) - int(start)) / 1000
        if path.name.endswith((".cpp.o", ".cc.o", ".cxx.o", ".C.o")):
            compilation.append((elapsed, output))
        elif path.name in {"cata_test", "cata_test-tiles.html", "cataclysm-tiles.html"}:
            print(f"Link {output}: {elapsed:.3f}s")
        elif path.name in {"cataclysm-data.data", "cataclysm-graphics.data", "cataclysm-test-assets.data"}:
            print(f"Package {output}: {elapsed:.3f}s")
        elif output == "build.ninja":
            print(f"CMake regeneration: {elapsed:.3f}s")
    engine = sum(
        output.startswith("src/CMakeFiles/cataclysm-tiles-common.dir/")
        for _, output in compilation
    )
    print(f"Completed C++ compilation actions: {len(compilation)}")
    print(f"Completed Wasm engine C++ actions: {engine}")
    print(f"Cumulative C++ compilation time: {sum(seconds for seconds, _ in compilation):.3f}s")
    for elapsed, output in sorted(compilation, reverse=True)[:5]:
        print(f"  {elapsed:8.3f}s  {output}")


def cache_summary(path):
    counts = collections.Counter(read_log(path).decode(errors="replace").splitlines())
    hits = counts["direct_cache_hit"] + counts["preprocessed_cache_hit"]
    print(f"Compiler cache calls: {hits} hits, {counts['cache_miss']} misses")


def build_jobs():
    cpus = len(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity") else os.cpu_count() or 1
    cpu_limit = Path("/sys/fs/cgroup/cpu.max")
    if cpu_limit.is_file():
        quota, period = cpu_limit.read_text().split()
        if quota != "max":
            cpus = min(cpus, (int(quota) + int(period) - 1) // int(period))
    memory = os.sysconf("SC_PHYS_PAGES") * os.sysconf("SC_PAGE_SIZE")
    memory_limit = Path("/sys/fs/cgroup/memory.max")
    if memory_limit.is_file():
        limit = memory_limit.read_text().strip()
        if limit != "max":
            memory = min(memory, int(limit))
    # Budget 1.5 GiB per compiler job as a starting point for template-heavy units.
    return max(1, min(cpus, memory // (1536 * 1024 ** 2)))


def configure_options(directory):
    cache = set(read_log(directory / "CMakeCache.txt").decode(errors="replace").splitlines())
    options = []
    total_jobs = 0
    for name, default in (("CATA_BUILD_JOBS", build_jobs()), ("CATA_LINK_JOBS", 1)):
        value = os.environ.get(name) or str(default)
        if not value.isascii() or not value.isdecimal() or int(value) < 1:
            raise SystemExit(f"{name} must be a positive integer.")
        total_jobs += int(value)
        value = str(int(value))
        if f"{name}:STRING={value}" not in cache:
            options.append(f"-D{name}:STRING={value}")
    return options, total_jobs


def main(preset, *arguments):
    directory = Path("out/build") / preset
    directory.mkdir(parents=True, exist_ok=True)
    with (directory / ".cataclysm-build.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            print(f"Waiting for an active build in {directory}", flush=True)
            fcntl.flock(lock, fcntl.LOCK_EX)
        return build(directory, preset, arguments)


def build(directory, preset, arguments):
    options, parallel = configure_options(directory)
    preset_inputs = hashlib.sha256(
        read_log(Path("CMakePresets.json")) + b"\0" + read_log(Path("CMakeUserPresets.json"))
    ).hexdigest().encode()
    configured_inputs = directory / ".cataclysm-preset-inputs"
    log = directory / ".ninja_log"
    before = read_log(log)
    environment = os.environ.copy()
    with tempfile.TemporaryDirectory(prefix="cata-build-") as temporary:
        cache_log = Path(temporary) / "ccache.log"
        environment["CCACHE_STATSLOG"] = str(cache_log)
        total_start = time.monotonic()
        status = 1
        try:
            if (options or read_log(configured_inputs) != preset_inputs
                    or not (directory / "build.ninja").is_file()):
                started = time.monotonic()
                status = subprocess.call(["cmake", "--preset", preset, *options], env=environment)
                print(f"CMake configuration: {time.monotonic() - started:.3f}s", flush=True)
                if status:
                    return status
                configured_inputs.write_bytes(preset_inputs)
                before = read_log(log)
            selected = artifact_identity.for_preset(preset)
            root = Path.cwd()
            try:
                inputs = artifact_identity.fingerprints(root, selected)
                previous_files = artifact_identity.file_signatures(directory, selected)
                git_revision = artifact_identity.revision(root) if selected else None
            except (OSError, ValueError, KeyError) as error:
                print(f"Build identity unavailable: {error}", file=sys.stderr)
                selected = ()
            status = subprocess.call(
                ["cmake", "--build", "--preset", preset, "--parallel", str(parallel), *arguments], env=environment,
            )
            if not status and selected:
                try:
                    artifact_identity.record_build(
                        root, directory, preset, inputs, previous_files,
                        set(rebuilt_outputs(directory, before, read_log(log))), git_revision,
                    )
                except (OSError, ValueError, KeyError) as error:
                    print(f"Build identity unavailable: {error}", file=sys.stderr)
        except KeyboardInterrupt:
            status = 130
        finally:
            print(f"Build summary ({'complete' if status == 0 else 'partial'})")
            print(f"Total configure and build wall time: {time.monotonic() - total_start:.3f}s")
            summarize(before, read_log(log))
            cache_summary(cache_log)
        return status if status >= 0 else 128 - status


if __name__ == "__main__":
    try:
        sys.exit(main(*sys.argv[1:]))
    except KeyboardInterrupt:
        sys.exit(130)
