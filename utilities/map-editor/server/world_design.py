"""Compile overmap-scale drafts using native network terrain and mutable-special rules."""

import json
import re
from collections import Counter, defaultdict
from copy import deepcopy
from pathlib import Path
from typing import Annotated, Literal

from pydantic import Field, StrictInt

from .design import Model, Name, OMT_SIZE, SpatialError, nearby, reachable_points
from .generation_content import ContentID, native_tiles, validate_content
from .repository import ConflictError


class WorldPlan(Model):
    kind: Literal["world-plan"]
    template: Name
    extend: dict[Name, Annotated[StrictInt, Field(ge=1, le=6)]] = Field(default_factory=dict)
    require_existing: list[Name] = Field(default_factory=list)
    shared: dict[Name, StrictInt] = Field(default_factory=dict)
    weights: dict[Name, Annotated[StrictInt, Field(ge=1, le=10000)]] = Field(default_factory=dict)
    min_city_distance: StrictInt | None = Field(default=None, ge=0, le=180)


class Preview(Model):
    id: ContentID
    plan: WorldPlan
    seed: StrictInt = Field(ge=1, le=2147483647)
    rotation: Literal[0, 90, 180, 270] = 0


def layouts(kind):
    return json.loads(Path(__file__).with_name(f"{kind}_layouts.json").read_text(encoding="utf-8"))


def source_layouts(repo, kind):
    for name, profile in layouts(kind).items():
        special = repo.definitions["overmap_special"].get(name)
        if special and (special.get("subtype") == "mutable") == (kind == "mutable"):
            yield name, profile, special


def weighted_rules(special):
    for index, phase in enumerate(special["phases"]):
        for rule in phase:
            if "weight" in rule:
                yield f"{index}/{rule.get('name') or rule.get('overmap')}", rule


def distance_range(special):
    # The native numeric_interval treats an inverted range as open-ended.
    low, high = special.get("city_distance", [0, -1])
    return [max(0, low), 180 if high < low else min(180, high)]


def words(value):
    return set(re.findall("[a-z0-9]+", value.lower())) - {
        "a", "an", "the", "with", "and", "of", "on", "in", "at", "to", "for", "into", "under", "through",
    }


def catalog(repo, query="", *, suggest=False):
    """Return editable options separately from the ready-to-use minimal plan."""
    rows = []
    for name, template in layouts("network").items():
        ports = {p["connection"] for p in template["connections"]}
        rows.append({"plan": {"kind": "world-plan", "template": name}, "purpose": template["purpose"],
                     "connections": sorted(ports), "seams": len(template["seams"]),
                     "extend": sorted({p["connection"] for p in template["connections"]
                                       if extendable(template, p)})})
    for name, profile, special in source_layouts(repo, "terrain"):
        rows.append({"plan": {"kind": "world-plan", "template": name}, **profile,
                     "locations": special.get("locations"), "members": len(special["overmaps"]),
                     "city_distance": distance_range(special),
                     "rotate": special.get("rotate", True)})
    for name, profile, special in source_layouts(repo, "mutable"):
        rows.append({"plan": {"kind": "world-plan", "template": name}, **profile, "root": special["root"],
                     "pieces": sorted(special["overmaps"]), "shared": special.get("shared", {}),
                     "weights": {key: rule["weight"] for key, rule in weighted_rules(special)},
                     "locations": special.get("locations"), "population": special.get("spawns"),
                     "rotate": special.get("rotate", True)})
    terms = words(query)
    if not terms:
        return [] if query.strip() else rows

    def score(row):
        name = row["plan"]["template"].lower().replace("_", " ")
        matches = terms & (words(name) | words(row["purpose"]))
        full = words(name) <= terms
        if suggest and not full and len(matches) < 2:
            return ()
        return (name == query.lower().replace("_", " "), full, len(matches), len(terms & words(name)))

    return sorted((row for row in rows if any(score(row))), key=score, reverse=True)


def extendable(template, port):
    return next((part for part in template["overmaps"] if part["point"] == port["from"]
                 and part["overmap"].endswith(("_ns", "_ew"))), None)


