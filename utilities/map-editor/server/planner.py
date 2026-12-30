"""Resolve a location program into rooms, circulation and workstations."""

from collections import Counter, deque
from copy import copy
from functools import lru_cache
from heapq import nsmallest
from itertools import product
from typing import Annotated, Literal

from pydantic import Field

from .design import (
    Architecture, Arrangement, Composition, Concept, Constraint, Entity, Floor, Model, Name, Object, Placed, Region, Road, Sketch,
    SpatialError, Surface, XYZ, nearby, nested_effects, reachable_points, rotate, rotate_cell,
)
from .repository import mapgen_reuse

Activity = Annotated[str, Field(min_length=1, max_length=80, pattern=r"^[a-z][a-z0-9_]*$")]


class Workgroup(Model):
    activity: Activity
    stations: int = Field(ge=1, le=4)


class CapacityRequest(Model):
    unit: Activity
    count: int = Field(ge=1)


class RoomProgram(Model):
    name: Name
    purpose: Name
    activity: Activity
    access: Literal["public", "service"]
    loading: bool
    width: int = Field(ge=4, le=18)
    depth: int = Field(ge=4, le=18)
    stations: int = Field(default=1, ge=1, le=8)
    minimum_capacity: list[CapacityRequest] = Field(default_factory=list, max_length=8)
    secondary: Workgroup | None = None
    z: int = Field(default=0, ge=-2, le=2)
    approach_roles: list[Literal["public_access", "staff_access"]] = Field(default_factory=list, max_length=2)


class ExistingRoom(Model):
    room: RoomProgram
    seed: XYZ
    bounds: tuple[int, int, int, int] | None = None


class RoomOption(Model):
    seed: XYZ
    bounds: tuple[int, int, int, int] | None = None
    reason: str = Field(min_length=1, max_length=240)


class ProposedRoom(ExistingRoom):
    reason: str = Field(default="", max_length=240)
    alternative: RoomOption | None = None


class Redevelopment(Model):
    concept: Concept
    rooms: list[ProposedRoom] = Field(min_length=1, max_length=8)


class RoomAssignment(ExistingRoom):
    replaces: Name | None = None


class Change(Model):
    room: Name
    activity: Activity
    purpose: Name
    mode: Literal["augment", "refurnish"]
    stations: int = Field(ge=1, le=8)


class LocalEdit(Model):
    changes: list[Change] = Field(max_length=4)
    tradeoff: str | None = Field(max_length=500)
    tradeoff_regions: list[Name] = Field(default_factory=list, max_length=4)
    assignments: list[RoomAssignment] = Field(default_factory=list, max_length=4)


class RoomLink(Model):
    source: Name
    destination: Name
    relation: Literal["direct", "near", "separate"]


class Prop(Model):
    room: Name
    item: Name
    purpose: Name


class Program(Model):
    concept: Concept
    rooms: list[RoomProgram] = Field(min_length=2, max_length=10)
    links: list[RoomLink] = Field(max_length=20)
    props: list[Prop] = Field(default_factory=list, max_length=8)


def layouts(repo):
    try:
        return repo.reuse.catalog
    except mapgen_reuse.ContractError as error:
        raise SpatialError("template", str(error)) from error


def template_catalog(repo):
    result = {}
    for layout in layouts(repo):
        if layout.placement is not None and not layout.placement.detail:
            for activity in layout.activities:
                result.setdefault(activity, []).append(layout.placement)
    return result


FIXTURES = {
    "intake": ("f_counter", "f_chair", "f_utility_shelf"),
    "receiving": ("f_counter", "f_warehouse_shelf", "f_warehouse_shelf"),
    "diagnostics": ("f_lab_bench", "f_utility_shelf", "f_chair"),
    "repair": ("f_lab_bench", "f_locker", "f_utility_shelf"),
    "storage": ("f_warehouse_shelf", "f_warehouse_shelf", "f_utility_shelf"),
    "testing": ("f_lab_bench", "f_utility_shelf"),
    "dispatch": ("f_counter", "f_warehouse_shelf", "f_locker"),
    "staff": ("f_table", "f_chair", "f_locker"),
    "office": ("f_desk", "f_chair", "f_utility_shelf"),
    "lockers": ("f_locker", "f_bench", "f_locker"),
    "break_room": ("f_table", "f_chair", "f_fridge"),
}
LAYOUT_BLOCKERS = {"reference_only", "no_layout", "no_fit"}
INCOMPLETE_FIT = {"template", "fit_search_limit"}
SCENE_ITEMS = {
    "intake": ("paper",),
    "receiving": ("frame", "duct_tape"),
    "diagnostics": ("soldering_iron", "processor", "e_scrap"),
    "repair": ("wrench", "motor", "scrap", "screwdriver"),
    "storage": ("frame", "power_supply", "battery"),
    "testing": ("cable", "broken_manhack"),
    "dispatch": ("paper", "duct_tape"),
    "staff": ("paper",),
}

FLOOR = "t_thconc_floor"
WALL = "t_concrete_wall"
DOOR = "t_door_metal_c"
PAVEMENT = "t_pavement"
SPINE = 3
MARGIN = 2
HOST_EVIDENCE = {"clear", "walkable_floor", "solid_floor", "interior"}


def rectangle(x, y, right, bottom):
    return [(x, y), (right, y), (right, bottom), (x, bottom)]


def surface(x, y, right, bottom, terrain, z=0):
    return Surface(z=z, outline=rectangle(x, y, right, bottom), terrain=terrain)


def _banks(rooms, capacity):
    """Place the requested rooms along either side of a corridor, sharing side walls."""
    for sides in product((0, 1), repeat=len(rooms)):
        banks = [[room for room, side in zip(rooms, sides) if side == bank] for bank in (0, 1)]
        lengths = [sum(room.width + 1 for room in bank) + 1 if bank else 0 for bank in banks]
        if max(lengths, default=0) <= capacity:
            yield banks, max(lengths, default=0)


def _positions(banks, x, middle):
    positions = {}
    for side, bank in enumerate(banks):
        left = x
        for room in bank:
            y = middle - room.depth - 2 if side == 0 else middle + SPINE
            positions[room.name] = left, y, left + room.width + 2, y + room.depth + 2, side
            left += room.width + 1
    return positions


def _door_between(first, second):
    ax, ay, ar, ab, aside = first
    bx, by, br, bb, bside = second
    if aside != bside or min(ab, bb) - max(ay, by) < 3:
        return None
    if ar - 1 == bx or br - 1 == ax:
        return max(ax, bx), (max(ay, by) + min(ab, bb)) // 2
    return None


