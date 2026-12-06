"""Regression checks for the native runner's worker protocol."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest


RUNNER = Path(__file__).with_name("run-native-tests.py").resolve()
FAKE_CATCH = r"""#!/usr/bin/env python3
import json
import os
from pathlib import Path
import signal
import sys
import time

options = dict(arg[2:].split("=", 1) for arg in sys.argv[1:] if "=" in arg)
names = ['a test, with punctuation: "[*]"', "another test"]
if "test-discovery" in options:
    Path(options["test-discovery"]).write_text(json.dumps(names))
    raise SystemExit(0)

user = Path(options["user-dir"])
user.mkdir()
assert user.parent == Path.cwd()
assert Path(os.environ["TMPDIR"]).parent == Path.cwd()
mode = os.environ.get("FAKE_CATCH_MODE")
selected = Path(options["test-manifest"]).read_bytes().decode().split("\0")[:-1]
assert len(selected) == 1 and selected[0] in names
if mode == "interrupt":
    marker = Path(sys.argv[0]).with_name(f"{Path.cwd().name}.pid")
    pending = marker.with_suffix(".tmp")
    pending.write_text(str(os.getpid()))
    pending.replace(marker)
    time.sleep(60)
elif mode == "timeout":
    time.sleep(60)
elif mode == "crash":
    os.kill(os.getpid(), signal.SIGKILL)
elif mode == "assertion":
    print("Original failure diagnostic", flush=True)

with Path(options["test-report"]).open("w") as report:
    if "--profile-memory" in sys.argv:
        assert "--profile-tests" in sys.argv
        print(json.dumps(dict(memory_event="before_case", test=selected[0], VmRSS_bytes=1024)),
              file=report)
    for name in selected * (2 if mode == "duplicate" else 1):
        result = "failed" if mode == "assertion" else "passed"
        print(json.dumps(dict(name=name, assertions=1, seconds=0.01, result=result)), file=report)

raise SystemExit(1 if mode == "assertion" else 0)
"""


class NativeWorkersTest(unittest.TestCase):
    def run_workers(self, mode="pass", *options):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            fake = repo / "cata_test"
            fake.write_text(FAKE_CATCH)
            fake.chmod(0o755)
            result = subprocess.run(
                [sys.executable, RUNNER, fake, "integration", "--jobs", "2", *options],
                cwd=repo,
                env={**os.environ, "FAKE_CATCH_MODE": mode},
                capture_output=True,
                text=True,
                timeout=10,
                check=False,
            )
            summaries = list((repo / "out/test-runs").glob("run-*/summary.json"))
            self.assertEqual(len(summaries), 1, result.stdout + result.stderr)
            summary = summaries[0]
            report = json.loads(summary.read_text())
            logs = list(summary.parent.glob("worker-*/console.log"))
            return result, report, len(logs)

    def test_exact_manifest_and_cleanup(self):
        result, report, logs = self.run_workers()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(logs, 0)
        actual = [case["name"] for worker in report["workers"] for case in worker["cases"]]
        self.assertCountEqual(actual, ['a test, with punctuation: "[*]"', "another test"])

    def test_memory_samples_preserve_case_selection(self):
        result, report, _ = self.run_workers("pass", "--profile-memory")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for worker in report["workers"]:
            case, = worker["cases"]
            sample, = worker["memory_timeline"]
            self.assertEqual(sample["test"], case["name"])
            self.assertEqual(sample["VmRSS_bytes"], 1024)

    def test_duplicate_case_is_an_error(self):
        result, report, logs = self.run_workers("duplicate")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(logs, 2)
        self.assertTrue(all(worker["error"] for worker in report["workers"]))

    def test_crash_is_an_error(self):
        result, report, logs = self.run_workers("crash")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(logs, 2)
        self.assertTrue(all(worker["exit_code"] < 0 for worker in report["workers"]))

    def test_worker_timeout(self):
        result, report, logs = self.run_workers("timeout", "--timeout", "0.2")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(logs, 2)
        self.assertTrue(all(worker["timed_out"] for worker in report["workers"]))

    def test_interruption_reaps_workers(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            fake = repo / "cata_test"
            fake.write_text(FAKE_CATCH)
            fake.chmod(0o755)
            with subprocess.Popen(
                [sys.executable, RUNNER, fake, "integration", "--jobs", "2"],
                cwd=repo,
                env={**os.environ, "FAKE_CATCH_MODE": "interrupt"},
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
            ) as process:
                deadline = time.monotonic() + 5
                while len(list(repo.glob("*.pid"))) < 2 and time.monotonic() < deadline:
                    time.sleep(0.02)
                process.terminate()
                output, _ = process.communicate(timeout=5)
                self.assertEqual(process.returncode, 130, output)
            workers = [int(path.read_text()) for path in repo.glob("*.pid")]
            self.assertEqual(len(workers), 2, output)
            for pid in workers:
                with self.assertRaises(ProcessLookupError):
                    os.kill(pid, 0)

    def test_assertion_failure_preserves_original_diagnostic(self):
        result, report, logs = self.run_workers("assertion")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(logs, 2)
        self.assertTrue(report["failed"])
        self.assertIn("Original failure diagnostic", result.stdout)
        self.assertIn("Failed test: another test", result.stdout)


if __name__ == "__main__":
    unittest.main()
