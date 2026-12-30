"""Authoring contracts and conservative static evidence for reusable nested mapgen."""

from collections import defaultdict, deque
from dataclasses import asdict, dataclass
from functools import cached_property
from itertools import product
import re
from typing import Literal, get_args


DIRECTIONS = {"north": (0, -1), "east": (1, 0), "south": (0, 1), "west": (-1, 0)}
ReuseKind = Literal["furnishings", "room", "equipment", "connector"]
KINDS = set(get_args(ReuseKind))
LAYOUT_FIELDS = {"kind", "activities"}
DISCOVERY_FIELDS = {"purpose", "tags"}
PLACEMENT_REQUIRED = {"host", "ports", "access"}
PLACEMENT_OPTIONAL = {"capacity", "rotations", "preferred_host", "detail"}
APPROACH_ROLES = {"public_access", "staff_access"}
HOST = {"clear", "walkable_floor", "solid_floor", "interior", "roof_deck", "power", "water", "drainage"}
POPULATION = {
    "item": "loot", "items": "loot", "loot": "loot", "monster": "encounters", "monsters": "encounters",
    "npcs": "encounters", "vehicles": "vehicles", "traps": "traps", "fields": "fields",
}
MAX_VARIANTS = 64


class ContractError(ValueError):
    pass


class Unverified(ContractError):
    pass


def selectable(entry):
    weight = entry.get("weight", 1000)
    return not entry.get("disabled") and not (type(weight) is int and weight <= 0)


def rotate(point, turns):
    x, y = point
    return ((x, y), (-y, x), (-x, -y), (y, -x))[turns]


def rotate_cell(point, turns, size):
    x, y = rotate(point, turns)
    w, h = size
    ox, oy = ((0, 0), (h - 1, 0), (w - 1, h - 1), (0, w - 1))[turns]
    return x + ox, y + oy


def token(value):
    return isinstance(value, str) and re.fullmatch(r"[a-z][a-z0-9_]*", value)


def require(condition, message):
    if not condition:
        raise ContractError(message)


def fields(data, required, optional=()):
    require(isinstance(data, dict), "Expected an object.")
    require(not (set(required) - data.keys() or data.keys() - set(required) - set(optional)),
            f"Expected fields {', '.join(required)}; optional: {', '.join(optional) or 'none'}.")


@dataclass(frozen=True)
class Port:
    id: str
    direction: str
    cells: tuple[tuple[int, int], ...]
    clearance: int
    mode: str
    role: str | None = None

    def project(self, anchor, turns, size):
        x, y, z = anchor
        inside = {(x + u, y + v, z) for u, v in (rotate_cell(p, turns, size) for p in self.cells)}
        if self.direction in ("up", "down"):
            dz = 1 if self.direction == "up" else -1
            return inside, {(u, v, z + dz) for u, v, _ in inside}
        dx, dy = rotate(DIRECTIONS[self.direction], turns)
        return inside, {
            (u + dx * d, v + dy * d, z) for u, v, _ in inside for d in range(1, self.clearance + 1)
        }


@dataclass(frozen=True)
class Contract:
    id: str
    kind: str
    activities: tuple[str, ...]
    host: tuple[str, ...]
    ports: tuple[Port, ...]
    access: tuple[tuple[str, ...], ...]
    capacity: dict[str, int]
    rotations: tuple[int, ...]
    preferred_host: tuple[str, ...]
    detail: str | None = None

    def alternatives(self):
        ports = {port.id: port for port in self.ports}
        return [tuple(ports[id_] for id_ in choice) for choice in self.access]


@dataclass(frozen=True)
class Layout:
    id: str
    kind: ReuseKind
    activities: tuple[str, ...]
    sources: tuple[str, ...]
    footprints: tuple[tuple[int, int], ...]
    placement: Contract | None
    purpose: str = ""
    tags: tuple[str, ...] = ()


def clear_for_mode(tile, mode):
    return tile["passable"] and (
        mode != "vehicle" or (not tile.get("door") and tile.get("furniture") in (None, "", "f_null"))
    )