def _ordered_rooms(program):
    rooms = {room.name: room for room in program.rooms}
    adjacent = {name: set() for name in rooms}
    for link in program.links:
        if link.source not in rooms or link.destination not in rooms or link.source == link.destination:
            raise SpatialError("program", "Every connection must link two different named spaces.")
        if link.relation == "direct":
            if rooms[link.source].z != rooms[link.destination].z:
                raise SpatialError("program", "A direct door cannot connect different floors.")
            if rooms[link.source].access != rooms[link.destination].access:
                raise SpatialError("program", "A direct door cannot bypass the public/service threshold.")
            adjacent[link.source].add(link.destination)
            adjacent[link.destination].add(link.source)
    if any(len(neighbors) > 2 for neighbors in adjacent.values()):
        raise SpatialError("program", "A corridor-side room can have at most two direct neighbors.")

    remaining = set(rooms)
    ordered = []
    for name in rooms:
        if name not in remaining:
            continue
        component, pending = set(), [name]
        while pending:
            item = pending.pop()
            if item not in component:
                component.add(item)
                pending.extend(adjacent[item] - component)
        ends = [candidate for candidate in rooms if candidate in component and len(adjacent[candidate]) < 2]
        if not ends:
            raise SpatialError("program", "Required direct doors form a loop; use a shared corridor for part of it.")
        at = ends[0]
        while at:
            ordered.append(rooms[at])
            remaining.remove(at)
            at = next(iter(adjacent[at] & remaining), None)
    return ordered


def _layouts(program, width, height, *, left=MARGIN):
    depth = max(room.depth for room in program.rooms)
    middle = height // 2 - SPINE // 2
    if min(middle, height - middle - SPINE) < depth + MARGIN + 2:
        return
    public = [room for room in program.rooms if room.access == "public"]
    service = [room for room in program.rooms if room.access == "service"]
    capacity = width - left - MARGIN
    for public_banks, public_length in _banks(public, capacity):
        partition = left + public_length if public and service else None
        service_start = partition + 1 if partition is not None else left
        for service_banks, service_length in _banks(service, width - MARGIN - service_start):
            end = service_start + service_length if service else left + public_length
            locations = _positions(public_banks, left, middle) | _positions(service_banks, service_start, middle)
            doors = []
            penalty = 0
            for link in program.links:
                first, second = locations[link.source], locations[link.destination]
                door = _door_between(first, second)
                if link.relation == "direct":
                    if door is None:
                        break
                    doors.append(door)
                elif link.relation == "separate":
                    if door is not None:
                        break
                else:
                    penalty += abs((first[0] + first[2]) - (second[0] + second[2])) + (
                        SPINE * 2 if first[-1] != second[-1] else 0
                    )
            else:
                yield penalty, end, middle, partition, locations, doors


