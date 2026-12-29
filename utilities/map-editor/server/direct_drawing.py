"""Lower the designer's painted cells and annotations to ordinary Construction records."""

from collections import defaultdict

from pydantic import Field, StrictInt, ValidationError

from . import arrangements, study_geometry
from .construction import Access, GutterRun, Level, NamedRoute, Opening, Plan, Route, Space, Stair, barrier, doors
from .design import DIRS, MAX_FLOOR_SIDE, OMT_SIZE, Model, Name, Position, Sketch, SpatialError, points
from .furnishing import Native, Part, check_part
from .parking import Equipment, ParkingRow

WALL_FAMILIES = {"walls", "windows", "doors", "gates", "perimeter"}


class Paint(Model):
    asset: Name
    cells: list[Position | tuple[StrictInt, StrictInt, StrictInt, StrictInt]] = Field(min_length=1, max_length=128)
    native: Native | None = None


class Sheet(Model):
    z: StrictInt = Field(ge=-4, le=4)
    tiles: list[Position] = Field(min_length=1, max_length=25)
    base: Name
    paint: list[Paint] = Field(max_length=576)


class Drawing(Model):
    title: Name
    floors: list[Sheet] = Field(min_length=1, max_length=5)


class Correction(Model):
    z: int = 0
    index: int | None = Field(default=None, ge=0)
    value: Paint | None = None


class RoomLabel(Model):
    """A semantic label inside a room whose perimeter is already drawn."""
    name: Name
    approach: Position
    activities: list[Name] = Field(default_factory=list)
    supports: list[Name] = Field(default_factory=list)


class Labels(Model):
    z: int = 0
    spaces: list[RoomLabel | Space] = Field(max_length=36)
    openings: list[Opening] = Field(default_factory=list, max_length=576)
    reserves: list[Position] = Field(default_factory=list, max_length=576)


class Registration(Model):
    floors: list[Labels] = Field(min_length=1, max_length=5)
    access: list[Access] = Field(min_length=1, max_length=96)
    corrections: list[Correction] = Field(default_factory=list, max_length=96)
    stairs: list[Stair] = Field(default_factory=list, max_length=12)
    gutters: list[GutterRun] = Field(default_factory=list, max_length=32)
    parking: list[ParkingRow] = Field(default_factory=list, max_length=24)
    equipment: list[Equipment] = Field(default_factory=list, max_length=96)
    nested: list[arrangements.NativeLayout] = Field(default_factory=list, max_length=96)
    routes: list[Route | NamedRoute] = Field(default_factory=list, max_length=128)


def corrected(drawing, changes):
    if not changes:
        return drawing
    result = drawing.model_copy(deep=True)
    floors = {f.z: f for f in result.floors}
    replacements = {}
    for change in changes:
        floor = floors.get(change.z)
        key = change.z, change.index
        if not floor or (change.index is not None and (key in replacements or change.index >= len(floor.paint))):
            raise SpatialError("geometry", f"Unknown or repeated paint index {key}.")
        if change.index is not None:
            replacements[key] = change.value
        elif not change.value:
            raise SpatialError("geometry", "Supply a stroke to append.")
    for f in result.floors:
        strokes = [replacements.get((f.z, i), stroke) for i, stroke in enumerate(f.paint)]
        strokes.extend(c.value for c in changes if c.z == f.z and c.index is None)
        f.paint = [stroke for stroke in strokes if stroke is not None]
        if len(f.paint) > 576:
            raise SpatialError("geometry", "Combine strokes to stay within the drawing limit.")
    return result


def layers(repo, floor, *, opening_indices=()):
    sketch = Sketch(repo)
    sketch.asset("terrain", floor.base)
    terrain, furniture = {}, {}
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
                        raise SpatialError("geometry", f"Stroke {index} at {(i, j, floor.z)} outside owned tiles.")
                    if layer == "furniture":
                        furniture[i, j] = index
                    else:
                        if index in opening_indices:
                            support = terrain.get((i, j), floor.base)
                            if repo.structural_families[support] not in WALL_FAMILIES:
                                raise SpatialError("opening", f"Place {asset} on a wall at {(i, j, floor.z)} "
                                                   "or use paint to change a surface.")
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


