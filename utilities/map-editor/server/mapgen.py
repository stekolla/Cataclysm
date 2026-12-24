"""Preview static mapgen without running or simulating the game."""

from wcwidth import wcwidth

from .palettes import SYMBOL_PLACEMENTS, representative, resolve_palettes

MAX_CELLS = 131072
DISPLAY_FIELDS = {
    "rows", "fill_ter", "palettes", "terrain", "furniture", "mapping", "mapgensize",
    "parameters", "rotation", "flags", "predecessor_mapgen", "//", *SYMBOL_PLACEMENTS,
}
EDITABLE_PLACEMENTS = {
    "place_npcs": "class",
    "place_monster": "monster",
    "place_monsters": "monster",
    "place_item": "item",
    "place_items": "item",
    "place_traps": "trap",
    "place_vehicles": "vehicle",
    "place_fields": "field",
    "place_nested": "chunks",
    "place_computers": "name",
    "place_signs": "signage",
}
MARKERS = {
    *EDITABLE_PLACEMENTS, "add", "place_fields", "place_vendingmachines", "place_toilets",
    "place_liquids", "place_gaspumps", "place_loot", "place_artifact", "place_graffiti",
    "place_zones", "faction_owner",
}
OVERRIDES = {"place_terrain": ("terrain", "ter"), "place_furniture": ("furniture", "furn")}
TILE_TRANSFORMS = {"set", "translate_ter", "place_ter_furn_transforms", "place_remove_all", "place_rubble"}
PLACEMENT_OVERRIDES = {"place_signs", "place_computers", "place_vendingmachines", "place_toilets", "place_gaspumps"}


def split_row(row):
    if row.isascii():
        return list(row)
    parts = []
    for char in row:
        if parts and wcwidth(char) <= 0:
            parts[-1] += char
        else:
            parts.append(char)
    return parts


def coordinate(value):
    if type(value) is int:
        return value, value
    if isinstance(value, list) and len(value) == 2 and all(type(i) is int for i in value):
        return tuple(sorted(value))
    return None


def _bounds(data):
    x = coordinate(data.get("x"))
    y = coordinate(data.get("y"))
    if x is None or y is None:
        return None
    if "x2" in data or "y2" in data:
        x2 = coordinate(data.get("x2"))
        y2 = coordinate(data.get("y2"))
        if x2 is None or y2 is None:
            return None
        x, y = (min(x[0], x2[0]), max(x[1], x2[1])), (min(y[0], y2[0]), max(y[1], y2[1]))
    return x[0], y[0], x[1], y[1]