def check_port(port, anchor, turns, size, observe):
    """Check projected cells against a proposed or captured map, without inferring connectivity."""
    inside, outside = port.project(anchor, turns, size)
    checked = []
    for points, inward in ((inside, True), (outside, False)):
        for point in sorted(points):
            tile = observe(point)
            status = "not_captured"
            if tile is not None:
                status = "clear" if clear_for_mode(tile, port.mode) else "blocked"
                if port.direction in ("up", "down"):
                    direction = port.direction if inward else ("up" if port.direction == "down" else "down")
                    if direction not in tile.get("vertical", ()):
                        status = "misaligned"
                    elif "vertical_mode" not in tile:
                        status = "unverified"
                    elif port.mode != tile["vertical_mode"]:
                        status = "incompatible"
            checked.append({"position": point, "status": status, "inside": inward})
    return checked


def captured_tile(tiles, point, properties):
    tile = tiles.get(point)
    if tile is None:
        return None
    observed = {**tile, "passable": tile["passable"] or tile.get("door") == "closed"}
    if tile.get("vertical"):
        try:
            flags = tile_properties(properties, tile["terrain"]).get("flags", ())
        except Unverified:
            return observed
        observed["vertical_mode"] = "ladder" if "LADDER" in flags else "stairs"
    return observed


def captured_role_anchors(anchors):
    result = defaultdict(set)
    for anchor in anchors:
        if anchor.get("role") and anchor.get("captured") and "position" in anchor:
            result[anchor["role"]].add(tuple(anchor["position"]))
    return result


def check_access(contract, anchor, turns, size, observe, *, role_anchors=None):
    ports = {port.id: check_port(port, anchor, turns, size, observe) for port in contract.ports}
    if any(port.role for port in contract.ports):
        rw, rh = size if turns % 2 == 0 else size[::-1]
        ax, ay, az = anchor
        for port in contract.ports:
            if not port.role or any(cell["status"] != "clear" for cell in ports[port.id]):
                continue
            goals = (role_anchors or {}).get(port.role, set())
            status = "role_not_captured"
            if goals:
                _, outside = port.project(anchor, turns, size)
                start = min(outside)
                queue, seen = deque([start]), {start}
                status = "role_route_unverified"
                while queue:
                    point = queue.popleft()
                    if point in goals:
                        status = "clear"
                        break
                    x, y, z = point
                    adjacent = [(x + dx, y + dy, z) for dx, dy in DIRECTIONS.values()]
                    here = observe(point)
                    for direction, other, delta in (("up", "down", 1), ("down", "up", -1)):
                        if direction in here.get("vertical", ()):
                            neighbor = (x, y, z + delta)
                            target = observe(neighbor)
                            if target and other in target.get("vertical", ()) and (
                                here.get("vertical_mode") and here["vertical_mode"] == target.get("vertical_mode")
                            ):
                                adjacent.append(neighbor)
                    for neighbor in adjacent:
                        u, v, level = neighbor
                        if neighbor in seen or (level == az and ax <= u < ax + rw and ay <= v < ay + rh):
                            continue
                        seen.add(neighbor)
                        tile = observe(neighbor)
                        if tile and tile["passable"]:
                            queue.append(neighbor)
            if status != "clear":
                for cell in ports[port.id]:
                    if not cell["inside"]:
                        cell["status"] = status
    alternatives = [choice for choice in contract.access
                    if all(cell["status"] == "clear" for name in choice for cell in ports[name])]
    return ports, alternatives


