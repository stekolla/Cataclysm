"""Resolve declared overmap floors and preview a subset of update mapgen."""

from collections import defaultdict
import re

from .mapgen import coordinate

OMT_SIZE = 24
DIRECTIONS = {"north", "east", "south", "west"}


def _cell_ids(cell):
    return cell if isinstance(cell, list) else [cell]


def _point(value):
    if isinstance(value, list) and len(value) == 3 and all(type(n) is int for n in value):
        return tuple(value)
    return None


def _append_special(specials, ident, origin, ancestors, entries, warnings):
    raw = specials.get(ident)
    if ident in ancestors:
        warnings.append(f"Recursive nested special {ident} was skipped.")
    elif raw is None:
        warnings.append(f"Unknown overmap special {ident}.")
    elif raw.get("subtype", "fixed") != "fixed" or not isinstance(raw.get("overmaps"), list):
        warnings.append(f"{ident} has no fixed overmap layout; assemble its segments manually.")
    else:
        for entry in raw["overmaps"]:
            point = _point(entry.get("point")) if isinstance(entry, dict) else None
            terrain = entry.get("overmap") if point is not None else None
            if not isinstance(terrain, str):
                warnings.append(f"{ident} contains an invalid overmap entry.")
                continue
            entries.append((tuple(a + b for a, b in zip(origin, point)), terrain))
        nested_entries = raw.get("place_nested", [])
        if not isinstance(nested_entries, list):
            warnings.append(f"{ident} contains an invalid nested overmap special list.")
            return
        for entry in nested_entries:
            point = _point(entry.get("point")) if isinstance(entry, dict) else None
            nested = entry.get("special") if point is not None else None
            if not isinstance(nested, str):
                warnings.append(f"{ident} contains an invalid nested overmap special.")
                continue
            offset = tuple(a + b for a, b in zip(origin, point))
            _append_special(specials, nested, offset, (*ancestors, ident), entries, warnings)


def locations(repo, q=""):
    specials = repo.definitions.get("overmap_special", {})
    terms = q.casefold().replace("_", " ").split()
    result = []
    for ident in sorted(specials):
        if not all(term in ident.casefold().replace("_", " ") for term in terms):
            continue
        entries = []
        _append_special(specials, ident, (0, 0, 0), (), entries, [])
        if entries:
            result.append({"id": ident, "floors": sorted({point[2] for point, _ in entries})})
    return result


def site_roles(repo, ident):
    result = defaultdict(set)
    site = repo.definitions["overmap_special"][ident]
    declared = {_point(entry.get("point")) for entry in site.get("overmaps", [])}
    for anchor in site.get("site_anchors", []):
        if "role" not in anchor:
            continue
        role, square = anchor["role"], anchor.get("square")
        tile = _point(anchor.get("omt"))
        if (not isinstance(role, str) or not re.fullmatch(r"[a-z][a-z0-9_]*", role)
                or tile is None or tile not in declared or not isinstance(square, list) or len(square) != 2
                or any(type(n) is not int or not 0 <= n < OMT_SIZE for n in square)):
            raise ValueError(f"{ident}: invalid site role anchor {anchor.get('id')!r}.")
        result[role].add((tile[0] * OMT_SIZE + square[0], tile[1] * OMT_SIZE + square[1], tile[2]))
    return dict(result)


def map_locations(repo, doc):
    """Find exact instances of an authored map in resolvable fixed locations."""
    specials = repo.definitions.get("overmap_special", {})
    ids = set(doc["ids"])
    for ident in sorted(specials):
        entries = []
        _append_special(specials, ident, (0, 0, 0), (), entries, [])
        floors = {point[2] for point, terrain in entries if terrain in ids or terrain.removesuffix("_north") in ids}
        for z in sorted(floors):
            for segment in location(repo, ident, z)["segments"]:
                if segment["key"] == doc["key"]:
                    yield ident, z, segment


