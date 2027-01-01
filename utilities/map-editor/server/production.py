"""Prepare and apply reviewed production changes for fixed locations."""

import difflib
import json
import os
import re
import shutil
import subprocess
import tempfile
from collections import defaultdict
from contextlib import contextmanager
from pathlib import Path
from types import SimpleNamespace
from zipfile import ZipFile, is_zipfile

from .design import OMT_SIZE, rotate
from .generation_content import fingerprint, native_tiles, validate_content
from .mapgen import TILE_TRANSFORMS, split_row
from .palettes import resolve_palettes
from .repository import ConflictError, Repository, digest, entries, ids, json_paths, mapgen_reuse
from .source import JsonSource

MODES = ("new", "refresh", "renovate", "rebuild")
DIRECTIONS = ("north", "east", "south", "west")
NATIVE_TYPES = {"mapgen", "overmap_special", "overmap_terrain"}
PLAN_OBJECT_KEYS = {
    "rows", "terrain", "furniture", "sealed_item", "place_nested", "place_fields",
    "place_vehicles", "place_monsters", "place_monster", "place_items", "place_item",
    "place_npcs", "place_loot", "place_furniture", "place_terrain", "place_toilets",
}
LAYOUT_FIELDS = ("access_openings", "frontage")
SPECIAL_FIELDS = {
    "locations", "occurrences", "city_distance", "city_sizes", "flags", "rotate", "connections",
}


def _encode(value):
    return (json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + "\n").encode()


def _id(ident):
    if not isinstance(ident, str) or not re.fullmatch(r"[a-zA-Z0-9_][a-zA-Z0-9_ -]*", ident):
        raise ValueError(f"Invalid native ID: {ident!r}.")
    return ident


def read_draft(path):
    """Read a single construction mapgen export or the designer's evaluation bundle."""
    if not is_zipfile(path):
        return {"native": json.loads(path.read_bytes())}
    with ZipFile(path) as archive:
        names = archive.namelist()
        maps = [name for name in names if name.startswith("generated_") and name.endswith(".json") and "/" not in name]
        if len(maps) != 1:
            raise ValueError("The export needs one ready construction mapgen file.")
        result = {"native": json.loads(archive.read(maps[0]))}
        if "validation.json" in names:
            result["validation"] = json.loads(archive.read("validation.json"))
        return result


def _fixed(site):
    if (site.get("subtype", "fixed") != "fixed" or "BLOB" in site.get("flags", ())
            or site.get("place_nested") or not site.get("overmaps")):
        raise ValueError("Production integration requires a fixed special with explicit overmap members.")
    result = {}
    for member in site["overmaps"]:
        point = _point(member.get("point"), 3)
        if point in result:
            raise ValueError(f"Duplicate placement tile {point}.")
        result[point] = member
    return result


def _point(value, size):
    if not isinstance(value, (tuple, list)) or len(value) != size or any(type(v) is not int for v in value):
        raise ValueError(f"Expected a {size}-dimensional integer position, got {value!r}.")
    return tuple(value)


def _base(terrain, defined):
    if terrain in defined:
        return terrain
    base, _, direction = terrain.rpartition("_")
    return base if direction in DIRECTIONS else terrain


def _oriented(terrain, old, new):
    return new + terrain[len(old):]


def _map_ids(mapgen):
    return set(ids(mapgen.get("om_terrain", [])))


def _sources(root):
    result = {}
    for path in json_paths([root / "data/json"], include_special=True):
        if path.resolve() != path:
            raise ValueError(f"Production source must be a regular checkout file: {path}.")
        raw = path.read_bytes()
        values = entries(json.loads(raw))
        result[path] = raw, values
    return result


def _matching(sources, kind):
    return [(path, i, entry) for path, (_, values) in sources.items() for i, entry in enumerate(values)
            if isinstance(entry, dict) and entry.get("type") == kind]


def _terrain_index(records, *, allow_unrelated_duplicates=False):
    result = {}
    for path, i, entry in records:
        for ident in ids(entry.get("id", [])):
            if ident in result:
                if not allow_unrelated_duplicates:
                    raise ValueError(f"Overmap terrain ID is ambiguous: {ident}.")
                result[ident] = None
            else:
                result[ident] = path, i, entry
    return result


def _grid(value):
    if isinstance(value, list) and value and isinstance(value[0], list):
        return value
    return [[value]]