def enclosed_space(repo, sheet, terrain, label):
    """Trace across terrain changes and furniture, stopping at walls, windows and thresholds."""
    tiles = set(sheet.tiles)
    cells = set()
    pending = [label.approach]
    while pending:
        x, y = pos = pending.pop()
        if pos in cells:
            continue
        if (x // OMT_SIZE, y // OMT_SIZE) not in tiles:
            raise SpatialError("geometry", f"{label.name} reaches the site edge. Specify a rect or polygon.")
        asset = terrain.get(pos, sheet.base)
        tile = repo.tile_catalog[asset]
        if (repo.structural_families.get(asset) in WALL_FAMILIES or doors(tile)
                or asset == "t_open_air" or "NO_FLOOR" in tile["flags"]):
            continue
        cells.add(pos)
        pending.extend((x + dx, y + dy) for dx, dy in DIRS)
    if not cells:
        raise SpatialError("geometry", f"Move the approach for {label.name} inside the room.")
    try:
        shape = study_geometry.outline(cells)
    except SpatialError as error:
        raise SpatialError("geometry", f"Divide {label.name} into explicit rectangles or polygons. {error}") from error
    return Space(**label.model_dump(), **shape)


def lower(repo, sheet, labels, groups):
    terrain, furniture = layers(repo, sheet)
    z = sheet.z
    owners = {}
    spaces = []
    for label in labels.spaces:
        space = enclosed_space(repo, sheet, terrain, label) if isinstance(label, RoomLabel) else label
        spaces.append(space)
        for x, y, _ in points(space.outline(), z):
            if (x, y) in owners:
                raise SpatialError("geometry", f"{space.name} overlaps {owners[x, y]} at {(x, y, z)}. "
                                   "Specify a rect or polygon for each zone sharing an open room.")
            owners[x, y] = space.name
    by_stroke = defaultdict(list)
    for pos, index in furniture.items():
        if pos not in owners:
            raise SpatialError("region", f"Include {sheet.paint[index].asset} at {(*pos, z)} in a named space.")
        by_stroke[index, owners[pos]].append(pos)
    for (index, space), cells in by_stroke.items():
        stroke = sheet.paint[index]
        for x, y, right, bottom in rectangles(cells):
            groups.append(dict(name=f"{stroke.asset[:48]} {x} {y} z{z}", space=space, anchors=[(x, y)],
                               parts=[Part(asset=stroke.asset, native=stroke.native,
                                           rect=(0, 0, right - x - 1, bottom - y - 1))]))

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
        door = doors(tile) and "WINDOW" not in tile.get("flags", ())
        if pos in explicit:
            if not barrier(tile):
                raise SpatialError("opening", f"The gap at {(*pos, z)} is already open. Omit that opening from "
                                   "the registration. Explicit openings require a supporting wall.")
        elif door and pos in walls:
            x, y = pos
            horizontal = (x - 1, y) in walls and (x + 1, y) in walls
            vertical = (x, y - 1) in walls and (x, y + 1) in walls
            if horizontal == vertical:
                raise SpatialError("opening", f"Frame door at {(*pos, z)} or declare an explicit opening over wall.")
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
    areas = [dict(terrain=asset, rect=rect) for asset, cells in surfaces.items() for rect in rectangles(cells)]
    return Level(z=z, tiles=sheet.tiles, base=sheet.base, areas=areas, boundaries=boundaries,
                 openings=openings, spaces=spaces, reserves=labels.reserves)


def plan(repo, drawing, registration):
    labels = {f.z: f for f in registration.floors}
    if len(labels) != len(registration.floors) or labels.keys() != {s.z for s in drawing.floors}:
        raise SpatialError("geometry", "Annotate each drawn floor once.")
    groups = []
    try:
        floors = [lower(repo, sheet, labels[sheet.z], groups)
                  for sheet in corrected(drawing, registration.corrections).floors]
        return Plan(title=drawing.title, floors=floors, arrangements=groups,
                    **registration.model_dump(exclude={"floors", "corrections"}, by_alias=True))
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
        layers(repo, floor)
