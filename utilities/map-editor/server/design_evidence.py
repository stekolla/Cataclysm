"""Project construction facts and verified choices for the next model decision."""

from collections import Counter, defaultdict, deque
from functools import cache, cached_property

from .construction import placement_cells, wall_member
from . import furniture_examples, room_examples, settings, structures
from .design import OMT_SIZE, nearby
from .furnishing import Plant
from .generation_content import DIRECTIONS, native_tiles
from .population import Encounter, ExactItem, GroupStock, encounter_group_exclusion, furniture_stock_tile, item_flags
from .repository import mapgen_reuse
from .discovery import Preferences

from location_design import group_references, physical_roles, stock_surface


def _material_family(tile, family, meta, activities):
    """Group building components by their classified role or native properties."""
    flags = set(tile["flags"])
    if flags & {"LOCKED", "ALARMED", "DEEP_WATER", "SWIMMABLE"} or (tile.get("close") and not tile.get("open")):
        return None
    # An enclosure can form a property boundary independently of the activity it serves.
    if family == "perimeter" and "AUTO_WALL_SYMBOL" in flags:
        return family
    if meta.get("activities") and not activities.intersection(meta["activities"]):
        return None
    if family == "perimeter" and "containment_barrier" in meta.get("roles", ()):
        return family
    for role in ("floor", "outdoor_ground", "roof_surface"):
        if role in meta.get("roles", ()):
            return role
    if "DOOR" in flags and tile.get("open"):
        return "gates" if family == "gates" else "doors"
    if family == "windows" and {"WINDOW", "BLOCK_WIND"} <= flags:
        return family
    if family == "vertical" and flags & {"GOES_UP", "GOES_DOWN"}:
        return family
    if family == "roof" and "THIN_OBSTACLE" in flags:
        return "drainage"
    if family in {"walls", "windows"} and "WALL" in flags and flags & {"SUPPORTS_ROOF", "BLOCK_WIND", "AUTO_WALL_SYMBOL"}:
        return "walls"
    if {"NO_FLOOR", "NO_MEMORY"} <= flags:
        return "open space"
    return None


def tile_description(tile, meta):
    """A short design reading, separate from the player-facing examine text."""
    parts = [tile["name"]]
    if description := meta.get("description"):
        parts.append(description if len(description) <= 80 else description[:77].rsplit(" ", 1)[0] + "...")
    bench = tile.get("workbench")
    if isinstance(bench, dict) and "multiplier" in bench:
        parts.append(f"crafting ×{bench['multiplier']}")
    if tile.get("move_cost_mod", 0) < 0 and not tile.get("open"):
        parts.append("blocks passage")
    if "PLANT" in tile["flags"]:
        parts.append("PLANT requires seed")
    for flag, direction in (("GOES_UP", "up"), ("GOES_DOWN", "down")):
        if flag in tile["flags"]:
            parts.append(direction)
    return " · ".join(parts)


def _palette(tiles, entries):
    # Group by function and keep a stable alphabetical order within each group.
    return {ident: f"{group} | {tile_description(tiles[ident], meta)}"
            for group, ident, meta in sorted(entries, key=lambda row: row[:2])}


def building_materials(repo, contract=None, *, sketch=()):
    function = (contract or {}).get("function")
    activities = {row["id"] for row in (contract or {}).get("activities", ())}
    entries = []
    context = (function or {}).get("placement_context")
    for ident, meta in repo.design.context_tiles("terrain", context, normal_only=True):
        tile = repo.tile_catalog.get(ident)
        if not tile:
            continue
        family = _material_family(tile, repo.structural_families[ident], meta, activities)
        if not family and ident in sketch:
            family = repo.structural_families[ident]
        if family:
            entries.append((family, ident, meta))
    return _palette(repo.tile_catalog, entries)


def access(site):
    property_access = []
    for spec in site.plan.access:
        record = spec.model_dump(exclude_defaults=True)
        if spec.mode != "pedestrian":
            xs, ys, _ = zip(*site.access_clearance[spec.id])
            record["keep_clear_xyxy_inclusive"] = (min(xs), min(ys), max(xs), max(ys))
        property_access.append(record)
    return {
        "openings": [
            {"id": spec.id, "z": site.openings[spec.id][0][2], "from": spec.start, "to": spec.end,
             "connects": spec.connects, "terrain": spec.terrain, **structures.operation(site, spec)}
            for spec in site.opening_specs
        ],
        "property_access": property_access,
        **({"gutters": [g.model_dump(by_alias=True) for g in site.plan.gutters]} if site.plan.gutters else {}),
        **({"parking": [r.model_dump(exclude_defaults=True) for r in site.plan.parking]} if site.plan.parking else {}),
        "routes": [route.model_dump(exclude_defaults=True) for route in site.plan.routes],
    }


def tile_grid(cells):
    """Show fixtures together with terrain and thresholds. Rare symbols share a fallback."""
    def label(cell):
        if cell.get("equipment"):
            return "vehicle:" + cell["equipment"]
        return cell["furniture"] or cell["terrain"]

    tiles = Counter(label(c) for row in cells for c in row)
    tiles.pop(None, None)
    symbols = ".:#=+abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
    legend = {asset: symbol for symbol, (asset, _) in zip(symbols, tiles.most_common(36))}
    rows = ["".join(legend.get(label(c), "?") for c in row) for row in cells]
    return {"legend": {v: k for k, v in legend.items()}, "rows": rows}


def approach_surfaces(site, access):
    """Report a break in constructed ground even where crossing a lawn is walkable."""
    starts = site.access_starts(access)
    cells = site.sketch.cells
    catalog = site.sketch.repo.tile_catalog
    clear = site.approach_cells[access.space]
    reached = set()
    queue = deque(starts)
    while queue:
        point = queue.popleft()
        if point in reached or point not in clear or "ROAD" not in catalog[cells[point].terrain].get("flags", ()):
            continue
        reached.add(point)
        queue.extend(nearby(point))
    exits = {}
    for opening, sides in site.faces.items():
        if access.space not in sides:
            continue
        thresholds = site.openings[opening]
        x, y, _ = thresholds[0]
        u, v, _ = sides[access.space][0]
        face = next(k for k, delta in DIRECTIONS.items() if tuple(delta) == (u - x, v - y))
        connected = reached.intersection(sides[access.space]) or set(starts).intersection(thresholds)
        exits[opening] = {"faces_space_toward": face, "continuous_surface": bool(connected)}
    return {"edge_terrain": dict(Counter(cells[p].terrain for p in starts)),
            "surfaced_to_approach": site.approaches[access.space] in reached, "openings": exits}


