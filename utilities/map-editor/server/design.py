"""The editor-side location design and its deterministic spatial operations."""

from collections import Counter, deque
from typing import Annotated, Literal

from pydantic import BaseModel, ConfigDict, Field, StrictBool, StrictInt, field_validator, model_validator

from .mapgen import coordinate

XY = tuple[int, int]
XYZ = tuple[int, int, int]
Position = tuple[StrictInt, StrictInt]
Position3 = tuple[StrictInt, StrictInt, StrictInt]
Name = Annotated[str, Field(min_length=1, max_length=80)]
Description = Annotated[str, Field(min_length=1, max_length=600)]
DIRS = ((0, -1), (1, 0), (0, 1), (-1, 0))
MAX_DESIGN_CELLS = 72_000
MAX_FLOORS = 5
MAX_SURFACES_PER_FLOOR = 128
OMT_SIZE = 24
MAX_FLOOR_TILES = 5
MAX_FLOOR_SIDE = MAX_FLOOR_TILES * OMT_SIZE


class Model(BaseModel):
    model_config = ConfigDict(extra="forbid")


class Concept(Model):
    title: Name
    history: Description
    experience: Description
    requirements: list[Description] = Field(min_length=1, max_length=20)


class Floor(Model):
    z: int = Field(ge=-4, le=4)
    columns: int = Field(ge=1, le=MAX_FLOOR_TILES)
    rows: int = Field(ge=1, le=MAX_FLOOR_TILES)
    base: Name
    shell: list[list[Name]] | None = None
    tiles: list[Position] | None = Field(default=None, min_length=1, max_length=MAX_FLOOR_TILES**2)

    @model_validator(mode="after")
    def validate_footprint(self):
        if self.tiles is not None:
            xs, ys = zip(*self.tiles)
            if len(set(self.tiles)) != len(self.tiles) or any(
                not 0 <= n < MAX_FLOOR_TILES for tile in self.tiles for n in tile
            ):
                raise ValueError(f"Floor {self.z} needs distinct overmap tiles in the construction grid.")
            if (self.columns, self.rows) != (max(xs) - min(xs) + 1, max(ys) - min(ys) + 1):
                raise ValueError(f"Floor {self.z} dimensions do not match its occupied tiles.")
            if self.shell is not None:
                raise ValueError("A reused shell requires its original rectangular floor grid.")
        return self

    def occupied_tiles(self):
        return self.tiles if self.tiles is not None else [
            (x, y) for y in range(self.rows) for x in range(self.columns)
        ]


class Region(Model):
    name: Name
    purpose: Description
    z: int
    outline: list[XY] = Field(min_length=4, max_length=24)
    floor: Name
    wall: Name | None
    approach: XY
    relative_to: Name | None = None


class Surface(Model):
    z: int
    outline: list[XY] = Field(min_length=4, max_length=24)
    terrain: Name


class Road(Model):
    tile: XY
    direction: Literal["north", "east", "south", "west"]


class Architecture(Model):
    floors: list[Floor] = Field(max_length=MAX_FLOORS)
    regions: list[Region] = Field(max_length=36)
    surfaces: list[Surface] = Field(max_length=MAX_FLOORS * MAX_SURFACES_PER_FLOOR,
                                    description=f"Up to {MAX_SURFACES_PER_FLOOR} surfaces per floor.")
    entries: list[XYZ] = Field(max_length=12)
    reserves: list[XYZ] = Field(max_length=240)
    stairs: list[tuple[XYZ, XYZ]] = Field(max_length=12)
    road: Road | None
    site_roles: dict[str, list[XYZ]] = Field(default_factory=dict)

    @field_validator("surfaces")
    @classmethod
    def check_surface_limit(cls, surfaces):
        for z, count in Counter(surface.z for surface in surfaces).items():
            if count > MAX_SURFACES_PER_FLOOR:
                raise ValueError(f"Use at most {MAX_SURFACES_PER_FLOOR} surfaces on floor {z}.")
        return surfaces


