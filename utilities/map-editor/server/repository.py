"""Index the checkout and persist validated edits to their owning definitions."""

import hashlib
import json
import os
import stat
import sys
import tempfile
import threading
from collections import defaultdict
from pathlib import Path

from .mapgen import EDITABLE_PLACEMENTS, coordinate, preview
from .palettes import resolve_palettes
from .source import JsonSource
from .validation import changes_for, connectivity, encode_cells

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from cata_json import json_paths  # noqa: E402
from location_design import ITEM_TYPES, META, DesignIndex  # noqa: E402
import mapgen_reuse  # noqa: E402


def _native_opening(tile, catalog):
    """Use the leaf and its transition partner. An open door often has no DOOR flag."""
    for state in (tile, catalog.get(tile.get("close")), catalog.get(tile.get("open"))):
        if not state:
            continue
        flags = state.get("flags", ())
        if "WINDOW" in flags:
            return "windows"
        if "DOOR" in flags or "LOCKED" in flags:
            return "doors"
    # Some leaves have no flags. A shutter that opens onto another barrier
    # changes visibility without providing a passage.
    if tile.get("layer") == "terrain" and (tile.get("open") or tile.get("close")):
        opened = catalog.get(tile["open"]) if tile.get("open") else tile
        if opened and opened.get("move_cost", 0) > 0 and "THIN_OBSTACLE" not in opened.get("flags", ()):
            return "doors"
    return None


def structural_family(tile, catalog=None):
    """Index by use for discovery. Only native properties determine operability."""
    ident = tile["id"]
    flags = set(tile["flags"])
    opening = _native_opening(tile, catalog or {})
    if opening == "windows":
        return opening
    if tile.get("examine_action") == "controls_gate" or "gate" in ident or ident == "t_door_metal_locked_o":
        return "gates"
    if opening:
        return opening
    # Discovery fallback for static variants without native opening metadata.
    if any(term in ident for term in ("window", "curtain", "shutter", "wall_glass")):
        return "windows"
    if "_door" in ident:
        return "doors"
    if any(t in ident for t in ("ladder", "stairs", "elevator", "ramp_", "manhole", "slope_", "bulkhead")):
        return "vertical"
    if flags & {"GOES_UP", "GOES_DOWN"} and not any(t in ident for t in ("water", "lake", "ocean")):
        return "vertical"
    if any(t in ident for t in ("fence", "railing", "guardrail", "bollard", "palisade", "barricade")):
        return "perimeter"
    if (tile.get("layer") == "terrain" and "containment_barrier" in tile.get(META, {}).get("roles", ())
            and tile.get("move_cost", 0) <= 0):
        return "perimeter"
    roof_parts = ("gutter", "vent_pipe", "chimney", "skylight", "_roof_", "t_roof_")
    if "ROOF" in flags or ("no_roof" not in ident and any(t in ident for t in roof_parts)):
        return "roof"
    security = ("card_", "alarm", "safe_", "reader", "turret", "t_console")
    if flags & {"CONSOLE", "ALARMED"} or any(t in ident for t in security):
        return "security"
    if any(t in ident for t in ("power", "electric", "conduit", "light", "generator", "pump", "grate", "vent",
                                 "solar", "antenna", "booster", "water_dispenser", "heater", "furnace", "air_conditioner",
                                 "switchgear", "circ_brkr", "transformer", "bulk_tank", "hydrant", "sewage", "toilet",
                                 "sink", "drain", "shower", "sprinkler", "plumbing")):
        return "services"
    if "WALL" in flags or ident.startswith("t_wall"):
        return "walls"
    if tile["layer"] == "furniture":
        return "interior"
    if "FLAT" in flags and ("roof" in tile or "COLLAPSES" in flags or "floor" in ident):
        return "floor"
    return "outside"


class ConflictError(ValueError):
    pass


MAP_IDS = {"overmap": "om_terrain", "nested": "nested_mapgen_id", "update": "update_mapgen_id"}
INDEX_TYPES = {"gate", "palette", "terrain", "furniture", "overmap_terrain", "overmap_special", "region_settings",
               "overmap_location", "overmap_connection"}
