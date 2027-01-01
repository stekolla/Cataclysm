#!/usr/bin/env python3
"""Run a bounded headless gameplay scenario in the Linux development environment."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parent.parent
WORKER = ROOT / "out/build/linux-tests/tests/cata_playtest"
DOCKER = ROOT / "build-scripts/run-docker.sh"
MAX_RECIPE_SIZE = 1024 * 1024


def run_in_container(scratch, draft_root, time_limit):
    source = scratch / "scenario.json"
    destination = scratch / "report.json"
    user_dir = scratch / "user"
    scratch.mkdir(exist_ok=True)
    try:
        recipe = sys.stdin.buffer.read(MAX_RECIPE_SIZE + 1)
        if len(recipe) > MAX_RECIPE_SIZE:
            raise ValueError("Playtest scenario exceeds 1 MiB")
        source.write_bytes(recipe)
        user_dir.mkdir()
        if not os.access(WORKER, os.X_OK):
            raise ValueError(
                "Linux playtest binary unavailable. Build cata_playtest with the linux-tests preset."
            )
        result = subprocess.run(
            [WORKER, source, user_dir, destination], cwd=draft_root, timeout=time_limit,
        )
        if destination.is_file():
            return result.returncode
        raise ValueError(f"Playtest exited with status {result.returncode} before writing a report")
    except subprocess.TimeoutExpired:
        failure = f"Playtest process exceeded its {time_limit} second time limit"
    except (OSError, ValueError) as error:
        failure = str(error)
    destination.write_text(
        json.dumps({"format_version": 1, "status": "fail", "error": failure}) + "\n",
        encoding="utf-8",
    )
    return 2


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, prog="game-playtest")
    parser.add_argument("scenario", type=Path, help="path to a version 1 gameplay scenario")
    parser.add_argument("--output", "-o", type=Path, help="write the report to this file")
    parser.add_argument("--time-limit", type=int, default=120,
                        help="maximum worker lifetime in seconds (default 120)")
    parser.add_argument("--draft-root", type=Path,
                        help="use the game data of a prepared checkout/out staging directory")
    parser.add_argument("--no-build", action="store_true",
                        help="reuse the Linux runner (default)")
    parser.add_argument("--_inside-container", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    if args.time_limit < 1 or args.time_limit > 300:
        parser.error("--time-limit must be between 1 and 300 seconds")
    output_root = ROOT / "out"
    data_root = ROOT
    if args.draft_root is not None:
        data_root = args.draft_root.resolve()
        if not data_root.is_relative_to(output_root.resolve()) or not (data_root / "data/json").is_dir():
            parser.error("--draft-root must be a prepared staging directory under checkout/out")
    if args._inside_container:
        return run_in_container(args.scenario.resolve(), data_root, args.time_limit)

    try:
        with args.scenario.open("rb") as source:
            recipe = source.read(MAX_RECIPE_SIZE + 1)
        if len(recipe) > MAX_RECIPE_SIZE:
            raise ValueError("Playtest scenario exceeds 1 MiB")
        output_root.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="game-playtest-", dir=output_root) as temporary:
            scratch = Path(temporary)
            command = [
                "bash", DOCKER, "python3", "scripts/game_playtest.py",
                scratch.relative_to(ROOT), "--_inside-container", "--time-limit", str(args.time_limit),
            ]
            if args.draft_root is not None:
                command.extend(["--draft-root", data_root.relative_to(ROOT)])
            result = subprocess.run(
                command, cwd=ROOT, input=recipe,
                env={**os.environ, "CATA_DOCKER_INTERACTIVE": "0", "CATA_DOCKER_STDIN": "1"},
                stdout=sys.stderr,
            )
            report = json.loads((scratch / "report.json").read_text(encoding="utf-8"))
            report["runtime"] = "linux-headless"
            report["data_source"] = "draft" if args.draft_root is not None else "checkout"
            rendered = json.dumps(report, indent=2) + "\n"
            if args.output is None:
                sys.stdout.write(rendered)
            else:
                args.output.write_text(rendered, encoding="utf-8")
            return result.returncode
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"game-playtest: {error}", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
