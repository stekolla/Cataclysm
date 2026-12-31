"""Editable architectural drawings. Expand the designer's operations into ordinary terrain strokes."""

from collections import defaultdict
from dataclasses import dataclass
from typing import Annotated, Literal

from pydantic import AliasChoices, Field, StrictInt, ValidationError, model_validator
from pydantic.json_schema import SkipJsonSchema

from . import direct_drawing, engine_preview
from .arrangements import Placement
from .construction import Stair, barrier, doors
from .design import (
    MAX_FLOOR_TILES, OMT_SIZE, Description, Model, Name, Position, Position3, Sketch, SpatialError, nearby, polygon,
    reachable_points,
)
from .design_evidence import tile_grid
from .generation_content import DIRECTIONS
from .repository import mapgen_reuse
from .siting import SiteIntent

Rect = tuple[StrictInt, StrictInt, StrictInt, StrictInt]
CHOICE_COUNT = 5
OPTIONS = ("A", "B", "C")
Option = Literal["A", "B", "C"]


class PropertyFeature(Model):
    name: Name
    purpose: Description = Field(description="Why does it belong here? What practical space or access does it need?")


class PropertyProgram(Model):
    users_and_use: Description = Field(description="Who uses the property and how does an ordinary day work?")
    requirements: Description = Field(description="Only explicit requirements and required activities.")
    arrivals_and_service: Description = Field(description="How do people and goods arrive? What stays between trips?")
    additions: list[PropertyFeature] = Field(
        default_factory=list, max_length=12,
        description="Additional uses, spaces or structures you choose for this property and its grounds."
    )
    built_ins: list[PropertyFeature] = Field(default_factory=list, max_length=12, description=(
        "What should be part of the architecture itself? Record needs that affect space, access or construction "
        "even when loose furniture is removed. Leave empty when none apply."
    ))


class Contrast(Model):
    style: Name
    approach: Description = Field(description="How would this tradition organize the same use on the same site?")
    distinction: Description = Field(description="How do the spatial priorities of the target differ, and why?")


class StyleStudy(Model):
    target: Name
    contrasts: list[Contrast] = Field(min_length=2, max_length=2)
    identity: Description = Field(description="What character distinguishes the target across different arrangements?")

    @model_validator(mode="after")
    def different_styles(self):
        names = [self.target, *(c.style for c in self.contrasts)]
        if len({" ".join(n.casefold().split()) for n in names}) != len(names):
            raise ValueError("Choose two distinct traditions different from the target.")
        return self


class ArchitecturalGrammar(Model):
    principles: Description = Field(description="Spatial qualities and intentions shared across different interpretations.")
    freedoms: Description = Field(description="Which apparent conventions can a designer question while keeping the style?")


class Consequence(Model):
    effect: Description = Field(description="An intended spatial effect of the decision.")
    id: Name | None = Field(default=None, description="Optional drawing reference.")
    derived_from: SkipJsonSchema[Name | None] = None  # Older decisions described dependencies in advance.


class ArchitecturalDecision(Model):
    title: Name
    decision: Description = Field(description="One defining choice about how to organize this place within the style.")
    anchor: Name | None = Field(default=None, description="Optional drawing reference.")
    consequences: list[Consequence] = Field(default_factory=list, max_length=5)


class ArchitecturalDecisions(Model):
    ideas: list[ArchitecturalDecision] = Field(min_length=CHOICE_COUNT, max_length=CHOICE_COUNT)

    @model_validator(mode="after")
    def distinct(self):
        for field in ("title", "decision"):
            values = {" ".join(getattr(idea, field).casefold().split()) for idea in self.ideas}
            if "" in values or len(values) != len(self.ideas):
                raise ValueError("Give each alternative a distinct title and architectural decision.")
        return self


IdeaNumber = Annotated[StrictInt, Field(ge=1, le=CHOICE_COUNT)]


class Shortlist(ArchitecturalDecisions):
    shortlist: list[IdeaNumber] = Field(min_length=3, max_length=3, description=(
        "Three different idea numbers, counting from 1, to draw as A, B and C."
    ))
    differences: Description = Field(description="Which fundamental spatial choices will differ among these three?")

    @model_validator(mode="after")
    def unique(self):
        if len(set(self.shortlist)) != len(OPTIONS):
            raise ValueError("Select three different ideas.")
        return self


class SketchReading(Model):
    option: Option
    organization: Description
    strength: Description
    tradeoff: Description


class SketchComparison(Model):
    readings: list[SketchReading] = Field(min_length=3, max_length=3)
    selected: Option | None = None
    replace: Option | None = Field(default=None, description="Redraw a redundant option before selecting.")
    reason: Description

    @model_validator(mode="after")
    def compared(self):
        if {r.option for r in self.readings} != set(OPTIONS):
            raise ValueError("Evaluate each of A, B and C once.")
        if bool(self.selected) == bool(self.replace):
            raise ValueError("Select a winner or request a replacement, never both.")
        return self


class DecisionSelection(ArchitecturalDecisions):
    index: StrictInt = Field(ge=0, lt=CHOICE_COUNT)

    @property
    def chosen(self):
        return self.ideas[self.index]


class SiteDesign(Model):
    identity: Description = Field(description="How will this property embody the principles of the style?")
    form: Description = Field(description="What form and siting suit this particular property?")
    organization: Description = Field(description="How does the defining choice determine the rest of the plan?")


class ArchitecturalBrief(Model):
    history_and_identity: Description = Field(description="Building type, use and any history specified in the request.")
    siting: SiteIntent
    # Earlier drafts called the site-specific solution 'grammar'.
    design: SiteDesign = Field(validation_alias=AliasChoices("design", "grammar"))

    def intent(self):
        return self.model_dump(exclude={"siting"})


class LegacyPremise(Model):
    title: Name
    premise: Description
    design_question: Description | None = None


class LegacySelection(Model):
    # Saved choices can predate design questions and the separate brief.
    ideas: list[LegacyPremise] = Field(min_length=CHOICE_COUNT, max_length=CHOICE_COUNT)
    grammar: SiteDesign | None = None
    index: StrictInt = Field(ge=0, lt=CHOICE_COUNT)

    @property
    def chosen(self):
        return self.ideas[self.index]


class DrawingEvidence(Model):
    z: StrictInt = Field(default=0, ge=-4, le=4)
    elements: list[Name] = Field(min_length=1, max_length=12, description="Cite the drawing element IDs on this floor.")
    observed: Description = Field(description="What do these elements visibly accomplish in the rendered plan?")


class StyleEffect(DrawingEvidence):
    different_style: Description = Field(description="What would a different style change here?")


class DecisionEffect(Model):
    elements: list[Name] = Field(min_length=1, max_length=12, description="Visible drawing elements on any floor.")
    observed: Description = Field(description="How do these parts work together in this drawing?")
    without_decision: Description = Field(description="What would have to be redesigned if the decision went away?")


class LegacyInfluence(DrawingEvidence):
    different_premise: Description | None = None
    without_premise: Description | None = None


class EdgeRef(Model):
    of: Name = Field(description="An earlier element. Coordinates refer to its inclusive bounds.")
    edge: Literal["west", "center_x", "east", "north", "center_y", "south"]
    offset: StrictInt = 0
    z: StrictInt | None = Field(default=None, ge=-4, le=4, description="Defaults to this floor.")


Coordinate = StrictInt | EdgeRef
Point = tuple[Coordinate, Coordinate]
Extent = tuple[Coordinate, Coordinate, Coordinate, Coordinate]