PLACEMENT_TYPES = {
    "place_npcs": ("npc",), "place_monster": ("MONSTER",),
    "place_monsters": ("monstergroup",), "place_items": ("item_group", "item"),
    "place_item": ("item",), "place_traps": ("trap",),
    "place_vehicles": ("vehicle", "vehicle_group"),
    "place_fields": ("field_type",),
}
PLACEMENT_INDEX_TYPES = {kind for group in PLACEMENT_TYPES.values() for kind in group}
COMMON_PROPERTIES = {"x", "y"}
PLACEMENT_PROPERTIES = {
    "place_npcs": {"class"},
    "place_monster": {"monster", "chance", "friendly", "name"},
    "place_monsters": {"monster", "chance", "population", "repeat", "target"},
    "place_item": {"item", "amount", "chance", "repeat", "active", "guaranteed"},
    "place_items": {"item", "chance", "repeat"},
    "place_traps": {"trap"},
    "place_vehicles": {"vehicle", "chance", "rotation", "fuel", "status", "locked"},
    "place_nested": {"chunks", "rotation"},
    "place_fields": {"field", "intensity", "age"},
    "place_computers": {"name", "security", "access_denied"},
    "place_signs": {"signage", "snippet"},
}


def ids(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, list):
        for entry in value:
            yield from ids(entry)


def entries(value):
    return value if isinstance(value, list) else [value]


def digest(data):
    return hashlib.sha256(data).hexdigest()


def display_text(value):
    if isinstance(value, str):
        return value
    if isinstance(value, dict):
        return value.get("str", value.get("str_sp", ""))
    return ""


def _stage(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".map-editor-", delete=False) as out:
        staged = Path(out.name)
        try:
            out.write(data)
            if path.exists():
                os.fchmod(out.fileno(), stat.S_IMODE(path.stat().st_mode))
            out.flush()
            os.fsync(out.fileno())
        except OSError:
            staged.unlink(missing_ok=True)
            raise
    return staged


