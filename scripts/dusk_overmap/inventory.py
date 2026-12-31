"""Project bundled definitions and resolve overmap IDs for the art tools."""

from collections import defaultdict
from pathlib import Path
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))


def many(value):
    return value if isinstance(value, list) else [value]


def query(kind, fields):
    cmd = [
        sys.executable,
        "-B",
        "scripts/data_query.py",
        "list",
        "--path",
        "data/json",
        "--type",
        kind,
        "--fields",
        fields,
        "--limit",
        "0",
        "--format",
        "json",
    ]
    if kind == "overmap_terrain":
        cmd.append("--include-abstract")
    return json.loads(subprocess.check_output(cmd, cwd=ROOT))


def project(work):
    fields = {
        "overmap_terrain": "id,abstract,name,sym,color,flags,extend,delete,looks_like,copy-from,land_use,connect_group",
        "city_building": "id,overmaps,copy-from,subtype,place_nested,flags,phases",
        "overmap_special": "id,overmaps,copy-from,subtype,place_nested,flags,phases",
        "palette": "id,palettes,terrain",
        "mapgen": "om_terrain,object.rows,object.palettes,object.terrain,object.fill_ter",
        "map_extra": "id,looks_like",
        "weather_type": "id",
    }
    for kind, keys in fields.items():
        (work / (kind + ".json")).write_text(json.dumps(query(kind, keys)))


def definitions(work, kind):
    return [
        row["definition"] for row in json.loads((work / (kind + ".json")).read_text())
    ]


def inventory(work):
    rows = definitions(work, "overmap_terrain")
    records = {i: row for row in rows for i in many(row["id"]) if i is not None}
    abstract = {row["abstract"]: row for row in rows if row["abstract"]}
    resolved = {}

    def resolve(key):
        if key not in resolved:
            row = abstract[key] if key in abstract else records[key]
            parent = row["copy-from"]
            inherited = resolve(parent) if parent else {}
            data = {**inherited, **{k: v for k, v in row.items() if v is not None}}
            flags = set(data.get("flags", []))
            flags.update((row.get("extend") or {}).get("flags", []))
            flags.difference_update((row.get("delete") or {}).get("flags", []))
            data["flags"] = sorted(flags)
            data["looks_like"] = (
                many(row["looks_like"])
                if row["looks_like"] is not None
                else [parent] + inherited["looks_like"]
                if parent
                else []
            )
            resolved[key] = data
        return resolved[key]

    data = {key: resolve(key) for key in records}
    for filename, field in [("ids", "flags"), ("names", "name")]:
        (work / (filename + ".json")).write_text(
            json.dumps({k: v[field] for k, v in data.items()})
        )
    return data


def terrain_key(raw, data):
    if raw in data:
        return raw
    base = raw.rsplit("_", 1)[0]
    if base not in data:
        base = base.removesuffix("_end")
    if base not in data:
        raise ValueError(f"Cannot identify placement {raw}")
    return base


def placement_index(definition_sets, terrain_ids):
    """Resolve placement sources shared by artwork generation and the map editor."""
    uses = defaultdict(list)
    sites = {}
    for kind in ["city_building", "overmap_special"]:
        for entry in definition_sets[kind]:
            name = entry["id"]
            cells = entry.get("overmaps") or []
            mutable = isinstance(cells, dict)
            positions = []
            for cell in cells.values() if mutable else cells:
                raw = cell["overmap"]
                key = terrain_key(raw, terrain_ids)
                pos = cell.get("point")
                positions.append([key, pos, raw])
                uses[key].append([name, pos, raw])
                for variant, weight in cell.get("overmap_variants", []):
                    if weight:
                        uses[terrain_key(variant, terrain_ids)].append(
                            [name, pos, variant]
                        )
            sites[kind + "/" + name] = {
                "positions": positions,
                "modules": dict(zip(cells, positions)) if mutable else {},
                "nested": entry.get("place_nested"),
                "variants": [
                    c
                    for c in (cells.values() if mutable else cells)
                    if c.get("overmap_variants")
                ],
                "module_variants": {
                    name: cell["overmap_variants"]
                    for name, cell in cells.items()
                    if cell.get("overmap_variants")
                }
                if mutable
                else {},
                "phases": entry.get("phases"),
                "flags": entry.get("flags"),
            }

    # Record nested origins in the parent's coordinate system. A mutable
    # child has no fixed offsets, so keep its levels unspecified.
    def nested_uses(site, origin, path):
        for node in site["nested"] or []:
            child = "overmap_special/" + node["special"]
            if child in path:
                raise ValueError(f"Recursive nested placement {child}")
            offset = [a + b for a, b in zip(origin, node["point"], strict=True)]
            target = sites[child]
            for key, point, raw in target["positions"]:
                position = (
                    [a + b for a, b in zip(offset, point, strict=True)]
                    if point
                    else None
                )
                uses[key].append([path[0], position, raw])
            nested_uses(target, offset, [*path, child])

    for site, info in sites.items():
        nested_uses(info, [0, 0, 0], [site])
    return sites, uses


def placements(work, data):
    sites, uses = placement_index(
        {
            kind: definitions(work, kind)
            for kind in ["city_building", "overmap_special"]
        },
        data,
    )
    (work / "placements.json").write_text(json.dumps(sites, indent=2))
    return uses