class Attachment(Model):
    to: Name = Field(description="Earlier element on this floor.")
    side: Literal["west", "east", "north", "south"] = Field(description="Side of the earlier element to meet.")
    align: Literal["start", "center", "end"] = "start"
    gap: StrictInt = Field(default=0, ge=-1, description="Clear tiles between faces. Use -1 to share a boundary.")
    offset: StrictInt = Field(default=0, description="Shift along the side, positive east or south.")


class Element(Model):
    id: Name
    relative_to: Name | None = Field(default=None, description="Use integer offsets from an earlier element's corner.")
    corner: Literal["nw", "ne", "sw", "se"] = "nw"
    attach: Attachment | None = Field(default=None, description="Place this local shape by its bounds.")


class Guide(Element):
    op: Literal["guide"]
    rect: Extent = Field(description="Unpainted point, line or region for deriving other elements.")


class Polygon(Element):
    op: Literal["shell", "polygon"]
    vertices: list[Point] = Field(min_length=4, max_length=24, description=(
        "Wall tile coordinates at successive turns of one orthogonal perimeter. The last edge closes automatically."
    ))
    wall: Name = "t_wall"
    floor: Name = "t_floor"


class Block(Element):
    op: Literal["shell", "block"]
    rect: Extent = Field(description="Outer wall cells [x,y,right,bottom], inclusive, at least 3×3.")
    wall: Name = "t_wall"
    floor: Name = "t_floor"
    share_walls: SkipJsonSchema[bool] = False


class Wall(Element):
    op: Literal["wall"]
    span: Extent = Field(description="One straight inclusive line [x,y,right,bottom].")
    asset: Name = "t_wall"


class Zone(Element):
    op: Literal["zone"]
    at: Point = Field(description="Mark the intended use here with the element ID. Paints nothing.")


class Stroke(Element):
    op: Literal["surface", "paint", "opening"]
    asset: Name = "t_floor"
    cells: list[Point | Extent] = Field(min_length=1, max_length=128, description=(
        "Inclusive points or rectangles. Use opening for an intentional cut through a wall."
    ))


class WallOpening(Model):
    id: Name
    op: Literal["opening", "on_wall"]
    of: Name = Field(description="Earlier shell or wall on this floor.")
    side: Literal["west", "east", "north", "south"] | None = Field(default=None, description="Omit on a line.")
    offset: StrictInt | None = Field(default=None, ge=0, description=(
        "Start in cells from the west or north end including the corner. Omit to center."
    ))
    width: StrictInt = Field(default=1, ge=1, le=OMT_SIZE * MAX_FLOOR_TILES)
    asset: Name = "t_floor"


class Finish(Element):
    op: Literal["finish"]
    at: Point = Field(description="One floor cell in a closed room. Doors and walls stop the fill.")
    asset: Name


STAIR_RULE = (
    "Declare stairs once on the LOWER floor. This places the up stair here and the down stair at the same "
    "[x,y] on z+1. Leave both cells clear underneath. Never paint or declare the other endpoint separately."
)


class Steps(Element):
    op: Literal["stairs"]
    at: Point = Field(description=STAIR_RULE)
    up: Name = Field(default="t_stairs_up", description="Ascending terrain on this floor.")
    down: Name = Field(default="t_stairs_down", description="Automatically placed descending terrain on z+1.")


Primitive = Polygon | Block | Wall | Stroke | Steps


class Group(Model):
    id: Name
    elements: list[Primitive] = Field(min_length=1, max_length=96)


class Transform(Element):
    op: Literal["transform"]
    group: Name
    at: Point = Field(description="Translate the group by this offset after mirroring.")
    mirror: Literal["none", "x", "y", "both"] = "none"
    count: StrictInt = Field(default=1, ge=1, le=36)
    step: Position = Field(default=(0, 0), description="[dx,dy] between copies. Count includes the original.")


class SketchDetail(Model):
    """Place a catalog enclosure with its own walls, openings and any paired stairs."""
    op: Literal["detail"]
    id: Name = Field(max_length=55)
    layout: Name = Field(description="Architectural detail ID from the enclosure catalog.")
    at: Position = Field(description="NW outer corner after rotation. Align perimeter cells with existing walls.")
    entrance: Literal["north", "east", "south", "west"] = Field(
        default="north", description="Rotate the enclosure so the entrance faces this side. Keep the approach clear.",
    )
    mirror: bool = False
    repeat: StrictInt = Field(default=1, ge=1, le=24, description="Along the aisle, sharing one side wall.")


class StandardDetail(SketchDetail):
    """Expand a catalog enclosure into editable walls, openings, stairs and fixture reservations."""
    wall: Name = "t_wall"
    floor: Name = "t_floor"
    door: Name | None = None


class ReservedFixture(Element):
    """An editable furniture reservation. Installed when furnishing the accepted drawing."""
    op: Literal["fixture"]
    at: Point
    asset: Name
    reach_in: bool = Field(default=False, description="Only for a single occupied cell behind a door.")


class ReservedArrangement(Placement):
    """Keep a stamp in the architecture as a movable guide and individual fixture reservations."""
    op: Literal["arrangement"]
    id: Name = Field(max_length=55)


Operation = (Primitive | Transform | Guide | Zone | WallOpening | Finish
             | StandardDetail | ReservedFixture | ReservedArrangement)


class LevelSpec(Model):
    z: StrictInt = Field(default=0, ge=-4, le=4)
    tiles: list[Position] = Field(default=[(0, 0)], min_length=1, max_length=MAX_FLOOR_TILES**2)
    base: Name


class Level(LevelSpec):
    elements: list[Operation] = Field(max_length=576, description="Draw in order. Use short IDs unique per floor.")


class WallException(Model):
    z: StrictInt = Field(ge=-4, le=4)
    rect: Rect = Field(description="Exact inclusive bounds of one continuous thick wall on this floor.")
    reason: Description = Field(pattern=r"\S", description="What function would fail with a one-tile wall here?")


WallExceptions = Annotated[list[WallException], Field(max_length=96)]


class Plan(Model):
    title: Name
    # Read historical drawings without requesting a second design rationale.
    principles: SkipJsonSchema[Description | None] = None
    groups: list[Group] = Field(default_factory=list, max_length=36)
    levels: list[Level] = Field(min_length=1, max_length=5)
    wall_exceptions: WallExceptions = Field(default_factory=list)


class MassBlock(Block):
    wall: Literal["t_wall"] = "t_wall"
    floor: Literal["t_floor"] = "t_floor"


class MassPolygon(Polygon):
    wall: Literal["t_wall"] = "t_wall"
    floor: Literal["t_floor"] = "t_floor"


class SketchSteps(Steps):
    # The sketch chooses a location. Materials belong to detailing.
    up: SkipJsonSchema[Literal["t_stairs_up"]] = "t_stairs_up"
    down: SkipJsonSchema[Literal["t_stairs_down"]] = "t_stairs_down"


class SketchGroup(Model):
    id: Name
    elements: list[MassBlock | MassPolygon | Wall | Stroke | SketchSteps] = Field(min_length=1, max_length=96)


class SketchLevel(LevelSpec):
    elements: list[MassBlock | MassPolygon | Wall | Stroke | SketchSteps | Transform | Guide | Zone
                   | WallOpening | SketchDetail] = Field(max_length=576, description="Draw in order. Use short IDs unique per floor.")


class RoughSketch(Model):
    """A subset of Plan with the same geometry and no finish or fixture choices."""
    title: Name
    case_for: Description | None = Field(default=None, description=(
        "Defend this interpretation. Explain what the geometry buys, its tradeoff and any relationships "
        "across levels that cannot be seen in a single plan."
    ))
    groups: list[SketchGroup] = Field(default_factory=list, max_length=36)
    levels: list[SketchLevel] = Field(min_length=1, max_length=5)

    def plan(self):
        return Plan.model_validate(self.model_dump(exclude={"case_for"}))