class Object(Model):
    name: Name
    kind: Literal["furniture", "terrain", "nested"]
    asset: Name
    offset: XY | None


class Constraint(Model):
    subject: Name
    relation: Literal["against_wall", "adjacent_to", "near", "accessible_approach"]
    target: Name | None
    distance: int = Field(ge=1, le=16)
    required: bool


class Arrangement(Model):
    name: Name
    region: Name
    purpose: Description
    anchor: XY | None
    objects: list[Object] = Field(min_length=1, max_length=12)
    constraints: list[Constraint] = Field(max_length=32)
    repeats: list[XY] = Field(default_factory=list, max_length=8)


class Furnishing(Model):
    arrangements: list[Arrangement] = Field(max_length=40)


class Entity(Model):
    kind: Literal["item", "monster", "field", "vehicle"]
    asset: Name
    at: XYZ
    chance: int = Field(ge=1, le=100)
    rotation: Literal[0, 90, 180, 270]
    guaranteed: StrictBool = False

    @model_validator(mode="after")
    def validate_guarantee(self):
        if self.guaranteed and (self.kind != "item" or self.chance != 100):
            raise ValueError("Only exact items with 100% chance can be guaranteed.")
        return self


class Damage(Model):
    at: XYZ
    terrain: Name | None
    furniture: Name | None


class Population(Model):
    placements: list[Entity] = Field(max_length=160)
    damage: list[Damage] = Field(default_factory=list, max_length=40)


class Scope(Model):
    regions: list[Name] = Field(min_length=1, max_length=12)


class Finding(Model):
    stage: Literal["architecture", "furnishing", "storytelling", "gameplay"]
    region: Name
    problem: Description
    blocking: bool


class Review(Model):
    findings: list[Finding] = Field(max_length=12)


class Tile(Model):
    terrain: Name
    furniture: Name | None = None


class Placed(Model):
    name: Name
    asset: Name
    kind: Literal["furniture", "terrain", "nested"]
    at: XYZ
    rotation: int
    effect: list[tuple[XYZ, Tile]]


class Composition(Model):
    spec: Arrangement
    placed: list[Placed]
    clearances: list[XYZ] = Field(default_factory=list)
    variant_blocked: list[XYZ] = Field(default_factory=list)
    fallback_reasons: list[str] = Field(default_factory=list)


class SpatialError(ValueError):
    def __init__(self, code, message, **context):
        super().__init__(message)
        self.issue = {"code": code, "message": message, **context}


def polygon(outline):
    edges = tuple(zip(outline, (*outline[1:], outline[0])))
    xs, ys = zip(*outline)
    if (
        len(set(outline)) != len(outline)
        or max(xs) - min(xs) > MAX_FLOOR_SIDE or max(ys) - min(ys) > MAX_FLOOR_SIDE
        or any(abs(n) > 240 for point in outline for n in point)
        or any((a[0] == b[0]) == (a[1] == b[1]) for a, b in edges)
    ):
        raise SpatialError("geometry", "A footprint needs a simple axis-aligned outline within the design limit.")
    for i, (a, b) in enumerate(edges):
        for j, (c, d) in enumerate(edges):
            if j <= i + 1 or (i == 0 and j == len(edges) - 1):
                continue
            if all(max(min(a[k], b[k]), min(c[k], d[k])) <= min(max(a[k], b[k]), max(c[k], d[k]))
                   for k in (0, 1)):
                raise SpatialError("geometry", "A footprint outline crosses or touches itself.")
    cells = {
        (x, y) for y in range(min(ys), max(ys)) for x in range(min(xs), max(xs))
        if sum(a[0] == b[0] and a[0] > x and min(a[1], b[1]) <= y < max(a[1], b[1]) for a, b in edges) % 2
    }
    if not cells:
        raise SpatialError("geometry", "The footprint is empty.")
    return cells


def points(outline, z):
    return {(x, y, z) for x, y in polygon(outline)}


