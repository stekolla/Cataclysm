"""Compile a location draft and validate it without changing game data."""

import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from collections import defaultdict
from itertools import islice
from pathlib import Path
from string import ascii_letters, digits, punctuation
from typing import Annotated

from pydantic import Field

from .design import DIRS, OMT_SIZE, Model, Name, SpatialError, Tile, reachable_points, rotate
from .locations import location, locations, map_locations
from .repository import ConflictError, mapgen_reuse

DIRECTIONS = dict(zip(("north", "east", "south", "west"), DIRS))
MAP_SYMBOLS = ascii_letters + digits + punctuation
ContentID = Annotated[str, Field(pattern=r"^[a-z][a-z0-9_]{2,43}$")]


class Target(Model):
    id: Name
    z: int
    bounds: tuple[int, int, int, int]
    preserve_architecture: bool = True
    whole_floor: bool = False


class Source(Model):
    key: str
    x: int
    y: int
    z: int
    revision: str


def target_from_map(repo, key, bounds):
    doc = repo.document(key)
    x1, y1, x2, y2 = bounds
    if not (0 <= x1 <= x2 < doc["width"] and 0 <= y1 <= y2 < doc["height"]):
        raise ValueError("Select an area within the open map.")
    matches = list(islice(map_locations(repo, doc), 2))
    if not matches:
        raise ValueError("This map is not part of a supported fixed location. Open a location to design an area in it.")
    if len(matches) != 1:
        raise ValueError("This map belongs to multiple location placements. Open the specific location and select the area there.")
    ident, z, segment = matches[0]
    x, y = segment["x"], segment["y"]
    return Target(id=ident, z=z, bounds=(x + x1, y + y1, x + x2, y + y2))


def source_maps(repo, target):
    found = next((entry for entry in locations(repo, target.id) if entry["id"] == target.id), None)
    if not found or target.z not in found["floors"]:
        raise ValueError("Select a floor in a supported fixed overmap special.")
    result = []
    for z in found["floors"]:
        for segment in location(repo, target.id, z)["segments"]:
            doc = repo.document(segment["key"])
            result.append(Source(key=doc["key"], x=segment["x"], y=segment["y"], z=z, revision=doc["revision"]))
    if len({source.key for source in result}) != len(result):
        raise ValueError("This location repeats mapgen definitions; editing one copy would change another.")
    return result


def survey_floor(repo, target, sources):
    segments = [(source, repo.document(source.key)) for source in sources if source.z == target.z]
    if not segments:
        raise SpatialError("scope", "The selected floor has no supported source segments.")
    bounds = (min(source.x for source, _ in segments), min(source.y for source, _ in segments),
              max(source.x + doc["width"] - 1 for source, doc in segments),
              max(source.y + doc["height"] - 1 for source, doc in segments))
    return target.model_copy(update={"bounds": bounds, "whole_floor": True})


def read_source(repo, target, sources):
    x1, y1, x2, y2 = target.bounds
    if x1 > x2 or y1 > y2 or (x2 - x1 + 1) * (y2 - y1 + 1) > 14_400:
        raise ValueError("Select an ordered redevelopment rectangle of at most 14,400 cells.")
    base, protected, owners = {}, set(), {}
    for source in sources:
        doc = repo.document(source.key)
        if doc["revision"] != source.revision:
            raise ConflictError("The redevelopment source changed. Start a fresh draft against the current source.")
        for y, row in enumerate(doc["cells"]):
            for x, cell in enumerate(row):
                point = source.x + x, source.y + y, source.z
                if not cell["terrain"]:
                    protected.add(point)
                    continue
                base[point] = Tile(terrain=cell["terrain"], furniture=cell["furniture"])
                owners[point] = source, x, y
                if cell.get("locked") or cell["placements"]:
                    protected.add(point)
    allowed = {(x, y, target.z) for y in range(y1, y2 + 1) for x in range(x1, x2 + 1)}
    if target.whole_floor:
        allowed.intersection_update(base)
    elif not allowed <= base.keys() | protected:
        raise ValueError("The redevelopment rectangle includes unresolved or undeclared source cells.")
    if not allowed & (base.keys() - protected):
        raise ValueError("The redevelopment rectangle has no editable cells.")
    return base, protected, owners, allowed