def sketch_palette(repo):
    return [asset for asset in ("t_wall", "t_floor", "t_grass", "t_open_air", "t_dirt", "t_pavement", "t_sidewalk", "t_paving")
            if asset in repo.tile_catalog]


def check_sketch(repo, plan):
    palette = sketch_palette(repo)
    for source in [*plan.groups, *plan.levels]:
        if isinstance(source, Level) and source.base not in palette:
            raise SpatialError("asset", f"Use a neutral sketch base from {palette}.")
        for part in source.elements:
            if isinstance(part, (Polygon, Block, StandardDetail)) and (part.wall, part.floor) != ("t_wall", "t_floor"):
                raise SpatialError("asset", "Use t_wall and t_floor until detailing.")
            if isinstance(part, StandardDetail) and part.door is not None:
                raise SpatialError("asset", "Choose door materials during detailing.")
            if isinstance(part, Steps) and (part.up, part.down) != ("t_stairs_up", "t_stairs_down"):
                raise SpatialError("vertical", "Use the default stair pair until detailing.")
            if isinstance(part, (Wall, Stroke, WallOpening)) and repo.structural_families.get(part.asset) == "vertical":
                raise SpatialError("vertical", f"{part.id} cannot paint {part.asset}. {STAIR_RULE}")
            if isinstance(part, (Finish, ReservedFixture, ReservedArrangement)) or (
                isinstance(part, (Wall, Stroke, WallOpening)) and part.asset not in palette
            ):
                raise SpatialError("asset", f"Use the sketch palette {palette} for {part.id}.")


class ProposedArea(Model):
    name: Name
    activities: list[Name] = Field(default_factory=list)
    count: StrictInt = Field(default=1, ge=1)
    intent: Description = Field(max_length=300, description="Use, capacity and equipment that affects space.")


class Relationship(Model):
    between: tuple[Name, Name]
    intent: Description = Field(max_length=200, description="Movement, access, proximity or separation.")


class SpatialProgram(Model):
    areas: list[ProposedArea] = Field(min_length=1, max_length=48)
    relationships: list[Relationship] = Field(default_factory=list, max_length=64)

    @model_validator(mode="after")
    def named_areas(self):
        names = {area.name for area in self.areas}
        if len({name.strip().casefold() for name in names} - {""}) != len(self.areas):
            raise ValueError("Give each area a distinct name.")
        for link in self.relationships:
            if len(set(link.between)) != 2 or not names.issuperset(link.between):
                raise ValueError(f"Connect two different named areas in {link.between}.")
        return self


class Exploration(Model):
    programs: dict[Option, SpatialProgram] = Field(default_factory=dict)
    proposals: Shortlist | ArchitecturalDecision | None = None
    sketches: list[Plan] = Field(default_factory=list, max_length=3)
    defenses: dict[Option, Description] = Field(default_factory=dict)
    replacement: SketchComparison | None = None
    comparison: SketchComparison | None = None

    def decision(self, option):
        if not isinstance(self.proposals, Shortlist):
            return self.proposals
        index = self.proposals.shortlist[OPTIONS.index(option)] - 1
        return self.proposals.ideas[index]

    def selected(self):
        if isinstance(self.proposals, ArchitecturalDecision):
            return OPTIONS[0]
        return self.comparison.selected if self.comparison else None

    def pending(self):
        if self.replacement and not self.comparison:
            return self.replacement.replace
        return OPTIONS[len(self.sketches)]

    def ground_tiles(self):
        if self.sketches:
            return next(level.tiles for level in self.sketches[0].levels if level.z == 0)


def _layout_key(repo, drawing):
    """Compare the actual organization across floors, independent of names and orientation."""
    cells = []
    for sheet in drawing.floors:
        terrain, _ = direct_drawing.layers(repo, sheet)
        cells.extend((x, y, sheet.z, asset) for (x, y), asset in terrain.items()
                     if asset != sheet.base and asset not in {"t_grass", "t_open_air"})
    if not cells:
        raise SpatialError("design", "Draw the major spatial relationships on the site.")

    def normalized(points):
        left = min(p[0] for p in points)
        top = min(p[1] for p in points)
        return sorted((x - left, y - top, z, asset) for x, y, z, asset in points)

    return min(normalized([(sx * (y if swap else x), sy * (x if swap else y), z, asset)
                           for x, y, z, asset in cells])
               for sx in (1, -1) for sy in (1, -1) for swap in (False, True))


def add_alternative(repo, study, proposal, constraints, *, allow_components=True):
    plan = proposal.plan()
    drawing = draw(repo, plan, constraints, exploring=True, allow_components=allow_components).drawing
    if any(isinstance(e, StandardDetail) for level in plan.levels for e in level.elements):
        # A conflict with a future door or fixture belongs to this sketch, before the comparison.
        draw(repo, plan, constraints, allow_components=allow_components)
    if study.ground_tiles() and set(study.ground_tiles()) != set(next(f.tiles for f in drawing.floors if f.z == 0)):
        raise SpatialError("site", "Keep the same owned ground parcels for all three sketches.")
    layout = _layout_key(repo, drawing)
    for other in study.sketches:
        prior = draw(repo, other, constraints, exploring=True, allow_components=allow_components)
        if _layout_key(repo, prior.drawing) == layout:
            raise SpatialError("design", "This repeats another layout under translation, reflection or rotation. "
                               "Reorganize the spaces and routes around your decision.")
    letter = study.pending()
    if proposal.case_for:
        study.defenses[letter] = proposal.case_for
    else:
        study.defenses.pop(letter, None)
    if study.replacement:
        study.sketches[OPTIONS.index(letter)] = plan
    else:
        study.sketches.append(plan)


def _shift(coords, deltas):
    return tuple(value + delta if isinstance(value, int) else value.model_copy(update={"offset": value.offset + delta})
                 for value, delta in zip(coords, deltas, strict=True))