def frontage(site):
    """Read the first four rows inward in edge-offset order, including unplanned approaches."""
    faces = {(n.omt, n.edge): n.outside for n in site.plan.siting.neighbors}
    for (tx, ty, _), openings in site.access_openings.items():
        for opening in openings:
            faces.setdefault(((tx, ty), opening["side"]), None)
    rows = []
    for (omt, edge), outside in faces.items():
        dx, dy = DIRECTIONS[edge]
        x, y = (c * OMT_SIZE for c in omt)
        if dx > 0:
            x += OMT_SIZE - 1
        if dy > 0:
            y += OMT_SIZE - 1
        strip = [[] for _ in range(4)]
        distances = Counter()
        walls = Counter()
        for offset in range(OMT_SIZE):
            u, v = (x, y + offset) if dx else (x + offset, y)
            for depth, line in enumerate(strip):
                tile = site.sketch.cells[u - depth * dx, v - depth * dy, 0]
                line.append({"terrain": tile.terrain, "furniture": tile.furniture})
            for depth in range(OMT_SIZE):
                if (u - depth * dx, v - depth * dy, 0) in site.boundaries:
                    distances[depth] += 1
                    break
            for depth in range(OMT_SIZE):
                tile = site.sketch.cells[u - depth * dx, v - depth * dy, 0]
                if wall_member(site.sketch.repo.tile_catalog[tile.terrain]):
                    walls[depth] += 1
                    break
        ports = site.access_openings.get((*omt, 0), [])
        rows.append({"omt": omt, "side": edge, "outside_assumed": outside,
                     "first_wall_depth_counts": dict(walls),
                     **tile_grid(strip), "first_boundary_depth_counts": dict(distances),
                     "access": [p for p in ports if p["side"] == edge]})
    water = Counter(tile.terrain for (_, _, z), tile in site.sketch.cells.items()
                    if z == 0 and "SWIMMABLE" in site.sketch.asset("terrain", tile.terrain).get("flags", ()))
    catalog = site.sketch.repo.tile_catalog
    names = {asset: catalog[asset]["name"] for row in rows for asset in row["legend"].values()
             if asset in catalog}
    return {"faces": rows, "display_names": names,
            "approaches": {a.id: approach_surfaces(site, a) for a in site.plan.access},
            "swimmable_cells_on_property": dict(water)}


def street_variants(repo, ident):
    """Compare distinct catalog entries within a family, in their authored orientation."""
    definitions = getattr(repo, "definitions", {})
    catalog = definitions.get("region_settings", {}).get("default", {}).get("city", {}).get("catalog", {})
    if ident not in catalog:
        return {}
    family = catalog[ident]["family"]
    variants = {}
    for name in (ident, *(key for key, spec in catalog.items() if key != ident and spec["family"] == family)):
        keys = repo.maps_by_id.get(name)
        if not keys:
            continue
        try:
            rows = repo.document(keys[0])["cells"]
        except (ValueError, FileNotFoundError):
            continue
        depth = next((y for y, row in enumerate(rows) if any(
            wall_member(repo.tile_catalog.get(c["terrain"], {})) for c in row)), None)
        variants[name] = {**catalog[name], "first_wall_y": depth,
                          "access": definitions["overmap_terrain"].get(name, {}).get("access_openings", [])}
        if len(variants) == 4:
            break
    return variants


def material_evidence(repo, function, assets, site):
    queries = furniture_examples.related_maps(function)
    floors = furniture_examples.samples(repo, queries).floors
    actual = defaultdict(Counter)
    if site:
        for tile in site.sketch.cells.values():
            if tile.furniture:
                actual[tile.furniture][tile.terrain] += 1
    examples = {}
    # Use analogues only when the closer reference lacks the fixture.
    for query in queries:
        counts = floors[query]
        candidates = (set(assets) | actual.keys()) & counts.keys() - examples.keys()
        for asset in sorted(candidates, key=lambda a: (-sum(counts[a].values()), a)):
            examples[asset] = {"source_query": query, "common": counts[asset].most_common(3)}
            if asset in actual:
                examples[asset]["here"] = dict(actual[asset])
            if len(examples) == 16:
                return examples
    return examples


def terrain_only(doc):
    """A plan-only reference carries no furnishings, entities or placement annotations."""
    return {**{key: doc[key] for key in ("key", "width", "height") if key in doc},
            "cells": [[{"terrain": cell["terrain"], "furniture": None} for cell in row] for row in doc["cells"]]}


def study_sites(repo, queries, *, furnished=True):
    """Read authored mapgen, including ordinary buildings outside fixed overmap specials."""
    examples = []
    used = set()
    for query in queries:
        for entry in sorted(repo.maps(query, 40), key=lambda e: e["id"] != query):
            if entry["kind"] != "overmap" or entry["key"] in used:
                continue
            if entry["id"].endswith(("_roof", "_basement")) and not query.endswith(("roof", "basement")):
                continue
            try:
                doc = repo.document(entry["key"])
            except ValueError:
                # An unsupported static preview should not obscure later matches.
                continue
            if not (8 <= doc["width"] <= 48 and 8 <= doc["height"] <= 48):
                continue
            if not furnished:
                doc = terrain_only(doc)
            grid = tile_grid(doc["cells"])
            if len(grid["legend"]) < (4 if furnished else 2):
                continue
            examples.append({"query": query, "id": entry["id"], "source": entry["key"], **grid,
                             "street_variants": street_variants(repo, entry["id"]),
                             "terrain_cells": Counter(c["terrain"] for row in doc["cells"] for c in row
                                                      if c["terrain"]).most_common(8)})
            if furnished:
                examples[-1]["placements"] = Counter(p["kind"] for p in doc["placements"]).most_common(6)
            used.add(entry["key"])
            break
    return examples


def furnishing_scale(cells, occupied):
    """Compare the composition of workspaces without prescribing density or aisle widths."""
    interior = {p for p in occupied if all(q in cells for q in nearby(p))}
    return {"cells": len(cells), "furnished": len(occupied), "away_from_edges": len(interior)}


def reference_groups(repo, queries):
    groups = []
    for example in study_sites(repo, queries):
        group = studied_group(repo, [example["source"]], {}, set())
        if group:
            groups.append(group)
    return groups


def studied_group(repo, sources, physical, fixtures):
    """Return one local comparison from the actual properties studied during concept design."""
    assets = {asset for roles in physical.values() for ids in roles.values() for asset in ids}
    best = None
    result = None
    for key in sources:
        try:
            doc = repo.document(key)
        except (ValueError, FileNotFoundError):
            continue
        # Overlapping crops keep nearby walls, doors and aisles in context.
        for y in range(0, doc["height"] - 5, 5):
            for x in range(0, doc["width"] - 5, 5):
                rows = [row[x:x + 10] for row in doc["cells"][y:y + 10]]
                furniture = {c["furniture"] for row in rows for c in row if c["furniture"]}
                shared = furniture & (assets | fixtures)
                if not furniture or (assets or fixtures) and not shared:
                    continue
                score = len(furniture & fixtures), len(shared), len(furniture)
                if best is not None and score <= best:
                    continue
                best = score
                occupied = {(u, v, 0) for v, row in enumerate(rows) for u, c in enumerate(row) if c["furniture"]}
                cells = {(u, v, 0) for v, row in enumerate(rows) for u in range(len(row))}
                result = {"reference": doc["id"], "shared_fixtures": sorted(shared),
                          "scale": furnishing_scale(cells, occupied), **tile_grid(rows)}
    return result


def authored_groups(repo, physical, activities, fixtures=()):
    """Show compact equipment relationships from the existing nested layout index."""
    assets = {ident for activity in activities for ids in physical.get(activity, {}).values() for ident in ids}
    if not assets and not fixtures:
        return []
    matches = []
    try:
        layouts = repo.reuse.catalog
    except mapgen_reuse.ContractError:
        # A broken reference catalog must not prevent construction with native assets.
        return []
    for layout in layouts:
        if layout.kind not in {"equipment", "furnishings"}:
            continue
        try:
            (width, height), variants = mapgen_reuse.resolve(repo.reuse.families, repo.reuse.palettes, layout.id)
        except mapgen_reuse.ContractError:
            continue
        cells, _ = variants[0]
        furniture = {asset for _, asset in cells.values() if asset}
        shared = assets & furniture
        same_use = set(activities).intersection(layout.activities)
        same_fixture = furniture.intersection(fixtures)
        if not furniture or not same_use:
            continue
        score = (len(same_use), len(same_fixture), len(shared), len(furniture))
        legend = {asset: chr(65 + i) for i, asset in enumerate(sorted(furniture))}
        rows = ["".join(legend.get(cells[x, y][1], ".") for x in range(width)) for y in range(height)]
        footprint = {(x, y, 0) for x, y in cells}
        occupied = {(x, y, 0) for (x, y), (_, asset) in cells.items() if asset}
        example = {"reference": layout.id, "shared_fixtures": sorted(shared | same_fixture),
                   "scale": furnishing_scale(footprint, occupied),
                   "symbols": legend, "rows": rows}
        matches.append((score, layout.activities, example))
    distinct = {}
    for _, uses, example in sorted(matches, key=lambda entry: entry[0], reverse=True):
        distinct.setdefault(uses, example)
    return list(distinct.values())[:2]


