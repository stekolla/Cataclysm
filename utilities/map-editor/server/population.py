"""Resolve construction population against the finished sketch, then emit native mapgen operations."""

from collections import Counter
from typing import Annotated

from pydantic import Field, StrictBool, StrictInt, model_validator

from location_design import stock_surface

from .design import OMT_SIZE, Entity, Model, Name, Position, Position3, SpatialError
from .furnishing import project
from .generation_content import entity_properties

Chance = Annotated[StrictInt, Field(ge=1, le=100)]
CreatureCount = Annotated[StrictInt, Field(ge=0, le=2_147_483_647)]
Rect = tuple[StrictInt, StrictInt, StrictInt, StrictInt]


class GroupStock(Model):
    item_group: Name
    chance: Chance = 100
    repeat: StrictInt = Field(default=1, ge=1, le=2_147_483_647)
    primary_reward: StrictBool = False
    allow_restricted: StrictBool = False


class Stock(GroupStock):
    furnishing: Name
    asset: Name
    each: StrictBool = True
    target: Rect | None = None
    at: Position | None = None

    @model_validator(mode="after")
    def validate_target(self):
        if self.at is not None and self.target is not None:
            raise ValueError("Use either a floor coordinate (at) or an anchor-relative target.")
        if self.target is not None and self.each:
            raise ValueError("An explicit stock target is only for per-instance stocking (each: false).")
        return self


class TerrainStock(GroupStock):
    space: Name
    at: Position | None = None
    rect: Rect | None = None
    each: StrictBool = False

    @model_validator(mode="after")
    def validate_choice(self):
        if (self.at is None) == (self.rect is None):
            raise ValueError("Supply exactly one at or rect for terrain stock.")
        return self


class ExactItem(Model):
    item: Name
    at: Position | Position3
    chance: Chance = 100
    primary_reward: StrictBool = False
    guaranteed: StrictBool = False

    @model_validator(mode="after")
    def validate_guarantee(self):
        if self.guaranteed and self.chance != 100:
            raise ValueError("Guaranteed items need 100% chance.")
        return self


class Encounter(Model):
    space: Name
    monster: Name | None = None
    group: Name | None = None
    at: Position | None = None
    rect: Rect | None = None
    chance: Chance = 100
    population: tuple[CreatureCount, CreatureCount] | None = None

    @model_validator(mode="after")
    def validate_choice(self):
        if (self.monster is None) == (self.group is None):
            raise ValueError("Supply exactly one monster or group for an encounter.")
        if (self.at is None) == (self.rect is None):
            raise ValueError("Supply exactly one at or rect for an encounter.")
        if self.group is not None:
            if self.population is None:
                self.population = (1, 1)
            if not self.population[0] <= self.population[1] or self.population[1] == 0:
                raise ValueError("Group population must be an ordered range with a positive maximum.")
        elif self.population is not None:
            raise ValueError("Only a group encounter can declare a population range.")
        return self


MAX_STOCK = OMT_SIZE**2
MAX_ITEMS = OMT_SIZE**2


class ConstructionPopulation(Model):
    stock: list[Stock] = Field(default_factory=list, max_length=MAX_STOCK)
    terrain_stock: list[TerrainStock] = Field(default_factory=list, max_length=MAX_STOCK)
    items: list[ExactItem] = Field(default_factory=list, max_length=MAX_ITEMS)
    encounters: list[Encounter] = Field(default_factory=list, max_length=576)


def rectangle(bounds, z):
    x, y, right, bottom = bounds
    if not (0 <= right - x < OMT_SIZE and 0 <= bottom - y < OMT_SIZE):
        raise SpatialError("population", "Population rectangles need ordered inclusive bounds within one overmap tile.")
    return {(u, v, z) for v in range(y, bottom + 1) for u in range(x, right + 1)}


def native_region(cells):
    xs, ys, zs = zip(*cells)
    left, top = min(xs), min(ys)
    right, bottom = max(xs), max(ys)
    if len(cells) != (right - left + 1) * (bottom - top + 1):
        raise SpatialError("population", "A nonrectangular stock selection needs an explicit rectangular target.")
    if left // OMT_SIZE != right // OMT_SIZE or top // OMT_SIZE != bottom // OMT_SIZE:
        raise SpatialError("population", "A native placement rectangle crosses an overmap-tile seam. "
                           "Choose an explicit target or subregion within one overmap tile.")
    return (left, top, zs[0]), {
        "x": left if left == right else [left, right],
        "y": top if top == bottom else [top, bottom],
    }


