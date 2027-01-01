"""Explicit construction plans, independent of the layout and furnishing planners."""

import json
from collections import Counter, defaultdict
from itertools import groupby
from typing import Literal

from pydantic import Field, StrictBool, StrictInt, model_validator
from pydantic.json_schema import SkipJsonSchema

from . import arrangements, parking, site_features, siting, structures
from .design import (
    MAX_FLOORS, MAX_FLOOR_SIDE, MAX_FLOOR_TILES, MAX_SURFACES_PER_FLOOR, OMT_SIZE, Architecture, Floor,
    Model, Name, Position, Position3, Road, Sketch, SpatialError, Surface, Tile, nearby, points, reachable_points,
)
from .furnishing import FurnishingArrangement, Part, Plant, Toilet, Vending, furnish
from .generation_content import DIRECTIONS, compile_new_draft, native_tiles, validate_content
from .parking import ParkingRow
from .population import (
    ConstructionPopulation, Encounter, ExactItem, GroupStock, Stock, TerrainStock, resolve_population,
    site_population, stock_coverage,
)
from .repository import mapgen_reuse
from .siting import Edge, SiteIntent

from location_design import physical_requirements

SIZE = OMT_SIZE
Axis = Literal["ns", "ew"]
NORMAL = {"ns": (0, 1), "ew": (1, 0)}


class Footprint(Model):
    rect: tuple[StrictInt, StrictInt, StrictInt, StrictInt] | None = None
    polygon: list[Position] | None = Field(default=None, min_length=4, max_length=24)

    @model_validator(mode="after")
    def one_shape(self):
        if (self.rect is None) == (self.polygon is None):
            raise ValueError("Supply exactly one rect or polygon.")
        return self

    def outline(self):
        if self.rect is not None:
            x, y, right, bottom = self.rect
            if x >= right or y >= bottom:
                raise SpatialError("geometry", f"Rectangle {self.rect} must have ordered, nonempty bounds.")
            outline = [(x, y), (right, y), (right, bottom), (x, bottom)]
        else:
            outline = self.polygon
        if any(not (0 <= x <= MAX_FLOOR_SIDE and 0 <= y <= MAX_FLOOR_SIDE) for x, y in outline):
            raise SpatialError("geometry", f"Outline {outline} extends outside the construction grid.")
        return outline


class ScopeRegion(Footprint):
    z: StrictInt = Field(ge=-4, le=4)


class ConstructionScope(Model):
    name: Name
    regions: list[ScopeRegion] = Field(min_length=1, max_length=128)
    protected: list[Position3] = Field(default_factory=list)

    def reject(self, change, reason, position=None):
        where = f" at {position}" if position is not None else ""
        raise SpatialError("scope", f"Scope {self.name!r}: {change}{where} {reason}.", position=position)

    def guard(self, baseline: Sketch):
        allowed = set()
        for region in self.regions:
            try:
                allowed.update(points(region.outline(), region.z))
            except SpatialError as error:
                raise SpatialError("scope", f"Scope {self.name!r}, z={region.z}: {error}") from error
        if outside := allowed - baseline.cells.keys():
            self.reject("editable region", "is outside the occupied footprint", min(outside))
        if outside := set(self.protected) - allowed:
            self.reject("protected cell", "is outside the editable region", min(outside))
        return Sketch(baseline.repo, baseline.cells, protected=self.protected, allowed=allowed)


class Area(Footprint):
    terrain: Name


class Boundary(Model):
    terrain: Name
    start: Position = Field(alias="from")
    end: Position = Field(alias="to")

    def span(self, z):
        x, y = self.start
        right, bottom = self.end
        if x != right and y != bottom:
            raise SpatialError("geometry", f"Span {self.start} to {self.end} must be axis-aligned.")
        if any(not 0 <= v < MAX_FLOOR_SIDE for p in (self.start, self.end) for v in p):
            raise SpatialError("geometry", f"Span {self.start} to {self.end} extends outside the construction grid.")
        cells = [(u, v, z) for v in range(min(y, bottom), max(y, bottom) + 1)
                 for u in range(min(x, right), max(x, right) + 1)]
        axis = "ns" if x != right else "ew" if y != bottom else None
        return cells, axis


Passage = Literal["open_bay", "interior", "uncovered", "damaged"]


class Opening(Boundary):
    gate: structures.Gate | None = None
    passage: Passage | None = None
    id: Name
    axis: Axis
    connects: tuple[Name | None, Name | None] | None = None
    at_map_edge: bool = False


class Space(Footprint):
    name: Name
    approach: Position
    activities: list[Name] = Field(default_factory=list)
    supports: list[Name] = Field(default_factory=list)
    reach_in: bool = Field(default=False, exclude_if=lambda v: not v,
                           description="One occupied cell accessed from a single interior doorway.")

    @model_validator(mode="after")
    def validate_activities(self):
        names = self.activities + self.supports
        if len(set(names)) != len(names):
            raise ValueError(f"{self.name}: duplicate activity in activities or supports.")
        return self


class Fixture(Model):
    terrain: Name
    at: Position


class Access(Model):
    id: Name
    mode: Literal["pedestrian", "vehicular", "shared"]
    edge: Edge = "north"
    span: tuple[StrictInt, StrictInt]
    span_space: Literal["local", "property"] | None = Field(
        default=None, description="Use property for absolute edge coordinates. Local offsets start at 0–23 within omt.")
    space: Name
    opening: Name | None = None
    omt: Position | None = None


class Stair(Model):
    lower: Position3
    upper: Position3
    up: Name
    down: Name
    connects: tuple[Name, Name] | None = None


class Route(Model):
    connects: tuple[Name, Name]
    through: list[Name] = Field(default_factory=list, max_length=36)


class NamedRoute(Model):
    name: Name
    origin: Position | Position3 | None = None
    spaces: list[Name] = Field(min_length=1, max_length=36)

    def start(self, approaches):
        if self.origin is None:
            return approaches.get(self.spaces[0])
        return (*self.origin, 0) if len(self.origin) == 2 else self.origin


class Section(Model):
    terrain: Name
    length: StrictInt = Field(default=1, ge=1, le=MAX_FLOOR_SIDE)
    opening: Name | None = None
    gate: structures.Gate | None = None
    passage: Passage | None = None


class Assembly(Model):
    start: Position = Field(alias="from")
    along: Literal["east", "south"]
    wall: Name
    sections: list[Section] = Field(min_length=1, max_length=MAX_FLOOR_SIDE)

    def expand(self):
        x, y = self.start
        dx, dy = DIRECTIONS[self.along]
        for part in self.sections:
            end = (x + dx * (part.length - 1), y + dy * (part.length - 1))
            span = {"from": (x, y), "to": end}
            yield Boundary(terrain=self.wall if part.opening else part.terrain, **span)
            if part.opening:
                yield Opening(id=part.opening, terrain=part.terrain, axis="ns" if dx else "ew",
                              gate=part.gate, passage=part.passage, **span)
            elif part.gate or part.passage:
                raise ValueError("Give each gate or passage an opening ID.")
            x, y = end[0] + dx, end[1] + dy


class Planar(Model):
    assemblies: list[Assembly] = Field(default_factory=list, exclude=True, max_length=64)
    areas: list[Area] = Field(default_factory=list, max_length=MAX_SURFACES_PER_FLOOR)
    boundaries: list[Boundary] = Field(default_factory=list, max_length=4 * SIZE**2)
    openings: list[Opening] = Field(default_factory=list, max_length=SIZE**2)
    fixtures: list[Fixture] = Field(default_factory=list, max_length=SIZE**2)
    spaces: list[Space] = Field(default_factory=list, max_length=36)
    reserves: list[Position] = Field(default_factory=list, max_length=SIZE**2)

    @model_validator(mode="after")
    def expand_assemblies(self):
        # Persist ordinary boundaries and openings. Edits and manual plans share one representation.
        if self.assemblies:
            walls, openings = list(self.boundaries), list(self.openings)
            for run in self.assemblies:
                for section in run.expand():
                    (openings if isinstance(section, Opening) else walls).append(section)
            if len(walls) > 4 * SIZE**2 or len(openings) > SIZE**2:
                raise ValueError("Expanded assembly exceeds the floor's boundary or opening limit.")
            self.boundaries, self.openings, self.assemblies = walls, openings, []
        return self


class Level(Planar):
    z: StrictInt = Field(ge=-4, le=4)
    base: Name
    tiles: list[Position] = Field(min_length=1, max_length=MAX_FLOOR_TILES**2)

    def floor(self):
        xs, ys = zip(*self.tiles)
        return Floor(z=self.z, base=self.base, tiles=self.tiles,
                     columns=max(xs) - min(xs) + 1, rows=max(ys) - min(ys) + 1)