def entity_properties(entity, x, y):
    data = {"x": x, "y": y, entity.kind: entity.asset}
    if entity.guaranteed:
        data["guaranteed"] = True
    if entity.kind == "field":
        return "place_fields", data
    if entity.kind == "vehicle":
        return "place_vehicles", {**data, "rotation": entity.rotation, "chance": entity.chance}
    return f"place_{entity.kind}", {**data, "chance": entity.chance}


def composition_objects(draft):
    return [obj for arrangement in draft.compositions for obj in arrangement.placed]


def native_objects(draft):
    for obj in composition_objects(draft):
        if obj.kind == "nested":
            x, y, z = obj.at
            yield (x, y, z), "place_nested", {"x": x, "y": y, "chunks": [obj.asset], "rotation": obj.rotation}
    for entity in (*draft.storytelling, *draft.gameplay):
        x, y, _ = entity.at
        kind, data = entity_properties(entity, x, y)
        yield entity.at, kind, data


def new_definition(repo, content_id, title, arch, sketch, nested_cells, objects, access_openings, native_furniture,
                   population_context=None, settlement_role=None, site_placement=None):
    floor_maps, terrain_ids, special_tiles = [], {}, []
    # Nested effects are for previews and checks; native mapgen still applies the original nest.
    if nested_cells:
        original = type(sketch)(repo)
        original.architecture(arch)
    native_furniture = list(native_furniture)
    native_cells = {p for p, _, _ in native_furniture}
    placements = defaultdict(list)
    # Native sealed items are symbol mappings, unlike the coordinate-based fixture operations.
    seeds = {}
    for index, ((x, y, z), kind, placement) in enumerate((*objects, *native_furniture)):
        if kind == "sealed_item":
            seeds[x, y, z] = placement["seed"]
        else:
            placements[x // OMT_SIZE, y // OMT_SIZE, z].append((index, kind, placement))
    for floor in sorted(arch.floors, key=lambda f: f.z):
        z = floor.z
        omts = sorted(floor.occupied_tiles(), key=lambda p: p[::-1])
        pairs = {}
        for x, y in omts:
            level = f"b{-z}" if z < 0 else f"z{z}"
            ident = f"{content_id}_{level}_{x}_{y}"
            if ident in repo.definitions["overmap_terrain"] or ident in repo.maps_by_id:
                raise ConflictError(f"Generated terrain or mapgen ID already exists: {ident}.")
            terrain_ids[x, y, z] = ident
            special_tiles.append({"point": [x, y, z], "overmap": ident + "_north"})
            for sy in range(y * OMT_SIZE, (y + 1) * OMT_SIZE):
                for sx in range(x * OMT_SIZE, (x + 1) * OMT_SIZE):
                    point = sx, sy, z
                    tile = original.cells[point] if point in nested_cells else sketch.cells[point]
                    seed = seeds.pop(point, None)
                    pairs[sx, sy] = tile.terrain, tile.furniture if seed or point not in native_cells else None, seed

        # A mapgen definition shares one symbol table across all its OMTs.
        if len(omts) == floor.rows * floor.columns and len(set(pairs.values())) <= len(MAP_SYMBOLS):
            left, top = omts[0]
            groups = [(left, top, floor.columns, floor.rows)]
        else:
            groups = [(x, y, 1, 1) for x, y in omts]
        for left, top, width, height in groups:
            grid = [[terrain_ids[x, y, z] for x in range(left, left + width)] for y in range(top, top + height)]
            symbols = {}
            terrain, furniture, sealed, rows = {}, {}, {}, []
            available = iter(MAP_SYMBOLS)
            ox, oy = left * OMT_SIZE, top * OMT_SIZE
            for y in range(oy, oy + height * OMT_SIZE):
                row = []
                for x in range(ox, ox + width * OMT_SIZE):
                    pair = pairs[x, y]
                    if pair not in symbols:
                        symbol = next(available, None)
                        if symbol is None:
                            raise SpatialError("compile", f"Overmap tile {(left, top, z)} exceeds {len(MAP_SYMBOLS)} map symbols.")
                        symbols[pair] = symbol
                        terrain[symbol], furnishing, seed = pair
                        if seed:
                            sealed[symbol] = {"furniture": furnishing, "item": {"item": seed}}
                        elif furnishing:
                            furniture[symbol] = furnishing
                    row.append(symbols[pair])
                rows.append("".join(row))
            obj = {"rows": rows, "terrain": terrain, "furniture": furniture}
            if sealed:
                obj["sealed_item"] = sealed
            operations = [op for y in range(top, top + height) for x in range(left, left + width)
                          for op in placements.pop((x, y, z), ())]
            for _, kind, placement in sorted(operations):
                local = placement.copy()
                for axis, offset in (("x", ox), ("y", oy)):
                    value = local[axis]
                    local[axis] = [n - offset for n in value] if isinstance(value, list) else value - offset
                obj.setdefault(kind, []).append(local)
            floor_maps.append({"type": "mapgen", "method": "json", "om_terrain": grid, "object": obj})

    if seeds:
        raise SpatialError("compile", f"Plant outside its floor at {min(seeds)}.")
    if placements:
        raise SpatialError("compile", f"Native placement is outside its floor at overmap tile {min(placements)}.")
    overmap = {
        "type": "overmap_terrain", "copy-from": "generic_city_building",
        "name": title, "sym": "R", "color": "light_gray",
    }
    if settlement_role is not None:
        overmap["land_use"] = settlement_role
    if population_context is not None and population_context != settlement_role:
        overmap["population_context"] = population_context
    frontage = access_openings or {}
    lakes = {point: location for point, location in site_placement["parcels"].items()
             if location in {"lake_surface", "lake_shore"}} if site_placement else {}
    ordinary = [ident for point, ident in terrain_ids.items() if point not in frontage and point not in lakes]
    overmaps = [{**overmap, "id": ordinary}] if ordinary else []
    for point in sorted(frontage.keys() | lakes.keys()):
        definition = {**overmap, "id": [terrain_ids[point]]}
        if point in lakes:
            flag = "LAKE" if lakes[point] == "lake_surface" else "LAKE_SHORE"
            definition.update({"copy-from": "generic_recreation_water",
                               "flags": [flag, "SONAR_DETECTABLE", "SOUND_ABSORPTION_OPEN"]})
        if point in frontage:
            definition["access_openings"] = frontage[point]
        overmaps.append(definition)
    special = {
        "type": "overmap_special", "id": content_id, "overmaps": special_tiles,
        "locations": ["land"], "occurrences": [1, 2], "city_distance": [0, 12], "flags": ["CLASSIC"],
    }
    if site_placement:
        for member in special_tiles:
            if location := site_placement["parcels"].get(tuple(member["point"])):
                member["locations"] = [location]
        if site_placement["connections"]:
            special["connections"] = site_placement["connections"]
        if site_placement["lake"]:
            special["flags"].append("LAKE")
            del special["city_distance"]
    if arch.site_roles:
        special["site_anchors"] = []
        for role, positions in sorted(arch.site_roles.items()):
            for i, (x, y, z) in enumerate(positions, start=1):
                tx, sx = divmod(x, 24)
                ty, sy = divmod(y, 24)
                special["site_anchors"].append({"id": f"{role}_{i}", "role": role, "omt": [tx, ty, z],
                                                "square": [sx, sy]})
    if arch.road:
        ground = next((floor for floor in arch.floors if floor.z == 0), None)
        x, y = arch.road.tile
        dx, dy = DIRECTIONS[arch.road.direction]
        if (ground is None or not (0 <= x < ground.columns and 0 <= y < ground.rows)
                or (0 <= x + dx < ground.columns and 0 <= y + dy < ground.rows)):
            raise SpatialError("road", "The road must connect a ground-floor boundary overmap tile to its outside edge.")
        along = [(x * 24 + (23 if dx > 0 else 0), y * 24 + i, 0) if dx
                 else (x * 24 + i, y * 24 + (23 if dy > 0 else 0), 0) for i in range(24)]
        if not any(point in arch.entries and sketch.passable(point) for point in along):
            raise SpatialError("road", "Declare an exterior approach on the ground-floor edge facing the road.")
        special["connections"] = [{"point": [x + dx, y + dy, 0], "connection": "local_road", "from": [x, y, 0]}]
    return [*overmaps, special, *floor_maps]


def compile_new_draft(repo, content_id, title, arch, sketch, *, nested_cells=(), objects=(), access_openings=None,
                      native_furniture=(), population_context=None, settlement_role=None, placement=None):
    path = repo._path(f"data/json/mapgen/generated_{content_id}.json")
    if path.exists() or content_id in repo.definitions["overmap_special"]:
        raise ConflictError(f"Location ID already exists: {content_id}.")
    raw = new_definition(repo, content_id, title, arch, sketch, nested_cells, objects, access_openings, native_furniture,
                         population_context, settlement_role, placement)
    return {path: (None, (json.dumps(raw, ensure_ascii=False, indent=2) + "\n").encode())}


def compile_draft(repo, draft, sketch, owners):
    if draft.target is None:
        if not draft.architecture or not draft.concept:
            raise ValueError("Architecture and concept are not ready to compile.")
        nested_cells = {p for obj in composition_objects(draft) if obj.kind == "nested" for p, _ in obj.effect}
        return compile_new_draft(repo, draft.content_id, draft.concept.title, draft.architecture, sketch,
                                 nested_cells=nested_cells, objects=native_objects(draft))

    batches = {}

    def operation(point):
        source, x, y = owners[point]
        batch = batches.setdefault(source.key, {"key": source.key, "revision": source.revision,
                                                "changes": [], "placement_changes": []})
        return batch, x, y

    before_nests = type(sketch)(repo, sketch.base, sketch.protected - set(draft.protected_manual), sketch.allowed,
                               preserve_base=draft.target.preserve_architecture)
    before_nests.architecture(draft.architecture)
    nested_cells = {p for obj in composition_objects(draft) if obj.kind == "nested" for p, _ in obj.effect}
    for point in sorted(sketch.allowed):
        if point not in sketch.cells:
            continue
        tile = before_nests.cells[point] if point in nested_cells else sketch.cells[point]
        if tile == sketch.base[point]:
            continue
        batch, x, y = operation(point)
        batch["changes"].append({"x": x, "y": y, **tile.model_dump()})
    for point, kind, data in native_objects(draft):
        if point not in sketch.allowed or point in sketch.protected:
            raise SpatialError("scope", f"Native placement at {point} is outside the writable floor plate.")
        batch, x, y = operation(point)
        batch["placement_changes"].append({"kind": kind, "data": {**data, "x": x, "y": y}})
    if not batches:
        raise SpatialError("compile", "The redevelopment has no changes to save.")
    outputs, _ = repo._plan(list(batches.values()))
    return outputs


def fingerprint(root):
    sha = hashlib.sha256()
    for path in sorted((root / "data").rglob("*")):
        if path.is_file():
            sha.update(path.relative_to(root).as_posix().encode() + b"\0")
            sha.update(hashlib.sha256(path.read_bytes()).digest())
    return sha.hexdigest()


def output_fingerprint(root, outputs):
    sha = hashlib.sha256()
    for path, (_, data) in sorted(outputs.items()):
        sha.update(path.relative_to(root).as_posix().encode() + b"\0")
        sha.update(hashlib.sha256(data).digest())
    return sha.hexdigest()


def command_json(args, root, timeout):
    try:
        result = subprocess.run(args, cwd=root, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired as error:
        raise SpatialError("validation", "Draft validation timed out.") from error
    if result.returncode:
        report = (result.stderr or result.stdout).strip()
        if inspector := next((line for line in report.splitlines()
                              if line.startswith("game-inspect: warning: native inspector is ")), None):
            raise SpatialError("validator", f"{inspector}. Rebuild the inspector before validating the draft.")
        detail = report[-1800:]
        code = "validator"
        if "worker exited with status" in detail:
            code = "native_content"
        raise SpatialError(code, f"Draft validation failed: {detail or result.returncode}")
    try:
        return json.loads(result.stdout)
    except json.JSONDecodeError as error:
        raise SpatialError("validation", "The validator did not return JSON.") from error


def native_tiles(result):
    ox, oy, oz = result["generation"]["origin"]
    turns = (-result["generation"]["rotation"] // 90) % 4
    found = {}
    for floor in result["floors"]:
        for tile in floor["tiles"]:
            x, y, z = tile["position"]
            tx, x = divmod(x, 24)
            ty, y = divmod(y, 24)
            tx, ty = rotate((tx - ox, ty - oy), turns)
            x, y = mapgen_reuse.rotate_cell((x, y), turns, (24, 24))
            position = 24 * tx + x, 24 * ty + y, z - oz
            found[position] = tile
    return found


def check_native_layout(result, arch, *, clearances=(), connect=False):
    required = ({(*region.approach, region.z) for region in arch.regions} | set(arch.entries)
                | set(arch.reserves) | set(clearances))
    links = {}
    for lower, upper in arch.stairs:
        links.setdefault(lower, set()).add("up")
        links.setdefault(upper, set()).add("down")
    expected = required | links.keys()
    found = native_tiles(result)

    def passable(point):
        tile = found.get(point, {})
        return tile.get("passable") or tile.get("door") == "closed"

    for point in expected:
        if not passable(point):
            raise SpatialError("native_content", f"The engine obstructed the required approach at {point}.")
        if not links.get(point, set()) <= set(found[point].get("vertical", ())):
            raise SpatialError("native_content", f"The engine did not generate the expected stairs at {point}.")
    if connect:
        def on_route(point):
            return passable(point) and found[point]["terrain"] != "t_grass"

        unreachable = required - reachable_points(arch.entries[0], on_route, {})
        if unreachable:
            raise SpatialError("native_content", f"Native circulation cannot reach {sorted(unreachable)[:8]}.")


def check_native_reuse(result, draft, index):
    contracts = {contract.id: contract for contract in index.contracts()}
    placements = [obj for obj in composition_objects(draft) if obj.kind == "nested" and obj.asset in contracts]
    if not placements:
        return
    generation = result.get("generation", {})
    origin, rotation = generation.get("origin"), generation.get("rotation")
    if origin is None or rotation not in (0, 90, 180, 270):
        raise SpatialError("native_content", "Cannot validate reuse approaches without the generated site transform.")
    ox, oy, oz = origin
    turns = rotation // 90
    tiles = {tuple(tile["position"]): tile for floor in result["floors"] for tile in floor["tiles"]}
    roles = mapgen_reuse.captured_role_anchors(result.get("site_anchors", []))
    for obj in placements:
        contract = contracts[obj.asset]
        size, _ = index.verified(contract)
        w, h = size if obj.rotation % 2 == 0 else size[::-1]
        tx, x = divmod(obj.at[0], 24)
        ty, y = divmod(obj.at[1], 24)
        tx, ty = rotate((tx, ty), turns)
        corners = [mapgen_reuse.rotate_cell(p, turns, (24, 24))
                   for p in ((x, y), (x + w - 1, y + h - 1))]
        anchor = (24 * (ox + tx) + min(p[0] for p in corners),
                  24 * (oy + ty) + min(p[1] for p in corners), oz + obj.at[2])
        ports, alternatives = mapgen_reuse.check_access(
            contract, anchor, (obj.rotation + turns) % 4, size,
            lambda point: mapgen_reuse.captured_tile(tiles, point, index.tiles),
            role_anchors=roles,
        )
        if not alternatives:
            failed = ", ".join(f"{name} {cell['status']} at {cell['position']}"
                               for name, cells in ports.items() for cell in cells if cell["status"] != "clear")
            raise SpatialError("native_content", f"{contract.id}: generated reuse approaches failed: {failed}.")


def native_road_present(result, road):
    generated = result.get("map") or {}
    generation = generated.get("generation", {})
    if "origin" not in generation or "rotation" not in generation:
        return False
    ox, oy, oz = generation["origin"]
    dx, dy = DIRECTIONS[road.direction]
    x, y = rotate((road.tile[0] + dx, road.tile[1] + dy), generation["rotation"] // 90)
    expected = [(ox + x) * 24 + 12, (oy + y) * 24 + 12, oz]
    return any(entry["position"] == expected for entry in generated.get("roads", ()))


def validate_draft(repo, draft, outputs, cancelled, remaining=None, *, progress=None):
    def verify(result):
        clearances = (p for comp in draft.compositions for p in comp.clearances) if draft.semantic else ()
        check_native_layout(result, draft.architecture, clearances=clearances,
                            connect=draft.semantic and draft.target is None)
        if draft.semantic:
            check_native_reuse(result, draft, repo.reuse)

    return validate_content(
        repo, draft.target.id if draft.target else draft.content_id, outputs, cancelled, verify,
        roads=[draft.architecture.road] if draft.architecture.road else [],
        find_naturally=draft.target is None, remaining=remaining, progress=progress,
    )


def static_registration(root, ident, outputs, cancelled, remaining):
    """New construction adds files. Query those alongside the installed JSON without copying it."""
    with tempfile.TemporaryDirectory() as directory:
        for i, (old, new) in enumerate(outputs.values()):
            if old is not None:
                raise ConflictError("Construction registration requires new definitions.")
            (Path(directory) / f"{i}.json").write_bytes(new)
        if cancelled():
            raise InterruptedError("Generation cancelled.")
        args = [sys.executable, "scripts/data_query.py", "location", "validate", ident, "--json",
                "--path", str(root / "data/json"), "--path", directory]
        check_registration(command_json(args, root, min(60, remaining())))


def check_registration(checks):
    if len(checks) != 1 or checks[0]["registration"]["status"] != "registered":
        raise SpatialError("static_content", "The draft has no unique overmap special registration.")
    errors = [entry["message"] for entry in checks[0]["findings"] if entry["severity"] == "error"]
    if errors:
        raise SpatialError("static_content", "Static validation: " + "; ".join(errors[:6]))


def validate_content(repo, ident, outputs, cancelled, verify, *, roads=(), find_naturally=True,
                     suppress_map_extras=False, remaining=None, progress=None, samples=None):
    def report(action, *, done=None):
        if progress:
            progress(action, done=done)

    root = repo.root
    report("Preparing isolated game data for validation")
    expected = fingerprint(root)
    working = root / "out/location-validation"
    working.mkdir(parents=True, exist_ok=True)
    evidence = []

    def run(args, timeout):
        if cancelled():
            raise InterruptedError("Generation cancelled.")
        if remaining is not None:
            timeout = min(timeout, remaining())
            if timeout <= 0:
                raise TimeoutError
        return command_json(args, root, timeout)

    with tempfile.TemporaryDirectory(dir=working) as directory:
        isolated = Path(directory)
        shutil.copytree(root / "data", isolated / "data")
        if fingerprint(isolated) != expected or fingerprint(root) != expected:
            raise ConflictError("Game data changed while taking a validation snapshot. Retry validation.")
        for path, (old, new) in outputs.items():
            staged = isolated / path.relative_to(root)
            if (staged.read_bytes() if staged.exists() else None) != old:
                raise ConflictError("A source changed while preparing the draft. Retry validation.")
            if suppress_map_extras and old is None:
                # Check the authored layout without ambient extras (e.g. a crater), only in this snapshot.
                definitions = json.loads(new)
                for definition in definitions:
                    if definition["type"] == "overmap_terrain":
                        definition["extras"] = ""
                new = json.dumps(definitions, ensure_ascii=False).encode("utf-8")
            staged.write_bytes(new)
        if cancelled():
            raise InterruptedError("Generation cancelled.")
        report("Checking registration and references", done="Prepared isolated game data.")
        checks = run(
            [sys.executable, "scripts/data_query.py", "location", "validate", ident, "--json",
             "--path", str(isolated / "data/json")], 60,
        )
        check_registration(checks)
        evidence.append("Static registration and references passed.")
        if suppress_map_extras:
            evidence.append("Ambient map extras suppressed only in the temporary generation samples.")
        inspector = ["./game-inspect", "--no-build", "--draft-root", str(isolated.relative_to(root))]
        rotate_special = repo.definitions["overmap_special"].get(ident, {}).get("rotate", True)
        if samples is None:
            samples = [(0, 11), (0, 29)]
            if rotate_special:
                samples.extend((rotation, 11) for rotation in (90, 180, 270))
        report("Preparing in-game samples", done="Static registration and references passed.")
        for i, (rotation, seed) in enumerate(samples, start=1):
            if cancelled():
                raise InterruptedError("Generation cancelled.")
            report(f"Generating in-game sample {i} of {len(samples)}")
            result = run(
                [*inspector, "generate", ident, "--seed", str(seed), "--rotation", str(rotation), "--full"],
                150,
            )
            identity = result.get("artifact_identity", {})
            if identity.get("native_inspector", {}).get("status") != "CURRENT":
                raise SpatialError("validator", "Build a current game-inspect Linux inspector before validating a draft.")
            if identity.get("game_data", {}).get("status") != "CURRENT":
                raise SpatialError("validator", "The isolated validation data changed during inspection.")
            if not result.get("coverage", {}).get("generated_segments") or result["coverage"].get("unavailable_segments"):
                raise SpatialError("native_content", f"Incomplete native coverage at seed {seed}, rotation {rotation}.")
            verify(result)
            evidence.append(f"Native generation passed at seed {seed}, rotation {rotation}.")
        report("Finishing validation", done=f"Checked {len(samples)} in-game samples.")
        if find_naturally:
            report("Checking natural placement on the overmap")
            for seed in dict.fromkeys(seed for _, seed in samples):
                if cancelled():
                    raise InterruptedError("Generation cancelled.")
                detail = ["--inspect", "--full"] if roads else []
                result = run([*inspector, "find", ident, "--seed", str(seed), "--max-overmaps", "4", *detail], 150)
                if result["found"] and all(native_road_present(result, road) for road in roads):
                    evidence.append(f"Natural placement found at seed {seed}." if not roads
                                    else f"Natural placement and road frontage confirmed at seed {seed}.")
                    report("Finishing validation", done="Confirmed natural placement on the overmap.")
                    break
            else:
                raise SpatialError("native_content", "The draft did not place naturally within the bounded search.")
        if fingerprint(root) != expected:
            raise ConflictError("Game data changed during validation. Revalidate before saving.")
    return expected, evidence


def draft_floor(repo, draft, sketch, z):
    markers = defaultdict(list)
    for (x, y, floor), kind, data in native_objects(draft):
        if floor == z:
            markers[x, y].append({"kind": kind, "data": data})
    if draft.target:
        docs, segments = [], []
        nested = {p for obj in composition_objects(draft) if obj.kind == "nested" for p, _ in obj.effect}
        manual = set(draft.protected_manual)
        for source in draft.sources:
            if source.z != z:
                continue
            doc = repo.document(source.key)
            for y, row in enumerate(doc["cells"]):
                for x, cell in enumerate(row):
                    p = source.x + x, source.y + y, z
                    if p not in sketch.allowed or (p in sketch.protected and p not in manual):
                        cell["locked"] = cell.get("locked") or "Outside the allowed redevelopment area."
                    elif p in nested:
                        cell["locked"] = "Native nested template effect."
                    if p in sketch.cells:
                        cell.update(sketch.cells[p].model_dump())
                    cell["placements"].extend(markers[p[:2]])
            docs.append(doc)
            segments.append({"key": doc["key"], "x": source.x, "y": source.y, "label": doc["id"]})
        result = {"segments": segments, "docs": docs, "warnings": []}
        if draft.semantic and draft.room_masks and draft.target.z == z:
            arch = draft.architecture
            result["room_plan"] = {
                "rooms": [{"name": name, "cells": [(x, y) for x, y, floor in cells if floor == z]}
                          for name, cells in draft.room_masks.items()],
                "approaches": sorted((x, y) for x, y, floor in set(arch.entries) | set(arch.reserves) if floor == z),
                "preview": [placement.model_dump(mode="json") for group in draft.fit_templates.values()
                            for placement in group if placement.at[2] == z],
            }
        return result

    floor = next((f for f in draft.architecture.floors if f.z == z), None) if draft.architecture else None
    if not floor:
        return {"segments": [], "docs": [], "warnings": []}
    key = f"draft:{draft.id}:{z}"
    cells = []
    nested = {p for obj in composition_objects(draft) if obj.kind == "nested" for p, _ in obj.effect}
    for y in range(floor.rows * 24):
        cells.append([
            {**sketch.cells[x, y, z].model_dump(), "symbol": "", "warnings": [],
             "locked": "Native nested template effect." if (x, y, z) in nested else None,
             "placements": markers[x, y]}
            for x in range(floor.columns * 24)
        ])
    doc = {"key": key, "id": draft.content_id, "ids": [draft.content_id], "kind": "draft", "placements": [],
           "file": "", "index": 0, "revision": str(draft.version), "width": floor.columns * 24,
           "height": floor.rows * 24, "cells": cells, "warnings": [], "metadata": {}}
    return {"segments": [{"key": key, "x": 0, "y": 0, "label": doc["id"]}], "docs": [doc], "warnings": []}