def network(plan, template):
    template = deepcopy(template)
    seams = template.pop("seams")
    template.pop("purpose")
    available = {p["connection"] for p in template["connections"]}
    if (plan.shared or plan.weights or not set(plan.require_existing) <= available
            or not plan.extend.keys() <= available):
        raise ValueError("Select the network's declared connection types and approach options.")
    for port in template["connections"]:
        connection = port["connection"]
        if connection in plan.require_existing:
            port["existing"] = True
        if distance := plan.extend.get(connection):
            part = extendable(template, port)
            if not part:
                raise ValueError(f"Only straight approaches can be extended on {connection}.")
            existing = next(s for s in seams if part["point"] in (s["from"], s["to"]))
            step = [b - a for a, b in zip(port["from"], port["point"], strict=True)]
            for _ in range(distance):
                template["overmaps"].append({**part, "point": port["point"]})
                seams.append({**existing, "from": port["from"], "to": port["point"]})
                port["from"] = port["point"]
                port["point"] = [a + b for a, b in zip(port["point"], step, strict=True)]
    return {"occurrences": [1, 2], **template}, seams


def mutable(plan, source):
    """Narrow a source range or tune a phase. The native solver owns topology and closure."""
    if plan.extend or plan.require_existing:
        raise ValueError("Mutable pieces use their own joins and connections.")
    special = deepcopy(source)
    pieces = special["overmaps"]
    if special["root"] not in pieces:
        raise ValueError("Missing root piece.")
    joins = {entry if isinstance(entry, str) else entry["id"]: entry if isinstance(entry, str)
             else entry.get("opposite", entry["id"]) for entry in special["joins"]}
    if any(joins.get(opposite) != key for key, opposite in joins.items()):
        raise ValueError("Mutable joins require reciprocal opposites.")
    for name, piece in pieces.items():
        for edge in ("north", "south", "east", "west", "above", "below"):
            join = piece.get(edge)
            if join is not None and (join if isinstance(join, str) else join["id"]) not in joins:
                raise ValueError(f"Unknown join on {name} {edge}.")
    shared = special.get("shared", {})
    for name, value in plan.shared.items():
        bounds = shared.get(name)
        if not isinstance(bounds, list) or len(bounds) != 2 or not bounds[0] <= value <= bounds[1]:
            raise ValueError(f"Choose a value in the native range for {name!r}: {bounds}.")
        shared[name] = [value, value]
    for phase in special["phases"]:
        for rule in phase:
            if any(p["overmap"] not in pieces for p in rule.get("chunk", [rule])):
                raise ValueError("A mutable phase references an unknown piece.")
            if "scale" in rule and rule["scale"] not in shared:
                raise ValueError("A mutable phase references an unknown scale.")
    weights = dict(weighted_rules(special))
    for key, value in plan.weights.items():
        if key not in weights:
            raise ValueError(f"Unknown weighted phase/piece {key!r}.")
        weights[key]["weight"] = value
    return special, []