def _map_index(repo, wanted, warnings):
    by_id = defaultdict(list)
    for summary in repo.maps(limit=1_000_000):
        if summary["kind"] != "overmap" or wanted.isdisjoint(summary["ids"]):
            continue
        try:
            raw = repo.raw_map(summary["key"])
        except (ValueError, OSError) as exc:
            warnings.append(f"Could not read {summary['id']}: {exc}")
            for ident in summary["ids"]:
                by_id[ident].append((summary, None, 0, 0))
            continue
        weight = raw.get("weight", 1000)
        if raw.get("disabled") or (type(weight) is int and weight <= 0):
            continue
        terrain = raw.get("om_terrain")
        if isinstance(terrain, list) and terrain and isinstance(terrain[0], list):
            cols = len(terrain[0])
            if not cols or not all(
                isinstance(row, list) and len(row) == cols
                and all(_cell_ids(cell) and all(isinstance(t, str) and t for t in _cell_ids(cell)) for cell in row)
                for row in terrain
            ):
                warnings.append(f"{summary['id']} has an invalid mapgen grid.")
                for ident in summary["ids"]:
                    by_id[ident].append((summary, None, 0, 0))
                continue
            for y, row in enumerate(terrain):
                for x, cell in enumerate(row):
                    for ident in _cell_ids(cell):
                        by_id[ident].append((summary, terrain, x, y))
        else:
            for ident in dict.fromkeys(summary["ids"]):
                by_id[ident].append((summary, [[ident]], 0, 0))
    return by_id


def _terrain_id(ident, terrains, maps):
    base, _, direction = ident.rpartition("_")
    if ident not in terrains and direction in DIRECTIONS and (base in terrains or base in maps):
        return base, direction
    return ident, "north"


def location(repo, ident, z):
    specials = repo.definitions.get("overmap_special", {})
    terrains = repo.definitions.get("overmap_terrain", {})
    if ident not in specials:
        raise ValueError(f"Unknown overmap special: {ident}")
    entries, warnings = [], []
    _append_special(specials, ident, (0, 0, 0), (), entries, warnings)
    if not any(floor == z for (_, _, floor), _ in entries):
        if not warnings:
            warnings.append(f"{ident} does not declare floor {z}.")
        return {"segments": [], "warnings": warnings}

    declared = defaultdict(list)
    for (x, y, floor), terrain in entries:
        if floor == z:
            declared[x, y].append(terrain)
    ids = {terrain for values in declared.values() for terrain in values}
    maps = _map_index(repo, ids | {ident.rpartition("_")[0] for ident in ids}, warnings)

    resolved = {}
    for point, values in declared.items():
        if len(values) != 1:
            warnings.append(f"Overlapping overmap entries at {point}; skipped.")
            continue
        terrain, direction = _terrain_id(values[0], terrains, maps)
        if direction != "north":
            warnings.append(f"{values[0]} at {point} is rotated; skipped.")
            continue
        if len(maps[terrain]) != 1 or terrains.get(terrain, {}).get("mapgen"):
            reason = "Ambiguous mapgen variants" if maps[terrain] else "No indexed mapgen"
            warnings.append(f"{reason} for {values[0]} at {point}; skipped.")
            continue
        resolved[point] = terrain

    segments = {}
    invalid = set()
    for (x, y), terrain in sorted(resolved.items(), key=lambda entry: entry[0][::-1]):
        summary, grid, dx, dy = maps[terrain][0]
        x0, y0 = x - dx, y - dy
        key = summary["key"]
        signature = (key, x0, y0)
        if signature in segments or signature in invalid:
            continue
        if grid is None or any(
            resolved.get((x0 + col, y0 + row)) not in _cell_ids(expected)
            for row, values in enumerate(grid)
            for col, expected in enumerate(values)
        ):
            warnings.append(f"{summary['id']} at {(x0, y0)} does not match its full mapgen grid; skipped.")
            invalid.add(signature)
            continue
        try:
            raw = repo.raw_map(key)
            obj = raw.get("object")
            if (
                raw.get("method", "json") != "json"
                or not isinstance(obj, dict)
                or coordinate(obj.get("rotation", 0)) != (0, 0)
            ):
                warnings.append(f"{summary['id']} has nonstatic mapgen or rotation; skipped.")
                invalid.add(signature)
                continue
            doc = repo.document(key)
            valid_size = (doc["width"], doc["height"]) == (
                OMT_SIZE * len(grid[0]), OMT_SIZE * len(grid)
            )
        except (ValueError, OSError):
            valid_size = False
        if not valid_size:
            warnings.append(f"{summary['id']} does not preview at its declared grid size; skipped.")
            invalid.add(signature)
            continue
        segments[signature] = {
            "key": key, "x": x0 * OMT_SIZE, "y": y0 * OMT_SIZE, "label": summary["id"],
        }
    return {"segments": list(segments.values()), "warnings": warnings}


