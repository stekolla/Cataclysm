"""Expand a ground-level row of marked bays into ordinary terrain and native vehicle placements."""

from collections import defaultdict
from typing import Literal

from pydantic import Field, StrictInt

from .design import Model, Name, OMT_SIZE, Position, SpatialError, Tile, reachable_points, rotate
from .generation_content import DIRECTIONS


MARKING_TERRAIN = {"t_pavement_w", "t_pavement_y"}


def dimensions(parts):
    xs, ys = zip(*parts)
    return {"width": max(ys) - min(ys) + 1, "depth": max(xs) - min(xs) + 1}


class Vehicle(Model):
    prototype: Name
    chance: StrictInt = Field(default=100, ge=1, le=100)
    status: Literal[-1, 0, 1] = Field(default=-1, description="-1 ordinary, 0 pristine, 1 randomized damage.")
    fuel: StrictInt = Field(default=-1, ge=-1, le=100)
    locked: bool | None = None

    def condition(self):
        return self.model_dump(include={"status", "fuel", "locked"}, exclude_defaults=True)


class ParkedVehicle(Vehicle):
    bay: StrictInt = Field(ge=0, description="Zero-based, from west or north.")
    backed_in: bool = False


class ParkingRow(Model):
    at: Position = Field(description="NW of marked rectangle, including stripes, excluding the aisle.")
    entry: Literal["north", "east", "south", "west"] = Field(description="Side facing the drive aisle.")
    access: Name = Field(description="ID of a vehicular or shared property access.")
    bays: StrictInt = Field(ge=1, le=24)
    width: StrictInt = Field(default=4, ge=3, le=12, description="At least four clear cells between shared stripes.")
    depth: StrictInt = Field(default=6, ge=4, le=24)
    aisle: StrictInt = Field(default=5, ge=3, le=24)
    vehicles: list[ParkedVehicle] = Field(default_factory=list, max_length=24)

    def cells(self, aisle=False):
        """Parallel rows may share the lane but never a bay or boundary stripe."""
        dx, dy = DIRECTIONS[self.entry]
        for i in range((self.width + 1) * self.bays + 1):
            for j in range(-self.aisle, 0) if aisle else range(self.depth):
                offset = self.depth - 1 - j if dx + dy > 0 else j
                x, y = self.at
                yield (x + (offset if dx else i), y + (i if dx else offset), 0), i % (self.width + 1) == 0

    def placements(self, repo):
        seen = set()
        for spec in self.vehicles:
            if spec.bay >= self.bays or spec.bay in seen:
                raise SpatialError("parking", f"Choose one vehicle per bay in 0..{self.bays - 1}.")
            seen.add(spec.bay)
            parts = repo.vehicle_footprints.get(spec.prototype)
            if not parts:
                raise SpatialError("parking", f"Unknown or unresolved vehicle footprint: {spec.prototype}.")
            angle = ({"north": 90, "east": 180, "south": 270, "west": 0}[self.entry]
                     + 180 * spec.backed_in) % 360
            xs, ys = zip(*(rotate(p, angle // 90) for p in parts))
            w, h = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
            x, y = self.at
            offset = 1 + (self.width + 1) * spec.bay
            if self.entry in ("north", "south"):
                x += offset
                width, height = self.width, self.depth
            else:
                y += offset
                width, height = self.depth, self.width
            if w > width or h > height:
                raise SpatialError("parking", f"{spec.prototype} needs {w}x{h} in this orientation, got {width}x{height}.")
            x += (width - w) // 2
            y += (height - h) // 2
            if x // OMT_SIZE != (x + w - 1) // OMT_SIZE or y // OMT_SIZE != (y + h - 1) // OMT_SIZE:
                raise SpatialError("parking", "Keep each parked vehicle on one OMT.")
            if not min(xs) <= 0 <= max(xs) or not min(ys) <= 0 <= max(ys):
                raise SpatialError("parking", "Choose a vehicle with its origin within the footprint.")
            x, y = x - min(xs), y - min(ys)
            yield (x, y, 0), "place_vehicles", {
                "x": x, "y": y, "vehicle": spec.prototype, "rotation": angle, "chance": spec.chance, **spec.condition(),
            }


def paint(site, fixed):
    sketch = site.sketch
    bays, lanes, vehicles = set(), set(), []
    for row in site.plan.parking:
        for aisle in (False, True):
            for p, stripe in row.cells(aisle):
                site.require_owned(p)
                if (p in bays or p in site.boundaries or p in fixed
                        or not aisle and (p in lanes or p in sketch.reserved)):
                    raise SpatialError("parking", f"Parking conflicts with a structure or reservation at {p}.")
                if not site.clear(p, "vehicular") or sketch.cells[p].terrain not in {
                    "t_grass", "t_grass_dead", "t_dirt", "t_pavement", "t_pavement_y", "t_concrete",
                }:
                    raise SpatialError("parking", f"Parking would replace {sketch.cells[p].terrain} at {p}. "
                                       "Keep walks, planted areas and building floors outside the row and aisle.")
                terrain = "t_pavement_y" if stripe and not aisle else "t_pavement"
                sketch.asset("terrain", terrain)
                sketch.cells[p] = Tile(terrain=terrain)
                (lanes if aisle else bays).add(p)
        vehicles.extend(row.placements(sketch.repo))
    sketch.reserved.update(bays | lanes)
    return bays, vehicles


def check_markings(site):
    """Detect manually painted stalls while allowing ordinary pavement markings."""
    for row in site.plan.parking:
        if row.width < 4:
            raise SpatialError("parking", f"Parking row at {row.at} needs at least four clear cells per bay.")
    terrain = {p[:2]: tile.terrain for p, tile in site.sketch.cells.items() if p[2] == 0}
    stripes = {p for p, ident in terrain.items() if ident in MARKING_TERRAIN
               and (*p, 0) not in site.parking_bays}
    if not stripes:
        return
    parking_spaces = {space.name for z, level in site.plan.levels() if z == 0
                      for space in level.spaces if "vehicle_parking" in space.activities}
    for axis in (0, 1):

        def xy(along, across):
            return (along, across) if axis == 0 else (across, along)

        def plain_pavement(start, stop, left, right):
            return all(terrain.get(xy(a, b)) == "t_pavement"
                       for a in range(start, stop) for b in range(left, right))

        parallel = defaultdict(list)
        for p in sorted(stripes):
            start, across = p[axis], p[1 - axis]
            if xy(start - 1, across) in stripes:
                continue
            stop = start + 1
            while xy(stop, across) in stripes:
                stop += 1
            if 4 <= stop - start <= 24:
                parallel[start, stop].append(across)

        for (start, stop), lines in parallel.items():
            previous_gap = None
            lines.sort()
            for left, right in zip(lines, lines[1:]):
                gap = right - left
                center = (*xy((start + stop) // 2, (left + right) // 2), 0)
                if not 3 <= gap <= 13 or not plain_pavement(start, stop, left + 1, right):
                    previous_gap = None
                    continue
                # A single pair can be a travel lane. Repeated bays of the same width
                # with a clear aisle distinguish parking outside a named parking space.
                has_aisle = (plain_pavement(start - 1, start, left, right + 1)
                             or plain_pavement(stop, stop + 1, left, right + 1))
                if site.space_at.get(center) in parking_spaces or gap == previous_gap and has_aisle:
                    position = (*xy(start, left), 0)
                    raise SpatialError("parking", f"Use a structured parking row for marked stalls near {position}. "
                                       "Reserve plain pavement and provide at least four clear cells per bay.",
                                       position=position)
                previous_gap = gap if has_aisle else None


def check_driveways(site):
    """Slide a square as wide as the car from the property edge to the aisle, ignoring turn radius."""
    if not site.plan.parking:
        return
    if blocked := site.parking_bays & site.access_points:
        raise SpatialError("parking", f"Move stalls off the declared approach at {min(blocked)}.")
    usable = {p for p, tile in site.sketch.cells.items() if p[2] == 0 and p not in site.parking_bays
              and tile.terrain in {"t_pavement", "t_pavement_y", "t_concrete", "t_dirt"}
              and site.clear(p, "vehicular")}
    footprints = site.sketch.repo.vehicle_footprints
    accesses = {a.id: a for a in site.plan.access if a.mode != "pedestrian"}
    for row in site.plan.parking:
        access = accesses.get(row.access)
        if not access:
            raise SpatialError("parking", f"Choose a shared or vehicular access for parking, got {row.access}.")
        dx, dy = DIRECTIONS[access.edge]
        edge = site.access_starts(access)
        width = max([3] + [dimensions(footprints[v.prototype])["width"] for v in row.vehicles])
        # Represent each square by its northwest corner, including on east/south approaches.
        starts = {(x - max(0, dx) * (width - 1), y - max(0, dy) * (width - 1), z)
                  for x, y, z in edge[:max(0, len(edge) - width + 1)]}
        lane = {p for p, _ in row.cells(True)}
        start = min(lane)

        def fits(point):
            x, y, z = point
            return all((x + i, y + j, z) in usable for i in range(width) for j in range(width))

        if row.aisle < width or not starts or not starts & reachable_points(start, fits, {}):
            raise SpatialError("parking", f"Connect {row.access} to the {row.entry} aisle at {row.at} "
                               f"with a clear drive at least {width} cells wide. Exclude stalls and sidewalks.")


def verify_native(site, generated, result):
    """Compare actual vehicle parts after world rotation, including optional spawns when present."""
    if not site.parked_vehicles:
        return
    vehicles = {tuple(v["position"]): v for v in result["vehicles"]}
    for point, _, spec in site.parked_vehicles:
        vehicle = vehicles.get(tuple(generated[point]["position"]))
        if vehicle is None and spec["chance"] < 100:
            continue
        parts = site.sketch.repo.vehicle_footprints[spec["vehicle"]]
        parts = (rotate(p, spec["rotation"] // 90) for p in parts)
        expected = {tuple(generated[point[0] + x, point[1] + y, point[2]]["position"]) for x, y in parts}
        if (not vehicle or vehicle["id"] != spec["vehicle"]
                or set(map(tuple, vehicle["footprint"])) != expected):
            raise SpatialError("native_content", f"Engine vehicle at {point} differs from planned {spec['vehicle']}.")


class PivotPlacement(Vehicle):
    at: Position
    rotation: Literal[0, 90, 180, 270] = 0

    def preview(self):
        # Draft cells use the renderer's vehicle marker until native generation selects the part sprite.
        return {"equipment": self.prototype, "visual": {"part": f"vehicle:{self.prototype}", "direction": self.rotation}}

    def footprint(self, repo, z):
        x, y = self.at
        parts = repo.vehicle_footprints.get(self.prototype)
        if not parts or repo.design.metadata("vehicle", self.prototype).get("placement") == "internal":
            raise SpatialError("vehicle", f"Unavailable equipment: {self.prototype}.")
        return {(x + a, y + b, z) for a, b in (rotate(p, self.rotation // 90) for p in parts)}


class DrawingEquipment(PivotPlacement):
    """Absolute vehicle pivot before the containing room has been named."""
    status: Literal[-1, 0, 1] = Field(default=0, description="Use pristine (0) for required equipment.")


class Equipment(PivotPlacement):
    space: Name


def place_equipment(site, spec):
    if spec.space not in site.approaches:
        raise SpatialError("vehicle", f"Unknown equipment or space: {spec.prototype} in {spec.space}.")
    x, y = spec.at
    z = site.approaches[spec.space][2]
    shape = spec.footprint(site.sketch.repo, z)
    for p in shape | {(x, y, z)}:
        if (site.space_at.get(p) != spec.space or not site.walkable(p, "vehicle")
                or p in site.sketch.reserved or p in site.sketch.protected
                or (p[0] // OMT_SIZE, p[1] // OMT_SIZE) != (x // OMT_SIZE, y // OMT_SIZE)):
            raise SpatialError("vehicle", f"{spec.prototype} needs clear floor in {spec.space} on one OMT at {p}.",
                               position=p, space=spec.space, pivot=spec.at, rotation=spec.rotation,
                               footprint=sorted(shape)[:48])
    site.sketch.reserved.update(shape)
    site.equipment_cells.update(shape)
    site.parked_vehicles.append(((x, y, z), "place_vehicles", dict(
        x=x, y=y, vehicle=spec.prototype, rotation=spec.rotation, chance=spec.chance,
        merge_wrecks=False, **spec.condition(),
    )))
    return shape
