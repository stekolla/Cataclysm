"""Summarize complete local Chromium concurrency runs, keeping first calls separate."""

import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
import statistics


def summary(values):
    ordered = sorted(values)
    result = {"n": len(values), "median": statistics.median(values), "worst": max(values)}
    for p in (95, 99):
        if len(values) >= 100 / (100 - p):
            result[f"p{p}"] = ordered[math.ceil(p * len(values) / 100) - 1]
    return {key: round(value, 4) for key, value in result.items()}


def aggregate(records):
    samples = defaultdict(list)
    startup = defaultdict(list)
    memory = defaultdict(list)
    fingerprints = {}
    configs = set()
    conditions = set()
    for row in records:
        key = row["mode"], row["count"]
        configs.add((*key, row["round"]))
        conditions.add((row["tier"], row["browser"], row["processors"], row["jobs"], row["seed"],
                        bool(row["fixture"])))
        startup[key].append(row["startupMs"])
        if row["maxRendererKiB"] is not None:
            memory[key].append(row["maxRendererKiB"])
        for item in row["samples"]:
            name = item["workload"]
            if fingerprints.setdefault(name, item["output"]) != item["output"]:
                raise ValueError(f"Output mismatch for {name}")
            samples[(*key, name)].append(item)
    if len(conditions) != 1:
        raise ValueError("Select one browser, fixture, tier, job count and seed")
    tier, browser, processors, jobs, seed, captured = conditions.pop()
    runs, rounds = {"quick": (2, 1), "full": (6, 2), "extended": (20, 3)}[tier]
    expected = [("serial", 0), ("pool", 0)]
    expected.extend((mode, n) for n in (1, 2, 4) for mode in ("pool", "workers"))
    required = {(*key, r) for key in expected for r in range(rounds)}
    if configs != required or len(records) != len(configs):
        raise ValueError("Incomplete or duplicated configuration")
    for name in ("terrain", "scent", "visibility", "compression"):
        for key in expected:
            group = samples[(*key, name)]
            if len(group) != runs * rounds:
                raise ValueError(f"Missing samples for {key} {name}")
            warm = [s for s in group if s["run"]]
            ms = summary([s["elapsedMs"] for s in warm])
            yield {
                "workload": name, "mode": key[0], "workers": key[1], "browser": browser,
                "processors": processors, "tier": tier, "seed": seed, "captured": captured,
                "jobs": jobs, "startup_ms": summary(startup[key]),
                "first_batch_ms": summary([s["elapsedMs"] for s in group if not s["run"]]),
                "warm_ms": ms, "jobs_per_second": round(1000 * jobs / ms["median"]) if ms["median"] else None,
                "timer_delay_ms": summary([s["timerDelayMs"] for s in warm]),
                "peak_jobs": max(s["peak"] for s in group),
                "peak_renderer_KiB": max(memory[key], default=None),
                "heap_bytes": max(s["heapBytes"] for s in group),
            }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        for record in aggregate([json.loads(line) for line in args.log.read_text().splitlines()]):
            print(json.dumps(record))
    except (ValueError, KeyError) as error:
        parser.error(str(error))