def plate_outline(cells):
    """Return the single simple room outline for a floor mask, if representable."""
    if not cells:
        return None
    z = min(cells)[2]
    edges = {}
    for x, y, _ in cells:
        for neighbor, start, end in (
            ((x, y - 1, z), (x, y), (x + 1, y)),
            ((x + 1, y, z), (x + 1, y), (x + 1, y + 1)),
            ((x, y + 1, z), (x + 1, y + 1), (x, y + 1)),
            ((x - 1, y, z), (x, y + 1), (x, y)),
        ):
            if neighbor not in cells:
                if start in edges:
                    return None
                edges[start] = end
    start = min(edges)
    boundary = [start]
    while (end := edges[boundary[-1]]) != start:
        boundary.append(end)
    if len(boundary) != len(edges):
        return None  # The editor's room outlines cannot represent holes.
    outline = [p for i, p in enumerate(boundary)
               if all(p[axis] != boundary[i - 1][axis] or p[axis] != edges[p][axis] for axis in (0, 1))]
    return outline if len(outline) <= 24 and points(outline, z) == cells else None


def nearby(point):
    x, y, z = point
    return ((x + dx, y + dy, z) for dx, dy in DIRS)


def rotate(point, turns):
    x, y = point
    return ((x, y), (-y, x), (-x, -y), (y, -x))[turns]


def rotate_cell(point, turns, width, height):
    x, y = point
    return ((x, y), (height - 1 - y, x), (width - 1 - x, height - 1 - y), (y, width - 1 - x))[turns]


def footprint(region):
    return points(region.outline, region.z)


def resolve_regions(regions):
    by_name = {region.name: region for region in regions}
    if len(by_name) != len(regions):
        raise SpatialError("geometry", "Every region needs a unique name.")
    ready = {}

    def resolve(name, stack):
        if name in ready:
            return ready[name]
        if name not in by_name or name in stack:
            raise SpatialError("geometry", f"Unknown or circular region anchor: {name}.")
        region = by_name[name]
        if region.relative_to is not None:
            parent = resolve(region.relative_to, (*stack, name))
            dx, dy = parent.approach
            region = region.model_copy(update={
                "outline": [(x + dx, y + dy) for x, y in region.outline],
                "approach": (region.approach[0] + dx, region.approach[1] + dy),
                "relative_to": None,
            })
        ready[name] = region
        return region

    return [resolve(region.name, ()) for region in regions]


def reachable_points(start, passable, vertical):
    if not passable(start):
        return set()
    seen = {start}
    queue = deque([start])
    while queue:
        point = queue.popleft()
        for candidate in (*nearby(point), *vertical.get(point, ())):
            if candidate not in seen and passable(candidate):
                seen.add(candidate)
                queue.append(candidate)
    return seen


