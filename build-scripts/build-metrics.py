#!/usr/bin/env python3
"""Run a CMake preset and report metrics for this invocation."""

import collections
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def read_log(path):
    return path.read_bytes() if path.exists() else b""


def new_entries(before, after):
    if after.startswith(before):
        return after[len(before):].splitlines()
    # Ninja may compact or recreate the log, reordering historical rows.
    historical = collections.Counter(before.splitlines())
    entries = []
    for row in after.splitlines():
        if historical[row]:
            historical[row] -= 1
        else:
            entries.append(row)
    return entries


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
        elif output in {"web/cataclysm-assets.data", "web/cataclysm-test-assets.data"}:
            print(f"Package {output}: {elapsed:.3f}s")
        elif output == "build.ninja":
            print(f"CMake regeneration: {elapsed:.3f}s")
    print(f"Completed C++ compilation actions: {len(compilation)}")
    print(f"Cumulative C++ compilation time: {sum(seconds for seconds, _ in compilation):.3f}s")
    for elapsed, output in sorted(compilation, reverse=True)[:5]:
        print(f"  {elapsed:8.3f}s  {output}")


def cache_summary(path):
    counts = collections.Counter(read_log(path).decode(errors="replace").splitlines())
    hits = counts["direct_cache_hit"] + counts["preprocessed_cache_hit"]
    print(f"Compiler cache calls: {hits} hits, {counts['cache_miss']} misses")


def main(preset, *arguments):
    directory = Path("out/build") / preset
    log = directory / ".ninja_log"
    before = read_log(log)
    environment = os.environ.copy()
    with tempfile.TemporaryDirectory(prefix="cata-build-") as temporary:
        cache_log = Path(temporary) / "ccache.log"
        environment["CCACHE_STATSLOG"] = str(cache_log)
        total_start = time.monotonic()
        status = 1
        try:
            if not (directory / "build.ninja").is_file():
                started = time.monotonic()
                status = subprocess.call(["cmake", "--preset", preset], env=environment)
                print(f"CMake configuration: {time.monotonic() - started:.3f}s", flush=True)
                if status:
                    return status
            status = subprocess.call(
                ["cmake", "--build", "--preset", preset, *arguments], env=environment,
            )
        except KeyboardInterrupt:
            status = 130
        finally:
            print(f"Build summary ({'complete' if status == 0 else 'partial'})")
            print(f"Total configure and build wall time: {time.monotonic() - total_start:.3f}s")
            summarize(before, read_log(log))
            cache_summary(cache_log)
        return status if status >= 0 else 128 - status


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