def compile_world(repo, plan, ident):
    path = repo._path(f"data/json/mapgen/generated_{ident}.json")
    if path.exists() or ident in repo.definitions["overmap_special"]:
        raise ConflictError(f"Location ID already exists: {ident}.")
    source = repo.definitions["overmap_special"].get(plan.template)
    if layout := layouts("network").get(plan.template):
        special, seams = network(plan, layout)
        owned = {tuple(p["point"]) for p in special["overmaps"]}
        if len(owned) != len(special["overmaps"]):
            raise ValueError("Overlapping network approaches.")
        for part in special["overmaps"]:
            if not set(part.get("locations", special["locations"])) <= repo.definitions["overmap_location"].keys():
                raise ValueError(f"Unknown placement for {part['overmap']}.")
        for port in special["connections"]:
            if (port["connection"] not in repo.definitions["overmap_connection"]
                    or tuple(port["from"]) not in owned or tuple(port["point"]) in owned
                    or tuple(port["point"]) not in nearby(tuple(port["from"]))):
                raise ValueError(f"Invalid external network endpoint {port}.")
        for seam in seams:
            a, b = tuple(seam["from"]), tuple(seam["to"])
            if (a not in owned or b not in owned or sum(abs(i-j) for i, j in zip(a, b, strict=True)) != 1):
                raise ValueError(f"Invalid network seam {seam}.")
    elif source and plan.template in layouts("mutable") and source.get("subtype") == "mutable":
        special, seams = mutable(plan, source)
    elif source and plan.template in layouts("terrain") and isinstance(source.get("overmaps"), list):
        if plan.extend or plan.require_existing or plan.shared or plan.weights:
            raise ValueError("Terrain layouts preserve the native footprint, links and population.")
        special, seams = deepcopy(source), []
    else:
        raise ValueError("Unknown world template. Select one from the world catalog.")
    if plan.min_city_distance is not None:
        low, high = distance_range(special)
        if not low <= plan.min_city_distance <= high:
            raise ValueError(f"Keep the minimum city distance in the native range {low}–{high}.")
        special["city_distance"] = [plan.min_city_distance, special.get("city_distance", [0, -1])[1]]
    special.update(type="overmap_special", id=ident)
    raw = (json.dumps([special], indent=2, ensure_ascii=False) + "\n").encode()
    return special, seams, {path: (None, raw)}


def seam_cells(a, b):
    dx, dy, dz = (j - i for i, j in zip(a, b, strict=True))
    for x in range(OMT_SIZE) if not dx else [OMT_SIZE - 1 if dx > 0 else 0]:
        for y in range(OMT_SIZE) if not dy else [OMT_SIZE - 1 if dy > 0 else 0]:
            px, py = a[0] * OMT_SIZE + x, a[1] * OMT_SIZE + y
            yield (px, py, a[2]), (px + dx, py + dy, a[2] + dz)


TRACK = {"t_railroad_track", "t_railroad_track_on_tie"}


def aligned(kind, lower, upper, vertical):
    first, second = lower["terrain"], upper["terrain"]
    if vertical:
        if kind == "road":
            return first in ("t_ramp_up_low", "t_ramp_up_high") and second == first.replace("_up_", "_down_")
        return (walkable(lower) and walkable(upper)
                and "up" in lower.get("vertical", ()) and "down" in upper.get("vertical", ()))
    if kind in ("rail", "subway"):
        return {first, second} <= TRACK
    if kind == "road":
        return all(t.startswith("t_pavement") for t in (first, second))
    if kind == "water":
        return all(t.startswith("t_water_moving_") for t in (first, second))
    raise ValueError(f"Unknown seam kind {kind}.")


def omt(p):
    return p[0] // OMT_SIZE, p[1] // OMT_SIZE, p[2]


def walkable(tile):
    return tile.get("passable") or tile.get("door") == "closed"