def open_rectangle(cells):
    """Largest empty axis-aligned run, inclusive. Its purpose is for the designer to judge."""
    if not cells:
        return None
    xs, ys, _ = zip(*cells)
    left, right = min(xs), max(xs)
    z = next(iter(cells))[2]
    heights = Counter()
    best, rect = 0, None
    for y in range(min(ys), max(ys) + 1):
        stack = []
        for x in range(left, right + 2):
            height = heights[x] = heights[x] + 1 if (x, y, z) in cells else 0
            start = x
            while stack and stack[-1][1] > height:
                start, h = stack.pop()
                if (x - start) * h > best:
                    best, rect = (x - start) * h, (start, y - h + 1, x - 1, y)
            if height and (not stack or stack[-1][1] < height):
                stack.append((start, height))
    return rect


def approach_paths(site, starts, *, through_locks=False, avoid=()):
    """Cardinal travel on clear floor through declared openings. No climbing or smashing."""
    stairs = defaultdict(list)
    for lower, upper in site.architecture.stairs:
        stairs[lower].append(upper)
        stairs[upper].append(lower)
    blocked = set(avoid)
    directional = {}
    if not through_locks:
        for opening in site.opening_specs:
            state = structures.operation(site, opening)["state"]
            span = site.openings[opening.id]
            if state == "controlled_closed":
                allowed = {tuple(DIRECTIONS[side]) for side in opening.gate.sides}
                directional.update(dict.fromkeys(span, (span, allowed)))
            elif state in {"locked", "inside_only", "no_verified_control"}:
                blocked.update(span)
    return floor_paths((p for p in starts if p not in blocked),
                       lambda p: p not in blocked and (p in site.thresholds or site.walkable(p)),
                       stairs, directional)


def floor_paths(starts, passable, stairs, directional=None):
    """Cardinal distances and predecessors, with explicit links between floors."""
    distance = dict.fromkeys(starts, 0)
    previous = {}
    queue = deque(distance)
    while queue:
        p = queue.popleft()
        for q in (*nearby(p), *stairs.get(p, ())):
            if q in distance or not passable(q):
                continue
            if directional and q in directional:
                span, allowed = directional[q]
                if p not in span and (p[0] - q[0], p[1] - q[1]) not in allowed:
                    continue
            distance[q] = distance[p] + 1
            previous[q] = p
            queue.append(q)
    return distance, previous


def reward_paths(site):
    """Compare a clear approach and a detour. These can share later chokepoints."""
    targets = list(dict.fromkeys(r["at"] for r in site.design_summary["rewards"] if r["primary"]))[:3]
    openings = {p: name for name, cells in site.openings.items() for p in cells}

    def pickup(target, distance, previous):
        choices = [p for p in (target, *nearby(target)) if p in distance and site.walkable(p)]
        if not choices:
            return {"steps": None}
        p = min(choices, key=distance.get)
        steps = distance[p]
        crossed = []
        while p is not None:
            if p in openings:
                crossed.append(openings[p])
            p = previous.get(p)
        return {"steps": steps, "via": list(dict.fromkeys(reversed(crossed)))}

    paths = []
    for access in site.plan.access[:4]:
        starts = site.access_starts(access)
        searches = {}

        def trace(target, avoid=None):
            for unlock in (False, True):
                key = avoid, unlock
                if key not in searches:
                    searches[key] = approach_paths(site, starts, avoid=site.openings.get(avoid, ()),
                                                   through_locks=unlock)
                result = pickup(target, *searches[key])
                if result["steps"] is not None:
                    if unlock:
                        result["steps_if_unlocked"] = result["steps"]
                        result["steps"] = None
                    return result
            return {"steps": None}

        for target in targets:
            route = {"access": access.id, "target": target, **trace(target)}
            if route.get("via"):
                route["avoiding_first_opening"] = trace(target, route["via"][0])
            paths.append(route)
    return paths


def spatial_evidence(site):
    result = {}
    starts = [p for access in site.plan.access for p in site.access_starts(access)]
    direct, _ = approach_paths(site, starts)
    through_locks, _ = approach_paths(site, starts, through_locks=True)
    for name, cells in site.sketch.regions.items():
        reachable = site.approach_cells[name]
        furniture = {p: site.sketch.cells[p].furniture for p in sorted(cells) if site.sketch.cells[p].furniture}
        bare = reachable - furniture.keys()
        result[name] = {
            "footprints": furniture_examples.footprints(site, name),
            "cells": len(cells), "reachable": len(reachable), "furniture": Counter(furniture.values()).most_common(16),
            "clear_steps_from_frontage": direct.get(site.approaches[name]),
            "steps_if_unlocked": through_locks.get(site.approaches[name]),
            "largest_clear_xyxy": open_rectangle(bare),
            "clear_terrain": Counter(site.sketch.cells[p].terrain for p in bare).most_common(5),
        }
    return result


# Include equipment people operate at close range. Passive infrastructure, ordinary storage and
# fixtures with ambiguous use (such as a counter or a desk) do not warrant access findings.
OPERATIONAL_ROLES = frozenset({
    "additive_manufacturing_equipment", "artifact_analysis", "automated_assembly_equipment",
    "beverage_equipment", "charging_station", "chemical_analysis", "control_station",
    "cooking_appliance", "dishwasher", "dryer", "electronics_workstation", "fermentation_equipment",
    "food_preservation_equipment", "forging_equipment", "freezer", "fuel_dispenser", "furnace",
    "genetic_equipment", "industrial_processing_equipment", "kiln", "lab_bench", "machine_tool",
    "medical_imaging", "milking_equipment", "precision_cutting_equipment", "recycling_equipment",
    "refrigerator", "reloading_equipment", "sample_freezer", "sample_processing",
    "sterilization_equipment", "surgical_equipment", "vending_machine", "washbasin",
    "washing_machine", "weapon_maintenance_equipment", "welding_equipment", "woodworking_machine",
    "workbench",
})
CONTINUOUS_WORK_SURFACES = {"lab_bench", "workbench"}


