"""Index declared location dependencies without running map generation."""

from collections import defaultdict


TERRAIN = "overmap_terrain"
SPECIAL = "overmap_special"
CITY = "city_building"
REGION = "region_settings"
MAPGEN = "mapgen"
NESTED = "nested_mapgen"
UPDATE = "update_mapgen"
PLACEMENTS = (CITY, SPECIAL)
POOLS = ("houses", "urban_houses", "shops", "urban_shops", "parks", "finales")
DIRECTIONS = ("north", "east", "south", "west")
LINEAR = {
    "_straight": ("ns", "ew"),
    "_curved": ("ne", "es", "sw", "wn"),
    "_end": tuple(f"end_{direction}" for direction in DIRECTIONS),
    "_tee": ("nes", "esw", "nsw", "new"),
    "_four_way": ("nesw", "isolated"),
}
PLACEMENT_FIELDS = (
    "subtype", "locations", "connections", "occurrences", "city_sizes", "city_distance",
    "flags", "rotate", "dimensions", "absolute_spawn_loc", "unique_search_radius",
    "unique_fallback_terrain", "check_for_locations", "check_for_locations_area", "root",
)
REVERSE_PLACEMENT = {"terrain_mapgen", "tile", "nested_special"}
REGISTRATION = {"city_pool", "isolated_city", "region_special"}
ITEM_GROUP = ("item_group",)
MONSTER_GROUP = ("monstergroup",)
VEHICLE = ("vehicle_group", "vehicle")
ITEM_TYPES = {
    "AMMO", "ARMOR", "BATTERY", "BIONIC_ITEM", "BOOK", "COMESTIBLE", "CONTAINER", "ENGINE",
    "FUEL", "GENERIC", "GUN", "GUNMOD", "MAGAZINE", "PET_ARMOR", "TOOL", "TOOLMOD",
    "TOOL_ARMOR", "WHEEL",
}


def obj(value):
    return value if isinstance(value, dict) else {}


def array(value):
    return value if isinstance(value, list) else []


def strings(value):
    return (item for item in array(value) if isinstance(item, str))


def ref(key):
    return {"type": key[0], "id": key[1]}


def weighted(value, path):
    for index, choice in enumerate(array(value)):
        field = f"{path}[{index}]"
        if isinstance(choice, list) and len(choice) == 2:
            yield choice[0], f"{field}[0]", {"weight": choice[1]}
        else:
            yield choice, field, {}


def mapgen_values(value, path):
    if isinstance(value, str):
        yield value, path, {}
    elif "distribution" in obj(value):
        yield from weighted(value["distribution"], f"{path}.distribution")
    elif "switch" in obj(value):
        for name, choice in obj(value.get("cases")).items():
            yield choice, f"{path}.cases.{name}", {}
    elif isinstance(obj(value).get("fallback"), str):
        yield value["fallback"], f"{path}.fallback", {}