def _grid_points(value, by_id):
    return {(x, y): by_id[cell] for y, row in enumerate(_grid(value)) for x, cell in enumerate(row)}


def _native_cells(recipes, by_id, palettes):
    result = {}
    for recipe in recipes:
        grid = _grid_points(recipe["om_terrain"], by_id)
        obj = recipe.get("object", {})
        if obj.keys() & (TILE_TRANSFORMS | {"place_terrain", "predecessor_mapgen", "rotation"}):
            raise ValueError("A native layout transform prevents checking terrain preservation automatically.")
        symbols, _, uncertain = resolve_palettes(obj, palettes)
        fill = obj.get("fill_ter")
        if rows := obj.get("rows"):
            rows = [split_row(row) for row in rows]
        elif isinstance(fill, str):
            rows = [[""] * OMT_SIZE] * OMT_SIZE
        else:
            raise ValueError("A mapgen without rows or fill terrain cannot establish terrain preservation.")
        for (gx, gy), point in grid.items():
            if point in result:
                raise ValueError(f"Cannot reconcile multiple recipes for placement tile {point}.")
            glyphs = [symbol for row in rows[gy * OMT_SIZE:(gy + 1) * OMT_SIZE]
                      for symbol in row[gx * OMT_SIZE:(gx + 1) * OMT_SIZE]]
            definitions = [symbols.get(glyph) for glyph in glyphs]
            if uncertain or any(symbol and any("terrain mapping" in warning for warning in symbol.warnings)
                                for symbol in definitions):
                raise ValueError(f"The terrain palette at {point} has multiple possible outcomes.")
            cells = tuple((symbol and symbol.terrain) or fill for symbol in definitions)
            if len(cells) != OMT_SIZE**2 or any(not isinstance(cell, str) for cell in cells):
                raise ValueError(f"Terrain preservation needs complete explicit terrain at placement tile {point}.")
            result[point] = cells
    return result


def _preserve_native_fields(recipes, previous, old_points, new_points, palettes):
    """Carry supplementary mapgen fields forward when the recipe's coordinate frame is stable."""
    by_grid = {}
    for recipe in recipes:
        grid = _grid_points(recipe["om_terrain"], new_points)
        by_grid[tuple(grid.values())] = recipe
    for old in previous:
        obj = old.get("object")
        if not isinstance(obj, dict):
            raise ValueError("Replacing a non-JSON mapgen needs a manual integration.")
        old_grid = _grid_points(old["om_terrain"], old_points)
        symbols, _, uncertain = resolve_palettes(obj, palettes)
        used_glyphs = {glyph for row in obj.get("rows", []) for glyph in split_row(row)}
        swappable = {"items", "item", "monster", "monsters", "sealed_item"}
        if uncertain or any(placement["kind"] not in swappable for glyph, symbol in symbols.items() if glyph in used_glyphs
                            for placement in symbol.placements):
            raise ValueError("A mapgen palette carries supplemental behavior. Reconcile it before replacing.")
        extra = obj.keys() - PLAN_OBJECT_KEYS - {"palettes", "mapping", "fill_ter", "mapgensize", *swappable}
        metadata = old.keys() - {"method", "object", "om_terrain", "type"}
        new = by_grid.get(tuple(old_grid.values()))
        if not new:
            if extra or metadata:
                raise ValueError("A regrouped mapgen contains supplemental native fields; reconcile it before replacing.")
            continue
        for key in metadata:
            new.setdefault(key, old[key])
        for key in extra:
            if key in {"rotation", "predecessor_mapgen", "set", "translate_ter", "copy_from"} or len(key) == 1:
                raise ValueError(f"Reconcile the native mapgen field {key!r} before replacing.")
            new["object"].setdefault(key, obj[key])


def _access_cells(terrains, old_at, old):
    edges = {
        "north": lambda n: (n, 0), "south": lambda n: (n, OMT_SIZE - 1),
        "west": lambda n: (0, n), "east": lambda n: (OMT_SIZE - 1, n),
    }
    for point, ident in old_at.items():
        for opening in terrains[ident][2].get("access_openings", []):
            start, end = opening["range"]
            for offset in range(start, end + 1):
                yield point, edges[opening["side"]](offset)
    for anchor in old.get("site_anchors", []):
        if anchor.get("role") in {"public_access", "staff_access"} and "square" in anchor:
            yield tuple(anchor["omt"]), tuple(anchor["square"])


