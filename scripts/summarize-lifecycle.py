"""Summarize paired benchmark-lifecycle.mjs JSONL without combining cold and warm waits."""

from collections import defaultdict
import json
from statistics import median
import sys


def observations(row):
    stages = ["cold", "newWorld", "explore", "save", "waitAndSave", "warm", "restore"]
    stages.extend(key for key in row if key.startswith(("menu", "reentry")))
    previous = 0
    for stage in stages:
        if stage not in row:
            continue
        sample = row[stage]
        if stage in ("cold", "warm"):
            previous = 0
        yield f"{stage}.wall", sample["now"] - previous
        previous = sample["now"]
        for name, size in sample.get("memory", {}).items():
            yield f"{stage}.{name}MiB", size / (1024 * 1024)
        if sample["renderers"]:
            yield f"{stage}.largestRendererMiB", max(p["rssKiB"] for p in sample["renderers"]) / 1024
        for name, phase in sample["phases"].items():
            if name == "longTask":
                yield f"{stage}.blocking", phase["blocking"]
            metric = "max" if name in ("longTask", "frameGap", "statusGap") else "total"
            yield f"{stage}.{name}.{metric}", phase[metric]
    if "inputMs" in row:
        yield "input.sdl", row["inputMs"]


def main():
    groups = defaultdict(lambda: defaultdict(list))
    identity = None
    for line in sys.stdin:
        row = json.loads(line)
        current = (row["tier"], row["seed"], row["browser"], row["payloads"])
        if identity is not None and current != identity:
            sys.exit("Use one tier, seed, browser and staged build per summary.")
        if any("sheet.different" in row.get(stage, {}).get("phases", {}) for stage in ("newWorld", "restore")):
            sys.exit("SDL pixel mismatch. Inspect raw samples before comparing timings.")
        if row.get("matchesFirst") is False:
            sys.exit("Observed gameplay mismatch. Inspect raw samples before comparing timings.")
        identity = current
        group = groups[row.get("fault") or row["mode"]]
        for name, value in observations(row):
            group[name].append(value)
    if not groups:
        sys.exit("No lifecycle samples.")
    for mode, metrics in groups.items():
        stats = {
            key: {"count": len(samples), "min": min(samples), "median": median(samples), "max": max(samples)}
            for key, samples in metrics.items()
        }
        print(json.dumps({"mode": mode, "metrics": stats}, sort_keys=True))


if __name__ == "__main__":
    main()