def _fixed(value):
    bounds = coordinate(value)
    if bounds is not None and bounds[0] == bounds[1]:
        return bounds[0]
    return None


def _line(x, y, x2, y2):
    """Match draw_line's Bresenham tie-breaking after the engine sorts both endpoints."""
    yield x, y
    dx, dy = x2 - x, y2 - y
    if dx == dy:
        yield from zip(range(x + 1, x2 + 1), range(y + 1, y2 + 1))
    else:
        steep = dy > dx
        major, end, minor = (y, y2, x) if steep else (x, x2, y)
        run, rise = max(dx, dy), min(dx, dy)
        error = 0
        for major in range(major + 1, end + 1):
            if error > 0:
                minor += 1
                error -= run
            error += rise
            yield (minor, major) if steep else (major, minor)


def _flag(definitions, ident, flag, seen=()):
    if ident in seen or ident not in definitions:
        return None
    raw = definitions[ident]
    if flag in raw.get("delete", {}).get("flags", []):
        return False
    if flag in raw.get("extend", {}).get("flags", []):
        return True
    if "flags" in raw:
        return flag in raw["flags"]
    parent = raw.get("copy-from")
    return _flag(definitions, parent, flag, (*seen, ident)) if parent else False


def _update_operations(obj, warnings):
    # Setmap runs first in definition order; terrain and furniture placements are separate phases.
    for field in ("set", "place_terrain", "place_furniture"):
        values = obj.get(field, [])
        if not isinstance(values, list):
            warnings.append(f"Unsupported {field}; expected an array.")
            continue
        for index, raw in enumerate(values):
            label = f"{field}[{index}]"
            if not isinstance(raw, dict):
                warnings.append(f"{label}: malformed operation; skipped.")
                continue
            if field == "set":
                shapes = raw.keys() & {"point", "set", "line", "square"}
                if len(shapes) != 1:
                    warnings.append(f"{label}: unrecognized operation; skipped.")
                    continue
                shape = next(iter(shapes))
                layer, tile = raw[shape], raw.get("id")
                keys = {shape, "id", "x", "y", "chance", "repeat", "//"}
                if shape in {"line", "square"}:
                    keys |= {"x2", "y2"}
            else:
                shape = "point"
                layer = field.removeprefix("place_")
                tile_field = "ter" if layer == "terrain" else "furn"
                tile = raw.get(tile_field)
                keys = {tile_field, "x", "y", "repeat", "//"}
            repeat = _fixed(raw.get("repeat", 1))
            if (
                layer not in ("terrain", "furniture")
                or not isinstance(tile, str)
                or raw.keys() - keys
                or type(raw.get("chance", 1)) is not int
                or raw.get("chance", 1) != 1
                or repeat is None
                or repeat < 0
            ):
                warnings.append(f"{label}: randomized or unsupported operation; skipped.")
                continue
            if repeat == 0:
                continue
            x, y = _fixed(raw.get("x")), _fixed(raw.get("y"))
            x2, y2 = (_fixed(raw.get("x2")), _fixed(raw.get("y2"))) if shape in {
                "line", "square"
            } else (x, y)
            if None in (x, y, x2, y2):
                warnings.append(f"{label}: coordinates are missing or not fixed; skipped.")
                continue
            yield label, field, layer, tile, shape, sorted((x, x2)), sorted((y, y2))