def item_flags(sketch, p):
    tile = sketch.cells[p]
    catalog = sketch.repo.tile_catalog
    return set(catalog[tile.terrain].get("flags", ())) | set(
        catalog.get(tile.furniture, {}).get("flags", ()),
    )


def exact_item_tile(sketch, p):
    if p not in sketch.cells:
        return False
    flags = item_flags(sketch, p)
    return not {"NOITEM", "DESTROY_ITEM"} & flags and (
        sketch.passable(p, allow_open=False) or bool({"PLACE_ITEM", "FLAT_SURF"} & flags)
    )


def furniture_stock_tile(site, p):
    tile = site.sketch.cells[p]
    flags = site.sketch.repo.tile_catalog.get(tile.furniture, {}).get("flags", ())
    return (p not in site.furnishings.native and stock_surface("furniture", flags)
            and stock_surface("terrain", site.sketch.repo.tile_catalog[tile.terrain]["flags"]))


def stock_operations(stock, targets, claimed):
    if overlap := targets & claimed:
        point = min(overlap)
        raise SpatialError("population", f"Duplicate stock claim at {point[:2]}.", position=point)
    claimed.update(targets)
    for cells in ({p} for p in sorted(targets)) if stock.each else (targets,):
        origin, coords = native_region(cells)
        yield stock, (origin, "place_items", {
            **coords, "item": stock.item_group, "chance": stock.chance, "repeat": stock.repeat,
        })


