"""Check visible content against the two Dusk registries, without implicit fallbacks."""

import csv
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from cata_json import json_paths, read_entries, read_json
from tileset_missing_items import ROOT, load_items, resolve_items

INPUTS = [ROOT / "data/json", ROOT / "data/mods"]
KINDS = {
    "ARMOR",
    "TOOL_ARMOR",
    "GUN",
    "mutation",
    "bionic",
    "effect_type",
    "map_extra",
    "terrain",
    "furniture",
    "vehicle_part",
    "trap",
    "field_type",
    "overmap_terrain",
    "weather_type",
}


def registry(name):
    data = read_json(ROOT / "gfx" / name / "tile_config.json")
    tiles = {}
    for sheet in data["tiles-new"]:
        for entry in sheet["tiles"]:
            keys = entry["id"]
            for key in keys if isinstance(keys, list) else [keys]:
                if key in tiles:
                    raise ValueError(f"Duplicate {name} key {key}")
                tiles[key] = entry
    return tiles


def definitions():
    for file in json_paths(INPUTS):
        for row in read_entries(file):
            if not isinstance(row, dict) or row.get("type") not in KINDS:
                continue
            ids = row.get("id")
            for key in ids if isinstance(ids, list) else [ids]:
                if key:
                    yield row["type"], key, row, file.relative_to(ROOT)


def records():
    """Require direct registrations, including aliases authored in a tile's ID list."""
    items, abstracts, ignored = load_items(INPUTS)
    resolved = resolve_items(items, abstracts)
    for key, item in items.items():
        if resolved[key][1]:
            continue
        yield "creature" if item.kind == "MONSTER" else "item", key, item.path, ""
        if item.kind != "MONSTER" and key not in ignored:
            yield "note", "dusk_item_" + key, item.path, ""
    for kind, key, row, path in definitions():
        if kind in ("terrain", "furniture"):
            yield kind, key, path, row.get("looks_like") or ""
        elif kind == "vehicle_part":
            if key == "null":
                continue
            yield kind, "vp_" + key, path, ""
            yield "broken", "vp_" + key, path, ""
            if "OPENABLE" in row.get("flags", []):
                yield "open", "vp_" + key, path, ""
        elif kind in ("ARMOR", "TOOL_ARMOR"):
            yield "worn", "overlay_worn_" + key, path, ""
        elif kind == "GUN":
            yield "wielded", "overlay_wielded_" + key, path, ""
        elif kind in ("mutation", "bionic", "effect_type"):
            prefix = "overlay_effect_" if kind == "effect_type" else "overlay_mutation_"
            yield kind, prefix + key, path, ""
        elif kind == "map_extra":
            if row.get("looks_like"):
                yield "marker", row["looks_like"], path, ""
        elif key != "null":
            yield kind, key, path, ""


def audit(local, overmap, decisions, rows):
    pending = dict(decisions)
    for kind, key, path, target in rows:
        view = (
            overmap
            if kind in ("note", "marker", "overmap_terrain", "weather_type")
            else local
        )
        entry = view.get(key)
        if kind in ("broken", "open") and entry:
            entry = next(
                (
                    part
                    for part in entry.get("additional_tiles", [])
                    if part["id"] == kind
                ),
                None,
            )
        status, detail = "direct", key
        if not entry:
            decision = decisions.get((kind, key))
            if not decision:
                status, detail = "missing", target
            else:
                pending.pop((kind, key), None)
                reuse, reason = decision
                if reuse:
                    status = (
                        "reuse"
                        if reuse == target and reuse in view
                        else "invalid reuse"
                    )
                else:
                    status = "exempt" if reason.strip() else "missing reason"
                detail = reuse or reason
        yield kind, key, path, status, detail
    for kind, key in pending:
        yield kind, key, HERE / "exceptions.csv", "stale exception", ""


def main():
    decisions = {}
    with (HERE / "exceptions.csv").open() as stream:
        for kind, key, reuse, reason in list(csv.reader(stream))[1:]:
            if (kind, key) in decisions:
                raise ValueError(f"Duplicate decision for {kind} {key}")
            decisions[kind, key] = reuse, reason
    local = registry("cataclysm_dusk")
    overmap = registry("cataclysm_dusk_overmap")
    report = ROOT / "out/dusk-review/coverage.csv"
    report.parent.mkdir(parents=True, exist_ok=True)
    counts = Counter()
    failed = False
    with report.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(("category", "key", "source", "status", "resolution"))
        for row in audit(local, overmap, decisions, records()):
            writer.writerow(row)
            counts[row[3]] += 1
            if row[3] not in ("direct", "reuse", "exempt"):
                failed = True
                print(*row, file=sys.stderr)
    print(report, dict(counts))
    if failed:
        raise SystemExit("Assign Dusk artwork or record a reasoned exception.")


if __name__ == "__main__":
    main()