def fixture_access(site):
    """Return advisory access findings and one unflagged room worth a close view."""
    repo = site.sketch.repo

    @cache
    def roles(kind, ident):
        meta = repo.design.metadata(kind, ident)
        if meta.get("placement") in ("normal", "restricted"):
            return OPERATIONAL_ROLES.intersection(meta["roles"])
        return frozenset()

    # A working position may be in another room. It counts only if its named route reaches it
    # and it directly adjoins the fixture being reviewed.
    working_positions = {a.point for a in site.furnishings.approaches
                         if a.point in site.named_reach.get(a.spec.route, ())}
    reachable_positions = set().union(*site.approach_cells.values(), working_positions)
    equipment = defaultdict(list)
    for spec in site.plan.equipment:
        if spec.chance == 100 and spec.status == 0 and roles("vehicle", spec.prototype):
            z = site.approaches[spec.space][2]
            equipment[spec.space].append(
                (spec.prototype, (*spec.at, z), site.installations[spec.model_dump_json()])
            )

    findings = []
    candidates = []
    for room, cells in sorted(site.sketch.regions.items()):
        reachable = site.approach_cells[room]
        z = site.approaches[room][2]
        operations = list(equipment[room])
        surfaces = {}
        for p in sorted(cells):
            tile = site.sketch.cells[p]
            if tile.furniture:
                asset = tile.furniture
                fixture_roles = roles("furniture", asset)
                if fixture_roles & CONTINUOUS_WORK_SURFACES:
                    surfaces[p[:2]] = asset
                elif fixture_roles:
                    operations.append((asset, p, (p,)))
            elif roles("terrain", tile.terrain) or "CONSOLE" in repo.tile_catalog[tile.terrain]["flags"]:
                operations.append((tile.terrain, p, (p,)))
        for asset, _, group in furniture_examples.groups(surfaces):
            footprint = {(*p, z) for p in group}
            operations.append((asset, min(footprint), footprint))

        blocked = []
        for asset, (x, y, _), footprint in sorted(operations, key=lambda op: (op[1], op[0])):
            neighbors = {n for p in footprint for n in nearby(p)}.difference(footprint)
            # A clear tile directly across an open dividing edge is also a usable approach.
            if neighbors.isdisjoint(reachable_positions):
                blocked.append({
                    "room": room, "z": z, "at": [x, y], "fixture": asset,
                    "reason": "No reachable clear tile beside the fixture.",
                })
        findings.extend(blocked)
        if not blocked and len(operations) >= 2:
            # Prefer the least open rooms, then more equipment. Location breaks ties predictably.
            x, y, _ = min(cells)
            candidates.append((len(reachable) / len(cells), -len(operations), z, y, x, room))
    return findings, min(candidates)[-1] if candidates else None


def lot_evidence(site):
    """Include the ground between and beyond named spaces, even on irregular properties."""
    ground = {p for p in site.sketch.cells if p[2] == 0}
    outside = ground.difference(site.boundaries, *site.sketch.regions.values())
    base = dict(site.plan.levels())[0].base
    bare = {p for p in outside if site.sketch.cells[p].terrain == base and not site.sketch.cells[p].furniture}
    return {"ground_cells": len(ground), "unnamed_ground": len(outside), "base": base,
            "unnamed_base_cells": len(bare), "largest_unnamed_base_xyxy": open_rectangle(bare)}


def workspace(site, focus=None):
    faces = {p for by_space in site.faces.values() for side in by_space.values() for p in side}
    exclusions = site.sketch.reserved | site.access_points | faces | site.sketch.protected
    exclusions.update(a.point for a in site.furnishings.approaches)
    result = {}
    for name, cells in site.sketch.regions.items():
        if focus and name not in focus:
            continue
        closed = (cells & exclusions) | {p for p in cells if not site.walkable(p) or site.sketch.cells[p].furniture}
        occupied = {p for p in cells if site.sketch.cells[p].furniture}
        info = {"scale": furnishing_scale(cells, occupied), "clear_for_furniture": len(cells) - len(closed),
                "largest_free_xyxy": open_rectangle(cells - closed)}
        x, y, z = site.approaches[name]
        xs, ys, _ = zip(*cells)
        if (max(xs) - min(xs) + 1) * (max(ys) - min(ys) + 1) <= 1200:
            def symbol(p):
                if p not in cells:
                    return " "
                if site.sketch.cells[p].furniture:
                    return "F"
                if p == (x, y, z):
                    return "@"
                return "#" if p in closed else "."
            info["rows_from_nw"] = [
                "".join(symbol((u, v, z)) for u in range(min(xs), max(xs) + 1))
                for v in range(min(ys), max(ys) + 1)
            ]
        else:
            info["unavailable_xy"] = [p[:2] for p in sorted(closed)[:32]]
        result[name] = info
    return result


def composition(site, focus=None):
    """Local editing coordinates, with real trial contents and passages still visible."""
    alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
    result = workspace(site, focus)
    for name, info in result.items():
        cells = site.sketch.regions[name]
        left, top = min(p[0] for p in cells), min(p[1] for p in cells)
        z = site.approaches[name][2]
        info["origin"] = (left, top, z)
        info["movable"] = {a.name: [(x - left, y - top) for x, y in a.anchors[:4]]
                           for a in site.plan.arrangements if a.space == name}
        info["footprints"] = furniture_examples.footprints(site, name)
        for field in ("equipment", "nested"):
            installed = [{**s.model_dump(exclude_defaults=True), "at": [s.at[0]-left, s.at[1]-top]}
                         for s in getattr(site.plan, field) if s.space == name]
            if installed:
                info[field] = installed
        if rect := info.pop("largest_free_xyxy"):
            x, y, right, bottom = rect
            info["local_free_xyxy"] = (x - left, y - top, right - left, bottom - top)
        if "rows_from_nw" not in info:
            continue
        symbols = {}
        adjacent = set()
        walkable = set()
        rows = info.pop("rows_from_nw")

        def symbol(i, j):
            p = left + i, top + j, z
            tile = site.sketch.cells.get(p)
            if tile is None:
                return " "
            if p not in cells:
                if not any(q in cells for q in nearby(p)):
                    return " "
                if edge := room_examples.boundary(site.sketch.repo, tile.terrain):
                    return edge
                if other := site.space_at.get(p):
                    adjacent.add(other)
            if tile.furniture:
                native = site.furnishings.native.get(p)
                key = (tile.furniture, getattr(native, "seed", None))
                n = len(symbols)
                glyph = symbols.setdefault(key, alphabet[n] if n < len(alphabet) else chr(0x4E00 + n))
                if site.sketch.passable(p, allow_open=False):
                    walkable.add(glyph)
                return glyph
            if p in cells:
                return rows[j][i] if site.walkable(p) else "!"
            return ("," if p in site.space_at else "~") if site.walkable(p) else "!"

        info["rows_from_minus_one"] = [
            "".join(symbol(i, j) for i in range(-1, len(rows[0]) + 1))
            for j in range(-1, len(rows) + 1)
        ]
        if adjacent:
            info["neighbor_spaces"] = sorted(adjacent)
        if walkable:
            info["passable_furniture"] = sorted(walkable)
        info["legend"] = {symbol: asset for (asset, _), symbol in symbols.items()}
        if seeds := {symbol: seed for (_, seed), symbol in symbols.items() if seed}:
            info["seeds"] = seeds
    return result


def spacing(site, rooms, focus=None):
    """Report visual relationships, separately from required path and access checks."""
    owners = {p: (name, anchor) for name, instances in site.furnishings.instances.items()
              for anchor, parts in instances.items() for points in parts.values() for p in points}
    fixtures = {p: t.furniture for p, t in site.sketch.cells.items() if t.furniture}
    walls = {p for p, t in site.sketch.cells.items() if room_examples.boundary(site.sketch.repo, t.terrain) == "|"}
    result = {}
    seen = set()
    for name, region in site.sketch.regions.items():
        if focus and name not in focus:
            continue
        z = site.approaches[name][2]
        ox, oy = min(p[0] for p in region), min(p[1] for p in region)
        cells = {(x, y): fixtures[x, y, z] for x, y, z in sorted(region & fixtures.keys())}
        has_wall = any(q in walls for p in region for q in nearby(p))
        notes = defaultdict(list)
        for asset, _, group in furniture_examples.groups(cells):
            edges = {q for x, y in group for q in nearby((x, y, z))}
            if has_wall and rooms and rooms.prefers_wall(asset) and not edges & walls and len(notes["off_wall"]) < 2:
                x, y = group[0]
                notes["off_wall"].append([asset, x - ox, y - oy])
            for x, y in group:
                p = x, y, z
                for dx in (-1, 1):
                    for dy in (-1, 1):
                        q = x + dx, y + dy, z
                        if q not in fixtures or owners.get(p) == owners.get(q) or (q, p) in seen:
                            continue
                        if site.walkable((x + dx, y, z)) and site.walkable((x, y + dy, z)):
                            seen.add((p, q))
                            if len(notes["corner_touch"]) < 3:
                                notes["corner_touch"].append([asset, x - ox, y - oy, fixtures[q], x + dx - ox, y + dy - oy])
        if notes:
            result[name] = dict(notes)
    return result


