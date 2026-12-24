"""Fit a functional program into static, role-annotated site geometry."""

from itertools import product

from . import planner
from .design import Architecture, Floor, Sketch, SpatialError, Tile, points
from .locations import location, locations, site_roles
from .repository import mapgen_reuse

MAX_ASSIGNMENTS = 64
SYMBOL_DECOR = {"items", "item", "toilets"}
COORDINATE_DECOR = {"place_items", "place_item", "place_loot", "place_monster", "place_monsters"}
TERRAIN_NEUTRAL_WARNINGS = {
    "Representative or unsupported furniture mapping", "Symbol carries placements or unsupported behavior",
    "Representative weighted terrain placeholder", "Representative weighted furniture placeholder",
}


def _decor_only(cell):
    return (all(placement["kind"] in SYMBOL_DECOR | COORDINATE_DECOR for placement in cell["placements"])
            and all(warning in TERRAIN_NEUTRAL_WARNINGS for warning in cell["warnings"]))


def source_shell(repo, ident, levels, cancelled):
    roles = site_roles(repo, ident)
    shape = {}
    floors = []
    for z in levels:
        resolved = location(repo, ident, z)
        segments = resolved["segments"]
        if resolved["warnings"] or not segments:
            raise SpatialError("shell", f"{ident} has unresolved source sections on floor {z}.")
        cells = {}
        for segment in segments:
            if cancelled():
                raise InterruptedError("Generation cancelled.")
            doc = repo.document(segment["key"])
            raw = repo.raw_map(segment["key"])["object"]
            if raw.keys() - {"rows", "palettes", "terrain", "furniture", "fill_ter", "//",
                             *SYMBOL_DECOR, *COORDINATE_DECOR}:
                raise SpatialError("shell", f"{ident} has generated operations in its shell.")
            for y, row in enumerate(doc["cells"]):
                for x, cell in enumerate(row):
                    tile = cell["terrain"]
                    if not tile or not _decor_only(cell):
                        raise SpatialError("shell", f"{ident} has unresolved or dynamic shell terrain "
                                           f"at {(segment['x'] + x, segment['y'] + y, z)}.")
                    cells[segment["x"] + x, segment["y"] + y, z] = Tile(terrain=tile)
        width, height = max(p[0] for p in cells) + 1, max(p[1] for p in cells) + 1
        if (width % 24 or height % 24 or not (0 < width <= 120 and 0 < height <= 120)
                or len(cells) != width * height or any(x < 0 or y < 0 for x, y, _ in cells)):
            raise SpatialError("shell", f"{ident} does not have a supported rectangular footprint on floor {z}.")
        floors.append(Floor(z=z, columns=width // 24, rows=height // 24, base=cells[0, 0, z].terrain,
                            shell=[[cells[x, y, z].terrain for x in range(width)] for y in range(height)]))
        shape.update(cells)
    return shape, floors, {role: points & shape.keys() for role, points in roles.items()}


def _plate_outline(cells):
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


def _holds_room(cells, width, depth):
    x1, y1, x2, y2 = planner._bounds(cells)
    z = min(cells)[2]
    return any(
        all((x + dx, y + dy, z) in cells for dy in range(h) for dx in range(w))
        for w, h in {(width, depth), (depth, width)}
        for x in range(x1, x2 - w + 2)
        for y in range(y1, y2 - h + 2)
    )


