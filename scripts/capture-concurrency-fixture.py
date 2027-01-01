"""Capture local, disposable gameplay inputs for run-concurrency-benchmark.mjs."""

import argparse
import base64
import json
import os
from pathlib import Path
import runpy
import subprocess

ROOT = Path(__file__).resolve().parents[1]
QUEST = runpy.run_path(str(ROOT / "scripts/benchmark-quest-reveal.py"))
browser = QUEST["browser"]


def capture(seed):
    browser("reset")
    try:
        browser("game", "new", "--seed", str(seed))
        browser("sequence", "5", "5", "5")
        sample = json.loads(browser("lua", "return harness.concurrency_snapshot()"))
        if len(sample["scent"]) != 83 * 83 or len(sample["visibility"]) != 128 * 128:
            raise ValueError("Unexpected snapshot dimensions")
        with QUEST["snapshot"]() as world:
            character, = world.glob("*.sav")
            data = character.read_bytes()
            if not data:
                raise ValueError("Missing save data")
        sample["save"] = base64.b64encode(data[:262144]).decode("ascii")
        sample["seed"] = seed
        sample["revision"] = subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True
        ).strip()
        return sample
    finally:
        browser("stop")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=int, default=12345)
    args = parser.parse_args()
    if not 0 <= args.seed <= 0xffffffff:
        parser.error("Expected an unsigned 32-bit seed")
    os.environ["CATA_BROWSER_BENCHMARK"] = "1"
    os.environ.pop("CATA_BROWSER_PTHREADS", None)
    output = ROOT / "out" / "concurrency-fixture.json"
    sample = capture(args.seed)
    output.write_text(json.dumps(sample))
    print(f"Captured {output} in {sample['scentMs'] + sample['visibilityMs']:.3f} ms of grid extraction")