def observed_contents(site, capture):
    """Identify visible contents by room in the captured seed without sending every tile."""
    tiles = native_tiles(capture)
    positions = {tuple(tile["position"]): p for p, tile in tiles.items()}
    by_space = defaultdict(lambda: defaultdict(Counter))
    items_at = defaultdict(Counter)
    kinds = ("items", "vehicles", "fields", "traps")
    if site.plan.include_encounters:
        kinds += ("deferred_spawns", "monsters")
    for kind in kinds:
        for record in capture.get(kind, ()):
            p = positions.get(tuple(record["position"]))
            if p in site.sketch.cells and record.get("id"):
                space = site.space_at.get(p, "(outside named spaces)")
                by_space[space][kind][record["id"]] += record.get("count", 1)
                if kind == "items":
                    items_at[p][record["id"]] += record.get("count", 1)
    result = {space: {kind: counts.most_common(8) for kind, counts in groups.items()}
              for space, groups in by_space.items()}
    # A room-level histogram loses the relationship between a clue and its supporting prop.
    plants = defaultdict(Counter)
    for p, fixture in site.furnishings.native.items():
        if isinstance(fixture, Plant):
            plants[site.space_at[p]][fixture.seed] += 1
            # Planted seeds have their own summary. Preserve space for loose tools and stock.
            items_at[p].pop(fixture.seed, None)
            if not items_at[p]:
                del items_at[p]
    for space, species in plants.items():
        result.setdefault(space, {})["planted_seeds"] = species.most_common(12)
    for vehicle in capture.get("vehicles", []):
        p = positions.get(tuple(vehicle["position"]))
        if p and (parts := vehicle.get("installed")):
            space = site.space_at.get(p, "(outside named spaces)")
            result.setdefault(space, {}).setdefault("equipment", []).append({
                "at": p, "prototype": vehicle["id"], "installed": len(parts),
                "broken": Counter(part["id"] for part in parts if part["broken"]).most_common(6),
                "damaged": sum(part["damage"] > 0 and not part["broken"] for part in parts),
                "cargo": Counter(i for part in parts for i in part.get("cargo", ())).most_common(4),
            })
    for p, tile in tiles.items():
        v = tile.get("visual", {})
        if v.get("access") == "exposed" and v.get("item"):
            space = site.space_at.get(p, "(outside named spaces)")
            visible = result.setdefault(space, {}).setdefault("exposed", [])
            if len(visible) < 8:
                visible.append((p, v["item"]))
    for p in sorted(items_at)[:48]:
        space = site.space_at.get(p, "(outside named spaces)")
        tile = site.sketch.cells[p]
        result[space].setdefault("item_sites", []).append((p, tile.furniture or tile.terrain,
                                                          items_at[p].most_common(4)))
    return result


ROOM_OUTSIDE = "(outside named spaces)"


def _distribution(values):
    return {"samples": len(values), "present": sum(value > 0 for value in values),
            "min": min(values, default=None), "max": max(values, default=None),
            "mean": round(sum(values) / len(values), 2) if values else None}


def _stock_category(meta):
    roles = set(meta.get("roles", ()))
    if roles and roles <= {"clutter", "waste", "fixture_contents"}:
        return "clutter"
    if roles & {"tool_stock", "equipment_stock", "protective_equipment"} or meta.get("reward_tier"):
        return "specialist_equipment"
    return "supplies" if roles else "unclassified"


