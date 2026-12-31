#!/usr/bin/env python3
"""Run the Dusk merge checks. Never install a candidate or accept a review."""

import argparse
from pathlib import Path
import subprocess
import sys

from PIL import Image
from cata_json import read_json

ROOT = Path(__file__).resolve().parents[1]


def compare(candidate, expected):
    files = {p.name for p in candidate.iterdir()} | {p.name for p in expected.iterdir()}
    for name in sorted(files):
        a, b = candidate / name, expected / name
        if not a.is_file() or not b.is_file():
            raise ValueError(f"Atlas file mismatch: {b}")
        if a.suffix == ".png":
            # Native PNG encoders can produce different streams for identical art.
            with Image.open(a) as new, Image.open(b) as old:
                same = (
                    new.size == old.size
                    and new.convert("RGBA").tobytes() == old.convert("RGBA").tobytes()
                )
        elif a.suffix == ".json":
            same = read_json(a) == read_json(b)
        else:
            same = a.read_bytes() == b.read_bytes()
        if not same:
            raise ValueError(f"Stale {b}. Regenerate the atlas and review its changes.")


def run(script, *args):
    return subprocess.run(
        [sys.executable, "-B", "scripts/" + script, *args], cwd=ROOT
    ).returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--base", help="Git revision for before and after review sheets"
    )
    args = parser.parse_args()
    views = {"dusk_local": "cataclysm_dusk", "dusk_overmap": "cataclysm_dusk_overmap"}
    if {p.parent.name for p in (ROOT / "gfx").glob("*/tileset.txt")} != set(
        views.values()
    ):
        raise SystemExit("Only the Dusk local and overmap atlases may ship.")
    failed = run("dusk_local/coverage.py")
    failed |= run(
        "dusk_overmap/review.py", *(["--base", args.base] if args.base else [])
    )
    for directory, pack in views.items():
        command = [sys.executable, "-B", f"scripts/{directory}/generate.py"]
        with subprocess.Popen(
            command, cwd=ROOT, stdout=subprocess.PIPE, text=True
        ) as proc:
            work = Path(proc.stdout.readline().strip())
            print(work, flush=True)
            for line in proc.stdout:
                print(line, end="")
            if proc.wait():
                failed = 1
                continue
        try:
            compare(work / "packed", ROOT / "gfx" / pack)
        except ValueError as error:
            print(error, file=sys.stderr)
            failed = 1
    return int(bool(failed))


if __name__ == "__main__":
    sys.exit(main())
