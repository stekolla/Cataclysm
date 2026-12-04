#!/usr/bin/env python3
"""Rank project headers by compiler-recorded Ninja dependency fan-out."""

import argparse
from collections import Counter, defaultdict
from functools import lru_cache
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
OBJECT = re.compile(r"\.(?:cpp|cc|cxx|C|c)\.o$")
HEADER = re.compile(r"\.(?:h|hh|hpp|hxx|inc|inl|ipp|tpp)$")


def command(*args):
    return subprocess.check_output(args, text=True)


def translation_unit(output):
    if output.startswith("src/") and re.match(
        r"src/CMakeFiles/cataclysm(?:-tiles)?(?:-common)?\.dir/",
        output,
    ):
        return "game"
    if output.startswith("tests/CMakeFiles/cata_test"):
        return "test"
    return "third_party"


def dependencies(build):
    expected = {
        line.partition(": ")[0]
        for line in command("ninja", "-C", str(build), "-t", "targets", "all").splitlines()
        if OBJECT.search(line.partition(": ")[0])
    }
    recorded_root = ROOT
    cache = build / "CMakeCache.txt"
    if cache.is_file():
        key = "CMAKE_HOME_DIRECTORY:INTERNAL="
        for line in cache.read_text().splitlines():
            if line.startswith(key):
                recorded_root = Path(line.removeprefix(key))
                break

    @lru_cache(maxsize=None)
    def project_header(dependency):
        path = Path(os.path.normpath(build / dependency))
        for source_root in (recorded_root, ROOT):
            if path.is_relative_to(source_root) and HEADER.search(path.name):
                relative = path.relative_to(source_root)
                if relative.parts[0] in {"src", "tests"} and relative.parts[:2] not in {
                    ("src", "third-party"), ("src", "lua"), ("src", "sol"), ("tests", "catch"),
                }:
                    return relative.as_posix()
        return None

    recorded = set()
    headers = defaultdict(set)
    output = None
    for line in command("ninja", "-C", str(build), "-t", "deps").splitlines():
        if not line.startswith(" "):
            candidate, _, details = line.partition(": #deps ")
            output = candidate if candidate in expected and "(VALID)" in details else None
            if output:
                recorded.add(output)
        elif output:
            header = project_header(line.strip())
            if header:
                headers[header].add(output)
    missing = expected - recorded
    if missing or not expected:
        print(
            f"Warning: dependency records cover {len(recorded)}/{len(expected)} expected "
            "objects. Build relevant targets for complete results.", file=sys.stderr,
        )
    return headers, recorded, expected


def history(days):
    if days is None:
        return Counter()
    revisions = command(
        "git", "-C", str(ROOT), "log", f"--since={days} days ago", "--format=%x1e",
        "--name-only", "-z", "--", "src", "tests",
    )
    counts = Counter()
    for revision in revisions.split("\x1e"):
        counts.update({path.strip("\n") for path in revision.split("\0") if path.strip("\n")})
    return counts


def timings(build):
    durations = {}
    log = build / ".ninja_log"
    if log.is_file():
        for line in log.read_text().splitlines()[1:]:
            fields = line.split("\t")
            if len(fields) != 5:
                continue
            start, end, _, output, _ = fields
            if OBJECT.search(output) and start.isdigit() and end.isdigit():
                durations[output] = (int(end) - int(start)) / 1000
    return durations


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="Ninja build directory")
    parser.add_argument("--header", help="Show dependents of this repository-relative header")
    parser.add_argument("--history", type=int, nargs="?", const=30, metavar="DAYS")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    if args.history is not None and args.history < 1:
        parser.error("--history requires a positive number of days")
    build = args.build.resolve()
    headers, recorded, expected = dependencies(build)
    commits = history(args.history)
    durations = timings(build)
    rows = []
    for header, objects in headers.items():
        if args.header and header != Path(args.header).as_posix():
            continue
        counts = Counter(translation_unit(output) for output in objects)
        timed = objects & durations.keys()
        row = dict(
            header=header, game=counts["game"], test=counts["test"],
            third_party=counts["third_party"], total=len(objects),
        )
        if args.history is not None:
            row.update(
                commits=commits[header], exposure=len(objects) * commits[header],
                weighted_exposure_seconds=round(
                    sum(durations[obj] for obj in timed) * commits[header], 3,
                ) if timed == objects else None,
            )
        if args.header:
            row["dependents"] = sorted(objects)
        rows.append(row)
    rows.sort(key=lambda row: (-row.get("exposure", 0), -row["total"], row["header"]))
    expensive = sorted(
        ({"output": output, "seconds": durations[output]} for output in recorded & durations.keys()),
        key=lambda row: (-row["seconds"], row["output"]),
    )[:10]
    if args.json:
        print(json.dumps(dict(
            recorded_objects=len(recorded), expected_objects=len(expected),
            headers=rows, slowest_objects=expensive,
        ), indent=2))
        return
    columns = ["game", "test", "third_party"]
    if args.history is not None:
        columns += ["commits", "exposure", "weighted_exposure_seconds"]
    width = max([len("Header"), *(len(row["header"]) for row in rows)])
    print(f"{'Header':<{width}}  " + "  ".join(columns))
    for row in rows:
        print(f"{row['header']:<{width}}  " + "  ".join(str(row[key]) for key in columns))
        for output in row.get("dependents", []):
            print(f"  {output}")
    if not args.header:
        print("\nSlowest recorded objects (seconds):")
        for row in expensive:
            print(f"  {row['seconds']:8.3f}  {row['output']}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
