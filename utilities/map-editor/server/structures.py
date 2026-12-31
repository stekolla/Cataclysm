"""Discover native building parts and expand controlled openings in Construction."""

from collections import Counter, defaultdict
from itertools import groupby
from typing import Literal

from pydantic import Field

from .design import Model, Name, SpatialError, Tile, nearby
from .generation_content import DIRECTIONS
from .siting import Edge


class Gate(Model):
    control: Name
    jamb: Literal["low", "high"] = Field(description="Low is the west or north end of the span.")
    sides: list[Edge] = Field(min_length=1, max_length=2, description="Faces with a handle, perpendicular to span.")


def gates(repo, *, aliases=True):
    result = {}
    for ident, raw in repo.definitions.get("gate", {}).items():
        if raw.get("complex_shape") or repo.tile_catalog.get(ident, {}).get("examine_action") != "controls_gate":
            continue
        walls = raw["walls"]
        spec = {"door": raw["door"], "floor": raw["floor"], "walls": [walls] if isinstance(walls, str) else walls}
        names = raw.get("alias", [])
        names = [names] if isinstance(names, str) else names
        if names:
            spec["aliases"] = names
        result[ident] = spec
        if aliases:
            for name in names:
                if repo.tile_catalog.get(name, {}).get("examine_action") == "controls_gate":
                    result[name] = spec
    return result


def jambs(opening, span):
    dx, dy = (1, 0) if opening.axis == "ns" else (0, 1)
    x, y, z = span[0]
    u, v, _ = span[-1]
    return (x - dx, y - dy, z), (u + dx, v + dy, z)


def install(site, fixed):
    """Build handles against final wall materials. Never replace a post to force a fit."""
    controls = {}
    catalog = gates(site.sketch.repo)
    cells = site.sketch.cells
    for opening in site.opening_specs:
        gate = opening.gate
        if not gate:
            continue
        spec = catalog.get(gate.control)
        if not spec:
            raise SpatialError("opening", f"{opening.id}: choose a native gate control from {list(catalog)}.")
        if opening.terrain not in (spec["door"], spec["floor"]):
            raise SpatialError("opening", f"{opening.id}: use {spec['door']} closed or {spec['floor']} open.")
        span = site.openings[opening.id]
        posts = jambs(opening, span)
        for p in posts:
            if p not in site.boundaries or p in site.thresholds or cells[p].terrain not in spec["walls"]:
                raise SpatialError("opening", f"{opening.id}: frame the gate at {p} with one of {spec['walls']}.")
        x, y, z = posts[gate.jamb == "high"]
        for side in gate.sides:
            dx, dy = DIRECTIONS[side]
            if (opening.axis == "ns") != bool(dy):
                raise SpatialError("opening", f"{opening.id}: place handles across the opening axis {opening.axis}.")
            p = x + dx, y + dy, z
            site.require_owned(p)
            if p in fixed or p in site.boundaries or not site.walkable(p):
                raise SpatialError("opening", f"{opening.id}: move the control off the obstruction at {p}.")
            fixed.add(p)
            cells[p] = Tile(terrain=gate.control)
            controls[p] = opening.id
    return controls


def check_controls(site):
    """Match the straight-run search in gates::toggle_gate, including unintended adjacent runs."""
    if not site.controls:
        return
    catalog = gates(site.sketch.repo)
    cells = site.sketch.cells
    for p, name in site.controls.items():
        spec = catalog[cells[p].terrain]
        states = {spec["door"], spec["floor"]}
        affected = set()
        for post in nearby(p):
            if post not in cells or cells[post].terrain not in spec["walls"]:
                continue
            for q in nearby(post):
                if q == p:
                    continue
                dx, dy = q[0] - post[0], q[1] - post[1]
                while q in cells and cells[q].terrain in states:
                    affected.add(q)
                    q = q[0] + dx, q[1] + dy, q[2]
        if affected != set(site.openings[name]):
            raise SpatialError("opening", f"Control {p} must operate only {name}. Check neighboring walls and "
                               f"door/floor runs at {min(affected.symmetric_difference(site.openings[name]))}.")


