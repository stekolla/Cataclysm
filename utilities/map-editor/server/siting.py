"""Placement intent for a construction plan. Neighbors are hypotheses, never built cells."""

from typing import Literal

from pydantic import Field

from .design import MAX_FLOOR_TILES, Description, Model, Name, Position, SpatialError
from .generation_content import DIRECTIONS

Edge = Literal["north", "east", "south", "west"]


class Parcel(Model):
    omt: Position
    location: Name


class Neighbor(Model):
    omt: Position
    edge: Edge
    outside: Name
    connection: Literal["local_road"] | None = None
    relationship: Literal["required", "preferred", "compatible"]
    access: Literal["pedestrian", "vehicular", "shared"] | None = None


class SiteIntent(Model):
    setting: Name
    placement: Literal["settlement", "independent"]
    profile: Name | None = None
    form: Name | None = None
    preference: Name | None = None
    parcels: list[Parcel] = Field(min_length=1, max_length=25)
    neighbors: list[Neighbor] = Field(max_length=100)
    primary_frontage: Edge | None = None
    orientation_exception: Description | None = None
    setback_and_orientation: Description


def knowledge(repo):
    city = repo.definitions["region_settings"].get("default", {}).get("city", {})
    entries = city.get("catalog", {}).values()
    return {
        "locations": sorted(repo.definitions.get("overmap_location", {})),
        "profiles": {p["id"]: {"exclude": p.get("excluded_forms", []),
                               "prefer": [m["preference"] for m in p["mix"] if "preference" in m]}
                     for p in city.get("profiles", [])},
        "form_guidance": (
            "Usually omit form. It imposes a hard exclusion. street_front means continuous or attached "
            "development, parking_front a dominant vehicle forecourt, compact_housing duplex-like density. "
            "A normal detached house or shop with modest parking needs no form. Preferences are soft."
        ),
        "forms": sorted({e["form"] for e in entries if "form" in e}),
        "preferences": sorted({v for e in entries for v in e.get("preferences", [])}),
    }


def discover(repo, queries):
    city = repo.definitions["region_settings"].get("default", {}).get("city", {})
    results = {}
    for query in queries:
        term = query.lower().replace(" ", "_")

        def matches(name, tags):
            return any(term in value.lower().replace(" ", "_") for value in (name, *tags))

        catalog = city.get("catalog", {})
        variants = {k: v for k, v in catalog.items() if matches(k, [
            v["family"], v.get("form", ""), *v.get("preferences", [])])}
        specials = {}
        for name, entry in repo.definitions["overmap_special"].items():
            cells = entry.get("overmaps", [])
            if not isinstance(cells, list):
                continue
            locations = entry.get("locations", [])
            if not matches(name, locations + [loc for cell in cells for loc in cell.get("locations", [])]):
                continue
            specials[name] = {"locations": locations, "sample": cells[:4],
                              "connections": entry.get("connections", [])[:2]}
            if len(specials) == 3:
                break
        results[query] = {"catalog": dict(list(variants.items())[:6]), "specials": specials,
                          "location": repo.definitions["overmap_location"].get(term)}
    return results


def adjacent(n):
    dx, dy = DIRECTIONS[n.edge]
    return n.omt[0] + dx, n.omt[1] + dy


def orient(intent, constraints):
    """Resolve once on submission. Preserve the authored orientation of older drafts."""
    requested = constraints.frontage if constraints else None
    if requested or intent.placement == "settlement" or any(n.access for n in intent.neighbors):
        default = requested or "north"
        if intent.primary_frontage is None:
            intent.primary_frontage = default
        if intent.primary_frontage != default and (requested or not intent.orientation_exception):
            raise SpatialError("site", f"Author the main approach on {default}. Placement rotates the site. "
                               "Only give an orientation_exception for a fixed placement constraint.")


def validate(repo, intent, constraints=None):
    options = knowledge(repo)
    owned = {p.omt for p in intent.parcels}
    if len(owned) != len(intent.parcels) or any(
        not 0 <= c < MAX_FLOOR_TILES for p in owned for c in p
    ):
        raise SpatialError("site", "Give each owned OMT unique nonnegative coordinates.")
    if constraints and constraints.max_ground_tiles and len(owned) > constraints.max_ground_tiles:
        raise SpatialError("site", "Reduce the proposed footprint to fit the brief.")
    for p in intent.parcels:
        if p.location not in options["locations"]:
            raise SpatialError("site", f"Choose a listed overmap location for {p.omt}, not {p.location}.")
    for field in ("form", "profile", "preference"):
        value = getattr(intent, field)
        if value and (intent.placement != "settlement" or value not in options[field + "s"]):
            raise SpatialError("site", f"Use a listed settlement {field} or omit it for independent placement.")
    if intent.profile and intent.form in options["profiles"][intent.profile]["exclude"]:
        raise SpatialError("site", f"{intent.profile} excludes {intent.form}. Reconsider the development pattern.")
    seen = set()
    adjacent_uses = {}
    for n in intent.neighbors:
        if n.omt not in owned or adjacent(n) in owned or (n.omt, n.edge) in seen:
            raise SpatialError("site", f"Specify each external face once. Check {n.omt} {n.edge}.")
        if n.connection and not n.access:
            raise SpatialError("site", f"Plan an approach from the {n.edge} road at {n.omt}.")
        if adjacent_uses.setdefault(adjacent(n), n.outside) != n.outside:
            raise SpatialError("site", f"Use one consistent outside terrain for the same neighbor {adjacent(n)}.")
        seen.add((n.omt, n.edge))
    if intent.primary_frontage:
        approaches = [n for n in intent.neighbors if n.access]
        roads = [n for n in approaches if n.connection]
        if not any(n.edge == intent.primary_frontage for n in (roads or approaches)):
            raise SpatialError("site", f"Put the main approach on the {intent.primary_frontage} face "
                               "with the street if present. Keep secondary approaches separate.")
    if constraints and constraints.frontage and not any(
        n.edge == constraints.frontage and n.access for n in intent.neighbors
    ):
        raise SpatialError("site", f"Plan access on the requested {constraints.frontage} frontage.")


def check_access(site):
    intent = site.plan.siting
    if not intent:
        return
    validate(site.sketch.repo, intent)
    if {p.omt for p in intent.parcels} != site.ground:
        raise SpatialError("site", "Match the site plan's owned ground OMT coordinates.")
    for n in intent.neighbors:
        if not n.access:
            continue
        ports = site.access_openings.get((*n.omt, 0), [])
        modes = {p["mode"] for p in ports if p["side"] == n.edge}
        # Intent describes travel needs across a face. Construction owns the individual openings.
        required = {"pedestrian", "vehicular"} if n.access == "shared" else {n.access}
        if "shared" not in modes and not required <= modes:
            raise SpatialError("site", f"Provide {n.access} access on OMT {n.omt} {n.edge} toward {n.outside}.")


def surroundings(intent):
    tiles = {p.omt: f"[{p.location}]" for p in intent.parcels}
    for n in intent.neighbors:
        tiles[adjacent(n)] = f"{n.outside}?"
    xs, ys = zip(*tiles)
    grid = [[tiles.get((x, y), ".") for x in range(min(xs), max(xs) + 1)]
            for y in range(min(ys), max(ys) + 1)]
    return {"top_left_omt": (min(xs), min(ys)), "north_up": grid,
            "legend": "[owned OMT], ? intended outside (unverified), . unspecified. No neighbors generated.",
            "edges": [n.model_dump(exclude_none=True) for n in intent.neighbors]}