def _mentions(value, targets):
    if isinstance(value, str):
        return {value} & targets
    if isinstance(value, dict):
        values = [*value, *value.values()]
    elif isinstance(value, list):
        values = value
    else:
        return set()
    return set().union(*(_mentions(child, targets) for child in values))


def _related_ids(terrains):
    return set(terrains) | {f"{ident}_{direction}" for ident in terrains for direction in DIRECTIONS}


def _references(root, data, removed, owned):
    if not removed:
        return
    sought = _related_ids(removed)
    references = []
    for path, (_, values) in data.items():
        for i, entry in enumerate(values):
            if (path, i) not in owned and (matches := _mentions(entry, sought)):
                references.append(f"{path.relative_to(root)}: {', '.join(sorted(matches))}")
    pattern = re.compile(r'(?<=")(?:' + "|".join(map(re.escape, sorted(sought))) + r')(?="|_)')
    for directory, suffix in (("src", "*.cpp"), ("src", "*.h"), ("data", "*.lua")):
        for path in (root / directory).rglob(suffix):
            if match := pattern.search(path.read_text(encoding="utf-8", errors="replace")):
                references.append(f"{path.relative_to(root)}: {match.group()}")
    if references:
        raise ValueError("Removed or shared terrain has unresolved references: " + "; ".join(references[:8]))


def _bind_anchors(site, old, candidates, overrides, objectives):
    bound = {a["id"]: a.copy() for a in old.get("site_anchors", ())}
    for anchor in (*candidates, *overrides):
        ident = _id(anchor["id"])
        if ident in bound and "role" in bound[ident]:
            anchor = {"role": bound[ident]["role"], **anchor}
            if anchor["role"] != bound[ident]["role"]:
                raise ValueError(f"Existing anchor {ident} must retain its role.")
        bound[ident] = anchor.copy()

    seen = set()
    for objective in objectives:
        ident = _id(objective["id"])
        kind = objective["kind"]
        x, y, z = _point(objective["at"], 3)
        fixture = objective.get("fixture")
        if (ident in seen or kind not in {"retrieval", "inspection", "records_access", "activation"}
                or not isinstance(fixture, str) or not fixture.startswith(("f_", "t_"))):
            raise ValueError(f"Invalid quest objective {ident!r}; specify a unique ID, kind and fixture.")
        if kind == "retrieval" and not objective.get("item"):
            raise ValueError(f"Retrieval objective {ident!r} needs an expected item.")
        seen.add(ident)
        ox, sx = divmod(x, OMT_SIZE)
        oy, sy = divmod(y, OMT_SIZE)
        bound[ident] = {**bound.get(ident, {}), "id": ident, "omt": [ox, oy, z], "square": [sx, sy]}

    points = _fixed(site)
    for anchor in bound.values():
        if _point(anchor.get("omt"), 3) not in points:
            raise ValueError(f"Anchor {anchor['id']!r} names a removed tile; move the anchor explicitly.")
        if "square" in anchor and not all(0 <= n < OMT_SIZE for n in _point(anchor["square"], 2)):
            raise ValueError(f"Anchor {anchor['id']!r} has an invalid map square.")
    if bound:
        site["site_anchors"] = list(bound.values())


def _formatter(root):
    directory = Path(os.environ.get("CATA_JSON_FORMAT_BUILD_DIR", "out/build/json-format"))
    program = root / directory / "scripts/format/json_formatter"
    return program if program.is_file() and os.access(program, os.X_OK) else None


def _format(program, value):
    try:
        result = subprocess.run([program], input=_encode(value), capture_output=True, check=True, timeout=30)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
        raise ValueError("The native JSON formatter failed while formatting the production patch.") from error
    if json.loads(result.stdout) != value:
        raise ValueError("The native JSON formatter changed the production definitions.")
    return result.stdout


