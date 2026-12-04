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


def run(preset, label, compile_expected=None, link_expected=None, asset_expected=None,
        *, target=None, engine_expected=None, regen_expected=None):
    print(f"\n## {label}", flush=True)
    command = ["bash", "build-scripts/build-preset.sh", preset]
    if target:
        command.extend(["--target", target])
    process = subprocess.Popen(
        command,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    compiled = engine = None
    linked = packaged = regenerated = 0
    for line in process.stdout:
        print(line, end="", flush=True)
        if match := re.fullmatch(r"Completed C\+\+ compilation actions: (\d+)\n", line):
            compiled = int(match[1])
        if match := re.fullmatch(r"Completed Wasm engine C\+\+ actions: (\d+)\n", line):
            engine = int(match[1])
        linked += line.startswith("Link ")
        packaged += line.startswith("Package ")
        regenerated += line.startswith("CMake regeneration: ")
    if process.wait():
        raise SystemExit(f"Build failed in scenario: {label}")
    if compiled is None:
        raise SystemExit(f"No compilation summary for scenario: {label}")
    for name, actual, expected in (
        ("compiles", compiled, compile_expected),
        ("links", linked, link_expected),
        ("packages", packaged, asset_expected),
        ("engine compiles", engine, engine_expected),
        ("regenerations", regenerated, regen_expected),
    ):
        if expected is not None and actual != expected:
            raise SystemExit(f"{label}: expected {expected} {name}, measured {actual}")


def check_shared_objects(preset):
    test_target = "cata_test-tiles"
    run(preset, "Player to test runner", target=test_target, engine_expected=0)
    run(preset, "Test runner to player", 0, 0, 0)
    with change(Path("tests/cata_utility_test.cpp"), "content"):
        run(preset, "Test-only source edit", 1, 1, 0, target=test_target, engine_expected=0)
        run(preset, "Player after test-only source edit", 0, 0, 0)
    run(preset, "Restore test-only source", 1, 1, 0, target=test_target, engine_expected=0)
    with change(Path("src/activity_speed.cpp"), "content"):
        run(preset, "Engine source edit through player", 1, 1, 0, engine_expected=1)
        run(preset, "Test runner reuses edited engine object", 0, 1, 0, target=test_target)
    run(preset, "Restore engine source through test runner", 1, 1, 0, target=test_target,
        engine_expected=1)
    run(preset, "Player reuses restored engine object", 0, 1, 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disposable-checkout", action="store_true", required=True)
    parser.add_argument("--prepare", action="store_true", help="Build the preset before checking it")
    parser.add_argument("--benchmark", action="store_true", help="Run all C++ rebuild and warm-clean scenarios")
    parser.add_argument("--source", type=Path, action="append", default=[],
                        help="Add a particular C++ source or header scenario")
    parser.add_argument("--warm-clean", action="store_true", help="Rebuild clean outputs with the existing cache")
    parser.add_argument("--timestamp-only", action="store_true", help="Touch C++ inputs for the benchmark")
    parser.add_argument("--shared-wasm", action="store_true", help="Check shared player and test objects")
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

    if args.prepare:
        run(args.preset, "Prepare")
    else:
        directory = Path("out/build") / args.preset
        if not (directory / "build.ninja").is_file():
            parser.error("use a current build directory, or pass --prepare to build it")
        preview = subprocess.run(
            ["ninja", "-C", str(directory), "-n", "cataclysm-tiles"],
            check=True, capture_output=True, text=True,
        )
        if not preview.stdout.endswith("ninja: no work to do.\n"):
            print(preview.stdout, end="")
            parser.error("the player has pending work; use a current build or pass --prepare")
    run(args.preset, "No changes", 0, 0, 0, regen_expected=0)
    version = Path("out/build") / args.preset / "generated/cata_build_version.h"
    version_stamp = version.stat().st_mtime_ns
    asset = Path("data/raw/build_benchmark_probe.json")
    if asset.exists():
        parser.error(f"probe path already exists: {asset}")
    existing = sorted(Path("data/json").rglob("*.json"))[0]
    with change(existing, "content"):
        run(args.preset, "Edit existing JSON", 0, 0, 1, regen_expected=0)
    run(args.preset, "Restore existing JSON", 0, 0, 1)
    with change(asset, "content"):
        run(args.preset, "Add JSON", 0, 0, 1, regen_expected=1)
    run(args.preset, "Remove JSON", 0, 0, 1, regen_expected=1)
    if version.stat().st_mtime_ns != version_stamp:
        raise SystemExit("Asset changes unexpectedly rewrote the generated version header")
    if args.shared_wasm:
        check_shared_objects(args.preset)

    sources = args.source
    if args.benchmark:
        sources += [Path("src") / name for name in (
            "main.cpp", "character.cpp", "character.h", "item.h", "game.h", "game_constants.h",
        )]
    scenario = "timestamp" if args.timestamp_only else "content"
    for path in dict.fromkeys(sources):
        if (not path.resolve().is_relative_to(root / "src") or not path.is_file()
                or path.suffix not in {".cpp", ".h"}):
            parser.error(f"expected a C++ source or header under src: {path}")
        expected = 1 if path.suffix == ".cpp" else None
        with change(path, scenario):
            run(args.preset, f"{path} ({scenario})", expected, 1, 0)
        if scenario == "content":
            run(args.preset, f"Restore {path}", expected, 1, 0)
    if args.benchmark or args.warm_clean:
        started = time.monotonic()
        subprocess.run(["cmake", "--build", "--preset", args.preset, "--target", "clean"], check=True)
        print(f"Clean outputs: {time.monotonic() - started:.3f}s")
        run(args.preset, "Clean outputs, warm compiler cache")


if __name__ == "__main__":
    sys.exit(main())
