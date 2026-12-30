"""Lower the designer's painted cells and annotations to ordinary Construction records."""

from collections import defaultdict
from dataclasses import dataclass

from pydantic import Field, StrictInt, ValidationError
from pydantic.json_schema import SkipJsonSchema

from . import arrangements, study_geometry
from .construction import (
    NORMAL, Access, GutterRun, Level, NamedRoute, Opening, Plan, Route, Space, Stair, barrier, doors,
)
from .design import (
    DIRS, MAX_FLOOR_SIDE, OMT_SIZE, Model, Name, Position, Sketch, SpatialError, points, reachable_points,
)
from .furnishing import Native, Part, check_part
from .parking import DrawingEquipment, Equipment, ParkingRow

WALL_FAMILIES = {"walls", "windows", "doors", "gates", "perimeter"}


class Paint(Model):
    asset: Name
    cells: list[Position | tuple[StrictInt, StrictInt, StrictInt, StrictInt]] = Field(min_length=1, max_length=128)
    native: Native | None = None
    share_walls: SkipJsonSchema[bool] = Field(default=False, exclude_if=lambda v: not v)


@dataclass(frozen=True)
class PaintSource:
    """Transient provenance for a named element or a registration repair."""
    name: str
    original: Paint | None = None


class Sheet(Model):
    z: StrictInt = Field(ge=-4, le=4)
    tiles: list[Position] = Field(min_length=1, max_length=25)
    base: Name
    paint: list[Paint] = Field(max_length=576)
    equipment: list[DrawingEquipment] = Field(default_factory=list, max_length=96, exclude_if=lambda v: not v)
    reach_ins: list[Position] = Field(default_factory=list, max_length=576, exclude_if=lambda v: not v)