def _rewrite(raw, changes, additions, formatter):
    """Keep untouched top-level entries byte-identical inside the enclosing array."""
    if raw is None:
        source = JsonSource("[\n]\n")
    else:
        source = JsonSource(raw.decode("utf-8"))
    if source.text[source.root] == "{":
        assert not additions and changes.keys() == {0} and changes[0] is not None
        if formatter:
            return _format(formatter, changes[0])
        return (source.encode(changes[0], "", multiline=True) + source.eol).encode()
    edited = [value for value in changes.values() if value is not None] + list(additions)
    if formatter and edited:
        formatted = JsonSource(_format(formatter, edited).decode().replace("\n", source.eol))
        pieces, _ = formatted.members(formatted.root)
        rendered = iter(formatted.text[start:end] for start, end, _ in pieces.values())
    else:
        rendered = iter(source.encode(entry, "  ", multiline=True) for entry in edited)
    per_index = {index: next(rendered) for index, entry in changes.items() if entry is not None}
    members, _ = source.members(source.root)
    result = []
    for i, (start, end, _) in members.items():
        if i not in changes:
            result.append(source.text[start:end])
        elif changes[i] is not None:
            result.append(per_index[i])
    result.extend(rendered)
    if not result:
        return b"[]\n"
    eol = source.eol
    return ("[" + eol + "  " + ("," + eol + "  ").join(result) + eol + "]" + eol).encode()


def _catalog(root, sources, ident, update):
    if update is None:
        return None
    path = root / "data/json/regional_map_settings.json"
    (_, values) = sources[path]
    (i, record), = [(i, record) for i, record in enumerate(values)
                    if record.get("type") == "region_settings" and record.get("id") == "default" and "city" in record]
    old_city = record["city"]
    catalog = old_city.get("catalog", {})
    entry = {**catalog.get(ident, {}), **update}
    if entry.get("family") not in old_city.get("families", {}):
        raise ValueError(f"Unknown settlement family for {ident}: {entry.get('family')!r}.")
    raw = sources[path][0]
    document = JsonSource(raw.decode())
    key = (i, "city", "catalog") if raw.lstrip().startswith(b"[") else ("city", "catalog")
    if ident in catalog:
        document.replace((*key, ident), entry)
    else:
        document.add(key, {ident: entry})
    return path, {"before": raw.decode(), "after": document.finish()}


