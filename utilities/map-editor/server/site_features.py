"""Evaluate the built landscape before allocating any site-specific spawns."""

from itertools import islice

from .design import OMT_SIZE, SpatialError, nearby, reachable_points


def qualifying_cells(cells, minimum):
    remaining = cells.copy()
    while remaining:
        component = reachable_points(next(iter(remaining)), remaining.__contains__, {})
        remaining -= component
        if len(component) >= minimum:
            yield from component


def evaluate(site, function, eligible, missing):
    profile = function.get("population_profile", {})
    near = set(function.get("site_landmarks", profile.get("near", ())))
    cells = site.sketch.cells
    if function.get("vacant"):
        ground = function["site_requirements"][0]["any_of"]
        if (site.equipment_cells or site.parked_vehicles or site.parking_bays
                or any(p[2] or tile.furniture or tile.terrain not in ground for p, tile in cells.items())):
            missing.append("Vacant parcels require undeveloped ground throughout, without fixtures or vehicles.")
    coverage = []
    for rule in function["site_requirements"]:
        assets = set(rule["any_of"])
        matches = {p for p, tile in cells.items() if ("z" not in rule or p[2] == rule["z"])
                   and (tile.terrain in assets or tile.furniture in assets)}
        minimum = rule["minimum"]
        valid = set(qualifying_cells(matches, minimum)) if rule.get("contiguous") else matches
        complete = len(valid) >= minimum and len(matches) <= rule.get("maximum", len(matches))
        coverage.append({**rule, "count": len(matches), "qualifying": len(valid), "complete": complete})
        if not complete:
            missing.append(f"Unmet site requirement {rule} ({len(matches)} matching, {len(valid)} qualifying).")
        elif anchors := assets & near:
            for p in valid:
                tile = cells[p]
                if tile.terrain in anchors or tile.furniture in anchors:
                    x, y, z = p
                    eligible[x // OMT_SIZE, y // OMT_SIZE, z].add(p)
    if near and not site.plan.include_encounters:
        accessible = accessible_cells(site)
        if not eligible:
            missing.append("The habitat has no qualifying landmarks.")
        for omt, anchors in eligible.items():
            if not any(p in accessible or any(q in accessible for q in nearby(p)) for p in anchors):
                missing.append(f"No approach to the habitat in {omt}. Check entrances and connected stairs.")
        eligible.clear()
    return {"site_coverage": coverage, "reward_policy": function["reward_policy"],
            **({"population_profile": profile} if profile else {})}


def habitat_targets(site, anchors, radius, accessible):
    """Expand only through clear squares on the habitat floor and inside this OMT."""
    def safe(p):
        tile = site.sketch.cells.get(p)
        return tile and site.walkable(p) and not {
            "DESTROY_ITEM", "NO_FLOOR", "DEEP_WATER", "GOES_UP", "GOES_DOWN",
        }.intersection(site.sketch.repo.tile_catalog[tile.terrain].get("flags", ()))

    def distance_sq(p, q):
        return (p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2

    seen = set(anchors)
    frontier = seen
    center = tuple(sum(p[i] for p in anchors) / len(anchors) for i in (0, 1))
    selected = []
    for distance in range(radius + 1):
        candidates = {p for p in frontier if p in accessible and safe(p) and p not in site.sketch.reserved
                      and p not in site.access_points}
        while candidates:
            if not selected:
                p = min(candidates, key=lambda p: (distance_sq(p, center), p))
            else:
                p = max(candidates, key=lambda p: (min(distance_sq(p, q) for q in selected), p))
            selected.append(p)
            candidates.remove(p)
            yield p
        if distance < radius:
            frontier = {q for p in frontier for q in nearby(p) if q not in seen
                        and p[0] // OMT_SIZE == q[0] // OMT_SIZE and p[1] // OMT_SIZE == q[1] // OMT_SIZE
                        and safe(q)}
            seen.update(frontier)


def accessible_cells(site):
    starts = {p for access in site.plan.access for p in site.access_starts(access) if p[2] == 0}
    if not starts:
        # A space's own approach can be inside a sealed enclosure. Start outside the habitat.
        starts = {p for p in site.sketch.cells if p[2] == 0 and any(q not in site.sketch.cells for q in nearby(p))}
    accessible = set()

    def traversable(p):
        return (site.sketch.passable(p) and p not in site.equipment_cells and p not in site.parking_bays
                and "DESTROY_ITEM" not in site.sketch.repo.tile_catalog[site.sketch.cells[p].terrain].get("flags", ()))

    for start in starts:
        if start not in accessible:
            accessible.update(site.sketch.reachable(start, traversable))
    return accessible


def populate(site, function, eligible, missing):
    """Reserve exact inhabitants once per site. Keep group rolls inside the native per-tile budget."""
    if site.plan.population.encounters:
        raise SpatialError("population", "This site's profile owns its population. Omit manual encounters.")
    profile = function["population_profile"]
    if profile["mode"] == "ambient":
        return [], []
    if not eligible:
        missing.append("The habitat has no qualifying population anchors.")
        return [], []
    group = function.get("default_encounter_group")
    preset = site.contract["difficulty"]["definition"]
    limit = preset["additional_population"][1]
    needed = list(profile.get("required_monsters", ()))
    accessible = accessible_cells(site)
    for lower, upper in site.sketch.stairs:
        for point in (lower, upper):
            accessible.difference_update(nearby(point))
    summary, operations = [], []
    for omt, anchors in sorted(eligible.items()):
        targets = list(islice(habitat_targets(site, anchors, profile["radius"], accessible), limit))
        eligible[omt] = {("habitat", asset, site.space_at.get(p, "")) for p in anchors
                         for asset in (site.sketch.cells[p].terrain, site.sketch.cells[p].furniture)
                         if asset in profile["near"]}
        if not targets:
            missing.append(f"No reachable spawn position in {omt}. Check open approaches and connected stairs.")
        exact = min(len(needed), max(0, len(targets) - bool(group)))
        count = len(targets) if group else exact
        for i, p in enumerate(targets[:count]):
            fields = {"x": p[0], "y": p[1], "location_difficulty": preset["id"], "reserved_population": i}
            if i < exact:
                operations.append((p, "place_monster", {**fields, "monster": needed.pop(0), "one_or_none": True}))
            else:
                operations.append((p, "place_monsters", {**fields, "monster": group,
                                                         "population": [int(i == exact), 1]}))
        summary.append({"omt": omt, "allowance": preset["additional_population"], "authored_maximum": 0,
                        "automatic_group": group, "automatic_range": (exact + int(bool(group and targets)), count),
                        "positions": targets[:count]})
    if needed:
        missing.append(f"Insufficient clear habitat for {', '.join(needed)}.")
    return summary, operations