def overlay(repo, key, revision, changes, update, origin=(0, 0)):
    """Return in-memory cell changes with deterministic parts of an update layered on top."""
    warnings = list(repo.validate(key, revision, changes)["warnings"])
    base = repo.document(key)
    if base["revision"] != revision:
        raise ValueError("The source revision changed; reload the map before previewing an update.")
    if base.get("kind") == "update" or not (base["width"] and base["height"]):
        raise ValueError("An update needs an existing static base map.")
    raw = repo.raw_map(repo.resolve(update))
    if "update_mapgen_id" not in raw:
        raise ValueError("The overlay must be an update_mapgen definition.")
    obj = raw.get("object")
    if raw.get("method", "json") != "json" or not isinstance(obj, dict):
        return {"changes": changes, "warnings": [*warnings, "Unsupported update mapgen method."]}
    ox, oy = origin
    if not (
        type(ox) is type(oy) is int
        and 0 <= ox < base["width"] and 0 <= oy < base["height"]
        and ox % OMT_SIZE == 0 and oy % OMT_SIZE == 0
    ):
        raise ValueError("Update preview origin must be an in-bounds overmap tile corner.")
    width, height = min(OMT_SIZE, base["width"] - ox), min(OMT_SIZE, base["height"] - oy)
    if (width, height) != (base["width"], base["height"]):
        warnings.append(f"Updates target one overmap tile; preview origin: source ({ox}, {oy}).")
    for field in sorted(obj.keys() - {"set", "place_terrain", "place_furniture", "flags", "//"}):
        warnings.append(f"Update field {field} is not previewed.")
    flags = obj.get("flags", [])
    if flags:
        warnings.append("Update flags and non-tile side effects are not fully previewed.")
    flags = flags if isinstance(flags, list) else []

    merged = {}
    for change in changes:
        point = change["x"], change["y"]
        merged.setdefault(point, {"x": point[0], "y": point[1]}).update(change)
    for label, field, layer, tile, shape, (x, x2), (y, y2) in _update_operations(obj, warnings):
        if not (0 <= x <= x2 < width and 0 <= y <= y2 < height):
            warnings.append(f"{label}: operation extends outside the target tile; skipped.")
            continue
        null_id = "t_null" if layer == "terrain" else "f_null"
        definitions = repo.definitions.get(layer, {})
        if tile == null_id and field != "set":
            continue  # The place_ mapgen pieces treat null IDs as no-ops.
        if tile != null_id and tile not in definitions:
            warnings.append(f"{label}: unknown {layer} {tile}; skipped.")
            continue
        if layer == "terrain" and tile == "t_null":
            warnings.append(f"{label}: null terrain is not previewed.")
            continue
        clears_furniture = False
        if field == "place_terrain":
            wall = _flag(definitions, tile, "WALL")
            clears_furniture = wall or "ERASE_ALL_BEFORE_PLACING_TERRAIN" in flags
            if wall is None and not clears_furniture:
                warnings.append(f"{label}: unresolved terrain flags; furniture side effects omitted.")
        points = _line(x, y, x2, y2) if shape == "line" else (
            (col, row) for row in range(y, y2 + 1) for col in range(x, x2 + 1)
        )
        for x, y in points:
            point = x + ox, y + oy
            target = merged.setdefault(point, {"x": point[0], "y": point[1]})
            target[layer] = None if tile == "f_null" else tile
            if clears_furniture:
                target["furniture"] = None
    return {"changes": list(merged.values()), "warnings": warnings}