def equipment_cells(repo, sheet, terrain, furniture):
    occupied = {}
    for index, spec in enumerate(sheet.equipment):
        tile = tuple(n // OMT_SIZE for n in spec.at)
        for point in spec.footprint(repo, sheet.z) | {(*spec.at, sheet.z)}:
            x, y, _ = point
            surface = repo.tile_catalog[terrain.get((x, y), sheet.base)]
            if (tile not in sheet.tiles or (x // OMT_SIZE, y // OMT_SIZE) != tile or point in occupied
                    or (x, y) in furniture or barrier(surface) or doors(surface)
                    or "NO_FLOOR" in surface["flags"]):
                raise SpatialError("vehicle", f"Equipment {index} ({spec.prototype}) needs clear floor on one OMT "
                                   f"at {point}.", position=point, equipment_index=index)
            occupied[point] = spec
    return occupied


class Drawing(Model):
    title: Name
    floors: list[Sheet] = Field(min_length=1, max_length=5)


class Correction(Model):
    z: int = 0
    index: int | None = Field(default=None, ge=0, description="Original zero-based paint index on z. Omit to append.")
    value: Paint | None = Field(default=None, description="Replace the whole stroke. Null deletes it.")


class EquipmentCorrection(Model):
    z: StrictInt = 0
    index: StrictInt = Field(ge=0, description="Original zero-based equipment index on this floor.")
    value: DrawingEquipment | None = Field(description="Replace this placement. Null removes it.")


class RoomLabel(Model):
    """A semantic label inside a room whose perimeter is already drawn."""
    name: Name
    approach: Position
    activities: list[Name] = Field(default_factory=list)
    supports: list[Name] = Field(default_factory=list)


class RegionLabel(Model):
    """Name one complete registerable region from the furnished drawing."""
    region: Name
    name: Name
    activities: list[Name] = Field(default_factory=list)
    supports: list[Name] = Field(default_factory=list)


class Labels(Model):
    z: int = 0
    spaces: list[RegionLabel | RoomLabel | Space] = Field(max_length=36)
    openings: list[Opening] = Field(default_factory=list, max_length=576)
    reserves: list[Position] = Field(default_factory=list, max_length=576)


class Registration(Model):
    floors: list[Labels] = Field(min_length=1, max_length=5)
    access: list[Access] = Field(min_length=1, max_length=96)
    corrections: list[Correction] = Field(default_factory=list, max_length=96)
    equipment_corrections: list[EquipmentCorrection] = Field(default_factory=list, max_length=96)
    stairs: list[Stair] = Field(default_factory=list, max_length=12)
    gutters: list[GutterRun] = Field(default_factory=list, max_length=32)
    parking: list[ParkingRow] = Field(default_factory=list, max_length=24)
    equipment: list[Equipment] = Field(default_factory=list, max_length=96)
    nested: list[arrangements.NativeLayout] = Field(default_factory=list, max_length=96)
    routes: list[Route | NamedRoute] = Field(default_factory=list, max_length=128)


def _strokes(floor, changes):
    """Keep both the original paint index and any superseding correction's record index."""
    edits = [(i, c) for i, c in enumerate(changes) if c.z == floor.z]
    replaced = {c.index: (i, c.value) for i, c in edits if c.index is not None}
    for index, stroke in enumerate(floor.paint):
        correction, value = replaced.get(index, (None, stroke))
        if value:
            yield index, correction, value
    for i, change in edits:
        if change.index is None:
            yield None, i, change.value


def corrected(drawing, changes, equipment_changes=()):
    if not changes and not equipment_changes:
        return drawing
    result = drawing.model_copy(deep=True)
    floors = {f.z: f for f in result.floors}
    edits = {}
    for change in equipment_changes:
        floor = floors.get(change.z)
        key = change.z, change.index
        if not floor or change.index >= len(floor.equipment) or key in edits:
            raise SpatialError("vehicle", f"Unknown or repeated equipment index {key}.")
        edits[key] = change.value
    for f in result.floors:
        f.equipment = [value for i, spec in enumerate(f.equipment) if (value := edits.get((f.z, i), spec))]
    replacements = set()
    for change in changes:
        floor = floors.get(change.z)
        key = change.z, change.index
        if not floor or (change.index is not None and (key in replacements or change.index >= len(floor.paint))):
            raise SpatialError("geometry", f"Unknown or repeated paint index {key}.")
        if change.index is not None:
            replacements.add(key)
        elif not change.value:
            raise SpatialError("geometry", "Supply a stroke to append.")
    for f in result.floors:
        f.paint = [stroke for _, _, stroke in _strokes(f, changes)]
        if len(f.paint) > 576:
            raise SpatialError("geometry", "Combine strokes to stay within the drawing limit.")
    return result


def _covers(stroke, x, y):
    return any(a <= x <= r and b <= y <= d for a, b, r, d in
               (c * 2 if len(c) == 2 else c for c in stroke.cells))


def paint_repairs(drawing, rejected, blockers):
    """Locate the surviving furniture strokes in a rejected registration, including prior edits."""
    changes = [Correction.model_validate(c) for c in rejected.get("corrections", [])]
    floors = {f.z: f for f in drawing.floors}
    repairs = []
    for blocker in blockers:
        x, y, z = blocker["at"]
        for index, correction, stroke in reversed(list(_strokes(floors[z], changes))):
            if stroke.asset != blocker["asset"]:
                continue
            if _covers(stroke, x, y):
                repairs.append({"at": blocker["at"], "paint_index": index, "correction_index": correction,
                                "stroke": stroke.model_dump(exclude_none=True)})
                break
    return repairs


def _check_overlap(repo, point, old, new, was_opening, previous, current):
    before, after = repo.structural_families[old], repo.structural_families[new]
    erases_wall = before in WALL_FAMILIES and after not in WALL_FAMILIES
    seals_opening = (was_opening or before in {"doors", "windows", "gates"}) and after in {"walls", "perimeter"}
    if not (erases_wall or seals_opening):
        return
    # Registration replays the accepted paint, including intentional cuts.
    # Check newly overlapping cells regardless of which stroke moved.
    if all(source.original and _covers(source.original, *point[:2]) for source in (previous, current)):
        return
    raise SpatialError(
        "geometry", f"{current.name} would overwrite {old} from {previous.name} with {new} at {point}. "
        "Adjust the overlapping elements. Use opening for an intentional cut.",
        position=point, element=current.name, overwritten_element=previous.name,
    )


def layers(repo, floor, *, opening_indices=(), cuts=None, sources=None):
    sketch = Sketch(repo)
    sketch.asset("terrain", floor.base)
    terrain, furniture, owners = {}, {}, {}
    owned = set(floor.tiles)
    for index, stroke in enumerate(floor.paint):
        asset = stroke.asset
        layer = repo.tile_catalog.get(asset, {}).get("layer")
        if layer == "furniture":
            check_part(sketch, Part(asset=asset, at=(0, 0), native=stroke.native))
        else:
            sketch.asset("terrain", asset)
            if stroke.native:
                raise SpatialError("asset", f"Only furniture takes native placement at stroke {index}.")
        for shape in stroke.cells:
            x, y, right, bottom = shape * 2 if len(shape) == 2 else shape
            if not (0 <= x <= right < MAX_FLOOR_SIDE and 0 <= y <= bottom < MAX_FLOOR_SIDE):
                raise SpatialError("geometry", f"Check inclusive bounds {shape} in stroke {index}.")
            for j in range(y, bottom + 1):
                for i in range(x, right + 1):
                    if (i // OMT_SIZE, j // OMT_SIZE) not in owned:
                        raise SpatialError("geometry", f"Stroke {index} at {(i, j, floor.z)} outside owned tiles.",
                                           position=(i, j, floor.z))
                    if layer == "furniture":
                        furniture[i, j] = index
                    else:
                        if (stroke.share_walls and repo.structural_families[asset] == "walls"
                                and repo.structural_families.get(terrain.get((i, j))) == "walls"):
                            continue
                        if index in opening_indices:
                            support = terrain.get((i, j), floor.base)
                            if repo.structural_families[support] not in WALL_FAMILIES:
                                nearby = sorted((u, v) for u in range(i - 2, i + 3) for v in range(j - 2, j + 3)
                                                if repo.structural_families.get(terrain.get((u, v))) == "walls")
                                raise SpatialError("opening", f"Place {asset} on a wall. Found {support} at "
                                                   f"{(i, j, floor.z)}. Nearby wall cells: {nearby}. "
                                                   "Use paint to change a surface.", position=(i, j, floor.z))
                        elif sources is not None and (i, j) in owners:
                            previous = owners[i, j]
                            _check_overlap(repo, (i, j, floor.z), terrain[i, j], asset,
                                           previous in opening_indices, sources[previous], sources[index])
                        if sources is not None:
                            owners[i, j] = index
                        if cuts is not None:
                            if index in opening_indices:
                                cuts.add((i, j, floor.z))
                            else:
                                cuts.discard((i, j, floor.z))
                        terrain[i, j] = asset
    return terrain, furniture


def rectangles(cells):
    """Coalesce identical horizontal runs without filling gaps or changing paint order."""
    remaining = set(cells)
    for x, y in sorted(remaining, key=lambda p: p[::-1]):
        if (x, y) not in remaining:
            continue
        right = x + 1
        while (right, y) in remaining:
            right += 1
        bottom = y
        while all((u, bottom) in remaining for u in range(x, right)):
            for u in range(x, right):
                remaining.remove((u, bottom))
            bottom += 1
        yield x, y, right, bottom


def room_boundary(repo, asset):
    tile = repo.tile_catalog[asset]
    return (repo.structural_families.get(asset) in WALL_FAMILIES or doors(tile)
            or asset == "t_open_air" or "NO_FLOOR" in tile["flags"])


def _enclosed_cells(repo, sheet, terrain, start, name):
    """Trace across terrain changes and furniture, stopping at walls, windows and thresholds."""
    tiles = set(sheet.tiles)
    cells = set()
    pending = [start]
    while pending:
        x, y = pos = pending.pop()
        if pos in cells:
            continue
        if (x // OMT_SIZE, y // OMT_SIZE) not in tiles:
            raise SpatialError("geometry", f"{name} reaches the site edge. Close the boundary or specify explicit bounds.")
        asset = terrain.get(pos, sheet.base)
        if room_boundary(repo, asset):
            continue
        cells.add(pos)
        pending.extend((x + dx, y + dy) for dx, dy in DIRS)
    if not cells:
        raise SpatialError("geometry", f"Move the starting point for {name} inside the room.",
                           position=(*start, sheet.z), space=name)
    return cells


def finish_cells(repo, sheet, start, asset, *, sources=None, opening_indices=()):
    terrain, _ = layers(repo, sheet, sources=sources, opening_indices=opening_indices)

    def floor(pos):
        return repo.structural_families.get(terrain.get(pos, sheet.base)) == "floor"

    if repo.structural_families.get(asset) != "floor" or not floor(start):
        raise SpatialError("geometry", f"Use a floor finish and seed it on an existing floor at {(*start, sheet.z)}.")
    room = _enclosed_cells(repo, sheet, terrain, start, "Floor finish")
    spans = [(x, y, r - 1, b - 1) for x, y, r, b in rectangles(pos for pos in room if floor(pos))]
    if len(spans) > 128:
        raise SpatialError("geometry", "Divide this complex finish into explicit paint strokes.")
    return spans


def enclosed_space(repo, sheet, terrain, label):
    cells = _enclosed_cells(repo, sheet, terrain, label.approach, label.name)
    try:
        shape = study_geometry.outline(cells)
    except SpatialError as error:
        raise SpatialError("geometry", f"Divide {label.name} into explicit rectangles or polygons. {error}") from error
    return Space(**label.model_dump(), **shape)


def _bind_regions(labels, survey):
    bound = {}
    for z, floor in labels.items():
        for index, label in enumerate(floor.spaces):
            if not isinstance(label, RegionLabel):
                continue
            region = label.region
            if not survey or region not in survey.regions:
                reason = "unknown region"
            elif next(iter(survey.regions[region]))[2] != z:
                reason = "wrong floor"
            elif region in bound:
                reason = "duplicate region"
            elif region not in survey.registerable:
                reason = "not a registerable room"
            else:
                bound[region] = survey.regions[region]
                continue
            raise SpatialError("geometry", f"z={z} spaces:{index} {label.name} ({region}): {reason}. "
                               "Use a registerable ID on this floor or explicit geometry.", space=label.name)
    return bound


def _installations(repo, registration, labels):
    """Reserve the same occupied cells that Construction will install after paint."""
    names = {label.name for label in labels.spaces if isinstance(label, RegionLabel)}
    z = labels.z
    occupied = {}
    if z == 0:
        for row in registration.parking:
            occupied.update(dict.fromkeys((p for p, _ in row.cells()), "parking bay"))
    for spec in registration.equipment:
        if spec.space in names:
            occupied.update(dict.fromkeys(spec.footprint(repo, z) | {(*spec.at, z)}, spec.prototype))
    for spec in registration.nested:
        if spec.space in names:
            x, y = spec.at
            _, cells = spec.projection(repo.arrangements)
            for (dx, dy), (_, asset) in cells.items():
                if asset:
                    occupied[x + dx, y + dy, z] = asset
    return occupied


def _door_faces(z, openings):
    entrances = set()
    for opening in openings:
        dx, dy = NORMAL[opening.axis]
        for x, y, _ in opening.span(z)[0]:
            entrances.update(((x - dx, y - dy, z), (x + dx, y + dy, z)))
    return entrances


def _room_shapes(repo, sheet, terrain, labels, bound):
    """Check corrected footprints before diagnosing downstream framing and access errors."""
    shapes = {}
    for index, label in enumerate(labels.spaces):
        if not isinstance(label, RegionLabel):
            continue
        if not bound or label.region not in bound:
            raise SpatialError("geometry", f"Resolve {label.region} against the furnished survey before lowering.")
        cells = bound[label.region]
        start = min(cells, key=lambda p: p[::-1])
        try:
            traced = _enclosed_cells(repo, sheet, terrain, start[:2], label.name)
        except SpatialError:
            traced = set()
        if {(*p, sheet.z) for p in traced} != cells:
            raise SpatialError("geometry", f"z={sheet.z} spaces:{index} {label.name} ({label.region}) changed "
                               "after corrections. Patch this record with a manual approach label or explicit "
                               "rectangles or polygons.", space=label.name)
        shapes[label.region] = study_geometry.outline(traced)
    return shapes


def _approach(cells, faces, stairs, occupied, label, furniture):
    walk = cells - occupied.keys()
    if not walk:
        start = min(cells, key=lambda p: p[::-1])
        asset = occupied[start]
        raise SpatialError("access", f"{label.name} ({label.region}) has no clear approach. "
                           f"{asset} obstructs {start}.", space=label.name, position=start,
                           blockers=[{"at": start, "asset": asset}] if start[:2] in furniture else [])

    # Construction checks stairs first. Stay on their side of a furniture
    # barrier so the opening check can identify the blockers and repair options.
    pending = (stairs | faces) & walk
    candidates = set()
    best = (0, 0)
    while pending:
        component = reachable_points(next(iter(pending)), walk.__contains__, {})
        pending -= component
        score = len(component & stairs), len(component & faces)
        if score > best:
            candidates.clear()
            best = score
        if score == best:
            candidates.update(component)
    return min(candidates or walk, key=lambda p: (p in stairs, p in faces, p[1], p[0]))[:2]


def _structure(repo, sheet, terrain, labels):
    z = sheet.z
    surfaces = defaultdict(list)
    boundaries = []
    openings = list(labels.openings)
    explicit = {(x, y) for op in openings for x, y, _ in op.span(z)[0]}
    walls = {}
    for pos, asset in terrain.items():
        tile = repo.tile_catalog[asset]
        family = repo.structural_families.get(asset)
        if barrier(tile):
            if family in WALL_FAMILIES or doors(tile) or pos in explicit:
                walls[pos] = asset
        elif family == "doors" and (closed := tile.get("close")):
            # An open leaf still separates two named spaces. Its closed state provides
            # backing even for the middle of a multi-tile doorway. Leave bare gaps alone.
            if closed in repo.tile_catalog and barrier(repo.tile_catalog[closed]):
                walls[pos] = closed
    for pos, asset in terrain.items():
        tile = repo.tile_catalog[asset]
        door = doors(tile) and repo.structural_families.get(asset) != "windows"
        if pos in explicit:
            if not barrier(tile):
                raise SpatialError("opening", f"The gap at {(*pos, z)} is already open. Omit that opening from "
                                   "the registration. Explicit openings require a supporting wall.", position=(*pos, z))
        elif door and pos in walls:
            x, y = pos
            horizontal = (x - 1, y) in walls and (x + 1, y) in walls
            vertical = (x, y - 1) in walls and (x, y + 1) in walls
            if horizontal == vertical:
                raise SpatialError("opening", f"Frame door at {(*pos, z)} or declare an explicit opening over wall.",
                                   position=(*pos, z))
            openings.append(Opening.model_validate({"id": f"door {x} {y} z{z}", "terrain": asset,
                                                    "from": pos, "to": pos, "axis": "ns" if horizontal else "ew"}))
            # Keep the original structural backing for subsequent opening edits.
            asset = walls[pos]
            for neighbor in ((x - 1, y), (x + 1, y)) if horizontal else ((x, y - 1), (x, y + 1)):
                if not doors(repo.tile_catalog[terrain[neighbor]]):
                    asset = terrain[neighbor]
                    break
        elif pos not in walls:
            if asset != sheet.base:
                surfaces[asset].append(pos)
            continue
        boundaries.append({"terrain": asset, "from": pos, "to": pos})

    return surfaces, boundaries, openings


def lower(repo, sheet, labels, groups, *, sources=None, survey=None, bound=None, registration=None):
    terrain, furniture = layers(repo, sheet, sources=sources)
    z = sheet.z
    equipment = equipment_cells(repo, sheet, terrain, furniture)
    shapes = _room_shapes(repo, sheet, terrain, labels, bound)
    surfaces, boundaries, openings = _structure(repo, sheet, terrain, labels)
    if shapes:
        faces = _door_faces(z, openings)
        stairs = {p for stair in registration.stairs for p in (stair.lower, stair.upper)}
        occupied = _installations(repo, registration, labels)
        occupied.update({p: spec.prototype for p, spec in equipment.items()})
        for region in shapes:
            for point in bound[region]:
                pos = point[:2]
                asset = terrain.get(pos, sheet.base)
                tile = repo.tile_catalog[asset]
                if pos in furniture:
                    occupied[point] = sheet.paint[furniture[pos]].asset
                elif barrier(tile) or "DEEP_WATER" in tile["flags"]:
                    occupied[point] = asset
    owners = {}
    spaces = []
    for label in labels.spaces:
        if isinstance(label, RegionLabel):
            approach = _approach(bound[label.region], faces, stairs, occupied, label, furniture)
            space = Space(**label.model_dump(exclude={"region"}), approach=approach, **shapes[label.region])
        elif isinstance(label, RoomLabel):
            space = enclosed_space(repo, sheet, terrain, label)
        else:
            space = label
        if space.approach in sheet.reach_ins and space.approach in furniture:
            space = space.model_copy(update={"reach_in": True})
        spaces.append(space)
        for x, y, _ in points(space.outline(), z):
            if (x, y) in owners:
                raise SpatialError("geometry", f"{space.name} overlaps {owners[x, y]} at {(x, y, z)}. "
                                   "Specify a rect or polygon for each zone sharing an open room.",
                                   position=(x, y, z), space=space.name, other_space=owners[x, y])
            owners[x, y] = space.name
    for x, y in sheet.reach_ins:
        if (x, y) in furniture and (x, y) not in owners:
            name = f"Recess {x} {y} z{z}"
            spaces.append(Space(name=name, approach=(x, y), rect=(x, y, x + 1, y + 1), reach_in=True))
            owners[x, y] = name
    if equipment:
        names = {space.name for space in spaces}
        for existing in registration.equipment:
            if existing.space in names:
                overlap = equipment.keys() & (existing.footprint(repo, z) | {(*existing.at, z)})
                if overlap:
                    raise SpatialError("vehicle", "Do not resubmit or overlap accepted equipment.",
                                       position=min(overlap))
    for spec in sheet.equipment:
        owner = owners.get(spec.at)
        if not owner or any(owners.get(p[:2]) != owner for p in spec.footprint(repo, z)):
            raise SpatialError("region", f"Include all of {spec.prototype} at {(*spec.at, z)} in one named space.",
                               position=(*spec.at, z))
        registration.equipment.append(Equipment(space=owner, **spec.model_dump()))
    by_stroke = defaultdict(list)
    for pos, index in furniture.items():
        if pos not in owners:
            region = survey.owner.get((*pos, z)) if survey else None
            location = f" in surveyed region {region}" if region else ""
            raise SpatialError("region", f"Include {sheet.paint[index].asset} at {(*pos, z)}{location} "
                               "in a named space.", position=(*pos, z))
        by_stroke[index, owners[pos]].append(pos)
    for (index, space), cells in by_stroke.items():
        stroke = sheet.paint[index]
        for x, y, right, bottom in rectangles(cells):
            groups.append(dict(name=f"{stroke.asset[:48]} {x} {y} z{z}", space=space, anchors=[(x, y)],
                               parts=[Part(asset=stroke.asset, native=stroke.native,
                                           rect=(0, 0, right - x - 1, bottom - y - 1))]))

    areas = [dict(terrain=asset, rect=rect) for asset, cells in surfaces.items() for rect in rectangles(cells)]
    return Level(z=z, tiles=sheet.tiles, base=sheet.base, areas=areas, boundaries=boundaries,
                 openings=openings, spaces=spaces, reserves=labels.reserves)


def plan(repo, drawing, registration, *, survey=None):
    labels = {f.z: f for f in registration.floors}
    if len(labels) != len(registration.floors) or labels.keys() != {s.z for s in drawing.floors}:
        raise SpatialError("geometry", "Annotate each drawn floor once.")
    groups = []
    try:
        floors = []
        bound = _bind_regions(labels, survey)
        revised = corrected(drawing, registration.corrections, registration.equipment_corrections)
        registration = registration.model_copy(update={"equipment": list(registration.equipment)})
        for original, sheet in zip(drawing.floors, revised.floors, strict=True):
            sources = None
            if any(change.z == sheet.z for change in registration.corrections):
                sources = [
                    PaintSource(f"paint {index}" if change is None else f"correction {change}",
                                original.paint[index] if index is not None else None)
                    for index, change, _ in _strokes(original, registration.corrections)
                ]
            floors.append(lower(repo, sheet, labels[sheet.z], groups, sources=sources, survey=survey,
                                bound=bound, registration=registration))
        return Plan(title=drawing.title, floors=floors, arrangements=groups,
                    **registration.model_dump(exclude={"floors", "corrections", "equipment_corrections"}, by_alias=True))
    except ValidationError as error:
        raise SpatialError("geometry", str(error)[:600]) from error


def validate(repo, drawing, siting):
    floors = {sheet.z: sheet for sheet in drawing.floors}
    if len(floors) != len(drawing.floors) or 0 not in floors:
        raise SpatialError("geometry", "Draw ground level z=0 and use each elevation once.")
    if set(floors[0].tiles) != {p.omt for p in siting.parcels}:
        raise SpatialError("site", "Match ground tiles to the owned parcels.")
    for floor in drawing.floors:
        if len(set(floor.tiles)) != len(floor.tiles) or any(
            not 0 <= n * OMT_SIZE < MAX_FLOOR_SIDE for tile in floor.tiles for n in tile
        ):
            raise SpatialError("geometry", f"Invalid or duplicate OMTs on floor {floor.z}.")
        equipment_cells(repo, floor, *layers(repo, floor))