def parse_placement(id_, kind, activities, raw):
    require(PLACEMENT_REQUIRED <= raw.keys(), "A placement contract needs host, ports and access.")
    host = raw["host"]
    preferred_host = raw.get("preferred_host", [])
    for name, values in (("host", host), ("preferred_host", preferred_host)):
        require(isinstance(values, list) and all(token(v) for v in values)
                and len(set(values)) == len(values), f"{name} must contain distinct IDs.")
    require((set(host) | set(preferred_host)) <= HOST, "Use recognized host requirements.")
    require(not set(host) & set(preferred_host), "A host requirement cannot also be a preference.")
    capacity = raw.get("capacity", {})
    require(isinstance(capacity, dict) and all(token(k) and type(v) is int and v > 0
                                               for k, v in capacity.items()), "Invalid capacity.")
    rotations = raw.get("rotations", [0, 1, 2, 3])
    require(isinstance(rotations, list) and rotations and all(type(v) is int and 0 <= v <= 3 for v in rotations)
            and len(set(rotations)) == len(rotations), "rotations must be distinct quarter-turns.")
    ports = []
    require(isinstance(raw["ports"], list) and raw["ports"], "Specify at least one port.")
    for port in raw["ports"]:
        fields(port, ("id", "direction", "cells"), ("clearance", "mode", "role"))
        name, direction, cells = port["id"], port["direction"], port["cells"]
        require(token(name) and name not in {p.id for p in ports}, "Port IDs must be unique.")
        require(isinstance(direction, str) and direction in (*DIRECTIONS, "up", "down"),
                f"{name}: invalid direction.")
        require(isinstance(cells, list) and cells and all(
            isinstance(p, list) and len(p) == 2 and all(type(n) is int and n >= 0 for n in p) for p in cells
        ), f"{name}: expected local [x, y] cells.")
        points = tuple(map(tuple, cells))
        require(len(set(points)) == len(points), f"{name}: duplicate cells.")
        vertical = direction in ("up", "down")
        mode, depth = port.get("mode", "walk"), port.get("clearance", 0 if vertical else 2)
        require(isinstance(mode, str) and mode in (("stairs", "ladder") if vertical else ("walk", "vehicle")),
                f"{name}: mode does not match direction.")
        require(type(depth) is int and (depth == 0 if vertical else 1 <= depth <= 24), f"{name}: invalid clearance.")
        require(not vertical or kind == "connector", f"{name}: vertical ports require a connector.")
        role = port.get("role")
        require("role" not in port or (not vertical and isinstance(role, str) and role in APPROACH_ROLES),
                f"{name}: invalid horizontal approach role.")
        ports.append(Port(name, direction, points, depth, mode, role))
    names = {p.id for p in ports}
    access = raw["access"]
    require(isinstance(access, list) and access and all(
        isinstance(group, list) and group and all(isinstance(name, str) and name in names for name in group)
        and len(set(group)) == len(group) for group in access
    ), "access must list alternatives; each alternative lists all required port IDs.")
    require({name for group in access for name in group} == names, "Every port must be used in access.")
    require(all({p.id for p in ports if p.direction in ("up", "down")} <= set(group) for group in access),
            "Vertical endpoints must be paired in every alternative.")
    detail = raw.get("detail")
    if "detail" in raw:
        require(kind == "room" and detail in ("enclosed", "reach_in", "stairwell"),
                "A standard detail must be an enclosed, reach_in or stairwell room.")
        require(set(rotations) == {0, 1, 2, 3} and all(p.mode == "walk" and not p.role for p in ports)
                and len(access) == 1 and ports[0].direction == "north",
                "Details need four rotations, a north entrance first, and one set of required walk ports.")
    return Contract(id_, kind, tuple(activities), tuple(host), tuple(ports), tuple(map(tuple, access)),
                    capacity, tuple(rotations), tuple(preferred_host), detail)