class LocationIndex:
    def __init__(self, entries):
        self.nodes = defaultdict(list)
        self.outgoing = defaultdict(list)
        self.incoming = defaultdict(list)
        self.findings = defaultdict(list)
        self.variants = {}
        self.terrain_keys = {}
        self.effective = {}
        self.mapgen_specs = []
        self.city_candidates = set()
        self.grids = {}
        self.item_ids = set()
        self.parents = defaultdict(list)
        self.inherited = {}
        self._index(entries)

    def add(self, key, entry, **details):
        declaration = {"source": entry.source, **details}
        if declaration not in self.nodes[key]:
            self.nodes[key].append(declaration)

    def finding(self, key, severity, code, message, source=None, **details):
        result = {"severity": severity, "code": code, "message": message, "node": ref(key),
                  **details}
        if source is not None:
            result["source"] = source
        if result not in self.findings[key]:
            self.findings[key].append(result)

    def edge(self, origin, target, kind, field, source=None, **details):
        edge = {"from": ref(origin), "to": ref(target), "kind": kind, "field": field, **details}
        if source is not None:
            edge["source"] = source
        self.outgoing[origin].append((target, edge))
        self.incoming[target].append((origin, edge))
        return edge

    def dependency(self, key, kinds, identity, field, source, *, nulls=(), **details):
        if isinstance(identity, str) and identity in nulls:
            return
        if not isinstance(identity, str) or not identity:
            self.finding(key, "error", "invalid_reference", f"Invalid {kinds[0]} reference",
                         source, field=field)
            return
        targets = [(kind, identity) for kind in kinds if (kind, identity) in self.nodes]
        if not targets:
            targets = [(kinds[0], identity)]
            self.finding(key, "error", "missing_reference",
                         f"Missing {kinds[0]} reference {identity!r}", source, field=field,
                         target=ref(targets[0]))
        for target in targets:
            self.edge(key, target, "dependency", field, source, **details)

    def _index(self, entries):
        declarations = defaultdict(list)
        simple_types = {
            "palette", "monstergroup", "item_group", "vehicle", "vehicle_group",
            "overmap_location", "overmap_connection", REGION, "region_overlay",
        }
        for entry in entries:
            kind, data = entry.type, entry.data
            if not isinstance(kind, str):
                continue
            if kind == MAPGEN:
                self._standalone_mapgen(entry)
                continue
            identities = entry.ids
            if kind == "monstergroup" and isinstance(data.get("name"), str):
                identities = [data["name"]]
            if kind == "region_overlay" and not identities:
                identities = [f"{entry.source['file']}[{entry.source_index}]"]
            if kind == TERRAIN or kind in PLACEMENTS:
                for identity in dict.fromkeys(identities):
                    family = TERRAIN if kind == TERRAIN else SPECIAL
                    self.parents[family, identity].append(entry)
            if "abstract" in data:
                continue
            for identity in dict.fromkeys(identities):
                if kind in simple_types or kind == TERRAIN or kind in PLACEMENTS:
                    key = (kind, identity)
                    self.add(key, entry)
                    declarations[key].append(entry)
                elif kind in ITEM_TYPES:
                    # The mapgen item-group loader can fall back to a concrete item ID.
                    self.item_ids.add(identity)
        for key, definitions in declarations.items():
            entry = definitions[-1]
            kind, identity = key
            if kind == TERRAIN or kind in PLACEMENTS:
                data, origins = self._inherit(key, entry)
                self.effective[key] = (data, origins)
                self.nodes[key][-1].update(
                    **{name: data[name] for name in PLACEMENT_FIELDS if name in data}
                )
                if kind == TERRAIN:
                    self._terrain(key, definitions, data, origins)
        regions = self._regions(declarations)
        for key, definitions in declarations.items():
            kind, identity = key
            entry = definitions[-1]
            if kind in PLACEMENTS:
                self._placement(key, entry, *self.effective[key], regions)
            elif kind == "palette":
                self._layout(key, entry.data, "", entry.source)
            elif kind == "vehicle_group":
                for index, pair in enumerate(array(entry.data.get("vehicles"))):
                    if isinstance(pair, list) and pair:
                        self.dependency(key, ("vehicle",), pair[0], f"vehicles[{index}][0]",
                                        entry.source)
        for key, data, path, source in self.mapgen_specs:
            if key[0] == MAPGEN and not any(
                edge["kind"] == "terrain_mapgen" for _, edge in self.incoming[key]
            ):
                self.finding(key, "warning", "mapgen_without_terrain",
                             f"No overmap terrain uses mapgen {key[1]!r}", source)
            method = data.get("method")
            valid_methods = ("json",) if key[0] in (NESTED, UPDATE) else ("json", "builtin", "lua")
            if method not in valid_methods:
                self.finding(key, "error", "invalid_mapgen", f"Invalid mapgen method {method!r}",
                             source, field=path + "method")
            elif method == "json":
                if not isinstance(data.get("object"), dict):
                    self.finding(key, "error", "invalid_mapgen", "JSON mapgen requires an object",
                                 source, field=path + "object")
                else:
                    self._layout(key, data["object"], path + "object.", source)
            else:
                field = "name" if method == "builtin" else "luamethod"
                if not isinstance(data.get(field), str) or not data[field]:
                    self.finding(key, "error", "invalid_mapgen",
                                 f"{method} mapgen requires {field}", source, field=path + field)
        self._cycles()

    def _inherit(self, key, entry, stack=()):
        cache_key = (key, id(entry))
        if cache_key in self.inherited:
            return self.inherited[cache_key]
        identity = entry.data.get("copy-from")
        parent = {}
        parent_origins = {}
        if "copy-from" in entry.data:
            family = TERRAIN if entry.type == TERRAIN else SPECIAL
            candidates = self.parents.get((family, identity), ()) if isinstance(identity, str) else ()
            if identity in entry.ids:
                candidates = candidates[:next((i for i, item in enumerate(candidates)
                                               if item is entry), 0)]
            if not candidates or id(candidates[-1]) in (*stack, id(entry)):
                self.finding(key, "error", "invalid_inheritance",
                             f"Missing or cyclic copy-from {identity!r}", entry.source)
            else:
                ancestor = candidates[-1]
                if ancestor.type == key[0] and identity == key[1]:
                    parent_key = (f"{ancestor.type} base", identity)
                else:
                    parent_key = (f"{ancestor.type} abstract" if "abstract" in ancestor.data
                                  else ancestor.type, identity)
                self.add(parent_key, ancestor)
                self.edge(key, parent_key, "inherits", "copy-from", entry.source)
                parent, parent_origins = self._inherit(parent_key, ancestor, (*stack, id(entry)))
        result = {**parent, **entry.data}
        if "flags" not in entry.data:
            flags = set(strings(parent.get("flags")))
            flags.update(strings(obj(entry.data.get("extend")).get("flags")))
            flags.difference_update(strings(obj(entry.data.get("delete")).get("flags")))
            result["flags"] = sorted(flags)
        origins = {**parent_origins, **dict.fromkeys(entry.data, entry.source)}
        self.inherited[cache_key] = (result, origins)
        return result, origins

    def _mapgen(self, key, entry, data, path="", **details):
        metadata = {name: data[name] for name in ("method", "name", "luamethod", "weight")
                    if name in data}
        self.add(key, entry, **metadata, **details)
        self.mapgen_specs.append((key, data, path, entry.source))

    def _standalone_mapgen(self, entry):
        data = entry.data
        ids = data.get("om_terrain")
        if isinstance(ids, str):
            ids = [ids]
        if isinstance(ids, list):
            if ids and isinstance(ids[0], list):
                self._grid(entry, ids)
            else:
                for identity in dict.fromkeys(strings(ids)):
                    self._mapgen((MAPGEN, identity), entry, data)
            return
        for member, kind in (("nested_mapgen_id", NESTED), ("update_mapgen_id", UPDATE)):
            if isinstance(data.get(member), str):
                self._mapgen((kind, data[member]), entry, data)
                return

    def _grid(self, entry, rows):
        tiles = [(x, y, identity) for y, row in enumerate(rows)
                 for x, identity in enumerate(array(row)) if isinstance(identity, str) and identity]
        self.grids[entry.source["file"], entry.source_index] = tiles
        malformed = any(not isinstance(row, list) or len(row) != len(rows[0])
                        or any(not isinstance(tile, str) or not tile for tile in row)
                        for row in rows) or not rows[0]
        for x, y, identity in tiles:
            key = (MAPGEN, identity)
            self._mapgen(key, entry, entry.data, grid_offset=[x, y])
            if malformed:
                self.finding(key, "error", "invalid_mapgen_grid",
                             "Mapgen terrain grid must be rectangular with terrain IDs in every cell",
                             entry.source, field="om_terrain")
            for other_x, other_y, other in tiles:
                if other != identity:
                    self.edge(key, (MAPGEN, other), "grid_tile",
                              f"om_terrain[{other_y}][{other_x}]", entry.source,
                              offset=[other_x, other_y])

    def _terrain(self, key, definitions, data, origins):
        _, identity = key
        entry = definitions[-1]
        flags = set(strings(data.get("flags")))
        if "LINEAR" in flags:
            variants = LINEAR
        elif "NO_ROTATE" in flags:
            variants = {"": ("",)}
        else:
            variants = {"": DIRECTIONS}
        for suffix, directions in variants.items():
            mapgen = (MAPGEN, identity + suffix)
            for direction in directions:
                variant = f"{identity}_{direction}" if direction else identity
                self.variants[variant] = (key, mapgen)
            self.terrain_keys.setdefault(key, []).append(mapgen)
            field = "mapgen" + suffix
            self.edge(key, mapgen, "terrain_mapgen", field, entry.source)
            # Inline generators are registered by loading the declaration, not by copying it.
            for definition in definitions:
                for index, spec in enumerate(array(definition.data.get(field))):
                    if isinstance(spec, dict):
                        self._mapgen(mapgen, definition, spec, f"{field}[{index}].",
                                     field=f"{field}[{index}]")
            if mapgen not in self.nodes:
                self.finding(key, "warning", "terrain_without_mapgen",
                             f"No JSON mapgen declaration for {mapgen[1]!r}; may be built into the engine",
                             entry.source, field=field)
        group = obj(data.get("spawns")).get("group")
        if group is not None:
            self.dependency(key, MONSTER_GROUP, group, "spawns.group", origins["spawns"],
                            nulls=("null", "GROUP_NULL"))

    def _regions(self, declarations):
        regions = {}
        pool_entries = {}
        for key, definitions in declarations.items():
            if key[0] != REGION:
                continue
            entry = definitions[-1]
            regions[key[1]] = (entry, obj(entry.data.get("overmap_feature_flag_settings")).copy())
            self._pool(key[1], key, entry, pool_entries)
        for key, definitions in declarations.items():
            if key[0] != "region_overlay":
                continue
            for entry in definitions:
                selected = list(strings(entry.data.get("regions")))
                for region in (regions if selected == ["all"] else selected):
                    if region not in regions:
                        continue
                    self._pool(region, key, entry, pool_entries)
                    settings = obj(entry.data.get("overmap_feature_flag_settings"))
                    flags = regions[region][1]
                    for member in ("blacklist", "whitelist"):
                        clear = f"clear_{member}"
                        if clear in settings:
                            flags[clear] = settings[clear]
                        before = [] if settings.get(clear) else array(flags.get(member))
                        flags[member] = before + array(settings.get(member))
        totals = defaultdict(int)
        for (region, pool, _), (_, _, weight) in pool_entries.items():
            if type(weight) is int and weight > 0:
                totals[region, pool] += weight
        for (region, pool, identity), (owner, source, weight) in pool_entries.items():
            target = self._special_key(identity)
            if target not in self.nodes and (TERRAIN, identity) in self.nodes:
                target = (TERRAIN, identity)
            self.city_candidates.add(target)
            field = f"city.{pool}.{identity}"
            self.edge(owner, target, "city_pool", field, source, region=region, weight=weight,
                      pool_total=totals[region, pool])
            if target not in self.nodes:
                self.finding(target, "error", "missing_city_building",
                             f"Pool {region}.{pool} references missing building {identity!r}",
                             source, field=field)
            if type(weight) is not int or weight < 0:
                self.finding(target, "error", "invalid_city_weight",
                             f"Invalid weight in {region}.{pool} for {identity!r}", source, field=field)
        return regions

    def _pool(self, region, owner, entry, pools):
        city = obj(entry.data.get("city"))
        for pool in POOLS:
            for identity, weight in obj(city.get(pool)).items():
                if identity != "//":
                    pools[region, pool, identity] = (owner, entry.source, weight)
        for member in ("required_specials", "optional_specials"):
            for index, rule in enumerate(array(obj(entry.data.get("isolated_city")).get(member))):
                identity = obj(rule).get("special")
                if not isinstance(identity, str):
                    continue
                target = self._special_key(identity)
                self.city_candidates.add(target)
                field = f"isolated_city.{member}[{index}]"
                self.edge(owner, target, "isolated_city", field, entry.source, region=region,
                          constraints=rule)
                if target not in self.nodes:
                    self.finding(target, "error", "missing_isolated_city_special",
                                 f"Isolated city in {region} references missing special {identity!r}",
                                 entry.source, field=field)

    def _special_key(self, identity):
        return (CITY if (CITY, identity) in self.nodes else SPECIAL, identity)

    def _terrain_reference(self, key, value, field, source, kind, **details):
        resolved = self.variants.get(value) if isinstance(value, str) else None
        if resolved:
            terrain, mapgen = resolved
            self.edge(key, terrain, kind, field, source, variant=value, mapgen=mapgen[1], **details)
            return terrain[1]
        self.finding(key, "error", "invalid_overmap_terrain",
                     f"Unresolved overmap terrain variant {value!r}", source, field=field)
        if isinstance(value, str):
            self.edge(key, (TERRAIN, value), kind, field, source, variant=value,
                      unresolved=True, **details)

    def _placement(self, key, entry, data, origins, regions):
        source = entry.source
        mutable = data.get("subtype") == "mutable"
        overmaps = data.get("overmaps")
        placement = obj(overmaps) if mutable else array(overmaps)
        tile_source = origins.get("overmaps", source)
        nested = array(data.get("place_nested"))
        points = {}
        if not isinstance(overmaps, dict if mutable else list):
            self.finding(key, "error", "invalid_placement", "Missing or invalid overmap tiles",
                         tile_source, field="overmaps")
        elif not placement and not nested:
            self.finding(key, "error", "empty_placement", "No overmap tiles or nested specials",
                         tile_source, field="overmaps")
        if mutable and (not isinstance(data.get("root"), str) or data["root"] not in placement):
            self.finding(key, "error", "invalid_mutable_root", "Mutable special root is not a tile",
                         origins.get("root", source), field="root")
        tiles = placement.items() if mutable else enumerate(placement)
        for index, tile in tiles:
            path = f"overmaps[{index}]"
            value = obj(tile).get("overmap")
            point = obj(tile).get("point")
            self._locations(key, obj(tile).get("locations"), f"{path}.locations", tile_source)
            name = self._terrain_reference(key, value, f"{path}.overmap", tile_source, "tile",
                                           **({} if mutable else {"point": point}))
            if not mutable:
                if not isinstance(point, list) or len(point) != 3 or any(type(p) is not int for p in point):
                    self.finding(key, "error", "invalid_tile_point", "Invalid overmap tile point",
                                 tile_source, field=f"{path}.point")
                elif tuple(point) in points:
                    self.finding(key, "error", "duplicate_tile_point",
                                 f"Multiple overmap tiles at {point}", tile_source,
                                 field=f"{path}.point")
                else:
                    points[tuple(point)] = name
        for index, item in enumerate(nested):
            field = f"place_nested[{index}].special"
            identity = obj(item).get("special")
            nested_source = origins["place_nested"]
            if isinstance(identity, str) and self._special_key(identity) in self.nodes:
                self.edge(key, self._special_key(identity), "nested_special", field, nested_source,
                          point=item.get("point"))
            else:
                if isinstance(identity, str):
                    self.edge(key, self._special_key(identity), "nested_special", field, nested_source,
                              point=item.get("point"), unresolved=True)
                self.finding(key, "error", "invalid_nested_special",
                             f"Missing or invalid nested overmap special {identity!r}",
                             nested_source, field=field)
        self._locations(key, data.get("locations"), "locations", origins.get("locations", source))
        for index, connection in enumerate(array(data.get("connections"))):
            identity = obj(connection).get("connection")
            if identity is not None:
                self.dependency(key, ("overmap_connection",), identity,
                                f"connections[{index}].connection", origins["connections"])
        fallback = data.get("unique_fallback_terrain")
        if fallback not in (None, "", "null"):
            self._terrain_reference(key, fallback, "unique_fallback_terrain",
                                    origins["unique_fallback_terrain"], "fallback")
        group = obj(data.get("spawns")).get("group")
        if group is not None:
            self.dependency(key, MONSTER_GROUP, group, "spawns.group", origins["spawns"],
                            nulls=("null", "GROUP_NULL"))
        if points:
            self._footprint(key, points, tile_source)
        if key[0] == SPECIAL:
            self._regional_special(key, data, origins.get("occurrences", source), regions)

    def _locations(self, key, value, field, source):
        for index, identity in enumerate(array(value)):
            self.dependency(key, ("overmap_location",), identity, f"{field}[{index}]", source)

    def _footprint(self, key, points, source):
        columns = defaultdict(list)
        for x, y, z in points:
            columns[x, y].append(z)
        gaps = [[x, y] for (x, y), levels in columns.items()
                if max(levels) - min(levels) + 1 != len(levels)]
        if gaps:
            self.finding(key, "warning", "vertical_gap", f"Nonconsecutive floors at {gaps}",
                         source, field="overmaps")
        # An authored grid defines a footprint; an arbitrary special need not be rectangular.
        matched = defaultdict(set)
        for (x, y, z), identity in points.items():
            for mapgen in self.terrain_keys.get((TERRAIN, identity), ()):
                for declaration in self.nodes.get(mapgen, ()):
                    if "grid_offset" not in declaration:
                        continue
                    grid = declaration["source"]
                    gx, gy = declaration["grid_offset"]
                    matched[grid["file"], grid["index"], z].add((x - gx, y - gy))
        for (file, index, z), offsets in matched.items():
            missing = min(
                ([[x + gx, y + gy, z] for gx, gy, identity in self.grids[file, index]
                  if points.get((x + gx, y + gy, z)) != identity] for x, y in sorted(offsets)),
                key=len,
            )
            if missing:
                self.finding(key, "warning", "incomplete_footprint",
                             f"Mapgen grid does not match special tiles at {missing}",
                             source, field="overmaps", layout_source={"file": file, "index": index})

    def _regional_special(self, key, data, source, regions):
        flags = set(strings(data.get("flags")))
        occurrences = array(data.get("occurrences"))
        if len(occurrences) != 2 or any(type(value) is not int for value in occurrences):
            self.finding(key, "error", "invalid_occurrences", "Invalid or missing special occurrences",
                         source, field="occurrences")
            return
        minimum, maximum = occurrences
        if not ("GLOBALLY_UNIQUE" in flags
                and data.get("unique_fallback_terrain") not in (None, "", "null")):
            if (maximum <= 0 and maximum >= minimum) or (
                "UNIQUE" in flags and minimum <= 0 and "ENDGAME" not in flags
                and not data.get("absolute_spawn_loc")
            ):
                return
        if not regions:
            self.edge(key, key, "region_special", "occurrences", source)
        for region, (_, settings) in regions.items():
            blacklist = set(strings(settings.get("blacklist")))
            whitelist = set(strings(settings.get("whitelist")))
            if blacklist & flags or ((whitelist or settings.get("clear_whitelist"))
                                     and not whitelist & flags):
                continue
            self.edge((REGION, region), key, "region_special", "occurrences", source,
                      region=region)

    def _layout(self, key, data, path, source):
        for index, value in enumerate(array(data.get("palettes"))):
            self._values(key, ("palette",), value, f"{path}palettes[{index}]", source)
        if "predecessor_mapgen" in data:
            self._terrain_reference(key, data["predecessor_mapgen"], path + "predecessor_mapgen",
                                    source, "predecessor")
        categories = ("items", "loot", "monsters", "monster", "nested", "vehicles",
                      "vendingmachines", "sealed_item")
        for category in categories:
            field = f"{path}place_{category}"
            for index, placement in enumerate(array(data.get(f"place_{category}"))):
                self._piece(key, category, obj(placement), f"{field}[{index}]", source)
            for symbol, related in obj(data.get(category)).items():
                field = f"{path}{category}.{symbol}"
                self._pieces(key, category, related, field, source)
        for symbol, mapping in obj(data.get("mapping")).items():
            for category in categories:
                if category in obj(mapping):
                    self._pieces(key, category, mapping[category],
                                 f"{path}mapping.{symbol}.{category}", source)

    def _pieces(self, key, category, value, path, source):
        if isinstance(value, list):
            for index, piece in enumerate(value):
                self._piece(key, category, obj(piece), f"{path}[{index}]", source)
        else:
            self._piece(key, category, obj(value), path, source)

    def _piece(self, key, category, piece, path, source):
        if category == "nested":
            for field in ("chunks", "else_chunks"):
                for value, member, details in weighted(piece.get(field), f"{path}.{field}"):
                    self.dependency(key, (NESTED,), value, member, source, nulls=("null",),
                                    **details)
            return
        if category == "sealed_item":
            if isinstance(piece.get("items"), dict):
                self._piece(key, "items", piece["items"], f"{path}.items", source)
            return
        if category == "items":
            value = piece.get("item")
            if isinstance(value, str) and (
                value not in self.item_ids or ("item_group", value) in self.nodes
            ):
                self.dependency(key, ITEM_GROUP, value, f"{path}.item", source)
            return
        kinds, field = {
            "loot": (ITEM_GROUP, "group"),
            "monsters": (MONSTER_GROUP, "monster"),
            "monster": (MONSTER_GROUP, "group"),
            "vehicles": (VEHICLE, "vehicle"),
            "vendingmachines": (ITEM_GROUP, "item_group"),
        }[category]
        if field in piece:
            self._values(key, kinds, piece[field], f"{path}.{field}", source)

    def _values(self, key, kinds, value, path, source):
        for identity, field, details in mapgen_values(value, path):
            nulls = ("null", "GROUP_NULL") if kinds == MONSTER_GROUP else (
                ("null",) if kinds == VEHICLE else ()
            )
            self.dependency(key, kinds, identity, field, source, nulls=nulls, **details)

    def _cycles(self):
        active = set()
        visited = set()

        def visit(key):
            active.add(key)
            visited.add(key)
            for child, edge in self.outgoing[key]:
                same_kind = key[0] == child[0] and key[0] in ("palette", NESTED)
                if not (same_kind or edge["kind"] == "nested_special") or child not in self.nodes:
                    continue
                if child in active:
                    severity = "warning" if key[0] == NESTED else "error"
                    self.finding(key, severity, "dependency_cycle",
                                 f"Cyclic reference to {child[1]!r}", edge.get("source"),
                                 field=edge["field"])
                elif child not in visited:
                    visit(child)
            active.remove(key)

        for key in self.nodes:
            if key not in visited and key[0] in ("palette", NESTED, *PLACEMENTS):
                visit(key)

    def lookup(self, identity):
        for candidate in dict.fromkeys((identity, f"s_{identity}")):
            for kind in (*PLACEMENTS, TERRAIN, MAPGEN, NESTED, UPDATE):
                key = (kind, candidate)
                if key in self.nodes or key in self.city_candidates:
                    return [key]
            if candidate in self.variants:
                return [self.variants[candidate][0]]
        return []

    def all_locations(self):
        roots = set(self.city_candidates)
        for key in self.nodes:
            if key[0] in PLACEMENTS:
                roots.add(key)
            elif key[0] in (TERRAIN, MAPGEN):
                contexts = self._contexts(key)
                if not any(place[0] in PLACEMENTS or place in self.city_candidates
                           for place in contexts):
                    if key[0] == TERRAIN or not any(node[0] == TERRAIN for node in contexts):
                        roots.add(key)
        return sorted(roots, key=lambda key: (key[1], key[0]))

    def _contexts(self, root):
        pending = [root]
        seen = set()
        while pending:
            key = pending.pop()
            if key in seen:
                continue
            seen.add(key)
            pending.extend(parent for parent, edge in self.incoming[key]
                           if edge["kind"] in REVERSE_PLACEMENT)
        return seen

    def report(self, root):
        contexts = self._contexts(root)
        routes = []
        pending = sorted(contexts, reverse=True)
        edges = []
        for key in sorted(contexts):
            for owner, edge in self.incoming[key]:
                kind = edge["kind"]
                if kind not in REGISTRATION:
                    continue
                edges.append(edge)
                pending.append(owner)
                if "region" in edge:
                    pending.append((REGION, edge["region"]))
                weight = edge.get("weight", 1)
                chance = edge.get("constraints", {}).get("chance", 1)
                if (key in self.nodes and type(weight) is int and weight > 0
                    and type(chance) in (int, float) and chance > 0):
                    routes.append({"kind": kind, "id": key[1], "field": edge["field"],
                                   "source": edge["source"],
                                   **{name: edge[name] for name in (
                                       "region", "weight", "pool_total", "constraints"
                                   ) if name in edge}})
        seen = set()
        while pending:
            key = pending.pop()
            if key in seen:
                continue
            seen.add(key)
            for target, edge in self.outgoing[key]:
                if edge["kind"] not in REGISTRATION:
                    pending.append(target)
                    edges.append(edge)
            if key[0] == MAPGEN:
                pending.extend(parent for parent, edge in self.incoming[key]
                               if edge["kind"] == "terrain_mapgen")
        findings = [finding for key in sorted(seen) for finding in self.findings[key]]
        if root[0] == CITY and root in self.nodes and not any(
            edge["kind"] == "city_pool" and type(edge["weight"]) is int and edge["weight"] > 0
            for _, edge in self.incoming[root]
        ):
            source = self.nodes[root][0]["source"]
            findings.append({"severity": "warning", "code": "city_building_without_pool",
                             "message": "City building has no positive regional pool weight",
                             "node": ref(root), "source": source})
        status = ("registered" if any("region" in route for route in routes)
                  else "possible" if routes else "unregistered")
        if status == "unregistered":
            findings.append({"severity": "info", "code": "no_static_placement_path",
                             "message": "No natural placement path found in the inspected data",
                             "node": ref(root)})
        return {
            **ref(root),
            "registration": {"status": status, "paths": routes},
            "definitions": [{**ref(key), "declarations": self.nodes[key]}
                            for key in sorted(seen) if key in self.nodes],
            "relationships": edges,
            "findings": findings,
        }