class Sketch:
    def __init__(self, repo, base=None, protected=(), allowed=None, preserve_base=True):
        self.repo = repo
        self.base = dict(base or {})
        self.cells = self.base.copy()
        self.protected = set(protected)
        self.allowed = allowed
        self.route_domain = None
        self.preserve_base = bool(self.base) and preserve_base
        self.occupied = set()
        self.reserved = set()
        self.variant_blocked = set()
        self.regions = {}
        self.entries = []
        self.stairs = []
        self.site_roles: dict[str, set[XYZ]] = {}
        self._base_components = {}

    def asset(self, kind, id_):
        tile = self.repo.tile_catalog.get(id_)
        if not tile or tile["layer"] != kind or id_ in ("t_null", "f_null"):
            raise SpatialError("asset", f"Unknown or unusable {kind} ID: {id_}.")
        return tile

    def passable(self, point, changes=None, *, allow_open=True):
        return point not in self.variant_blocked and self._tile_passable(
            (changes or {}).get(point) or self.cells.get(point), allow_open=allow_open,
        )

    def _tile_passable(self, tile, *, allow_open=True):
        if tile is None:
            return False
        ground = self.repo.tile_catalog.get(tile.terrain, {})
        furnishing = self.repo.tile_catalog.get(tile.furniture, {}) if tile.furniture else {}
        flags = ground.get("flags", ())
        return bool(
            (ground.get("move_cost", 0) > 0 or (allow_open and ground.get("open") and "LOCKED" not in flags))
            and not ({"NO_FLOOR", "DEEP_WATER"} & set(flags))
            and (furnishing.get("move_cost_mod", 0) >= 0 or (allow_open and furnishing.get("open")))
        )

    def require_position(self, point, allowed=None):
        if (point not in self.cells or point in self.protected
                or (self.allowed is not None and point not in self.allowed)
                or (allowed is not None and point not in allowed)):
            raise SpatialError("scope", f"{point} is outside the editable area or protected.", position=point)

    def define_region(self, name, cells, approach):
        if name in self.regions:
            raise SpatialError("geometry", f"Duplicate region name: {name}.")
        if approach not in cells:
            raise SpatialError("geometry", f"The approach for {name} is outside its outline.")
        if outside := cells - self.cells.keys():
            point = min(outside)
            raise SpatialError("geometry", f"Region {name} extends outside its floor.", position=point)
        self.regions[name] = cells

    def architecture(self, arch):
        if arch.site_roles:
            self.site_roles = {**self.site_roles, **{role: set(points) for role, points in arch.site_roles.items()}}
        floor_ids = set()
        for floor in arch.floors:
            self.asset("terrain", floor.base)
            if floor.z in floor_ids or self.base:
                raise SpatialError("geometry", "A floor cannot be declared twice or replace an imported floor.")
            floor_ids.add(floor.z)
            omts = floor.occupied_tiles()
            if len(self.cells) + len(omts) * OMT_SIZE**2 > MAX_DESIGN_CELLS:
                raise SpatialError("geometry", "The architecture exceeds the cell limit.")
            tile = Tile(terrain=floor.base)
            width, height = floor.columns * OMT_SIZE, floor.rows * OMT_SIZE
            if floor.shell is not None:
                if len(floor.shell) != height or any(len(row) != width for row in floor.shell):
                    raise SpatialError("geometry", "The reused shell does not match its declared floor size.")
                tiles = {ident: Tile(terrain=ident) for row in floor.shell for ident in set(row)}
                for ident in tiles:
                    self.asset("terrain", ident)
                self.cells.update({(x, y, floor.z): tiles[ident]
                                   for y, row in enumerate(floor.shell) for x, ident in enumerate(row)})
            else:
                self.cells.update({
                    (tx * OMT_SIZE + x, ty * OMT_SIZE + y, floor.z): tile
                    for tx, ty in omts for y in range(OMT_SIZE) for x in range(OMT_SIZE)
                })
        if not self.cells:
            raise SpatialError("geometry", "Declare at least one floor.")
        bodies = set()
        walls = set()
        for region in arch.regions:
            cells = footprint(region)
            self.define_region(region.name, cells, (*region.approach, region.z))
            self.asset("terrain", region.floor)
            if region.wall:
                self.asset("terrain", region.wall)
            for point in cells:
                if self.preserve_base or any(floor.z == region.z and floor.shell is not None for floor in arch.floors):
                    continue
                if self.base:
                    self.require_position(point)
                edge = region.wall is not None and any(n not in cells for n in nearby(point))
                if point in bodies or (not edge and point in walls):
                    raise SpatialError("geometry", f"Region interiors overlap at {point}.", region=region.name)
                if edge:
                    if point in walls and self.cells[point].terrain != region.wall:
                        raise SpatialError("geometry", f"Shared wall materials disagree at {point}.")
                    walls.add(point)
                else:
                    bodies.add(point)
                terrain = region.wall if edge else region.floor
                if terrain != self.cells[point].terrain:
                    self.cells[point] = Tile(terrain=terrain)
        for surface in arch.surfaces:
            self.asset("terrain", surface.terrain)
            for point in points(surface.outline, surface.z):
                self.require_position(point)
                self.cells[point] = Tile(terrain=surface.terrain)
        self.entries.extend(arch.entries)
        self.reserved.update((*arch.entries, *arch.reserves))
        for lower, upper in arch.stairs:
            self.connect_stairs(lower, upper)

    def connect_stairs(self, lower, upper):
        if lower[:2] != upper[:2] or lower[2] + 1 != upper[2]:
            raise SpatialError("vertical", f"Stairs do not align: {lower} and {upper}.")
        for point, flag in ((lower, "GOES_UP"), (upper, "GOES_DOWN")):
            definition = self.repo.tile_catalog.get(self.cells[point].terrain, {}) if point in self.cells else {}
            if flag not in definition.get("flags", ()):
                raise SpatialError("vertical", f"Expected stair capability {flag} at {point}.")
        self.reserved.update((lower, upper))
        self.stairs.append((lower, upper))

    def reachable(self, start, passable=None, *, extra_links=None):
        links = {p: list(neighbors) for p, neighbors in (extra_links or {}).items()}
        for lower, upper in self.stairs:
            links.setdefault(lower, []).append(upper)
            links.setdefault(upper, []).append(lower)
        return reachable_points(start, passable or self.passable, links)

    def _base_component(self, point):
        if point not in self._base_components:
            cells = reachable_points(point, lambda p: self._tile_passable(self.base.get(p)), {})
            self._base_components.update(dict.fromkeys(cells, point))
        return self._base_components.get(point)

    def check_routes(self, architecture, changes=None, extra_blocked=(), extra_required=()):
        starts = architecture.entries
        if not starts:
            raise SpatialError("access", "Declare at least one usable entrance or approach to the edited area.")
        needed = self.reserved | {(*region.approach, region.z) for region in architecture.regions} | set(extra_required)
        blocked = set(extra_blocked)

        def passable(point):
            return (point not in blocked and (self.route_domain is None or point in self.route_domain)
                    and self.passable(point, changes))

        unusable = sorted(p for p in needed if not passable(p))
        if unusable:
            raise SpatialError("access", f"Required positions are obstructed: {unusable[:8]}.", positions=unusable[:8])
        routes = {starts[0]: needed}
        if self.preserve_base:
            # Existing architecture may already separate service entrances or locked rooms.
            baseline = {}
            primary = self._base_component(starts[0])
            for point in (*starts, *sorted(needed)):
                component = self._base_component(point) or primary
                anchor, goals = baseline.setdefault(component, (point, set()))
                goals.add(point)
            routes = dict(baseline.values())
        for start, goals in routes.items():
            missing = sorted(goals - self.reachable(start, passable))
            if missing:
                raise SpatialError("access", f"Required positions cannot be reached from {start}: {missing[:8]}.",
                                   positions=missing[:8])

    def replay(self, compositions):
        for composition in compositions:
            self.reserved.update(composition.clearances)
            self.variant_blocked.update(composition.variant_blocked)
            self.apply_placements(composition.placed)

    def apply_placements(self, placed):
        for obj in placed:
            for point, value in obj.effect:
                self.cells[point] = value
                self.occupied.add(point)

    def compose(self, spec, architecture, template, cancelled, rotations=range(4), *, priority=None):
        region = self.regions.get(spec.region)
        if region is None:
            raise SpatialError("region", f"Unknown region: {spec.region}.", arrangement=spec.name)
        names = {obj.name for obj in spec.objects}
        if len(names) != len(spec.objects) or any(
            c.subject not in names
            or (c.relation in ("adjacent_to", "near") and (c.target not in names or c.target == c.subject))
            for c in spec.constraints
        ):
            raise SpatialError("constraint", f"Invalid object references in {spec.name}.", arrangement=spec.name)
        for obj in spec.objects:
            if obj.kind != "nested":
                self.asset(obj.kind, obj.asset)
        if self.preserve_base and any(obj.kind == "terrain" for obj in spec.objects):
            raise SpatialError("scope", "Imported architecture cannot be changed.", arrangement=spec.name)
        allowed = {
            p for p in region if p not in self.occupied | self.reserved | self.protected
            and (self.allowed is None or p in self.allowed) and self.passable(p)
            and not self.cells[p].furniture
        }
        z = next(iter(region))[2]
        anchors = [(*spec.anchor, z)] if spec.anchor else sorted(
            allowed, key=lambda p: (priority(p) if priority else 0, p[1], p[0]))
        attempts = 0
        route_checks = 0
        local_candidates = []
        solution = None
        best = -1
        perfect = sum(not c.required for c in spec.constraints)

        def search(index, anchor, turns, selected, edits):
            nonlocal attempts, route_checks, solution, best
            if cancelled():
                raise InterruptedError("Generation cancelled.")
            if index == len(spec.objects):
                score = self.score(spec.constraints, selected, edits)
                if score is None or score <= best or route_checks >= 64:
                    return
                route_checks += 1
                clearances = sorted({p for c in spec.constraints if c.relation == "accessible_approach" and c.required
                                     for p in self.approach(selected[c.subject].at, c.distance, edits)})
                try:
                    self.check_routes(architecture, edits, extra_required=clearances)
                except SpatialError:
                    return
                solution = Composition(spec=spec, placed=list(selected.values()), clearances=clearances)
                best = score
                return
            obj = spec.objects[index]
            dx, dy = rotate(obj.offset or (0, 0), turns)
            ox, oy, _ = anchor
            preferred = (ox + dx, oy + dy, z)
            candidates = [preferred]
            if obj.offset is None and index:
                candidates = local_candidates
            for candidate in candidates:
                attempts += 1
                if attempts > 8_000 or route_checks >= 64 or best == perfect:
                    return
                if candidate not in allowed or candidate in edits:
                    continue
                cx, cy, cz = candidate
                if obj.kind == "nested":
                    nested = template(obj.asset, turns)
                    if nested is None:
                        continue
                    if self.preserve_base and any(t is not None for t, _ in nested.values()):
                        continue
                    effect = {}
                    for (rx, ry), (terrain, furniture) in nested.items():
                        p = cx + rx, cy + ry, cz
                        if p not in allowed or p in edits or (p[0] // 24, p[1] // 24) != (cx // 24, cy // 24):
                            break
                        if self.base and self.base[p] != self.cells[p]:
                            break
                        effect[p] = Tile(terrain=terrain or self.cells[p].terrain,
                                         furniture=furniture or self.cells[p].furniture)
                    if len(effect) != len(nested):
                        continue
                else:
                    effect = {candidate: self.cells[candidate].model_copy(update={obj.kind: obj.asset})}
                updated = edits | effect
                selected[obj.name] = Placed(name=obj.name, kind=obj.kind, asset=obj.asset, at=candidate,
                                            rotation=turns, effect=list(effect.items()))
                if self.score(spec.constraints, selected, updated, partial=index + 1 < len(spec.objects)) is not None:
                    search(index + 1, anchor, turns, selected, updated)
                del selected[obj.name]

        for anchor in anchors:
            if attempts > 8_000 or route_checks >= 64 or best == perfect:
                break
            if any(obj.offset is None for obj in spec.objects[1:]):
                ax, ay, az = anchor
                local_candidates = [(ax + dx, ay + dy, az)
                                    for d in range(1, 17) for dx in range(-d, d + 1)
                                    for dy in sorted({d - abs(dx), abs(dx) - d})
                                    if (ax + dx, ay + dy, az) in allowed][:24]
            for turns in rotations:
                search(0, anchor, turns, {}, {})
        if solution is None:
            raise SpatialError("arrangement", f"No admissible placement for {spec.name} in {spec.region}.",
                               region=spec.region, arrangement=spec.name, candidates=attempts, route_checks=route_checks)
        self.replay([solution])
        return solution

    def arrange(self, spec, architecture, template, cancelled):
        primary = self.compose(spec, architecture, template, cancelled)
        patterns = [primary]
        if not spec.repeats:
            return patterns
        first = primary.placed[0]
        dx, dy = rotate(spec.objects[0].offset or (0, 0), first.rotation)
        ax, ay = first.at[0] - dx, first.at[1] - dy
        for index, offset in enumerate(spec.repeats, start=2):
            rx, ry = rotate(offset, first.rotation)
            repeat = spec.model_copy(update={"name": f"{spec.name[:74]} #{index}",
                                             "anchor": (ax + rx, ay + ry), "repeats": []})
            patterns.append(self.compose(repeat, architecture, template, cancelled, (first.rotation,)))
        return patterns

    def approach(self, point, distance, changes):
        x, y, z = point
        for dx, dy in DIRS:
            ray = [(x + dx * d, y + dy * d, z) for d in range(1, distance + 1)]
            if all(p not in changes and p not in self.occupied and self.passable(p) for p in ray):
                return ray
        return []

    def score(self, constraints, selected, changes, partial=False):
        score = 0
        for constraint in constraints:
            subject = selected.get(constraint.subject)
            target = selected.get(constraint.target)
            if subject is None or (constraint.relation in ("adjacent_to", "near") and target is None):
                continue
            x, y, z = subject.at
            if constraint.relation == "against_wall":
                ok = any(
                    "WALL" in self.repo.tile_catalog.get(self.cells[p].terrain, {}).get("flags", ())
                    for p in nearby(subject.at) if p in self.cells
                )
            elif constraint.relation == "accessible_approach":
                if partial:
                    continue
                ok = bool(self.approach(subject.at, constraint.distance, changes))
            else:
                distance = abs(x - target.at[0]) + abs(y - target.at[1])
                ok = distance == 1 if constraint.relation == "adjacent_to" else distance <= constraint.distance
            if not ok and constraint.required:
                return None
            score += ok and not constraint.required
        return score


def nested_effects(repo, ident, turns, *, furnishings_only=False):
    """Read fixed native row/palette variants so each can be checked at the same anchor."""
    keys = [key for key in repo.maps_by_id.get(ident, ()) if repo.map_index[key]["kind"] == "nested"]
    if not keys:
        raise SpatialError("template", f"Unknown nested mapgen: {ident}.")
    effects = []
    population = {"items", "item", "place_item", "place_items"}
    if not furnishings_only:
        population.update({"place_fields", "place_monster", "place_monsters"})
    for key in keys:
        raw = repo.raw_map(key)
        if raw.get("disabled") or raw.get("weight", 1000) == 0:
            continue
        obj = raw.get("object", {})
        supported = {"rows", "mapgensize", "terrain", "furniture", "palettes", "rotation", "//"} | population
        doc = repo.document(key)
        turns_raw = coordinate(obj.get("rotation", 0))
        if (raw.get("method") != "json" or set(obj) - supported or turns_raw != (0, 0)
                or not doc["cells"] or not isinstance(obj.get("rows"), list)):
            raise SpatialError("template", f"Cannot verify the effects of nested mapgen {ident}.")
        w, h = doc["width"], doc["height"]
        rotated = {}
        for y, row in enumerate(doc["cells"]):
            for x, cell in enumerate(row):
                if any(warning != "Symbol carries placements or unsupported behavior" for warning in cell["warnings"]) or any(
                    placement["kind"] not in population for placement in cell["placements"]
                ):
                    raise SpatialError("template", f"Cannot verify a nested symbol or placement in {ident}.")
                p = rotate_cell((x, y), turns, w, h)
                terrain, furniture = cell["terrain"], cell["furniture"]
                rotated[p] = terrain if terrain != "t_null" else None, furniture if furniture != "f_null" else None
        effects.append(rotated)
    if not effects or not effects[0] or any(effect.keys() != effects[0].keys() for effect in effects[1:]):
        raise SpatialError("template", f"Nested variants of {ident} do not share a verifiable footprint.")
    return effects


def nested_effect(repo, ident, turns):
    effects = nested_effects(repo, ident, turns)
    if any(effect != effects[0] for effect in effects[1:]):
        raise SpatialError("template", f"Nested variants of {ident} do not share a verifiable effect.")
    return effects[0]