def definitions(entries):
    families, palettes, tiles, regional = defaultdict(list), {}, {}, set()
    for source, entry in entries:
        id_ = entry.get("nested_mapgen_id")
        kind = entry.get("type")
        if "reuse" in entry and (kind != "mapgen" or not isinstance(id_, str) or not id_):
            raise ContractError(f"{source}: reuse requires a nested mapgen ID.")
        if kind == "mapgen" and isinstance(id_, str):
            families[id_].append((source, entry))
        elif kind == "palette" and isinstance(entry.get("id"), str):
            palettes[entry["id"]] = entry
        elif kind in ("terrain", "furniture"):
            ids = entry.get("id", entry.get("abstract", []))
            aliases = entry.get("alias", [])
            for name in (*(ids if isinstance(ids, list) else [ids]), *(aliases if isinstance(aliases, list) else [aliases])):
                if isinstance(name, str):
                    tiles[name] = entry
        elif kind == "region_settings" and entry.get("id") == "default":
            mappings = entry.get("terrain_and_furniture", {})
            if isinstance(mappings, dict):
                for layer in ("terrain", "furniture"):
                    if isinstance(mappings.get(layer), dict):
                        regional.update(mappings[layer])
    return families, palettes, tiles, regional


def layout_for(family, id_):
    declarations = [(source, entry) for source, entry in family if "reuse" in entry]
    if not declarations:
        return None
    require(len(declarations) == 1, "Declare reuse only once per nested ID: "
            + ", ".join(str(source) for source, _ in declarations))
    source, entry = declarations[0]
    try:
        raw = entry["reuse"]
        fields(raw, sorted(LAYOUT_FIELDS), sorted(PLACEMENT_REQUIRED | PLACEMENT_OPTIONAL | DISCOVERY_FIELDS))
        kind, activities = raw["kind"], raw["activities"]
        require(isinstance(kind, str) and kind in KINDS, "Unknown layout kind.")
        require(isinstance(activities, list) and activities and all(token(a) for a in activities)
                and len(set(activities)) == len(activities), "activities must contain distinct IDs.")
        variants = [(path, recipe) for path, recipe in family if selectable(recipe)]
        require(variants, f"No selectable variants of {id_}.")
        sources = tuple(sorted({str(path) for path, _ in variants}))
        footprints = tuple(sorted({
            tuple(size) for _, recipe in variants
            if isinstance(obj := recipe.get("object"), dict)
            and isinstance(size := obj.get("mapgensize"), list)
            and len(size) == 2 and all(type(n) is int and n > 0 for n in size)
        }))
        purpose = raw.get("purpose", "")
        require(isinstance(purpose, str) and ("purpose" not in raw or purpose.strip()),
                "purpose must be a nonempty description.")
        tags = raw.get("tags", [])
        require(isinstance(tags, list) and all(token(t) for t in tags) and len(set(tags)) == len(tags),
                "tags must contain distinct IDs.")
        placement = (parse_placement(id_, kind, activities, raw)
                     if raw.keys() & (PLACEMENT_REQUIRED | PLACEMENT_OPTIONAL) else None)
        return Layout(id_, kind, tuple(activities), sources, footprints, placement, purpose, tuple(tags))
    except ContractError as error:
        raise ContractError(f"{source}: {error}") from error


def contract_for(family, id_):
    layout = layout_for(family, id_)
    return layout.placement if layout else None


def tile_properties(tiles, name, ancestors=()):
    if name not in tiles or name in ancestors:
        raise Unverified(f"Unknown tile or inheritance cycle: {name}.")
    raw = tiles[name]
    parent = raw.get("copy-from")
    inherited = tile_properties(tiles, parent, (*ancestors, name)) if parent else {}
    result = {**inherited, **raw}
    result["flags"] = (
        set(result.get("flags", ())) | set(raw.get("extend", {}).get("flags", ()))
    ) - set(raw.get("delete", {}).get("flags", ()))
    return result