def _move(element, move):
    if isinstance(element, WallOpening):
        raise SpatialError("opening", f"Use adjust.offset to slide {element.id} along its wall.")
    if attach := element.attach:
        dx, dy = move
        gap = attach.gap + {"east": dx, "west": -dx, "south": dy, "north": -dy}[attach.side]
        if gap < -1:
            raise SpatialError("geometry", f"Moving {element.id} would overlap its attachment. Replace to detach.")
        attach.gap = gap
        attach.offset += dy if attach.side in {"east", "west"} else dx
    elif isinstance(element, (Block, Guide)):
        element.rect = _shift(element.rect, move * 2)
    elif isinstance(element, Polygon):
        element.vertices = [_shift(point, move) for point in element.vertices]
    elif isinstance(element, Wall):
        element.span = _shift(element.span, move * 2)
    elif isinstance(element, Stroke):
        element.cells = [_shift(cell, move * (len(cell) // 2)) for cell in element.cells]
    else:
        element.at = _shift(element.at, move)


class Adjustment(Model):
    move: Position = Field(default=(0, 0), description="Translate by [dx,dy]. Attached elements follow.")
    edges: Rect = Field(default=(0, 0, 0, 0), description=(
        "Changes to west, north, east and south bounds. Positive expands outward. Preserve existing links."
    ))
    offset: StrictInt | None = Field(default=None, ge=0, description="New start of an opening along its wall.")
    floor: Name | None = None
    wall: Name | None = None

    def apply(self, element):
        if any(self.move):
            _move(element, self.move)
        if self.offset is not None:
            if not isinstance(element, WallOpening):
                raise SpatialError("opening", f"Only an opening attached to a wall has an offset ({element.id}).")
            element.offset = self.offset
        if any(self.edges):
            if not isinstance(element, (Block, Guide, Wall)):
                raise SpatialError("geometry", f"Use edges on a rectangle or line. Replace {element.id} to reshape it.")
            west, north, east, south = self.edges
            field = "span" if isinstance(element, Wall) else "rect"
            setattr(element, field, _shift(getattr(element, field), (-west, -north, east, south)))
        if self.floor or self.wall:
            if isinstance(element, Wall) and not self.floor:
                element.asset = self.wall
            elif isinstance(element, (Block, Polygon)):
                element.floor = self.floor or element.floor
                element.wall = self.wall or element.wall
            else:
                raise SpatialError("geometry", f"Adjust materials on shells or walls ({element.id}).")


class Edit(Model):
    z: StrictInt = 0
    id: Name
    value: Operation | None = Field(default=None, description="Replace or insert. Empty edit with just z and id deletes.")
    after: Name | None = Field(default=None, description="Insert a new element after this ID instead of at the end.")
    adjust: Adjustment | None = Field(default=None, description="Change an existing element in place.")
    restore: bool = Field(default=False, description="Undo this element's change in the last submitted revision.")


def _restore(elements, edit, previous):
    if previous is None or edit.value or edit.adjust or edit.after:
        raise SpatialError("geometry", f"Use restore alone with an available previous revision for {edit.id}.")
    old = next((level.elements for level in previous.levels if level.z == edit.z), [])
    original = next((i for i, item in enumerate(old) if item.id == edit.id), None)
    if original is None and not any(item.id == edit.id for item in elements):
        raise SpatialError("geometry", f"Unknown element {edit.id} on z={edit.z}.")
    if original is None:
        elements[:] = [item for item in elements if item.id != edit.id]
        return
    # Keep an existing element's place. For a deletion, follow its nearest surviving predecessor.
    positions = {item.id: i for i, item in enumerate(elements)}
    restored = old[original].model_copy(deep=True)
    if edit.id in positions:
        elements[positions[edit.id]] = restored
    else:
        index = next((positions[item.id] + 1 for item in reversed(old[:original]) if item.id in positions), 0)
        elements.insert(index, restored)


class Changes(Model):
    reconsider: ArchitecturalDecision | None = Field(default=None, description=(
        "If the drawing suggests a stronger organization, supply the new decision with the edits."
    ))
    edits: list[Edit] = Field(default_factory=list, max_length=96)
    groups: list[Group] | None = Field(default=None, description="Optional replacement list of reusable groups.")
    wall_exceptions: WallExceptions | None = Field(default=None, description="Replace all exceptions on revision.")
    floors: list[LevelSpec] | None = Field(default=None, min_length=1, max_length=5, description=(
        "Optional complete floor list in drawing order. Keeps existing elements by z. New floors start empty."
    ))

    def changed(self):
        return bool(self.edits) or any(x is not None for x in (self.groups, self.wall_exceptions, self.floors))

    def revised(self, plan, previous=None):
        result = plan.model_copy(deep=True)
        if self.reconsider:
            result.title = self.reconsider.title
        if self.groups is not None:
            result.groups = self.groups
        if self.wall_exceptions is not None:
            result.wall_exceptions = self.wall_exceptions
        if self.floors is not None:
            existing = {level.z: level.elements for level in result.levels}
            result.levels = [Level(**spec.model_dump(), elements=existing.get(spec.z, [])) for spec in self.floors]
        levels = {level.z: level for level in result.levels}
        for edit in self.edits:
            if edit.z not in levels or edit.value and edit.value.id != edit.id:
                raise SpatialError("geometry", f"Check the elevation and ID of {edit.id} on z={edit.z}.")
            elements = levels[edit.z].elements
            by_id = {element.id: i for i, element in enumerate(elements)}
            if edit.restore:
                _restore(elements, edit, previous)
            elif edit.adjust:
                if edit.id not in by_id or edit.after is not None or edit.value is not None:
                    raise SpatialError("geometry", f"Use adjust alone on an existing element for {edit.id}.")
                edit.adjust.apply(elements[by_id[edit.id]])
            elif edit.id in by_id and edit.after is None:
                index = by_id[edit.id]
                elements[index:index + 1] = [edit.value.model_copy(deep=True)] if edit.value else []
            elif edit.value and edit.id not in by_id and (edit.after is None or edit.after in by_id):
                elements.insert(by_id[edit.after] + 1 if edit.after else len(elements), edit.value.model_copy(deep=True))
            else:
                raise SpatialError("geometry", f"Check the edit target or insertion point for {edit.id}.")
            if len(elements) > 576:
                raise SpatialError("geometry", f"Combine elements on z={edit.z}.")
        return result


class Detail(Changes):
    edits: list[Edit] = Field(min_length=1, max_length=96, description="Develop the selected sketch in place.")
    siting: SiteIntent
    assessment: Description = Field(description="Briefly describe how the developed plan expresses the style.")


class IndependentReview(Model):
    style: Description = Field(description="How well does this interpretation realize the stated architectural intent?")
    organization: Description = Field(description="How does the building put its defining decision into practice?")
    evidence: Description = Field(description="Locate the evidence in the drawing or the relationship between levels.")
    critique: Description | None = Field(default=None, description=(
        "Only a specific unresolved problem with an observable consequence. Omit if there is none."
    ))


class Review(Changes):
    decision: Literal["accept", "revise"]
    assessment: Description
    character: StyleEffect | None = Field(default=None, description="How the geometry expresses the style.")
    influence: DecisionEffect | None = Field(default=None, description="Trace the defining decision in the plan.")
    response_to_review: Description | None = Field(default=None, description=(
        "Optional response to a concrete finding."
    ))
    review_request: Description | None = Field(default=None, description=(
        "Only on revision, request a focused second opinion on a new consequential issue raised by the change."
    ))

    @model_validator(mode="after")
    def separate_acceptance(self):
        if self.reconsider and self.decision != "revise":
            raise ValueError("Reconsider the decision with drawing edits before accepting the result.")
        if self.review_request and self.decision != "revise":
            raise ValueError("Only request another review of a changed drawing.")
        if (self.decision == "revise") != self.changed():
            raise ValueError("Revise with edits or accept the exact drawing you inspected.")
        return self


@dataclass
class _Mark:
    asset: str
    cells: list
    down: str | None = None
    opening: bool = False
    finish: bool = False
    element: str = ""
    share_walls: bool = False


def _bounds(marks):
    rects = [cell if len(cell) == 4 else cell * 2 for mark in marks for cell in mark.cells]
    return (min(r[0] for r in rects), min(r[1] for r in rects), max(r[2] for r in rects), max(r[3] for r in rects))


def _translate(cell, x, y, flip_x=None, flip_y=None):
    a, b, r, d = cell if len(cell) == 4 else cell * 2
    if flip_x is not None:
        a, r = flip_x - r, flip_x - a
    if flip_y is not None:
        b, d = flip_y - d, flip_y - b
    return (a + x, b + y) if len(cell) == 2 else (a + x, b + y, r + x, d + y)


def _polygon_marks(element, vertices):
    """Walk inclusive wall tiles, keeping only the strictly enclosed cells of the filled polygon."""
    if vertices[0] == vertices[-1]:
        vertices = vertices[:-1]
    interior = polygon(vertices)
    walls = []
    for (u, v), (r, b) in zip(vertices, vertices[1:] + vertices[:1]):
        left, top, right, bottom = min(u, r), min(v, b), max(u, r), max(v, b)
        walls.append((left, top, right, bottom))
        interior.difference_update((i, j) for i in range(left, right + 1) for j in range(top, bottom + 1))
    if not interior:
        raise SpatialError("geometry", f"{element.id} needs at least one interior cell.")
    floor = [(a, b, r - 1, d - 1) for a, b, r, d in direct_drawing.rectangles(interior)]
    return _Mark(element.wall, walls), _Mark(element.floor, floor)


def _attachment_offset(attach, target, local):
    """Match the near face, then align the two spans along the other axis."""
    axis = 0 if attach.side in {"west", "east"} else 1
    along = 1 - axis
    shift = [0, 0]
    if attach.side in {"east", "south"}:
        shift[axis] = target[axis + 2] + 1 + attach.gap - local[axis]
    else:
        shift[axis] = target[axis] - 1 - attach.gap - local[axis + 2]
    start = target[along] - local[along]
    end = target[along + 2] - local[along + 2]
    shift[along] = {"start": start, "center": (start + end) // 2, "end": end}[attach.align] + attach.offset
    if (local[along] + shift[along] > target[along + 2]
            or local[along + 2] + shift[along] < target[along]):
        raise SpatialError("geometry", f"Align the attached span with the {attach.side} side of {attach.to}.")
    return shift


@dataclass
class _Placement:
    bounds: Rect
    guide: bool


def _coordinates(element, z, placed):
    """Resolve only earlier placements. Group definitions have their own local namespace."""
    def source(name, floor=None):
        if z is None and floor is not None:
            raise SpatialError("geometry", f"Use only local references in a group for {element.id}.")
        key = (z if floor is None else floor, name)
        if key not in placed:
            scope = "in this group" if z is None else f"on level {key[0]}"
            raise SpatialError("geometry", f"Define {name} {scope} before {element.id}.")
        return placed[key].bounds

    origin = (0, 0)
    if element.relative_to:
        if element.attach:
            raise SpatialError("geometry", f"Choose either relative_to or attach for {element.id}.")
        a, b, r, d = source(element.relative_to)
        origin = (a if "w" in element.corner else r, b if "n" in element.corner else d)
    target = source(element.attach.to) if element.attach else None

    def coordinate(value, axis):
        if isinstance(value, int):
            return origin[axis] + value
        if element.relative_to or element.attach:
            raise SpatialError("geometry", f"Use edge references without relative_to or attach for {element.id}.")
        edges = ("west", "center_x", "east") if axis == 0 else ("north", "center_y", "south")
        if value.edge not in edges:
            raise SpatialError("geometry", f"Use one of {edges} on this axis of {element.id}.")
        bounds = source(value.of, value.z)
        low, high = bounds[axis], bounds[axis + 2]
        return (low, (low + high) // 2, high)[edges.index(value.edge)] + value.offset

    def resolve(cell):
        result = tuple(coordinate(value, i % 2) for i, value in enumerate(cell))
        if len(result) == 4 and (result[0] > result[2] or result[1] > result[3]):
            raise SpatialError("geometry", f"Use northwest to southeast bounds for {element.id}, got {result}.")
        return result

    return resolve, target


def _on_wall(element, placed, z):
    target = placed.get((z, element.of))
    if target is None or target.guide:
        raise SpatialError("opening", f"Define the wall or shell {element.of} before {element.id}.")
    a, b, r, d = target.bounds
    side = element.side
    if side is None:
        if b != d and a != r:
            raise SpatialError("opening", f"Specify a side of {element.of} for {element.id}.")
        side = "north" if b == d else "west"
    horizontal = side in {"north", "south"}
    span = (r - a if horizontal else d - b) + 1
    start = element.offset if element.offset is not None else (span - element.width) // 2
    end = start + element.width - 1
    if start < 0 or end >= span:
        raise SpatialError("opening", f"{element.of} has only {span} cells on the {side} side.")
    if horizontal:
        y = b if side == "north" else d
        return a + start, y, a + end, y
    x = a if side == "west" else r
    return x, b + start, x, b + end


def _expand(elements, groups, *, z=None, placed=None):
    if placed is None:
        placed = {}
    marks = []
    for element in elements:
        key = (z, element.id)
        if key in placed:
            raise SpatialError("geometry", f"Duplicate element ID {element.id}.")
        if isinstance(element, WallOpening):
            target = None
        else:
            resolve, target = _coordinates(element, z, placed)
        start = len(marks)
        if isinstance(element, Polygon):
            marks.extend(_polygon_marks(element, [resolve(vertex) for vertex in element.vertices]))
        elif isinstance(element, Block):
            a, b, r, d = resolve(element.rect)
            if r - a < 2 or d - b < 2:
                raise SpatialError("geometry", f"{element.id} needs an interior. Use wall with span for a line.")
            # Emit the perimeter directly. A solid rectangle followed by a fill
            # would both hide earlier walls and look like a destructive floor stroke.
            marks.append(_Mark(element.wall, [(a, b, r, b), (a, d, r, d),
                                              (a, b + 1, a, d - 1), (r, b + 1, r, d - 1)],
                               share_walls=element.share_walls))
            marks.append(_Mark(element.floor, [(a + 1, b + 1, r - 1, d - 1)]))
        elif isinstance(element, Wall):
            a, b, r, d = resolve(element.span)
            if a != r and b != d:
                raise SpatialError("geometry", f"Draw {element.id} as one horizontal or vertical wall.")
            marks.append(_Mark(element.asset, [(a, b, r, d)]))
        elif isinstance(element, Steps):
            marks.append(_Mark(element.up, [resolve(element.at)], down=element.down))
        elif isinstance(element, WallOpening):
            marks.append(_Mark(element.asset, [_on_wall(element, placed, z)], opening=True))
        elif isinstance(element, Finish):
            marks.append(_Mark(element.asset, [resolve(element.at)], finish=True))
        elif isinstance(element, Stroke):
            marks.append(_Mark(element.asset, [resolve(cell) for cell in element.cells],
                               opening=element.op == "opening"))
        elif isinstance(element, Transform):
            if element.group not in groups:
                raise SpatialError("geometry", f"Unknown drawing group {element.group}.")
            source = groups[element.group]
            a, b, r, d = _bounds(source)
            fx = a + r if element.mirror in {"x", "both"} else None
            fy = b + d if element.mirror in {"y", "both"} else None
            if len(marks) + len(source) * element.count > 576:
                raise SpatialError("geometry", f"Reduce the number of strokes in {element.id}.")
            x, y = resolve(element.at)
            for i in range(element.count):
                left = x + i * element.step[0]
                top = y + i * element.step[1]
                for mark in source:
                    cells = [_translate(c, left, top, fx, fy) for c in mark.cells]
                    marks.append(_Mark(mark.asset, cells, mark.down, mark.opening))
        if isinstance(element, Guide):
            bounds = resolve(element.rect)
        elif isinstance(element, (Zone, ReservedFixture)):
            bounds = resolve(element.at) * 2
        else:
            bounds = _bounds(marks[start:])
        if target is not None:
            shift = _attachment_offset(element.attach, target, bounds)
            bounds = _translate(bounds, *shift)
            for mark in marks[start:]:
                mark.cells = [_translate(cell, *shift) for cell in mark.cells]
        for mark in marks[start:]:
            mark.element = element.id
        placed[key] = _Placement(bounds, isinstance(element, (Guide, Zone, ReservedFixture)))
        if len(marks) > 576:
            raise SpatialError("geometry", f"Combine strokes near {element.id}.")
    return marks


def _groups(plan):
    groups = {group.id: _expand(group.elements, {}) for group in plan.groups}
    if len(groups) != len(plan.groups):
        raise SpatialError("geometry", "Give every group a unique ID.")
    return groups


def _detail_parts(repo, detail, *, exploring):
    size, cells = repo.arrangements.detail(detail.layout)
    contract = repo.arrangements.layouts[detail.layout].placement
    sides = ("north", "east", "south", "west")
    turn = sides.index(detail.entrance)
    w, h = size[::-1] if turn % 2 else size

    def local(point):
        x, y = point
        return mapgen_reuse.rotate_cell((size[0] - 1 - x if detail.mirror else x, y), turn, size)

    for index in range(detail.repeat):
        name = detail.id if not index else f"{detail.id}.{index + 1}"
        x = detail.at[0] + (0 if turn % 2 else index * (w - 1))
        y = detail.at[1] + (index * (h - 1) if turn % 2 else 0)
        shell = [Block(id=name, op="block", rect=(x, y, x + w - 1, y + h - 1),
                       wall=detail.wall, floor=detail.floor, share_walls=True)]
        for i, port in enumerate(contract.ports, 1):
            direction = sides.index(port.direction)
            side = sides[(turn + (-direction if detail.mirror else direction)) % 4]
            axis = int(side in {"east", "west"})
            shell.append(WallOpening(id=f"{name}.door{i}", op="on_wall", of=name, side=side,
                                     offset=min(local(p)[axis] for p in port.cells), width=len(port.cells),
                                     asset="t_floor" if exploring else detail.door or cells[port.cells[0]][0]))
        yield 0, shell
        if contract.detail == "stairwell":
            yield 1, [part.model_copy(deep=True) for part in shell]
        fixtures = []
        for point, (terrain, furniture) in cells.items():
            if terrain == "t_stairs_up":
                fixtures.append(Steps(id=f"{name}.stairs", op="stairs", relative_to=name, at=local(point)))
            if furniture and not exploring:
                fixtures.append(ReservedFixture(id=f"{name}.fixture{len(fixtures) + 1}", op="fixture",
                                                relative_to=name, at=local(point), asset=furniture,
                                                reach_in=contract.detail == "reach_in"))
        yield 0, fixtures


def _expand_components(repo, plan, allow_components, *, exploring):
    if not any(isinstance(e, (StandardDetail, ReservedArrangement)) for level in plan.levels for e in level.elements):
        return plan
    if not allow_components:
        raise SpatialError("design", "Standard details and arrangements are disabled for this request.")
    added, upper = defaultdict(list), defaultdict(list)
    for level in plan.levels:
        for element in level.elements:
            if isinstance(element, ReservedArrangement):
                x, y = element.at
                added[level.z].append(Guide(id=element.id, op="guide", rect=element.at * 2))
                for i, ((u, v), asset) in enumerate(element.fixtures(repo), 1):
                    if len(added[level.z]) >= 576:
                        raise SpatialError("geometry", f"Reduce repetitions of {element.id}.")
                    added[level.z].append(ReservedFixture(
                        id=f"{element.id}.fixture{i}", op="fixture", relative_to=element.id, at=(u - x, v - y), asset=asset,
                    ))
            elif isinstance(element, StandardDetail):
                for dz, parts in _detail_parts(repo, element, exploring=exploring):
                    (upper if dz else added)[level.z + dz].extend(parts)
            else:
                added[level.z].append(element)
    if missing := upper.keys() - {level.z for level in plan.levels}:
        raise SpatialError("vertical", f"Include the upper floor for the stair enclosure at z={min(missing)}.")
    levels = []
    for level in plan.levels:
        elements = added[level.z] + upper[level.z]
        if len(elements) > 576:
            raise SpatialError("geometry", f"Reduce detail repetitions on z={level.z}.")
        levels.append(level.model_copy(update={"elements": elements}))
    return plan.model_copy(update={"levels": levels})


class Additions(Model):
    equipment: list[direct_drawing.DrawingEquipment] = Field(default_factory=list, max_length=96,
                                                           exclude_if=lambda v: not v)
    z: StrictInt = Field(ge=-4, le=4)
    paint: list[direct_drawing.Paint] = Field(default_factory=list, max_length=576)
    arrangements: list[Placement] = Field(default_factory=list, max_length=96, exclude_if=lambda v: not v)
    omit: list[Position] = Field(default_factory=list, max_length=576,
                                 exclude_if=lambda v: not v,
                                 description="Absolute reserved or stamped furniture cells to remove before paint.")

    def expand(self, repo, reservations, *, allow_components):
        if self.arrangements and not allow_components:
            raise SpatialError("design", "Furniture arrangements are disabled for this request.")
        fixtures = {r.at: r.asset for r in reservations if r.z == self.z}
        for placement in self.arrangements:
            for point, asset in placement.fixtures(repo):
                if point in fixtures:
                    raise SpatialError("geometry", f"Overlapping furniture at {(*point, self.z)}.")
                fixtures[point] = asset
        if missing := set(self.omit) - fixtures.keys():
            raise SpatialError("geometry", f"No fixture to omit at {min(missing)} on z={self.z}.")
        for point in self.omit:
            fixtures.pop(point, None)
        by_asset = defaultdict(list)
        for point, asset in fixtures.items():
            by_asset[asset].append(point)
        strokes = [direct_drawing.Paint(asset=asset, cells=cells[i:i + 128])
                   for asset, cells in by_asset.items() for i in range(0, len(cells), 128)]
        return strokes + self.paint, fixtures


class ResolvedPart(Model):
    z: StrictInt
    bounds: Rect


def _references(decision, placed):
    """Optional annotations have no bearing on whether the geometry is valid."""
    if not decision:
        return {}
    names = {decision.anchor, *(part.id for part in decision.consequences)}
    by_name = defaultdict(list)
    for (z, name), item in placed.items():
        if name in names:
            by_name[name].append(ResolvedPart(z=z, bounds=item.bounds))
    return {name: parts[0] for name, parts in by_name.items() if len(parts) == 1}


class ZoneMark(Model):
    id: Name
    z: StrictInt
    at: Position


class Reservation(ZoneMark):
    asset: Name
    reach_in: bool = False


class Workspace(Model):
    plan: Plan
    previous_plan: Plan | None = None
    zones: list[ZoneMark] = Field(default_factory=list)
    reservations: list[Reservation] = Field(default_factory=list)
    cuts: list[Position3] = Field(default_factory=list)
    drawing: direct_drawing.Drawing
    stairs: list[Stair] = Field(max_length=12)
    revision: int
    sketch_note: Description | None = None  # Earlier drafts recorded a separate sketch assessment.
    assessment: Description | None = None
    character: StyleEffect | DrawingEvidence | None = None
    influence: DecisionEffect | LegacyInfluence | None = None
    resolved: dict[Name, ResolvedPart] = Field(default_factory=dict)
    unresolved: SkipJsonSchema[str | None] = None  # Read older drafts. Intent no longer gates drawing.
    independent: IndependentReview | None = None
    review_focus: Description | None = None
    addressed_findings: list[Description] = Field(default_factory=list)

    def element_spans(self):
        """Index placed IDs on demand, including old saved drawings. Keep group-local IDs private."""
        groups, placed = _groups(self.plan), {}
        sheets = {sheet.z: sheet for sheet in self.drawing.floors}
        for level in self.plan.levels:
            z = level.z
            spans = defaultdict(list)
            # Each non-stair mark emits one stroke. Read its actual spans so
            # flood fills, concave shells and repeated groups keep their shape.
            strokes = iter(sheets[z].paint)
            for mark in _expand(level.elements, groups, z=z, placed=placed):
                spans[mark.element].extend(mark.cells if mark.down else next(strokes).cells)
            for element in level.elements:
                if isinstance(element, (Guide, Zone, ReservedFixture)):
                    spans[element.id].append(placed[z, element.id].bounds)
                yield element.id, z, element.op, spans[element.id]

    def drawn_extent(self):
        parts = [self.plan.title]
        for sheet in self.drawing.floors:
            extent = f"painted bounds {list(_bounds(sheet.paint))}" if sheet.paint else "base only"
            parts.append(f"z={sheet.z} {extent}")
        return " · ".join(parts)

    def accept(self, repo, review, *, require_character, decision=None):
        feedback, _, _ = inspect(repo, self)
        if feedback["errors"]:
            raise SpatialError("geometry", " ".join(feedback["errors"]))
        if require_character and not review.character:
            raise SpatialError("design", "Cite the grammar in the plan. What would a different style change here?")
        if effect := review.character:
            ids = {e.id for level in self.plan.levels if level.z == effect.z for e in level.elements
                   if not isinstance(e, (Guide, Zone))}
            if missing := set(effect.elements) - ids:
                raise SpatialError("design", f"Unknown drawing elements on z={effect.z}: {sorted(missing)}.")
        if decision and review.influence:
            ids = {e.id for level in self.plan.levels for e in level.elements if not isinstance(e, (Guide, Zone))}
            if missing := set(review.influence.elements) - ids:
                raise SpatialError("design", f"Unknown drawing elements: {sorted(missing)}.")
        elif not decision and review.influence:
            raise SpatialError("design", "This saved drawing has no defining decision. Omit influence.")
        self.assessment = review.assessment
        self.character = review.character
        self.influence = review.influence

    def furnish(self, repo, additions, *, allow_components=True):
        overlays = {part.z: part for part in additions}
        if len(overlays) != len(additions) or overlays.keys() != {sheet.z for sheet in self.drawing.floors}:
            raise SpatialError("geometry", "Supply additions for each accepted floor exactly once.")
        result = self.drawing.model_copy(deep=True)
        for sheet in result.floors:
            part = overlays[sheet.z]
            extra, projected = part.expand(repo, self.reservations, allow_components=allow_components)
            if len(sheet.paint) + len(extra) > 576:
                raise SpatialError("geometry", f"Combine strokes on floor {sheet.z}.")
            terrain, _ = direct_drawing.layers(repo, sheet)
            surfaces, fixtures = direct_drawing.layers(repo, sheet.model_copy(update={"paint": extra}))
            for point in projected:
                if fixtures[point] >= len(extra) - len(part.paint) or point in surfaces:
                    raise SpatialError("geometry", f"Use omit before replacing the fixture at {(*point, sheet.z)}.")
            sheet.reach_ins = [r.at for r in self.reservations if r.z == sheet.z and r.reach_in and r.at in fixtures]
            for point in surfaces.keys() | fixtures.keys():
                asset = terrain.get(point, sheet.base)
                if asset == "t_open_air" or repo.structural_families[asset] not in {"floor", "outside", "roof"}:
                    raise SpatialError("geometry", f"Keep {asset} clear at {(*point, sheet.z)}.")
                if point in surfaces and repo.structural_families[surfaces[point]] not in {"services", "security"}:
                    raise SpatialError("geometry", f"Preserve accepted terrain at {(*point, sheet.z)}.")
            sheet.paint.extend(extra)
            sheet.equipment.extend(part.equipment)
            if sheet.equipment:
                direct_drawing.equipment_cells(repo, sheet, *direct_drawing.layers(repo, sheet))
        return result


def draw(repo, plan, constraints=None, revision=1, *, decision=None, exploring=False, allow_components=True):
    """Resolve relationships in drawing order, then connect stories after all floor strokes."""
    if exploring:
        check_sketch(repo, plan)
    plan = _expand_components(repo, plan, allow_components, exploring=exploring)
    levels = {level.z: level for level in plan.levels}
    if 0 not in levels or len(levels) != len(plan.levels):
        raise SpatialError("geometry", "Include z=0 and give each floor a unique elevation.")
    if constraints and constraints.max_ground_tiles and len(levels[0].tiles) > constraints.max_ground_tiles:
        raise SpatialError("site", f"Limit ground to {constraints.max_ground_tiles} owned OMTs.")
    groups = _groups(plan)
    sketch = Sketch(repo)
    sheets, stairs, occupied = {}, [], {}
    placed = {}
    cuts, grounds = set(), {}
    for z, level in levels.items():
        if len(set(level.tiles)) != len(level.tiles) or any(
            not 0 <= v < MAX_FLOOR_TILES for tile in level.tiles for v in tile
        ):
            raise SpatialError("geometry", f"Invalid or repeated tile on z={z}.")
        sketch.asset("terrain", level.base)
        strokes, sources, openings = [], [], set()
        for mark in _expand(level.elements, groups, z=z, placed=placed):
            tile = sketch.asset("terrain", mark.asset)
            if mark.down:
                x, y = mark.cells[0]
                lower, upper = (x, y, z), (x, y, z + 1)
                for point in (lower, upper):
                    if point in occupied:
                        raise SpatialError("vertical", f"{mark.element} reuses {point} reserved by {occupied[point]}. "
                                           f"Separate flights need distinct cells. {STAIR_RULE}", position=point)
                if z + 1 not in levels:
                    raise SpatialError("vertical", f"{mark.element} at {lower} needs a floor at z={z + 1}. "
                                       f"{STAIR_RULE}", position=upper)
                down = sketch.asset("terrain", mark.down)
                if "GOES_UP" not in tile["flags"] or "GOES_DOWN" not in down["flags"]:
                    raise SpatialError("vertical", f"Use paired up and down stairs at {(x, y, z)}.")
                stairs.append(Stair(lower=lower, upper=upper, up=mark.asset, down=mark.down))
                occupied[lower] = occupied[upper] = f"{mark.element} on z={z}"
            else:
                if repo.structural_families[mark.asset] == "vertical":
                    raise SpatialError("vertical", f"{mark.element} cannot paint {mark.asset}. {STAIR_RULE}")
                if mark.finish:
                    sheet = direct_drawing.Sheet(z=z, base=level.base, tiles=level.tiles, paint=strokes)
                    mark.cells = direct_drawing.finish_cells(repo, sheet, mark.cells[0], mark.asset,
                                                             sources=sources, opening_indices=openings)
                if mark.opening:
                    if any(len(c) == 4 and c[0] != c[2] and c[1] != c[3] for c in mark.cells):
                        raise SpatialError("opening", f"Use points or straight wall spans for {mark.asset}.")
                    openings.add(len(strokes))
                sources.append(direct_drawing.PaintSource(mark.element))
                strokes.append(direct_drawing.Paint(asset=mark.asset, cells=mark.cells, share_walls=mark.share_walls))
        sheets[z] = direct_drawing.Sheet(z=z, base=level.base, tiles=level.tiles, paint=strokes)
        grounds[z], _ = direct_drawing.layers(repo, sheets[z], opening_indices=openings, cuts=cuts, sources=sources)
    zones = [ZoneMark(id=e.id, z=z, at=placed[z, e.id].bounds[:2])
             for z, level in levels.items() for e in level.elements if isinstance(e, Zone)]
    if exploring and not any(sheet.paint for sheet in sheets.values()):
        raise SpatialError("design", "Draw visible geometry for inspection. Guides alone are invisible.")
    if len(stairs) > 12:
        raise SpatialError("vertical", "Use at most twelve stair pairs.")
    for sheet in sheets.values():
        terrain = grounds[sheet.z]
        for stair in stairs:
            for (x, y, z), asset in ((stair.lower, stair.up), (stair.upper, stair.down)):
                if z != sheet.z:
                    continue
                ground = terrain.get((x, y), sheet.base)
                if len(sheet.paint) >= 576:
                    raise SpatialError("geometry", f"Combine strokes on z={z} to leave room for the stair endpoint.")
                if ((x // OMT_SIZE, y // OMT_SIZE) not in sheet.tiles or direct_drawing.room_boundary(repo, ground)
                        or barrier(repo.tile_catalog[ground])):
                    raise SpatialError("vertical", f"Provide clear floor for stairs at {(x, y, z)}. "
                                       f"Found {ground}. {STAIR_RULE}", position=(x, y, z))
                sheet.paint.append(direct_drawing.Paint(asset=asset, cells=[(x, y)]))
    drawing = direct_drawing.Drawing(title=plan.title, floors=list(sheets.values()))
    reservations = [Reservation(id=e.id, z=z, at=placed[z, e.id].bounds[:2], asset=e.asset, reach_in=e.reach_in)
                    for z, level in levels.items() for e in level.elements if isinstance(e, ReservedFixture)]
    for fixture in reservations:
        sketch.asset("furniture", fixture.asset)
    if len({(*r.at, r.z) for r in reservations}) != len(reservations):
        raise SpatialError("geometry", "Move overlapping fixture reservations apart.")
    workspace = Workspace(plan=plan, drawing=drawing, stairs=stairs, revision=revision, reservations=reservations,
                          zones=zones, cuts=sorted(cuts - occupied.keys()), resolved=_references(decision, placed))
    if reservations:
        workspace.furnish(repo, [Additions(z=z) for z in levels])
    return workspace


def _thick_walls(walls):
    """Two adjacent solid 2×2 squares make a run. A lone post or corner does not."""
    squares = {(x, y) for x, y in walls
               if (x + 1, y) in walls and (x, y + 1) in walls and (x + 1, y + 1) in walls}
    joined = {(x, y) for x, y in squares
              if any((x + dx, y + dy) in squares for dx, dy in DIRECTIONS.values())}
    # Each square extends one tile beyond its origin, so the half-open bounds
    # of the origins are the inclusive bounds of the actual wall tiles.
    return direct_drawing.rectangles(joined)


def _wall_errors(spans, exceptions):
    declared = {(item.z, item.rect) for item in exceptions}
    if len(declared) != len(exceptions):
        yield "Declare a wall exception only once per span."
    for z, rect in sorted(declared - spans):
        yield f"z={z} wall exception {list(rect)} does not match a current thick wall. Remove or correct it."
    for z, rect in sorted(spans - declared):
        yield f"z={z} thick wall {list(rect)} inclusive. Reduce ordinary walls to one tile and share the boundary."


def _samples(repo, sheet, terrain, furniture):
    equipment = direct_drawing.equipment_cells(repo, sheet, terrain, furniture)
    for a, b in sheet.tiles:
        rows = []
        for y in range(b * OMT_SIZE, (b + 1) * OMT_SIZE):
            row = []
            for x in range(a * OMT_SIZE, (a + 1) * OMT_SIZE):
                index = furniture.get((x, y))
                row.append({"terrain": terrain.get((x, y), sheet.base),
                            "furniture": sheet.paint[index].asset if index is not None else None})
                if spec := equipment.get((x, y, sheet.z)):
                    row[-1].update(spec.preview())
            rows.append(row)
        yield {"omt": (a, b, sheet.z), "id": f"{a}_{b}_{sheet.z}", "cells": rows}


def floor_preview(repo, sheet):
    return engine_preview.draft_floors(_samples(repo, sheet, *direct_drawing.layers(repo, sheet)))[sheet.z]


class ComponentView(Model):
    layout: Name


def component_preview(repo, layout, render):
    """Use the same verified cells as placement, without a source map or a generated example."""
    if layout in repo.arrangements.details:
        (width, height), cells = repo.arrangements.detail(layout)
        paint = [direct_drawing.Paint(asset=asset, cells=[point])
                 for point, layers in cells.items() for asset in layers if asset]
    else:
        rows = repo.arrangements.drawing(layout)["rows"]
        width, height = len(rows[0]), len(rows)
        paint = [direct_drawing.Paint(asset=asset, cells=[point])
                 for point, asset in Placement(layout=layout, at=(0, 0)).fixtures(repo)]
    sheet = direct_drawing.Sheet(z=0, base="t_floor", tiles=[(0, 0)], paint=paint)
    image = render(0, floor_preview(repo, sheet), (0, 0, width - 1, height - 1))
    image.source = f"Component {layout}"
    return image


def floor_bounds(sheet):
    xs, ys = zip(*sheet.tiles)
    return (min(xs) * OMT_SIZE, min(ys) * OMT_SIZE,
            (max(xs) + 1) * OMT_SIZE - 1, (max(ys) + 1) * OMT_SIZE - 1)


def inspect(repo, workspace):
    """Build renderer input, coordinate grids and structural feedback from the same saved drawing."""
    samples, bounds, grids, errors = [], {}, [], []
    vertical = defaultdict(list)
    walkable, perimeter, thick_walls = set(), set(), set()
    for stair in workspace.stairs:
        vertical[stair.lower].append(stair.upper)
        vertical[stair.upper].append(stair.lower)
    display = workspace.drawing
    if workspace.reservations:
        display = workspace.furnish(repo, [Additions(z=s.z) for s in display.floors])
    for sheet, visible in zip(workspace.drawing.floors, display.floors, strict=True):
        z = sheet.z
        terrain, furniture = direct_drawing.layers(repo, visible)
        walls = set()
        try:
            direct_drawing.lower(repo, sheet, direct_drawing.Labels(z=z, spaces=[]), [])
        except (SpatialError, ValidationError) as error:
            errors.append(f"z={z} {str(error)[:500]}")
        bounds[z] = floor_bounds(sheet)
        for sample in _samples(repo, visible, terrain, furniture):
            samples.append(sample)
            a, b, _ = sample["omt"]
            rows = sample["cells"]
            for y, row in enumerate(rows, b * OMT_SIZE):
                for x, cell in enumerate(row, a * OMT_SIZE):
                    asset = cell["terrain"]
                    tile = repo.tile_catalog[asset]
                    family = repo.structural_families[asset]
                    # Natural bedrock fills underground levels. Openings interrupt a solid run.
                    if family == "walls" and asset != "t_rock" and barrier(tile):
                        walls.add((x, y))
                    if ("NO_FLOOR" not in tile["flags"] and asset != "t_open_air"
                            and family != "windows" and (not barrier(tile) or doors(tile))):
                        walkable.add((x, y, z))
            if len(grids) < 8:
                grids.append({"z": z, "origin": (a * OMT_SIZE, b * OMT_SIZE), **tile_grid(rows)})
            if z == 0:
                for dx, dy in DIRECTIONS.values():
                    if (a + dx, b + dy) not in sheet.tiles:
                        offset = OMT_SIZE - 1 if dx + dy > 0 else 0
                        perimeter.update((a * OMT_SIZE + (offset if dx else i), b * OMT_SIZE + (offset if dy else i), 0)
                                         for i in range(OMT_SIZE))
        thick_walls.update((z, rect) for rect in _thick_walls(walls))
    errors.extend(_wall_errors(thick_walls, workspace.plan.wall_exceptions))
    for point in vertical:
        if not any(p in walkable and p not in vertical for p in nearby(point)):
            errors.append(f"Leave a walkable landing next to stairs at {point}.")
    # Structural reachability allows closed doors. Report deliberately sealed areas without opening them.
    remaining = walkable.copy()
    for point in perimeter:
        if point in remaining:
            remaining.difference_update(reachable_points(point, remaining.__contains__, vertical))
    isolated = []
    while remaining and len(isolated) < 16:
        start = min(remaining, key=lambda p: p[::-1])
        area = reachable_points(start, remaining.__contains__, vertical)
        isolated.append({"at": start, "cells": len(area)})
        remaining.difference_update(area)
    feedback = {"errors": errors, "isolated_from_site_edge": isolated, "grids": grids}
    if workspace.reservations:
        feedback["reserved_fixtures"] = [r.model_dump(exclude_defaults=True) for r in workspace.reservations]
    if workspace.resolved:
        feedback["resolved"] = {name: part.model_dump() for name, part in workspace.resolved.items()}
    return feedback, engine_preview.draft_floors(samples), bounds
