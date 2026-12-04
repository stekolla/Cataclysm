#!/usr/bin/env python3
"""Measure selected compiler actions from a configured CMake build."""

import argparse
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="Directory containing compile_commands.json")
    parser.add_argument("sources", nargs="+", type=Path, help="Repository-relative C++ source paths")
    parser.add_argument("--compare-optimization", action="store_true",
                        help="Also measure -O2, -O1, and -O0 with debug info disabled")
    parser.add_argument("--trace-dir", type=Path, help="Save Clang -ftime-trace JSON files here")
    args = parser.parse_args()
    database = json.loads((args.build / "compile_commands.json").read_text())
    by_source = {}
    for entry in database:
        path = Path(entry["directory"]) / entry["file"]
        by_source.setdefault(path.resolve(), []).append(entry)
    if args.trace_dir:
        args.trace_dir.mkdir(parents=True, exist_ok=True)

    variants = ("default", "2", "1", "0") if args.compare_optimization else ("default",)
    with tempfile.TemporaryDirectory(prefix="cata-compile-action-") as temporary:
        output_dir = Path(temporary)
        for source in args.sources:
            entries = by_source.get((ROOT / source).resolve(), [])
            if len(entries) != 1:
                parser.error(f"expected one compiler command for {source}, found {len(entries)}")
            entry = entries[0]
            command = entry.get("arguments") or shlex.split(entry["command"])
            output_index = command.index("-o") + 1
            for option in variants:
                action = command.copy()
                output = output_dir / ("-".join(source.parts) + f"-{option}.o")
                action[output_index] = str(output)
                if option != "default":
                    action.extend([f"-O{option}", "-g0"])
                if args.trace_dir:
                    action.append("-ftime-trace")
                started = time.monotonic()
                subprocess.run(action, cwd=entry["directory"], check=True)
                print(f"{source}\t{option}\t{time.monotonic() - started:.3f}s\t{output.stat().st_size} bytes",
                      flush=True)
                if args.trace_dir:
                    trace = output.with_suffix(".json")
                    shutil.copyfile(trace, args.trace_dir / trace.name)


if __name__ == "__main__":
    main()