def _static_maps(obj, palettes, ancestors=()):
    terrain, furniture, effects = {}, {}, defaultdict(set)
    supported = {
        "type", "id", "//", "mapgensize", "rows", "palettes", "rotation", "place_nested",
        "terrain", "furniture", "toilets", *POPULATION, *(f"place_{key}" for key in POPULATION),
    }
    if set(obj) - supported:
        raise Unverified("Unsupported operations: " + ", ".join(sorted(set(obj) - supported)))
    for name in obj.get("palettes", ()):
        if not isinstance(name, str) or name in ancestors or name not in palettes:
            raise Unverified(f"Unresolved palette: {name}.")
        t, f, e = _static_maps(palettes[name], palettes, (*ancestors, name))
        terrain.update(t)
        furniture.update(f)
        for category, symbols in e.items():
            effects[category].update(symbols)
    for dest, key in ((terrain, "terrain"), (furniture, "furniture")):
        mapping = obj.get(key, {})
        if not isinstance(mapping, dict) or not all(isinstance(v, str) for v in mapping.values()):
            raise Unverified(f"Dynamic {key} mapping.")
        dest.update({symbol: tile for symbol, tile in mapping.items() if tile not in {"t_null", "f_null"}})
    for key, category in POPULATION.items():
        if key in obj:
            if not isinstance(obj[key], dict):
                raise Unverified(f"Unresolved symbol placement {key}.")
            effects[category].update(obj[key])
        if obj.get(f"place_{key}"):
            effects[category].add(None)
    toilets = obj.get("toilets", {})
    if not isinstance(toilets, dict) or not all(isinstance(v, dict) and not set(v) - {"amount"} for v in toilets.values()):
        raise Unverified("Unresolved toilet placement.")
    if furniture.keys() & toilets.keys():
        raise Unverified("Toilet placement also writes another fixture.")
    furniture.update(dict.fromkeys(toilets, "f_toilet"))
    effects["loot"].update(toilets)
    return terrain, furniture, effects


def resolve(families, palettes, id_, turns=0, ancestors=()):
    if id_ in ancestors or id_ not in families or len(ancestors) >= 12:
        raise Unverified(f"Missing, recursive, or excessively deep child nest: {id_}.")
    variants, dimensions = [], set()
    for _, entry in families[id_]:
        weight = entry.get("weight", 1000)
        if not selectable(entry):
            continue
        obj = entry.get("object")
        if entry.get("method") != "json" or type(weight) is not int or not isinstance(obj, dict):
            raise Unverified(f"Unsupported recipe for {id_}.")
        size, rows = obj.get("mapgensize"), obj.get("rows")
        if (not isinstance(size, list) or len(size) != 2 or not all(type(n) is int and 0 < n <= 24 for n in size)
                or not isinstance(rows, list) or len(rows) != size[1]
                or not all(isinstance(row, str) and row.isascii() and len(row) == size[0] for row in rows)
                or obj.get("rotation", 0) not in (0, [0, 0])):
            raise Unverified(f"Cannot resolve fixed north-facing rows for {id_}.")
        dimensions.add(tuple(size))
        terrain, furniture, effects = _static_maps(obj, palettes)
        base = {rotate_cell((x, y), turns, size): (terrain.get(char), furniture.get(char))
                for y, row in enumerate(rows) for x, char in enumerate(row)}
        base = {point: (None if ter == "t_null" else ter, None if furn == "f_null" else furn)
                for point, (ter, furn) in base.items()}
        seen = set("".join(rows))
        cases = [(base, {category for category, symbols in effects.items() if None in symbols or seen & symbols})]
        for placement in obj.get("place_nested", ()):
            if not isinstance(placement, dict) or set(placement) - {"x", "y", "chunks", "rotation"}:
                raise Unverified(f"Unsupported child placement in {id_}.")
            x, y, child_turns = placement.get("x"), placement.get("y"), placement.get("rotation", 0)
            chunks = placement.get("chunks")
            if (not all(type(n) is int for n in (x, y, child_turns)) or not 0 <= child_turns <= 3
                    or not isinstance(chunks, list) or len(chunks) != 1 or not isinstance(chunks[0], str)):
                raise Unverified(f"Conditional or ranged child placement in {id_}.")
            _, children = resolve(families, palettes, chunks[0], child_turns, (*ancestors, id_))
            x, y = rotate_cell((x, y), turns, size)
            if len(cases) * len(children) + len(variants) > MAX_VARIANTS:
                raise Unverified(f"Variant limit reached in {id_}.")
            composed = []
            for (cells, population), (child, extras) in product(cases, children):
                result = cells.copy()
                for point, (ter, furn) in child.items():
                    u, v = point
                    p = x + u, y + v
                    if p not in result:
                        raise Unverified(f"Child footprint extends beyond {id_}.")
                    old_ter, old_furn = result[p]
                    if ter and old_furn and not furn:
                        raise Unverified(f"Child terrain may remove parent furniture in {id_}.")
                    result[p] = ter or old_ter, furn or old_furn
                composed.append((result, population | extras))
            cases = composed
        variants.extend(cases)
        if len(variants) > MAX_VARIANTS:
            raise Unverified(f"Variant limit reached in {id_}.")
    require(len(dimensions) <= 1, f"Selectable variants of {id_} disagree about footprint.")
    require(variants, f"No selectable variants of {id_}.")
    return dimensions.pop(), variants