def _architecture(program, size, layout, *, left=MARGIN, ground=True):
    width, height = size
    _, end, middle, partition, locations, doors = layout
    shell = [surface(left, middle, end, middle + SPINE, FLOOR)]
    entries = [(0, middle + 1, 0), (width - 1, middle + 1, 0)] if ground else []
    if ground:
        shell.extend([
            surface(0, middle, left, middle + SPINE, PAVEMENT),
            surface(end, middle, width, middle + SPINE, PAVEMENT),
        ])
    reserves = {*entries, *((x, middle + 1, 0) for x in range(left, end if ground else end - 1))}
    doors = [*doors, (left, middle + 1), *([(end - 1, middle + 1)] if ground else [])]
    freight_lanes = {}
    for x in (left, end - 1):
        shell.append(surface(x, middle, x + 1, middle + SPINE, WALL))
    for edge, side in ((middle, 0), (middle + SPINE - 1, 1)):
        # Where the shorter bank ends, finish the exposed edge of the corridor.
        last = left
        for x, _, right, _, bank in sorted(locations.values()):
            if bank != side:
                continue
            if x > last:
                shell.append(surface(last, edge, x, edge + 1, WALL))
            last = max(last, right)
        if last < end:
            shell.append(surface(last, edge, end, edge + 1, WALL))
    if partition is not None:
        shell.extend([surface(partition, middle, partition + 1, middle + SPINE, WALL),
                      surface(partition, middle + 1, partition + 1, middle + 2, DOOR)])
    regions = []
    for room in program.rooms:
        x, y, right, bottom, side = locations[room.name]
        center = (x + right) // 2
        edge = bottom - 1 if side == 0 else y
        entry = (center, edge - 1 if side == 0 else edge + 1)
        regions.append(Region(name=room.name, purpose=room.purpose, z=0, outline=rectangle(x, y, right, bottom),
                              floor=FLOOR, wall=WALL, approach=entry))
        doors.append((center, edge))
        reserves.add((*entry, 0))
        if room.loading:
            outside_y = y if side == 0 else bottom - 1
            lane = range(center - 2, center + 2)
            apron_start, apron_end = (0, y) if side == 0 else (bottom, height)
            shell.append(surface(lane.start, min(apron_start, outside_y), lane.stop,
                                 max(apron_end, outside_y + 1), PAVEMENT))
            freight_lanes[side] = max(freight_lanes.get(side, 0), lane.stop)
            entries.append((center, 0 if side == 0 else height - 1, 0))
    for side, length in freight_lanes.items():
        y = 0 if side == 0 else height - MARGIN
        shell.append(surface(0, y, length, y + MARGIN, PAVEMENT))
        shell.append(surface(0, min(y, middle), MARGIN, max(y + MARGIN, middle + SPINE), PAVEMENT))
    for x, y in sorted(set(doors)):
        shell.append(surface(x, y, x + 1, y + 1, DOOR))
        reserves.add((x, y, 0))
    return Architecture(
        floors=[Floor(z=0, columns=width // 24, rows=height // 24, base="t_grass")],
        regions=regions, surfaces=shell, entries=entries, reserves=sorted(reserves), stairs=[],
        road=Road(tile=(0, (middle + 1) // 24), direction="west") if ground else None,
        site_roles={"public_access": [entries[0]], "staff_access": [entries[1]]} if ground else {},
    )


def _combine_floors(size, layouts, left):
    if set(layouts) == {0}:
        return layouts[0]
    ground = layouts[0]
    _, height = size
    middle = height // 2 - SPINE // 2
    floors, regions, surfaces, stairs = [], [], [], []
    reserves = set()
    for z, arch in sorted(layouts.items()):
        floors.append(arch.floors[0].model_copy(update={"z": z, "base": (
            "t_grass" if z == 0 else "t_rock" if z < 0 else "t_open_air")}))
        regions.extend(region.model_copy(update={"z": z}) for region in arch.regions)
        reserves.update((x, y, z) for x, y, _ in arch.reserves)
        surfaces.extend(section.model_copy(update={"z": z}) for section in arch.surfaces)
        surfaces.extend([
            surface(1, middle - 2, left, middle + SPINE + 1, FLOOR, z),
            surface(0, middle - 3, left + 1, middle - 2, WALL, z),
            surface(0, middle + SPINE + 1, left + 1, middle + SPINE + 2, WALL, z),
            surface(left, middle - 2, left + 1, middle, WALL, z),
            surface(left, middle + SPINE, left + 1, middle + SPINE + 1, WALL, z),
        ])
        if z != 0:
            surfaces.append(surface(0, middle - 2, 1, middle + SPINE + 1, WALL, z))
        else:
            surfaces.extend([surface(0, middle - 2, 1, middle + 1, WALL),
                             surface(0, middle + 2, 1, middle + SPINE + 1, WALL)])
        reserves.update((x, middle + 1, z) for x in range(1, left))
    for z in sorted(layouts):
        if z + 1 not in layouts:
            continue
        x, y = 2 + z % 2 * 2, middle - 1
        for floor, tile in ((z, "t_stairs_up"), (z + 1, "t_stairs_down")):
            surfaces.append(surface(x, y, x + 1, y + 1, tile, floor))
            reserves.add((x, middle, floor))
        stairs.append(((x, y, z), (x, y, z + 1)))
    return Architecture(floors=floors, regions=regions, surfaces=surfaces, stairs=stairs,
                        entries=ground.entries, reserves=sorted(reserves), road=ground.road,
                        site_roles=ground.site_roles)


def _fixture_spec(room, station, asset=None, at=None, *, rack=False):
    if asset:
        objects = [Object(name="workspace", kind="nested", asset=asset, offset=(0, 0))]
        constraints = []
    elif rack:
        objects = [Object(name=f"rack {i + 1}", kind="furniture", asset="f_warehouse_shelf", offset=(0, i))
                   for i in range(4)]
        constraints = [Constraint(subject=obj.name, relation="accessible_approach", target=None,
                                  distance=1, required=True) for obj in objects]
    else:
        objects = [Object(name=f"fixture {i + 1}", kind="furniture", asset=item, offset=None)
                   for i, item in enumerate(FIXTURES[room.activity])]
        constraints = [
            Constraint(subject="fixture 1", relation="accessible_approach", target=None, distance=2, required=True),
            Constraint(subject="fixture 1", relation="against_wall", target=None, distance=1, required=False),
            *(Constraint(subject="fixture 1", relation="near", target=obj.name, distance=4, required=True)
              for obj in objects[1:]),
            *(Constraint(subject=obj.name, relation="accessible_approach", target=None, distance=1, required=True)
              for obj in objects[1:]),
        ]
    return Arrangement(name=f"{room.activity} station {station}", purpose=room.purpose, region=room.name,
                       anchor=at, objects=objects, constraints=constraints)


def _find_template_fit(sketch, arch, room, station, entry, resolve, cancelled, *, check_limit=64):
    asset = entry.id
    (w, h), by_rotation = resolve(asset)
    if any(population - {"loot"} for variants in by_rotation.values() for _, population in variants):
        raise SpatialError("host", f"{asset} would add encounters, vehicles or hazards.")
    if sketch.preserve_base and entry.kind in {"room", "connector"}:
        raise SpatialError("host", f"{asset} needs permission to build architecture.")
    if any(port.mode == "vehicle" for port in entry.ports) and not room.loading:
        raise SpatialError("host", f"{asset} needs a room with vehicle access.")
    unsupported = set(entry.host) - HOST_EVIDENCE
    if unsupported:
        raise SpatialError("host", f"{asset} needs host evidence for {', '.join(sorted(unsupported))}.")
    region = sketch.regions[room.name]
    approach = next((*r.approach, r.z) for r in arch.regions if r.name == room.name)
    access = _room_distances(sketch, approach, region)
    candidates = []
    bounds = _bounds(region)
    for rotation in entry.rotations:
        rw, rh = (h, w) if rotation % 2 else (w, h)
        if rw > bounds[2] - bounds[0] + 1 or rh > bounds[3] - bounds[1] + 1:
            continue
        for rank, group in enumerate(entry.alternatives()):
            if not set(room.approach_roles) <= {port.role for port in group}:
                continue
            primary = next((port for port in group if port.direction not in {"up", "down"}), group[0])
            px, py = rotate_cell(primary.cells[0], rotation, w, h)
            for (ix, iy, z), distance in access.items():
                x, y = ix - px, iy - py
                anchor = (x, y, z)
                if (bounds[0] <= x <= bounds[2] + 1 - rw and bounds[1] <= y <= bounds[3] + 1 - rh
                        and anchor in region):
                    score = sum(_host_matches(
                        sketch, ((u, v, z) for u in range(x, x + rw) for v in range(y, y + rh)), (condition,)
                    ) for condition in entry.preferred_host)
                    candidates.append((-score, distance, rank, x, y, z, rotation, group))
    checked = 0
    rotated = {rotation: [cells for cells, _ in variants] for rotation, variants in by_rotation.items()}
    rejected_host = False
    fitting_host = False
    latest_failure = None
    for _, _, _, x, y, z, rotation, group in sorted(candidates, key=lambda candidate: candidate[:-1]):
        if cancelled():
            raise InterruptedError("Generation cancelled.")
        anchor = (x, y, z)
        if sketch.preserve_base and anchor in sketch.reserved:
            continue
        shape = {(x + rx, y + ry, z) for rx, ry in rotated[rotation][0]}
        port_cells = set().union(*(port.project(anchor, rotation, (w, h))[0] for port in group))
        shared_approach = {
            p for p in shape & sketch.reserved & port_cells
            if all(cells[p[0] - x, p[1] - y] == (None, None) for cells in rotated[rotation])
        }
        if not shape <= region or any(
            p in sketch.occupied or p in sketch.protected or (p in sketch.reserved and p not in shared_approach)
            or sketch.allowed is not None and p not in sketch.allowed
            or sketch.cells[p].furniture
            or (p[0] // 24, p[1] // 24) != (x // 24, y // 24)
            for p in shape
        ):
            continue
        if not _host_matches(sketch, shape, entry.host):
            rejected_host = True
            continue
        fitting_host = True
        if any(port.role and not sketch.site_roles.get(port.role) for port in group):
            latest_failure = "required approach roles are not established by the host"
            continue
        external = [
            cell for port in group for cell in mapgen_reuse.check_port(
                port, anchor, rotation, (w, h), lambda p: _port_tile(sketch, {}, p)
            ) if not cell["inside"] and cell["status"] != "clear"
        ]
        if external:
            cell = external[0]
            latest_failure = f"required clearance {cell['status']} at {cell['position']}"
            continue
        if checked >= check_limit:
            raise SpatialError("fit_search_limit", f"{asset}: approach search limit reached in {room.name}.")
        checked += 1
        try:
            effects = []
            for variant in rotated[rotation]:
                changes = {(x + rx, y + ry, z): sketch.cells[x + rx, y + ry, z].model_copy(
                    update={key: value for key, value in (("terrain", ter), ("furniture", furn))
                            if value is not None})
                    for (rx, ry), (ter, furn) in variant.items()}
                if sketch.preserve_base and any(tile.terrain != sketch.cells[p].terrain for p, tile in changes.items()):
                    raise SpatialError("arrangement", "The nest would change the existing floor.")
                effects.append(changes)
            blocked = {p for changes in effects for p in changes if not sketch.passable(p, changes)}
            clearances, horizontal = set(), set()
            for port in group:
                inside, outside = port.project(anchor, rotation, (w, h))
                if port.role:
                    reachable = sketch.reachable(min(outside), lambda p: p not in shape and sketch.passable(p)
                                                 and (sketch.route_domain is None or p in sketch.route_domain))
                    if not reachable & sketch.site_roles[port.role]:
                        raise SpatialError("access", f"{port.id} cannot reach a {port.role} approach.")
                for changes in effects:
                    observed = mapgen_reuse.check_port(port, anchor, rotation, (w, h),
                                                       lambda p: _port_tile(sketch, changes, p))
                    if any(cell["status"] != "clear" for cell in observed):
                        rejected = next(cell for cell in observed if cell["status"] != "clear")
                        raise SpatialError("access", f"{port.id} {rejected['status']} at {rejected['position']}.")
                clearances.update(inside | outside)
                if port.direction not in {"up", "down"}:
                    horizontal.update(inside | outside)
            sketch.check_routes(arch, effects[0], extra_blocked=blocked, extra_required=horizontal)
            reachable = reachable_points(
                approach, lambda p: p in region and p not in blocked and sketch.passable(p, effects[0]), {},
            )
            if not (clearances & region) <= reachable:
                raise SpatialError("access", "Required openings cannot be reached from the room.")
        except SpatialError as error:
            if error.issue["code"] not in {"arrangement", "access"}:
                raise
            latest_failure = error.issue["message"].rstrip(".")
            continue
        spec = _fixture_spec(room, station, asset, (x, y))
        placed = Placed(name="workspace", asset=asset, kind="nested", at=(x, y, z), rotation=rotation,
                        effect=list(effects[0].items()))
        return Composition(spec=spec, placed=[placed], clearances=sorted(clearances),
                           variant_blocked=sorted(blocked))
    if rejected_host and not fitting_host:
        raise SpatialError("host", f"{asset}: no clear area meets the required host conditions.")
    reason = latest_failure or "no clear footprint on a compatible host inside the editable area and one mapgen tile"
    raise SpatialError("arrangement", f"{asset}: {reason} in {room.name}.", region=room.name)


def _host_matches(sketch, shape, requirements):
    if set(requirements) - HOST_EVIDENCE:
        return False
    for x, y, z in shape:
        p = (x, y, z)
        if p not in sketch.cells:
            return False
        if "clear" in requirements and (p in sketch.protected or p in sketch.occupied or sketch.cells[p].furniture):
            return False
        flags = set(_terrain(sketch, p).get("flags", ()))
        if sketch.cells[p].terrain in sketch.repo.reuse.regional:
            return False
        if "walkable_floor" in requirements and not sketch.passable(p):
            return False
        if "solid_floor" in requirements and flags & {"NO_FLOOR", "DEEP_WATER"}:
            return False
        if "interior" in requirements and any(
            (above := (x + dx, y + dy, z + 1)) not in sketch.cells
            or sketch.cells[above].terrain in sketch.repo.reuse.regional
            or "NO_FLOOR" in _terrain(sketch, above).get("flags", ())
            for dx, dy in product((-1, 0, 1), repeat=2)
        ):
            return False
    return True


def _port_tile(sketch, changes, point):
    tile = changes.get(point) or sketch.cells.get(point)
    if tile is None:
        return None
    ground = sketch.repo.tile_catalog.get(tile.terrain, {})
    flags = ground.get("flags", ())
    return {
        "passable": sketch.passable(point, changes),
        "furniture": tile.furniture,
        "door": ground.get("open"),
        "vertical": [direction for direction in ("up", "down") if f"GOES_{direction.upper()}" in flags],
        "vertical_mode": "ladder" if "LADDER" in flags else "stairs",
    }


def _room_distances(sketch, approach, region):
    distances = {approach: 0} if approach in region and sketch.passable(approach) else {}
    queue = deque(distances)
    while queue:
        point = queue.popleft()
        for neighbor in nearby(point):
            if neighbor in region and neighbor not in distances and sketch.passable(neighbor):
                distances[neighbor] = distances[point] + 1
                queue.append(neighbor)
    return distances


def _template_reader(repo, templates):
    entries = {entry.id: entry for values in templates.values() for entry in values}

    @lru_cache(maxsize=None)
    def template(asset):
        try:
            return repo.reuse.verified(entries[asset])
        except mapgen_reuse.ContractError as error:
            return SpatialError("template", str(error))

    def read(asset):
        result = template(asset)
        if isinstance(result, SpatialError):
            raise result
        return result

    return read


def furnish(repo, sketch, arch, rooms, cancelled, *, templates=None, failures=None, fixture_rooms=()):
    if templates is None:
        templates = template_catalog(repo)
    reference_only = {}
    for layout in layouts(repo):
        if layout.placement is None and layout.kind in {"room", "furnishings", "equipment"}:
            for activity in layout.activities:
                reference_only.setdefault(activity, []).append(layout.id)
    template = _template_reader(repo, templates)
    result = []
    for room in sorted(rooms, key=lambda room: len(sketch.regions[room.name])):
        current = sketch.cells.copy() if failures is not None else None
        reserved = sketch.reserved.copy() if failures is not None else None
        occupied = sketch.occupied.copy() if failures is not None else None
        variant_blocked = sketch.variant_blocked.copy() if failures is not None else None
        groups = [room]
        if room.secondary:
            if room.secondary.activity in (room.activity, "flex") or room.activity == "flex":
                raise SpatialError("program", f"{room.name} needs a distinct working activity for its secondary group.")
            secondary = room.model_copy(update={"activity": room.secondary.activity,
                                                "stations": room.secondary.stations,
                                                "minimum_capacity": [], "secondary": None, "approach_roles": []})
            groups = [secondary, room] if secondary.activity == "receiving" else [room, secondary]
        fitted = []
        try:
            for group in groups:
                fitted.extend(_furnish_group(sketch, arch, group, template, cancelled, templates,
                                             reference_only.get(group.activity, ()), group.name in fixture_rooms))
        except SpatialError as error:
            if failures is None or error.issue["code"] not in {
                "arrangement", "asset", "fit_search_limit", "template", *LAYOUT_BLOCKERS,
            }:
                raise
            sketch.cells, sketch.reserved, sketch.occupied = current, reserved, occupied
            sketch.variant_blocked = variant_blocked
            failures.append({**error.issue, "region": room.name})
        else:
            result.extend(fitted)
    return result


def _furnish_group(sketch, arch, room, template, cancelled, templates, reference_only, allow_fixtures):
    if room.activity == "flex":
        if room.minimum_capacity:
            raise SpatialError("arrangement", f"{room.name}: an unassigned space cannot guarantee capacity.",
                               region=room.name)
        return []
    relevant = [entry for entry in templates.get(room.activity, ()) if entry.kind != "connector"]
    assets = [entry for entry in relevant if any(
        set(room.approach_roles) <= {port.role for port in group} for group in entry.alternatives())]
    fixed_template = lambda asset, turns: nested_effects(sketch.repo, asset, turns, furnishings_only=True)[0]
    result = []
    approach = next(r.approach for r in arch.regions if r.name == room.name)
    remaining = {request.unit: request.count for request in room.minimum_capacity}
    if len(remaining) != len(room.minimum_capacity):
        raise SpatialError("arrangement", f"{room.name}: specify each capacity unit only once.", region=room.name)

    def priority(point):
        distance = abs(point[0] - approach[0]) + abs(point[1] - approach[1])
        return -distance if room.activity == "storage" else distance

    def capacity_score(asset):
        return sum(min(needed, asset.capacity.get(unit, 0)) for unit, needed in remaining.items())

    for station in range(1, room.stations + 1):
        reasons = []
        incomplete = set()
        ranked = sorted(assets, key=capacity_score, reverse=True)
        for asset in ranked:
            if any(remaining.values()) and not capacity_score(asset):
                continue
            try:
                group = _find_template_fit(sketch, arch, room, station, asset, template, cancelled)
                sketch.replay([group])
                result.append(group)
                remaining = {unit: max(0, count - asset.capacity.get(unit, 0)) for unit, count in remaining.items()}
                break
            except SpatialError as error:
                labels = {"template": "Unverified asset", "host": "Incompatible host",
                          "arrangement": "No fit", "fit_search_limit": "Search limit"}
                label = labels.get(error.issue["code"])
                if not label:
                    raise
                reasons.append(f'{label}: {error.issue["message"]}')
                code = error.issue["code"]
                if code in INCOMPLETE_FIT:
                    incomplete.add(code)
        else:
            if reference_only:
                examples = ", ".join(reference_only[:3])
                reasons.append(f"Reference layouts lack a placement contract: {examples}.")
            if incomplete:
                code = "fit_search_limit" if "fit_search_limit" in incomplete else "template"
                raise SpatialError(code, f"{room.name}: no authored placement was confirmed; "
                                   f"compact fixtures were not substituted. {' '.join(reasons)}", region=room.name)
            code = "no_fit" if relevant else "reference_only" if reference_only else "no_layout"
            if any(remaining.values()):
                need = ", ".join(f"{count} {unit}" for unit, count in remaining.items() if count)
                raise SpatialError(code, f"{room.name}: no fitting asset supplies {need}. {' '.join(reasons)}",
                                   region=room.name)
            if room.approach_roles:
                raise SpatialError(code, f"{room.name}: no fitting asset serves "
                                   f"{', '.join(room.approach_roles)}. {' '.join(reasons)}", region=room.name)
            if not reasons:
                reasons.append(f"No reusable asset for {room.activity.replace('_', ' ')}.")
            if room.activity not in FIXTURES or not allow_fixtures:
                raise SpatialError(code, f"{room.name}: {' '.join(reasons)}", region=room.name,
                                   fixture_option=room.activity in FIXTURES)
            if room.activity == "storage":
                try:
                    group = sketch.compose(_fixture_spec(room, station, rack=True), arch, fixed_template,
                                           cancelled, priority=priority)
                    group.fallback_reasons = reasons
                    result.append(group)
                    continue
                except SpatialError as error:
                    if error.issue["code"] != "arrangement":
                        raise
            try:
                group = sketch.compose(_fixture_spec(room, station), arch, fixed_template, cancelled, priority=priority)
                group.fallback_reasons = reasons
                result.append(group)
            except SpatialError as error:
                if error.issue["code"] != "arrangement":
                    raise
                raise SpatialError("arrangement",
                                   f"{room.name}: no compact fixture group fits. {' '.join(reasons)}",
                                   region=room.name) from error
    if any(remaining.values()):
        need = ", ".join(f"{count} {unit}" for unit, count in remaining.items() if count)
        raise SpatialError("arrangement", f"{room.name}: more stations are needed for {need}.", region=room.name)
    return result


def restrict_travel(sketch):
    sketch.route_domain = {p for p, tile in sketch.cells.items()
                           if tile.terrain != "t_grass" and tile.terrain not in sketch.repo.reuse.regional
                           and sketch._tile_passable(tile)}


def describe_access(sketch, arch, rooms):
    def passable(point):
        return (sketch.route_domain is None or point in sketch.route_domain) and sketch.passable(point)

    rooms_by_name = {room.name: room for room in rooms}
    service_x = min((p[0] for room in rooms if room.access == "service" for p in sketch.regions[room.name]),
                    default=None)
    reach = {}
    if not sketch.base and len(arch.entries) >= 2:
        def public(point):
            return (service_x is None or point[0] < service_x - 1) and passable(point)

        def service(point):
            return (service_x is None or point[0] >= service_x - 1) and passable(point)

        for access, entry, test in zip(("public", "service"), arch.entries, (public, service)):
            reach[access] = entry, sketch.reachable(entry, test)
    doors = {}
    routes = []
    for region in arch.regions:
        room = rooms_by_name[region.name]
        inside = sketch.regions[room.name]
        boundary = {neighbor for cell in inside for neighbor in nearby(cell)}
        doors[room.name] = {p for p in boundary if passable(p) and
                            sketch.repo.tile_catalog[sketch.cells[p].terrain].get("open")}
        approach = (*region.approach, region.z)
        route = {"room": room.name, "doors": sorted(doors[room.name])}
        if sketch.preserve_base:
            reached = sketch.reachable(approach, lambda p: (p in inside or p in doors[room.name]) and passable(p))
            route.update({"interior_approach": approach,
                          "doors_reachable_from_inside": sorted(doors[room.name] & reached)})
        if room.access in reach:
            entry, reached = reach[room.access]
            route.update({"zone_entry": entry, "reachable_within_zone": approach in reached})
        if room.loading and not sketch.base:
            x = approach[0]
            apron = next((p for p in arch.entries[2:] if p[0] == x and p[2] == approach[2]), None)
            if apron:
                reached = sketch.reachable(apron, lambda p: (p in inside or x - 2 <= p[0] < x + 2) and passable(p))
                route.update({"freight_entry": apron, "reachable_from_freight_apron": approach in reached})
        routes.append(route)
    direct = []
    for i, a in enumerate(doors):
        for b in list(doors)[i + 1:]:
            if shared := doors[a] & doors[b]:
                direct.append({"rooms": [a, b], "doors": sorted(shared)})
    return {"room_routes": routes, "room_to_room_doors": direct}


def place_props(sketch, arch, props):
    reachable = sketch.reachable(arch.entries[0], lambda p: p in sketch.route_domain and sketch.passable(p))
    result, used = [], set()
    for prop in props:
        if prop.room not in sketch.regions:
            raise SpatialError("program", f"The environmental detail names an unknown room: {prop.room}.")
        if prop.item not in sketch.repo.assets["item"]:
            raise SpatialError("asset", f"Unknown item ID for {prop.room}: {prop.item}.")
        surfaces = [
            p for p in sketch.regions[prop.room] & sketch.occupied - sketch.reserved - used
            if sketch.cells[p].furniture and sketch.cells[p].furniture != "f_chair"
            and (p in reachable or any(n in reachable for n in nearby(p)))
        ]
        if not surfaces:
            raise SpatialError("program_fit", f"No reachable fixture can hold {prop.item} in {prop.room}.")
        point = min(surfaces)
        result.append(Entity(kind="item", asset=prop.item, at=point, chance=100, rotation=0))
        used.add(point)
    return result


def _terrain(sketch, point):
    return sketch.repo.tile_catalog.get(sketch.cells[point].terrain, {})


def _room_floor(sketch, seed):
    ground = _terrain(sketch, seed)
    flags = set(ground.get("flags", ()))
    return (sketch.cells[seed].terrain != "t_grass" and sketch.cells[seed].terrain not in sketch.repo.reuse.regional
            and ground.get("move_cost", 0) > 0 and not ground.get("open")
            and not flags & {"GOES_UP", "GOES_DOWN", "NO_FLOOR", "DEEP_WATER", "DOOR"})


def _components(cells):
    remaining = set(cells)
    for seed in sorted(cells):
        if seed in remaining:
            component = reachable_points(seed, cells.__contains__, {})
            remaining.difference_update(component)
            yield component


def _shell_zones(sketch):
    floor = {p for p in sketch.cells if _room_floor(sketch, p)}
    relevant = floor & sketch.allowed
    zones, cuts, corridors = {}, set(), set()
    for point in sorted(relevant):
        x, y, z = point
        for dx, dy in ((1, 0), (0, 1)):
            if (x - dx, y - dy, z) in floor:
                continue
            strip = []
            for step in range(4):
                p = x + dx * step, y + dy * step, z
                if p not in floor:
                    break
                strip.append(p)
            if not (1 <= len(strip) <= 3) or (x + dx * len(strip), y + dy * len(strip), z) in floor:
                continue
            if ((x - dx, y - dy, z) not in sketch.cells
                    or (x + dx * len(strip), y + dy * len(strip), z) not in sketch.cells):
                continue
            sides = [{(a + dy * sign, b + dx * sign, z) for a, b, z in strip} for sign in (-1, 1)]
            if not all(side <= floor for side in sides):
                continue
            run = 1
            for sign in (-1, 1):
                for offset in range(sign, 6 * sign, sign):
                    segment = {(a + dy * offset, b + dx * offset, z) for a, b, z in strip}
                    if not segment <= floor or any(
                        (a + dy * offset, b + dx * offset, z) in floor
                        for a, b in ((x - dx, y - dy), (x + dx * len(strip), y + dy * len(strip)))
                    ):
                        break
                    run += 1
            if run >= 5:
                corridors.update(strip)
            elif all(any((a + dy * sign, b + dx * sign, z) in floor for a, b in (
                    (x - dx, y - dy), (x + dx * len(strip), y + dy * len(strip)),
            )) for sign in (-1, 1)):
                cuts.update(strip)
    for run in list(_components(corridors)):
        mouths = {p for cell in run for p in nearby(cell) if p not in corridors and (
            p in floor or p in sketch.cells and (
                _terrain(sketch, p).get("open") or
                {"GOES_UP", "GOES_DOWN"} & set(_terrain(sketch, p).get("flags", ()))
            )
        ) and sketch.passable(p)}
        if not mouths or reachable_points(min(mouths), mouths.__contains__, {}) == mouths:
            corridors.difference_update(run)
    access = cuts | corridors
    floor.difference_update(access)
    for seed in sorted(relevant - access):
        if seed in zones:
            continue
        zone = reachable_points(seed, floor.__contains__, {})
        zones.update(dict.fromkeys(zone, zone))
    return zones, access


def _portal_cells(sketch, cells):
    return {p for cell in cells for p in nearby(cell)
            if p in sketch.cells and _terrain(sketch, p).get("open") and sketch.passable(p)}


def _bounds(cells):
    xs, ys, _ = zip(*cells)
    return min(xs), min(ys), max(xs), max(ys)


def survey_rooms(sketch, focus, *, cancelled=None, unavailable=()):
    zones, access = _shell_zones(sketch)
    remaining = sketch.allowed - access
    candidates = []
    for seed in sorted(remaining):
        if seed not in remaining:
            continue
        plate = zones.get(seed, set())
        remaining.difference_update(plate or {seed})
        in_scope = plate & sketch.allowed
        if len(in_scope) < 4:
            continue
        scoped = {p for p in in_scope if focus is None or focus.includes(p)}
        for component in _components(scoped):
            if len(component) < 4:
                continue
            available = {p for p in component - sketch.protected - sketch.reserved if not sketch.cells[p].furniture}
            occupied_by = [name for name, region in sketch.regions.items() if component & region]
            seed = min(available or component, key=lambda p: (sum(n not in component for n in nearby(p)), p))
            doors = _portal_cells(sketch, component)
            links = sorted({p for cell in component for p in nearby(cell) if p in access and sketch.passable(p)})
            furnishings = Counter(sketch.cells[p].furniture for p in component if sketch.cells[p].furniture)
            roles = {role: sorted(points & (component | doors | set(links)))
                     for role, points in sketch.site_roles.items() if points & (component | doors | set(links))}
            candidates.append(({
                "seed": seed, "terrain": sketch.cells[seed].terrain,
                "plate_bounds": _bounds(plate), "within_scope_bounds": _bounds(component),
                "scoped_cells": len(component), "unoccupied_tiles": len(available),
                "assigned_in_this_area": occupied_by, "door_tiles": sorted(doors)[:12],
                "open_connections": links[:12],
                "door_cell_count": len(doors), "open_connection_count": len(links),
                "protected_approaches": len(set().union(*_thresholds(sketch, component, plate, access))),
                "existing_furniture": sorted(furnishings.items(), key=lambda pair: (-pair[1], pair[0]))[:4],
                "site_roles": roles,
                "needs_explicit_bounds": component != plate,
            }, component, plate))

    def priority(candidate):
        item = candidate[0]
        return (not item["site_roles"], not item["unoccupied_tiles"], not item["door_tiles"],
                bool(item["assigned_in_this_area"]),
                -item["scoped_cells"], item["seed"])

    selected = sorted(candidates, key=priority)[:24]
    if cancelled is not None:
        templates = template_catalog(sketch.repo)
        template = _template_reader(sketch.repo, templates)
        allowed = sketch.allowed - set(unavailable)
        for item, cells, plate in selected:
            if cancelled():
                raise InterruptedError("Generation cancelled.")
            item["authored_fit"] = _survey_template_fit(sketch, item["seed"], cells, plate, access, allowed,
                                                       templates, template, cancelled)
    return [item for item, _, _ in selected]


def surveyed_assignments(sketch, survey):
    measured = {tuple(area["seed"]): area for area in survey}
    zones = None

    def resolve(room, seed, bounds):
        nonlocal zones
        area = measured.get(seed)
        if area is None:
            raise SpatialError("scope", f"{room.name}: select a seed from the surveyed floor plates.")
        x1, y1, x2, y2 = area["within_scope_bounds"]
        if bounds:
            a, b, c, d = bounds
            if not (x1 <= a <= c <= x2 and y1 <= b <= d <= y2):
                raise SpatialError("scope", f"{room.name}: keep the selection inside the surveyed plate.")
            if not (a <= seed[0] <= c and b <= seed[1] <= d):
                if zones is None:
                    zones, _ = _shell_zones(sketch)
                choices = {p for p in zones[seed] & sketch.allowed if a <= p[0] <= c and b <= p[1] <= d}
                components = list(_components(choices))
                if len(components) != 1 or len(choices) < 4:
                    raise SpatialError("scope", f"{room.name}: select one connected part of the surveyed plate.")
                seed = min(choices, key=lambda p: (not sketch.passable(p), sum(n not in choices for n in nearby(p)), p))
        elif area["needs_explicit_bounds"]:
            bounds = (x1, y1, x2, y2)
        anchors = sketch.site_roles.get(room.activity, set()) & sketch.allowed
        if anchors:
            if zones is None:
                zones, _ = _shell_zones(sketch)
            scoped = zones.get(seed, set()) & anchors
            if bounds:
                a, b, c, d = bounds
                scoped = {p for p in scoped if a <= p[0] <= c and b <= p[1] <= d}
            if not scoped:
                raise SpatialError("scope", f"{room.name}: use the authored {room.activity} location in this scope.")
        return ExistingRoom(room=room, seed=seed, bounds=bounds)

    return resolve


def selected_room(sketch, room, focus):
    candidates = survey_rooms(sketch, focus)
    if not candidates:
        raise SpatialError("scope", "The selection does not contain a usable room or open zone.")
    if len(candidates) != 1:
        raise SpatialError("scope", "The selection spans several rooms. Select only the room you want to pin.")
    return ExistingRoom(room=room, seed=candidates[0]["seed"], bounds=focus.bounds)


def reuse_activities(repo):
    result = {}
    for layout in layouts(repo):
        activities = result.setdefault(layout.kind, {"contract_declared": set(), "reference_only": set()})
        status = "reference_only" if layout.placement is None else "contract_declared"
        activities[status].update(layout.activities)
    return {kind: {status: sorted(activities) for status, activities in by_status.items()}
            for kind, by_status in sorted(result.items())}


def find_layouts(repo, activities, kind):
    catalog = tuple(layout for layout in layouts(repo)
                    if layout.kind == kind and any(activity in layout.activities for activity in activities))
    result = {}
    for activity in activities:
        matches = {"contract_declared": [], "reference_only": []}
        for layout in catalog:
            if activity not in layout.activities:
                continue
            info = mapgen_reuse.describe_layout(layout)
            if entry := layout.placement:
                info.update(host=entry.host, preferred_host=entry.preferred_host,
                            capacity=entry.capacity, rotations=entry.rotations, access=entry.access,
                            ports=[[p.id, p.mode, p.direction, len(p.cells), p.clearance, p.role] for p in entry.ports])
            matches[info["status"]].append(info)
        result[activity] = {status: {"matches": entries[:4], "total": len(entries)}
                            for status, entries in matches.items()}
    return result


def _thresholds(sketch, cells, plate, access):
    portals = _portal_cells(sketch, cells)
    adjacent = {p for cell in cells for p in nearby(cell) if sketch.passable(p)}
    vertical = {p for p in adjacent if {"GOES_UP", "GOES_DOWN"} & set(_terrain(sketch, p).get("flags", ()))}
    travel = portals | vertical | (adjacent & access)
    thresholds = {cell for p in travel for cell in nearby(p) if cell in cells and sketch.passable(cell)}
    thresholds.update(p for p in cells if sketch.passable(p) and
                      any(n in plate and n not in cells and sketch.passable(n) for n in nearby(p)))
    return thresholds, travel


def _imported_region(sketch, name, purpose, seed, cells, plate, access):
    thresholds, travel = _thresholds(sketch, cells, plate, access)
    inside = min(thresholds, key=lambda p: (abs(p[0] - seed[0]) + abs(p[1] - seed[1]), p), default=seed)
    if not sketch.passable(inside):
        raise SpatialError("access", f"No usable approach to {name}.")
    xmin, ymin, xmax, ymax = _bounds(cells)
    region = Region(name=name, purpose=purpose, z=seed[2], floor=sketch.cells[seed].terrain, wall=None,
                    outline=rectangle(xmin, ymin, xmax + 1, ymax + 1), approach=inside[:2])
    return region, inside, thresholds | travel


def _survey_template_fit(sketch, seed, cells, plate, access, allowed, templates, template, cancelled):
    try:
        region, inside, reserved = _imported_region(sketch, "candidate", "survey", seed, cells, plate, access)
    except SpatialError as error:
        return {"unavailable": error.issue["message"]}
    if len(reserved) > 240:
        return {"unavailable": "Too many protected approaches; choose a smaller area."}
    arch = Architecture(floors=[], regions=[region], surfaces=[], entries=[inside],
                        reserves=sorted(reserved), stairs=[], road=None)
    probe = copy(sketch)
    probe.allowed = allowed
    probe.regions = {region.name: cells}
    probe.reserved = sketch.reserved | reserved | {inside}
    fits, limited = [], []
    for activity, entries in templates.items():
        room = RoomProgram(name=region.name, purpose=region.purpose, activity=activity,
                           access="service", loading=any(p.mode == "vehicle" for entry in entries for p in entry.ports),
                           width=4, depth=4)
        search_limited = False
        for entry in entries:
            if cancelled():
                raise InterruptedError("Generation cancelled.")
            try:
                group = _find_template_fit(probe, arch, room, 1, entry, template, cancelled, check_limit=8)
            except SpatialError as error:
                code = error.issue["code"]
                if code not in {"template", "host", "arrangement", "fit_search_limit"}:
                    raise
                search_limited |= code == "fit_search_limit"
            else:
                placed = group.placed[0]
                fits.append([activity, entry.id, placed.at, placed.rotation * 90])
                break
        else:
            if search_limited:
                limited.append(activity)
    return {"placements": fits[:6], "other_fitting_activities": [p[0] for p in fits[6:]],
            "search_limited": limited}


def imported_reserves(sketch, masks):
    zones, access = _shell_zones(sketch)
    reserves = set()
    for cells in masks.values():
        plates = {id(zones[p]): zones[p] for p in cells if p in zones}
        plate = set().union(*plates.values())
        thresholds, travel = _thresholds(sketch, cells, plate, access)
        reserves.update(thresholds | travel)
    floors = {z for cells in masks.values() for _, _, z in cells}
    reserves.update(p for role in mapgen_reuse.APPROACH_ROLES for p in sketch.site_roles.get(role, ())
                    if p[2] in floors and sketch.passable(p))
    return reserves


def import_rooms(sketch, assignments, cancelled, *, focus=None):
    """Use walls, doors and constrictions to define rooms; keep through-routes out of the fit."""
    regions, masks, entries, reserves = [], {}, set(), set()
    zones, access = _shell_zones(sketch)
    for assignment in assignments:
        room, seed = assignment.room, assignment.seed
        if cancelled():
            raise InterruptedError("Generation cancelled.")
        if room.name in masks or seed not in sketch.cells or seed not in sketch.allowed:
            raise SpatialError("scope", f"Choose a distinct room and a seed within the edit area: {room.name}.")
        plate = zones.get(seed, set())
        if not plate:
            raise SpatialError("scope", f"Choose the interior floor rather than a doorway for {room.name}.")
        if assignment.bounds:
            x1, y1, x2, y2 = assignment.bounds
            clipped = {p for p in plate if x1 <= p[0] <= x2 and y1 <= p[1] <= y2}
            if seed not in clipped:
                raise SpatialError("scope", f"{room.name}'s interior seed must be within its bounds.")
            cells = reachable_points(seed, clipped.__contains__, {})
        else:
            cells = plate
        if len(cells) < 4:
            raise SpatialError("scope", f"{room.name} needs at least four connected interior tiles.")
        if not cells <= sketch.allowed or (focus and any(not focus.includes(p) for p in cells)):
            raise SpatialError("scope", f"The floor plate for {room.name} extends beyond the proposed scope.")
        if any(cells & other for other in masks.values()):
            raise SpatialError("scope", f"{room.name} selects an already assigned floor plate.")
        region, inside, protected = _imported_region(sketch, room.name, room.purpose, seed, cells, plate, access)
        regions.append(region)
        masks[room.name] = cells
        entries.add(inside)
        reserves.update(protected)
    floors = {z for cells in masks.values() for _, _, z in cells}
    reserves.update(p for role in mapgen_reuse.APPROACH_ROLES for p in sketch.site_roles.get(role, ())
                    if p[2] in floors and sketch.passable(p))
    if len(entries) > 12 or len(reserves) > 240:
        raise SpatialError("scope", "The assignments have too many approaches to protect. Use fewer distinct zones.")
    arch = Architecture(floors=[], regions=regions, surfaces=[], entries=sorted(entries),
                        reserves=sorted(reserves), stairs=[], road=None)
    return arch, masks


def validate_program(program):
    names = {room.name for room in program.rooms}
    if len(names) != len(program.rooms):
        raise SpatialError("program", "Each functional space needs a distinct name.")
    program = program.model_copy(update={"rooms": _ordered_rooms(program)})
    if any(room.loading and room.access == "public" for room in program.rooms):
        raise SpatialError("program", "Freight loading needs a staff-side room.")
    if any(room.loading and room.z != 0 for room in program.rooms):
        raise SpatialError("program", "Roadside freight access must be on the ground floor.")
    levels = sorted({room.z for room in program.rooms})
    if 0 not in levels or levels != list(range(levels[0], levels[-1] + 1)):
        raise SpatialError("program", "A generated building needs a ground floor and contiguous occupied floors.")
    return program, levels


def size_for_nests(repo, program):
    templates = template_catalog(repo)
    resolve = _template_reader(repo, templates)
    rooms = []
    for room in program.rooms:
        candidates = []
        for entry in templates.get(room.activity, ()):
            if entry.kind == "connector" or not any(
                set(room.approach_roles) <= {p.role for p in choice} for choice in entry.alternatives()
            ):
                continue
            try:
                (w, h), _ = resolve(entry.id)
            except SpatialError:
                continue  # The fitter reports unverified assets when placement is attempted.
            for turns in entry.rotations:
                width, depth = (h, w) if turns % 2 else (w, h)
                width, depth = max(room.width, width), max(room.depth, depth)
                if width <= 18 and depth <= 18:
                    candidates.append((width * depth, width, depth))
        if candidates:
            _, width, depth = min(candidates)
            room = room.model_copy(update={"width": width, "depth": depth})
        rooms.append(room)
    return program.model_copy(update={"rooms": rooms})


def plan(repo, program, cancelled, *, fixture_rooms=()):
    program, levels = validate_program(program)
    program = size_for_nests(repo, program)
    floor_of = {room.name: room.z for room in program.rooms}
    floors = {z: program.model_copy(update={
        "rooms": [room for room in program.rooms if room.z == z],
        "links": [link for link in program.links if floor_of[link.source] == floor_of[link.destination] == z],
    }) for z in levels}
    left = MARGIN if levels == [0] else 6
    last_problem = None
    layout_blocker = None
    incomplete_fit = None
    for size in ((24, 24), (48, 24), (24, 48), (48, 48), (72, 48)):
        layouts = [nsmallest(8, _layouts(floors[z], *size, left=left), key=lambda part: part[:2]) for z in levels]
        for layout in nsmallest(8, product(*layouts), key=lambda parts: tuple(sum(p[i] for p in parts) for i in (0, 1))):
            if cancelled():
                raise InterruptedError("Generation cancelled.")
            try:
                arch = _combine_floors(size, {
                    z: _architecture(floors[z], size, part, left=left, ground=z == 0)
                    for z, part in zip(levels, layout)
                }, left)
                sketch = Sketch(repo)
                sketch.architecture(arch)
                restrict_travel(sketch)
                sketch.check_routes(arch)
                compositions = furnish(repo, sketch, arch, program.rooms, cancelled, fixture_rooms=fixture_rooms)
            except SpatialError as error:
                if error.issue["code"] in {"no_layout", "reference_only"}:
                    raise
                if error.issue["code"] in INCOMPLETE_FIT and incomplete_fit is None:
                    incomplete_fit = error
                if error.issue["code"] in LAYOUT_BLOCKERS and layout_blocker is None:
                    layout_blocker = error
                last_problem = error.issue
                continue
            return arch, compositions
    if incomplete_fit:
        raise incomplete_fit
    if layout_blocker:
        raise layout_blocker
    raise SpatialError("program_fit", "The required rooms, circulation and equipment do not fit together.",
                       problem=last_problem)
