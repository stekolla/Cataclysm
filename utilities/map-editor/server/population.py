"""Resolve construction population against the finished sketch, then emit native mapgen operations."""

from collections import Counter
from typing import Annotated

from pydantic import Field, StrictBool, StrictInt, model_validator

from .design import OMT_SIZE, Entity, Model, Name, Position, Position3, SpatialError
from .furnishing import project
from .generation_content import entity_properties

Chance = Annotated[StrictInt, Field(ge=1, le=100)]
CreatureCount = Annotated[StrictInt, Field(ge=0, le=2_147_483_647)]
Rect = tuple[StrictInt, StrictInt, StrictInt, StrictInt]


class Stock(Model):
    furnishing: Name
    asset: Name
    item_group: Name
    chance: Chance = 100
    repeat: StrictInt = Field(default=1, ge=1, le=2_147_483_647)
    each: StrictBool = True
    target: Rect | None = None
    primary_reward: StrictBool = False
    allow_restricted: StrictBool = False

    @model_validator(mode="after")
    def validate_target(self):
        if self.target is not None and self.each:
            raise ValueError("An explicit stock target is only for per-instance stocking (each: false).")
        return self


class ExactItem(Model):
    item: Name
    at: Position | Position3
    chance: Chance = 100
    primary_reward: StrictBool = False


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


class ConstructionPopulation(Model):
    stock: list[Stock] = Field(default_factory=list, max_length=576)
    items: list[ExactItem] = Field(default_factory=list, max_length=576)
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


def resolve_population(site):
    population = site.plan.population
    sketch = site.sketch
    assets = sketch.repo.assets
    arrangements = {spec.name: spec for spec in site.plan.arrangements}
    claimed_stock = set()
    for stock in population.stock:
        if stock.item_group not in assets["item_group"]:
            raise SpatialError("asset", f"Unknown stocking item group: {stock.item_group}.")
        if stock.furnishing not in site.furnishings.instances:
            raise SpatialError("population", f"Unknown furnishing arrangement: {stock.furnishing}.")
        spec = arrangements[stock.furnishing]
        instances = site.furnishings.instances[stock.furnishing]
        z = site.approaches[spec.space][2]
        offsets = None if stock.target is None else rectangle(stock.target, z)
        flags = sketch.asset("furniture", stock.asset).get("flags", ())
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
            if not {"PLACE_ITEM", "FLAT_SURF"}.intersection(flags):
                raise SpatialError("population", f"Furniture {stock.asset} is not a stock surface.")
            for p in sorted(targets):
                if p in site.furnishings.native or {"NOITEM", "DESTROY_ITEM"} & item_flags(sketch, p):
                    raise SpatialError("population", f"{stock.furnishing} cannot be stocked at {p[:2]}.", position=p)
                if p in claimed_stock:
                    raise SpatialError("population", f"Duplicate stock claim at {p[:2]}.", position=p)
            claimed_stock.update(targets)
            regions = ({p} for p in sorted(targets)) if stock.each else (targets,)
            for cells in regions:
                origin, coords = native_region(cells)
                yield stock, (origin, "place_items", {
                    **coords, "item": stock.item_group, "chance": stock.chance, "repeat": stock.repeat,
                })

    for item in population.items:
        if item.item not in assets["item"]:
            raise SpatialError("asset", f"Unknown exact item: {item.item}.")
        p = (*item.at, 0) if len(item.at) == 2 else item.at
        if not exact_item_tile(sketch, p):
            raise SpatialError("population", f"Exact item {item.item} has no suitable tile at {item.at}.", position=p)
        entity = Entity(kind="item", asset=item.item, at=p, chance=item.chance, rotation=0)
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


def site_population(site, eligible, activities):
    function = site.contract["function"]["definition"]
    preset = site.contract["difficulty"]["definition"]
    context = function["placement_context"]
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
        if spec.group and not index.monster_matches(
            spec.group, use="encounter", context=context, difficulty=site.plan.difficulty,
            activities=activities[spec.space], function=site.plan.location_function,
        ):
            raise SpatialError("population", f"Group {spec.group} is not eligible as an encounter in {spec.space!r} "
                               f"for {site.plan.location_function} at {site.plan.difficulty} difficulty.", position=point)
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