def fit_shell(repo, ident, program, cancelled, *, fixture_rooms=()):
    site = next((site for site in locations(repo, ident) if site["id"] == ident), None)
    if (not site or len(site["floors"]) > 5 or any(not -4 <= z <= 4 for z in site["floors"])
            or not {room.z for room in program.rooms} <= set(site["floors"])):
        raise SpatialError("shell", f"{ident} does not have the requested floors in a supported shell.")
    levels = site["floors"]
    shape, floors, roles = source_shell(repo, ident, levels, cancelled)
    survey = Sketch(repo, shape, allowed=set(shape))
    survey.site_roles = roles
    entries = sorted(set().union(*(roles.get(role, set()) for role in mapgen_reuse.APPROACH_ROLES)))
    planner.restrict_travel(survey)
    if not entries or any(p not in survey.route_domain for p in entries):
        raise SpatialError("shell", f"{ident} has no supported staffed or public approaches.")
    if any(room.loading for room in program.rooms):
        raise SpatialError("shell", f"{ident} has no verified freight approaches.")
    stairs = []
    for point, tile in shape.items():
        flags = repo.tile_catalog[tile.terrain].get("flags", ())
        if "GOES_UP" in flags:
            upper = (*point[:2], point[2] + 1)
            if upper not in shape or "GOES_DOWN" not in repo.tile_catalog[shape[upper].terrain].get("flags", ()):
                raise SpatialError("shell", f"{ident} has an unpaired stair at {point}.")
            stairs.append((point, upper))
        if "GOES_DOWN" in flags:
            lower = (*point[:2], point[2] - 1)
            if lower not in shape or "GOES_UP" not in repo.tile_catalog[shape[lower].terrain].get("flags", ()):
                raise SpatialError("shell", f"{ident} has an unpaired stair at {point}.")
    if len(stairs) > 12:
        raise SpatialError("shell", f"{ident} exceeds the supported number of stair connections.")
    zones, access = planner._shell_zones(survey)
    plates = {z: [] for z in levels}
    for cells in {id(cells): cells for cells in zones.values()}.values():
        if outline := _plate_outline(cells):
            anchor = min(cells)
            plates[anchor[2]].append((cells, anchor, outline))
    candidates = {}
    for room in program.rooms:
        choices = []
        for cells, anchor, outline in plates[room.z]:
            if not _holds_room(cells, room.width, room.depth):
                continue
            try:
                region, _, reserves = planner._imported_region(survey, room.name, room.purpose, anchor, cells, cells, access)
            except SpatialError:
                continue
            region = region.model_copy(update={"outline": outline})
            doors = planner._portal_cells(survey, cells)
            marked = bool(roles.get(room.activity, set()) & cells)
            if doors or marked:
                choices.append((not marked, len(cells), anchor, region, reserves, doors))
        if not choices:
            raise SpatialError("shell", f"{ident} has no usable area for {room.name}.")
        candidates[room.name] = sorted(choices, key=lambda item: item[:3])
    last_failure = None
    incomplete_fit = None
    for i, selection in enumerate(product(*(candidates[room.name] for room in program.rooms))):
        if cancelled():
            raise InterruptedError("Generation cancelled.")
        if i >= MAX_ASSIGNMENTS:
            raise SpatialError("shell_search_limit", f"Room assignment search incomplete for {ident}.")
        if len({choice[2] for choice in selection}) != len(selection):
            continue
        selected = dict(zip((room.name for room in program.rooms), selection))
        if any(bool(selected[link.source][5] & selected[link.destination][5]) != (link.relation == "direct")
               for link in program.links if link.relation in {"direct", "separate"}):
            continue
        reserves = set().union(*(choice[4] for choice in selection))
        if len(reserves) > 240:
            continue
        arch = Architecture(
            floors=floors, regions=[choice[3] for choice in selection], surfaces=[], stairs=stairs,
            entries=entries, reserves=sorted(reserves), road=None, site_roles={key: sorted(value) for key, value in roles.items()},
        )
        sketch = Sketch(repo)
        try:
            sketch.architecture(arch)
            planner.restrict_travel(sketch)
            sketch.check_routes(arch)
            return arch, planner.furnish(repo, sketch, arch, program.rooms, cancelled, fixture_rooms=fixture_rooms)
        except SpatialError as error:
            if error.issue["code"] in {"no_layout", "reference_only"}:
                raise
            if error.issue["code"] not in {"access", "arrangement", "host", *planner.INCOMPLETE_FIT,
                                           *planner.LAYOUT_BLOCKERS}:
                raise
            if error.issue["code"] in planner.INCOMPLETE_FIT and incomplete_fit is None:
                incomplete_fit = error
            last_failure = error
    if incomplete_fit:
        raise incomplete_fit
    if last_failure and last_failure.issue["code"] in planner.LAYOUT_BLOCKERS:
        raise last_failure
    raise SpatialError("shell", f"{ident} cannot fit the required rooms and approaches.")


def plan(repo, program, references, cancelled, *, fixture_rooms=()):
    program, _ = planner.validate_program(program)
    sites = repo.definitions["overmap_special"]
    eligible = [ident for ident in dict.fromkeys((*references, *sorted(sites)))
                if any(anchor.get("role") in mapgen_reuse.APPROACH_ROLES
                       for anchor in sites[ident].get("site_anchors", []))]
    rejected = []
    for ident in eligible:
        try:
            arch, placements = fit_shell(repo, ident, program, cancelled, fixture_rooms=fixture_rooms)
        except SpatialError as error:
            if error.issue["code"] not in {"shell", "no_fit"}:
                raise
            rejected.append(error.issue["message"])
        else:
            return arch, placements, ident, rejected
    arch, placements = planner.plan(repo, program, cancelled, fixture_rooms=fixture_rooms)
    return arch, placements, None, rejected