def verify(contract, size, variants, tiles, turns):
    w, h = size
    for port in contract.ports:
        require(all(x < w and y < h for x, y in port.cells), f"{port.id}: cells outside the footprint.")
        if port.direction in DIRECTIONS:
            dx, dy = DIRECTIONS[port.direction]
            along = sorted(y if dx else x for x, y in port.cells)
            require(all(not (0 <= x + dx < w and 0 <= y + dy < h) for x, y in port.cells)
                    and along == list(range(along[0], along[-1] + 1)),
                    f"{port.id}: cells must form one contiguous opening on the named edge.")
    properties = {}
    for index, (cells, _) in enumerate(variants, 1):
        for pair in cells.values():
            for name in pair:
                if name is not None and name not in properties:
                    properties[name] = tile_properties(tiles, name)
        if contract.kind == "furnishings":
            require(all(ter is None for ter, _ in cells.values()), f"Variant {index} writes terrain.")
        walkable = set()
        for point, (terrain, furniture) in cells.items():
            ground, fixture = properties.get(terrain, {}), properties.get(furniture, {})
            flags = ground.get("flags", ())
            if (not {"NO_FLOOR", "DEEP_WATER"} & set(flags)
                    and (not terrain or ground.get("move_cost", 0) > 0 or
                         ground.get("open") and "LOCKED" not in flags)
                    and (not furniture or fixture.get("move_cost_mod", 0) >= 0)):
                walkable.add(point)
        for port in contract.ports:
            for point in (rotate_cell(p, turns, size) for p in port.cells):
                terrain, furniture = cells[point]
                ground = properties.get(terrain, {})
                flags = ground.get("flags", ())
                if port.direction in ("up", "down"):
                    flag = "GOES_UP" if port.direction == "up" else "GOES_DOWN"
                    require(flag in flags and (port.mode == "ladder") == ("LADDER" in flags),
                            f"Variant {index} lacks a matching {port.direction} {port.mode} at {port.id}: {point}.")
                require(point in walkable and (port.mode != "vehicle" or not (ground.get("open") or furniture)),
                        f"Variant {index} blocks {port.id} at {point}.")
        for group in contract.alternatives():
            goals = {rotate_cell(point, turns, size) for port in group for point in port.cells}
            remaining = set(walkable)
            queue = deque([min(goals)])
            remaining.remove(queue[0])
            while queue:
                x, y = queue.popleft()
                goals.discard((x, y))
                if not goals:
                    break
                for dx, dy in DIRECTIONS.values():
                    neighbor = x + dx, y + dy
                    if neighbor in remaining:
                        remaining.remove(neighbor)
                        queue.append(neighbor)
            require(not goals, f"Variant {index} disconnects required ports: {', '.join(p.id for p in group)}.")