def prepare(root, draft, config, *, inputs=None):
    """Plan a production diff with stable IDs. No source files are changed."""
    from .playcheck import required_checks

    root = Path(root).resolve()
    if not isinstance(draft, dict) or not isinstance(config, dict):
        raise ValueError("Production draft and configuration must be JSON objects.")
    mode, ident = config["mode"], _id(config["id"])
    if mode not in MODES:
        raise ValueError(f"Unknown production mode: {mode!r}.")
    if config.keys() - {"mode", "id", "terrain_ids", "placement", "catalog", "anchors", "objectives", "brief_features"}:
        raise ValueError("Unsupported production configuration field.")
    if blockers := draft.get("validation", {}).get("blockers"):
        raise ValueError("Construction has unresolved requirements: " + "; ".join(map(str, blockers)))
    source = draft["native"]
    if not isinstance(source, list) or any(
        not isinstance(entry, dict) or entry.get("type") not in NATIVE_TYPES for entry in source
    ):
        raise ValueError("Supply a fixed construction export containing only its native definitions.")
    found = [d for d in source if d["type"] == "overmap_special"]
    if len(found) != 1:
        raise ValueError("Supply exactly one fixed overmap special.")
    candidate = found[0]
    candidate_tiles = _fixed(candidate)
    terrain_defs = _terrain_index([(None, i, d) for i, d in enumerate(source) if d["type"] == "overmap_terrain"])
    new_at = {point: _base(member["overmap"], terrain_defs) for point, member in candidate_tiles.items()}
    if len(set(new_at.values())) != len(new_at) or set(new_at.values()) != terrain_defs.keys():
        raise ValueError("The draft needs one dedicated terrain ID per placement tile.")
    if any(member.get("overmap_variants") for member in candidate_tiles.values()):
        raise ValueError("Add new weighted variants through a separate native integration.")
    sources = _sources(root)
    terrains = _terrain_index(_matching(sources, "overmap_terrain"), allow_unrelated_duplicates=True)
    matches = [record for record in _matching(sources, "overmap_special") if record[2]["id"] == ident]
    if (mode == "new" and matches) or (mode != "new" and len(matches) != 1):
        raise ValueError(f"{mode} requires {'an unused ID' if mode == 'new' else 'one existing special'}: {ident}.")
    if mode == "new" and not re.fullmatch(r"[a-z][a-z0-9_]{2,43}", ident):
        raise ValueError("New production IDs use lowercase letters, digits and underscores.")
    old_path, old_slot, old = matches[0] if matches else (None, None, {})
    old_tiles = _fixed(old) if old else {}
    old_at = {point: _base(member["overmap"], terrains) for point, member in old_tiles.items()}
    if len(set(old_at.values())) != len(old_at) or set(old_at.values()) - terrains.keys():
        raise ValueError("The old site's base terrain is reused across cells or lacks a unique definition.")
    if mode in {"refresh", "renovate"} and old_tiles.keys() != candidate_tiles.keys():
        raise ValueError(f"{mode} must preserve the footprint and all floors.")
    remap = config.get("terrain_ids", {})
    if remap.keys() - terrain_defs.keys():
        raise ValueError("Explicit terrain IDs must select draft terrain IDs.")
    replacement_ids = {
        draft_id: _id(remap.get(draft_id, old_at.get(point, draft_id.replace(candidate["id"], ident, 1))))
        for point, draft_id in new_at.items()
    }
    if len(set(replacement_ids.values())) != len(replacement_ids):
        raise ValueError("Each production placement tile needs its own base terrain ID.")
    existing_ids = set(old_at.values())
    retained = set(replacement_ids.values())
    if any(terrains[terrain] is None for terrain in existing_ids):
        raise ValueError("An existing production terrain ID has multiple definitions.")
    if retained & terrains.keys() - existing_ids:
        raise ValueError("A replacement would overwrite terrain owned by another site.")
    if mode in {"refresh", "renovate"} and any(replacement_ids[new_at[p]] != old_at[p] for p in old_at):
        raise ValueError(f"{mode} must preserve existing terrain IDs at their placement tiles.")
    variants = set()
    for point, member in old_tiles.items():
        if member.get("overmap_variants") and (point not in new_at or replacement_ids[new_at[point]] != old_at[point]):
            raise ValueError(f"The weighted alternatives at {point} require an explicit native reconciliation.")
        variants.update(_base(alternative, terrains) for alternative, _ in member.get("overmap_variants", []))

    changes, additions = defaultdict(dict), defaultdict(list)
    target = root / "data/json/mapgen" / f"production_{ident.replace(' ', '_')}.json"
    if target.exists() and mode == "new":
        raise ConflictError(f"Production destination already exists: {target.relative_to(root)}.")
    owned = {(old_path, old_slot)} if old else set()
    previous, previous_records, alternative_recipes = [], [], []
    for path, i, recipe in _matching(sources, "mapgen"):
        recipe_ids = _map_ids(recipe)
        if recipe_ids & variants:
            alternative_recipes.append(recipe)
        if recipe_ids & existing_ids:
            if recipe_ids - existing_ids:
                raise ValueError(f"The site shares a mapgen recipe with other terrain: {path.relative_to(root)}.")
            previous.append(recipe)
            previous_records.append((path, i))
            owned.add((path, i))
    for path, i, special in _matching(sources, "overmap_special"):
        if (path, i) not in owned and _mentions(special, _related_ids(existing_ids)):
            raise ValueError(f"Another special shares this site's terrain: {special['id']!r}.")

    recipes = [{**d, "object": dict(d["object"])} for d in source if d["type"] == "mapgen"]
    source_ids = [ident for recipe in recipes for ident in ids(recipe["om_terrain"])]
    if len(source_ids) != len(set(source_ids)) or set(source_ids) != terrain_defs.keys():
        raise ValueError("Each draft terrain needs one owned mapgen recipe.")
    previous_ids = [ident for recipe in previous for ident in ids(recipe["om_terrain"])]
    if len(set(previous_ids)) != len(previous_ids):
        raise ValueError("Multiple weighted base recipes require an explicit native reconciliation.")
    palettes = {name: definition for _, _, definition in _matching(sources, "palette")
                for name in ids(definition.get("id", []))}
    access_cells = list(_access_cells(terrains, old_at, old)) if mode == "renovate" else []
    if mode == "refresh" or access_cells:
        old_cells = _native_cells(previous, {value: point for point, value in old_at.items()}, palettes)
        new_cells = _native_cells(recipes, {value: point for point, value in new_at.items()}, palettes)
        if mode == "refresh" and old_cells != new_cells:
            raise ValueError("Refresh must preserve all terrain. Use renovate for geometry changes.")
        for point, (x, y) in access_cells:
            offset = y * OMT_SIZE + x
            if old_cells[point][offset] != new_cells[point][offset]:
                raise ValueError(f"Renovate must preserve the physical exterior opening at {point}, square {(x, y)}.")

    if previous:
        _preserve_native_fields(recipes, previous,
                                {value: point for point, value in old_at.items()},
                                {value: point for point, value in new_at.items()}, palettes)
    for recipe in recipes:
        recipe["om_terrain"] = [[replacement_ids[d] for d in row] for row in _grid(recipe["om_terrain"])]
    map_path = previous_records[0][0] if previous_records else target
    for path, i in previous_records:
        changes[path][i] = None
    if len(previous_records) == len(recipes):
        for (path, i), recipe in zip(previous_records, recipes):
            changes[path][i] = recipe
    else:
        additions[map_path].extend(recipes)

    terrain_updates = {}
    for point, draft_id in new_at.items():
        real_id = replacement_ids[draft_id]
        draft_terrain = terrain_defs[draft_id][2]
        existing = terrains[real_id][2] if real_id in terrains else None
        if existing is None:
            terrain_updates[real_id] = {**draft_terrain, "id": real_id}
            continue
        if mode in {"refresh", "renovate"}:
            if any(existing.get(field) != draft_terrain.get(field) for field in LAYOUT_FIELDS):
                raise ValueError(f"{mode} must preserve exterior access at {point}.")
            layout = {field: existing[field] for field in LAYOUT_FIELDS if field in existing}
        else:
            layout = {field: draft_terrain[field] for field in LAYOUT_FIELDS if field in draft_terrain}
        terrain_updates[real_id] = {**{k: v for k, v in existing.items() if k not in LAYOUT_FIELDS},
                                    **layout, "id": real_id}

    positions_by_record = defaultdict(set)
    for terrain in existing_ids:
        path, i, _ = terrains[terrain]
        positions_by_record[path, i].add(terrain)
    # Preserve file order when splitting several terrain records. Set iteration
    # varies between processes and the prepared fingerprint covers output bytes.
    for (path, i), owned_ids in sorted(positions_by_record.items()):
        raw = sources[path][1][i]
        owned.add((path, i))
        others = set(ids(raw["id"])) - owned_ids
        split = []
        for terrain in ids(raw["id"]):
            if terrain in others:
                split.append({**raw, "id": terrain})
            elif terrain in terrain_updates:
                split.append(terrain_updates.pop(terrain))
        changes[path][i] = split[0] if split else None
        additions[path].extend(split[1:])
    additions[target].extend(terrain_updates.values())

    _references(root, sources, existing_ids - retained, owned)
    placement = config.get("placement", {})
    if placement.keys() - SPECIAL_FIELDS:
        raise ValueError("Placement settings may only override known special placement fields.")
    site = {**(old or candidate), **placement, "id": ident, "overmaps": []}
    if old and mode in {"refresh", "renovate"}:
        expected_connections = old.get("connections", [])
        if site.get("connections", []) != expected_connections or candidate.get("connections", []) != expected_connections:
            raise ValueError(f"{mode} must preserve the exterior road connection.")
    elif old and "connections" not in placement and candidate.get("connections", []) != old.get("connections", []):
        raise ValueError("Review the changed road connections and supply them explicitly in placement.connections.")
    for point, member in candidate_tiles.items():
        draft_id = new_at[point]
        existing = old_tiles.get(point)
        overmap = existing["overmap"] if existing and old_at[point] == replacement_ids[draft_id] else _oriented(
            member["overmap"], draft_id, replacement_ids[draft_id],
        )
        site["overmaps"].append({**member, **(existing or {}), "overmap": overmap})
    objectives = config.get("objectives", [])
    _bind_anchors(site, old, candidate.get("site_anchors", []), config.get("anchors", []), objectives)
    if mode in {"refresh", "renovate"}:
        access = {a["id"]: a for a in site.get("site_anchors", [])}
        for anchor in old.get("site_anchors", []):
            if anchor.get("role") in {"public_access", "staff_access"} and access[anchor["id"]] != anchor:
                raise ValueError(f"{mode} must preserve the exterior anchor {anchor['id']!r}.")
    if old:
        changes[old_path][old_slot] = site
    else:
        additions[target].append(site)
    warnings = list(draft.get("validation", {}).get("warnings", []))
    if old and old_at != {p: replacement_ids[new_at[p]] for p in new_at}:
        warnings.append("Footprint, floor, or terrain identity changed. Previously generated sites may keep the old geometry.")
    elif old:
        warnings.append("Previously generated sites may keep their previous terrain, furnishings and stock.")
    if objectives:
        warnings.append("Quest playthrough evidence must cover each fixture after looting.")
    for path, i in owned:
        if path is not None and sources[path][1][i].get("type") == "overmap_terrain":
            if set(ids(sources[path][1][i]["id"])) - existing_ids:
                warnings.append(f"Shared terrain definitions were split in {path.relative_to(root)}.")

    files = {}
    formatter = _formatter(root)
    for path in sorted(changes.keys() | additions.keys()):
        relative = path.relative_to(root).as_posix()
        original = sources[path][0] if path in sources else None
        # An obsolete single-definition file remains valid as an empty array.
        if original is not None and original.lstrip().startswith(b"{") and (additions[path] or changes[path].get(0) is None):
            original_value = changes[path].get(0, sources[path][1][0])
            output = _rewrite(None, {}, ([original_value] if original_value else []) + additions[path], formatter)
        else:
            output = _rewrite(original, changes[path], additions[path], formatter)
        if original != output:
            files[relative] = {"before": original.decode() if original is not None else None, "after": output.decode()}
    catalog = _catalog(root, sources, ident, config.get("catalog"))
    if catalog and catalog[1]["before"] != catalog[1]["after"]:
        files[catalog[0].relative_to(root).as_posix()] = catalog[1]
    if not files:
        raise ValueError("Production integration has no changes.")
    features = [*config.get("brief_features", []), *(["quest"] if objectives else [])]
    definitions = [site, *recipes, *alternative_recipes, *(record[2] for record in terrain_defs.values())]
    request = {"draft": draft, "config": config}
    if inputs:
        request["inputs"] = inputs
    prepared = {"version": 1, "id": ident, "mode": mode, "segments": site["overmaps"],
                "files": files, "warnings": sorted(set(warnings)),
                "required_checks": required_checks(definitions, brief_features=features), "request": request}
    prepared["fingerprint"] = digest(_encode(prepared))
    return prepared