def check_network(tiles, seams):
    # Structural width and usable through-routes are separate. Vehicles can occupy pavement.
    routes = defaultdict(list)
    links = defaultdict(list)
    for seam in seams:
        a, b, kind = seam["from"], seam["to"], seam["kind"]
        vertical = a[2] != b[2]
        pairs = [(p, q) for p, q in seam_cells(a, b)
                 if p in tiles and q in tiles and aligned(kind, tiles[p], tiles[q], vertical)]
        if len(pairs) < seam["minimum"]:
            raise SpatialError("native_content", f"{kind} seam {a} to {b}: "
                               f"{len(pairs)} aligned squares, need {seam['minimum']}.")
        if vertical:
            if kind == "road":
                levels = Counter(tiles[p]["terrain"] for p, _ in pairs)
                if min(levels["t_ramp_up_low"], levels["t_ramp_up_high"]) < seam["minimum"] // 2:
                    raise SpatialError("native_content", "A road ramp needs both low and high transitions.")
            for p, q in pairs:
                links[p].append(q)
                links[q].append(p)
        routes[kind].append((seam, pairs))

    for kind, sections in routes.items():
        horizontal = [s for s, _ in sections if s["from"][2] == s["to"][2]]
        if not horizontal:
            continue
        axis = 0 if horizontal[0]["from"][0] != horizontal[0]["to"][0] else 1
        side = 1 - axis
        members = {tuple(s[key]) for s, _ in sections for key in ("from", "to")}
        points = {p for p in tiles if omt(p) in members}
        if kind in ("rail", "subway"):
            # All four rails must continue right through the crossing or each platform.
            lines = defaultdict(set)
            for p in points:
                if tiles[p]["terrain"] in TRACK:
                    lines[p[axis]].add(p[side])
            lo, hi = min(p[axis] for p in points), max(p[axis] for p in points)
            rails = set.intersection(*(lines[i] for i in range(lo, hi + 1)))
            if len(rails) < max(s["minimum"] for s in horizontal):
                raise SpatialError("native_content", f"Interrupted {kind} tracks inside the footprint.")
            if kind == "rail":
                continue
            clear = {p for p in points if walkable(tiles[p])}
        else:
            surface = {p for p in points if (
                tiles[p]["terrain"].startswith("t_water_moving_") if kind == "water" else
                tiles[p]["passable"] and (tiles[p]["terrain"].startswith(("t_pavement", "t_ramp_", "t_bridge"))
                                         or tiles[p]["terrain"] in TRACK))}
            # Keep at least three adjacent squares clear across each road or channel.
            dx, dy = side == 0, side == 1
            clear = {(x, y, z) for x, y, z in surface if (x - dx, y - dy, z) in surface
                     and (x + dx, y + dy, z) in surface}
        crossings = [{p for p, q in pairs if p in clear and q in clear} for _, pairs in sections]
        ends = {p for p in points if p[2] == 0} if kind == "subway" else points
        for end in (min, max):
            edge = end(p[axis] for p in ends)
            crossings.append({p for p in clear & ends if p[axis] == edge})
        starts = crossings[0].copy()
        while starts:
            connected = reachable_points(next(iter(starts)), clear.__contains__, links)
            if all(connected & edge for edge in crossings):
                break
            starts -= connected
        else:
            raise SpatialError("native_content", f"No continuous {kind} route through the generated site.")


def stair_links(tiles):
    # game::find_stairs prefers a direct match, then looks within that overmap tile.
    by_tile = defaultdict(list)
    for point, tile in tiles.items():
        if tile["terrain"].startswith("t_water"):
            continue
        for direction in tile.get("vertical", ()):
            by_tile[omt(point), direction].append(point)
    links = defaultdict(list)
    for ((x, y, z), direction), starts in by_tile.items():
        step = 1 if direction == "up" else -1
        ends = by_tile.get(((x, y, z + step), "down" if step == 1 else "up"))
        if ends:
            for p in starts:
                links[p].append(min(ends, key=lambda q: (p[0]-q[0])**2 + (p[1]-q[1])**2))
    return links


def check_stream(tiles):
    water = {p for p, tile in tiles.items() if tile["terrain"].startswith("t_water")}
    footprint = {omt(p) for p in tiles}
    # Native corner pieces paint diagonal water as well as straight channels.
    starts = {p for p in water if omt(p) == (0, 0, 0)}
    while starts:
        todo = [starts.pop()]
        reached = set()
        while todo:
            x, y, z = todo.pop()
            reached.add(omt((x, y, z)))
            for i in range(x - 1, x + 2):
                for j in range(y - 1, y + 2):
                    q = i, j, z
                    if q in water:
                        water.remove(q)
                        todo.append(q)
        if len(reached) >= 3 and reached == footprint:
            return {"water_segments": len(reached)}
        starts &= water
    raise SpatialError("native_content", "Water does not connect the stream entrance, bends and end.")