def resolve_population(site):
    population = site.plan.population
    sketch = site.sketch
    assets = sketch.repo.assets
    arrangements = {spec.name: spec for spec in site.plan.arrangements}
    claimed_stock = set()
    for stock in population.stock:
        if stock.item_group not in assets["item_group"]:
            raise SpatialError("asset", f"Unknown stocking item group: {stock.item_group}.")
        if stock.furnishing not in arrangements:
            raise SpatialError("population", f"Unknown furnishing arrangement: {stock.furnishing}.")
        spec = arrangements[stock.furnishing]
        instances = site.furnishings.instances[stock.furnishing]
        z = site.approaches[spec.space][2]
        offsets = None if stock.target is None else rectangle(stock.target, z)
        flags = sketch.asset("furniture", stock.asset).get("flags", ())
        if not stock_surface("furniture", flags):
            raise SpatialError("population", f"Furniture {stock.asset} is not a stock surface.")
        if stock.at is not None:
            point = (*stock.at, z)
            if not any(point in instance.get(stock.asset, ()) for instance in instances.values()):
                raise SpatialError("population", f"{stock.furnishing} has no {stock.asset} at {stock.at}.",
                                   position=point)
            if not furniture_stock_tile(site, point):
                raise SpatialError("population", f"{stock.furnishing} cannot be stocked at {stock.at}.",
                                   position=point)
            yield from stock_operations(stock, {point}, claimed_stock)
            continue
        for anchor, instance in instances.items():
            matching = instance.get(stock.asset)
            if not matching:
                raise SpatialError("population", f"{stock.furnishing} selects no furniture with asset {stock.asset}.")
            targets = matching if offsets is None else {
                project(anchor, offset[:2], spec.rotation // 90, z) for offset in offsets
            }
            if not targets <= matching:
                raise SpatialError("population", f"Explicit stock target for {stock.furnishing} at {anchor} "
                                   f"includes cells without {stock.asset}.")
            for p in sorted(targets):
                if not furniture_stock_tile(site, p):
                    raise SpatialError("population", f"{stock.furnishing} cannot be stocked at {p[:2]}.", position=p)
            yield from stock_operations(stock, targets, claimed_stock)

    for stock in population.terrain_stock:
        if stock.item_group not in assets["item_group"]:
            raise SpatialError("asset", f"Unknown stocking item group: {stock.item_group}.")
        if stock.space not in sketch.regions:
            raise SpatialError("population", f"Unknown terrain stock space: {stock.space}.")
        z = site.approaches[stock.space][2]
        targets = {(*stock.at, z)} if stock.rect is None else rectangle(stock.rect, z)
        index = sketch.repo.design
        roles = index.metadata("item_group", stock.item_group).get("terrain_roles", ())
        for p in sorted(targets):
            if p not in sketch.regions[stock.space] or p not in sketch.cells:
                raise SpatialError("population", f"Terrain stock at {p[:2]} is outside space {stock.space!r}.",
                                   position=p)
            tile = sketch.cells[p]
            if (tile.furniture is not None or p in site.equipment_cells
                    or not stock_surface("terrain", item_flags(sketch, p))
                    or not any(index.suitable("terrain", tile.terrain, role=role) for role in roles)):
                raise SpatialError("population", f"{stock.item_group} cannot stock terrain {tile.terrain} at {p[:2]}; "
                                   "choose an empty tile with a compatible terrain role.", position=p)
        yield from stock_operations(stock, targets, claimed_stock)

    for item in population.items:
        if item.item not in assets["item"]:
            raise SpatialError("asset", f"Unknown exact item: {item.item}.")
        p = (*item.at, 0) if len(item.at) == 2 else item.at
        if p in site.equipment_cells or not exact_item_tile(sketch, p):
            raise SpatialError("population", f"Exact item {item.item} has no suitable tile at {item.at}.", position=p)
        entity = Entity(kind="item", asset=item.item, at=p, chance=item.chance, rotation=0,
                        guaranteed=item.guaranteed)
        yield item, (p, *entity_properties(entity, *p[:2]))

    claimed_encounters = set()
    for encounter in population.encounters:
        if encounter.monster is not None:
            member, ident, catalog, label = "monster", encounter.monster, "MONSTER", "monster"
        else:
            member, ident, catalog, label = "group", encounter.group, "monstergroup", "monster group"
        if ident not in assets[catalog]:
            raise SpatialError("asset", f"Unknown {label}: {ident}.")
        space = sketch.regions.get(encounter.space)
        if space is None:
            raise SpatialError("population", f"Unknown encounter space: {encounter.space}.")
        z = site.approaches[encounter.space][2]
        cells = {(*encounter.at, z)} if encounter.rect is None else rectangle(encounter.rect, z)
        origin, coords = native_region(cells)
        for p in sorted(cells):
            if p in sketch.reserved or p in site.access_points:
                raise SpatialError("population", f"Encounter candidate {p[:2]} is reserved.", position=p)
            if p not in space:
                raise SpatialError("population", f"Encounter candidate {p[:2]} is outside space {encounter.space!r}.",
                                   position=p)
            if not site.walkable(p):
                raise SpatialError("population", f"Encounter candidate {p[:2]} is obstructed.", position=p)
            if p in claimed_encounters:
                raise SpatialError("population", f"Encounter regions overlap at {p[:2]}.", position=p)
        claimed_encounters.update(cells)
        if member == "group":
            yield encounter, (origin, "place_monsters", {
                **coords, "monster": ident, "chance": encounter.chance, "population": encounter.population,
            })
        else:
            yield encounter, (origin, "place_monster", {
                **coords, "monster": ident, "chance": encounter.chance, "one_or_none": True,
            })


def stock_coverage(requirements, placements):
    """Assign opportunities to roles, sharing a roll only for the same role across activities."""
    options = [[] for _ in requirements]
    sources = {}
    for source, placement in enumerate(sorted(placements, key=lambda p: (p["space"], p["at"], p["item_group"]))):
        candidates = []
        for request, (activity, space, rule) in enumerate(requirements):
            if activity in placement["activities"] and (space is None or space == placement["space"]):
                roles = sorted(set(rule["any_of"]).intersection(placement["roles"]))
                if roles:
                    candidates.append((request, roles))
        for roll in range(min(placement["repeat"], len(candidates))):
            opportunity = source, roll
            sources[opportunity] = placement
            for request, roles in candidates:
                options[request].extend((opportunity, role) for role in roles)

    order = sorted((i for i, choices in enumerate(options) if choices), key=lambda i: (len(options[i]), i))
    owners = {}

    def augment(request, seen):
        for opportunity, role in options[request]:
            if opportunity in seen:
                continue
            seen.add(opportunity)
            if opportunity not in owners or augment(owners[opportunity][0], seen):
                owners[opportunity] = request, role
                return True
        return False

    for request in order:
        augment(request, set())
    best = {request: (opportunity, role) for opportunity, (request, role) in owners.items()}
    if len(best) < len(order):
        requests_by_source = {}
        sources_by_request = {}
        for request in order:
            sources_by_request[request] = {opportunity[0] for opportunity, _ in options[request]}
            for source in sources_by_request[request]:
                requests_by_source.setdefault(source, set()).add(request)
        visited = set()
        for start in order:
            if start in best or start in visited:
                continue
            # Only reassign requests that compete for rolls with an unsatisfied request.
            component, component_sources, pending = {start}, set(), [start]
            while pending:
                request = pending.pop()
                for source in sources_by_request[request] - component_sources:
                    component_sources.add(source)
                    pending.extend(requests_by_source[source] - component)
                    component.update(requests_by_source[source])
            visited.update(component)
            local_order = [i for i in order if i in component]
            sharing = {}
            for request in local_order:
                for choice in options[request]:
                    sharing.setdefault(choice, set()).add(requirements[request][0])
            if not any(len(activities) > 1 for activities in sharing.values()):
                continue
            local_best = {request: best[request] for request in local_order if request in best}
            assigned, used = {}, {}

            def search(depth):
                nonlocal local_best
                if len(assigned) > len(local_best):
                    local_best = dict(assigned)
                if len(assigned) + len(local_order) - depth <= len(local_best):
                    return
                request = local_order[depth]
                activity = requirements[request][0]
                equivalent = set()
                for opportunity, role in options[request]:
                    current, activities = used.get(opportunity, (role, frozenset()))
                    state = opportunity[0], role, activities
                    if current != role or activity in activities or state in equivalent:
                        continue
                    equivalent.add(state)
                    used[opportunity] = role, activities | {activity}
                    assigned[request] = opportunity, role
                    search(depth + 1)
                    del assigned[request]
                    if activities:
                        used[opportunity] = role, activities
                    else:
                        del used[opportunity]
                    if len(assigned) + len(local_order) - depth <= len(local_best):
                        return
                search(depth + 1)

            search(0)
            for request in local_order:
                best.pop(request, None)
            best.update(local_best)
    return {
        request: {"source_space": sources[opportunity]["space"], "at": sources[opportunity]["at"],
                  "item_group": sources[opportunity]["item_group"], "role": role}
        for request, (opportunity, role) in best.items()
    }


def encounter_group_exclusion(index, group, function, difficulty, activities, *, specialized=False):
    return index.monster_exclusion(
        group, use="encounter", context=function["placement_context"], difficulty=difficulty,
        activities=activities, function=function["id"], specialized=specialized,
    )


def site_population(site, eligible, activities):
    function = site.contract["function"]["definition"]
    preset = site.contract["difficulty"]["definition"]
    default_group = function["default_encounter_group"]
    index = site.sketch.repo.design
    minimum, maximum = preset["additional_population"]
    requested = Counter()
    for spec, (point, _, properties) in site.population_operations:
        if not isinstance(spec, Encounter):
            continue
        x, y, z = point
        omt = x // OMT_SIZE, y // OMT_SIZE, z
        mode = "group" if spec.group is not None else "exact"
        if mode not in preset["encounter_types"]:
            raise SpatialError("population", f"Difficulty {site.plan.difficulty!r} does not permit {mode} encounters.",
                               position=point)
        if spec.group and (reason := encounter_group_exclusion(
            index, spec.group, function, site.plan.difficulty, activities[spec.space],
        )):
            raise SpatialError("population", f"Group {spec.group} is not eligible as an encounter in {spec.space!r} "
                               f"for {site.plan.location_function} at {site.plan.difficulty} difficulty: {reason}. "
                               "Choose another group with encounter_options.", position=point)
        guaranteed = spec.chance == 100 and (spec.population is None or spec.population[0] > 0)
        if guaranteed and not preset["guaranteed_hostiles"]:
            raise SpatialError("population", f"Difficulty {site.plan.difficulty!r} forbids guaranteed encounters.",
                               position=point)
        properties.update(location_difficulty=site.plan.difficulty, reserved_population=requested[omt])
        requested[omt] += spec.population[1] if spec.population is not None else 1
        if requested[omt] > maximum:
            raise SpatialError("population", f"OMT {omt} exceeds its additional population allowance of {maximum}.",
                               position=point)
        if omt not in eligible:
            raise SpatialError("population", f"OMT {omt} has no defining activity or primary reward.", position=point)

    summary, operations = [], []
    for tx, ty, z in sorted(eligible):
        used = requested[tx, ty, z]
        remaining = max(0, minimum - used), maximum - used
        summary.append({"omt": (tx, ty, z), "allowance": (minimum, maximum), "authored_maximum": used,
                        "automatic_group": default_group, "automatic_range": remaining})
        x, y = tx * OMT_SIZE, ty * OMT_SIZE
        operations.append(((x, y, z), "place_monsters", {
            "x": [x, x + OMT_SIZE - 1], "y": [y, y + OMT_SIZE - 1], "monster": default_group,
            "location_difficulty": site.plan.difficulty, "reserved_population": used,
        }))
    return summary, operations