def generated_review(site, samples):
    """Keep authored expectations separate from the native observations used to check them."""
    index = site.sketch.repo.design
    samples = list(samples)
    if not samples:
        return {}

    @cache
    def members(kind, ident):
        found, pending, seen = set(), [(kind, ident)], set()
        while pending:
            category, name = pair = pending.pop()
            if pair in seen:
                continue
            seen.add(pair)
            if category not in {"item_group", "monstergroup"}:
                found.add(name)
            else:
                for record in index.records[category].get(name, ()):
                    pending.extend(group_references(category, record["definition"]))
        return found

    @cache
    def metadata(kind, ident):
        return index.metadata(kind, ident)

    def room(point):
        return site.space_at.get(point, ROOM_OUTSIDE)

    stock, authored, automatic = defaultdict(list), defaultdict(list), defaultdict(list)
    rewards = {}
    rooms = {name: {"floor": site.approaches[name][2], "at": site.approaches[name]}
             for name in site.sketch.regions}
    for spec, operation in site.population_operations:
        ats = placement_cells(operation)
        if isinstance(spec, Encounter):
            ident = spec.group or spec.monster
            kind = "monstergroup" if spec.group else "MONSTER"
            row = {"id": ident, "kind": kind, "chance": spec.chance,
                   "population": spec.population or (1, 1), "at": sorted(ats)[0]}
            rooms[spec.space].setdefault("authored_encounters", []).append(row)
            for at in ats:
                authored[at].append(row)
        elif isinstance(spec, (GroupStock, ExactItem)):
            kind = "item_group" if isinstance(spec, GroupStock) else "item"
            ident = spec.item_group if isinstance(spec, GroupStock) else spec.item
            category = "signature_reward" if spec.primary_reward else _stock_category(metadata(kind, ident))
            key = (room(operation[0]), ident, operation[0]) if spec.primary_reward else None
            for at in ats:
                stock[at].append((kind, ident, category, key))
            if key is not None:
                rewards[key] = {"id": ident, "kind": kind, "at": operation[0], "target_cells": len(ats),
                                "chance": spec.chance, "counts": [0] * len(samples)}
    for operation in site.additional_population:
        _, _, properties = operation
        kind = "monstergroup" if operation[1] == "place_monsters" else "MONSTER"
        for at in placement_cells(operation):
            automatic[at].append((kind, properties["monster"]))

    coverage = defaultdict(list)
    measurements = [defaultdict(lambda: defaultdict(Counter)) for _ in samples]
    for n, (sample, result) in enumerate(zip(samples, measurements, strict=True)):
        tiles = native_tiles(sample)
        origins = {tuple(tile["position"]): p for p, tile in tiles.items()}
        captured = sample.get("coverage", {})
        for key in ("items", "deferred_spawns", "monsters", "vehicles"):
            if key in sample and captured.get(key) != "unavailable":
                coverage[key].append(n)
        for p, tile in tiles.items():
            stats = result[room(p)]
            stats["cells"]["passable"] += bool(tile.get("passable"))
            for kind, ident in (("terrain", tile["terrain"]), ("furniture", tile.get("furniture"))):
                if ident and ident != "f_null" and OPERATIONAL_ROLES.intersection(
                    metadata(kind, ident).get("roles", ()),
                ):
                    stats["installed_equipment"][ident] += 1
        for key in ("items", "deferred_spawns", "monsters", "vehicles"):
            if n not in coverage[key]:
                continue
            for row in sample[key]:
                if (p := origins.get(tuple(row["position"]))) is None or not (ident := row.get("id")):
                    continue
                stats = result[room(p)]
                count = row.get("count", 1)
                if key == "items":
                    matched = [(category, target) for kind, name, category, target in stock.get(p, ())
                               if ident in members(kind, name)]
                    categories = {category for category, _ in matched}
                    category = (next(iter(categories)) if len(categories) == 1 else
                                "unclassified" if categories else _stock_category(metadata("item", ident)))
                    stats[category][ident] += count
                    stats["item_quantities"][category] += max(0, row.get("charges", 0))
                    if len(matched) == 1 and category == "signature_reward":
                        _, target = matched[0]
                        rewards[target]["counts"][n] += count
                    if n == 0 and category != "unclassified":
                        markers = rooms.setdefault(room(p), {}).setdefault("markers", [])
                        mark = {"at": p, "kind": category, "id": ident}
                        if len(markers) < 12 and mark not in markers:
                            markers.append(mark)
                elif key == "deferred_spawns":
                    group = row.get("group")
                    exact = group or ident
                    explicit = any(entry["id"] == exact for entry in authored.get(p, ()))
                    implicit = any(name == exact for _, name in automatic.get(p, ()))
                    origin = ("ambiguous" if explicit and implicit else "authored" if explicit else
                              "site_allocation" if implicit else "unattributed")
                    stats["spawn_source"][origin] += count
                    stats[key][ident] += count
                    if n == 0:
                        markers = rooms.setdefault(room(p), {}).setdefault("markers", [])
                        mark = {"at": p, "kind": "deferred_spawn", "id": ident}
                        if len(markers) < 12 and mark not in markers:
                            markers.append(mark)
                else:
                    stats[key][ident] += count

    def distribution(name, key, bucket, indexes):
        counts = Counter()
        for i in indexes:
            counts.update(measurements[i][name][bucket])
        return {"total": _distribution([sum(measurements[i][name][bucket].values()) for i in indexes]),
                "variety": len(counts),
                key: {ident: _distribution([measurements[i][name][bucket][ident] for i in indexes])
                      for ident, _ in counts.most_common(8)}}

    if any(ROOM_OUTSIDE in result for result in measurements):
        rooms.setdefault(ROOM_OUTSIDE, {})
    for name, report in rooms.items():
        report["loot"] = {category: distribution(name, "items", category, coverage["items"])
                          for category in ("signature_reward", "specialist_equipment", "supplies", "clutter", "unclassified")}
        for category, bag in report["loot"].items():
            bag["charges"] = _distribution([measurements[i][name]["item_quantities"][category]
                                            for i in coverage["items"]])
        report["installed_equipment"] = distribution(name, "ids", "installed_equipment", range(len(samples)))
        report["vehicles"] = distribution(name, "ids", "vehicles", coverage["vehicles"])
        report["observed_deferred_spawns"] = distribution(name, "ids", "deferred_spawns", coverage["deferred_spawns"])
        report["observed_live_monsters"] = distribution(name, "ids", "monsters", coverage["monsters"])
        report["spawn_density_per_100_passable_tiles"] = _distribution([
            100 * sum(measurements[i][name]["deferred_spawns"].values()) / measurements[i][name]["cells"]["passable"]
            for i in coverage["deferred_spawns"] if measurements[i][name]["cells"]["passable"]
        ])
        report["spawn_source"] = distribution(name, "sources", "spawn_source", coverage["deferred_spawns"])

    access = defaultdict(list)
    if rewards and site.design_summary:
        for route in reward_paths(site):
            access[route["target"]].append(route)
    for (name, _, target), reward in rewards.items():
        sightings = reward.pop("counts")
        rooms[name].setdefault("signature_rewards", []).append({
            **reward, "matching_items_at_target": _distribution([sightings[i] for i in coverage["items"]]),
            "access": access[target],
        })
    regional = ("not simulated by content-only samples" if all(
        sample["generation"].get("runtime") == "content-only" for sample in samples
    ) else "not distinguishable from other native spawns in these captures")
    contract = site.design_summary or {}
    context = contract.get("placement_context")
    regional_settings = site.sketch.repo.definitions.get("region_settings", {}).get("default", {})
    contexts = regional_settings.get("omt_population", {}).get("contexts", {})
    return {
        "samples": [{k: sample["generation"][k] for k in ("seed", "rotation")} for sample in samples],
        "coverage": {**dict(coverage), "regional_population": regional},
        "regional_population": {"context": context, "default_profile": contexts.get(context), "observations": regional},
        "automatic_site_population": contract.get("additional_population", []),
        "rooms": rooms,
        "notes": [
            "Coverage lists zero-based sample indices. No covered sample means missing evidence, not zero spawns or items.",
            "A loot category is inferred from the item's catalog or a matching authored stock source at its tile.",
            "Matching reward items at a target are observations, not guaranteed provenance or successful player access.",
            "Deferred spawns are stored requests. Live encounters, movement and lock behavior require gameplay checks.",
        ],
    }


def review_digest(report):
    """Bound the review prompt while retaining coverage and vocabulary per room."""
    if not report:
        return {"availability": "No multi-sample review was recorded for this revision."}
    rooms = {}
    for name, row in report["rooms"].items():
        density = row["spawn_density_per_100_passable_tiles"]
        rooms[name] = {
            "loot": {category: bucket["total"] for category, bucket in row["loot"].items()
                     if bucket["total"]["max"] or category == "signature_reward"},
            "signature_targets": [[target["id"], target["at"], target["matching_items_at_target"],
                                   target["access"]] for target in row.get("signature_rewards", ())],
            "equipment": list(row["installed_equipment"]["ids"])[:4],
            "encounters": {"authored": [entry["id"] for entry in row.get("authored_encounters", ())],
                           "stored": row["observed_deferred_spawns"]["total"],
                           "variety": row["observed_deferred_spawns"]["variety"],
                           "common": list(row["observed_deferred_spawns"]["ids"])[:4],
                           "source": row["spawn_source"]["sources"],
                           "density": [density["min"], density["max"]]},
        }
    return {**report, "rooms": rooms}


def population_allocation(site):
    return [{**row, "eligible_because": site.population_sources[tuple(row["omt"])]}
            for row in site.design_summary["additional_population"]]


def requirement_coverage(site):
    coverage = {"location": site.design_summary["location_stock_coverage"], "by_space": {}}
    for space, activities in site.design_summary["activity_coverage"].items():
        if rules := {act: result["required_stock"] for act, result in activities.items() if result["required_stock"]}:
            coverage["by_space"][space] = rules
    return coverage


