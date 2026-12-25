"""Explicit single-tile architectural plans, independent of the layout and furnishing planners."""

from collections import defaultdict
from typing import Literal

from pydantic import Field, StrictInt, model_validator

from .design import Architecture, Floor, Model, Name, Sketch, SpatialError, Surface, Tile, points
from .generation_content import DIRECTIONS, compile_new_draft, native_tiles, validate_content
from .repository import mapgen_reuse

SIZE = 24
Position = tuple[StrictInt, StrictInt]
Axis = Literal["ns", "ew"]
Edge = Literal["north", "east", "south", "west"]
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
        if any(not (0 <= x <= SIZE and 0 <= y <= SIZE) for x, y in outline):
            raise SpatialError("geometry", f"Outline {outline} extends outside the {SIZE}x{SIZE} floor.")
        return outline


class Area(Footprint):
    terrain: Name


class Boundary(Model):
    terrain: Name
    start: Position = Field(alias="from")
    end: Position = Field(alias="to")

    def span(self):
        x, y = self.start
        right, bottom = self.end
        if x != right and y != bottom:
            raise SpatialError("geometry", f"Span {self.start} to {self.end} must be axis-aligned.")
        require_cell(self.start)
        require_cell(self.end)
        cells = [(u, v, 0) for v in range(min(y, bottom), max(y, bottom) + 1)
                 for u in range(min(x, right), max(x, right) + 1)]
        axis = "ns" if x != right else "ew" if y != bottom else None
        return cells, axis


class Opening(Boundary):
    id: Name
    axis: Axis
    connects: tuple[Name | None, Name | None]
    at_map_edge: bool = False


class Space(Footprint):
    name: Name
    approach: Position


class Fixture(Model):
    terrain: Name
    at: Position


class Access(Model):
    id: Name
    mode: Literal["pedestrian", "vehicular", "shared"]
    edge: Edge = "north"
    span: tuple[StrictInt, StrictInt]
    space: Name
    opening: Name


class Route(Model):
    connects: tuple[Name, Name]
    through: list[Name] = Field(default_factory=list, max_length=36)


class Plan(Model):
    title: Name
    base: Name
    areas: list[Area] = Field(default_factory=list, max_length=128)
    boundaries: list[Boundary] = Field(default_factory=list, max_length=4 * SIZE**2)
    openings: list[Opening] = Field(default_factory=list, max_length=SIZE**2)
    fixtures: list[Fixture] = Field(default_factory=list, max_length=SIZE**2)
    spaces: list[Space] = Field(default_factory=list, max_length=36)
    access: list[Access] = Field(default_factory=list, max_length=4 * SIZE)
    routes: list[Route] = Field(default_factory=list, max_length=128)


def require_cell(point):
    if not all(0 <= n < SIZE for n in point):
        raise SpatialError("geometry", f"Cell {point} is outside the {SIZE}x{SIZE} floor.")


def barrier(terrain):
    return terrain.get("move_cost", 0) <= 0 or "THIN_OBSTACLE" in terrain.get("flags", ())


def doors(terrain):
    return bool(terrain.get("open") or terrain.get("close") or
                {"DOOR", "LOCKED"} & set(terrain.get("flags", ())))