class GutterRun(Model):
    start: Position = Field(alias="from")
    end: Position = Field(alias="to")
    drop: Position
    outward: Edge
    z: StrictInt = Field(default=1, ge=1, le=4)

    def tiles(self):
        span = Boundary(terrain="t_gutter", **{"from": self.start, "to": self.end})
        points, axis = span.span(self.z)
        dx, dy = DIRECTIONS[self.outward]
        if axis != ("ew" if dx else "ns") or (*self.drop, self.z) not in points:
            raise SpatialError("geometry", "Run gutters along a straight roof edge, drop on the run, outward across it.")
        for x, y, z in points:
            yield (x, y, z), "t_gutter_drop" if (x, y) == self.drop else "t_gutter"
        x, y = self.drop
        for z in range(self.z):
            yield (x + dx, y + dy, z), "t_gutter_downspout"


class PlanGeometry(Planar):
    title: Name
    location_function: Name | None = None
    difficulty: Name | None = None
    base: Name | None = None
    floors: list[Level] | None = Field(default=None, min_length=1, max_length=MAX_FLOORS)
    stairs: list[Stair] = Field(default_factory=list, max_length=12)
    gutters: list[GutterRun] = Field(default_factory=list, max_length=32)
    parking: list[ParkingRow] = Field(default_factory=list, max_length=24)
    access: list[Access] = Field(default_factory=list, max_length=4 * SIZE)
    routes: list[Route | NamedRoute] = Field(default_factory=list, max_length=128)

    def levels(self):
        return [(0, self)] if self.floors is None else [(level.z, level) for level in self.floors]

    @model_validator(mode="after")
    def validate_floors(self):
        if self.floors is None:
            if self.base is None:
                raise ValueError("Supply a base for a single-tile plan or declare floors.")
        elif self.base is not None or any(getattr(self, name) for name in Planar.model_fields):
            raise ValueError("With explicit floors, put base, geometry and reserves on their respective levels.")
        elif not any(level.z == 0 for level in self.floors):
            raise ValueError("A location needs a ground floor (z: 0).")
        return self


class StockingState(Model):
    # An empty list means untouched. "all" includes future rooms as well.
    rooms: list[Name] | Literal["all"] = Field(default_factory=list)
    # Only exact, single-cell declarations owned by the editor may be regenerated.
    automatic: list[Stock | TerrainStock] = Field(default_factory=list)
    empty: list[Position3] = Field(default_factory=list)


class Plan(PlanGeometry):
    # Unmarked saved plans predate the split and may rely on automatic encounters.
    include_encounters: SkipJsonSchema[StrictBool] = True
    equipment: list[parking.Equipment] = Field(default_factory=list, max_length=96)
    nested: list[arrangements.NativeLayout] = Field(default_factory=list, max_length=96)
    siting: SiteIntent | None = None
    arrangements: list[FurnishingArrangement] = Field(default_factory=list, max_length=SIZE**2)
    population: ConstructionPopulation = Field(default_factory=ConstructionPopulation)
    stocking: SkipJsonSchema[StockingState] = Field(default_factory=StockingState)


def wall_member(terrain):
    flags = terrain.get("flags", ())
    return "WALL" in flags or "CONNECT_TO_WALL" in flags


def barrier(terrain):
    return terrain.get("move_cost", 0) <= 0 or "THIN_OBSTACLE" in terrain.get("flags", ())


def doors(terrain):
    return bool(terrain.get("open") or terrain.get("close") or
                {"DOOR", "LOCKED"} & set(terrain.get("flags", ())))


def removed(current, other, key):
    remaining = Counter(map(key, other))
    for entry in current:
        signature = key(entry)
        if remaining[signature]:
            remaining[signature] -= 1
        else:
            yield entry


def placement_cells(operation):
    (_, _, z), _, data = operation
    x, y = data["x"], data["y"]
    xs = range(x[0], x[1] + 1) if isinstance(x, list) else (x,)
    ys = range(y[0], y[1] + 1) if isinstance(y, list) else (y,)
    return {(u, v, z) for u in xs for v in ys}


def placement_key(record):
    _, source, (origin, kind, data) = record
    return source, origin, kind, json.dumps(data, sort_keys=True)


def authored_placement_key(record):
    label, source, (origin, kind, data) = record
    # The compiler derives this offset from earlier encounters on the same tile.
    return placement_key((label, source, (origin, kind, {
        name: value for name, value in data.items() if name != "reserved_population"
    })))