def unified_diff(prepared):
    parts = []
    for path, file in prepared["files"].items():
        parts.extend(difflib.unified_diff(
            (file["before"] or "").splitlines(keepends=True), file["after"].splitlines(keepends=True),
            "/dev/null" if file["before"] is None else f"a/{path}", f"b/{path}",
        ))
    return "".join(parts)


def _current(root, prepared):
    for path, expected in prepared["request"].get("inputs", {}).items():
        if digest(Path(path).read_bytes()) != expected:
            raise ConflictError(f"Production input changed since preparation: {path}.")
    current = prepare(root, **prepared["request"])
    if current != {k: v for k, v in prepared.items() if k != "validation"}:
        raise ConflictError("Source, draft or prepared diff changed. Prepare and review the integration again.")
    return {
        root / path: (file["before"].encode() if file["before"] is not None else None, file["after"].encode())
        for path, file in current["files"].items()
    }


@contextmanager
def staged(root, prepared):
    """Yield a private candidate data root for gameplay checks."""
    root = Path(root).resolve()
    outputs = _current(root, prepared)
    parent = root / "out/location-validation"
    parent.mkdir(parents=True, exist_ok=True)
    expected = fingerprint(root)
    with tempfile.TemporaryDirectory(dir=parent) as temporary:
        isolated = Path(temporary)
        shutil.copytree(root / "data", isolated / "data")
        if fingerprint(isolated) != expected:
            raise ConflictError("Game data changed while taking the production snapshot.")
        for path, (old, new) in outputs.items():
            destination = isolated / path.relative_to(root)
            if (destination.read_bytes() if destination.exists() else None) != old:
                raise ConflictError(f"Source changed while staging {path.relative_to(root)}.")
            destination.write_bytes(new)
        yield isolated


