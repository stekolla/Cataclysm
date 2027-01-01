"""Replay one disposable save through the same input in serial and pthread builds."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
suite = runpy.run_path(str(ROOT / "scripts/benchmark-gameplay.py"))
browser = suite["browser"]
command = suite["command"]
state = suite["state"]


def observe():
    sample = state("player", "inventory", "missions", "npc", "world")
    sample["game"].pop("world")  # Restore creates a unique directory on each load.
    for key in ("artifact_identity", "snapshot", "scenario", "selectors", "requested_categories", "schema_version"):
        sample.pop(key, None)
    sample["monsters"] = command("lua", "return harness.state().monsters")
    return sample


def probe(seed=0):
    return command("lua", f"return harness.concurrency_probe({seed})")


def verify_world(seed):
    sample = suite["fresh_world"](seed)
    quest = suite["QUEST"]
    with quest["snapshot"]() as world:
        master = quest["save_json"]((world / "master.gsav").read_bytes())
        plan = master["regional_plan"]
        target = quest["reserved_refugee_target"](plan)
    # Preserve list order. JSON object key order does not affect the game.
    encoded = json.dumps(plan, sort_keys=True, separators=(",", ":")).encode()
    return {"checks": {"regional_plan": hashlib.sha256(encoded).hexdigest()},
            "target": target, "probe": suite["runtime_probe"](), **sample}


def replay(name, count, seed):
    if count is None:
        os.environ.pop("CATA_BROWSER_PTHREADS", None)
    else:
        os.environ["CATA_BROWSER_PTHREADS"] = str(count)
    try:
        if name is None:
            return verify_world(seed)
        browser("reset")
        runtime = command("status", "--json")
        if not runtime["crossOriginIsolated"]:
            raise ValueError("Missing cross-origin isolation")
        started = time.monotonic()
        browser("snapshot", "restore", name, "--discard")
        restore_ms = (time.monotonic() - started) * 1000
        before = observe()
        actual = probe(seed)
        if actual["workers"] != (count or 0) or actual["dispatched"] != bool(count):
            raise ValueError(f"Pool dispatch mismatch: {actual}")
        inputs = suite["measured_keys"]("5", "5", "5")
        random = probe()["next_random"]
        after = observe()
        if after["turn"] <= before["turn"]:
            raise ValueError("Input did not advance simulation")
        with suite["saved_snapshot"]() as saved:
            browser("snapshot", "create", saved)
            browser("snapshot", "restore", saved, "--discard")
            loaded = observe()
        for key in ("player_position", "turn", "dimension", "inventory"):
            if loaded[key] != after[key]:
                raise ValueError(f"Reload changed {key}")
        checks = {}
        for stage, data in [("before", before), ("after", after), ("reload", loaded)]:
            for key, value in data.items():
                encoded = json.dumps(value, sort_keys=True).encode()
                checks[stage + "." + key] = hashlib.sha256(encoded).hexdigest()
        checks["next_random"] = random
        return {"probe": actual, "checks": checks, "world": after["world"], "restore_harness_ms": restore_ms,
                "keys": inputs, "turns": after["turn"] - before["turn"]}
    finally:
        browser("stop")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=int, default=12345)
    parser.add_argument("--workers", type=int, nargs="+", choices=[0, 1, 2, 4], default=[0, 1, 2, 4])
    parser.add_argument("--worlds", action="store_true", help="Compare the entire saved regional plan for fresh worlds")
    args = parser.parse_args()
    if not 0 < args.seed <= 0xffffffff:
        parser.error("Choose a nonzero unsigned 32-bit seed")
    os.environ["CATA_BROWSER_BENCHMARK"] = "1"
    os.environ.pop("CATA_BROWSER_PTHREADS", None)
    reference = None
    failed = False
    with suite["saved_snapshot"]() as name:
        if args.worlds:
            name = None
        else:
            try:
                suite["fresh_world"](args.seed)
                browser("snapshot", "create", name)
            finally:
                browser("stop")
        for count in [None, None, *args.workers]:
            try:
                result = replay(name, count, args.seed)
                if reference is None:
                    reference = result["checks"]
                result["differences"] = [key for key, value in result["checks"].items()
                                         if reference.get(key) != value]
                failed |= bool(result["differences"])
            except (ValueError, KeyError, subprocess.SubprocessError) as exc:
                if count is None:
                    raise
                failed = True
                result = {"error": str(exc)}
            print(json.dumps({"workers": count, **result}), flush=True)
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