Family = Literal["walls", "windows", "doors", "gates", "perimeter", "vertical", "roof", "floor",
                 "outside", "security", "services", "interior"]


class Examples:
    def __init__(self):
        self.documents = {}

    def observe(self, repo, doc):
        """Find straight runs with actual end materials, counting each preview once."""
        rows = doc["cells"]
        assets = {a for row in rows for c in row for a in (c["terrain"], c["furniture"])
                  if a and a in repo.tile_catalog}
        neighbors = set()
        seen = set()
        for line in (*rows, *zip(*rows)):
            pieces = [(key, sum(1 for _ in cells)) for key, cells in groupby(line, lambda c: c["terrain"])]
            for (a, _), (b, _) in zip(pieces, pieces[1:]):
                if a in assets and b in assets:
                    neighbors.add(tuple(sorted((a, b))))
            for (left, _), (middle, length), (right, _) in zip(pieces, pieces[1:], pieces[2:]):
                if any(a not in repo.tile_catalog for a in (left, middle, right)):
                    continue
                kind = repo.structural_families[middle]
                if kind not in {"windows", "doors", "gates", "vertical"}:
                    continue
                if not all(repo.structural_families[a] in {"walls", "windows", "perimeter", "gates"}
                           for a in (left, right)):
                    continue
                example = left, middle, length, right
                seen.add(example)
        source = doc.get("id", "preview")
        self.documents[doc.get("key", source)] = (source, assets, seen, neighbors)


def documents(observations):
    return {key: record for obs in observations.values() for key, record in obs.structures.documents.items()}


def profile(repo, observations):
    """Bound the default context independently of the number of related OMTs."""
    appearances, frequencies, sources = Counter(), Counter(), {}
    docs = documents(observations)
    for source, assets, seen, _ in docs.values():
        appearances.update(sorted(assets))
        frequencies.update(sorted(seen))
        for pattern in seen:
            sources.setdefault(pattern, source)
    palette = defaultdict(list)
    for ident, _ in appearances.most_common():
        kind = repo.structural_families[ident]
        if (kind != "interior" and not ident.startswith("t_region_") and len(palette[kind]) < 4
                and repo.design.metadata(repo.tile_catalog[ident]["layer"], ident).get("placement") != "internal"):
            palette[kind].append(ident)
    spans = []
    shown = set()
    for pattern, count in frequencies.most_common():
        if pattern[1] in shown:
            continue
        shown.add(pattern[1])
        spans.append([*pattern, count, sources[pattern]])
        if len(spans) == 8:
            break
    return {"previews": len(docs), "palette": dict(palette), "framed_runs": spans,
            "gate_definitions": gates(repo, aliases=False)}


class Search(Model):
    family: Family
    query: str = Field(default="", max_length=80)
    offset: int = Field(default=0, ge=0)


def mechanics(tile):
    data = {k: tile[k] for k in ("open", "close", "roof", "curtain_transform", "coverage", "trap",
                                "examine_action", "transforms_into", "emits", "connect_groups") if tile.get(k)}
    for key in ("bash", "deconstruct"):
        change = tile.get(key)
        if isinstance(change, dict):
            data[key] = {k: change[k] for k in ("ter_set", "furn_set", "str_min", "str_max") if k in change}
    return data