def _verify_anchors(sample, site, objectives):
    requested = {anchor["id"]: anchor for anchor in site.get("site_anchors", [])}
    actual = {anchor["id"]: anchor for anchor in sample.get("site_anchors", [])}
    ox, oy, oz = sample["generation"]["origin"]
    turns = sample["generation"]["rotation"] // 90
    for ident, anchor in requested.items():
        x, y, z = anchor["omt"]
        x, y = rotate((x, y), turns)
        expected = [ox + x, oy + y, oz + z]
        observed = actual.get(ident, {})
        if observed.get("overmap_tile") != expected or not observed.get("captured"):
            raise ValueError(f"Generated site lost anchor {ident!r}.")
        if square := anchor.get("square"):
            sx, sy = mapgen_reuse.rotate_cell(tuple(square), turns, (OMT_SIZE, OMT_SIZE))
            position = [expected[0] * OMT_SIZE + sx, expected[1] * OMT_SIZE + sy, expected[2]]
            if observed.get("position") != position:
                raise ValueError(f"Generated anchor {ident!r} resolves to the wrong map square.")
    if objectives:
        tiles = native_tiles(sample)
        for objective in objectives:
            target = tiles.get(tuple(objective["at"]), {})
            fixture = objective["fixture"]
            layer = "furniture" if fixture.startswith("f_") else "terrain"
            if target.get(layer) != fixture:
                raise ValueError(f"Objective {objective['id']!r} lost fixture {fixture!r}.")
            if item := objective.get("item"):
                position = actual[objective["id"]]["position"]
                if not any(entry["id"] == item and entry["position"] == position for entry in sample.get("items", [])):
                    raise ValueError(f"Objective {objective['id']!r} lacks expected item {item!r}.")


