#!/usr/bin/env python3
"""Measure incremental Wasm scenarios in a disposable, clean checkout."""

import argparse
from contextlib import contextmanager
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import time
import uuid


@contextmanager
def change(path, scenario):
    original = path.read_bytes() if path.exists() else None
    try:
        if scenario == "timestamp":
            os.utime(path)
        elif path.suffix == ".json":
            path.write_bytes(original + b"\n" if original is not None else b"[]\n")
        else:
            # Make the change visible in preprocessed compiler input via a diagnostic.
            marker = f'\n#pragma message("build benchmark {uuid.uuid4().hex}")\n'
            path.write_bytes(original + marker.encode())
        yield
    finally:
        if original is None:
            path.unlink(missing_ok=True)
        elif scenario != "timestamp":
            path.write_bytes(original)


def run(preset, label, compile_expected=None, link_expected=None, asset_expected=None):
    print(f"\n## {label}", flush=True)
    process = subprocess.Popen(
        ["bash", "build-scripts/build-preset.sh", preset],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    compiled = linked = packaged = 0
    for line in process.stdout:
        print(line, end="", flush=True)
        if match := re.fullmatch(r"Completed C\+\+ compilation actions: (\d+)\n", line):
            compiled = int(match[1])
        linked += line.startswith("Link ")
        packaged += line.startswith("Package ")
    if process.wait():
        raise SystemExit(f"Build failed in scenario: {label}")
    for name, actual, expected in (
        ("compiles", compiled, compile_expected),
        ("links", linked, link_expected),
        ("packages", packaged, asset_expected),
    ):
        if expected is not None and actual != expected:
            raise SystemExit(f"{label}: expected {expected} {name}, measured {actual}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disposable-checkout", action="store_true", required=True)
    parser.add_argument("--benchmark", action="store_true", help="Include costly rebuild scenarios")
    parser.add_argument("--timestamp-only", action="store_true", help="Touch C++ inputs for the benchmark")
    parser.add_argument("--preset", default="wasm-tiles")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    os.chdir(root)
    if subprocess.check_output(["git", "status", "--porcelain"], text=True).strip():
        parser.error("start from a clean checkout")
    if not os.environ.get("EMSDK"):
        parser.error("run this script through build-scripts/run-docker.sh")
    print(f"Preset {args.preset}, {platform.machine()}, {len(os.sched_getaffinity(0))} CPUs")
    for path in ("/proc/meminfo", "/sys/fs/cgroup/cpu.max", "/sys/fs/cgroup/memory.max"):
        resource = Path(path)
        if resource.is_file():
            print(f"{path} {resource.read_text().splitlines()[0]}")
    for command in (["em++", "--version"], ["ccache", "--show-stats"]):
        subprocess.run(command, check=True)

    run(args.preset, "Prepare")
    run(args.preset, "No changes", 0, 0, 0)
    asset = Path("data/raw/build_benchmark_probe.json")
    if asset.exists():
        parser.error(f"probe path already exists: {asset}")
    existing = sorted(Path("data/json").rglob("*.json"))[0]
    with change(existing, "content"):
        run(args.preset, "Edit existing JSON", 0, 0, 1)
    run(args.preset, "Restore existing JSON", 0, 0, 1)
    with change(asset, "content"):
        run(args.preset, "Add JSON", 0, 0, 1)
    run(args.preset, "Remove JSON", 0, 0, 1)

    if args.benchmark:
        scenario = "timestamp" if args.timestamp_only else "content"
        for name in ("main.cpp", "character.cpp", "character.h", "item.h",
                     "game.h", "game_constants.h"):
            expected = 1 if name.endswith(".cpp") else None
            with change(Path("src") / name, scenario):
                run(args.preset, f"{name} ({scenario})", expected, 1, 0)
            if scenario == "content":
                run(args.preset, f"Restore {name}", expected, 1, 0)
        started = time.monotonic()
        subprocess.run(["cmake", "--build", "--preset", args.preset, "--target", "clean"], check=True)
        print(f"Clean outputs: {time.monotonic() - started:.3f}s")
        run(args.preset, "Clean outputs, warm compiler cache")


if __name__ == "__main__":
    sys.exit(main())