class Construction:
    def __init__(self, repo, plan: Plan, *, revision: tuple["Construction", ConstructionScope] | None = None,
                 final=False, restoring=False):
        self.equipment_cells = set()
        self.installations = {}
        self.parking_bays = set()
        self.plan = plan
        self.contract = None
        if not plan.include_encounters and plan.population.encounters:
            raise SpatialError("population", "Location-only plans cannot declare encounters. "
                               "Keep them in a separate copy or enable encounters.")
        if plan.location_function and plan.difficulty:
            self.contract = repo.design.resolve(plan.location_function, plan.difficulty,
                                                include_encounters=plan.include_encounters)
        elif final or plan.location_function or plan.difficulty:
            raise SpatialError("design", "A construction plan needs both location_function and difficulty.")
        levels = plan.levels()
        floors = ([Floor(z=0, rows=1, columns=1, base=plan.base)] if plan.floors is None
                  else [level.floor() for level in plan.floors])
        self.architecture = Architecture(
            floors=floors,
            surfaces=[Surface(z=z, outline=area.outline(), terrain=area.terrain)
                      for z, level in levels for area in level.areas],
            regions=[], entries=[], reserves=[], stairs=[], road=None,
        )
        self.sketch = Sketch(repo)
        self.sketch.architecture(self.architecture)
        self.ground = set(next(f.occupied_tiles() for f in self.architecture.floors if f.z == 0))
        self.boundaries = defaultdict(set)
        for z, boundary in ((z, b) for z, level in levels for b in level.boundaries):
            cells, axis = boundary.span(z)
            self.require_barrier(boundary.terrain)
            for point in cells:
                self.require_owned(point)
                self.boundaries[point].add(axis)
                self.sketch.cells[point] = Tile(terrain=boundary.terrain)

        self.opening_specs = [o for _, level in levels for o in level.openings]
        self.openings = {}
        self.thresholds = set()
        for z, opening in ((z, o) for z, level in levels for o in level.openings):
            cells, axis = opening.span(z)
            for point in cells:
                self.require_owned(point)
            if opening.id in self.openings:
                raise SpatialError("opening", f"Duplicate opening ID: {opening.id}.")
            if (axis not in (None, opening.axis) or any(
                point not in self.boundaries or self.boundaries[point] - {None, opening.axis} for point in cells
            )):
                raise SpatialError("opening", f"Opening {opening.id} needs an existing boundary along its span, "
                                   "perpendicular to its crossing axis.")
            if self.thresholds.intersection(cells):
                raise SpatialError("opening", f"Opening {opening.id} overlaps another opening.")
            self.thresholds.update(cells)
            terrain = self.sketch.asset("terrain", opening.terrain)
            if terrain.get("examine_action") == "controls_gate":
                raise SpatialError("opening", f"{opening.id}: use gate.control for the handle, not the threshold.")
            if opening.passage and (opening.gate or doors(terrain) or barrier(terrain)):
                raise SpatialError("opening", f"{opening.id}: passage describes a bare gap only.")
            for point in cells:
                self.sketch.cells[point] = Tile(terrain=opening.terrain)
                if not opening.gate and not self.clear(point) and not (
                    "LOCKED" in terrain.get("flags", ()) or
                    (doors(terrain) and self.sketch.passable(point) and "WINDOW" not in terrain.get("flags", ()))
                ):
                    raise SpatialError("opening", f"Opening {opening.id} needs a door, gate, or clear passage.")
            self.openings[opening.id] = cells

        fixed = set()
        for z, fixture in ((z, f) for z, level in levels for f in level.fixtures):
            point = (*fixture.at, z)
            self.require_owned(point)
            self.sketch.asset("terrain", fixture.terrain)
            if point in fixed or point in self.thresholds:
                raise SpatialError("geometry", f"Fixture at {fixture.at} overlaps a fixture or opening.")
            if point in self.boundaries:
                self.require_barrier(fixture.terrain)
            fixed.add(point)
            self.sketch.cells[point] = Tile(terrain=fixture.terrain)

        for run in plan.gutters:
            self.build_gutter(run, fixed)
        self.controls = structures.install(self, fixed)
        self.approaches = {}
        self.space_at = {}
        self.recesses = {}
        for z, space in ((z, s) for z, level in levels for s in level.spaces):
            mask = points(space.outline(), z)
            approach = (*space.approach, z)
            self.sketch.define_region(space.name, mask, approach)
            overlap = mask & self.space_at.keys()
            if overlap:
                point = min(overlap)
                raise SpatialError("geometry", f"Space {space.name} overlaps {self.space_at[point]} at {point[:2]}.")
            self.space_at.update(dict.fromkeys(mask, space.name))
            if space.reach_in:
                sides = set(nearby(approach))
                entries = sides & self.thresholds
                if len(mask) != 1 or len(entries) != 1 or not sides <= self.boundaries.keys():
                    raise SpatialError("access", f"Enclose {space.name} with three walls and one door around one cell.")
                door = next(iter(entries))
                if door in self.recesses:
                    raise SpatialError("access", f"Keep the outside of the reach-in door at {door} clear.")
                self.recesses[door] = approach
                approach = door
            self.approaches[space.name] = approach

        if self.recesses.keys() & self.space_at.keys():
            raise SpatialError("access", "Exclude reach-in doorways from adjacent room masks.")
        self.sketch.reserved.update(self.thresholds | fixed | set(self.approaches.values()))
        self.stair_spaces = {}
        self.stair_landings = {}
        for stair in plan.stairs:
            self.build_stair(stair, fixed)
        for p in ((*at, z) for z, level in levels for at in level.reserves):
            self.require_owned(p)
            if p not in self.thresholds and not self.walkable(p):
                raise SpatialError("access", f"Reserved position {p} is not clear.")
            self.sketch.reserved.add(p)
        if final or not restoring:
            self.check_structure()
        self.parking_bays, self.parked_vehicles = parking.paint(self, fixed)
        if final or not restoring:
            parking.check_markings(self)
        for spec in plan.equipment:
            self.installations[spec.model_dump_json()] = parking.place_equipment(self, spec)
        nests = [self.project_nested(spec, i) for i, spec in enumerate(plan.nested)]
        self.furnishings = furnish(self.sketch, [*plan.arrangements, *nests], self.walkable, self.approaches)
        for spec in plan.nested:
            self.check_nested(spec)
        structures.check_controls(self)
        self.check_access_and_openings()
        parking.check_driveways(self)
        siting.check_access(self)
        if revision is None:
            self.check_routes()
        self.design_summary, self.additional_population = self.review_design()
        if plan.stocking.empty and (final or not restoring):
            empty = set(plan.stocking.empty)
            for spec, op in self.population_operations:
                if isinstance(spec, (GroupStock, ExactItem)) and (overlap := empty & placement_cells(op)):
                    raise SpatialError("population", f"Remove contents before excluding {min(overlap)}.")
        if revision is not None:
            self.check_revision(*revision)
            self.check_routes()
        if final and self.design_summary["missing"]:
            raise SpatialError("design", "; ".join(self.design_summary["missing"]))

    def project_nested(self, spec, index):
        from .planner import _host_matches

        layout, cells = spec.projection(self.sketch.repo.arrangements)
        if spec.space not in self.approaches:
            raise SpatialError("arrangement", f"Choose a verified nested furnishing and turn for {spec.layout}.")
        x, y = spec.at
        z = self.approaches[spec.space][2]
        shape = {(x + a, y + b, z) for a, b in cells}
        if (any(self.space_at.get(p) != spec.space or p in self.equipment_cells or p in self.parking_bays
                or (p[0] // OMT_SIZE, p[1] // OMT_SIZE) != (x // OMT_SIZE, y // OMT_SIZE)
                for p in shape) or not _host_matches(self.sketch, shape, layout.placement.host)
                or any(shape & prior for prior in self.installations.values())):
            raise SpatialError("arrangement", f"{spec.layout} needs {layout.placement.host} within one room and OMT.")
        self.installations[spec.model_dump_json()] = shape
        return FurnishingArrangement(name=f"Native {index} {spec.layout[:44]}", space=spec.space,
                                     anchors=[spec.at], parts=[Part(asset=f, at=p) for p, (_, f) in cells.items() if f])

    def check_nested(self, spec):
        from .planner import _port_tile

        library = self.sketch.repo.arrangements
        layout = library.layouts[spec.layout]
        size, rotations = library.native(layout)
        x, y = spec.at
        z = self.approaches[spec.space][2]
        for (a, b), (_, f) in rotations[spec.turn][0][0].items():
            if self.sketch.cells[x + a, y + b, z].furniture != f:
                raise SpatialError("arrangement", f"Keep the complete footprint of {spec.layout} free.")
        for group in layout.placement.alternatives():
            if all(not port.role and all(cell["status"] == "clear" and cell["position"] not in self.equipment_cells
                    for cell in mapgen_reuse.check_port(port, (x, y, z), spec.turn, size,
                                                        lambda p: _port_tile(self.sketch, {}, p))) for port in group):
                return
        raise SpatialError("access", f"Leave an unobstructed approach to {spec.layout}.")

    def nested_objects(self):
        for spec in self.plan.nested:
            x, y = spec.at
            yield (x, y, self.approaches[spec.space][2]), "place_nested", dict(
                x=x, y=y, chunks=[spec.layout], rotation=spec.turn,
            )

    @property
    def population_objects(self):
        operations = [operation for _, operation in self.population_operations]
        return [*operations, *self.additional_population, *self.parked_vehicles]

    def review_design(self):
        index = self.sketch.repo.design
        spaces = {s.name: s for _, level in self.plan.levels() for s in level.spaces}
        activities = {name: tuple(spec.activities) for name, spec in spaces.items()}
        performed = set().union(*activities.values())
        definitions = {ident: index.activity(ident)["definition"] for ident in sorted(performed)}
        for space, spec in spaces.items():
            for activity in spec.supports:
                index.activity(activity)
                if activity not in performed:
                    raise SpatialError("design", f"{space} supports {activity}, but no space performs it.")
        if self.contract is None:
            self.population_operations = list(resolve_population(self))
            for spec, (point, _, _) in self.population_operations:
                if isinstance(spec, Encounter) and spec.group is not None:
                    raise SpatialError("population", "A group encounter needs a location function and difficulty.",
                                       position=point)
            return None, ()
        definitions.update((row["definition"]["id"], row["definition"]) for row in self.contract["activities"])
        function = self.contract["function"]["definition"]
        required = set(function["required_activities"])
        defining = set(function.get("population_activities", ()))
        eligible, missing, coverage, rewards, placements = defaultdict(set), [], {}, [], []
        features = {}
        if "site_requirements" in function:
            if performed - required - set(function["optional_activities"]):
                raise SpatialError("design", "Only declared activities are permitted on this site.")
            features = site_features.evaluate(self, function, eligible, missing)
        supplied = {space: (*assigned, *spaces[space].supports) for space, assigned in activities.items()}

        def omt(point):
            x, y, z = point
            return x // SIZE, y // SIZE, z

        for space, assigned in activities.items():
            coverage[space] = {}
            for activity in assigned:
                counts, unmet, alternatives = {}, {}, []
                for rule in physical_requirements(definitions[activity]):
                    matches = self.physical_coverage(space, activity, rule)
                    if activity in defining:
                        for point in matches:
                            eligible[omt(point)].add(("activity", activity, space))
                    deficit = max(0, rule["minimum"] - len(matches))
                    roles = rule["any_of"]
                    if len(roles) == 1:
                        if matches:
                            counts[roles[0]] = len(matches)
                        if deficit:
                            unmet[roles[0]] = deficit
                    else:
                        alternatives.append({**rule, "count": len(matches), "missing": deficit})
                    if deficit:
                        arrangement = {"enclosed": " in a closed enclosure",
                                       "contiguous": " in one contiguous area with an accessible approach",
                                       "shelter": " in a usable shelter arrangement"}.get(rule.get("arrangement"), "")
                        missing.append(f"{space}: {activity} needs {deficit} more {' or '.join(roles)}"
                                       f"{arrangement} with working access")
                coverage[space][activity] = {"roles": counts, "missing_roles": unmet, "alternatives": alternatives,
                                             "required_stock": []}

        missing.extend(f"Missing required activity: {activity}" for activity in sorted(required - performed))
        if "retail" in performed and not any(definitions[a].get("furniture_activity") == "retail" for a in performed):
            missing.append("Retail needs a specialized retail activity to identify its merchandise.")
        policy = function.get("reward_policy", "required")
        target_tier = self.contract["difficulty"]["definition"]["primary_reward_tier"] if policy != "none" else None

        def reward(kind, ident, point, primary=False):
            if policy == "none":
                raise SpatialError("design", "This site does not allow authored loot.", position=point)
            space = self.space_at.get(point)
            assigned = (supplied if kind == "item_group" else activities).get(space, ())
            meta = index.metadata(kind, ident)
            tier = meta.get("reward_tier")
            if primary:
                sources = function.get("primary_reward_activities", assigned)
                if tier != target_tier or not set(assigned).intersection(sources, meta.get("activities", ())):
                    raise SpatialError("design", f"Primary reward {ident} in {space!r} must match an eligible space activity "
                                       f"and reward tier {target_tier!r}; found {tier or 'unclassified'}.",
                                       position=point)
                if self.plan.include_encounters and not features:
                    eligible[omt(point)].add(("primary_reward", ident, space))
            rewards.append({"kind": kind, "id": ident, "space": space, "at": point, "primary": primary,
                            "tier": tier, "status": "verified" if index.classified(meta) else "unclassified"})

        def stock(kind, target, group, point, *, primary=False, allow_restricted=False, repeat=1):
            space = self.space_at.get(point)
            if not index.compatible(target, group, supplied.get(space, ()), kind=kind,
                                    function=self.plan.location_function, allow_restricted=allow_restricted):
                raise SpatialError("design", f"Incompatible stock {group} on {target} in {space!r}; check "
                                   "its placement eligibility, activities, target roles, and location function. "
                                   "Restricted stock needs allow_restricted: true and explicit function authorization.",
                                   position=point)
            meta = index.metadata("item_group", group)
            placements.append({"space": space, "at": point, "item_group": group,
                               "activities": set(supplied.get(space, ())).intersection(meta["activities"]),
                               "roles": meta["roles"], "repeat": repeat})
            reward("item_group", group, point, primary)

        self.population_operations = list(resolve_population(self))
        for spec, operation in self.population_operations:
            point = operation[0]
            if isinstance(spec, GroupStock):
                kind, target = (("furniture", spec.asset) if isinstance(spec, Stock)
                                else ("terrain", self.sketch.cells[point].terrain))
                stock(kind, target, spec.item_group, point, primary=spec.primary_reward,
                      allow_restricted=spec.allow_restricted, repeat=spec.repeat)
            elif isinstance(spec, ExactItem):
                reward("item", spec.item, point, spec.primary_reward)
        for point, fixture in self.furnishings.native.items():
            if isinstance(fixture, Vending):
                stock("furniture", self.sketch.cells[point].furniture, fixture.item_group, point,
                      allow_restricted=fixture.allow_restricted)
        location_stock = self.review_stock(coverage, definitions, performed, placements, missing)
        if policy == "required" and not any(row["primary"] for row in rewards):
            missing.append(f"Missing primary reward of tier {target_tier!r}")
        if not self.plan.include_encounters:
            populations, operations = [], []
        elif features:
            populations, operations = site_features.populate(self, function, eligible, missing)
        else:
            populations, operations = site_population(self, eligible, activities)
        self.population_sources = {tile: sorted(sources) for tile, sources in eligible.items()}
        return {
            "function": self.plan.location_function, "difficulty": self.plan.difficulty, **features,
            "include_encounters": self.plan.include_encounters,
            "placement_context": function["placement_context"], "required_activities": sorted(required),
            "activity_coverage": coverage, "missing": missing, "primary_reward_tier": target_tier,
            "location_stock_coverage": location_stock, "rewards": rewards, "additional_population": populations,
        }, operations

    def physical_coverage(self, space, activity, rule):
        index = self.sketch.repo.design
        region = self.sketch.regions[space]
        access = self.approach_cells[space]
        arrangement = rule.get("arrangement")
        candidates = region
        if arrangement == "enclosed":
            interior = region - self.boundaries.keys()
            if reachable_points(self.approaches[space], interior.__contains__, {}) != interior:
                return set()
            # Include corners to prevent diagonal gaps, but count specialized tiles on the actual faces.
            adjacent = {p for point in interior for p in nearby(point)} - interior
            perimeter = {(x + dx, y + dy, z) for x, y, z in interior
                         for dx in (-1, 0, 1) for dy in (-1, 0, 1)} - interior
            if not interior or not perimeter <= self.boundaries.keys():
                return set()
            for point in perimeter & self.thresholds:
                terrain = self.sketch.asset("terrain", self.sketch.cells[point].terrain)
                if not doors(terrain) or not (barrier(terrain) or terrain.get("open")):
                    return set()
            candidates = adjacent

        matches = set()
        for point in candidates:
            if arrangement != "shelter" and sum(p in access for p in nearby(point)) < rule["working_access"]:
                continue
            tile = self.sketch.cells[point]
            assets = (("terrain", tile.terrain),)
            if arrangement != "enclosed" and tile.furniture is not None:
                assets += (("furniture", tile.furniture),)
            if any(index.suitable(kind, ident, activity=activity, role=role)
                   for kind, ident in assets for role in rule["any_of"]):
                matches.add(point)
        if not arrangement:
            for spec in self.plan.equipment:
                if spec.space != space or spec.chance != 100 or spec.status != 0:
                    continue
                if not any(index.suitable("vehicle", spec.prototype, activity=activity, role=role)
                           for role in rule["any_of"]):
                    continue
                footprint = self.installations[spec.model_dump_json()]
                neighbors = {p for cell in footprint for p in nearby(cell)} - footprint
                if len(neighbors & access) >= rule["working_access"]:
                    matches.add((*spec.at, self.approaches[space][2]))
        if arrangement == "contiguous":
            remaining, best = matches.copy(), set()
            while remaining:
                component = reachable_points(min(remaining), remaining.__contains__, {})
                remaining.difference_update(component)
                if len(component) > len(best) and any(p in access or any(n in access for n in nearby(p))
                                                       for p in component):
                    best = component
            return best
        if arrangement == "shelter":
            return self.shelter_coverage(matches, access, rule["working_access"], index)
        return matches

    def shelter_coverage(self, matches, access, working_access, index):
        def furniture(point):
            tile = self.sketch.cells.get(point)
            return self.sketch.asset("furniture", tile.furniture) if tile and tile.furniture else {}

        floor = set()
        usable = set()
        for point in matches:
            data = furniture(point)
            if not data:
                continue
            ident = self.sketch.cells[point].furniture
            if index.suitable("furniture", ident, role="ground_covering"):
                if self.sketch.passable(point, allow_open=False):
                    floor.add(point)
            elif (data.get("move_cost_mod", 0) >= 0 and not doors(data)
                  and "ALLOW_ON_OPEN_AIR" not in data.get("flags", ())
                  and sum(p in access for p in nearby(point)) >= working_access):
                usable.add(point)
        while floor:
            inside = reachable_points(min(floor), floor.__contains__, {})
            floor.difference_update(inside)
            edge = {p for point in inside for p in nearby(point)} - inside
            entries = set()
            for point in edge:
                data = furniture(point)
                if doors(data) and self.sketch.passable(point):
                    entries.update(p for p in nearby(point) if p in access)
                elif "BLOCK_WIND" not in data.get("flags", ()):
                    break
            else:
                if entries and len(entries) >= working_access:
                    usable.update(inside)
        return usable

    def review_stock(self, coverage, definitions, performed, placements, missing):
        requests, reports = [], []
        location = {}
        index = self.sketch.repo.design

        def add(activity, space, rule, output):
            report = dict(rule)
            output.append(report)
            if role := rule.get("unless_physical_role"):
                for point in sorted(self.sketch.regions[space]):
                    ident = self.sketch.cells[point].furniture
                    if ident is not None and index.suitable("furniture", ident, role=role):
                        report.update(status="installed", source_space=space, at=point)
                        return
            requests.append((activity, space, rule))
            reports.append(report)

        for activity in sorted(performed):
            for rule in definitions[activity]["required_stock_roles"]:
                if rule["scope"] == "location":
                    add(activity, None, rule, location.setdefault(activity, []))
                else:
                    for space, assigned in sorted(coverage.items()):
                        if activity in assigned:
                            add(activity, space, rule, assigned[activity]["required_stock"])
        self.stock_requests = requests
        self.stock_placements = placements
        assigned = stock_coverage(requests, placements)
        for i, ((activity, space, rule), report) in enumerate(zip(requests, reports, strict=True)):
            if i in assigned:
                report.update(status="satisfied", **assigned[i])
            else:
                report["status"] = "missing"
                roles = " or ".join(rule["any_of"])
                if space is None:
                    missing.append(f"{activity}: location-scoped {roles} is missing. Provide compatible stock "
                                   f"in a space performing or supporting {activity}.")
                else:
                    missing.append(f"{space}: {activity} needs space-scoped {roles} in this space.")
        return location

    def require_owned(self, point):
        if point not in self.sketch.cells:
            raise SpatialError("geometry", f"Cell {point} is outside the owned floor footprint.", position=point)

    def build_stair(self, stair, fixed):
        lower, upper = stair.lower, stair.upper
        names = self.space_at.get(lower), self.space_at.get(upper)
        if None in names or (stair.connects is not None and stair.connects != names):
            raise SpatialError("vertical", f"Stairs at {lower} and {upper} must connect their named spaces.")
        for p, ident, space in zip((lower, upper), (stair.up, stair.down), names, strict=True):
            if p in fixed or p in self.stair_spaces or not self.walkable(p):
                raise SpatialError("vertical", f"Stair endpoint {p} overlaps a fixture, boundary or stairs.")
            landings = {n for n in nearby(p) if self.space_at.get(n) == space and self.walkable(n)}
            if not landings:
                raise SpatialError("vertical", f"Stairs at {p} need a clear landing in {space}.")
            self.sketch.asset("terrain", ident)
            self.sketch.cells[p] = Tile(terrain=ident)
            if not self.walkable(p):
                raise SpatialError("vertical", f"Stair terrain {ident} at {p} is not traversable.")
            self.sketch.reserved.update(landings)
            self.stair_spaces[p] = space
            self.stair_landings[p] = landings
        self.sketch.connect_stairs(lower, upper)
        self.architecture.stairs.append((lower, upper))

    def build_gutter(self, run, fixed):
        dx, dy = DIRECTIONS[run.outward]
        for point, terrain in run.tiles():
            x, y, z = point
            self.require_owned(point)
            if point in fixed or point in self.boundaries:
                raise SpatialError("geometry", f"Drainage overlaps a fixture or boundary at {point}.")
            existing = self.sketch.cells[point].terrain
            flags = self.sketch.asset("terrain", existing).get("flags", ())
            if z == run.z:
                outside = self.sketch.cells.get((x + dx, y + dy, z))
                if "ROOF" not in flags or outside and outside.terrain != "t_open_air":
                    reason = (f"{existing} lacks ROOF" if "ROOF" not in flags
                              else f"the outward neighbor is {outside.terrain}, expected t_open_air")
                    raise SpatialError("geometry", f"Place the gutter on an exposed roof edge at {point}: {reason}.")
            else:
                self.require_owned((x - dx, y - dy, z))
                wall = self.sketch.cells[x - dx, y - dy, z]
                if "WALL" not in self.sketch.asset("terrain", wall.terrain).get("flags", ()):
                    raise SpatialError("geometry", f"Downspout at {point} needs a solid wall under the drop. "
                                       f"{wall.terrain} at {(x - dx, y - dy, z)} lacks WALL.")
                if z and existing != "t_open_air":
                    raise SpatialError("geometry", f"Downspout needs t_open_air at {point}, found {existing}.")
                if not z and "PLOWABLE" not in flags and existing not in {"t_sidewalk", "t_concrete", "t_pavement"}:
                    raise SpatialError("geometry", f"Downspout landing at {point} is {existing}. Use plowable "
                                       "ground, sidewalk, concrete or pavement one cell outward from the drop.")
            self.sketch.asset("terrain", terrain)
            fixed.add(point)
            self.sketch.cells[point] = Tile(terrain=terrain)

    def check_structure(self):
        # Explicit clear openings are intentional gaps in an otherwise continuous run.
        catalog = self.sketch.repo.tile_catalog
        structure = {p for p, tile in self.sketch.cells.items() if wall_member(catalog[tile.terrain])}
        run = structure | self.thresholds
        openings = {p: spec for spec in self.opening_specs for p in self.openings[spec.id]}
        for x, y, z in sorted(structure):
            flags = catalog[self.sketch.cells[x, y, z].terrain].get("flags", ())
            if "DOOR" in flags and "CONNECT_TO_WALL" in flags:
                opening = openings.get((x, y, z))
                axes = [NORMAL[opening.axis]] if opening else NORMAL.values()
                if not any((x - dy, y - dx, z) in structure and (x + dy, y + dx, z) in structure
                           for dx, dy in axes):
                    label = opening.id if opening else "fixture"
                    raise SpatialError("opening", f"Door {label} at {(x, y, z)} needs framing. "
                                       "Move it along a straight wall or extend the wall on both sides.")
            for side in (-1, 1):
                other = x + side, y + 1, z
                a, b = (x + side, y, z), (x, y + 1, z)
                if other in structure and a not in run and b not in run:
                    raise SpatialError("geometry", f"Diagonal wall contact {(x, y, z)} to {other}. "
                                       f"Join through {a} or {b}, or separate the structures. "
                                       "Adjust adjacent space masks with the wall.")

    def check_access_and_openings(self):
        self.approach_cells = {}
        for name, approach in self.approaches.items():
            if approach in self.recesses:
                if not self.sketch.cells[self.recesses[approach]].furniture:
                    raise SpatialError("access", f"Place one fixture inside {name} or remove reach_in.")
                self.approach_cells[name] = {approach}
                continue
            if not self.walkable(approach):
                raise SpatialError("access", f"Approach for {name} is obstructed at {approach[:2]}.")
            mask = self.sketch.regions[name]
            self.approach_cells[name] = self.sketch.reachable(
                approach, lambda p: p in mask and self.walkable(p),
            )
        for point, space in self.stair_spaces.items():
            if point not in self.approach_cells[space]:
                raise SpatialError("vertical", f"Stairs at {point} cannot reach the approach for {space}.")
        self.crossings = defaultdict(list)
        self.faces = {}
        self.opening_specs = [self.check_opening(opening) for opening in self.opening_specs]
        self.opening_by_id = {o.id: o for o in self.opening_specs}
        access_ids = set()
        edge_spans = defaultdict(set)
        self.access_points = set()
        self.access_clearance = {}
        self.access_openings = defaultdict(list)
        for access in self.plan.access:
            if access.id in access_ids:
                raise SpatialError("access", f"Duplicate access ID: {access.id}.")
            access_ids.add(access.id)
            starts = self.access_starts(access)
            clearance = self.check_access(access, starts)
            self.access_clearance[access.id] = clearance
            self.access_points.update(clearance)
            span = set(starts)
            if span & edge_spans[access.edge]:
                raise SpatialError("access", f"Access {access.id} overlaps another {access.edge} span; "
                                   "use shared for both modes.")
            edge_spans[access.edge].update(span)
            parts = defaultdict(list)
            for x, y, z in starts:
                parts[x // SIZE, y // SIZE, z].append((y if DIRECTIONS[access.edge][0] else x) % SIZE)
            for owner, offsets in parts.items():
                self.access_openings[owner].append({
                    "side": access.edge, "range": (offsets[0], offsets[-1]), "mode": access.mode,
                })
        self.access_points.update(start for route in self.plan.routes if isinstance(route, NamedRoute)
                                  and (start := route.start(self.approaches)) is not None)

    def check_routes(self):
        self.named_reach = {}
        for route in self.plan.routes:
            if isinstance(route, NamedRoute):
                if route.name in self.named_reach:
                    raise SpatialError("access", f"Duplicate route name: {route.name}.")
                domain = set(route.spaces)
                if len(domain) != len(route.spaces) or not domain <= self.approaches.keys():
                    raise SpatialError("access", f"Route {route.name} needs distinct, known spaces.")
                start = route.start(self.approaches)
                origin_space = self.space_at.get(self.recesses.get(start, start))
                if origin_space not in domain or (start not in self.recesses and not self.walkable(start)):
                    raise SpatialError("access", f"Route {route.name} origin {start} is in {origin_space!r} and must "
                                       "be on clear floor inside a space listed on the route. Omit origin to use the "
                                       "first space's approach.", position=start)
                reached = self.reachable_from(start, domain)
                missing = [space for space in route.spaces if self.approaches[space] not in reached]
                if missing:
                    connected = [space for space in route.spaces if self.approaches[space] in reached]
                    raise SpatialError("access", f"Route {route.name} from {start} cannot reach "
                                       f"{', '.join(missing)} on clear floor. It reaches {', '.join(connected) or 'no approaches'}. "
                                       "Check that intermediate spaces are listed and share open edges or openings.")
                self.named_reach[route.name] = reached
                continue
            a, b = route.connects
            domain = {a, b, *route.through}
            if a == b or not domain <= self.approaches.keys():
                raise SpatialError("access", f"Route {a} to {b} needs distinct endpoints and known spaces.")
            reached = self.reachable(a, domain)
            if self.approaches[b] not in reached:
                raise SpatialError("access", f"No geometric route from {a} to {b} within {', '.join(sorted(domain))}.")
        for approach in self.furnishings.approaches:
            label = f"{approach.arrangement}: working approach {approach.point[:2]} ({approach.spec.purpose})"
            if not self.walkable(approach.point):
                raise SpatialError("access", f"{label} is obstructed.")
            route = approach.spec.route
            reached = self.named_reach.get(route)
            if reached is None:
                raise SpatialError("access", f"{label} refers to unknown named route {route}.")
            if approach.point not in reached:
                raise SpatialError("access", f"{label} is unreachable via {route}.")

    def require_barrier(self, ident):
        if not barrier(self.sketch.asset("terrain", ident)):
            raise SpatialError("geometry", f"Boundary terrain {ident} does not form a barrier.")

    def clear(self, point, mode="pedestrian"):
        tile = self.sketch.cells.get(point)
        if tile is None or tile.furniture or point in self.parking_bays or point in self.equipment_cells:
            return False
        terrain = self.sketch.repo.tile_catalog[tile.terrain]
        return mapgen_reuse.clear_for_mode({
            "passable": self.sketch.passable(point, allow_open=False) and not barrier(terrain),
            "door": doors(terrain),
        }, "walk" if mode == "pedestrian" else "vehicle")

    def walkable(self, point, mode="pedestrian"):
        return point not in self.boundaries and self.clear(point, mode)

    def _opening_error(self, opening, name, point, message):
        """Identify furniture at the face or between its clear area and the room's approach."""
        tile = self.sketch.cells[point]
        error = SpatialError("access", message, opening=opening.id, space=name, position=point,
                             terrain=tile.terrain, furniture=tile.furniture)
        if name is None:
            return error
        mask = self.sketch.regions[name]
        approach = self.approaches[name]
        reached = self.approach_cells[name]
        error.issue["approach"] = approach
        if tile.furniture:
            fringe = {point}
        else:
            side = reachable_points(point, lambda p: p in mask and self.walkable(p), {})
            fringe = {p for cell in side for p in nearby(cell) if p in mask and self.sketch.cells[p].furniture}
        if not fringe:
            return error
        # Keep all other door faces, stair landings and reserved work areas clear.
        free = reached - self.sketch.reserved - self.sketch.protected
        for spec in self.opening_specs:
            dx, dy = NORMAL[spec.axis]
            for x, y, z in self.openings[spec.id]:
                free.discard((x - dx, y - dy, z))
                free.discard((x + dx, y + dy, z))
        free.difference_update(a.point for a in self.furnishings.approaches)

        def distance(p):
            return abs(p[0] - point[0]) + abs(p[1] - point[1]), p

        candidates = sorted(free, key=distance)[:12]
        blockers = []
        for source in sorted(fringe, key=lambda p: (reached.isdisjoint(nearby(p)), distance(p)))[:3]:
            item = {"at": source, "asset": self.sketch.cells[source].furniture, "move_options": []}
            blockers.append(item)
            # Furniture was installed on clear floor. Test each single-cell move without changing the site.
            for target in candidates:
                route = reachable_points(approach, lambda p: p == source or (
                    p in mask and p != target and self.walkable(p)
                ), {})
                if point in route and (reached - {target}) <= route:
                    item["move_options"].append(target)
                    if len(item["move_options"]) == 3:
                        break
        error.issue["blockers"] = blockers
        return error

    def check_opening(self, opening):
        connects = opening.connects
        if connects is not None and (connects[0] == connects[1] or any(
            name is not None and name not in self.approaches for name in connects
        )):
            raise SpatialError("opening", f"Opening {opening.id} must connect distinct, known spaces or exterior.")
        dx, dy = NORMAL[opening.axis]
        sides = None
        at_map_edge = opening.at_map_edge
        faces = defaultdict(list)
        for x, y, z in self.openings[opening.id]:
            a, b = (x - dx, y - dy, z), (x + dx, y + dy, z)
            names = self.space_at.get(a), self.space_at.get(b)
            outside = int(a not in self.sketch.cells) + int(b not in self.sketch.cells)
            if connects is None and sides is None:
                at_map_edge = outside == 1
            if (names[0] == names[1] or (connects is not None and connects not in (names, names[::-1]))
                    or (sides is not None and sides != names) or outside != int(at_map_edge)):
                raise SpatialError("opening", f"Opening {opening.id} does not connect its declared sides at {(x, y)}. "
                                   f"The {opening.axis} faces are {a[:2]} in {names[0]!r} and {b[:2]} in {names[1]!r}.",
                                   position=(x, y, z), space=names[0], other_space=names[1], opening=opening.id)
            sides = names
            recess = self.recesses.get((x, y, z))
            if recess:
                tile = self.sketch.asset("terrain", opening.terrain)
                if (recess not in (a, b) or None in names or len(self.openings[opening.id]) != 1
                        or opening.gate or not doors(tile) or "LOCKED" in tile["flags"]
                        or not self.sketch.passable((x, y, z))):
                    raise SpatialError("access", f"Provide a single ordinary interior door at {(x, y, z)}.")
            for name, point in zip(names, (a, b)):
                if point == recess:
                    faces[name].append((x, y, z))
                    continue
                if point in self.sketch.cells and not self.walkable(point):
                    raise self._opening_error(opening, name, point,
                                              f"Opening {opening.id} has an obstructed approach at {point[:2]}.")
                if name is not None and point not in self.approach_cells[name]:
                    raise self._opening_error(opening, name, point,
                                              f"Opening {opening.id} cannot reach the approach for {name}.")
                faces[name].append(point)
            if None not in names and not recess:
                self.crossings[a].append(b)
                self.crossings[b].append(a)
        self.faces[opening.id] = faces
        return opening if connects is not None else opening.model_copy(update={
            "connects": sides, "at_map_edge": at_map_edge,
        })

    def reachable(self, start, spaces):
        return self.reachable_from(self.approaches[start], spaces)

    def reachable_from(self, start, spaces):
        def accessible(p):
            if p in self.recesses:
                return self.space_at[self.recesses[p]] in spaces
            return self.space_at.get(p) in spaces and self.walkable(p)

        return self.sketch.reachable(
            start, accessible,
            extra_links=self.crossings,
        )

    def access_starts(self, access):
        lo, hi = access.span
        tx, ty = access.omt or (0, 0)
        dx, dy = DIRECTIONS[access.edge]
        if access.span_space == "property":
            origin = (ty if dx else tx) * SIZE
            lo, hi = lo - origin, hi - origin
        if not 0 <= lo < SIZE or not lo <= hi < MAX_FLOOR_SIDE or (
            self.plan.floors is None and hi >= SIZE
        ):
            raise SpatialError("access", f"Access {access.id} needs a valid edge span. Span {access.span} starts at "
                               f"an offset from OMT {access.omt or (0, 0)} and must start between 0 and {SIZE - 1}.")
        edge = SIZE - 1 if dx + dy > 0 else 0
        starts = [
            (tx * SIZE + (edge if dx else i), ty * SIZE + (i if dx else edge), 0)
            for i in range(lo, hi + 1)
        ]
        for x, y, _ in starts:
            owner = x // SIZE, y // SIZE
            if owner not in self.ground or (owner[0] + dx, owner[1] + dy) in self.ground:
                raise SpatialError("access", f"Access {access.id} is on an internal seam or unowned overmap tile.")
        return starts

    def vehicle_threshold(self, access, point):
        opening = self.opening_by_id[access.opening]
        if opening.gate:
            gate = structures.gates(self.sketch.repo)[opening.gate.control]
            if opening.terrain == gate["door"] and access.edge not in opening.gate.sides:
                raise SpatialError("access", f"{opening.id} is closed without a control on the {access.edge} "
                                   "approach. Add one or end vehicle access on the apron.")
            return self.sketch.passable(point, {point: Tile(terrain=gate["floor"])}, allow_open=False)
        if floor := structures.manual_gate_floor(self.sketch.repo, opening.terrain):
            return self.sketch.passable(point, {point: Tile(terrain=floor)}, allow_open=False)
        return self.clear(point, access.mode)

    def check_access(self, access, starts):
        frontage = self.approach_cells.get(access.space)
        if frontage is None or self.approaches[access.space][2] != 0:
            raise SpatialError("access", f"Access {access.id} needs a valid edge span and a connected named space.")
        dx, dy = DIRECTIONS[access.edge]
        across = 1 if dx else 0
        edge = starts[0][1 - across]
        clearance = set(starts)
        if access.opening is None:
            if access.mode == "pedestrian":
                if all(p in frontage for p in starts):
                    return clearance
                raise SpatialError("access", f"Access {access.id} cannot reach the approach for {access.space} "
                                   "from its full edge span.")
            approach = self.approaches[access.space]
            if not starts[0][across] <= approach[across] <= starts[-1][across]:
                raise SpatialError("access", f"Vehicular access {access.id} needs the approach for {access.space} "
                                   f"aligned with its span. The approach is {approach[:2]}; the lane begins at "
                                   f"{starts[0][:2]} through {starts[-1][:2]}.", position=approach)
            depth = abs(edge - approach[1 - across])
            for x, y, z in starts:
                for i in range(depth + 1):
                    p = x - dx * i, y - dy * i, z
                    if p not in frontage or not self.clear(p, access.mode):
                        raise SpatialError("access", f"Vehicular access {access.id} lacks a clear aligned strip "
                                           f"at {p[:2]} within {access.space}.")
                    clearance.add(p)
            return clearance

        faces = self.faces.get(access.opening, {})
        if access.space not in faces:
            raise SpatialError("access", f"Access {access.id} needs a valid edge span and a connected named space.")
        thresholds = self.openings[access.opening]
        at_edge = set(starts) <= set(thresholds) and all(
            (x + dx, y + dy, z) in faces.get(None, ()) for x, y, z in starts
        )
        if at_edge and access.mode == "pedestrian":
            return clearance  # The opening check already verified the full inboard approach.
        if access.mode == "pedestrian":
            if all(p in frontage for p in starts):
                return clearance
            raise SpatialError("access", f"Access {access.id} cannot reach {access.opening} through {access.space}.")

        # Preserve a full-width clear strip, not merely a route that could pinch down to one tile.
        depth_values = {p[1 - across] for p in thresholds}
        if len(depth_values) != 1:
            raise SpatialError("access", f"Vehicular access {access.id} needs an opening parallel to its edge.")
        depth = abs(edge - depth_values.pop())
        near_face = faces.get(None if at_edge else access.space, ())
        for x, y, z in starts:
            target = x - dx * depth, y - dy * depth, z
            lane = {(x - dx * i, y - dy * i, z) for i in range(depth)}
            if (
                target not in thresholds
                or (target[0] + dx, target[1] + dy, z) not in near_face
                or not self.vehicle_threshold(access, target)
                or not self.walkable((target[0] - dx, target[1] - dy, z), access.mode)
                or any(p not in frontage or not self.clear(p, access.mode) for p in lane)
            ):
                raise SpatialError("access", f"Vehicular access {access.id} has no clear aligned lane from {(x, y)}.")
            clearance.update(lane)
        return clearance

    def check_revision(self, baseline, scope: ConstructionScope):
        def footprint(site):
            return {(*tile, floor.z) for floor in site.architecture.floors for tile in floor.occupied_tiles()}

        if delta := footprint(baseline) ^ footprint(self):
            scope.reject("occupied overmap tile", "cannot be added or removed in a scoped revision", min(delta))
        if baseline.plan.siting != self.plan.siting:
            scope.reject("site placement", "can only be changed in an unrestricted revision")
        if baseline.plan.title != self.plan.title:
            scope.reject("the location title", "can only be changed in an unrestricted revision")
        if any(getattr(baseline.plan, key) != getattr(self.plan, key)
               for key in ("location_function", "difficulty", "include_encounters")):
            scope.reject("the design contract", "can only be changed in an unrestricted revision")
        guard = scope.guard(baseline.sketch)

        def denied_position(cells):
            for point in sorted(cells):
                try:
                    guard.require_position(point)
                except SpatialError:
                    return point
            return None

        def check(label, cells):
            if (point := denied_position(cells)) is not None:
                reason = "affects a protected cell" if point in guard.protected else "is outside the editable region"
                scope.reject(label, reason, point)

        # Checking both sides also checks the old footprints of deletions and moves.
        for current, other in ((baseline, self), (self, baseline)):
            current.check_declaration_changes(other, scope, check)

        before, after = baseline.placement_records(), self.placement_records()
        for current, other in ((before, after), (after, before)):
            for label, _, operation in removed(current, other, authored_placement_key):
                check(label, placement_cells(operation))

        def outside_operations(records):
            return [record for record in records if denied_position(placement_cells(record[2])) is not None]

        for old, new in zip(outside_operations(before), outside_operations(after), strict=True):
            if authored_placement_key(old) != authored_placement_key(new):
                check(f"order of {old[0]}", placement_cells(old[2]))

        for point, tile in baseline.sketch.cells.items():
            if tile != self.sketch.cells[point]:
                check("terrain or furniture change", (point,))

        for current, other in ((baseline, self), (self, baseline)):
            before = [("automatic additional population", None, operation)
                      for operation in current.additional_population]
            after = [("automatic additional population", None, operation)
                     for operation in other.additional_population]
            for label, _, operation in removed(before, after, placement_key):
                cells = placement_cells(operation)
                if protected := cells & guard.protected:
                    scope.reject(label, "affects a protected cell", min(protected))
                if (point := denied_position(cells)) is None:
                    continue
                (x, y, z), _, _ = operation
                omt = (x // SIZE, y // SIZE)
                x, y = omt[0] * SIZE, omt[1] * SIZE
                raise SpatialError(
                    "population_scope",
                    f"This change alters the automatic population allocation for overmap tile {omt} on floor {z}. "
                    "The selection does not cover that allocation. Select the entire affected tile, "
                    "floor, or location and resubmit the revision.",
                    position=point, omt=(*omt, z), bounds=(x, y, x + SIZE - 1, y + SIZE - 1),
                )

    def check_declaration_changes(self, other, scope, check):
        def differences(old, new):
            return removed(old, new, Model.model_dump_json)

        def space_cells(names):
            return set().union(*(self.sketch.regions[name] for name in names if name is not None))

        def route_cells(label, names):
            domain = set(names)
            if unknown := domain - self.approaches.keys():
                raise SpatialError("access", f"{label} refers to unknown spaces: {', '.join(sorted(unknown))}.")
            return space_cells(domain) | {point for opening in self.opening_specs if set(opening.connects) <= domain
                                          for point in self.openings[opening.id]}

        edge_openings = {access.opening for access in self.plan.access}
        check("stock exclusions", set(self.plan.stocking.empty) - set(other.plan.stocking.empty))
        for run in differences(self.plan.gutters, other.plan.gutters):
            check("gutter", {p for p, _ in run.tiles()})
        for row in differences(self.plan.parking, other.plan.parking):
            check("parking row", {p for aisle in (False, True) for p, _ in row.cells(aisle)})
        for access in differences(self.plan.access, other.plan.access):
            scope.reject(f"property-edge access {access.id!r}", "must be preserved", self.access_starts(access)[0])

        bases = {floor.z: floor.base for floor in other.architecture.floors}
        for floor in self.architecture.floors:
            if floor.base != bases[floor.z]:
                check(f"base terrain on level {floor.z}", {p for p in self.sketch.cells if p[2] == floor.z})

        before = [(self.openings[o.id][0][2], o) for o in self.opening_specs]
        after = [(other.openings[o.id][0][2], o) for o in other.opening_specs]
        for _, opening in removed(before, after, lambda pair: (pair[0], pair[1].model_dump_json())):
            thresholds = self.openings[opening.id]
            if opening.at_map_edge or opening.id in edge_openings:
                scope.reject(f"property-edge opening {opening.id!r}", "must be preserved", thresholds[0])
            faces = {p for side in self.faces[opening.id].values() for p in side}
            controls = {p for p, name in self.controls.items() if name == opening.id}
            check(f"opening {opening.id!r}", set(thresholds) | controls | faces | space_cells(opening.connects))

        other_levels = dict(other.plan.levels())
        for z, level in self.plan.levels():
            revised = other_levels[z]
            for area in differences(level.areas, revised.areas):
                check(f"area {area.terrain!r}", points(area.outline(), z))
            for wall in differences(level.boundaries, revised.boundaries):
                check(f"boundary {wall.terrain!r}", wall.span(z)[0])
            for fixture in differences(level.fixtures, revised.fixtures):
                check(f"fixture {fixture.terrain!r}", ((*fixture.at, z),))
            for space in differences(level.spaces, revised.spaces):
                check(f"space {space.name!r}", self.sketch.regions[space.name])
            for at in removed(level.reserves, revised.reserves, lambda at: at):
                check("reserve", ((*at, z),))

        for stair in differences(self.plan.stairs, other.plan.stairs):
            ends = {stair.lower, stair.upper}
            check("stairs", ends | set().union(*(self.stair_landings[p] for p in ends)) |
                  space_cells(self.stair_spaces[p] for p in ends))
        for route in differences(self.plan.routes, other.plan.routes):
            if isinstance(route, NamedRoute):
                label = f"route {route.name!r}"
                domain = route_cells(label, route.spaces)
                check(label, {route.start(self.approaches)} | domain)
            else:
                label = f"route {route.connects[0]!r} to {route.connects[1]!r}"
                check(label, route_cells(label, (*route.connects, *route.through)))

        for spec in differences([*self.plan.nested, *self.plan.equipment],
                                [*other.plan.nested, *other.plan.equipment]):
            check("native installation", self.installations[spec.model_dump_json()])
        for spec in differences(self.plan.arrangements, other.plan.arrangements):
            z = self.approaches[spec.space][2]
            cells = {p for instance in self.furnishings.instances[spec.name].values()
                     for occupied in instance.values() for p in occupied}
            cells.update((*anchor, z) for anchor in spec.anchors)
            cells.update(a.point for a in self.furnishings.approaches if a.arrangement == spec.name)
            check(f"arrangement {spec.name!r}", cells)

    def placement_records(self):
        result = []
        for spec, operation in self.population_operations:
            if isinstance(spec, Stock):
                label = f"stock for {spec.furnishing!r}"
            elif isinstance(spec, TerrainStock):
                label = f"terrain stock in {spec.space!r}"
            elif isinstance(spec, ExactItem):
                label = f"exact item {spec.item!r}"
            else:
                label = f"encounter in {spec.space!r}"
            result.append((label, spec.model_dump_json(), operation))
        for operation in self.furnishings.native_objects():
            result.append((f"native fixture {operation[1]!r}", None, operation))
        return result

    def summary(self):
        furnished = self.sketch.occupied
        clear = {p for p in self.sketch.cells if self.walkable(p)}
        reserved = self.sketch.reserved
        exclusions = reserved | self.access_points
        counts = {
            "usable_before_furnishing": clear | furnished,
            "furnished": furnished,
            "remaining_clear": clear,
            "reserved": reserved,
            "encounter_excluded_clear": clear & exclusions,
        }

        def section(cells):
            return {
                "squares": {key: len(points if cells is None else points & cells) for key, points in counts.items()},
                "arrangements": [],
                "working_approaches": [],
                "population": {"exact_items": [], "stock": [], "terrain_stock": [], "encounters": [],
                               "native_fixture_stock": []},
            }

        location = section(None)
        spaces = {name: {"z": self.approaches[name][2], **section(cells)}
                  for name, cells in self.sketch.regions.items()}
        unassigned = section(self.sketch.cells.keys() - self.space_at.keys())

        def add(space, key, record, *, population=False):
            for bucket in (location, unassigned if space is None else spaces[space]):
                (bucket["population"] if population else bucket)[key].append(record)

        for spec in self.plan.arrangements:
            add(spec.space, "arrangements", {"name": spec.name, "instances": len(self.furnishings.instances[spec.name])})
        for approach in self.furnishings.approaches:
            add(self.space_at.get(approach.point), "working_approaches", {
                "arrangement": approach.arrangement, "at": approach.point,
                "purpose": approach.spec.purpose, "route": approach.spec.route,
                "encounter_excluded": approach.point in exclusions,
            })

        # The resolver emits all operations for a declaration together.
        for _, operations in groupby(self.population_operations, key=lambda entry: id(entry[0])):
            spec, operation = next(operations)
            point, _, properties = operation
            if isinstance(spec, GroupStock):
                targets = 1 + sum(1 for _ in operations)
                add(self.space_at[point], "terrain_stock" if isinstance(spec, TerrainStock) else "stock", {
                    **spec.model_dump(exclude_none=True), "targets": targets,
                    "expected_successful_rolls_at_default_rate": targets * spec.repeat * spec.chance / 100,
                }, population=True)
            elif isinstance(spec, ExactItem):
                add(self.space_at.get(point), "exact_items", {
                    "item": spec.item, "at": point, "chance": spec.chance, "guaranteed": spec.guaranteed,
                }, population=True)
            else:
                add(spec.space, "encounters", {
                    **spec.model_dump(exclude={"space", "at", "rect"}, exclude_none=True),
                    "x": properties["x"], "y": properties["y"], "z": point[2],
                    "expected_spawn_requests_at_default_density": (
                        (sum(spec.population) / 2 if spec.population is not None else 1) * spec.chance / 100
                    ),
                }, population=True)

        for point, fixture in self.furnishings.native.items():
            if isinstance(fixture, Vending):
                add(self.space_at[point], "native_fixture_stock", {
                    "at": point, "item_group": fixture.item_group, "expected_successful_rolls_at_default_rate": None,
                }, population=True)
        return {"background_population": "automatic_from_overmap_terrain_and_neighborhood",
                **({"parking": [row.model_dump() for row in self.plan.parking]} if self.plan.parking else {}),
                "location": location, "spaces": spaces, "unassigned": unassigned,
                **({"design": self.design_summary} if self.design_summary else {})}

    def preview(self):
        draft = {
            "kind": "architecture-draft",
            "plan": self.plan.model_dump(mode="json", by_alias=True, exclude_none=True),
            "summary": self.summary(),
        }
        previews = []
        for floor in sorted(self.architecture.floors, key=lambda f: f.z):
            tiles = sorted(floor.occupied_tiles(), key=lambda p: p[::-1])
            left, top = (min(axis) * SIZE for axis in zip(*tiles))
            rows = [
                [self.sketch.cells.get((x, y, floor.z)) for x in range(left, left + floor.columns * SIZE)]
                for y in range(top, top + floor.rows * SIZE)
            ]
            layers = {layer: [[getattr(t, layer) if t else None for t in row] for row in rows]
                      for layer in ("terrain", "furniture")}
            if self.plan.floors is None:
                draft.update(layers)
            else:
                previews.append({"z": floor.z, "tiles": tiles, "origin": (left, top), **layers})
        if self.plan.floors is not None:
            draft["floors"] = previews
        return draft

    def compile(self, content_id):
        placement = self.contract["function"]["definition"] if self.contract else {}
        sketch = self.sketch
        if self.plan.nested:
            # Keep the actual host terrain and omit only projected fixtures from the base palette.
            from copy import copy
            sketch = copy(sketch)
            sketch.cells = sketch.cells.copy()
            for spec in self.plan.nested:
                for point in self.installations[spec.model_dump_json()]:
                    sketch.cells[point] = sketch.cells[point].model_copy(update={"furniture": None})
        return compile_new_draft(self.sketch.repo, content_id, self.plan.title, self.architecture, sketch,
                                 objects=self.population_objects, access_openings=self.access_openings,
                                 native_furniture=[*self.furnishings.native_objects(), *self.nested_objects()],
                                 population_context=placement.get("placement_context"),
                                 settlement_role=placement.get("settlement_role"), placement=siting.placement(self))

    def validate_native(self, content_id, outputs, *, samples=None, cancelled=lambda: False, remaining=None, progress=None,
                        find_naturally=False):
        from .design_evidence import generated_review

        repo = self.sketch.repo
        regional = repo.definitions["region_settings"].get("default", {}).get(
            "terrain_and_furniture", {},
        )
        captures = []

        def canonical(layer, ident):
            # The native inspector reports the registered ID even when the plan used a JSON alias.
            declared = repo.definitions[layer].get(ident, {}).get("id")
            return declared if isinstance(declared, str) else ident

        def verify(result):
            generated = native_tiles(result)
            if generated.keys() != self.sketch.cells.keys():
                raise SpatialError("native_content", "The engine did not generate exactly the declared floor footprint.")
            parking.verify_native(self, generated, result)
            required_spawns = [(p, operation["monster"]) for p, kind, operation in self.additional_population
                               if kind == "place_monster"]
            if required_spawns:
                # Inspector exports include deferred spawns. Scratch renders need not include a trace.
                if "deferred_spawns" not in result or result.get("coverage", {}).get("deferred_spawns") == "unavailable":
                    raise SpatialError("native_content", "Required encounter spawn evidence is unavailable.")
                deferred = {(tuple(row["position"]), row["id"]) for row in result.get("deferred_spawns", ())}
                for p, monster in required_spawns:
                    if (tuple(generated[p]["position"]), monster) not in deferred:
                        raise SpatialError("native_content", f"Missing required {monster} at {p}.")
            items = defaultdict(list)
            if self.furnishings.native:
                for item in result["items"]:
                    items[tuple(item["position"])].append(item)
            furniture_variants = regional.get("furniture", {})
            terrain_variants = regional.get("terrain", {})
            for p, tile in self.sketch.cells.items():
                native = generated.get(p, {})
                terrain = canonical("terrain", tile.terrain)
                if not native or native["terrain"] not in terrain_variants.get(terrain, {terrain: 1}):
                    raise SpatialError("native_content", f"Engine terrain at {p}: "
                                       f"expected {tile.terrain}, got {native.get('terrain')}.")
                if self.space_at.get(p) is not None and self.walkable(p) and not native["passable"]:
                    raise SpatialError("native_content", f"The engine obstructed clear circulation at {p}.")
                operation = self.furnishings.native.get(p)
                expected = canonical("furniture", tile.furniture or "f_null")
                allowed = furniture_variants.get(expected, {expected: 1}).keys()
                if isinstance(operation, Plant):
                    if not any(i["id"] == operation.seed for i in items[tuple(native["position"])]):
                        raise SpatialError("native_content", f"Plant at {p} lacks seed {operation.seed}.")
                elif operation is not None:
                    _, alternatives = operation.furniture()
                    allowed = allowed | set(alternatives)
                if native["furniture"] not in allowed:
                    raise SpatialError("native_content", f"Engine furniture at {p}: expected {expected}, "
                                       f"got {native['furniture']}.")
                if isinstance(operation, Toilet):
                    water = [i["charges"] for i in items[tuple(native["position"])]
                             if i["id"] == "water" and i.get("container") == expected]
                    if len(water) != 1 or water[0] <= 0 or (operation.amount and water[0] != operation.amount):
                        raise SpatialError("native_content", f"Native toilet at {p[:2]} lacks the expected water.")
            for lower, upper in self.architecture.stairs:
                if "up" not in generated[lower].get("vertical", ()) or "down" not in generated[upper].get("vertical", ()):
                    raise SpatialError("native_content", f"The engine lost the stair connection at {lower} and {upper}.")
            captures.append(result)

        def with_samples():
            return {**captures[0], "review_samples": generated_review(self, captures)} if captures else None

        if samples is not None:
            evidence = []
            for sample in samples:
                verify(sample)
                generated = sample["generation"]
                evidence.append(f"Content-only engine generation passed at seed {generated['seed']}, "
                                f"rotation {generated['rotation']}.")
            return evidence, with_samples()

        roads = [Road(tile=n.omt, direction=n.edge) for n in self.plan.siting.neighbors
                 if n.connection == "local_road" and n.relationship == "required"] if siting.placement(self) else []
        _, evidence = validate_content(
            repo, content_id, outputs, cancelled, verify, find_naturally=find_naturally, suppress_map_extras=True,
            remaining=remaining, progress=progress, roads=roads,
        )
        return evidence, with_samples()