class Repository:
    def __init__(self, root=None):
        self.root = Path(root or ROOT).resolve()
        self.lock = threading.RLock()
        self.refresh()

    def _path(self, relative, prefix="data/json", suffix=".json"):
        if not isinstance(relative, str) or "\\" in relative:
            raise ValueError("Expected a checkout-relative source path.")
        path = Path(relative)
        base = self.root / prefix
        resolved = (self.root / path).resolve()
        if (path.is_absolute() or ".." in path.parts or not path.is_relative_to(prefix)
                or not resolved.is_relative_to(base) or resolved.suffix.lower() != suffix):
            raise ValueError(f"Paths must stay within {prefix} and end with {suffix}.")
        return resolved

    def refresh(self):
        from .arrangements import Library
        from .discovery import Discovery

        with self.lock:
            definitions = {kind: {} for kind in INDEX_TYPES}
            sources = {}
            assets = defaultdict(set)
            asset_details = {}
            footprints = {}
            maps = {}
            maps_by_id = defaultdict(list)
            reuse_entries = []
            overlays = []
            warnings = []
            design = DesignIndex()
            for path in json_paths([self.root / "data/json"], include_special=True):
                file = path.relative_to(self.root).as_posix()
                try:
                    raw = json.loads(self._path(file).read_bytes())
                except (ValueError, OSError) as error:
                    warnings.append(f"Could not index {file}: {error}")
                    continue
                for index, entry in enumerate(entries(raw)):
                    if not isinstance(entry, dict):
                        continue
                    kind = entry.get("type")
                    if not isinstance(kind, str):
                        continue
                    if kind == "mod_tileset":
                        overlays.append(entry)
                        continue
                    design.add({"file": file, "index": index}, entry)
                    if ("reuse" in entry or "nested_mapgen_id" in entry
                            or kind in {"palette", "terrain", "furniture", "region_settings"}):
                        reuse_entries.append((f"{file}#{index}", entry))
                    if kind in definitions:
                        declared = list(ids(entry.get("id", entry.get("abstract"))))
                        aliases = list(ids(entry.get("alias"))) if kind in {"terrain", "furniture"} else []
                        for id_ in (*declared, *aliases):
                            definitions[kind][id_] = entry
                            sources[kind, id_] = {"file": file, "index": index, "kind": kind}
                    if kind in ITEM_TYPES:
                        assets["item"].update(ids(entry.get("id")))
                    elif kind in PLACEMENT_INDEX_TYPES:
                        if kind == "monstergroup":
                            assets[kind].update(ids(entry.get("id", entry.get("name"))))
                            assets[kind].update(ids(entry.get("alias")))
                        else:
                            assets[kind].update(ids(entry.get("id")))
                        if kind == "vehicle" and isinstance(entry.get("id"), str):
                            parts = entry.get("parts")
                            if isinstance(parts, list) and all(
                                isinstance(part, dict) and all(type(part.get(axis)) is int for axis in ("x", "y"))
                                for part in parts
                            ):
                                offsets = {(part["x"], part["y"]) for part in parts}
                                if all(abs(n) <= 16 for offset in offsets for n in offset):
                                    footprints.setdefault(entry["id"], set()).update(offsets)
                    if kind in {"MONSTER", "vehicle", "field_type"}:
                        details = {field: entry[field] for field in ("name", "volume", "size", "flags", "material")
                                   if field in entry}
                        for id_ in ids(entry.get("id")):
                            asset_details[kind, id_] = details
                    if kind != "mapgen":
                        continue
                    for map_kind, member in MAP_IDS.items():
                        map_ids = list(dict.fromkeys(ids(entry.get(member))))
                        if not map_ids:
                            continue
                        key = f"{file}#{index}"
                        maps[key] = {
                            "key": key, "id": map_ids[0], "ids": map_ids, "kind": map_kind,
                            "file": file, "index": index,
                        }
                        for id_ in map_ids:
                            maps_by_id[id_].append(key)
                        break
            self.definitions = definitions
            self.sources = sources
            self.assets = assets
            for ident in design.public["item"]:
                raw = design.records["item"][ident][-1]["definition"]
                data = design.resolved("item", ident)
                asset_details["item", ident] = {
                    **{key: raw[key] for key in ("volume", "size", "flags", "material") if key in raw},
                    **{key: data[key] for key in ("name", "description") if key in data},
                }
            self.asset_details = asset_details
            self.vehicle_footprints = footprints
            self.furniture_samples = {}
            self.setting_index = None
            self.map_index = maps
            self.maps_by_id = maps_by_id
            self.reuse = mapgen_reuse.Index(reuse_entries)
            self.discovery = Discovery(self)
            self.arrangements = Library(self.reuse, self.discovery)
            self.design = design
            self.warnings = warnings
            self.tile_catalog = self._catalog()
            # Keep each group intact. Sprite numbers span all its sheets.
            self.tile_overlays = [
                group for group in overlays
                if any(ident in self.tile_catalog for sheet in group.get("tiles-new", ())
                       for tile in sheet.get("tiles", ()) for ident in ids(tile.get("id")))
            ]
            self.structural_families = {key: structural_family(tile, self.tile_catalog)
                                        for key, tile in self.tile_catalog.items()}
            self.map_locations = self._map_locations()
            self.palette_revision = digest(json.dumps(definitions["palette"], ensure_ascii=False).encode("utf-8"))

    def _map_locations(self):
        result = defaultdict(set)
        for name, special in self.definitions["overmap_special"].items():
            for member in special.get("overmaps", []):
                if not isinstance(member, dict) or not isinstance(member.get("overmap"), str):
                    continue
                terrain = member["overmap"]
                for id_ in (terrain, terrain.removesuffix("_north")):
                    for key in self.maps_by_id.get(id_, []):
                        result[key].update((name, name.replace("_", " ")))
        return result

    def _catalog(self):
        catalog = {}
        distributions = self.definitions["region_settings"].get("default", {}).get("terrain_and_furniture", {})
        for layer in ("terrain", "furniture"):
            definitions = self.definitions[layer]

            for id_, raw in definitions.items():
                if "id" not in raw:
                    continue
                resolved = self.design.resolved(layer, id_)
                canonical = next(ids(raw["id"]), id_)
                parent = canonical if canonical != id_ and isinstance(raw["id"], str) else (
                    raw.get("looks_like") or raw.get("copy-from")
                )
                # Abstract definitions are absent from the renderer's catalog.
                # Follow their inherited sprite hint without bypassing concrete parents.
                if "abstract" in definitions.get(parent, {}):
                    parent = resolved.get("looks_like")
                variants = distributions.get(layer, {}).get(id_, {})
                if variants:
                    parent = max(variants, key=variants.get)
                # mapdata.cpp resets the connection group on load. Terrain flags supply
                # the default group, then an explicit group on this definition wins.
                conn = raw.get("connects_to")
                if conn is None and layer == "terrain" and {"WALL", "CONNECT_TO_WALL"}.intersection(resolved["flags"]):
                    conn = "WALL"
                groups = [conn] if isinstance(conn, str) and conn != "NONE" else []
                catalog[id_] = {
                    **resolved, META: self.design.metadata(layer, id_), **self.sources[layer, id_], "id": id_, "layer": layer,
                    "name": display_text(resolved.get("name")) or id_,
                    "description": display_text(resolved.get("description")),
                    "connect_groups": groups, "connects_to": groups,
                    **({"parent": parent} if parent and parent != id_ else {}),
                }
        return catalog

    def resolve(self, id_):
        if id_ in self.map_index:
            return id_
        keys = self.maps_by_id.get(id_, [])
        if len(keys) == 1:
            return keys[0]
        if keys:
            raise ValueError(f"Map ID {id_!r} is ambiguous; use a source key: {', '.join(keys)}")
        raise ValueError(f"Unknown map: {id_!r}")

    def maps(self, q="", limit=100):
        terms = q.casefold().split()
        matches = []
        for item in self.map_index.values():
            haystack = " ".join([item["file"], item["kind"], *item["ids"], *self.map_locations.get(item["key"], ())]).casefold()
            if not all(term in haystack for term in terms):
                continue
            location_match = bool(q) and any(all(term in name for term in terms)
                                             for name in self.map_locations.get(item["key"], ()))
            rank = (q not in item["ids"], not location_match,
                    -len(item["ids"]) if location_match else 0, not item["id"].casefold().startswith(q.casefold()))
            matches.append((rank, item))
        matches.sort(key=lambda match: match[0])
        return [item for _, item in matches[:limit]]

    def tiles(self, q="", layer="", limit=100, *, eligible=None, preference=lambda ident: ()):
        metadata = ("id", "layer", "name", "description", "flags", "connect_groups", "connects_to", "parent")
        kinds = (layer,) if layer else ("terrain", "furniture")
        choices = [(tile["layer"], i) for i, tile in self.tile_catalog.items() if tile["layer"] in kinds
                   and tile[META]["placement"] != "internal" and (eligible is None or eligible(i))]
        if not choices:
            return []
        ranked = self.discovery.rank_assets(kinds, q, choices, lambda _, i: preference(i))
        matches = (self.tile_catalog[ident] for _, ident in ranked[:limit])
        return [{key: item[key] for key in metadata if key in item} for item in matches]

    def tile(self, id_):
        if not isinstance(id_, str) or id_ not in self.tile_catalog:
            raise ValueError(f"Unknown tile: {id_!r}")
        return self.tile_catalog[id_]

    def _read(self, key):
        summary = self.map_index[self.resolve(key)]
        path = self._path(summary["file"])
        data = path.read_bytes()
        return summary, path, data

    def _entry(self, summary, parsed):
        try:
            raw = entries(parsed)[summary["index"]]
        except IndexError:
            raise ConflictError("Definition was moved or removed; refresh the index and reopen it.") from None
        if not isinstance(raw, dict) or raw.get("type") != "mapgen" or list(dict.fromkeys(
            ids(raw.get(MAP_IDS[summary["kind"]]))
        )) != summary["ids"]:
            raise ConflictError("Definition identity changed; refresh the index and reopen it.")
        return raw

    def raw_map(self, key):
        with self.lock:
            summary, _, data = self._read(key)
            return self._entry(summary, json.loads(data))

    def _nested_size(self, placement):
        if not isinstance(placement, dict):
            return None
        sizes = [(1, 1)]
        for field in ("chunks", "else_chunks"):
            values = placement.get(field, [])
            if not isinstance(values, list):
                return None
            for value in values:
                name = value if isinstance(value, str) else (
                    value[0] if isinstance(value, list) and len(value) == 2
                    and isinstance(value[0], str) and type(value[1]) is int else None
                )
                if name is None:
                    return None
                if name == "null":
                    continue
                keys = self.maps_by_id.get(name, ())
                found = False
                for key in keys:
                    if self.map_index[key]["kind"] != "nested":
                        continue
                    raw = self.raw_map(key).get("object", {})
                    size = raw.get("mapgensize")
                    if not isinstance(size, list) or len(size) != 2 or not all(type(n) is int and n > 0 for n in size):
                        return None
                    sizes.append(tuple(size))
                    if coordinate(raw.get("rotation", 0)) != (0, 0):
                        sizes.append(tuple(reversed(size)))
                    found = True
                if not found:
                    return None
        if not placement.get("chunks") or not list(ids(placement["chunks"])):
            return None
        return tuple(map(max, zip(*sizes)))

    def _preview(self, raw, summary, revision):
        return {**preview(raw, summary, self.definitions, self._nested_size), "revision": revision}

    def _revision(self, data):
        return digest(self.palette_revision.encode("ascii") + data)

    def document(self, key):
        with self.lock:
            summary, _, data = self._read(key)
            return self._preview(self._entry(summary, json.loads(data)), summary, self._revision(data))

    def _check_palette_sources(self, obj):
        pending = list(obj.get("palettes", []))
        checked = set()
        sources = {}
        while pending:
            id_ = pending.pop()
            if not isinstance(id_, str) or id_ in checked or id_ not in self.definitions["palette"]:
                continue
            checked.add(id_)
            raw = self.definitions["palette"][id_]
            location = self.sources["palette", id_]
            file = location["file"]
            try:
                if file not in sources:
                    sources[file] = entries(json.loads(self._path(file).read_bytes()))
                current = sources[file][location["index"]]
            except (FileNotFoundError, IndexError, ValueError):
                current = None
            if current != raw:
                raise ConflictError(f"Palette {id_!r} changed. Refresh the index and reopen the map.")
            pending.extend(raw.get("palettes", []))

    def _check_placement(self, kind, data, original, doc):
        if not isinstance(data, dict):
            raise ValueError("Placement data must be a JSON object.")
        x, y = data.get("x"), data.get("y")
        if not (type(x) is type(y) is int and 0 <= x < doc["width"] and 0 <= y < doc["height"]):
            raise ValueError("Edited placements require fixed, in-bounds coordinates.")
        editable = PLACEMENT_PROPERTIES[kind] | COMMON_PROPERTIES
        for field in (set(data) | set(original)) - editable:
            if (field in data) != (field in original) or data.get(field) != original.get(field):
                raise ValueError(f"Unsupported placement property: {field}.")
        if kind in PLACEMENT_TYPES:
            tile = data.get(EDITABLE_PLACEMENTS[kind])
            old = original.get(EDITABLE_PLACEMENTS[kind])
            if not isinstance(tile, str) or (tile != old and not any(tile in self.assets[t] for t in PLACEMENT_TYPES[kind])):
                raise ValueError(f"Unknown or unsupported placement ID: {tile!r}.")
        elif kind == "place_nested":
            chunks = data.get("chunks")
            if not isinstance(chunks, list) or not chunks or not all(
                isinstance(chunk, str) and (chunk == "null" or any(
                    self.map_index[key]["kind"] == "nested" for key in self.maps_by_id.get(chunk, ())
                )) for chunk in chunks
            ):
                raise ValueError("Editable nested placements require a list of known nested IDs.")
            size = self._nested_size(data)
            if size is None or x + size[0] > doc["width"] or y + size[1] > doc["height"]:
                raise ValueError("Nested placement footprint must be known and fit inside the map.")
        elif kind == "place_signs" and not (data.get("signage") or data.get("snippet")):
            raise ValueError("A sign needs text or a snippet.")
        elif kind == "place_computers" and not data.get("name"):
            raise ValueError("A computer needs a name.")

        def fixed(field, default=None):
            value = data.get(field, default)
            if kind == "place_item" and field in {"chance", "amount", "repeat"} and isinstance(value, list):
                if not (1 <= len(value) <= 2 and all(type(v) is int and v == value[0] for v in value)):
                    return None
                value = value[0]
            return value if type(value) is int else None

        for field in ("chance", "repeat", "amount", "rotation", "fuel", "status", "security"):
            if field in data and data[field] != original.get(field):
                value = fixed(field)
                if value is None or (field in {"chance", "repeat", "amount", "security"} and value < 0):
                    raise ValueError(f"Expected a valid integer value for {field}.")
        if kind == "place_item":
            if type(data.get("guaranteed", False)) is not bool:
                raise ValueError("Expected a boolean value for guaranteed.")
            if data.get("guaranteed") or data.get("mission_target"):
                amount = fixed("amount", 1)
                if (fixed("chance", 100) != 100 or fixed("repeat", 1) != 1
                        or amount is None or not 0 < amount <= 2_147_483_647):
                    raise ValueError("Guaranteed items need 100% chance, one attempt and a fixed positive amount.")
                if data.get("mission_target") and (amount != 1 or data.get("active")):
                    raise ValueError("Named mission items must be single and inactive.")
        for field in ("active", "locked", "friendly"):
            if field in data and data[field] != original.get(field) and type(data[field]) is not bool:
                raise ValueError(f"Expected a boolean value for {field}.")
        for field in ("signage", "snippet", "name", "access_denied"):
            if field in data and data[field] != original.get(field) and not isinstance(data[field], str):
                raise ValueError(f"Expected text for {field}.")
        if kind == "place_monsters":
            population = data.get("population")
            bounds = [population, population] if type(population) is int else population
            if (not isinstance(bounds, list) or len(bounds) != 2
                    or any(type(value) is not int for value in bounds)
                    or not 0 <= bounds[0] <= bounds[1] <= 2_147_483_647):
                raise ValueError("Expected an ordered nonnegative monster population range.")
            if not 0 <= data.get("chance", 100) <= 100:
                raise ValueError("Expected a monster group chance from 0 through 100.")

    def _placements(self, obj, operations, doc):
        if not isinstance(operations, (list, tuple)) or len(operations) > 2048:
            raise ValueError("Expected a list of at most 2,048 placement changes.")
        replacements, appended = defaultdict(dict), defaultdict(list)
        for operation in operations:
            if not isinstance(operation, dict) or not set(operation) <= {"kind", "index", "data"}:
                raise ValueError("Invalid placement operation.")
            kind = operation.get("kind")
            if not isinstance(kind, str) or kind not in EDITABLE_PLACEMENTS:
                raise ValueError(f"Unsupported placement type: {kind!r}.")
            if not doc["width"] or not doc["height"]:
                raise ValueError("Definition has no editable placement canvas.")
            data = operation.get("data")
            index = operation.get("index")
            original = {}
            if index is not None:
                existing = obj.get(kind)
                if (not isinstance(existing, list) or type(index) is not int
                        or not 0 <= index < len(existing) or index in replacements[kind]):
                    raise ValueError(f"Invalid or repeated placement index: {kind}[{index}].")
                original = existing[index]
                if isinstance(original, dict) and "location_difficulty" in original:
                    raise ValueError("Revise difficulty-controlled encounters in the construction plan.")
                if (not isinstance(original, dict) or type(original.get("x")) is not int
                        or type(original.get("y")) is not int or original.get("mission_target")
                        or original.get("target")):
                    raise ValueError("Only fixed, non-mission placements can be edited.")
            if data is not None:
                self._check_placement(kind, data, original, doc)
            if index is not None:
                replacements[kind][index] = data
            elif data is not None:
                appended[kind].append(data)
            else:
                raise ValueError("New placements require data.")
        result = {}
        for kind in replacements.keys() | appended.keys():
            existing = obj.get(kind, [])
            if not isinstance(existing, list):
                raise ValueError(f"Cannot edit malformed placement list: {kind!r}.")
            updated = [replacements[kind].get(index, data) for index, data in enumerate(existing)]
            result[kind] = [data for data in updated if data is not None] + appended[kind]
        return result

    def _edit(self, source, parsed, summary, revision, changes, placement_changes):
        raw = self._entry(summary, parsed)
        doc = self._preview(raw, summary, revision)
        path = ((summary["index"],) if isinstance(parsed, list) else ()) + ("object",)
        edits = changes_for(doc, changes, self.tile_catalog_by_layer)
        obj = raw.get("object", {})
        updated = dict(obj)
        fields = {}
        if edits:
            self._check_palette_sources(obj)
            rows, layers = encode_cells(obj, doc, edits, self.definitions["palette"])
            updated["rows"] = rows
            if "rows" in obj:
                for y in sorted({y for _, y in edits}):
                    source.replace((*path, "rows", y), rows[y])
            else:
                fields["rows"] = rows
            for layer, additions in layers.items():
                if not additions:
                    continue
                updated[layer] = {**obj.get(layer, {}), **additions}
                if layer in obj:
                    source.add((*path, layer), additions)
                else:
                    fields[layer] = additions
        for kind, placements in sorted(self._placements(obj, placement_changes, doc).items()):
            if obj.get(kind) == placements:
                continue
            updated[kind] = placements
            if kind in obj:
                source.replace((*path, kind), placements)
            else:
                fields[kind] = placements
        if fields:
            source.add(path, fields)
        result = self._preview({**raw, "object": updated}, summary, revision) if edits or placement_changes else doc
        for (x, y), pair in edits.items():
            cell = result["cells"][y][x]
            if any(cell[layer] != tile for layer, tile in pair.items()):
                raise ValueError(f"Edit at ({x}, {y}) cannot round-trip through the source mapgen.")
            if cell.get("locked"):
                raise ValueError(f"Edit at ({x}, {y}) overlaps another rule: {cell['locked']}.")
        return result

    @property
    def tile_catalog_by_layer(self):
        return {
            layer: {key for key, item in self.tile_catalog.items() if item["layer"] == layer}
            for layer in ("terrain", "furniture")
        }

    def _plan(self, operations):
        if not isinstance(operations, (list, tuple)) or not 1 <= len(operations) <= 128:
            raise ValueError("Expected 1–128 maps in a save batch.")
        sources, docs = {}, {}
        for operation in operations:
            summary, path, data = self._read(operation["key"])
            key = summary["key"]
            if key in docs:
                raise ValueError("A map may occur only once per save batch.")
            revision = self._revision(data)
            if revision != operation["revision"]:
                raise ConflictError(f"The source file or palette index for {summary['file']} changed on disk. Reload or discard local changes.")
            if path not in sources:
                sources[path] = data, JsonSource(data.decode("utf-8")), json.loads(data)
            original, source, parsed = sources[path]
            if data != original:
                raise ConflictError(f"{summary['file']} changed while preparing the save.")
            docs[key] = self._edit(source, parsed, summary, revision, operation["changes"], operation.get("placement_changes", ()))
        outputs = {path: (data, source.finish().encode("utf-8")) for path, (data, source, _) in sources.items()}
        for doc in docs.values():
            doc["revision"] = self._revision(outputs[self._path(doc["file"])][1])
        return outputs, list(docs.values())

    def validate(self, key, revision, changes, placement_changes=()):
        with self.lock:
            _, (doc,) = self._plan([dict(key=key, revision=revision, changes=changes, placement_changes=placement_changes)])
            return {"warnings": doc["warnings"] + connectivity(doc, self.tile_catalog.get, {})}

    def _write(self, outputs):
        staged = {}
        written = []
        try:
            for path, (old, new) in outputs.items():
                if old != new:
                    staged[path] = _stage(path, new)
            for path, (old, _) in outputs.items():
                if (path.read_bytes() if path.exists() else None) != old:
                    raise ConflictError(f"{path.relative_to(self.root)} changed while preparing the save.")
            for path, temp in staged.items():
                old, new = outputs[path]
                if (path.read_bytes() if path.exists() else None) != old:
                    raise ConflictError(f"{path.relative_to(self.root)} changed during the save.")
                os.replace(temp, path)
                written.append((path, old, new))
        except (OSError, ConflictError) as error:
            failures = []
            for path, old, new in reversed(written):
                try:
                    if path.read_bytes() != new:
                        raise OSError("file changed again")
                    if old is None:
                        path.unlink()
                    else:
                        restore = _stage(path, old)
                        try:
                            os.replace(restore, path)
                        finally:
                            restore.unlink(missing_ok=True)
                except OSError as rollback_error:
                    failures.append(f"{path.relative_to(self.root)}: {rollback_error}")
            if failures:
                raise OSError(f"Save failed ({error}); rollback failed: {'; '.join(failures)}") from error
            raise
        finally:
            for temp in staged.values():
                temp.unlink(missing_ok=True)

    def save_batch(self, operations):
        with self.lock:
            outputs, docs = self._plan(operations)
            self._write(outputs)
            if any(doc["kind"] == "nested" for doc in docs):
                self.refresh()
            else:
                self.furniture_samples.clear()
            return docs

    def save(self, key, revision, changes, placement_changes=()):
        return self.save_batch([dict(key=key, revision=revision, changes=changes, placement_changes=placement_changes)])[0]

    def create(self, id, file, kind, width, height, terrain, palette=None):
        with self.lock:
            self.refresh()
            if not isinstance(id, str) or not id or not all(c.isascii() and (c.isalnum() or c in "_-") for c in id):
                raise ValueError("Map ID must contain letters, digits, underscores or dashes.")
            if id in self.maps_by_id:
                raise ValueError(f"Map ID already exists: {id}.")
            if kind not in MAP_IDS:
                raise ValueError("Unsupported mapgen type.")
            if not (type(width) is type(height) is int and 1 <= width <= 256 and 1 <= height <= 256):
                raise ValueError("Dimensions must be between 1 and 256 cells.")
            if kind != "nested" and (width, height) != (24, 24):
                raise ValueError("Single overmap and update definitions must be 24×24; nested mapgen can be rectangular.")
            if self.tile(terrain)["layer"] != "terrain" or terrain == "t_null":
                raise ValueError("Choose a valid default terrain.")
            obj = {}
            if palette:
                if palette not in self.definitions["palette"]:
                    raise ValueError(f"Unknown palette: {palette!r}.")
                obj["palettes"] = [palette]
                self._check_palette_sources(obj)
            symbols, _, uncertain = resolve_palettes(obj, self.definitions["palette"])
            glyph = next((glyph for glyph in ". abcdefghijklmnopqrstuvwxyz" if glyph not in symbols), None)
            if glyph is None or uncertain:
                raise ValueError("Cannot use that palette for a deterministic blank map.")
            if kind == "nested":
                obj["mapgensize"] = [width, height]
            obj.update(rows=[glyph * width] * height, terrain={glyph: terrain})
            raw = {"type": "mapgen", "method": "json", MAP_IDS[kind]: id, "object": obj}
            path = self._path(file)
            if not path.parent.is_dir():
                raise ValueError("Target directory must already exist within data/json.")
            old = path.read_bytes() if path.exists() else None
            source = JsonSource(old.decode("utf-8") if old is not None else "[]\n")
            parsed = json.loads(source.text)
            if not isinstance(parsed, list):
                raise ValueError("Choose a new file or an existing top-level JSON array.")
            if any(isinstance(entry, dict) and id in ids(entry.get(MAP_IDS[kind])) for entry in parsed):
                raise ConflictError("That map ID already exists in the target file; refresh the index.")
            source.add((), {len(parsed): raw})
            self._write({path: (old, source.finish().encode("utf-8"))})
            self.refresh()
            return self.document(self.resolve(id))