def verify_detail(contract, size, variants):
    """Only losslessly expandable single enclosures can become editable drawing operations."""
    require(len(variants) == 1 and not variants[0][1], "Details must have fixed geometry without side effects.")
    cells = variants[0][0]
    width, height = size
    require(min(size) >= 3, "Include the perimeter walls in the detail.")
    doors = {p for port in contract.ports for p in port.cells}
    require(len(doors) == sum(len(port.cells) for port in contract.ports), "Detail doorways must be distinct.")
    for port in contract.ports:
        require(len({cells[p][0] for p in port.cells}) == 1, "Use one material per detail doorway.")
    stairs = fixtures = 0
    for (x, y), (terrain, furniture) in cells.items():
        edge = x in (0, width - 1) or y in (0, height - 1)
        if (x, y) in doors:
            require(not furniture and terrain in ("t_door_c", "t_door_glass_c") and
                    not (x in (0, width - 1) and y in (0, height - 1)), "Frame each port with a door.")
        elif edge:
            require(terrain == "t_wall" and not furniture, "Details require a single wall perimeter.")
        else:
            require(terrain in (None, "t_floor", "t_stairs_up"), "Use ordinary floor inside a detail.")
            stairs += terrain == "t_stairs_up"
            fixtures += bool(furniture)
            require(not (terrain == "t_stairs_up" and furniture), "Keep the stair endpoint clear.")
    require(stairs == int(contract.detail == "stairwell"), "A stairwell needs exactly one up stair.")
    if contract.detail == "stairwell":
        require(not fixtures and width * height > 9, "Keep room for a clear landing on both floors.")
    if contract.detail == "reach_in":
        require(size == (3, 3) and len(doors) == fixtures == 1, "A reach-in needs one door and one fixture.")
    else:
        for port in contract.ports:
            dx, dy = DIRECTIONS[port.direction]
            require(all(not cells[x - dx, y - dy][1] for x, y in port.cells), "Keep the inside door face clear.")


class Index:
    def __init__(self, entries):
        self.families, self.palettes, self.tiles, self.regional = definitions(entries)
        self.cataloged = tuple(sorted(id_ for id_, family in self.families.items()
                                     if any("reuse" in entry for _, entry in family)))

    @cached_property
    def catalog(self):
        return tuple(layout_for(self.families[id_], id_) for id_ in self.cataloged)

    def contracts(self):
        for layout in self.catalog:
            if layout.placement is not None:
                yield layout.placement

    def verified(self, contract):
        by_rotation = {}
        for turns in contract.rotations:
            size, variants = resolve(self.families, self.palettes, contract.id, turns)
            if any(name in self.regional for cells, _ in variants for pair in cells.values() for name in pair):
                raise Unverified(f"{contract.id} writes weighted terrain or furniture placeholders.")
            verify(contract, size, variants, self.tiles, turns)
            if contract.detail and turns == 0:
                verify_detail(contract, size, variants)
            by_rotation[turns] = variants
        return size, by_rotation


def describe_layout(layout):
    return {"id": layout.id, "kind": layout.kind, "activities": layout.activities, "sources": layout.sources,
            **({"purpose": layout.purpose} if layout.purpose else {}),
            **({"tags": layout.tags} if layout.tags else {}),
            **({"detail": layout.placement.detail} if layout.placement and layout.placement.detail else {}),
            "authored_footprints": layout.footprints,
            "status": "reference_only" if layout.placement is None else "contract_declared"}


def report(contract, index):
    result = {"id": contract.id, "contract": asdict(contract)}
    try:
        size, by_rotation = index.verified(contract)
    except Unverified as error:
        return {**result, "status": "unverified", "reason": str(error)}
    except ContractError as error:
        return {**result, "status": "invalid", "reason": str(error)}
    rotations = {}
    for turns, variants in by_rotation.items():
        writes = [{(point, layer, tile) for point, pair in cells.items()
                   for layer, tile in zip(("terrain", "furniture"), pair) if tile is not None}
                  for cells, _ in variants]
        rotations[turns * 90] = {
            "guaranteed_writes": sorted(set.intersection(*writes)), "possible_writes": sorted(set.union(*writes)),
            "possible_population": sorted(set().union(*(effects for _, effects in variants))),
        }
    return {**result, "status": "verified", "size": size, "variants": len(variants), "effects": rotations}