def preview(raw, summary, definitions, nested_size):
    obj = raw.get("object")
    if raw.get("method", "json") != "json" or not isinstance(obj, dict):
        return {
            **summary, "width": 0, "height": 0, "cells": [], "placements": [], "metadata": {},
            "warnings": ["This definition has no static JSON mapgen to preview."],
        }
    symbols, warnings, uncertain = resolve_palettes(obj, definitions["palette"])
    kind = summary["kind"]
    fill = obj.get("fill_ter") if kind == "overmap" else None
    fill = fill if isinstance(fill, str) and fill != "t_null" else None
    rows = obj.get("rows")
    global_locks = []
    has_rows = "rows" in obj
    if has_rows:
        if not isinstance(rows, list) or not rows or not all(isinstance(row, str) for row in rows):
            raise ValueError("Mapgen rows must be a nonempty array of strings.")
        rows = [split_row(row) for row in rows]
        if any(not row for row in rows) or len({len(row) for row in rows}) != 1:
            warnings.append("Rows do not form a nonempty rectangle.")
            global_locks.append("Inconsistent row dimensions")
    else:
        size = obj.get("mapgensize", [24, 24]) if kind == "nested" else [24, 24]
        if "size" in obj:
            warnings.append("Nonstandard map size is not interpreted.")
        if not isinstance(size, list) or len(size) != 2 or any(type(n) is not int or not 0 < n <= 256 for n in size):
            raise ValueError("Invalid mapgensize.")
        rows = [["."] * size[0] for _ in range(size[1])]
        if fill is None:
            global_locks.append("No editable row layout or fill terrain")
    width, height = max(map(len, rows)), len(rows)
    if width * height > MAX_CELLS:
        raise ValueError(f"Preview exceeds {MAX_CELLS:,} cells.")
    ids_grid = raw.get("om_terrain")
    expected = [24, 24]
    if kind == "nested":
        expected = obj.get("mapgensize")
    elif isinstance(ids_grid, list) and ids_grid and isinstance(ids_grid[0], list):
        expected = [24 * len(ids_grid[0]), 24 * len(ids_grid)]
    if expected != [width, height]:
        warnings.append(f"Row dimensions {width}×{height} do not match mapgen dimensions {expected}.")
        global_locks.append("Row dimensions do not match the engine's mapgen size")
    if uncertain:
        global_locks.append("Unresolved or dynamic palette")
    if obj.get("predecessor_mapgen"):
        warnings.append("Predecessor mapgen is not rendered.")
        global_locks.append("Map depends on predecessor generation")
    if coordinate(obj.get("rotation", 0)) != (0, 0):
        warnings.append("Showing source orientation; mapgen rotation is not applied.")
    if obj.get("flags"):
        warnings.append("Mapgen flags can alter engine behavior and are preserved.")
        global_locks.append("Mapgen flags may alter edit behavior")

    def warn(cell, message):
        if message not in cell["warnings"]:
            cell["warnings"].append(message)
        cell.setdefault("locked", message)

    cells = []
    nested = []
    counts = {}
    global_transform = False
    distributions = definitions.get("region_settings", {}).get("default", {}).get("terrain_and_furniture", {})
    for y, row in enumerate(rows):
        line = []
        for x, glyph in enumerate((*row, *[""] * (width - len(row)))):
            entry = symbols.get(glyph) if has_rows else None
            cell = {
                "terrain": (entry.terrain or fill) if entry else fill,
                "furniture": entry.furniture if entry else None,
                "symbol": glyph, "placements": list(entry.placements) if entry else [],
                "warnings": [],
            }
            for message in global_locks + (entry.warnings if entry else []):
                warn(cell, message)
            if entry and entry.placements:
                warn(cell, "Symbol carries placements or unsupported behavior")
                for placement in entry.placements:
                    if placement["kind"] == "nested":
                        values = placement["data"] if isinstance(placement["data"], list) else [placement["data"]]
                        nested.extend(((x, y, x, y), data) for data in values)
                    elif placement["kind"] in {"translate", "ter_furn_transforms", "remove_all", "rubble"}:
                        warnings.append(f"Unsupported symbol transformation: {placement['kind']}")
                        global_transform |= placement["kind"] == "translate"
            if has_rows and (
                (cell["terrain"] is None and kind == "overmap")
                or (entry is None and glyph not in {" ", "."})
            ):
                warn(cell, f"Unresolved row symbol {glyph!r}")
            if has_rows and kind == "overmap" and fill is None and entry and not entry.has_terrain:
                warn(cell, f"{glyph!r} lacks a direct terrain mapping and fill terrain")
            line.append(cell)
        cells.append(line)

    def region(bounds):
        x1, y1, x2, y2 = bounds or (0, 0, width - 1, height - 1)
        for y in range(max(0, y1), min(height, y2 + 1)):
            for x in range(max(0, x1), min(width, x2 + 1)):
                yield cells[y][x]

    placements = []
    for key, values in obj.items():
        if key in DISPLAY_FIELDS:
            continue
        if key not in {*OVERRIDES, *MARKERS, *TILE_TRANSFORMS}:
            warnings.append(f"Unsupported mapgen field: {key} (preserved, not previewed)")
            # Unknown positional rules are preserved and protected where they may apply.
            candidates = values if isinstance(values, list) else [values]
            for value in candidates:
                if isinstance(value, dict) and {"x", "y"}.intersection(value):
                    for cell in region(_bounds(value)):
                        warn(cell, f"Unsupported placement: {key}")
            continue
        if not isinstance(values, list):
            warnings.append(f"Invalid placement list: {key}")
            if key not in MARKERS or key == "place_nested":
                for cell in region(None):
                    warn(cell, f"Invalid placement list: {key}")
            continue
        for index, data in enumerate(values):
            if not isinstance(data, dict):
                warnings.append(f"Invalid {key}[{index}]")
                if key not in MARKERS or key == "place_nested":
                    for cell in region(None):
                        warn(cell, f"Invalid placement: {key}")
                continue
            bounds = _bounds(data)
            marker = {"kind": key, "index": index, "data": data}
            placements.append(marker)
            if bounds is None or bounds[0] < 0 or bounds[1] < 0 or bounds[2] >= width or bounds[3] >= height:
                warnings.append(f"Invalid or out-of-bounds coordinates: {key}[{index}]")
            if bounds:
                for cell in region(bounds):
                    cell["placements"].append(marker)
            if key == "place_nested":
                nested.append((bounds, data))
            if key in OVERRIDES or key in TILE_TRANSFORMS or key in PLACEMENT_OVERRIDES:
                layer, member = OVERRIDES.get(key, ("", ""))
                tile = data.get(member)
                deterministic = (
                    layer and bounds and bounds[:2] == bounds[2:]
                    and isinstance(tile, str) and set(data) <= {"x", "y", member, "repeat"}
                    and coordinate(data.get("repeat", 1)) == (1, 1)
                )
                for cell in region(None if key == "translate_ter" else bounds):
                    if deterministic and tile not in {"t_null", "f_null"}:
                        cell[layer] = tile
                    warn(cell, f"{'Explicit' if deterministic else 'Unsupported or randomized'} rule: {key}")
                if not deterministic:
                    warnings.append(f"{key}[{index}] is preserved but not simulated.")
    for bounds, data in nested:
        size = nested_size(data)
        if bounds and size:
            x1, y1, x2, y2 = bounds
            footprint = (x1, y1, x2 + size[0] - 1, y2 + size[1] - 1)
        else:
            footprint = None
        for cell in region(footprint):
            warn(cell, "Nested generation footprint is not simulated")
    for row in cells:
        for cell in row:
            if global_transform:
                warn(cell, "A row symbol can trigger a map-wide terrain translation")
            for layer in ("terrain", "furniture"):
                tile = cell[layer]
                if tile and tile not in definitions[layer]:
                    warn(cell, f"Unknown {layer} ID: {tile}")
                if tile in distributions.get(layer, {}):
                    cell["warnings"].append(f"Representative weighted {layer} placeholder")
            for message in cell["warnings"]:
                counts[message] = counts.get(message, 0) + 1
    return {
        **summary, "width": width, "height": height, "cells": cells, "placements": placements,
        "warnings": [*dict.fromkeys(warnings), *(f"{message} ({count} cells)" for message, count in counts.items())],
        "metadata": {
            **{key: value for key, value in raw.items() if key != "object"},
            **{key: obj[key] for key in ("palettes", "fill_ter", "rotation", "mapgensize") if key in obj},
        },
    }
