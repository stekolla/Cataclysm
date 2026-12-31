"""Measure fresh world creation in the checkout's disposable browser session."""

import argparse
import json
import math
from pathlib import Path
import re
import statistics
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FRAME = re.compile(r"Gameplay command: ([\d.]+) ms, next frame: ([\d.]+) ms")
PROFILE = re.compile(r"World generation \(ms\)(.*)")
RETRY = re.compile(
    r"Regional retry attempt=(\d+) areas=(\d+) discardedMs=([\d.]+) reason=([^\r\n]+)"
)


def browser(*args):
    command = [str(ROOT / "browser"), *args]
    return subprocess.run(
        command, cwd=ROOT, check=True, text=True, stdout=subprocess.PIPE, timeout=120
    ).stdout


def read_sample(seed, log):
    profile = PROFILE.search(log)
    if not profile:
        raise ValueError("Missing world generation profile")
    frame = FRAME.search(log, profile.end())
    if not frame:
        raise ValueError("Missing gameplay frame after generation")
    phases = {name: int(value) for name, value in re.findall(r"(\w+)=(\d+)", profile[1])}
    return {
        "seed": seed,
        "command_ms": float(frame[1]),
        "playable_ms": float(frame[2]),
        "wasm_heap_bytes": phases.pop("wasmHeapBytes"),
        "phases_ms": phases,
        "retries": [
            {"attempt": int(index), "areas": int(count), "discarded_ms": float(ms), "reason": why}
            for index, count, ms, why in RETRY.findall(log[:profile.start()])
        ],
    }


def measure(seed):
    browser("reset")
    browser("game", "new", "--seed", str(seed))
    return read_sample(seed, browser("logs", "--tail", "30"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--count", type=int, default=100)
    parser.add_argument("--first-seed", type=int, default=1)
    parser.add_argument("--log", type=Path, help="Analyze a saved run with 'seed N' delimiters")
    args = parser.parse_args()
    if args.count < 1 or not 0 <= args.first_seed <= 2**32 - args.count:
        parser.error("Choose a positive count and a range of unsigned 32-bit seeds")
    if args.log:
        chunks = re.split(r"^seed (\d+)\s*$", args.log.read_text(), flags=re.MULTILINE)
        if len(chunks) < 3:
            parser.error("No seed sections found")
        runs = zip(map(int, chunks[1::2]), chunks[2::2])
    else:
        runs = ((seed, None) for seed in range(args.first_seed, args.first_seed + args.count))

    times = []
    failures = 0
    for seed, log in runs:
        try:
            sample = measure(seed) if log is None else read_sample(seed, log)
            times.append(sample["playable_ms"])
        except (ValueError, KeyError, subprocess.SubprocessError) as error:
            failures += 1
            sample = {"seed": seed, "error": str(error)}
        print(json.dumps(sample), flush=True)

    times.sort()
    total = len(times) + failures
    within = sum(t < 6000 for t in times)
    print(json.dumps({
        "worlds": total,
        "failed": failures,
        "within_six_seconds": within,
        "completed_median_ms": statistics.median(times) if times else None,
        "completed_p95_ms": times[math.ceil(0.95 * len(times)) - 1] if times else None,
    }), file=sys.stderr)
    return int(failures > 0 or within < math.ceil(total * 0.95))


if __name__ == "__main__":
    sys.exit(main())