def search(repo, request, observations):
    terms = request.query.lower().replace("_", " ").split()
    count = Counter()
    adjacent = defaultdict(Counter)
    sources = {}
    for source, assets, _, neighbors in documents(observations).values():
        count.update(assets)
        for a in assets:
            sources.setdefault(a, source)
        for a, b in sorted(neighbors):
            adjacent[a][b] += 1
            adjacent[b][a] += 1
    matches = []
    for ident, kind in repo.structural_families.items():
        tile = repo.tile_catalog[ident]
        secured = request.family == "security" and {"LOCKED", "ALARMED"}.intersection(tile["flags"])
        if kind != request.family and not secured:
            continue
        if ident in {"t_null", "f_null"} or repo.design.metadata(tile["layer"], ident).get("placement") == "internal":
            continue
        labels = (ident, tile["name"], tile["description"], tile["//design"].get("description", ""), *tile["flags"])
        text = " ".join(labels).lower().replace("_", " ")
        if tile.get("examine_action") == "controls_gate":
            text += " gate control winch vehicle garage bay"
        if all(term in text for term in terms):
            matches.append(ident)
    matches.sort(key=lambda k: (k != request.query, -count[k], k))
    results = {}
    for ident in matches[request.offset:request.offset + 10]:
        t = repo.tile_catalog[ident]
        results[ident] = {"name": t["name"], "previews": count[ident], "flags": t["flags"],
                          **{k: t[k] for k in ("move_cost", "move_cost_mod") if k in t}, **mechanics(t)}
        if ident in sources:
            results[ident]["example"] = sources[ident]
        if adjacent[ident]:
            results[ident]["adjacent_terrain"] = adjacent[ident].most_common(4)
    return {"matches": results, "total": len(matches),
            **({"gates": gates(repo, aliases=False)} if request.family == "gates" else {})}


def manual_gate_floor(repo, ident):
    """A manually operated fence leaf must have a reversible native transition."""
    tile = repo.tile_catalog[ident]
    if repo.structural_families.get(ident) != "gates":
        return None
    closed = tile.get("close", ident)
    leaf = repo.tile_catalog.get(closed, {})
    opened = leaf.get("open")
    if (opened and repo.tile_catalog.get(opened, {}).get("close") == closed
            and not {"LOCKED", "OPENCLOSE_INSIDE", "WINDOW"}.intersection(leaf.get("flags", ()))):
        return opened
    return None


def operation(site, opening):
    repo = site.sketch.repo
    tile = repo.tile_catalog[opening.terrain]
    flags = set(tile.get("flags", ()))
    if opening.gate:
        spec = gates(repo)[opening.gate.control]
        return {"state": "controlled_closed" if opening.terrain == spec["door"] else "controlled_open",
                "control": opening.gate.control, "sides": opening.gate.sides,
                "handles": [p for p, name in site.controls.items() if name == opening.id]}
    if "LOCKED" in flags:
        state = "locked"
    elif tile.get("open"):
        state = "inside_only" if "OPENCLOSE_INSIDE" in flags else "manual_closed"
    elif tile.get("close"):
        state = "manual_open"
    elif "DOOR" in flags or opening.terrain in {"t_door_metal_locked_o", "t_palisade_gate_o"}:
        state = "no_verified_control"
    elif opening.passage:
        state = opening.passage
    else:
        state = "wide_gap" if len(site.openings[opening.id]) >= 3 else "gap"
    result = {"state": state}
    if "ALARMED" in flags:
        result["alarmed"] = True
    if state.startswith("manual_") and len(site.openings[opening.id]) > 1:
        result["independent_leaves"] = len(site.openings[opening.id])
    return result


def check_vehicle_doors(site, prior):
    """Detect adjoining personnel leaves used as one vehicle opening."""
    vehicle_work = {"freight_handling", "freight_storage", "mechanical_assembly", "vehicle_service"}
    vehicle_spaces = {space.name for _, level in site.plan.levels() for space in level.spaces
                      if vehicle_work.intersection(space.activities)}
    drive_openings = {access.opening for access in site.plan.access if access.mode in {"vehicular", "shared"}}
    repo = site.sketch.repo
    cells = site.sketch.cells
    exterior_ground = {ident for ident, tile in repo.tile_catalog.items()
                       if "outdoor_ground" in tile.get("//design", {}).get("roles", ())}
    runs = defaultdict(dict)
    for z, level in site.plan.levels():
        for opening in level.openings:
            if opening.gate or repo.structural_families.get(opening.terrain) != "doors":
                continue
            span = site.openings[opening.id]
            if opening.id in drive_openings and prior.get((z, opening.id)) != opening:
                raise SpatialError("opening", f"{opening.id}: vehicle access through a building needs a "
                                   "controlled gate or a clear open bay.", opening=opening.id, position=span[0])
            faces = site.faces[opening.id]
            if z != 0 or vehicle_spaces.isdisjoint(faces):
                continue
            # A workshop can also have banks of staff doors on interior partitions.
            if not any(all(p not in cells or cells[p].terrain in exterior_ground for p in points)
                       for points in faces.values()):
                continue
            along = int(opening.axis == "ew")
            sides = frozenset(faces)
            for p in span:
                runs[along, p[1 - along], sides][p[along]] = opening

    for (along, cross, _), leaves in runs.items():
        for _, consecutive in groupby(enumerate(sorted(leaves)), lambda pair: pair[1] - pair[0]):
            span = [index for _, index in consecutive]
            if len(span) < 3 or all(prior.get((0, leaves[index].id)) == leaves[index] for index in span):
                continue
            start = (cross, span[0], 0) if along else (span[0], cross, 0)
            end = (cross, span[-1], 0) if along else (span[-1], cross, 0)
            raise SpatialError("opening", f"Individual doors at {start} through {end} form a vehicle bay. "
                               "Use one explicit opening with a native gate control and compatible jambs, "
                               "or specify a deliberate clear open bay.", position=start, footprint=[start, end])