def validate(root, prepared, *, evidence=None, find_naturally=False):
    """Check the exact production bytes in isolated game data and attach native evidence."""
    from .playcheck import required_checks, validate_evidence

    root = Path(root).resolve()
    outputs = _current(root, prepared)
    ident = prepared["id"]
    sites = [
        d for _, data in outputs.values() for d in entries(json.loads(data))
        if d.get("type") == "overmap_special" and d["id"] == ident
    ]
    if not sites:
        sites = [d for _, _, d in _matching(_sources(root), "overmap_special") if d["id"] == ident]
    (site,) = sites
    objectives = prepared["request"]["config"].get("objectives", [])
    repository = SimpleNamespace(root=root, definitions={"overmap_special": {ident: site}})
    roads = []
    for connection in site.get("connections", []):
        if connection.get("connection") == "local_road" and "from" in connection:
            x, y, z = _point(connection["from"], 3)
            a, b, level = _point(connection["point"], 3)
            offsets = {(0, -1): "north", (1, 0): "east", (0, 1): "south", (-1, 0): "west"}
            if z == level == 0 and (direction := offsets.get((a - x, b - y))):
                roads.append(SimpleNamespace(tile=(x, y), direction=direction))

    gameplay = set(prepared["required_checks"])

    def verify(sample):
        _verify_anchors(sample, site, objectives)
        # Palettes and nested mapgens may add interactions absent from the source recipe.
        terrain = {tile["terrain"] for floor in sample["floors"] for tile in floor["tiles"]}
        gameplay.update(required_checks([{"object": {"terrain": list(terrain)}}]))

    source, checks = validate_content(
        repository, ident, outputs, lambda: False, verify,
        find_naturally=find_naturally, roads=roads,
        samples=[(0, 12345), (0, 12346), *([(90, 12345), (180, 12345), (270, 12345)]
                                          if site.get("rotate", True) else [])],
    )
    if evidence is not None:
        if gameplay and evidence.get("source") != source:
            raise ConflictError("Gameplay evidence is stale for this game data snapshot.")
        validate_evidence(gameplay, evidence, prepared["fingerprint"])
    return {**prepared, "validation": {"fingerprint": prepared["fingerprint"], "source": source,
                                       "checks": checks, "natural": find_naturally,
                                       "required_checks": sorted(gameplay)}}


def apply(root, prepared, *, evidence=None):
    """Apply a separately validated and reviewed production artifact with rollback on failed writes."""
    from .playcheck import validate_evidence

    root = Path(root).resolve()
    outputs = _current(root, prepared)
    receipt = prepared.get("validation", {})
    if ("required_checks" not in receipt or receipt.get("fingerprint") != prepared["fingerprint"]
            or receipt.get("source") != fingerprint(root)):
        raise ConflictError("Production validation is missing or stale. Validate the current artifact before applying.")
    gameplay = set(prepared["required_checks"]) | set(receipt["required_checks"])
    if gameplay and (evidence or {}).get("source") != receipt["source"]:
        raise ConflictError("Gameplay evidence is missing or stale for this game data snapshot.")
    validate_evidence(gameplay, evidence, prepared["fingerprint"], final=True)
    Repository._write(SimpleNamespace(root=root), outputs)
    return {"id": prepared["id"], "fingerprint": prepared["fingerprint"], "applied": list(prepared["files"])}