class Choices:
    @classmethod
    def for_site(cls, site):
        return cls(site.sketch.repo, {
            "function": site.contract["function"]["definition"],
            "difficulty": site.contract["difficulty"]["definition"],
            "activities": [row["definition"] for row in site.contract["activities"]],
        })

    def __init__(self, repo, contract, preferences=None):
        self.repo = repo
        self.preferences = preferences or Preferences(contract)
        self.index = repo.design
        self.tiles = repo.tile_catalog
        self.function = contract["function"]
        self.difficulty = contract["difficulty"]
        self.activities = {spec["id"]: spec for spec in contract["activities"]}
        groups = {ident: self.index.metadata("item_group", ident) for ident in sorted(self.index.public["item_group"])}
        # Only implicitly propose normally placed stock. Discovery can find authorized restricted stock.
        self.groups = {ident: meta for ident, meta in groups.items() if meta.get("placement") == "normal"}
        self.restricted = {ident: meta for ident, meta in groups.items() if meta.get("placement") == "restricted"
                           and self.function.get("id") in meta.get("location_functions", ())}
        self.reward_sources = set(self.function.get("primary_reward_activities", self.activities))
        tier = self.difficulty["primary_reward_tier"]
        self.tiered_groups = {ident: meta for ident, meta in groups.items() if meta.get("reward_tier") == tier}
        self._encounter_cache = {}

    @cached_property
    def palette_tiles(self):
        return {
            kind: {ident: meta for ident, meta in self.index.context_tiles(
                kind, self.function["placement_context"], normal_only=True,
            ) if ident in self.tiles}
            for kind in ("furniture", "terrain")
        }

    @cached_property
    def fixtures(self):
        # Only bounded shortlists may reach outside the setting.
        return {kind: {ident: meta for ident, meta in self.index.declared_tiles(kind)
                       if ident in self.tiles and meta["placement"] == "normal"}
                for kind in ("furniture", "terrain")}

    def _preferred(self, matches, activity):
        def priority(ident):
            kind = self.tiles[ident]["layer"]
            meta = self.fixtures[kind][ident]
            contexts = meta["contexts"]
            return (self.function["placement_context"] not in contexts, "universal" not in contexts,
                    self.preferences.asset(meta, activity), ident)

        return sorted(matches, key=priority)

    def physical_assets(self, activities, *, optional):
        result = {}
        for activity in sorted(activities):
            choices = {}
            for role in physical_roles(self.activities[activity], optional=optional):
                matches = [ident for kind, ids in self.fixtures.items() for ident, meta in ids.items()
                           if role in meta["roles"] and self.index.suitable(kind, ident, activity=activity, role=role)]
                if matches:
                    choices[role] = self._preferred(matches, activity)[:4]
            if choices:
                result[activity] = choices
        return result

    def equipment_options(self, activities):
        options = []
        for ident, meta in self.index.declared_tiles("vehicle"):
            if meta["placement"] != "normal" or not meta["roles"] or not self.repo.vehicle_footprints.get(ident):
                continue
            uses = sorted(a for a in activities if self.index.suitable("vehicle", ident, activity=a))
            if uses:
                options.append({**settings.equipment_option(self.repo, ident), "activities": uses})
        options.sort(key=lambda option: self.preferences.asset(option["design"]))
        return options[:12]

    def furnishing_palette(self, activities=None):
        """Use the whole setting for property design. Narrow room queries by physical capability."""
        supported = None if activities is None else {
            role for name in activities for role in physical_roles(self.activities[name])
        }
        entries = []
        for ident, meta in self.palette_tiles["furniture"].items():
            roles = meta["roles"]
            if supported is None or supported.intersection(roles):
                entries.append((", ".join(sorted(roles)) or "details", ident, meta))
        return _palette(self.tiles, entries)

    def growing_assets(self, activities):
        if not any("planting_bed" in physical_roles(self.activities[a]) for a in activities):
            return None
        # Seed guidance also covers existing planted states outside the normal palette.
        assets = [ident for ident, meta in self.index.context_tiles("furniture", self.function["placement_context"])
                  if meta["placement"] in {"normal", "variant"} and "PLANT" in self.tiles.get(ident, {}).get("flags", ())]
        if not assets:
            return None
        seeds = [ident for ident in sorted(self.index.public["item"])
                 if any("seed_data" in row["definition"] for row in self.index.ancestry("item", ident))]
        return {"require_native_plant": assets[:16], "seed_examples": seeds[:24]}

    def stock_groups(self, activities):
        return [ident for ident in self.groups if self.index.stock_eligible(
            ident, activities, function=self.function["id"],
        )]

    def primary(self, ident, activities):
        return ident in self.tiered_groups and bool(
            self.reward_sources.intersection(activities, self.tiered_groups[ident]["activities"])
        )

    def primary_rewards(self, activities, current, *, performed=None):
        result = {act: {"exact_items": []} for act in sorted(self.reward_sources.intersection(activities))}
        exact_activities = result.keys() if performed is None else result.keys() & performed
        prioritized = {row["id"] for row in current}
        groups = sorted(self.tiered_groups, key=lambda ident: (ident not in prioritized, ident))
        for act, options in result.items():
            matches = [ident for ident in groups if act in self.tiered_groups[ident]["activities"]
                       and self.index.stock_eligible(ident, (act,), function=self.function["id"], allow_restricted=True)]
            for placement, key in (("normal", "normal_item_groups"), ("restricted", "restricted_item_groups")):
                ids = [ident for ident in matches if self.tiered_groups[ident]["placement"] == placement]
                options[key] = ids[:6]
                options["matching_" + key] = len(ids)
            options["matching_exact_items"] = 0
        for ident in sorted(self.index.public["item"], key=lambda ident: (ident not in prioritized, ident)):
            meta = self.index.metadata("item", ident)
            if meta.get("reward_tier") == self.difficulty["primary_reward_tier"]:
                for act in exact_activities & set(meta.get("activities", ())):
                    options = result[act]
                    options["matching_exact_items"] += 1
                    if len(options["exact_items"]) < 6:
                        options["exact_items"].append(ident)
        return result

    def stock_roles(self, activities, *, performing=(), optional=False):
        roles = dict.fromkeys(role for act in activities for rule in self.activities[act]["required_stock_roles"]
                              if rule["scope"] == "location" or act in performing for role in rule["any_of"])
        if optional:
            roles.update(dict.fromkeys(role for act in activities for role in self.activities[act]["suitable_stock_roles"]))
        return roles

    def stock_fixtures(self, activities):
        """Show which furniture can host required stock or the primary reward before fitting."""
        result = {}
        for activity in sorted(activities):
            groups = {g: self.groups[g] for g in self.stock_groups((activity,))}
            groups.update(self.restricted)
            roles = self.stock_roles((activity,), performing=(activity,))
            for role in (*roles, "primary_reward"):
                usable = [meta for ident, meta in groups.items() if activity in meta["activities"]
                          and (self.primary(ident, (activity,)) if role == "primary_reward" else role in meta["roles"])]
                if not usable:
                    continue
                surfaces = {r for group in usable for r in group.get("storage_roles", ())}
                matches = [ident for ident, meta in self.fixtures["furniture"].items()
                           if surfaces.intersection(meta["roles"])
                           and stock_surface("furniture", self.tiles[ident]["flags"])]
                if matches:
                    result.setdefault(activity, {})[role] = self._preferred(matches, activity)[:5]
        return result

    def surface_options(self, site, focus, assets):
        """Offer eligible stock for possible surfaces before choosing any furniture."""
        options = {}
        for _, level in site.plan.levels():
            for space in level.spaces:
                if space.name not in focus:
                    continue
                activities = (*space.activities, *space.supports)
                groups = [g for g in self.stock_groups(activities) if not self.primary(g, activities)]
                for asset in sorted({a for act in activities for ids in assets.get(act, {}).values() for a in ids}):
                    if asset not in self.fixtures["furniture"] or not stock_surface(
                        "furniture", self.tiles[asset]["flags"],
                    ):
                        continue
                    eligible = [g for g in groups if self.index.compatible(
                        asset, g, activities, function=self.function["id"])]
                    if eligible:
                        options.setdefault(space.name, {})[asset] = eligible[:3]
                        if len(options[space.name]) == 6:
                            break
        return options

    def detail_groups(self, site, focus):
        """Only advertise a small number of already compatible groups on local surfaces."""
        options = {}
        for name, room in self.stock(site).items():
            if name not in focus:
                continue
            for target in room["targets"]:
                if not target["furnishing"] or not target["unstocked_xy"]:
                    continue
                asset = target["asset"]
                choices = room["groups_by_asset"][asset]
                groups = list(dict.fromkeys(g for role, ids in choices.items() if isinstance(ids, list)
                                            and role not in {"primary_reward", "restricted_primary_reward"} for g in ids))
                if groups:
                    options.setdefault(name, {})[asset] = groups[:3]
        return options

    def stock_candidates(self, site):
        """Join realized, stockable cells to the same eligibility checks used during construction."""
        targets = defaultdict(set)
        nested = set().union(*(site.installations[s.model_dump_json()] for s in site.plan.nested))
        for spec in site.plan.arrangements:
            for instance in site.furnishings.instances[spec.name].values():
                for asset, cells in instance.items():
                    targets[spec.space, "furniture", asset, spec.name].update(
                        p for p in cells if furniture_stock_tile(site, p)
                    )
        # Already placed surfaces remain valid stock targets even when found outside the palette.
        terrain_hosts = {ident for ident in self.index.public["terrain"]
                         if self.index.metadata("terrain", ident).get("roles")}
        for point, space in site.space_at.items():
            tile = site.sketch.cells[point]
            if (point not in nested and point not in site.equipment_cells and tile.furniture is None
                    and tile.terrain in terrain_hosts and stock_surface("terrain", item_flags(site.sketch, point))):
                targets[space, "terrain", tile.terrain, None].add(point)

        spaces = {spec.name: spec for _, level in site.plan.levels() for spec in level.spaces}

        @cache
        def eligible(space, kind, asset):
            spec = spaces[space]
            activities = (*spec.activities, *spec.supports)
            groups = [ident for ident in self.stock_groups(activities) if self.index.compatible(
                asset, ident, activities, kind=kind, function=self.function["id"],
            )]
            return groups

        return {key: (cells, eligible(*key[:3])) for key, cells in sorted(targets.items()) if cells}

    def stock(self, site, observed=None):
        occupied = set(site.plan.stocking.empty)
        for spec, op in site.population_operations:
            if isinstance(spec, GroupStock):
                occupied.update(placement_cells(op))
            elif isinstance(spec, ExactItem):
                occupied.add(op[0])
        spaces = {spec.name: spec for _, level in site.plan.levels() for spec in level.spaces}

        def stock_choices(space, kind, asset, groups):
            spec = spaces[space]
            activities = (*spec.activities, *spec.supports)
            if observed and kind == "furniture":
                groups = groups.copy()
                groups.sort(key=lambda group: -observed.get((asset, group), 0))
            choices = {}
            for role in self.stock_roles(activities, performing=spec.activities, optional=True):
                if matches := [ident for ident in groups if role in self.groups[ident]["roles"]]:
                    choices[role] = matches[:2]
            if rewards := [ident for ident in groups if self.primary(ident, activities)]:
                choices["primary_reward"] = rewards[:3]
            explicit = [ident for ident in self.restricted if self.index.compatible(
                asset, ident, activities, kind=kind, function=self.function["id"], allow_restricted=True,
            )]
            restricted = [ident for ident in explicit if self.primary(ident, activities)]
            if restricted:
                choices["restricted_primary_reward"] = restricted[:3]
            for key, options, catalog in (("required_groups_by_activity", groups, self.groups),
                                          ("restricted_groups_by_activity", explicit, self.restricted)):
                needed = {}
                for act in activities:
                    for role in self.stock_roles((act,), performing=spec.activities):
                        if matches := [g for g in options if role in catalog[g]["roles"]
                                       and act in catalog[g]["activities"]]:
                            needed.setdefault(act, {})[role] = matches[:3]
                if needed:
                    choices[key] = needed
            return choices

        result = {}
        for (space, kind, asset, furnishing), (cells, groups) in self.stock_candidates(site).items():
            if not cells or not (choices := stock_choices(space, kind, asset, groups)):
                continue
            room = result.setdefault(space, {"targets": [], "groups_by_asset": {}})
            free = sorted(cells - occupied)
            # Points are absolute floor coordinates and can be passed directly to Stock.at.
            room["targets"].append({"asset": asset, "furnishing": furnishing, "cells": len(cells),
                                    "unstocked_xy": [p[:2] for p in free[:6]]})
            room["groups_by_asset"][asset] = choices
        return result

    def _encounter_exclusion(self, group, activities):
        return encounter_group_exclusion(self.index, group, self.function, self.difficulty["id"], activities)

    def _ranked_encounters(self, activities):
        if activities in self._encounter_cache:
            return self._encounter_cache[activities]
        matches = []
        active = set(activities)
        for group in self.index.public["monstergroup"]:
            if self._encounter_exclusion(group, activities) is None:
                meta = self.index.metadata("monstergroup", group)
                matches.append({"id": group, "matching_activities": sorted(active.intersection(meta.get("activities", ()))),
                                "minimum_difficulty": meta["minimum_difficulty"]})
        result = sorted(matches, key=lambda row: (-len(row["matching_activities"]), row["id"]))
        self._encounter_cache[activities] = result
        return result

    def design_coverage(self):
        """Flag catalog gaps while the author can still change the room program."""
        tier = self.difficulty["primary_reward_tier"]
        function = self.function
        result = {}
        if function.get("reward_policy") != "none":
            required = set(function["required_activities"])
            catalog = self.index.primary_reward_activities(
                function["id"], self.activities, function["placement_context"], tier,
            )
            result["signature_reward"] = {"tier": tier, "available_in_required_activities": sorted(required & catalog),
                                          "available_in_optional_activities": sorted(catalog - required),
                                          "mandatory": function.get("reward_policy", "required") == "required"}
        if "population_profile" in function:
            result["encounters"] = "This function uses its own population profile."
        elif "group" in self.difficulty.get("encounter_types", ()):
            coverage = {}
            for act in function["population_activities"]:
                rows = self._ranked_encounters((act,))
                coverage[act] = {"specialized_count": sum(bool(row["matching_activities"]) for row in rows),
                                 "eligible_count": len(rows), "examples": [row["id"] for row in rows[:3]]}
            result["defining_encounters"] = coverage
        return result

    def encounter_options(self, site, spaces=None, *, search="", group=None, offset=0, limit=6):
        """Describe the authored allowance and candidates for a concrete room."""
        allocated = {tuple(row["omt"]): row for row in site.design_summary["additional_population"]
                     if "automatic_range" in row}
        result, searched = {}, search.casefold()
        for z, level in site.plan.levels():
            for space in level.spaces:
                if spaces is not None and space.name not in spaces:
                    continue
                cells = site.sketch.regions[space.name]
                tiles = sorted({(x // OMT_SIZE, y // OMT_SIZE, z) for x, y, _ in cells})
                allowance = [{"omt": tile, "remaining_maximum": allocated[tile]["automatic_range"][1]}
                             for tile in tiles if tile in allocated]
                matches = self._ranked_encounters(tuple(sorted(space.activities))) if allowance else []
                selected = [row for row in matches if not searched or searched in row["id"].casefold()
                            or any(searched in tag for tag in row["matching_activities"])]
                result[space.name] = {
                    "eligible_count": len(matches), "remaining": allowance, "matches": selected[offset:offset + limit],
                    "next_offset": offset + limit if len(selected) > offset + limit else None,
                }
                if group is not None:
                    reason = self._encounter_exclusion(group, space.activities)
                    if "population_profile" in self.function:
                        reason = "this function uses its own population profile"
                    elif not allowance:
                        reason = "no eligible overmap tile crosses the room"
                    elif reason is None and not any(row["remaining_maximum"] for row in allowance):
                        reason = "the existing encounters use the room's allowance"
                    result[space.name]["group_lookup"] = {"id": group, "exclusion": reason}
        return result