def check_intent(site, previous):
    """Apply authoring requirements only to new or changed agent openings."""
    prior = {(z, o.id): o for z, level in previous.levels() for o in level.openings} if previous else {}
    for z, level in site.plan.levels():
        for opening in level.openings:
            if prior.get((z, opening.id)) == opening:
                continue
            state = operation(site, opening)["state"]
            if state == "wide_gap":
                raise SpatialError("opening", f"{opening.id}: specify passage (interior, uncovered, open_bay, "
                                   "damaged) for a deliberate gap or install a gate with a native control.")
            if state == "no_verified_control":
                raise SpatialError("opening", f"{opening.id}: no native manual transition. Supply a compatible "
                                   "gate control or choose an operable door.")
    check_vehicle_doors(site, prior)


def interfaces(site):
    """Surface possible omissions for review. Courts, breezeways and damaged walls can be intentional."""
    cells = site.sketch.cells
    repo = site.sketch.repo
    walls = {p for p in site.boundaries if p not in site.thresholds
             and repo.structural_families.get(cells[p].terrain) in {"walls", "windows", "perimeter"}}
    gaps = []
    for x, y, z in sorted(walls):
        for dx, dy in ((1, 0), (0, 1)):
            if (x - dx, y - dy, z) not in walls:
                continue
            gap = []
            u, v = x + dx, y + dy
            while (u, v, z) in cells and site.walkable((u, v, z)):
                gap.append((u, v, z))
                u, v = u + dx, v + dy
            if len(gap) < 3 or (u, v, z) not in walls or (u + dx, v + dy, z) not in walls:
                continue
            if all(site.walkable((a + sign * dy, b + sign * dx, z)) for a, b, _ in gap for sign in (-1, 1)):
                gaps.append([gap[0], gap[-1]])

    # iexamine::cardreader unlocks connected metal doors from every seed in a 7x7 square.
    # Special readers, consoles and Lua interactions are deliberately not inferred.
    readers, loose = [], []
    targets = {p: name for name, span in site.openings.items() for p in span}
    for (x, y, z), tile in cells.items():
        action = repo.tile_catalog[tile.terrain].get("examine_action")
        if action == "controls_gate" and (x, y, z) not in site.controls:
            loose.append((x, y, z))
        if action != "cardreader":
            continue
        stack = [(u, v, z) for u in range(x - 3, x + 4) for v in range(y - 3, y + 4)]
        affected = set()
        while stack:
            p = stack.pop()
            if p not in affected and p in cells and cells[p].terrain == "t_door_metal_locked":
                affected.add(p)
                stack.extend(nearby(p))
        names = sorted({targets[p] for p in affected if p in targets})
        readers.append({"at": (x, y, z), "terrain": tile.terrain, "unlockable_cells": len(affected),
                        "openings": names, "also_changes_gate": [n for n in names if site.opening_by_id[n].gate]})
    return {k: records[:8] for k, records in (("undeclared_clear_spans", gaps),
            ("unverified_handles", loose), ("card_readers", readers)) if records}
