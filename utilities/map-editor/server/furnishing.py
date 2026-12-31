"""Explicit furniture arrangements projected and checked against a Sketch."""

from collections import defaultdict
from dataclasses import dataclass
from typing import Annotated, Literal

from pydantic import Field, StrictBool, StrictInt, model_validator

from .design import MAX_FLOOR_SIDE, Description, Model, Name, Placed, Position, SpatialError, XY, XYZ, nearby, rotate


class Toilet(Model):
    kind: Literal["toilet"]
    amount: StrictInt | None = Field(default=None, ge=0, le=2_147_483_647)

    def furniture(self):
        return "f_toilet", ()


class Vending(Model):
    kind: Literal["vending"]
    item_group: Name = "default_vending_machine"
    reinforced: bool = False
    allow_restricted: StrictBool = False

    def furniture(self):
        if self.reinforced:
            return "f_vending_reinforced", ()
        return "f_vending_c", ("f_vending_o",)


class Plant(Model):
    kind: Literal["plant"]
    seed: Name


class Sign(Model):
    kind: Literal["sign"]
    signage: Description = Field(pattern=r"\S")

    def furniture(self):
        return "f_sign", ()


Native = Annotated[Toilet | Vending | Plant | Sign, Field(discriminator="kind")]
NATIVE_OPERATIONS = {"toilet": "place_toilets", "vending": "place_vendingmachines", "plant": "sealed_item",
                     "sign": "place_signs"}


class Part(Model):
    asset: Name
    at: Position | None = None
    rect: tuple[StrictInt, StrictInt, StrictInt, StrictInt] | None = None
    native: Native | None = None

    @model_validator(mode="after")
    def validate_shape(self):
        if (self.at is None) == (self.rect is None):
            raise ValueError("Supply exactly one relative at or rect for a furnishing part.")
        if self.rect is not None:
            x, y, right, bottom = self.rect
            if not (0 <= right - x < MAX_FLOOR_SIDE and 0 <= bottom - y < MAX_FLOOR_SIDE):
                raise ValueError("A furniture run must have ordered inclusive bounds within the construction grid.")
        return self

    def offsets(self):
        if self.rect is not None:
            x, y, right, bottom = self.rect
            return [(u, v) for v in range(y, bottom + 1) for u in range(x, right + 1)]
        return [self.at]


class Approach(Model):
    at: Position
    route: Name
    purpose: Description


class ArrangementShape(Model):
    name: Name
    space: Name
    anchors: list[Position] = Field(min_length=1, max_length=576)
    rotation: Literal[0, 90, 180, 270] = 0
    parts: list[Part] = Field(min_length=1, max_length=576)


class FurnishingArrangement(ArrangementShape):
    approaches: list[Approach] = Field(default_factory=list, max_length=576)


def project(anchor, offset, turns, z):
    dx, dy = rotate(offset, turns)
    return anchor[0] + dx, anchor[1] + dy, z


@dataclass(frozen=True)
class WorkingApproach:
    arrangement: str
    point: XYZ
    spec: Approach


@dataclass
class FurnishingLayout:
    native: dict[XYZ, Native]
    approaches: list[WorkingApproach]
    instances: dict[str, dict[XY, dict[str, set[XYZ]]]]

    def native_objects(self):
        for p, spec in self.native.items():
            props = spec.model_dump(mode="json", exclude={"kind", "allow_restricted"}, exclude_none=True)
            yield p, NATIVE_OPERATIONS[spec.kind], {"x": p[0], "y": p[1], **props}


def check_part(sketch, part):
    tile = sketch.asset("furniture", part.asset)
    if "PLANT" in tile.get("flags", ()):
        if not isinstance(part.native, Plant):
            raise SpatialError("asset", f'{part.asset} needs native {{"kind":"plant","seed":"<seed item ID>"}}.')
        seed = part.native.seed
        if seed not in sketch.repo.assets["item"] or not any(
            "seed_data" in row["definition"] for row in sketch.repo.design.ancestry("item", seed)
        ):
            raise SpatialError("asset", f"{seed} needs to be a seed item for {part.asset}.")
    elif isinstance(part.native, Plant):
        raise SpatialError("asset", f"{part.asset} lacks the PLANT flag. Remove native or choose a growing plant.")
    elif part.native is not None:
        expected, _ = part.native.furniture()
        if part.asset != expected:
            raise SpatialError("asset", f"Native {part.native.kind} requires {expected}, not {part.asset}.")
        if isinstance(part.native, Vending) and part.native.item_group not in sketch.repo.assets["item_group"]:
            raise SpatialError("asset", f"Unknown vending item group: {part.native.item_group}.")


def furnish(sketch, arrangements, walkable, space_approaches):
    """Validate whole runs and repeats before applying any furniture to the sketch."""
    instances = {}
    occupied = set(sketch.occupied)
    reserved = sketch.reserved | sketch.protected
    placed = []
    native = {}
    approaches = []
    for spec in arrangements:
        if spec.name in instances:
            raise SpatialError("arrangement", f"Duplicate furnishing arrangement {spec.name}.")
        instances[spec.name] = {}
        region = sketch.regions.get(spec.space)
        if region is None:
            raise SpatialError("region", f"Unknown space {spec.space} for arrangement {spec.name}.")
        z = space_approaches[spec.space][2]
        turns = spec.rotation // 90
        parts = []
        for part in spec.parts:
            check_part(sketch, part)
            parts.append((part, part.offsets()))
        for anchor in spec.anchors:
            if (*anchor, z) not in sketch.cells:
                raise SpatialError("arrangement", f"Anchor {anchor} for {spec.name} is outside the floor.")
            instance = defaultdict(set)
            instances[spec.name][anchor] = instance
            for part, offsets in parts:
                effect = []
                for offset in offsets:
                    p = project(anchor, offset, turns, z)
                    if p in occupied:
                        reason = "overlaps furniture"
                    elif p in reserved:
                        reason = "is reserved"
                    elif p not in region or (sketch.allowed is not None and p not in sketch.allowed):
                        reason = f"is outside the editable space {spec.space}"
                    elif not walkable(p) or sketch.cells[p].furniture:
                        reason = "has terrain or existing furniture incompatible with placement"
                    else:
                        value = sketch.cells[p].model_copy(update={"furniture": part.asset})
                        effect.append((p, value))
                        occupied.add(p)
                        instance[part.asset].add(p)
                        if part.native is not None:
                            native[p] = part.native
                        continue
                    raise SpatialError("arrangement", f"{spec.name}: {p[:2]} {reason}.", position=p)
                placed.append(Placed(name=spec.name, asset=part.asset, kind="furniture", at=effect[0][0],
                                     rotation=turns, effect=effect))
            instance_cells = set().union(*instance.values())
            for approach in spec.approaches:
                p = project(anchor, approach.at, turns, z)
                if not any(n in instance_cells for n in nearby(p)):
                    raise SpatialError("access", f"{spec.name}: working approach {p[:2]} is not adjacent "
                                       f"to its arrangement at {anchor}.")
                approaches.append(WorkingApproach(spec.name, p, approach))
    sketch.apply_placements(placed)
    return FurnishingLayout(native, approaches, instances)