class Construction:
    def __init__(self, repo, plan: Plan):
        self.plan = plan
        self.architecture = Architecture(
            floors=[Floor(z=0, rows=1, columns=1, base=plan.base)],
            surfaces=[Surface(z=0, outline=area.outline(), terrain=area.terrain) for area in plan.areas],
            regions=[], entries=[], reserves=[], stairs=[], road=None,
        )
        self.sketch = Sketch(repo)
        self.sketch.architecture(self.architecture)
        self.boundaries = defaultdict(set)
        for boundary in plan.boundaries:
            cells, axis = boundary.span()
            self.require_barrier(boundary.terrain)
            for point in cells:
                self.boundaries[point].add(axis)
                self.sketch.cells[point] = Tile(terrain=boundary.terrain)

        self.openings = {}
        self.thresholds = set()
        for opening in plan.openings:
            cells, axis = opening.span()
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
            for point in cells:
                self.sketch.cells[point] = Tile(terrain=opening.terrain)
                if not self.clear(point) and not (
                    "LOCKED" in terrain.get("flags", ()) or
                    (doors(terrain) and self.sketch.passable(point) and "WINDOW" not in terrain.get("flags", ()))
                ):
                    raise SpatialError("opening", f"Opening {opening.id} needs a door, gate, or clear passage.")
            self.openings[opening.id] = cells

        fixed = set()
        for fixture in plan.fixtures:
            require_cell(fixture.at)
            point = (*fixture.at, 0)
            self.sketch.asset("terrain", fixture.terrain)
            if point in fixed or point in self.thresholds:
                raise SpatialError("geometry", f"Fixture at {fixture.at} overlaps a fixture or opening.")
            if point in self.boundaries:
                self.require_barrier(fixture.terrain)
            fixed.add(point)
            self.sketch.cells[point] = Tile(terrain=fixture.terrain)

        self.approaches = {}
        self.space_at = {}
        self.approach_cells = {}
        for space in plan.spaces:
            mask = points(space.outline(), 0)
            approach = (*space.approach, 0)
            self.sketch.define_region(space.name, mask, approach)
            overlap = mask & self.space_at.keys()
            if overlap:
                point = min(overlap)
                raise SpatialError("geometry", f"Space {space.name} overlaps {self.space_at[point]} at {point[:2]}.")
            if not self.walkable(approach):
                raise SpatialError("access", f"Approach for {space.name} is obstructed at {space.approach}.")
            self.space_at.update(dict.fromkeys(mask, space.name))
            self.approaches[space.name] = approach
            self.approach_cells[space.name] = self.sketch.reachable(
                approach, lambda p: p in mask and self.walkable(p),
            )

        self.crossings = defaultdict(list)
        self.faces = {}
        for opening in plan.openings:
            self.check_opening(opening)
        access_ids = set()
        edge_spans = defaultdict(set)
        for access in plan.access:
            if access.id in access_ids:
                raise SpatialError("access", f"Duplicate access ID: {access.id}.")
            access_ids.add(access.id)
            self.check_access(access)
            lo, hi = access.span
            span = set(range(lo, hi + 1))
            if span & edge_spans[access.edge]:
                raise SpatialError("access", f"Access {access.id} overlaps another {access.edge} span; "
                                   "use shared for both modes.")
            edge_spans[access.edge].update(span)
        for route in plan.routes:
            a, b = route.connects
            domain = {a, b, *route.through}
            if a == b or not domain <= self.approaches.keys():
                raise SpatialError("access", f"Route {a} to {b} needs distinct endpoints and known spaces.")
            reached = self.reachable(a, domain)
            if self.approaches[b] not in reached:
                raise SpatialError("access", f"No geometric route from {a} to {b} within {', '.join(sorted(domain))}.")

    def require_barrier(self, ident):
        if not barrier(self.sketch.asset("terrain", ident)):
            raise SpatialError("geometry", f"Boundary terrain {ident} does not form a barrier.")

    def clear(self, point, mode="pedestrian"):
        tile = self.sketch.cells.get(point)
        if tile is None:
            return False
        terrain = self.sketch.repo.tile_catalog[tile.terrain]
        return mapgen_reuse.clear_for_mode({
            "passable": self.sketch.passable(point, allow_open=False) and not barrier(terrain),
            "door": doors(terrain),
        }, "walk" if mode == "pedestrian" else "vehicle")

    def walkable(self, point, mode="pedestrian"):
        return point not in self.boundaries and self.clear(point, mode)

    def check_opening(self, opening):
        if opening.connects[0] == opening.connects[1] or any(
            name is not None and name not in self.approaches for name in opening.connects
        ):
            raise SpatialError("opening", f"Opening {opening.id} must connect distinct, known spaces or exterior.")
        dx, dy = NORMAL[opening.axis]
        sides = None
        faces = defaultdict(list)
        for x, y, z in self.openings[opening.id]:
            a, b = (x - dx, y - dy, z), (x + dx, y + dy, z)
            names = self.space_at.get(a), self.space_at.get(b)
            outside = int(a not in self.sketch.cells) + int(b not in self.sketch.cells)
            if ((names != opening.connects and names[::-1] != opening.connects)
                    or (sides is not None and sides != names) or outside != int(opening.at_map_edge)):
                raise SpatialError("opening", f"Opening {opening.id} does not connect its declared sides at {(x, y)}.")
            sides = names
            for name, point in zip(names, (a, b)):
                if point in self.sketch.cells and not self.walkable(point):
                    raise SpatialError("access", f"Opening {opening.id} has an obstructed approach at {point[:2]}.")
                if name is not None and point not in self.approach_cells[name]:
                    raise SpatialError("access", f"Opening {opening.id} cannot reach the approach for {name}.")
                faces[name].append(point)
            if None not in names:
                self.crossings[a].append(b)
                self.crossings[b].append(a)
        self.faces[opening.id] = faces

    def reachable(self, start, spaces):
        return self.sketch.reachable(
            self.approaches[start], lambda p: self.space_at.get(p) in spaces and self.walkable(p),
            extra_links=self.crossings,
        )

    def check_access(self, access):
        lo, hi = access.span
        faces = self.faces.get(access.opening, {})
        if not 0 <= lo <= hi < SIZE or access.space not in faces:
            raise SpatialError("access", f"Access {access.id} needs a valid edge span and a connected named space.")
        dx, dy = DIRECTIONS[access.edge]
        across = 1 if dx else 0
        edge = SIZE - 1 if dx + dy > 0 else 0
        starts = [(edge, i, 0) if dx else (i, edge, 0) for i in range(lo, hi + 1)]
        thresholds = self.openings[access.opening]
        at_edge = set(starts) <= set(thresholds) and all(
            (x + dx, y + dy, z) in faces.get(None, ()) for x, y, z in starts
        )
        if at_edge and access.mode == "pedestrian":
            return  # The opening check already verified the full inboard approach.
        if access.mode == "pedestrian":
            if all(p in self.approach_cells[access.space] for p in starts):
                return
            raise SpatialError("access", f"Access {access.id} cannot reach {access.opening} through {access.space}.")

        # Preserve a full-width clear strip, not merely a route that could pinch down to one tile.
        depth_values = {p[1 - across] for p in thresholds}
        if len(depth_values) != 1:
            raise SpatialError("access", f"Vehicular access {access.id} needs an opening parallel to its edge.")
        depth = abs(edge - depth_values.pop())
        frontage = self.approach_cells[access.space]
        near_face = faces.get(None if at_edge else access.space, ())
        for x, y, z in starts:
            target = x - dx * depth, y - dy * depth, z
            if (
                target not in thresholds
                or (target[0] + dx, target[1] + dy, z) not in near_face
                or not self.clear(target, access.mode)
                or not self.walkable((target[0] - dx, target[1] - dy, z), access.mode)
                or any(p not in frontage or not self.clear(p, access.mode)
                       for p in ((x - dx * i, y - dy * i, z) for i in range(depth)))
            ):
                raise SpatialError("access", f"Vehicular access {access.id} has no clear aligned lane from {(x, y)}.")

    def preview(self):
        return {
            "kind": "architecture-draft",
            "plan": self.plan.model_dump(mode="json", by_alias=True, exclude_none=True),
            "terrain": [[self.sketch.cells[x, y, 0].terrain for x in range(SIZE)] for y in range(SIZE)],
        }

    def compile(self, content_id):
        access_openings = [
            {"side": access.edge, "range": access.span, "mode": access.mode} for access in self.plan.access
        ]
        return compile_new_draft(self.sketch.repo, content_id, self.plan.title, self.architecture, self.sketch,
                                 access_openings=access_openings)

    def validate_native(self, content_id, outputs):
        repo = self.sketch.repo
        regional = repo.definitions["region_settings"].get("default", {}).get(
            "terrain_and_furniture", {},
        ).get("terrain", {})
        capture = None

        def verify(result):
            nonlocal capture
            generated = native_tiles(result)
            for p, tile in self.sketch.cells.items():
                native = generated.get(p, {})
                if not native or native["terrain"] not in regional.get(tile.terrain, {tile.terrain: 1}):
                    raise SpatialError("native_content", f"Engine terrain at {p[:2]}: "
                                       f"expected {tile.terrain}, got {native.get('terrain')}.")
            if capture is None:
                capture = result

        _, evidence = validate_content(repo, content_id, outputs, lambda: False, verify, find_naturally=False)
        return evidence, capture