def check_terrain_layout(tiles, profile, links, items):
    for rule in profile["evidence"]:
        key = "terrain" if "terrain" in rule else "furniture"
        positions = {tuple(item["position"]) for item in items if item["id"] == rule.get("item")}
        count = sum(p[2] == rule["z"] and tile.get(key) in rule[key]
                    and ("item" not in rule or tuple(tile["position"]) in positions) for p, tile in tiles.items())
        if count < rule["minimum"]:
            raise SpatialError("native_content", f"Found {count} of {rule[key]} at z={rule['z']}, "
                               f"need {rule['minimum']}.")
    if profile["kind"] == "drop":
        if not any(tile["terrain"] == "t_open_air" and tiles.get((x, y, -1), {}).get("terrain")
                   in ("t_water_dp", "t_water_sh", "t_dirt") for (x, y, z), tile in tiles.items() if z == 0):
            raise SpatialError("native_content", "The shaft has no open drop to the basin below.")
    elif profile["kind"] in ("stair", "airlock", "diving") and len({p[2] for p in tiles}) > 1:
        if not any(p in links.get(q, ()) for p, ends in links.items() for q in ends):
            raise SpatialError("native_content", "No return passage between levels.")


def check_assembly(tiles, capture, profile):
    if profile["kind"] == "stream":
        return check_stream(tiles)
    links = stair_links(tiles)
    spawns = Counter()
    for row in capture.get("deferred_spawns", ()):
        spawns[row["id"]] += row["count"]
    result = {"paired_vertical_squares": sum(p in links.get(q, ()) for p, targets in links.items()
                                              for q in targets) // 2, "spawns": dict(spawns)}
    if "evidence" in profile:
        check_terrain_layout(tiles, profile, links, capture.get("items", ()))
        if profile.get("inhabitants"):
            result["observed_inhabitants"] = sorted(spawns.keys() & set(profile["inhabitants"]))
        result.update(physical_checks=len(profile["evidence"]), limitation=profile["limitation"])
        return result

    starts = {p for p in links if omt(p) == (0, 0, 0) and "down" in tiles[p].get("vertical", ())}
    for start in sorted(starts):
        connected = reachable_points(start, lambda p: walkable(tiles.get(p, {})), links)
        # A connected lab basement alone does not demonstrate access to the adjoining colony.
        passages = {p for p in connected if p[2] < 0 and tiles[p]["terrain"] == profile["passage"]}
        below = {omt(p) for p in passages}
        if not below:
            continue
        # Adjacent galleries can be separated by rock. Count only open edge crossings.
        edges = defaultdict(set)
        for p in passages:
            for q in nearby(p):
                if q in passages and omt(q) != omt(p):
                    edges[omt(p)].add(omt(q))
        branches = sum(len(neighbors) >= 3 for neighbors in edges.values())
        if profile["kind"] == "colony" and not branches:
            continue
        if profile["kind"] == "pit" and min(z for _, _, z in below) > min(p[2] for p in tiles):
            continue
        return {**result, "connected_underground": len(below), "branch_points": branches}
    raise SpatialError("native_content", "No route from the surface entrance through the required underground passages.")


def validate_world(repo, ident, special, seams, outputs, seeds, natural=False, *, template, rotation=None):
    observations = []
    first = None

    def verify(capture):
        nonlocal first
        tiles = native_tiles(capture)
        if seams:
            check_network(tiles, seams)
            summary = {"aligned_seams": len(seams)}
        else:
            profile = layouts("mutable" if special.get("subtype") == "mutable" else "terrain")[template]
            summary = check_assembly(tiles, capture, profile)
        first = first or capture
        observations.append({"seed": capture["generation"]["seed"], "rotation": capture["generation"]["rotation"],
                             "segments": len(capture["segments"]), **summary})

    samples = [(0, seed) for seed in seeds]
    if rotation is not None:
        if rotation and not special.get("rotate", True):
            raise ValueError("This special does not support rotation.")
        samples = [(rotation, seeds[0])]
    elif special.get("rotate", True):
        samples.extend((rotation, seeds[0]) for rotation in (90, 180, 270))
    _, evidence = validate_content(repo, ident, outputs, lambda: False, verify, find_naturally=natural, samples=samples)
    return evidence, observations, first
