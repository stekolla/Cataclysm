"""Construction-backed stages of a location generation draft."""

import os
import re
from collections import defaultdict
from itertools import islice
from typing import Annotated, ClassVar, Literal

from pydantic import Field, StrictInt, model_validator

from . import (
    architecture_study, arrangements, building_details, design_evidence, direct_drawing, drawing_workspace,
    furniture_examples, parking, precedents, reference_policy, settings, siting, spatial_observations, stocking, structures,
)
from .construction import (
    Area, Boundary, Construction, ConstructionScope, Edge, NamedRoute, Plan, Planar, PlanGeometry, ScopeRegion, Space,
)
from .design import (
    MAX_FLOOR_SIDE, MAX_SURFACES_PER_FLOOR, Description, Model, Name, OMT_SIZE, Position, Position3, Sketch,
    SpatialError, points,
)
from .design_session import MapSpace, entry
from .discovery import Preferences
from .furnishing import ArrangementShape, FurnishingArrangement, Plant, Sign, check_part, project
from .population import ConstructionPopulation, ExactItem, Stock
from .siting import SiteIntent
from .study_geometry import ShapeChange

RESOLVE = "resolve_contract"
INFER = "infer_function"
PROPERTY = "property_program"
CONTRAST = "architectural_contrast"
GRAMMAR = "architectural_grammar"
DECISIONS = "architectural_decision"
SPATIAL = "spatial_program"
OPTIONS = "draw_alternatives"
COMPARE = "compare_alternatives"
BRIEF = "architectural_brief"
DETAIL = "architectural_detail"
INDEPENDENT = "independent_architecture_review"
DIRECTION = "site_concept"
DRESS = "furnish_drawing"
PROGRAM = "functional_program"
ARCHITECTURE = "construct_architecture"
CRITIQUE = "architecture_review"
FURNISH = "construct_furnishings"
POPULATE = "construct_population"
SCENE = "storytelling"
REVIEW = "construction_review"
REVISE = "construction_revision"
PRESENT = "finish_construction"
MAX_REVIEW_CORRECTIONS = 2
MAX_BACKTRACKS = 3
BRIEFING = (PROPERTY, CONTRAST, GRAMMAR, DECISIONS, SPATIAL, OPTIONS, COMPARE, BRIEF)
DRAWING_STAGES = (DETAIL, DIRECTION, DRESS)
REVISING_DRAWING = "Revising the drawing"
STAGES = (RESOLVE, PROPERTY, CONTRAST, GRAMMAR, DECISIONS, SPATIAL, OPTIONS, COMPARE, BRIEF, DETAIL, INDEPENDENT,
          DIRECTION, DRESS, ARCHITECTURE, FURNISH, POPULATE, SCENE, "compile", REVIEW)
LEGACY_STAGES = (RESOLVE, DIRECTION, PROGRAM, ARCHITECTURE, CRITIQUE, FURNISH, POPULATE, SCENE, "compile", REVIEW)
ACTIONS = {
    RESOLVE: "Resolving the location contract",
    INFER: "Identifying the location function",
    PROPERTY: "Deciding what belongs on the property",
    CONTRAST: "Contrasting architectural styles",
    GRAMMAR: "Defining the architectural style",
    DECISIONS: "Choosing the architectural approach",
    SPATIAL: "Planning spaces for the assigned concept",
    OPTIONS: "Sketching the property",
    COMPARE: "Comparing the rendered sketches",
    BRIEF: "Checking site placement",
    DETAIL: "Developing the selected floor plan",
    INDEPENDENT: "Reviewing the design against its intent",
    DIRECTION: "Inspecting the floor plan",
    DRESS: "Furnishing the accepted drawing",
    CRITIQUE: "Comparing constructed architectural studies",
    PROGRAM: "Developing the functional program",
    ARCHITECTURE: "Defining construction details",
    FURNISH: "Arranging the furnishings",
    POPULATE: "Stocking the location",
    SCENE: "Revising grounds, equipment and details",
    REVIEW: "Reviewing and correcting the location",
    REVISE: "Planning the requested revision",
}


class SiteConstraints(Model):
    max_ground_tiles: int | None = Field(default=None, ge=1, le=25)
    frontage: Edge | None = None
    notes: Description | None = None


class FunctionChoice(Model):
    location_function: Name | None = None
    explanation: Description


class Stroke(Model):
    mark: Annotated[str, Field(pattern=r"^[!-~]$")]
    meaning: Name
    cells: list[Annotated[list[StrictInt], Field(min_length=2, max_length=4)]] = Field(min_length=1, max_length=128)


class Composition(Model):
    """Disposable ground-floor study. A mark conveys scale, never a construction command."""

    paint: list[Stroke] = Field(min_length=2, max_length=180)

    def drawing(self, siting):
        owned = {parcel.omt for parcel in siting.parcels}
        legend = {}
        cells = {}
        for stroke in self.paint:
            if legend.setdefault(stroke.mark, stroke.meaning) != stroke.meaning:
                raise SpatialError("site", f"Give {stroke.mark} a single meaning in the sketch.")
            for shape in stroke.cells:
                if len(shape) == 3:
                    raise SpatialError("site", f"Use [x,y] or inclusive [x,y,right,bottom] for {stroke.meaning}.")
                x, y, right, bottom = shape * 2 if len(shape) == 2 else shape
                if not (0 <= x <= right < MAX_FLOOR_SIDE and 0 <= y <= bottom < MAX_FLOOR_SIDE):
                    raise SpatialError("site", f"Check inclusive sketch bounds for {stroke.meaning} at {shape}.")
                for j in range(y, bottom + 1):
                    for i in range(x, right + 1):
                        if (i // OMT_SIZE, j // OMT_SIZE) not in owned:
                            raise SpatialError("site", f"{stroke.meaning} at {(i, j)} falls outside owned land.")
                        cells[i, j] = stroke.mark
        # Only send painted parcels. Keep gaps between parcels out of the drawing.
        panels = []
        for a, b in sorted({(x // OMT_SIZE, y // OMT_SIZE) for x, y in cells}):
            left, top = a * OMT_SIZE, b * OMT_SIZE
            panels.append({"origin": [left, top], "rows": [
                "".join(cells.get((left + i, top + j), " ") for i in range(OMT_SIZE))
                for j in range(OMT_SIZE)
            ]})
        return {"legend": legend, "panels": panels}


class SiteBrief(Model):
    composition: Composition | None = None
    siting: SiteIntent
    reference_lessons: Description
    history_and_identity: Description
    approach_and_reveal: Description
    risk_reward_and_retreat: Description

    def intent(self):
        return self.model_dump(exclude={"siting", "composition"})


class DrawSite(SiteBrief):
    drawing: direct_drawing.Drawing
    composition: None = None


class FurnishDrawing(Model):
    floors: list[drawing_workspace.Additions] = Field(min_length=1, max_length=5)


class DrawingInspection(spatial_observations.Inspection):
    preview: drawing_workspace.Changes | None = None
    fit: FurnishDrawing | None = None


class FurnishingInspection(spatial_observations.Inspection):
    preview: FurnishDrawing | None = None
    trial: Name | None = None
    save_as: Name | None = None


class FurnishSite(SiteBrief, FurnishDrawing):
    """Resume drawings saved before the site was decided in the first brief."""
    composition: None = None


class DrawingPatch(Model):
    corrections: list[direct_drawing.Correction] = Field(min_length=1, max_length=96)

    def apply(self, rejected):
        source = DrawSite.model_validate(rejected)
        source.drawing = direct_drawing.corrected(source.drawing, self.corrections)
        return source


class ComposedBrief(SiteBrief):
    composition: Composition


class SketchChoice(Model):
    selected: Literal[1, 2]
    comparison: Description
    history_and_identity: Description
    approach_and_reveal: Description
    risk_reward_and_retreat: Description


class SiteOption(Model):
    # A coarse thumbnail is design intent. Only Plan assigns cells or controls construction.
    diagram: list[Annotated[str, Field(min_length=1, max_length=40)]] = Field(min_length=2, max_length=24)
    legend: Description
    tradeoff: Description


class Direction(Model):
    siting: SiteIntent | None = None
    reference_lessons: Description
    history_and_identity: Description
    options: list[SiteOption] = Field(min_length=2, max_length=2)
    selected: Literal[1, 2]
    rationale: Description
    approach_and_reveal: Description
    risk_reward_and_retreat: Description

    def intent(self):
        return {**self.model_dump(exclude={"options", "selected", "siting"}),
                "site": self.options[self.selected - 1].model_dump()}


class SiteDirection(Direction):
    siting: SiteIntent


class Purpose(Model):
    name: Name
    purpose: Description
    activities: list[Name] = Field(max_length=12)
    supports: list[Name] = Field(default_factory=list, max_length=12)
    capacity: Description
    relationships: Description
    access: Literal["public", "private", "service", "restricted", "shared"]
    requirements: Description


class Pattern(ArrangementShape):
    repeat: int = Field(default=1, ge=1, le=24)
    stride: Position = (0, 0)

    def place(self, origin):
        anchors = [(origin[0] + x + i * self.stride[0], origin[1] + y + i * self.stride[1])
                   for x, y in self.anchors for i in range(self.repeat)]
        if len(anchors) > OMT_SIZE**2:
            raise SpatialError("arrangement", f"Too many repeats for {self.name}.")
        return FurnishingArrangement(**self.model_dump(exclude={"repeat", "stride", "anchors"}), anchors=anchors)


class GroundTreatment(Model):
    z: int = 0
    terrain: Name
    points: list[Position] = Field(default_factory=list, max_length=128)
    rectangles: list[tuple[int, int, int, int]] = Field(
        default_factory=list, max_length=32, description="Half-open [x,y,right_exclusive,bottom_exclusive].",
    )


class FixtureChange(Model):
    """Swap all unstocked instances of the original furniture ID in this group."""
    arrangement: Name
    original: Name
    replacement: Name


class Scene(Model):
    replace_fixture: list[FixtureChange] = Field(default_factory=list, max_length=16)
    equipment: list[parking.Equipment] = Field(default_factory=list, max_length=16)
    remove_equipment: list[Annotated[int, Field(ge=0)]] = Field(
        default_factory=list, max_length=16, description="Zero-based indices in accepted equipment.",
    )
    shifts: dict[Name, Position] = Field(default_factory=dict, max_length=96, description="Arrangement name to [dx,dy].")
    remove_items: list[Annotated[int, Field(ge=0)]] = Field(
        default_factory=list, max_length=96, description="Zero-based indices in accepted population.items.",
    )
    ground: list[GroundTreatment] = Field(default_factory=list, max_length=32)
    arrangements: list[Pattern] = Field(default_factory=list, max_length=96)
    items: list[ExactItem] = Field(default_factory=list, max_length=96)


class Station(Model):
    name: Name
    rows: list[Annotated[str, Field(min_length=1, max_length=48)]] = Field(default_factory=list, max_length=48)
    layout: Name | None = Field(default=None, description="Station library ID. Omit rows when using a layout.")
    at: Position = Field(default=(0, 0), description="Transformed station origin relative to space NW.")
    turn: Literal[0, 90, 180, 270] = Field(default=0, description="Clockwise degrees after mirroring.")
    mirror: bool = False
    repeat: int = Field(default=1, ge=1, le=24)
    stride: Position = Field(default=(0, 0), description="[dx,dy] between copies. Repeat includes original.")

    @model_validator(mode="after")
    def one_source(self):
        if bool(self.layout) == bool(self.rows):
            raise ValueError("Supply station rows or one library layout ID.")
        return self

    def cells(self):
        if self.layout:
            raise SpatialError("design", f"Expand {self.layout} before reading its cells.")
        width = max(map(len, self.rows))
        rows = [row.ljust(width, ".") for row in self.rows]
        yield from arrangements.transformed(rows, self.at, self.turn, self.mirror, self.repeat, self.stride)


class Drawing(Model):
    space: Name
    rows: list[Annotated[str, Field(min_length=1, max_length=48)]] = Field(min_length=1, max_length=48)
    legend: dict[str, Name]
    seeds: dict[str, Name] = Field(default_factory=dict, description="PLANT glyph to seed item ID only. Stock comes later.")

    @model_validator(mode="after")
    def normalize_padding(self):
        # Workspace diagrams use blanks outside irregular masks. Preserve explicit symbols.
        if " " not in self.legend:
            self.rows = [row.replace(" ", ".") for row in self.rows]
        return self

    def compact_axes(self):
        """Keep each occupied line and at most one aisle between adjacent groups."""
        def keep(lines):
            previous_empty = False
            for i, line in enumerate(lines):
                empty = all(c == "." for c in line)
                if not (empty and previous_empty):
                    yield i
                previous_empty = empty

        width = max(map(len, self.rows))
        rows = [row.ljust(width, ".") for row in self.rows]
        return list(keep(zip(*rows))), list(keep(rows))

    def compact(self):
        xs, ys = self.compact_axes()
        selected = (self.rows[y].ljust(xs[-1] + 1, ".") for y in ys)
        rows = ["".join(row[x] for x in xs) for row in selected]
        return self.model_copy(update={"rows": rows})

    def patterns(self):
        occupied = defaultdict(list)
        for y, row in enumerate(self.rows):
            for x, symbol in enumerate(row):
                if symbol == ".":
                    continue
                if symbol not in self.legend:
                    raise SpatialError("design", f"{self.space}: missing legend for {symbol!r} at {(x, y)}.")
                occupied[symbol].append((x, y))
        if unknown := self.seeds.keys() - occupied.keys():
            raise SpatialError("design", f"{self.space}: no planted squares for {sorted(unknown)}.")
        for symbol, anchors in occupied.items():
            asset = self.legend[symbol]
            part = {"at": (0, 0), "asset": asset}
            if symbol in self.seeds:
                part["native"] = {"kind": "plant", "seed": self.seeds[symbol]}
            if len(anchors) > OMT_SIZE**2:
                raise SpatialError("design", f"Split {asset} in {self.space} across multiple symbols.")
            yield Pattern(name=f"{self.space[:54]} {symbol} {asset[:22]}", space=self.space,
                          anchors=anchors, parts=[part])


class StationPlan(Model):
    space: Name
    stations: list[Station] = Field(min_length=1, max_length=32)
    legend: dict[str, Name] = Field(default_factory=dict)
    seeds: dict[str, Name] = Field(default_factory=dict, description="PLANT glyph to seed item ID only. Stock comes later.")

    def expanded(self, repo, *, allow_layouts=True):
        """Freeze library geometry into the normal checkpoint before trial fit or replay."""
        if not any(s.layout for s in self.stations):
            return self
        if not allow_layouts:
            raise SpatialError("design", "Use original station rows for this request.")
        legend = self.legend.copy()
        occupied = set(legend) | set(self.seeds) | {c for s in self.stations for row in s.rows for c in row}
        available = (c for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789" if c not in occupied)
        glyphs = {asset: c for c, asset in legend.items() if c not in self.seeds and len(c) == 1 and c not in ". "}
        stations = []
        for station in self.stations:
            if not station.layout:
                stations.append(station)
                continue
            stamp = repo.arrangements.drawing(station.layout)
            translation = {}
            for key, asset in stamp["legend"].items():
                if asset not in glyphs:
                    char = next(available, None)
                    if char is None:
                        raise SpatialError("design", f"Too many fixture symbols in {self.space}.")
                    legend[char] = asset
                    glyphs[asset] = char
                translation[key] = glyphs[asset]
            rows = [row.translate(str.maketrans(translation)) for row in stamp["rows"]]
            stations.append(station.model_copy(update={"layout": None, "rows": rows}))
        return self.model_copy(update={"legend": legend, "stations": stations})

    def patterns(self):
        """Keep related assets together so layout and stocking can address the real station."""
        self.draw()  # Check bounds, overlaps, missing symbols and seed references before expansion.
        for index, station in enumerate(self.stations, 1):
            parts = []
            for (x, y), symbol in station.model_copy(update={"repeat": 1}).cells():
                if not parts:
                    ox, oy = x, y
                part = {"at": (x - ox, y - oy), "asset": self.legend[symbol]}
                if symbol in self.seeds:
                    part["native"] = {"kind": "plant", "seed": self.seeds[symbol]}
                parts.append(part)
            if not parts or len(parts) > OMT_SIZE**2:
                raise SpatialError("design", f"Use 1 to {OMT_SIZE**2} occupied cells per station in {self.space}.")
            yield Pattern(name=f"{self.space[:30]} {index} {station.name[:44]}", space=self.space,
                          anchors=[(ox, oy)], parts=parts, repeat=station.repeat, stride=station.stride)

    def compact(self):
        # Keep station identities when squeezing shared aisles. A repeat's spacing may
        # change unevenly, so record the realized cells as a single movable group.
        xs, ys = self.draw().compact_axes()
        stations = []
        for station in self.stations:
            cells = dict(station.cells())
            rows = ["".join(cells.get((x, y), ".") for x in xs) for y in ys]
            stations.append(Station(name=station.name, rows=rows, at=(0, 0)))
        return self.model_copy(update={"stations": stations})

    def draw(self):
        cells = {}
        for station in self.stations:
            for (x, y), symbol in station.cells():
                if not (0 <= x < 48 and 0 <= y < 48) or (x, y) in cells:
                    raise SpatialError("design", f"{self.space}: {station.name} overlaps or exceeds the drawing "
                                       f"at {(x, y)}. Check offsets after rotation and repeat.")
                if symbol not in self.legend:
                    raise SpatialError("design", f"{self.space}: missing legend for {symbol!r} in {station.name}.")
                cells[x, y] = symbol
        if unknown := self.seeds.keys() - set(cells.values()):
            raise SpatialError("design", f"{self.space}: no planted squares for {sorted(unknown)}.")
        if not cells:
            raise SpatialError("design", f"{self.space}: supply a physical arrangement or omit this drawing.")
        xs, ys = zip(*cells)
        rows = ["".join(cells.get((x, y), ".") for x in range(max(xs) + 1)) for y in range(max(ys) + 1)]
        return Drawing(space=self.space, rows=rows, legend=self.legend, seeds=self.seeds)


class StudyIntent(Model):
    operation: Description
    compression: Description
    visible_evidence: Description
    route_choices: Description
    areas: list[list[Name]] = Field(min_length=1, max_length=8)


class Study(StudyIntent):
    strategies: list[Description] = Field(default_factory=list, max_length=2)
    # Previous drafts may have explicit local patterns instead of drawings.
    patterns: list[Pattern] = Field(default_factory=list, max_length=OMT_SIZE**2)
    drawings: list[Drawing | StationPlan] = Field(default_factory=list, max_length=36)
    composition: Description | None = None
    use_of_land: Description | None = None

    def groups(self):
        yield from self.patterns
        for drawing in self.drawings:
            yield from drawing.patterns()


class DrawnStudy(StudyIntent):
    strategies: list[Description] = Field(min_length=2, max_length=2)
    use_of_land: Description
    composition: Description
    drawings: list[StationPlan] = Field(min_length=1, max_length=36)

    @model_validator(mode="after")
    def omit_clear_approaches(self):
        # An all-dot sketch of a walk or drive supplies no fixtures. Its space and access
        # still belong to the program and must be realized in the subsequent layout.
        self.drawings = [d for d in self.drawings if d.seeds or any(s.layout for s in d.stations) or any(
            row.strip(". ") for station in d.stations for row in station.rows
        )]
        if not self.drawings:
            raise ValueError("Draw the defining equipment of at least one space.")
        return self


class Program(Model):
    title: Name
    identity: Description
    occupants: Description
    player_experience: Description
    loot: Description
    threats: Description
    site: Description
    intentions: list[settings.Intent] = Field(default_factory=list, max_length=24)
    provisions: list[building_details.Provision] = Field(default_factory=list, max_length=24)
    spaces: list[Purpose] = Field(min_length=1, max_length=36)
    study: Study | None = None


class DesignProgram(Program):
    provisions: list[building_details.Provision] = Field(max_length=24)
    study: DrawnStudy


class StationCorrection(Model):
    drawings: list[StationPlan] = Field(min_length=1, max_length=36)

    def apply(self, rejected):
        proposal = DesignProgram.model_validate(rejected)
        changed = {d.space for d in self.drawings}
        preserved = [d for d in proposal.study.drawings if d.space not in changed]
        proposal.study.drawings = preserved + self.drawings
        return DesignProgram.model_validate(proposal.model_dump())


class LayoutChange(Model):
    drawings: list[Drawing] = Field(default_factory=list, max_length=36, description="Replace a space's furnishing.")
    add: list[StationPlan] = Field(default_factory=list, max_length=36, description="Layer stations on free cells.")


class Alternative(LayoutChange):
    name: Name
    shifts: dict[Name, Position] = Field(default_factory=dict, max_length=96)


class SpatialChoice(Model):
    comparison: Description
    adopt: Name | None


class Borrow(Model):
    space: Name
    name: Name
    crop: tuple[StrictInt, StrictInt, StrictInt, StrictInt] = Field(
        description="First example's furniture rows, [left,top,right_exclusive,bottom_exclusive].",
    )
    at: Position = Field(description="Local target position after mirroring and clockwise rotation.")
    mirror: bool = False
    turn: Literal[0, 90, 180, 270] = 0
    replace: dict[str, Name] = Field(default_factory=dict, description="Example letter to furniture ID or '.' to omit.")

    def station(self, reference):
        if not reference:
            raise SpatialError("design", "No generated example available to borrow from.")
        x, y, right, bottom = self.crop
        rows = reference["rows"]
        if not (0 <= x < right <= len(rows[0]) and 0 <= y < bottom <= len(rows)):
            raise SpatialError("geometry", "Crop inside the example rows with exclusive right and bottom.")
        rows = [row[x:right] for row in rows[y:bottom]]
        glyphs = set("".join(rows)) - {"."}
        if self.replace.keys() - glyphs:
            raise SpatialError("design", "Replace only letters in the cropped example.")
        legend = {c: self.replace.get(c, reference["legend"][c]) for c in sorted(glyphs)}
        rows = ["".join(c if legend.get(c, ".") != "." else "." for c in row) for row in rows]
        if not any(c != "." for row in rows for c in row):
            raise SpatialError("design", "The selected crop has no fixtures.")
        station = Station(name=self.name, at=self.at, mirror=self.mirror, turn=self.turn, rows=rows)
        return StationPlan(space=self.space, stations=[station], legend={k: v for k, v in legend.items() if v != "."})


class RoomDetail(Model):
    space: Name
    at: Position
    kind: Literal["item", "item_group"]
    id: Name


class ComposeArea(LayoutChange):
    equipment: list[parking.Equipment] = Field(default_factory=list, max_length=16)
    nested: list[arrangements.NativeLayout] = Field(default_factory=list, max_length=16)
    borrow: list[Borrow] = Field(default_factory=list, max_length=12)
    details: list[RoomDetail] = Field(default_factory=list, max_length=24)
    new_or_changed: list[settings.Intent] = Field(default_factory=list, max_length=8)
    drop_intentions: list[Name] = Field(default_factory=list, max_length=8)
    shifts: dict[Name, Position] = Field(default_factory=dict, max_length=96)
    compare: bool = False
    remove: list[Name] = Field(default_factory=list, max_length=96, description="Fitted arrangement names to remove.")
    retain: list[Name] = Field(default_factory=list, max_length=36, description="Space names only.")


class AreaPreview(Model):
    space: Name
    seed: Literal[11, 29] = 11
    proposal: ComposeArea | None = None
    trial: Name | None = None


class AssetCorrection(Model):
    replacements: dict[Name, Name] = Field(min_length=1, max_length=24)

    def apply(self, model, rejected):
        """Only substitute asset IDs. Preserve names, geometry, narrative and the rejected checkpoint."""
        proposal = model.model_validate(rejected)
        used = set()

        def replace(ident):
            if ident in self.replacements:
                used.add(ident)
                return self.replacements[ident]
            return ident

        if isinstance(proposal, DesignProgram):
            for detail in proposal.provisions:
                detail.evidence = [replace(asset) for asset in detail.evidence]
        if isinstance(proposal, ComposeArea):
            for detail in proposal.details:
                detail.id = replace(detail.id)
            for stamp in proposal.borrow:
                stamp.replace = {k: replace(v) for k, v in stamp.replace.items()}
        if isinstance(proposal, (DesignProgram, ComposeArea)):
            drawings = proposal.study.drawings if isinstance(proposal, DesignProgram) else [*proposal.drawings, *proposal.add]
            for drawing in drawings:
                drawing.legend = {key: replace(value) for key, value in drawing.legend.items()}
                drawing.seeds = {key: replace(value) for key, value in drawing.seeds.items()}
        else:
            for item in proposal.items:
                item.item = replace(item.item)
            for layer in proposal.ground:
                layer.terrain = replace(layer.terrain)
            for group in proposal.arrangements:
                for part in group.parts:
                    part.asset = replace(part.asset)
                    if isinstance(part.native, Plant):
                        part.native.seed = replace(part.native.seed)
        if missing := self.replacements.keys() - used:
            raise SpatialError("asset", f"IDs not found in the rejected asset fields: {sorted(missing)}.")
        return proposal


class Finish(Model):
    floor: Name | None = None
    wall: Name | None = None


Installation = dict[Name, list[Position | tuple[int, int, int]]]


class FirstLayout(PlanGeometry):
    equipment: list[parking.Equipment] = Field(default_factory=list, max_length=96)
    nested: list[arrangements.NativeLayout] = Field(default_factory=list, max_length=96)
    assign: dict[Name, Name] = Field(default_factory=dict)
    install: Installation = Field(default_factory=dict)
    reshape: list[ShapeChange] = Field(default_factory=list, max_length=24)

    compact_spaces: list[Name] = Field(default_factory=list, max_length=36)
    redraw: list[Drawing] = Field(default_factory=list, max_length=36)
    shifts: dict[Name, Position] = Field(default_factory=dict)
    finishes: dict[Name, Finish] = Field(default_factory=dict)

    @model_validator(mode="after")
    def expand_changes(self):
        if not self.reshape:
            return self
        for change in self.reshape:
            change.apply(self.levels())
        self.reshape = []
        # Validate generated outlines too, including the vertex bound.
        for _, level in self.levels():
            for room in level.spaces:
                type(room).model_validate(room.model_dump())
                room.outline()
        return self


class StudyEdit(Model):
    z: int = 0
    collection: Literal["spaces", "areas", "boundaries", "openings", "fixtures", "reserves", "access",
                        "gutters", "parking", "stairs", "routes", "equipment", "nested"]
    index: int | None = Field(default=None, ge=0)
    value: dict | Position | None = None


def edit_records(data, edits):
    levels = {floor.get("z", 0): floor for floor in data.get("floors") or []} or {0: data}
    changed = set()
    drops = []
    for change in edits:
        key = change.collection
        owner = levels.get(change.z) if key in Planar.model_fields else data
        if owner is None:
            raise ValueError(f"No study floor {change.z}")
        entries = owner[key]
        i = change.index
        if i is None:
            if change.value is None:
                raise ValueError("Appended entries need a value.")
            entries.append(change.value)
            continue
        target = (id(entries), i)
        if i >= len(entries) or target in changed:
            raise ValueError(f"Missing or repeated {key} index {i}")
        changed.add(target)
        if change.value is None:
            drops.append((entries, i))
        else:
            entries[i] = change.value
    for entries, i in sorted(drops, key=lambda pair: pair[1], reverse=True):
        entries.pop(i)


class DetailEdit(Model):
    collection: ClassVar[str] = "edits"
    index: StrictInt | None = Field(default=None, ge=0)
    value: dict | None = Field(default=None, description="One complete entry from submit_design.edits.")


class DetailPatch(Model):
    """Use the original detail schema to validate the merged submission once."""

    edits: list[DetailEdit] = Field(default_factory=list, max_length=96)
    siting: dict | None = Field(default=None, description="Complete replacement for submit_design.siting.")

    def apply(self, rejected):
        if not self.edits and self.siting is None:
            raise ValueError("Change at least one edit or the siting.")
        data = {**rejected, "edits": list(rejected["edits"])}
        edit_records(data, self.edits)
        if self.siting is not None:
            data["siting"] = self.siting
        return drawing_workspace.Detail.model_validate(data)


class RegistrationEdit(StudyEdit):
    collection: Literal["spaces", "openings", "reserves", "access", "gutters", "parking", "stairs",
                        "routes", "equipment", "nested", "corrections", "equipment_corrections"]


class RegistrationPatch(Model):
    edits: list[RegistrationEdit] = Field(min_length=1, max_length=96)

    def apply(self, rejected):
        data = direct_drawing.Registration.model_validate(rejected).model_dump(by_alias=True)
        edit_records(data, self.edits)
        return direct_drawing.Registration.model_validate(data)


class ShellAdjustment(PlanGeometry):
    """Revisiting the fitted shell before stocking cannot create a population."""
    arrangements: list[FurnishingArrangement] = Field(default_factory=list, max_length=OMT_SIZE**2)


class ShellEdit(StudyEdit):
    collection: Literal["spaces", "areas", "boundaries", "openings", "fixtures", "reserves", "access",
                        "gutters", "parking", "stairs", "routes", "arrangements"]


class ShellPatch(Model):
    edits: list[ShellEdit] = Field(min_length=1, max_length=96)

    def apply(self, source, model=ShellAdjustment):
        layout = model.model_validate({k: v for k, v in source.items() if k in model.model_fields})
        data = layout.model_dump(mode="json", by_alias=True)
        edit_records(data, self.edits)
        # Preserve omitted stock, drainage and other inherited records when repairing a partial proposal.
        fields = layout.model_fields_set | {edit.collection for edit in self.edits}
        return model.model_validate({key: value for key, value in data.items() if key in fields})


class StudyPatch(Model):
    reshape: list[ShapeChange] = Field(default_factory=list, max_length=24)
    assign: dict[Name, Name] = Field(default_factory=dict)
    install: Installation = Field(default_factory=dict)
    approaches: dict[Name, Position] = Field(default_factory=dict)
    edits: list[StudyEdit] = Field(default_factory=list, max_length=96)
    redraw: list[Drawing] | None = Field(default=None, max_length=36)
    compact_spaces: list[Name] | None = Field(default=None, max_length=36)
    shifts: dict[Name, Position | None] = Field(default_factory=dict)
    finishes: dict[Name, Finish] = Field(default_factory=dict)

    def apply(self, source):
        # Edit serialized geometry so intermediate records cannot mutate an accepted study.
        data = FirstLayout.model_validate(source).model_dump(mode="json", by_alias=True)
        edit_records(data, self.edits)
        if self.approaches:
            rooms = {s["name"]: s for level in data["floors"] or [data] for s in level["spaces"]}
            for name, at in self.approaches.items():
                if name not in rooms:
                    raise ValueError(f"Unknown space for approach: {name}")
                rooms[name]["approach"] = at
        data["reshape"] = self.reshape
        data["assign"].update(self.assign)
        data["install"].update(self.install)
        if self.redraw is not None:
            data["redraw"] = self.redraw
        if self.compact_spaces is not None:
            data["compact_spaces"] = self.compact_spaces
        for name, offset in self.shifts.items():
            if offset is None:
                data["shifts"].pop(name, None)
            else:
                data["shifts"][name] = offset
        data["finishes"].update(self.finishes)
        return FirstLayout.model_validate(data)


class Trial(Model):
    study: Literal[1, 2]
    name: Name
    change: StudyPatch


class Appraisal(Model):
    strength: Description
    questionable_space: Description | None = None
    missed_opportunity: Description | None = None


class ReviewChoice(Model):
    unfinished: dict[Name, Description] = Field(default_factory=dict)
    comparison: Description
    weakest_relationship: Description | None = None
    selected: Literal[1, 2]
    decision: Literal["accept", "refine", "reconsider", "limited"]
    instruction: Description | None = None

    @model_validator(mode="after")
    def actionable(self):
        if self.decision != "accept" and not self.instruction:
            raise ValueError("Describe the architectural change and its intended effect.")
        return self


class ArchitecturalReview(ReviewChoice):
    appraisal: list[Appraisal] = Field(default_factory=list, max_length=2)
    tested_change: Name | None = None
    outcome: Literal["resolved", "superseded", "retained", "outstanding"] | None = None
    evidence: Description | None = None


class Comparison(ReviewChoice):
    tested_change: Name | None = None
    appraisal: list[Appraisal] = Field(min_length=1, max_length=2)
    decision: Literal["accept", "refine", "reconsider"]


class Verification(ReviewChoice):
    decision: Literal["accept", "limited"]
    outcome: Literal["resolved", "superseded", "retained", "outstanding"]
    evidence: Description

    @model_validator(mode="after")
    def disposition(self):
        if (self.decision == "limited") != (self.outcome == "outstanding"):
            raise ValueError("Use limited and an instruction for an outstanding finding.")
        return self


class Selection(ArchitecturalReview):
    decision: Literal["accept"]


class Studio(Model):
    """Only validated geometry submissions. The program stays immutable until selection."""
    source: Program | None = None
    layouts: list[FirstLayout] = Field(default_factory=list, max_length=3)
    reviews: list[ArchitecturalReview] = Field(default_factory=list, max_length=2)
    discarded: list[str] = Field(default_factory=list)
    chosen: int | None = None
    reviewed: list[list[int]] = Field(default_factory=list, max_length=2)

    def order(self, ident):
        order = list(range(len(self.layouts)))
        if self.reviews:
            order = list(dict.fromkeys([self.chosen, order[-1]]))
        # Stable across interruption. Keep authorship and submission order out of the review.
        return order[::-1] if sum(ident.encode()) % 2 else order


class ArchitecturalSubmission(PlanGeometry):
    program: Program | None = None


class ArchitecturalRevision(Plan, ArchitecturalSubmission):
    """An architectural submission with optional replacements for its dependencies."""


class FurnishingFit(Model):
    arrangements: list[FurnishingArrangement] = Field(max_length=OMT_SIZE**2)


class Furnishings(FurnishingFit):
    population: ConstructionPopulation | None = None


PopulationRef = Annotated[str, Field(pattern=r"^(stock|terrain_stock|items|encounters):[0-9]{1,3}$")]


class Edit(Model):
    base: Literal["accepted", "rejected"] = "accepted"


class PopulationEdit(Edit):
    leave_empty: list[Position3] = Field(
        default_factory=list, max_length=OMT_SIZE**2, description="Absolute [x,y,z] cells to keep empty after edits.",
    )
    remove_population: list[PopulationRef] = Field(
        default_factory=list, max_length=OMT_SIZE**2, description="Original field:index in the chosen base, zero-based.",
    )
    add_population: ConstructionPopulation = Field(default_factory=ConstructionPopulation)


class FurnishingFitEdit(Edit):
    overlays: list[Drawing | StationPlan] = Field(default_factory=list, max_length=36)
    arrangements: list[FurnishingArrangement] = Field(default_factory=list, max_length=OMT_SIZE**2)
    remove_arrangements: list[Name] = Field(default_factory=list, max_length=OMT_SIZE**2)


class FurnishingEdit(FurnishingFitEdit, PopulationEdit):
    """Change furnishings and any affected stock in one submission."""


MAX_FURNISHING_TRIALS = 4


class DecisionState(Model):
    room_example: dict | None = None
    companion_example: dict | None = None
    empty_workspace: bool = False
    scope_notes: list[str] = Field(default_factory=list)
    stage: str
    lookups: list[dict] = Field(default_factory=list)
    lookup_rounds: int = Field(default=0, ge=0)
    furnishing_trials: dict[Name, FurnishDrawing | ComposeArea] = Field(
        default_factory=dict, max_length=MAX_FURNISHING_TRIALS,
    )
    rejected: dict | None = None
    issue: dict | None = None
    failures: list[str] = Field(default_factory=list)

    def restrict_references(self, policy):
        if not policy.full_plans:
            self.room_example = self.companion_example = None
        removed = set()
        for name, proposal in self.furnishing_trials.items():
            if isinstance(proposal, FurnishDrawing):
                if not policy.use_components and any(part.arrangements for part in proposal.floors):
                    removed.add(name)
                continue
            stamps = any(station.layout for plan in proposal.add for station in plan.stations)
            if (proposal.borrow and not policy.full_plans) or (not policy.use_components and (proposal.nested or stamps)):
                removed.add(name)
        for name in removed:
            del self.furnishing_trials[name]

        def keep(row):
            if not policy.allows(row["tool"]):
                return False
            if not policy.furnished_examples and row["tool"] in {"inspect_location", "study_sites", "view_reference"}:
                # A saved lookup may predate a change to terrain-only access.
                return False
            args = row.get("arguments") or {}
            if args.get("save_as") in removed or args.get("trial") in removed:
                return False
            if not policy.use_components and row["tool"] in {"check_area", "inspect_drawing", "preview_area"}:
                # Unsaved trials can include a complete component proposal.
                return not any(key in args for key in ("preview", "fit", "proposal", "add", "nested"))
            return True

        self.lookups = [row for row in self.lookups if keep(row)]


class ReviewFinding(Model):
    region: ScopeRegion | None = None
    severity: Literal["blocking", "significant", "limitation"]
    issue: Description
    correction: Description
    player_test: Description | None = None
    stage: Literal["construct_architecture", "construct_furnishings", "construct_population", "storytelling"]


class Review(Model):
    findings: list[ReviewFinding] = Field(max_length=10)


class Resolution(Model):
    status: Literal["resolved", "superseded", "retained", "outstanding"]
    evidence: Description


class SiteReview(Model):
    architecture: Resolution | None = None
    building_completeness: Description | None = None
    brief_and_observable_evidence: Description | None = None
    massing_and_approach: Description
    largest_voids_and_working_scale: Description
    findings: list[ReviewFinding] = Field(max_length=10)


class ActionableFinding(ReviewFinding):
    player_test: Description


class SiteVerdict(SiteReview):
    building_completeness: Description = Field(
        description="Which supporting uses and building services are evident, combined, missing or unnecessary?"
    )
    brief_and_observable_evidence: Description
    findings: list[ActionableFinding] = Field(max_length=10)


class RoomComparison(SiteVerdict):
    winner: Literal["A", "B", "tie"]
    comparison: Description


class TrialVerdict(SiteVerdict):
    choice: Literal["keep_original", "adopt_candidate"]
    comparison: Description


class RevisionRecord(Model):
    stage: str
    objective: str
    outcome: Literal["attempted", "retained", "resolved", "adopted", "abandoned", "required"]
    evidence: str


class Baseline(Model):
    plan: Plan
    program: Program | None
    revision: int
    evidence: list[str]
    data_hash: str
    output_hash: str
    bounds: dict[int, tuple[int, int, int, int]]
    findings: list[ReviewFinding]
    attempts: int = 0

    def local_scope(self):
        # Earlier drafts can already be in a trial without an explicit region.
        region = next((f.region for f in self.findings if f.severity == "significant"), None)
        if region:
            return ConstructionScope(name="Optional change", regions=[region])

    def objective(self):
        return " ".join(f.player_test or f.issue for f in self.findings if f.severity == "significant")


def finish_trial(draft, adopt, reason):
    base = draft.baseline
    draft.revision_log.append(RevisionRecord(
        stage=correction_stage(base.findings), objective=base.objective(),
        outcome="adopted" if adopt else "abandoned", evidence=reason,
    ))
    if not adopt:
        draft.construction_plan = base.plan
        draft.functional_program = base.program
        draft.construction_revision = draft.native_capture_revision = base.revision
        draft.validated_data, draft.validated_output = base.data_hash, base.output_hash
        draft.evidence = base.evidence
        draft.review_findings = [
            f if f.severity == "blocking" else f.model_copy(update={"severity": "limitation"})
            for f in base.findings
        ]
    else:
        draft.review_findings.extend(f for f in base.findings if f.severity == "limitation")
    draft.baseline = None
    draft.decision = None
    draft.revision_route = None
    draft.attempts = 0
    draft.issues = []
    draft.stage = PRESENT


class FollowupVerdict(SiteVerdict):
    architecture: Resolution

    @model_validator(mode="after")
    def check_unresolved(self):
        if self.architecture.status == "outstanding" and not self.findings:
            raise ValueError("Record the outstanding architectural issue as a correction or limitation.")
        return self


class ReviewRecord(Model):
    scope_notes: list[str] = Field(default_factory=list)
    calls: int
    verdict: TrialVerdict | SiteReview


class Replan(Model):
    reason: Description


class RevisionRoute(Model):
    stage: Literal["construct_architecture", "construct_furnishings", "construct_population", "storytelling"]
    reason: Description


class RequiredRevisit(RevisionRoute):
    stage: Literal["construct_architecture", "construct_furnishings", "construct_population"]
    source: Literal["brief", "game_contract", "construction_error"]
    requirement: Description
    blocked_because: Description


def parking_options(repo, draft, layout):
    """Try nearby translations on copies. Only offer rows that pass the complete study."""
    for index, row in enumerate(layout.parking[:2]):
        x, y = row.at
        for dx, dy in ((0, -1), (0, 1), (-1, 0), (1, 0), (0, -2), (0, 2), (-2, 0), (2, 0)):
            option = layout.model_copy(deep=True)
            option.parking[index].at = (x + dx, y + dy)
            try:
                build_study(repo, draft, option)
            except ValueError:
                continue
            yield {"row": index, "at": option.parking[index].at}


def spatial_checks(rejected):
    """Report interacting mask conflicts together, without making design choices."""
    checks = []
    for level in rejected.get("floors") or [rejected]:
        occupied = {}
        for row in level.get("spaces", []):
            try:
                room = Space.model_validate(row)
                cells = points(room.outline(), level.get("z", 0))
            except ValueError as error:
                checks.append(str(error)[:200])
                continue
            approach = (*room.approach, level.get("z", 0))
            if approach not in cells:
                nearest = sorted(cells, key=lambda p: (abs(p[0] - approach[0]) + abs(p[1] - approach[1]), p))
                checks.append([room.name, "approach outside, nearby mask cells", nearest[:3]])
            shared = cells.intersection(occupied)
            if shared:
                checks.append([room.name, "overlaps", occupied[min(shared)], min(shared)])
            occupied.update(dict.fromkeys(cells, room.name))
    return checks[:8]


MODELS = {
    INFER: FunctionChoice,
    PROPERTY: drawing_workspace.PropertyProgram,
    CONTRAST: drawing_workspace.StyleStudy,
    GRAMMAR: drawing_workspace.ArchitecturalGrammar,
    DECISIONS: drawing_workspace.Shortlist,
    SPATIAL: drawing_workspace.SpatialProgram,
    OPTIONS: drawing_workspace.RoughSketch,
    COMPARE: drawing_workspace.SketchComparison,
    BRIEF: drawing_workspace.ArchitecturalBrief,
    DETAIL: drawing_workspace.Detail,
    INDEPENDENT: drawing_workspace.IndependentReview,
    DIRECTION: drawing_workspace.Plan,
    DRESS: FurnishDrawing,
    ARCHITECTURE: ArchitecturalSubmission,
    FURNISH: FurnishingFit,
    POPULATE: ConstructionPopulation,
    SCENE: Scene,
    REVIEW: Review,
    REVISE: RevisionRoute,
}


def _functions(index):
    for ident in sorted(index.public["location_function"]):
        function = index.require("location_function", ident)["definition"]
        yield {"id": ident, "purpose": function["purpose"], "context": function["placement_context"]}


def find_functions(repo, query, context=None, *, limit=8):
    """Shortlist uses for inference. Explicit lookup always searches the full catalog."""
    records = {f["id"]: f for f in _functions(repo.design) if not context or context == f["context"]}
    query = query.strip().casefold()
    if not records or not query:
        return list(records.values())[:limit]
    exact = "_".join(query.split())
    if exact in records:
        return [records[exact]]
    try:
        ranked = repo.discovery.rank(("location_function",), query, records)
    except (ImportError, OSError, RuntimeError):
        # Keep ID and purpose lookup available even when the local index cannot open.
        def words(text):
            return set(re.findall(r"[^\W_]+", text.casefold()))

        terms = words(query) - {"a", "an", "the", "in", "of", "and", "with", "for", "to", "on", "at"}
        scores = {i: (len(terms & words(i)), len(terms & words(f["purpose"]))) for i, f in records.items()}
        ranked = sorted((i for i in scores if any(scores[i])), key=scores.get, reverse=True)
    return [records[i] for i in ranked[:limit]]


def catalog(index):
    return {
        "functions": list(_functions(index)),
        "difficulties": [
            {"id": row["id"], "rank": row["rank"], "primary_reward_tier": row["primary_reward_tier"]}
            for row in sorted(
                (index.difficulty(ident)["definition"] for ident in index.public["location_difficulty"]),
                key=lambda value: (value["rank"], value["id"]),
            )
        ],
    }


def _check_activity_ids(contract, performed, supporting=()):
    function = contract["function"]["definition"]
    required = set(function["required_activities"])
    permitted = required | set(function["optional_activities"])
    if missing := required - performed:
        raise SpatialError("design", f"Missing required activities: {', '.join(sorted(missing))}.")
    if extra := performed.union(supporting) - permitted:
        raise SpatialError("design", f"Activities outside this location contract: {', '.join(sorted(extra))}.")


def check_activities(contract, performed, supporting):
    _check_activity_ids(contract, performed, supporting)
    function = contract["function"]["definition"]
    if missing := supporting - performed:
        raise SpatialError("design", f"Supporting spaces name activities no space performs: {', '.join(sorted(missing))}.")

    if function.get("reward_policy", "required") != "required":
        return
    difficulty = contract["difficulty"]["definition"]
    tier = difficulty["primary_reward_tier"]
    rewards = [row["definition"]["id"] for row in contract["activities"]
               if row["definition"].get("primary_reward_tier") == tier]
    if not performed.intersection(rewards):
        raise SpatialError(
            "design", f"{function['id']} at {difficulty['id']} difficulty requires a {tier} primary reward. "
            f"None of the selected activities supports one. Include {' or '.join(rewards)} in an appropriate space.",
        )


def construction_scope(site, focus):
    if focus.bounds:
        left, top, right, bottom = focus.bounds
    else:
        left, top = 0, 0
        right = bottom = MAX_FLOOR_SIDE - 1
    regions = []
    for floor in site.architecture.floors:
        if floor.z != focus.z:
            continue
        for tx, ty in sorted(floor.occupied_tiles()):
            x, y = tx * OMT_SIZE, ty * OMT_SIZE
            rect = max(x, left), max(y, top), min(x + OMT_SIZE, right + 1), min(y + OMT_SIZE, bottom + 1)
            if rect[0] < rect[2] and rect[1] < rect[3]:
                regions.append({"z": focus.z, "rect": rect})
    if not regions:
        raise SpatialError("scope", "The selection has no occupied construction cells.")
    return ConstructionScope(name="Map selection", regions=regions)


def check_site(site, constraints):
    if not constraints:
        return
    if constraints.max_ground_tiles is not None and len(site.ground) > constraints.max_ground_tiles:
        raise SpatialError("site", f"Ground floor exceeds the limit of {constraints.max_ground_tiles} overmap tiles.")
    if constraints.frontage and not any(access.edge == constraints.frontage for access in site.plan.access):
        raise SpatialError("site", f"Declare property access on the {constraints.frontage} frontage.")


def physical_deficits(site, focus=None):
    deficits = []
    for space, activities in site.design_summary["activity_coverage"].items():
        if focus is not None and space not in focus:
            continue
        for activity, coverage in activities.items():
            for role, missing in coverage["missing_roles"].items():
                deficits.append(f"{space}: {activity} needs {missing} more {role} with working access")
            for rule in coverage["alternatives"]:
                if rule["missing"]:
                    roles = " or ".join(rule["any_of"])
                    arrangement = f" ({rule['arrangement']})" if "arrangement" in rule else ""
                    deficits.append(f"{space}: {activity} needs {rule['missing']} more {roles}{arrangement}")
    return deficits


def unfinished_areas(site, program, requested=()):
    """Only unresolved physical requirements or explicit review instructions need a room edit."""
    pending = set(requested)
    pending.update(name for name in site.design_summary["activity_coverage"] if physical_deficits(site, [name]))
    batches = []
    if program and program.study:
        for group in program.study.areas:
            if active := [name for name in group if name in pending]:
                batches.append(active)
                pending.difference_update(active)
    if pending:
        batches.append(sorted(pending))
    return batches


def construct(repo, draft, *, final=False):
    site = Construction(repo, draft.construction_plan, final=final, restoring=True)
    check_site(site, draft.site_constraints)
    return site


def floor_extents(site):
    extents = {}
    for floor in site.architecture.floors:
        xs, ys = zip(*floor.occupied_tiles())
        extents[floor.z] = (min(xs) * OMT_SIZE, min(ys) * OMT_SIZE,
                            (max(xs) + 1) * OMT_SIZE - 1, (max(ys) + 1) * OMT_SIZE - 1)
    return extents


def equipment(repo, program):
    """Measure independent assemblies. No common coordinate frame exists until a study places them."""
    names = {s.name for s in program.spaces}
    areas = [name for area in program.study.areas for name in area]
    if set(areas) != names or len(areas) != len(names):
        raise SpatialError("design", "List every use once across study.areas.")
    result = {}
    sketch = Sketch(repo)
    for drawing in program.study.drawings:
        if drawing.space in result or drawing.space not in names:
            raise SpatialError("design", "Give at most one station list per named use.")
        entries = []
        for station in drawing.stations:
            stamp = station.model_copy(update={"at": (0, 0)})
            glyphs = {s for _, s in stamp.cells()}
            seeds = {s: seed for s, seed in drawing.seeds.items() if s in glyphs}
            single = drawing.model_copy(update={"stations": [stamp], "seeds": seeds})
            for pattern in single.patterns():
                for part in pattern.parts:
                    check_part(sketch, part)
            entries.append([station.name, single.draw().rows])
        if set(drawing.seeds) - {s for station in drawing.stations for _, s in station.cells()}:
            raise SpatialError("design", f"Unused seed in {drawing.space}.")
        result[drawing.space] = {"legend": drawing.legend, "stations": entries}
    return result


def organize(program, layout):
    """Bind the common uses to the architect's actual rooms on an isolated program copy."""
    program = program.model_copy(deep=True)
    study = program.study
    rooms = {s.name: s for _, level in layout.levels() for s in level.spaces}
    targets = {s.name: layout.assign.get(s.name, s.name) for s in program.spaces}
    if unknown := layout.assign.keys() - targets.keys():
        raise SpatialError("design", f"Unknown uses in assign: {sorted(unknown)}.")
    if missing := set(targets.values()) - rooms.keys():
        raise SpatialError("design", f"Create spaces or map uses to rooms with assign: {sorted(missing)}.")
    if unknown := layout.install.keys() - {d.space for d in study.drawings}:
        raise SpatialError("design", f"Use install only for station lists: {sorted(unknown)}.")
    redrawn = {drawing.space for drawing in layout.redraw}
    for drawing in study.drawings:
        target = targets[drawing.space]
        if target in redrawn:
            continue
        placements = layout.install.get(drawing.space, [])
        if len(placements) != len(drawing.stations):
            raise SpatialError("design", f"install[{drawing.space}] needs {len(drawing.stations)} local "
                               f"[x,y,turn] entries for {target} or redraw that room.")
        for index, (station, placement) in enumerate(zip(drawing.stations, placements), 1):
            x, y, *rotation = placement
            if rotation and rotation[0] not in {0, 90, 180, 270}:
                raise SpatialError("geometry", "Install rotation must be 0, 90, 180 or 270 degrees.")
            stamp = station.model_copy(update={"at": (0, 0)})
            rows = dict(stamp.cells())
            xs, ys = zip(*rows)
            grid = ["".join(rows.get((u, v), ".") for u in range(max(xs) + 1)) for v in range(max(ys) + 1)]
            placed = Station(name=station.name, at=(x, y), turn=rotation[0] if rotation else 0, rows=grid)
            seeds = {s: seed for s, seed in drawing.seeds.items() if s in rows.values()}
            single = drawing.model_copy(update={"stations": [placed], "seeds": seeds})
            pattern = next(single.patterns())
            pattern.name = f"{drawing.space[:30]} {index} {station.name[:44]}"
            pattern.space = target
            study.patterns.append(pattern)
    if len(study.patterns) > OMT_SIZE**2:
        raise SpatialError("design", "Combine repeated equipment into fewer stations.")
    study.drawings = []
    study.strategies = []
    for provision in [*program.provisions, *program.intentions]:
        if provision.space:
            provision.space = targets[provision.space]
    merged = {}
    for use in program.spaces:
        name = targets[use.name]
        room = rooms[name]
        room.activities = list(dict.fromkeys(room.activities + use.activities))
        room.supports = [s for s in dict.fromkeys(room.supports + use.supports) if s not in room.activities]
        if name not in merged:
            merged[name] = use.model_copy(update={"name": name})
        else:
            for key in ("purpose", "capacity", "relationships", "requirements"):
                setattr(merged[name], key, (getattr(merged[name], key) + " / " + getattr(use, key))[:600])
        merged[name].activities = room.activities
        merged[name].supports = room.supports
    program.spaces = list(merged.values())
    seen = set()
    areas = []
    for group in study.areas:
        names = [name for name in dict.fromkeys(targets[u] for u in group) if name not in seen]
        if names:
            areas.append(names)
            seen.update(names)
    study.areas = areas
    return program


def trial_fit(repo, program):
    """Measure defining equipment before spending a decision on the building envelope."""
    study = program.study
    names = {space.name for space in program.spaces}
    groups = [name for area in study.areas for name in area]
    if set(groups) != names or len(groups) != len(names) or not all(study.areas):
        raise SpatialError("design", "Group every program space exactly once in nonempty study.areas.")
    sketch = Sketch(repo)
    used = defaultdict(set)
    movable = defaultdict(dict)
    seen = set()
    drawn = [drawing.space for drawing in study.drawings]
    if set(drawn) - names or len(set(drawn)) != len(drawn):
        raise SpatialError("design", "Use one drawing per named space. Check spellings and duplicates.")
    for pattern in study.groups():
        if pattern.space not in names or pattern.name in seen:
            raise SpatialError("design", f"Use a known space and unique pattern name for {pattern.name}.")
        seen.add(pattern.name)
        movable[pattern.space][pattern.name] = pattern.anchors[0]
        cells = used[pattern.space]
        arrangement = pattern.place((0, 0))
        for part in arrangement.parts:
            check_part(sketch, part)
            offsets = part.offsets()
            for anchor in arrangement.anchors:
                for delta in offsets:
                    x, y, _ = project(anchor, delta, arrangement.rotation // 90, 0)
                    if not (0 <= x < MAX_FLOOR_SIDE and 0 <= y < MAX_FLOOR_SIDE) or (x, y) in cells:
                        raise SpatialError("arrangement", f"{pattern.name} overlaps or exceeds local space at {(x, y)}.")
                    cells.add((x, y))
    measured = {name: {"minimum_wh": [max(x for x, _ in cells) + 1, max(y for _, y in cells) + 1],
                   "furniture_cells": len(cells)} for name, cells in used.items()}
    show_rows = any(isinstance(d, StationPlan) for d in study.drawings)
    for original in study.drawings:
        drawing = original.draw() if isinstance(original, StationPlan) else original
        fit = measured.setdefault(drawing.space, {"furniture_cells": 0})
        if show_rows:
            fit["rows"] = drawing.rows
            fit["legend"] = drawing.legend
            fit["seeds"] = drawing.seeds
            fit["movable"] = movable[drawing.space]
        fit["drawn_wh"] = (max(map(len, drawing.rows)), len(drawing.rows))
        compact = drawing.compact()
        size = (len(compact.rows[0]), len(compact.rows))
        if fit["furniture_cells"] and size != fit["drawn_wh"]:
            fit.update(compact_wh=size, compact_rows=compact.rows)
    return measured


def fit_layout(program, layout):
    origins = {space.name: outline_bounds(space.outline())[:2]
               for _, level in layout.levels() for space in level.spaces}
    names = {space.name for space in program.spaces}
    if not names <= origins.keys():
        raise SpatialError("design", f"Keep the program spaces: {sorted(names - origins.keys())}.")
    groups = list(program.study.groups())
    # Architecture can introduce a service recess, roof or new exterior mask after programming.
    # Its fixtures belong only to this candidate, never to the shared equipment study.
    for drawing in layout.redraw:
        if drawing.space not in names:
            if drawing.space not in origins:
                raise SpatialError("design", f"Declare a space for redraw {drawing.space!r} on its floor.")
            groups.extend(drawing.patterns())
    if unknown := layout.shifts.keys() - {pattern.name for pattern in groups} - origins.keys():
        raise SpatialError("design", f"Key shifts by space or arrangement name: unknown {sorted(unknown)}.")
    placed = []
    for pattern in groups:
        x, y = origins[pattern.space]
        dx, dy = layout.shifts.get(pattern.name, layout.shifts.get(pattern.space, (0, 0)))
        placed.append(pattern.place((x + dx, y + dy)))
    return placed


def finish_layout(plan, finishes):
    """Trace the one-cell exterior of the chosen interior masks. Explicit spans take precedence."""
    if unknown := finishes.keys() - {s.name for _, level in plan.levels() for s in level.spaces}:
        raise SpatialError("geometry", f"Unknown spaces for finishes: {sorted(unknown)}.")
    for z, level in plan.levels():
        explicit = {p for b in level.boundaries for p in b.span(z)[0]}
        interiors = {s.name: points(s.outline(), z) for s in level.spaces
                     if s.name in finishes and finishes[s.name].wall}
        rooms = set().union(*interiors.values())
        walls = {}
        floors = []
        for space in level.spaces:
            spec = finishes.get(space.name)
            if not spec:
                continue
            if spec.floor:
                floors.append(Area(terrain=spec.floor, rect=space.rect, polygon=space.polygon))
            if spec.wall:
                inside = interiors[space.name]
                for x, y, _ in sorted(inside):
                    for u in range(x - 1, x + 2):
                        for v in range(y - 1, y + 2):
                            # A diagonal corner can be the inside turn of a neighboring hall.
                            # Still trace full cardinal walls and respect explicit spans.
                            if u != x and v != y and (u, v, z) in rooms:
                                continue
                            if (u, v, z) not in inside and (u, v, z) not in explicit:
                                walls.setdefault((u, v), spec.wall)
        level.areas = floors + level.areas
        # Keep joints from imposing the wrong crossing axis on a doorway at the end of a wall.
        for opening in level.openings:
            for x, y, _ in opening.span(z)[0]:
                if terrain := walls.pop((x, y), None):
                    level.boundaries.append(Boundary(terrain=terrain, **{"from": (x, y), "to": (x, y)}))
        for x, y in sorted(walls, key=lambda p: p[::-1]):
            if (x, y) not in walls:
                continue
            terrain = walls.pop((x, y))
            ends = []
            for dx, dy in ((1, 0), (0, 1)):
                u, v = x, y
                while walls.get((u + dx, v + dy)) == terrain:
                    u, v = u + dx, v + dy
                ends.append((u - x + v - y, u, v))
            _, u, v = max(ends)
            for i in range(x, u + 1):
                for j in range(y, v + 1):
                    walls.pop((i, j), None)
            level.boundaries.append(Boundary(terrain=terrain, **{"from": (x, y), "to": (u, v)}))
        if len(level.areas) > MAX_SURFACES_PER_FLOOR or len(level.boundaries) > 4 * OMT_SIZE**2:
            raise SpatialError("geometry", f"Too many generated areas or walls on floor {z}.")


def develop_scene(current, proposal):
    """Expand the designer's finishing edits into ordinary, replayable Plan declarations."""
    plan = current.model_copy(deep=True)
    levels = dict(plan.levels())
    if any(i >= len(plan.equipment) for i in proposal.remove_equipment):
        raise SpatialError("vehicle", "Use zero-based equipment indices.")
    plan.equipment = [s for i, s in enumerate(plan.equipment) if i not in proposal.remove_equipment]
    plan.equipment.extend(proposal.equipment)
    if len(plan.equipment) > 96:
        raise SpatialError("vehicle", "Too many equipment placements.")
    groups = {spec.name: spec for spec in plan.arrangements}
    for change in proposal.replace_fixture:
        group = groups.get(change.arrangement)
        matching = [p for p in group.parts if p.asset == change.original] if group else []
        if not matching or any(p.native for p in matching):
            raise SpatialError("arrangement", f"Choose an existing ordinary fixture in {change.arrangement}.")
        if any(s.furnishing == group.name and s.asset == change.original and s not in plan.stocking.automatic
               for s in plan.population.stock):
            raise SpatialError("population", "Revise attached stock together with its fixture before changing state.")
        for part in matching:
            part.asset = change.replacement
    if proposal.shifts:
        if unknown := proposal.shifts.keys() - groups.keys():
            raise SpatialError("arrangement", f"Unknown groups to shift: {sorted(unknown)}.")
        floors = {space.name: z for z, level in levels.items() for space in level.spaces}
        moved = {}
        for name, (dx, dy) in proposal.shifts.items():
            spec = groups[name]
            for anchor in spec.anchors:
                for part in spec.parts:
                    for offset in part.offsets():
                        moved[project(anchor, offset, spec.rotation // 90, floors[spec.space])] = (dx, dy)
            spec.anchors = [(x + dx, y + dy) for x, y in spec.anchors]
        for i, (x, y, z) in enumerate(plan.stocking.empty):
            if delta := moved.get((x, y, z)):
                plan.stocking.empty[i] = (x + delta[0], y + delta[1], z)
        for stock in [*plan.population.stock, *plan.stocking.automatic]:
            if isinstance(stock, Stock) and stock.at and stock.furnishing in proposal.shifts:
                dx, dy = proposal.shifts[stock.furnishing]
                stock.at = (stock.at[0] + dx, stock.at[1] + dy)
        for item in plan.population.items:
            x, y, *z = item.at
            if delta := moved.get((x, y, z[0] if z else 0)):
                item.at = (x + delta[0], y + delta[1], *z)
    for treatment in proposal.ground:
        if treatment.z not in levels:
            raise SpatialError("geometry", f"No floor {treatment.z} for ground treatment.")
        areas = levels[treatment.z].areas
        rects = [*treatment.rectangles, *((x, y, x + 1, y + 1) for x, y in treatment.points)]
        remaining = MAX_SURFACES_PER_FLOOR - len(areas)
        if not rects or len(rects) > remaining:
            raise SpatialError("geometry", f"Use 1 to {remaining} additional ground areas on z={treatment.z}.")
        areas.extend(Area(terrain=treatment.terrain, rect=rect) for rect in rects)
    if len(plan.arrangements) + len(proposal.arrangements) > OMT_SIZE**2:
        raise SpatialError("arrangement", "Combine repeated furniture in fewer arrangements.")
    if proposal.remove_items:
        indexes = set(proposal.remove_items)
        if max(indexes) >= len(plan.population.items):
            raise SpatialError("population", "Use zero-based indices into the accepted population.items.")
        plan.population.items = [item for i, item in enumerate(plan.population.items) if i not in indexes]
    if len(plan.population.items) + len(proposal.items) > OMT_SIZE**2:
        raise SpatialError("population", "Too many individual items in this plan.")
    plan.arrangements.extend(spec.place((0, 0)) for spec in proposal.arrangements)
    plan.population.items.extend(proposal.items)
    return plan


def _legacy_design_model(draft):
    """Only saved sketches and functional programs can enter the former study workflows."""
    if draft.stage == DRESS:
        return FurnishSite
    if (draft.stage == DIRECTION and draft.decision and draft.decision.rejected
            and draft.decision.rejected.get("composition") and not draft.direction):
        return ComposedBrief
    if draft.stage == DIRECTION and isinstance(draft.direction, SiteBrief) and draft.direction.composition:
        return SketchChoice if draft.alternate_sketch else Composition
    if (draft.stage == DIRECTION and draft.decision and draft.decision.rejected
            and "drawing" in draft.decision.rejected):
        return DrawSite
    if draft.stage == PROGRAM:
        return DesignProgram
    if draft.stage == CRITIQUE:
        if draft.functional_program.study.strategies:
            return Verification if draft.studio.reviews else Comparison
        return Selection if draft.studio.reviews else ArchitecturalReview
    if (draft.stage == ARCHITECTURE and not draft.construction_plan
            and draft.functional_program and draft.functional_program.study):
        return FirstLayout


def submission_model(draft):
    if draft.stage == DECISIONS and draft.exploration is not None:
        return drawing_workspace.ArchitecturalDecision
    if draft.stage == ARCHITECTURE and draft.drawing and not draft.construction_plan:
        return direct_drawing.Registration
    if draft.stage == DIRECTION and draft.workspace:
        return drawing_workspace.Review
    if not isinstance(draft.direction, drawing_workspace.ArchitecturalBrief):
        if legacy := _legacy_design_model(draft):
            return legacy
    if draft.stage == FURNISH and draft.comparing:
        return SpatialChoice
    if draft.construction_plan is not None:
        if (draft.stage == POPULATE and not draft.revision and not draft.review_findings
                and (draft.stock_report is not None or draft.construction_plan.population != ConstructionPopulation())):
            return PopulationEdit
        if draft.stage == REVIEW and draft.baseline:
            return TrialVerdict
        if draft.stage == REVIEW and draft.studio and draft.studio.reviews:
            return FollowupVerdict if draft.studio.reviews[-1].outcome == "outstanding" else SiteVerdict
        if draft.stage == REVIEW and (draft.drawing or draft.functional_program and draft.functional_program.study):
            return SiteVerdict
        if draft.stage == ARCHITECTURE:
            if (draft.studio and draft.pending_areas and not draft.revision
                    and draft.construction_plan.population == ConstructionPopulation()):
                return ShellAdjustment
            return ArchitecturalRevision
        if draft.stage == FURNISH:
            if not draft.pending_areas and draft.construction_plan.population != ConstructionPopulation():
                return Furnishings
            if draft.pending_areas and draft.direction:
                # Keep the original vocabulary across an interrupted correction or an oversized grid.
                rejected = draft.decision.rejected if draft.decision and draft.decision.stage == FURNISH else None
                if rejected:
                    return FurnishingFit if "arrangements" in rejected else ComposeArea
                focus = set(draft.pending_areas[0])
                for _, level in draft.construction_plan.levels():
                    for space in level.spaces:
                        if space.name in focus:
                            x, y, right, bottom = outline_bounds(space.outline())
                            width, height = right - x + 1, bottom - y + 1
                            if max(width, height) > 48 or width * height > 1200:
                                return FurnishingFit
                return ComposeArea
    return MODELS[draft.stage]


def compose_area(repo, draft, proposal):
    """Expand area drawings into the existing plan, keeping changes inside the current masks."""
    if not draft.pending_areas:
        raise SpatialError("design", "Area drawings require an initial furnishing pass before stocking.")
    focus = set(draft.pending_areas[0])
    policy = reference_policy.for_draft(draft)
    example = draft.decision.room_example if draft.decision and policy.full_plans else None
    if proposal.nested and not policy.use_components:
        raise SpatialError("design", "Use original station rows or paint for this request.")
    additions = [*proposal.add, *(b.station(example) for b in proposal.borrow)]
    added = {d.space for d in [*additions, *proposal.equipment, *proposal.nested]}
    replaced = {d.space for d in proposal.drawings}
    kept = set(proposal.retain)
    if not (draft.decision and draft.decision.empty_workspace):
        kept.update(added - replaced)
    named = [*(kept | (added - replaced)), *(d.space for d in proposal.drawings)]
    if set(named) != focus or len(named) != len(focus):
        raise SpatialError("design", f"Draw or retain each active space once. Missing: {sorted(focus - set(named))}. "
                           f"Extra: {sorted(set(named) - focus)}.")
    plan = draft.construction_plan.model_copy(deep=True)
    locations = {space.name: (z, level, space) for z, level in plan.levels() for space in level.spaces}
    remove = set(proposal.remove)
    if unknown := remove - {a.name for a in plan.arrangements if a.space in kept}:
        raise SpatialError("design", f"Remove only fitted groups in retained active spaces: {sorted(unknown)}.")
    plan.arrangements = [a for a in plan.arrangements if a.space not in focus
                         or (a.space in kept and a.name not in remove)]
    for field in ("equipment", "nested"):
        retained = [s for s in getattr(plan, field) if s.space not in focus or s.space in kept]
        for spec in getattr(proposal, field):
            if spec.space not in focus:
                raise SpatialError("design", "Install only in the active area.")
            x, y = outline_bounds(locations[spec.space][2].outline())[:2]
            retained.append(spec.model_copy(update={"at": (x + spec.at[0], y + spec.at[1])}))
        if len(retained) > 96:
            raise SpatialError("design", f"Too many {field} placements.")
        setattr(plan, field, retained)
    if proposal.shifts:
        if unknown := proposal.shifts.keys() - {a.name for a in plan.arrangements if a.space in kept}:
            raise SpatialError("design", f"Shift only retained groups in the active area: {sorted(unknown)}.")
        plan = develop_scene(plan, Scene(shifts=proposal.shifts))
    expanded = [d.expanded(repo, allow_layouts=policy.use_components) for d in additions]
    for source in [*proposal.drawings, *expanded]:
        z, level, space = locations[source.space]
        mask = points(space.outline(), z)
        x, y = outline_bounds(space.outline())[:2]
        addition = isinstance(source, StationPlan)
        if addition and all(repo.tile_catalog.get(asset, {}).get("layer") != "terrain"
                            for asset in source.legend.values()):
            for pattern in source.patterns():
                pattern.name = f"Layer {len(plan.arrangements)} {pattern.name[:64]}"
                plan.arrangements.append(pattern.place((x, y)))
            continue
        drawing = source.draw() if addition else source
        rows = []
        for j, row in enumerate(drawing.rows):
            furniture = []
            run = None
            for i, symbol in enumerate(row):
                # Models often trace the protected workspace markers verbatim.
                if symbol in "#@:" and symbol not in drawing.legend:
                    symbol = "."
                asset = drawing.legend.get(symbol, "")
                if symbol != "." and repo.tile_catalog.get(asset, {}).get("layer") == "terrain":
                    u, v = x + i, y + j
                    if (u, v, z) not in mask:
                        raise SpatialError("geometry", f"Ground at local {(i, j)} outside {space.name}.")
                    if run and run.terrain == asset:
                        run.rect = (*run.rect[:2], u + 1, v + 1)
                    else:
                        run = Area(terrain=asset, rect=(u, v, u + 1, v + 1))
                        level.areas.append(run)
                    furniture.append(".")
                else:
                    run = None
                    furniture.append(symbol)
            rows.append("".join(furniture))
        for pattern in drawing.model_copy(update={"rows": rows}).patterns():
            if addition:
                pattern.name = f"Layer {len(plan.arrangements)} {pattern.name[:64]}"
            plan.arrangements.append(pattern.place((x, y)))
        if len(level.areas) > MAX_SURFACES_PER_FLOOR:
            raise SpatialError("geometry", f"Too many terrain runs on floor {z}. Group patches into fewer runs.")
    if len(plan.arrangements) > OMT_SIZE**2:
        raise SpatialError("design", "Too many arrangements. Combine repeated placements.")
    if proposal.details:
        # Bind stock against the actual projected fixture, including repeats, rotations and shifts.
        layout = Construction(repo, plan).furnishings
        owners = {p: (name, asset) for name, instances in layout.instances.items()
                  for instance in instances.values() for asset, cells in instance.items() for p in cells}
        for detail in proposal.details:
            if detail.space not in focus:
                raise SpatialError("design", "Place contents in active spaces only.")
            z, _, space = locations[detail.space]
            x, y = outline_bounds(space.outline())[:2]
            point = (x + detail.at[0], y + detail.at[1], z)
            if point not in points(space.outline(), z):
                raise SpatialError("geometry", f"Contents outside {detail.space} at {detail.at}.")
            if detail.kind == "item":
                plan.population.items.append(ExactItem(item=detail.id, at=point))
            else:
                if point not in owners:
                    raise SpatialError("population", f"Choose a furnishing for {detail.id} at {detail.at}.")
                name, asset = owners[point]
                plan.population.stock.append(Stock(furnishing=name, asset=asset, at=point[:2], item_group=detail.id))
        plan.population = ConstructionPopulation.model_validate(plan.population.model_dump())
    return plan


def alternative_plan(repo, draft, change):
    names = sorted({d.space for d in [*change.add, *change.drawings]})
    known = {s.name for _, level in draft.construction_plan.levels() for s in level.spaces}
    if not (names or change.shifts) or set(names) - known:
        raise SpatialError("design", "Change at least one existing space.")
    trial = draft.model_copy(update={"pending_areas": [names]})
    plan = compose_area(repo, trial, ComposeArea(drawings=change.drawings, add=change.add))
    return develop_scene(plan, Scene(shifts=change.shifts)) if change.shifts else plan


def check_area(repo, draft, proposal, rooms):
    """Dry-run exactly the same edits as submission without touching the checkpoint."""
    site = Construction(repo, compose_area(repo, draft, proposal))
    focus = draft.pending_areas[0]
    return {"spaces": design_evidence.composition(site, focus),
            "spacing": design_evidence.spacing(site, rooms, focus),
            "missing": physical_deficits(site, focus)}


def preview(repo, draft, change):
    plan = alternative_plan(repo, draft, change)
    site = Construction(repo, plan)
    if missing := physical_deficits(site):
        raise SpatialError("physical_requirements", "; ".join(missing))
    names = {d.space for d in [*change.add, *change.drawings]}
    names.update(spec.space for spec in plan.arrangements if spec.name in change.shifts)
    return {"name": change.name, "spaces": design_evidence.composition(site, names)}


def edit_submission(repo, draft, edit):
    """Expand a small amendment into the same typed submission as a full replacement."""
    current = draft.construction_plan
    arrangements = current.arrangements
    population = current.population
    if draft.stage == FURNISH and draft.pending_areas:
        arrangements = [spec for spec in arrangements if spec.space in draft.pending_areas[0]]
    if edit.base == "rejected":
        rejected = draft.decision.rejected if draft.decision and draft.decision.stage == draft.stage else None
        if rejected is None:
            raise SpatialError("design", "There is no rejected submission to edit. Use base: accepted.")
        if draft.stage == FURNISH:
            base = Furnishings.model_validate(rejected)
            arrangements = base.arrangements
            if base.population is not None:
                population = base.population
        else:
            population = ConstructionPopulation.model_validate(rejected)

    if isinstance(edit, PopulationEdit) and (edit.remove_population or edit.add_population.model_fields_set):
        dropped = defaultdict(set)
        for ref in edit.remove_population:
            key, index = ref.split(":")
            if int(index) >= len(getattr(population, key)):
                raise SpatialError("design", f"No declaration {ref!r} in the {edit.base} population.")
            dropped[key].add(int(index))
        population = ConstructionPopulation.model_validate({
            key: [spec for i, spec in enumerate(getattr(population, key)) if i not in dropped[key]]
            + getattr(edit.add_population, key) for key in ConstructionPopulation.model_fields
        })
    if isinstance(edit, PopulationEdit) and edit.leave_empty:
        site = Construction(repo, current)
        if draft.construction_scope:
            guard = draft.construction_scope.guard(site.sketch)
            for point in edit.leave_empty:
                guard.require_position(point)
        targets = design_evidence.Choices.for_site(site).stock_candidates(site)
        available = {p for cells, groups in targets.values() if groups for p in cells}
        if invalid := set(edit.leave_empty) - available:
            raise SpatialError("population", f"No stock target at {min(invalid)}.")
        current.stocking.empty = sorted(set(current.stocking.empty).union(edit.leave_empty))
    if draft.stage == POPULATE:
        return population

    if unknown := set(edit.remove_arrangements) - {spec.name for spec in arrangements}:
        raise SpatialError("design", f"No arrangement named {', '.join(sorted(unknown))} in the {edit.base} furnishings.")
    replacements = {spec.name: spec for spec in edit.arrangements}
    if len(replacements) != len(edit.arrangements) or replacements.keys() & set(edit.remove_arrangements):
        raise SpatialError("design", "Name each arrangement edit once. To replace an arrangement, reuse its name.")
    # Preserve declaration order, including across a failed proposal and its correction.
    kept = []
    edited_names = set(replacements) | set(edit.remove_arrangements)
    for spec in arrangements:
        if spec.name in replacements:
            kept.append(replacements.pop(spec.name))
        elif spec.name not in edited_names:
            kept.append(spec)
    if edit.overlays:
        origins = {space.name: outline_bounds(space.outline())[:2]
                   for _, level in current.levels() for space in level.spaces}
        for drawing in edit.overlays:
            if drawing.space not in origins:
                raise SpatialError("design", f"Unknown space {drawing.space} for overlay.")
            if isinstance(drawing, StationPlan):
                drawing = drawing.expanded(repo, allow_layouts=reference_policy.for_draft(draft).use_components)
            for pattern in drawing.patterns():
                # Overlays only add. A repeated glyph must never silently replace a stocked group.
                pattern.name = f"Layer {len(kept)} {pattern.name[:64]}"
                kept.append(pattern.place(origins[drawing.space]))
    return Furnishings(arrangements=[*kept, *replacements.values()],
                       population=population if population != current.population else None)


def build_study(repo, draft, layout):
    # Reuse the production path for both rendering and adoption, including drawing corrections.
    trial = draft.model_copy(update={"studio": None, "stage": ARCHITECTURE, "construction_plan": None})
    if draft.studio and draft.studio.source:
        trial.functional_program = draft.studio.source
    return trial, apply(repo, trial, layout)


def adopt_study(repo, draft):
    trial, site = build_study(repo, draft, draft.studio.layouts[draft.studio.chosen])
    # The realized program is room-based. Retain the unplaced station set for replay of either alternative.
    draft.studio.source = draft.functional_program
    draft.functional_program = trial.functional_program
    draft.construction_plan = trial.construction_plan
    unfinished = draft.studio.reviews[-1].unfinished
    if unknown := unfinished.keys() - site.sketch.regions.keys():
        raise SpatialError("design", f"Name unfinished spaces in the selected study only: {sorted(unknown)}.")
    draft.pending_areas = unfinished_areas(site, trial.functional_program, unfinished)
    draft.revision_route = None
    draft.stage = FURNISH if draft.pending_areas else POPULATE
    return suggest_stock(repo, draft, site)


def suggest_stock(repo, draft, site):
    if (draft.stage != POPULATE or draft.revision or draft.review_findings or draft.construction_scope
            or site.plan.stocking.rooms != [] or physical_deficits(site)):
        return site
    site, report = stocking.stock_plan(repo, site.plan)
    draft.stock_report = {key: report[key] for key in ("conflicts", "reward_option")}
    draft.construction_plan = site.plan
    return site


def test_study(repo, draft, query):
    order = draft.studio.order(draft.id)
    if query.study > len(order):
        raise SpatialError("geometry", "Choose a supplied study.")
    source = draft.studio.layouts[order[query.study - 1]]
    layout = query.change.apply(source.model_dump(by_alias=True))
    _, site = build_study(repo, draft, layout)
    return layout, site


def impact(before, after):
    """Compare the actual construction, including dependencies moved by a reshape."""
    def changed(left, right):
        return sorted(key for key in left.keys() | right.keys() if left.get(key) != right.get(key))

    def masks(site):
        return {space.name: (z, space.outline(), space.approach)
                for z, level in site.plan.levels() for space in level.spaces}

    def fixtures(site):
        return {a.name: a for a in site.plan.arrangements}

    return {"spaces": changed(masks(before), masks(after)),
            "openings": changed(before.openings, after.openings),
            "arrangements": changed(fixtures(before), fixtures(after)),
            "changed_cells": len(changed(before.sketch.cells, after.sketch.cells))}


def trial_result(repo, draft, query, originals):
    _, site = test_study(repo, draft, query)
    return {"name": query.name, "impact": impact(originals[query.study], site),
            "open_ground": architecture_study.open_ground(site),
            "unmet": site.design_summary["missing"][:6],
            "plans": {z: architecture_study.trial_grid(site, z) for z, _ in site.plan.levels()}}


def review_context(repo, draft):
    program = draft.functional_program
    data = {
        "construction_workflow": True, "brief": draft.brief, "references": [],
        "site_constraints": draft.site_constraints.model_dump() if draft.site_constraints else None,
        "neighbors": siting.surroundings(draft.direction.siting),
        "_decision": draft.decision, "issue": draft.decision.issue if draft.decision else None,
        "required_uses": [[s.name, s.purpose, s.capacity, s.access] for s in program.spaces],
        "drawing_key": architecture_study.KEY,
        "space_key": ["name", "color", "approach xyz", "mask cells", "openings", "equipment"],
        "studies": [], "_floor_images": [], "_render_studies": [],
        "final_selection": bool(draft.studio.reviews),
    }
    if program.study.strategies:
        if reference_policy.for_draft(draft).full_plans:
            data["precedent_key"] = precedents.KEY
            data["precedents"] = precedents.examples(repo, precedents.rank(draft.location_function, draft.brief)[:2])
        data["open_ground_key"] = ("[space, clear cells, largest clear inclusive xyxy, cells left after removing "
                                   "door faces, reserved/access and furniture neighbors, largest remaining xyxy]. "
                                   "Candidates for examination only. Parking bays excluded.")
        if draft.studio.reviews:
            prior = draft.studio.reviews[0]
            data["verify"] = [prior.weakest_relationship, prior.instruction]
            data["failed_changes"] = draft.studio.discarded
    originals = {}
    if program.study.strategies and not draft.studio.reviews:
        data["_test_study"] = lambda query: trial_result(repo, draft, query, originals)
    for number, index in enumerate(draft.studio.order(draft.id), 1):
        trial, site = build_study(repo, draft, draft.studio.layouts[index])
        originals[number] = site
        bounds = floor_extents(site)
        rooms, images = architecture_study.drawings(site, number, bounds)
        data["studies"].append({"number": number, "spaces": rooms, "access": design_evidence.access(site),
                                "possible_breaks": structures.interfaces(site),
                                "missing_equipment": physical_deficits(site),
                                "open_ground": architecture_study.open_ground(site),
                                "lot": design_evidence.lot_evidence(site),
                                "rects": {s.name: s.rect for _, level in site.plan.levels()
                                          for s in level.spaces if s.rect}})
        data["_render_studies"].append((number, trial, bounds, images))
    return Sketch(repo), data


def _furnished_drawing(repo, draft, proposal):
    if not draft.workspace or not draft.workspace.assessment:
        raise SpatialError("geometry", "Review the drawing before adding furnishings.")
    drawing = draft.workspace.furnish(repo, proposal.floors,
                                      allow_components=reference_policy.for_draft(draft).use_components)
    if isinstance(draft.direction, drawing_workspace.ArchitecturalBrief):
        direct_drawing.validate(repo, drawing, draft.direction.siting)
    return drawing


def _drawing_context(repo, draft):
    workspace = draft.workspace
    allow_components = reference_policy.for_draft(draft).use_components
    feedback, floors, bounds = drawing_workspace.inspect(repo, workspace)
    survey = spatial_observations.Survey(repo, workspace, rough=draft.stage == DETAIL)
    feedback["spatial"] = survey.summary()
    if workspace.reservations:
        feedback["fit"] = survey.fixture_clearance()
    if draft.stage == DIRECTION and workspace.previous_plan:
        prior = drawing_workspace.draw(repo, workspace.previous_plan)
        previous = spatial_observations.Survey(repo, prior, rough=workspace.revision - 1 == draft.sketch_revision)
        feedback["since_last_revision"] = survey.changes_since(previous)
        old = {(floor.z, e.id): e for floor in prior.plan.levels for e in floor.elements}
        new = {(floor.z, e.id): e for floor in workspace.plan.levels for e in floor.elements}
        feedback["since_last_revision"]["restorable_z_id"] = [
            key for key in sorted(old.keys() | new.keys()) if old.get(key) != new.get(key)
            and key[0] in survey.lots
        ][:96]

    def inspect_drawing(query):
        fit = getattr(query, "fit", None)
        if query.preview is None and not fit:
            return survey.inspect(query)
        errors = []
        candidate = workspace
        if isinstance(query.preview, FurnishDrawing):
            fit = query.preview
        elif query.preview:
            plan = query.preview.revised(workspace.plan, workspace.previous_plan)
            candidate = drawing_workspace.draw(repo, plan, draft.site_constraints, allow_components=allow_components)
            errors = drawing_workspace.inspect(repo, candidate)[0]["errors"]
        furnished = None
        if fit:
            if draft.stage == DRESS:
                furnished = furnish(fit)
            else:
                supplied = {part.z for part in fit.floors}
                rest = [drawing_workspace.Additions(z=s.z) for s in candidate.drawing.floors if s.z not in supplied]
                furnished = candidate.furnish(repo, fit.floors + rest, allow_components=allow_components)
        proposed = spatial_observations.Survey(repo, candidate, drawing=furnished,
                                               rough=draft.stage == DETAIL and query.preview is None)
        result = {"preview": proposed.inspect(query), "changes": proposed.changes_since(survey)}
        if fit or candidate.reservations:
            result["fit"] = proposed.fixture_clearance()
        if errors:
            result["drawing_errors"] = errors[:6]
        return result

    def furnish(proposal):
        return _furnished_drawing(repo, draft, proposal)

    data = {"architecture": workspace.plan.model_dump(exclude_defaults=True),
            "revision_number": workspace.revision, "drawing_feedback": feedback, "_drawing_render": (floors, bounds),
            "_inspect_drawing": inspect_drawing}
    if draft.stage == DRESS:
        data["_furnish"] = furnish
    return data


SITE_SCALE = {
    "cells_per_omt": [OMT_SIZE, OMT_SIZE],
    "grade": "Street, exterior ground and site access are at z=0 throughout. No slopes or half-levels.",
    "vertical_access": "Use whole floors. Reserve clear landings and paired stairs at the same x,y on adjacent levels.",
}


def _scale(repo, contract, rules, stage, site=None, program=None):
    """Net interior area is a planning aid. Only the actual drawing determines fit."""
    if stage not in {PROPERTY, SPATIAL, OPTIONS, DETAIL, DIRECTION, DRESS}:
        return SITE_SCALE
    scale = SITE_SCALE.copy()
    context = contract["function"]["placement_context"]
    if rules.scale_guidance:
        scale.update(
            tile="Roughly one metre (3 ft) square. Compress real spaces for play.",
            sizing="Count interior tiles including fixtures, excluding walls. Start with occupants, equipment, "
                   "working faces and circulation. Share clear space where practical. Check usable widths, "
                   "doorways and furniture fit even when area looks sufficient.",
            fixtures="A single bed typically uses 1x2, a double 2x2. One stair tile per floor plus clear landing "
                     "space is enough. More elaborate stairs are optional.",
        )
        ranges = {label: bounds for activity in contract["activities"]
                  for label, bounds in activity.get("//design", {}).get("typical_area", {}).get(context, {}).items()}
        if ranges:
            scale["typical_interior_tiles_optional"] = ranges
    if rules.use_components:
        components = repo.arrangements.guidance(
            context, {a["id"] for a in contract["activities"]},
            {ident for ident, meta in repo.design.context_tiles("furniture", context, normal_only=True)},
            include_details=stage != DRESS, preferences=Preferences(contract, site), program=program,
        )
        if components:
            scale["optional_components"] = components
    return scale


def _space_needs(contract):
    """Show the space and storage implications of a use before it gets drawn or labeled."""
    required = contract["function"]["required_activities"]
    fields = ("purpose", "requirements", "alternative_requirements", "required_stock_roles", "primary_reward_tier")
    needs = {}
    for activity in contract["activities"]:
        name = activity["id"]
        needs[name] = {key: activity[key] for key in fields if activity.get(key)}
        needs[name]["required"] = name in required
    return needs


def _style_context(draft):
    data = {"architectural_grammar": draft.grammar.model_dump()}
    if draft.style_study:
        data["architectural_style"] = draft.style_study.target
    return data


def _review_context(repo, draft):
    workspace = draft.workspace
    feedback, floors, bounds = drawing_workspace.inspect(repo, workspace)
    feedback.pop("grids")
    feedback["spatial"] = spatial_observations.Survey(repo, workspace).summary()
    data = {
        "construction_workflow": True, "references": [], "_drawing_render": (floors, bounds),
        "brief": draft.brief, "site_scale": SITE_SCALE, "drawing_feedback": feedback,
        "drawn_stairs": [s.model_dump(exclude_none=True) for s in workspace.stairs],
        "architectural_brief": draft.direction.model_dump(exclude_none=True),
    }
    if draft.grammar:
        data.update(_style_context(draft))
    for key, value in (("property_program", draft.property_program), ("site_constraints", draft.site_constraints),
                       ("architectural_decision", draft.architectural_decision)):
        if value:
            data[key] = value.model_dump(exclude_none=True)
    if draft.revision:
        data["revision"] = draft.revision
    if workspace.review_focus:
        data["review_focus"] = workspace.review_focus
    return Sketch(repo), data


def context(repo, draft):
    rules = reference_policy.for_draft(draft)
    sketch, data = _context(repo, draft, rules)
    data["_reference_policy"] = rules
    data["include_encounters"] = draft.include_encounters
    if draft.stage in {*DRAWING_STAGES, PROGRAM, ARCHITECTURE, FURNISH, POPULATE, SCENE}:
        data["_discovered_assets"] = draft.discovered_assets
    if not rules.plans:
        data["references"] = []
    return sketch, data


def _context(repo, draft, rules):
    if draft.stage == INDEPENDENT:
        return _review_context(repo, draft)
    if draft.stage == CRITIQUE:
        return review_context(repo, draft)
    site = construct(repo, draft) if draft.construction_plan else None
    focus = draft.turn.focus if draft.turn else draft.revision_focus
    issue = next((item for item in draft.issues if item["code"] not in {"budget", "cancelled", "interrupted"}), None)
    decision = draft.decision if draft.decision and draft.decision.stage == draft.stage else None
    if decision and decision.issue:
        issue = decision.issue
    review_correction = draft.review_findings and draft.stage in {ARCHITECTURE, FURNISH, POPULATE, SCENE}
    if review_correction and issue and issue["code"] == "construction_review":
        issue = None
    data = {
        "construction_workflow": True, "brief": draft.brief, "references": draft.references,
        "content_id": draft.content_id, "difficulty": draft.difficulty,
        "site_constraints": draft.site_constraints, "issue": issue,
        "revision": draft.revision, "revision_reason": draft.revision_route,
        "map_focus": focus, "revision_scope": draft.construction_scope,
        "message": draft.turn.message if draft.turn else None,
        "_site": site, "_decision": decision,
    }
    if draft.revision_log:
        data["revision_history"] = [record.model_dump() for record in draft.revision_log[-6:]]
    if draft.baseline:
        data["experiment"] = draft.baseline.objective()
        if draft.stage == REVIEW:
            data["impact"] = impact(Construction(repo, draft.baseline.plan, restoring=True), site)
    if decision and decision.rejected is not None:
        data["rejected_proposal"] = decision.rejected
        if (draft.stage == ARCHITECTURE and draft.studio and not site and decision.rejected.get("parking")
                and issue and issue["code"] in {"parking", "access"}):
            layout = FirstLayout.model_validate(decision.rejected)
            data["validated_parking_moves"] = list(islice(parking_options(repo, draft, layout), 4))
    if decision and decision.failures and decision.failures.count(decision.failures[-1]) >= 2:
        data["recovery"] = ("The same check has failed more than once. Address the reported cause with a different "
                            "layout, asset, or target. Keep the unaffected decisions.")
    if draft.stage == INFER:
        data["available_functions"] = find_functions(repo, draft.brief) if draft.brief else []
        if draft.brief:
            from .world_design import catalog as world_catalog

            options = world_catalog(repo, draft.brief, suggest=True)
            if options:
                data["world_plans"] = [{"template": row["plan"]["template"], "purpose": row["purpose"]}
                                       for row in options[:3]]
    if draft.location_function:
        contract = site.contract if site else repo.design.resolve(
            draft.location_function, draft.difficulty, include_encounters=draft.include_encounters)
        data["contract"] = {
            "function": contract["function"]["definition"],
            "activities": [row["definition"] for row in contract["activities"]],
            "difficulty": contract["difficulty"]["definition"],
            "placement_context": contract["placement_context"]["definition"],
        }
        function = data["contract"]["function"]
        if not site and draft.stage in {*BRIEFING, *DRAWING_STAGES, PROGRAM, ARCHITECTURE}:
            data["catalog_coverage"] = design_evidence.Choices(repo, data["contract"]).design_coverage()
        if "site_requirements" in function:
            data["site_contract"] = {k: function[k] for k in (
                "site_requirements", "vacant", "reward_policy", "placement_requirements",
                "site_landmarks", "population_profile", "default_encounter_group",
            ) if k in function}
            if site:
                data["site_contract"]["coverage"] = site.design_summary["site_coverage"]
                data["site_contract"]["missing"] = site.design_summary["missing"]
        if draft.stage in BRIEFING or draft.stage in DRAWING_STAGES:
            study = draft.exploration
            program = None
            if draft.stage == OPTIONS:
                program = study.programs.get(study.pending())
            elif draft.stage in DRAWING_STAGES and study and not draft.reconsidered:
                program = study.programs.get(study.selected())
            if program:
                data["spatial_program"] = program.model_dump(exclude_defaults=True)
            data["site_scale"] = _scale(repo, data["contract"], rules, draft.stage, site, program)
        data["contract"]["activities"] = [{k: v for k, v in activity.items() if k != "//design"}
                                          for activity in data["contract"]["activities"]]
    selection = draft.architectural_choice
    choice = {}
    if draft.architectural_decision:
        choice["architectural_decision"] = draft.architectural_decision.model_dump(exclude_none=True)
    elif selection:
        choice["prior_intent"] = selection.chosen.model_dump(exclude_none=True)
    if draft.stage in BRIEFING:
        # Each candidate is drawn independently. Only the comparison sees all three proposals.
        function = data["contract"]["function"]
        context_data = {
            "construction_workflow": True, "references": [], "brief": draft.brief, "revision": draft.revision,
            "site_constraints": draft.site_constraints.model_dump(exclude_none=True) if draft.site_constraints else None,
            "site_scale": data["site_scale"],
            **({"catalog_coverage": data["catalog_coverage"]} if "catalog_coverage" in data else {}),
            **({"site_contract": data["site_contract"]} if "site_contract" in data else {}),
            "use": {k: function[k] for k in ("id", "purpose", "required_activities") if k in function},
        }
        if draft.stage in {PROPERTY, SPATIAL}:
            context_data["space_needs"] = _space_needs(data["contract"])
        # The grammar describes the style across properties. Keep the comparison's
        # example solutions out of the decisions and the individual drawing calls.
        if draft.stage not in {PROPERTY, GRAMMAR} and draft.property_program:
            context_data["property_program"] = draft.property_program.model_dump()
        if draft.stage == GRAMMAR and draft.style_study:
            context_data["style_study"] = draft.style_study.model_dump()
        if draft.stage in {DECISIONS, SPATIAL, OPTIONS, COMPARE, BRIEF} and draft.grammar:
            context_data.update(_style_context(draft))
        if draft.stage in {SPATIAL, OPTIONS}:
            letter = study.pending()
            context_data["option"] = letter
            if decision := study.decision(letter):
                context_data["architectural_decision"] = decision.model_dump(exclude_none=True)
            if draft.stage == OPTIONS:
                context_data["palette"] = drawing_workspace.sketch_palette(repo)
                if "spatial_program" in data:
                    context_data["spatial_program"] = data["spatial_program"]
            if study.ground_tiles():
                context_data["owned_ground_tiles"] = study.ground_tiles()
            if study.replacement:
                context_data["reason_to_rethink"] = study.replacement.reason
        if draft.stage == COMPARE:
            study = draft.exploration
            context_data["can_replace"] = study.replacement is None
            context_data["_sketch_renders"] = []
            context_data["proposals"] = {}
            for label, plan in zip(drawing_workspace.OPTIONS, study.sketches, strict=True):
                drawing = drawing_workspace.draw(repo, plan, draft.site_constraints, exploring=True,
                                                 allow_components=rules.use_components)
                _, floors, bounds = drawing_workspace.inspect(repo, drawing)
                context_data["_sketch_renders"].append((label, floors, bounds))
                context_data["proposals"][label] = {
                    "title": plan.title, "levels": [level.z for level in plan.levels],
                    "spatial": spatial_observations.Survey(repo, drawing, rough=True).summary(compact=True),
                }
                if decision := study.decision(label):
                    context_data["proposals"][label]["intent"] = decision.decision
                if label in study.programs:
                    context_data["proposals"][label]["spatial_program"] = study.programs[label].model_dump(
                        exclude_defaults=True)
        if draft.stage == BRIEF:
            context_data.update(choice, world=siting.knowledge(repo))
        if issue:
            context_data.update(issue=issue, rejected_proposal=data.get("rejected_proposal"))
        return Sketch(repo), context_data
    brief = draft.direction if isinstance(draft.direction, drawing_workspace.ArchitecturalBrief) else None
    if draft.property_program and not site:
        data["property_program"] = draft.property_program.model_dump()
    if draft.grammar and not site:
        data.update(_style_context(draft))
    if not site and (brief or draft.stage in {*DRAWING_STAGES, "conversation"}):
        data.update(choice)
        if brief:
            data["architectural_brief"] = brief.model_dump(exclude_none=True)
        elif isinstance(selection, drawing_workspace.LegacySelection) and selection.grammar:
            data["architectural_grammar"] = selection.grammar.model_dump()
    if draft.stage in DRAWING_STAGES and draft.workspace:
        workspace = draft.workspace
        data.update(_drawing_context(repo, draft))
        data.setdefault("site_scale", SITE_SCALE)
        if draft.stage in {DETAIL, DRESS}:
            data["space_needs"] = _space_needs(data["contract"])
        if draft.sketch_revision is not None:
            data["sketch_revision"] = draft.sketch_revision
        if draft.stage == DETAIL:
            data["world"] = siting.knowledge(repo)
            if draft.exploration and not draft.reconsidered:
                comparison = draft.exploration.comparison
                if case := draft.exploration.defenses.get(draft.exploration.selected()):
                    data["case_for"] = case
                if comparison:
                    data["selection_reason"] = comparison.reason
                    data["selected_sketch"] = next(r.model_dump() for r in comparison.readings
                                                   if r.option == comparison.selected)
        if draft.stage == DIRECTION and draft.sketch_revision is not None:
            if workspace.independent:
                data["independent_review"] = workspace.independent.model_dump(exclude_none=True)
            if workspace.review_focus:
                data["review_focus"] = workspace.review_focus
            if workspace.addressed_findings:
                data["addressed_findings"] = workspace.addressed_findings
            # The first revision of the selected sketch is its detailed plan.
            count = workspace.revision - draft.sketch_revision - 1
            if count > 0:
                data["prior_responses"] = [item.text for item in draft.timeline
                                           if item.context == REVISING_DRAWING][-min(count, 3):]
        if workspace.character:
            data["architectural_character"] = workspace.character.model_dump()
        if workspace.influence:
            data["design_effect"] = workspace.influence.model_dump(exclude_none=True)
    if draft.stage == ARCHITECTURE and submission_model(draft) == direct_drawing.Registration:
        data["drawing"] = draft.drawing.model_dump(exclude_defaults=True)
        if issue and issue.get("blockers") and data.get("rejected_proposal"):
            data["paint_repairs"] = direct_drawing.paint_repairs(
                draft.drawing, data["rejected_proposal"], issue["blockers"],
            )
        if draft.workspace:
            if draft.workspace.plan.principles:
                data["architectural_intent"] = draft.workspace.plan.principles
            data["drawn_stairs"] = [s.model_dump(exclude_none=True) for s in draft.workspace.stairs]
            furnished = spatial_observations.Survey.registration(repo, draft.workspace, draft.drawing)
            data["_survey"] = furnished
            data["spatial"] = furnished.summary()
            data["spatial"]["since_furnishing"] = furnished.changes_since(
                spatial_observations.Survey(repo, draft.workspace)
            )
            data["_inspect_drawing"] = furnished.inspect
        data["surroundings"] = siting.surroundings(draft.direction.siting)
        return Sketch(repo), {k: v.model_dump(mode="json") if isinstance(v, Model) and not k.startswith("_")
                              else v for k, v in data.items()}
    if draft.stage == FURNISH and draft.comparing:
        activities = {a for _, level in site.plan.levels() for space in level.spaces for a in space.activities}
        assets = design_evidence.Choices(repo, data["contract"]).physical_assets(activities, optional=True)
        return site.sketch, {
            "additional_fixtures": sorted({ident for roles in assets.values() for ids in roles.values()
                                           for ident in ids if ident.startswith("f_")}),
            "construction_workflow": True, "references": [], "brief": draft.brief, "issue": issue,
            **({"site_contract": data["site_contract"]} if "site_contract" in data else {}),
            "spaces": design_evidence.composition(site), "land": design_evidence.lot_evidence(site),
            "surroundings": siting.surroundings(site.plan.siting), "access": design_evidence.access(site),
            "_decision": decision, "_trial": lambda change: preview(repo, draft, change),
            "floor_bounds": floor_extents(site),
        }
    if draft.baseline and draft.stage != REVIEW and (scope := draft.baseline.local_scope()):
        data.update(local_region=scope.regions[0].model_dump(exclude_none=True),
                    review_findings=[f.model_dump() for f in draft.review_findings],
                    current_plan=site.plan.model_dump(mode="json", by_alias=True, exclude_defaults=True),
                    floor_bounds=floor_extents(site))
        return site.sketch, data
    if draft.stage in DRAWING_STAGES:
        if submission_model(draft) in {Composition, SketchChoice}:
            # No first-author rationale, drawing or discovery history in the independent study.
            intent = draft.direction.siting
            data["site"] = intent.model_dump(exclude_none=True, exclude={"setback_and_orientation"})
            data.pop("rejected_proposal", None)
            if draft.alternate_sketch:
                data["sketches"] = [sketch.drawing(intent) for sketch in
                                    (draft.direction.composition, draft.alternate_sketch)]
            elif decision and decision.rejected:
                data["rejected_proposal"] = decision.rejected
            return Sketch(repo), {k: v.model_dump(mode="json") if isinstance(v, Model) and not k.startswith("_")
                                  else v for k, v in data.items()}
        neutral = drawing_workspace.sketch_palette(repo)
        data["palette"] = (design_evidence.building_materials(repo, data.get("contract"), sketch=neutral)
                           if draft.stage in {DETAIL, DIRECTION} else neutral)
        if submission_model(draft) in {DrawSite, FurnishSite, FurnishDrawing}:
            if not brief:
                data["world"] = siting.knowledge(repo)
            choices = design_evidence.Choices(repo, data["contract"])
            if draft.stage == DRESS:
                data["fixture_palette"] = choices.furnishing_palette()
                data["equipment_options"] = choices.equipment_options(choices.activities)
            if not draft.workspace:
                data["physical_assets"] = choices.physical_assets(choices.activities, optional=True)
                data["growing_assets"] = choices.growing_assets(choices.function["required_activities"])
        else:
            data["architectural_drawing"] = True
    intent = site.plan.siting if site else draft.direction.siting if draft.direction and not brief else None
    if intent:
        data["site_intent"] = intent.model_dump(exclude_none=True, exclude={"neighbors"})
        data["surroundings"] = siting.surroundings(intent)
        if site and draft.stage in {ARCHITECTURE, SCENE, REVIEW, REVISE}:
            data["frontage_observed"] = design_evidence.frontage(site)
    if draft.direction and draft.stage != DIRECTION and "architectural_brief" not in data:
        data["direction"] = draft.direction.intent()
        if brief:
            if draft.grammar:
                data["direction"]["grammar"] = draft.grammar.model_dump()
            data["direction"].update(choice)
    if draft.functional_program:
        data["program"] = draft.functional_program.model_dump(exclude={"intentions"})
    if site:
        data["current_plan"] = site.plan.model_dump(
            mode="json", by_alias=True, exclude_defaults=True, exclude_none=True, exclude={"stocking"},
        )
        data["floor_bounds"] = floor_extents(site)
        data["outstanding_requirements"] = site.design_summary["missing"][:24]
        if draft.stage in {FURNISH, POPULATE, SCENE, REVISE, REVIEW}:
            data["circulation"] = design_evidence.access(site)
        if draft.stage == POPULATE:
            data["stock_report"] = {**(draft.stock_report or {}), "leave_empty": site.plan.stocking.empty}
            if draft.include_encounters:
                data["automatic_population"] = design_evidence.population_allocation(site)
            data["stock_requirement_coverage"] = design_evidence.requirement_coverage(site)
    stage = draft.stage
    if stage == ARCHITECTURE and not site and draft.functional_program and draft.functional_program.study:
        if draft.functional_program.study.strategies:
            data["equipment"] = equipment(repo, draft.functional_program)
        else:
            data["trial_fit"] = trial_fit(repo, draft.functional_program)
        if any(isinstance(d, StationPlan) for d in draft.functional_program.study.drawings):
            # See the realized stations instead of redundant stamp instructions.
            data["program"] = draft.functional_program.model_dump(exclude={"study": {"drawings"}, "intentions": True})
    if rules.full_plans and (stage == PROGRAM or stage == ARCHITECTURE and not site):
        buildings = furniture_examples.building_samples(repo, draft.location_function)
        # Carry unexpected analogues from the designer's own site study into the program.
        selected = building_details.Observations()
        for key in draft.study_sources:
            if key in repo.map_index:
                try:
                    doc = repo.document(key)
                except (ValueError, FileNotFoundError):
                    continue
                selected.observe(repo, doc)
        if selected.maps:
            buildings["studied_sites"] = selected
        data["_building_samples"] = buildings
        if stage == ARCHITECTURE:
            data["structural_examples"] = structures.profile(repo, buildings)
    if stage == ARCHITECTURE and not site:
        data["building_materials"] = design_evidence.building_materials(repo, data["contract"])
    if stage == REVIEW:
        data["lot_evidence"] = design_evidence.lot_evidence(site)
        data["registered_connections"] = spatial_observations.registered_links(site)
        if submission_model(draft) is SiteVerdict:
            findings, data["_busy_room"] = design_evidence.fixture_access(site)
            if findings:
                data["fixture_access"] = findings
    if stage in {POPULATE, REVIEW}:
        data["spatial_evidence"] = design_evidence.spatial_evidence(site)
    if stage in {SCENE, REVIEW}:
        data["reward_paths"] = design_evidence.reward_paths(site)
        signs = []
        for p, cell in site.sketch.cells.items():
            if cell.furniture in {"f_sign", "f_sign_warning"}:
                native = site.furnishings.native.get(p)
                signs.append({"at": p, "message": native.signage if isinstance(native, Sign) else None})
        if signs:
            data["signs"] = signs
        if interfaces := structures.interfaces(site):
            data["structural_review"] = interfaces
    if stage == SCENE:
        data["workspace"] = design_evidence.workspace(site)
        rooms = furniture_examples.room_samples(repo, draft.location_function) if rules.furnished_examples else None
        if notes := design_evidence.spacing(site, rooms):
            data["spacing"] = notes
        data["terrain_layers"] = [
            {"z": z, "base": level.base, "areas": [area.model_dump(exclude_none=True) for area in level.areas],
             "remaining_areas": MAX_SURFACES_PER_FLOOR - len(level.areas)} for z, level in site.plan.levels()
        ]
    if stage in {PROGRAM, ARCHITECTURE, FURNISH, POPULATE}:
        focus = draft.pending_areas[0] if stage == FURNISH and draft.pending_areas else None
        preferences = Preferences(data["contract"], site, focus)
        choices = design_evidence.Choices(repo, data["contract"], preferences)
        if stage == ARCHITECTURE and draft.functional_program:
            performing = {a for space in draft.functional_program.spaces for a in space.activities}
        elif site:
            performing = {a for _, level in site.plan.levels() for space in level.spaces for a in space.activities}
        else:
            performing = choices.function["required_activities"]
        if stage == PROGRAM:
            performing = [a["id"] for a in data["contract"]["activities"]]
            data["stock_fixture_choices"] = choices.stock_fixtures(performing)
            data["growing_assets"] = choices.growing_assets(performing)
            core = choices.physical_assets(choices.function["required_activities"], optional=False)
            primary = {asset for roles in core.values() for ids in roles.values() for asset in ids}
            if rules.full_plans:
                data["authored_details"] = {q: b.compact(primary, choices) for q, b in buildings.items() if b.maps}
        if focus:
            data["develop_only"] = focus
            if draft.studio and draft.studio.reviews:
                data["unfinished"] = {name: task for name, task in draft.studio.reviews[-1].unfinished.items()
                                      if name in focus}
            data["last_area"] = len(draft.pending_areas) == 1
            performing = {a for _, level in site.plan.levels() for space in level.spaces
                          if space.name in focus for a in space.activities}
            data["outstanding_requirements"] = physical_deficits(site, focus)
        if stage == FURNISH and site and not draft.comparing:
            supported = {a for _, level in site.plan.levels() for space in level.spaces
                         if not focus or space.name in focus for a in space.supports}
            data["fixture_palette"] = choices.furnishing_palette((performing | supported) & choices.activities.keys())
        if stage == PROGRAM or stage == ARCHITECTURE and not site:
            data["physical_assets"] = choices.physical_assets(performing, optional=stage != ARCHITECTURE)
        if stage == FURNISH:
            data["equipment_options"] = choices.equipment_options(performing)
        if rules.full_plans and (stage == PROGRAM or stage == ARCHITECTURE and not site):
            relevant = {asset for roles in data.get("physical_assets", {}).values()
                        for ids in roles.values() for asset in ids}
            if site:
                relevant.update(part.asset for spec in site.plan.arrangements if not focus or spec.space in focus
                                for part in spec.parts)
            if stage == ARCHITECTURE:
                if not site and draft.functional_program and draft.functional_program.study:
                    if "equipment" in data:
                        relevant.update(asset for kit in data["equipment"].values() for asset in kit["legend"].values())
                    else:
                        relevant.update(part.asset for group in draft.functional_program.study.groups()
                                        for part in group.parts)
                data["material_evidence"] = design_evidence.material_evidence(repo, draft.location_function,
                                                                             relevant, site)
            core = choices.physical_assets(choices.function["required_activities"], optional=False)
            priority = {asset for roles in core.values() for ids in roles.values() for asset in ids}
            if examples := furniture_examples.references(repo, draft.location_function, relevant, priority):
                data["furniture_examples"] = examples
        if stage == PROGRAM and rules.full_plans:
            fixtures = {part.asset for spec in site.plan.arrangements if not focus or spec.space in focus
                        for part in spec.parts} if site else set()
            if sample := design_evidence.studied_group(repo, draft.study_sources, data["physical_assets"], fixtures):
                data["studied_group"] = sample
            terms = [draft.brief or "", choices.function["id"], choices.function.get("purpose", "")]
            if draft.direction:
                terms.append(draft.direction.history_and_identity)
                if isinstance(draft.direction, Direction):
                    terms.append(draft.direction.options[draft.direction.selected - 1].legend)
            suggestions = repo.arrangements.suggestions(
                performing, " ".join(terms), setting=choices.function.get("placement_context", ""),
                installed=fixtures, inventories=furniture_examples.inventories(repo, draft.location_function),
                contract=choices.activities, preferences=preferences,
            ) if rules.use_components else {}
            if suggestions:
                data["station_library"] = suggestions
            rooms = furniture_examples.room_samples(repo, draft.location_function)
            anchors = fixtures or (priority & relevant)
            if references := rooms.select(repo, anchors or relevant, fixtures):
                data["room_references"] = references
            candidates = relevant | {asset for options in suggestions.values() for _, legend in options.values()
                                     for asset in legend.values()}
            if backed := sorted(a for a in candidates if rooms.prefers_wall(a)):
                data["usually_wall_backed"] = backed
            if not suggestions:
                examples = design_evidence.authored_groups(
                    repo, data["physical_assets"], choices.function["required_activities"] if not site else performing,
                    fixtures,
                )
                if examples:
                    data["authored_groups"] = examples
        if stage == FURNISH:
            rooms = furniture_examples.room_samples(repo, draft.location_function) if rules.furnished_examples else None
            if submission_model(draft) == ComposeArea:
                data["workspace"] = design_evidence.composition(site, focus)
                # A rejected pre-upgrade submission can still target the former cleared workspace.
                if decision and decision.empty_workspace and decision.rejected:
                    shell_plan = site.plan.model_copy(update={
                        **{key: [a for a in getattr(site.plan, key) if a.space not in focus]
                           for key in ("arrangements", "nested", "equipment")},
                    })
                    shell = draft.model_copy(update={"construction_plan": shell_plan})
                    try:
                        visible = construct(repo, shell)
                    except SpatialError:
                        # An area with fixed dependencies (e.g. attached stock) stays in edit mode.
                        decision.empty_workspace = False
                    else:
                        decision.empty_workspace = True
                        data["_room_search"] = data["workspace"]
                        data["_display_draft"] = shell
                        data["workspace"] = design_evidence.composition(visible, focus)
                        data["outstanding_requirements"] = physical_deficits(visible, focus)
                        data["empty_workspace"] = True
                        data["_site"] = visible
                data["_check_area"] = lambda proposal: check_area(repo, draft, proposal, rooms)
                if rules.use_components:
                    def station_options(name):
                        space = next(s for _, level in site.plan.levels() for s in level.spaces if s.name == name)
                        installed = {part.asset for a in site.plan.arrangements if a.space == name for part in a.parts}
                        suggestions = repo.arrangements.suggestions(
                            space.activities, draft.brief, setting=choices.function.get("placement_context", ""),
                            installed=installed, inventories=(furniture_examples.inventories(repo, draft.location_function)
                                                             if rules.furnished_examples else None),
                            contract=choices.activities, preferences=preferences,
                        )
                        return {"station_library": suggestions,
                                "fits": arrangements.fits(data["workspace"][name], suggestions, rooms)}

                    data["_fit_options"] = station_options
                if not data.get("empty_workspace"):
                    data["detail_groups"] = choices.detail_groups(site, focus)
                if notes := design_evidence.spacing(data["_site"], rooms, focus):
                    data["spacing"] = notes
            else:
                data["workspace"] = design_evidence.workspace(site, focus)
        if stage == POPULATE:
            observed = defaultdict(int)
            if rules.furnished_examples:
                for source in furniture_examples.building_samples(repo, draft.location_function).values():
                    for pair, count in source.stock.items():
                        observed[pair] += count
            data["stock_choices"] = choices.stock(site, observed)
            if draft.include_encounters:
                data["_encounter_options"] = lambda spaces, **filters: choices.encounter_options(site, spaces, **filters)
    if stage in {POPULATE, REVIEW}:
        data["current_primary_rewards"] = [row for row in site.design_summary["rewards"] if row["primary"]]
    if site and draft.functional_program:
        planned = {a for s in draft.functional_program.spaces for a in s.activities}
        built = {a for _, level in site.plan.levels() for s in level.spaces for a in s.activities}
        if planned - built:
            data["planned_activities_absent"] = sorted(planned - built)
    if (isinstance(draft.direction, SiteBrief) and draft.direction.composition and
            (stage == PROGRAM or (stage == ARCHITECTURE and draft.studio and not draft.studio.layouts))
            and not site and not (decision and decision.rejected)):
        data["site_sketch"] = draft.direction.composition.drawing(draft.direction.siting)
        if stage == PROGRAM and draft.alternate_sketch:
            data["alternate_sketch"] = draft.alternate_sketch.drawing(draft.direction.siting)
    if stage == PROGRAM and rules.full_plans:
        options = precedents.rank(draft.location_function, draft.brief)
        data["pattern_index"] = [[ident, title, lesson] for ident, _, title, lesson in options[:6]]
    if stage == ARCHITECTURE and draft.studio and not site:
        studio = draft.studio
        # The fit already contains the measured equipment and the full asset list is available on demand.
        for key in ("physical_assets", "furniture_examples"):
            data.pop(key, None)
        data["program"] = {
            "spaces": [s.model_dump(exclude={"purpose", "capacity"}) for s in draft.functional_program.spaces],
            "provisions": [[p.need, p.space, p.evidence] for p in draft.functional_program.provisions],
        }
        data["study_task"] = "first"
        strategies = draft.functional_program.study.strategies
        if strategies:
            pick = studio.chosen if studio.reviews else int(bool(studio.layouts))
            strategy = strategies[pick]
            if pick == 1 and draft.alternate_sketch and not studio.reviews and not (decision and decision.rejected):
                data["site_sketch"] = draft.alternate_sketch.drawing(draft.direction.siting)
            data["strategy"] = strategy
            data["study_task"] = "independent"
            data["program"]["spaces"] = [s.model_dump(exclude={"relationships"})
                                         for s in draft.functional_program.spaces]
            if rules.full_plans and not (decision and decision.rejected) and not studio.reviews:
                options = precedents.rank(draft.location_function, strategy)
                chosen = next((row for row in options if strategy.startswith((row[0] + " ", row[0] + ":"))),
                              options[pick])
                data["precedent_key"] = precedents.KEY
                data["precedents"] = precedents.examples(repo, [chosen])
        if studio.layouts and (studio.reviews or not strategies):
            layout = studio.layouts[studio.chosen or 0]
            _, previous = build_study(repo, draft, layout)
            rooms, images = architecture_study.drawings(previous, 1, floor_extents(previous))
            data.update(study_task="contrast", preceding_spaces=rooms, drawing_key=architecture_study.KEY,
                        _floor_images=images)
            if studio.reviews:
                review = studio.reviews[-1]
                if review.decision == "reconsider":
                    data.pop("strategy", None)
                data.update(study_task=review.decision, change_requested=review.instruction)
                if review.decision == "refine":
                    data["selected_geometry"] = layout.model_dump(by_alias=True, exclude_defaults=True)
        if decision and decision.rejected:
            data.pop("_floor_images", None)
            data.pop("selected_geometry", None)
    # Verify earlier observations on the built map without prescribing a discarded edit.
    if site and draft.studio and draft.studio.reviews and stage == REVIEW and not draft.baseline:
        last = draft.studio.reviews[-1]
        if last.outcome == "outstanding":
            data["outstanding_architecture"] = last.evidence
    if site and draft.functional_program and draft.functional_program.provisions:
        active = draft.pending_areas[0] if stage == FURNISH and draft.pending_areas else None
        data["provisions"] = building_details.progress(draft.functional_program, site, active)
        data["program"] = draft.functional_program.model_dump(exclude={"provisions", "intentions"})
    if draft.functional_program and stage in {ARCHITECTURE, FURNISH, POPULATE, SCENE}:
        active = draft.pending_areas[0] if stage == FURNISH and draft.pending_areas else None
        intentions = draft.functional_program.intentions
        if visible := settings.project(intentions, active):
            data["setting_intentions"] = visible
    # Preserve the intended outcome without presenting old coordinates as current evidence.
    if draft.review_findings and stage == REVIEW:
        data["verify_after_changes"] = [
            f.player_test for f in draft.review_findings if f.severity != "limitation" and f.player_test
        ]
    elif draft.review_findings:
        data["review_findings"] = [
            finding.model_dump(mode="json") for finding in draft.review_findings
            if draft.stage not in {ARCHITECTURE, FURNISH, POPULATE, SCENE} or draft.stage == finding.stage
        ]
    return data["_site"].sketch if site else Sketch(repo), {
        name: value.model_dump(mode="json") if not name.startswith("_") and isinstance(value, Model) else value
        for name, value in data.items()
    }


def correction_stage(findings):
    stages = (finding.stage for finding in findings if finding.severity != "limitation")
    return min(stages, key=STAGES.index, default=None)


def apply_verdict(draft, site, verdict):
    """Blockers take precedence. Optional trials need a validated fallback."""
    draft.review_findings = verdict.findings
    if isinstance(verdict, TrialVerdict):
        adopt = (verdict.choice == "adopt_candidate" and not correction_stage(verdict.findings)
                 and draft.construction_plan != draft.baseline.plan)
        finish_trial(draft, adopt, verdict.comparison)
        return

    required = [f for f in verdict.findings if f.severity == "blocking"]
    if not required:
        for record in draft.revision_log:
            if record.outcome in {"required", "attempted"}:
                record.outcome = "resolved"
    if required and isinstance(verdict, SiteVerdict):
        draft.review_findings = required
        for finding in required:
            draft.revision_log.append(RevisionRecord(
                stage=finding.stage, objective=finding.player_test or finding.issue,
                outcome="required", evidence=finding.issue))

    stage = correction_stage(draft.review_findings)
    if not stage:
        draft.stage = PRESENT
        return
    if (not required and isinstance(verdict, SiteVerdict) and draft.validated_data and draft.validated_output
            and draft.native_capture_revision == draft.construction_revision):
        target = next(f for f in verdict.findings if f.stage == stage and f.severity == "significant")
        # An optional change must have a concrete target on the validated map.
        try:
            if not target.region:
                raise SpatialError("scope", "No local region specified for optional change.")
            ConstructionScope(name="Optional change", regions=[target.region]).guard(site.sketch)
        except SpatialError as error:
            draft.review_findings = [f.model_copy(update={"severity": "limitation"}) for f in verdict.findings]
            draft.revision_log.append(RevisionRecord(
                stage=stage, objective=target.player_test or target.issue, outcome="retained",
                evidence=error.issue["message"]))
            draft.stage = PRESENT
            return
        findings = [target if f is target else f.model_copy(update={"severity": "limitation"})
                    for f in verdict.findings]
        draft.baseline = Baseline(
            plan=draft.construction_plan.model_copy(deep=True), program=draft.functional_program,
            revision=draft.construction_revision, data_hash=draft.validated_data,
            output_hash=draft.validated_output, evidence=draft.evidence,
            bounds=floor_extents(site), findings=findings,
        )
        draft.review_findings = [target]
    else:
        outstanding = [f.issue for f in draft.review_findings if f.severity != "limitation"]
        if draft.repairs >= MAX_REVIEW_CORRECTIONS:
            raise SpatialError("construction_review", "Review still found unresolved design issues: "
                               + "; ".join(outstanding))
        draft.repairs += 1
    draft.stage = stage


def _apply_legacy_design(repo, draft, proposal):
    """Finish an already started sketch, program or pair of studies on its original terms."""
    stage = draft.stage
    if stage in {DIRECTION, DRESS}:
        if isinstance(proposal, Composition):
            proposal.drawing(draft.direction.siting)
            draft.alternate_sketch = proposal
            return
        if isinstance(proposal, SketchChoice):
            draft.sketch_choice = proposal
            if proposal.selected == 2:
                draft.direction.composition, draft.alternate_sketch = draft.alternate_sketch, draft.direction.composition
            draft.direction = draft.direction.model_copy(update=proposal.model_dump(exclude={"selected", "comparison"}))
            draft.stage = PROGRAM
            return
        if isinstance(proposal, Direction) and proposal.options[0].diagram == proposal.options[1].diagram:
            raise SpatialError("design", "Compare two different property layouts before choosing one.")
        if proposal.siting:
            siting.orient(proposal.siting, draft.site_constraints)
            siting.validate(repo, proposal.siting, draft.site_constraints)
        if isinstance(proposal, DrawSite):
            direct_drawing.validate(repo, proposal.drawing, proposal.siting)
            draft.drawing = proposal.drawing
            draft.direction = SiteBrief.model_validate(proposal.model_dump(include=set(SiteBrief.model_fields)))
            draft.stage = ARCHITECTURE
            return
        if isinstance(proposal, SiteBrief) and proposal.composition:
            proposal.composition.drawing(proposal.siting)
        draft.direction = proposal
        lookups = draft.decision.lookups if draft.decision and reference_policy.for_draft(draft).full_plans else []
        draft.study_sources = list(dict.fromkeys(
            example["source"] for lookup in lookups
            if lookup["tool"] == "study_sites" and isinstance(lookup["result"], list)
            for example in lookup["result"]
        ))[:6]
        if not isinstance(proposal, ComposedBrief):
            draft.stage = PROGRAM
        return
    if stage == PROGRAM:
        contract = repo.design.resolve(draft.location_function, draft.difficulty,
                                       include_encounters=draft.include_encounters)
        if len({space.name for space in proposal.spaces}) != len(proposal.spaces):
            raise SpatialError("design", "Give each proposed space a distinct name.")
        check_activities(contract, {act for space in proposal.spaces for act in space.activities},
                         {act for space in proposal.spaces for act in space.supports})
        settings.amend([], proposal.intentions, [], {s.name for s in proposal.spaces})
        building_details.validate(repo, proposal)
        if isinstance(proposal, DesignProgram):
            proposal = Program.model_validate(proposal.model_dump())
        if proposal.study:
            allow = reference_policy.for_draft(draft).use_components
            drawings = [d.expanded(repo, allow_layouts=allow) if isinstance(d, StationPlan) else d
                        for d in proposal.study.drawings]
            study = proposal.study.model_copy(update={"drawings": drawings})
            proposal = proposal.model_copy(update={"study": study})
            if study.strategies:
                equipment(repo, proposal)
            else:
                trial_fit(repo, proposal)
        draft.functional_program = proposal
        if isinstance(draft.direction, SiteBrief) and proposal.study and not draft.construction_plan:
            draft.studio = Studio()
        draft.stage = ARCHITECTURE
        return
    if isinstance(proposal, Replan):
        if stage != ARCHITECTURE or draft.construction_plan or draft.backtracks >= MAX_BACKTRACKS:
            raise SpatialError("construction_review", "Cannot restart the initial study. " + proposal.reason)
        draft.backtracks += 1
        draft.revision_route = proposal.reason
        draft.studio = None
        draft.stage = PROGRAM
        return

    if stage == CRITIQUE:
        studio = draft.studio
        order = studio.order(draft.id)
        if proposal.selected > len(order):
            raise SpatialError("design", "Choose an available study number.")
        if isinstance(proposal, Comparison) and len(proposal.appraisal) != len(order):
            raise SpatialError("design", "Appraise each supplied study once in order.")
        tested = None
        if isinstance(proposal, Comparison) and proposal.tested_change:
            lookups = draft.decision.lookups if draft.decision else []
            trials = [row["arguments"] for row in lookups if row["tool"] == "test_study"
                      and row["arguments"]["name"] == proposal.tested_change
                      and row["arguments"]["study"] == proposal.selected and "error" not in row["result"]]
            if len(trials) != 1 or studio.reviews or proposal.decision != "refine":
                raise SpatialError("design", "Use tested_change only to refine its source with a successful test.")
            tested, _ = test_study(repo, draft, Trial.model_validate(trials[0]))
        studio.reviewed.append(order)
        studio.chosen = order[proposal.selected - 1]
        studio.reviews.append(ArchitecturalReview.model_validate(proposal.model_dump()))
        if isinstance(proposal, Verification):
            draft.revision_log.append(RevisionRecord(
                stage=CRITIQUE, objective=studio.reviews[0].weakest_relationship or "Architectural study",
                outcome="resolved" if proposal.outcome in {"resolved", "superseded"} else "retained",
                evidence=proposal.evidence,
            ))
        if tested:
            studio.layouts.append(tested)
            return
        if proposal.decision in {"refine", "reconsider"}:
            draft.stage = ARCHITECTURE
            return
        return adopt_study(repo, draft)


def _develop_sketch(repo, draft, letter):
    study = draft.exploration
    slot = drawing_workspace.OPTIONS.index(letter)
    # Expand the sketch's enclosures into editable doors and fixture reservations.
    draft.workspace = drawing_workspace.draw(repo, study.sketches[slot], draft.site_constraints,
                                             decision=study.decision(letter),
                                             allow_components=reference_policy.for_draft(draft).use_components)
    if isinstance(study.proposals, drawing_workspace.Shortlist):
        draft.architectural_choice = drawing_workspace.DecisionSelection(
            ideas=study.proposals.ideas, index=study.proposals.shortlist[slot] - 1)
    draft.sketch_revision = draft.workspace.revision
    draft.stage = DETAIL


def _compare_sketches(repo, draft, proposal):
    study = draft.exploration
    details = []
    for reading in proposal.readings:
        letter = reading.option
        decision = study.decision(letter)
        if rationale := study.defenses.get(letter) or (decision and decision.decision):
            details.append(f"{letter} · {rationale}")
        details.append(f"{letter} · {reading.organization} {reading.strength} {reading.tradeoff}")
    if proposal.replace:
        if study.replacement:
            raise SpatialError("design", "The comparison already used its redraw. Choose among the current sketches.")
        study.replacement = proposal
        study.programs.pop(proposal.replace, None)
        draft.stage = SPATIAL if study.proposals else OPTIONS
        label = f"Reconsidering sketch {proposal.replace}"
    else:
        _develop_sketch(repo, draft, proposal.selected)
        decision = study.decision(proposal.selected)
        study.comparison = proposal
        label = f"Selected sketch {proposal.selected} · {decision.title if decision else draft.workspace.plan.title}"
    draft.timeline.append(entry("activity", proposal.reason, context=label,
                                details_label="Compare the three sketches", details=details))


def _record_brief(draft, brief):
    draft.direction = brief
    design = brief.design
    details = [brief.history_and_identity, brief.siting.setting, brief.siting.setback_and_orientation,
               design.form, design.organization]
    if decision := draft.architectural_decision:
        if decision.decision != design.organization:
            details.append(decision.decision)
        details.extend(part.effect for part in decision.consequences)
    draft.timeline.append(entry("activity", design.identity, context="Architectural brief",
                                details_label="Use, site and form", details=details))


def _develop_selection(repo, draft, proposal):
    """Apply a detail or review edit to the selected drawing, including any change of direction."""
    previous = draft.workspace
    first = draft.stage == DETAIL
    if first and (not isinstance(proposal, drawing_workspace.Detail) or previous is None
                  or previous.revision != draft.sketch_revision):
        raise SpatialError("design", "Develop the selected drawing with element edits.")
    original = draft.architectural_decision
    if proposal.reconsider and not original:
        raise SpatialError("design", "This saved drawing has no architectural decision to replace.")
    decision = proposal.reconsider or original
    plan = proposal.revised(previous.plan, previous.previous_plan)
    workspace = drawing_workspace.draw(repo, plan, draft.site_constraints, previous.revision + 1, decision=decision,
                                       allow_components=reference_policy.for_draft(draft).use_components)
    if workspace.drawing == previous.drawing and workspace.reservations == previous.reservations and (
        decision != original or workspace.plan.wall_exceptions == previous.plan.wall_exceptions
    ):
        raise SpatialError("design", "Develop the inspected plan with visible changes or accept it in review.")

    intent = proposal.siting if first else draft.direction.siting
    if first:
        siting.orient(intent, draft.site_constraints)
        siting.validate(repo, intent, draft.site_constraints)
        siting.check_placement(intent, repo.design.require(
            "location_function", draft.location_function)["definition"].get("placement_requirements"))
        ground = next(f for f in previous.drawing.floors if f.z == 0)
        if {p.omt for p in intent.parcels} != set(ground.tiles):
            raise SpatialError("site", "Keep the selected sketch's ground parcels.")
    direct_drawing.validate(repo, workspace.drawing, intent)

    workspace.previous_plan = previous.plan
    # Publish the decision and the drawing together once placement and geometry are valid.
    if decision != original:
        draft.reconsidered = decision
        draft.timeline.append(entry("activity", decision.decision, context=f"Reconsidered · {decision.title}",
                                    details_label="Earlier decision", details=[original.decision]))
    if first or decision != original:
        use = draft.property_program.users_and_use if draft.property_program else draft.brief[:600]
        _record_brief(draft, drawing_workspace.ArchitecturalBrief(
            history_and_identity=use or workspace.plan.title, siting=intent,
            design=drawing_workspace.SiteDesign(
                identity=proposal.assessment, form=workspace.drawn_extent(),
                organization=decision.decision if decision else workspace.plan.title,
            ),
        ))
    else:
        draft.direction.design.form = workspace.drawn_extent()

    draft.workspace = workspace
    draft.stage = INDEPENDENT if first else DIRECTION
    if first:
        return
    workspace.review_focus = previous.review_focus
    workspace.addressed_findings = list(previous.addressed_findings)
    if previous.independent and previous.independent.critique:
        workspace.addressed_findings.append(previous.independent.critique)
    response = proposal.response_to_review or proposal.assessment
    draft.timeline.append(entry("activity", response, context=REVISING_DRAWING))
    if (proposal.review_request and not workspace.review_focus and workspace.drawing != previous.drawing
            and proposal.review_request.casefold() not in {s.casefold() for s in workspace.addressed_findings}):
        workspace.review_focus = proposal.review_request
        draft.stage = INDEPENDENT


def apply(repo, draft, proposal):
    stage = draft.stage
    if stage == INFER:
        if not proposal.location_function:
            raise SpatialError("brief", proposal.explanation)
        repo.design.resolve(proposal.location_function, draft.difficulty, include_encounters=draft.include_encounters)
        draft.location_function = proposal.location_function
        draft.stage = PROPERTY
        return
    if stage == PROPERTY:
        draft.property_program = proposal
        draft.timeline.append(entry(
            "activity", proposal.users_and_use, context="Property program",
            details_label="Requirements, arrivals and property features",
            details=[f"Required · {proposal.requirements}", f"Arrivals and service · {proposal.arrivals_and_service}",
                     *(f"Built in · {part.name} · {part.purpose}" for part in proposal.built_ins),
                     *(f"{part.name} · {part.purpose}" for part in proposal.additions)],
        ))
        # Choose once. The saved exploration keeps redraws and resumed jobs on the same path.
        if os.environ.get("CATACLYSM_DIRECT_SKETCHES") == "1":
            draft.exploration = drawing_workspace.Exploration()
            draft.stage = OPTIONS
        else:
            # A shortlist starts its exploration later, when all five ideas are available.
            if os.environ.get("CATACLYSM_SINGLE_SKETCH") != "0":
                draft.exploration = drawing_workspace.Exploration()
            draft.stage = CONTRAST
        return
    if stage == CONTRAST:
        draft.style_study = proposal
        draft.timeline.append(entry(
            "activity", proposal.identity, context=f"Architectural contrast · {proposal.target}",
            details_label="Other traditions on the same site",
            details=[f"{c.style} · {c.approach} {c.distinction}" for c in proposal.contrasts],
        ))
        draft.stage = GRAMMAR
        return
    if stage == GRAMMAR:
        draft.grammar = proposal
        draft.timeline.append(entry(
            "activity", proposal.principles, context="Architectural grammar",
            details_label="What the style leaves open", details=[proposal.freedoms],
        ))
        draft.stage = DECISIONS
        return
    if stage == DECISIONS:
        draft.exploration = drawing_workspace.Exploration(proposals=proposal)
        if isinstance(proposal, drawing_workspace.ArchitecturalDecision):
            draft.timeline.append(entry("activity", proposal.decision, context=proposal.title))
            draft.stage = SPATIAL
            return
        letters = dict(zip(proposal.shortlist, drawing_workspace.OPTIONS))
        draft.timeline.append(entry(
            "activity", proposal.differences, context="Three approaches to sketch",
            details_label="All five architectural decisions",
            details=[f"{letters[i] + ' · ' if i in letters else ''}{idea.title} — {idea.decision}"
                     for i, idea in enumerate(proposal.ideas, 1)],
        ))
        draft.stage = SPATIAL
        return
    if stage == SPATIAL:
        contract = repo.design.resolve(draft.location_function, draft.difficulty,
                                       include_encounters=draft.include_encounters)
        _check_activity_ids(contract, {activity for area in proposal.areas for activity in area.activities})
        study = draft.exploration
        study.programs[study.pending()] = proposal
        draft.stage = OPTIONS
        return
    if stage == OPTIONS:
        if draft.location_function:
            function = repo.design.require("location_function", draft.location_function)["definition"]
            if rules := function.get("placement_requirements"):
                tiles = {p for level in proposal.levels if level.z == 0 for p in level.tiles}
                if len(tiles) < len(rules["locations"]) or "span" in rules and not any(
                    (x + 1, y) in tiles or (x, y + 1) in tiles for x, y in tiles
                ):
                    raise SpatialError("site", f"Reserve connected ground parcels for {rules['locations']}.")
        drawing_workspace.add_alternative(repo, draft.exploration, proposal, draft.site_constraints,
                                          allow_components=reference_policy.for_draft(draft).use_components)
        if isinstance(draft.exploration.proposals, drawing_workspace.ArchitecturalDecision):
            _develop_sketch(repo, draft, draft.exploration.selected())
        elif len(draft.exploration.sketches) == len(drawing_workspace.OPTIONS):
            draft.stage = COMPARE
        elif draft.exploration.programs:  # Older checkpoints draw directly from the shortlist.
            draft.stage = SPATIAL
        return
    if stage == COMPARE:
        return _compare_sketches(repo, draft, proposal)
    if stage == BRIEF:
        # Standalone briefs belong to saved workflows that predate sketch selection.
        siting.orient(proposal.siting, draft.site_constraints)
        siting.validate(repo, proposal.siting, draft.site_constraints)
        _record_brief(draft, proposal)
        draft.stage = DIRECTION
        return
    if stage == DETAIL:
        return _develop_selection(repo, draft, proposal)
    if stage == INDEPENDENT:
        draft.workspace.independent = proposal
        draft.timeline.append(entry(
            "activity", proposal.style, context=f"Independent architectural review · Revision {draft.workspace.revision}",
            details_label="Organization, evidence and critique",
            details=[proposal.organization, proposal.evidence] + ([proposal.critique] if proposal.critique else []),
        ))
        draft.stage = DIRECTION
        return
    if stage == DIRECTION and (
        draft.sketch_revision is not None or isinstance(proposal, (drawing_workspace.Plan, drawing_workspace.Review))
    ):
        previous = draft.workspace
        selection = draft.architectural_choice
        decision = draft.architectural_decision
        if draft.sketch_revision is not None and not isinstance(proposal, drawing_workspace.Review):
            raise SpatialError("design", "Inspect the current drawing and revise it by ID or accept it.")
        if isinstance(proposal, drawing_workspace.Review):
            if previous is None:
                raise SpatialError("geometry", "Draw the architecture before reviewing it.")
            if proposal.reconsider and (draft.sketch_revision is None or proposal.decision != "revise"):
                raise SpatialError("design", "Reconsider the decision while editing a selected sketch.")
            if proposal.decision == "accept":
                legacy_style = isinstance(selection, drawing_workspace.LegacySelection) and selection.grammar is not None
                require_style = draft.sketch_revision is None and (
                    draft.grammar is not None or legacy_style
                    or isinstance(draft.direction, drawing_workspace.ArchitecturalBrief)
                )
                previous.accept(repo, proposal, decision=decision, require_character=require_style)
                if previous.independent:
                    draft.timeline.append(entry("activity", proposal.response_to_review or proposal.assessment,
                                                context="Architect’s response"))
                if exceptions := previous.plan.wall_exceptions:
                    draft.timeline.append(entry(
                        "activity", "The drawing retains walls thicker than one tile.",
                        details_label="Wall locations and reasons",
                        details=[f"Level {wall.z} · {list(wall.rect)} — {wall.reason}" for wall in exceptions],
                    ))
                if character := proposal.character:
                    draft.timeline.append(entry(
                        "activity", character.observed, context="Architectural style in the drawing",
                        details_label="What would a different architectural style change?",
                        details=[character.different_style, f"Level {character.z} · {', '.join(character.elements)}"],
                    ))
                if effect := proposal.influence:
                    locations = [f"{e.id} · Level {level.z}" for level in previous.plan.levels
                                 for e in level.elements if e.id in effect.elements]
                    draft.timeline.append(entry(
                        "activity", effect.observed, context="The decision in the drawing",
                        details_label="What would need redesign without this decision?",
                        details=[effect.without_decision, *locations],
                    ))
                draft.stage = DRESS
                return
            if draft.sketch_revision is not None:
                return _develop_selection(repo, draft, proposal)
            proposal = proposal.revised(previous.plan, previous.previous_plan)
        workspace = drawing_workspace.draw(repo, proposal, draft.site_constraints,
                                           previous.revision + 1 if previous else 1, decision=decision,
                                           allow_components=reference_policy.for_draft(draft).use_components)
        if isinstance(draft.direction, drawing_workspace.ArchitecturalBrief):
            direct_drawing.validate(repo, workspace.drawing, draft.direction.siting)
        if previous:
            workspace.previous_plan = previous.plan
        draft.workspace = workspace
        return
    if stage == DRESS:
        drawing = _furnished_drawing(repo, draft, proposal)
        if isinstance(draft.direction, drawing_workspace.ArchitecturalBrief):
            draft.drawing = drawing
            draft.stage = ARCHITECTURE
            return
        proposal = DrawSite(drawing=drawing, **proposal.model_dump(exclude={"floors"}))
    if stage in {DIRECTION, DRESS, PROGRAM, CRITIQUE} or isinstance(proposal, Replan):
        return _apply_legacy_design(repo, draft, proposal)
    if stage == REVISE:
        draft.stage = proposal.stage
        draft.revision_route = proposal.reason
        return

    if isinstance(proposal, RevisionRoute):
        if draft.baseline:
            finish_trial(draft, False, "Would reopen another stage: " + proposal.reason)
            return
        if STAGES.index(proposal.stage) >= STAGES.index(stage):
            raise SpatialError("design", "Revisit is for earlier stages. Submit the current stage to continue forward.")
        if draft.backtracks >= MAX_BACKTRACKS:
            raise SpatialError("construction_review", "Development repeatedly revisited earlier stages. " + proposal.reason)
        objective, evidence = proposal.reason, f"Requested from {stage}"
        if isinstance(proposal, RequiredRevisit):
            objective = proposal.requirement
            evidence = f"{proposal.source}: {proposal.blocked_because}"
            if any(record.stage == proposal.stage and record.objective == objective
                   and record.evidence == evidence for record in draft.revision_log):
                raise SpatialError("design", "That intervention was already attempted. Supply new evidence "
                                   "of an unmet requirement or address the issue locally.")
        draft.backtracks += 1
        draft.revision_log.append(RevisionRecord(stage=proposal.stage, objective=objective,
                                                 outcome="attempted", evidence=evidence))
        draft.comparing = False
        draft.revision_route = objective + " — " + evidence if isinstance(proposal, RequiredRevisit) else objective
        draft.stage = proposal.stage
        return

    contract = repo.design.resolve(draft.location_function, draft.difficulty, include_encounters=draft.include_encounters)
    current = draft.construction_plan
    if stage == REVIEW:
        site = construct(repo, draft)
        if site.design_summary["missing"]:
            raise SpatialError("design", "; ".join(site.design_summary["missing"]))
        apply_verdict(draft, site, proposal)
        return

    program = draft.functional_program
    if stage == ARCHITECTURE:
        if isinstance(proposal, direct_drawing.Registration):
            if proposal.nested and not reference_policy.for_draft(draft).use_components:
                raise SpatialError("design", "This request excludes furnished layouts. Use the drawn fixtures.")
            if draft.workspace and draft.workspace.stairs and not proposal.stairs:
                proposal = proposal.model_copy(update={"stairs": draft.workspace.stairs})
            survey = (spatial_observations.Survey.registration(repo, draft.workspace, draft.drawing)
                      if draft.workspace else None)
            proposal = direct_drawing.plan(repo, draft.drawing, proposal, survey=survey)
        original_layout = proposal
        if ((proposal.location_function is not None and proposal.location_function != draft.location_function)
                or (proposal.difficulty is not None and proposal.difficulty != draft.difficulty)):
            raise SpatialError("design", "Keep the requested location function and difficulty.")
        if isinstance(proposal, FirstLayout) and program.study.strategies:
            proposal = proposal.model_copy(deep=True)
            program = organize(program, proposal)
        submitted = proposal.model_dump(
            mode="json", by_alias=True, exclude_unset=True,
            exclude={"stocking", "assign", "install", "reshape", "program", "shifts", "finishes", "redraw", "compact_spaces"},
        )
        if isinstance(proposal, FirstLayout):
            if proposal.redraw or proposal.compact_spaces:
                program = program.model_copy(deep=True)
                names = {drawing.space for drawing in proposal.redraw}
                if len(names) != len(proposal.redraw):
                    raise SpatialError("design", "Supply only one redraw per space.")
                study = program.study
                # A complete redraw replaces the stations and their inherited offsets.
                retired = {g.name for g in study.groups() if g.space in names}
                if retired.intersection(proposal.shifts):
                    proposal = proposal.model_copy(update={
                        "shifts": {k: v for k, v in proposal.shifts.items() if k not in retired},
                    })
                programmed = {s.name for s in program.spaces}
                compact = set(proposal.compact_spaces)
                if compact - {d.space for d in study.drawings} or compact & names:
                    invalid = (compact - {d.space for d in study.drawings}) | (compact & names)
                    raise SpatialError("design", f"Remove {sorted(invalid)} from compact_spaces. "
                                       "Compact only existing drawings that are not being redrawn.")
                study.drawings = [d.compact() if d.space in compact else d
                                  for d in study.drawings if d.space not in names]
                study.drawings.extend(d for d in proposal.redraw if d.space in programmed)
                study.patterns = [g for g in study.patterns if g.space not in names]
                trial_fit(repo, program)
            submitted["arrangements"] = fit_layout(program, proposal)
        if current:
            submitted["stocking"] = current.stocking
            for field in ("gutters", "parking", "arrangements", "equipment", "nested", "population"):
                if field not in proposal.model_fields_set:
                    submitted[field] = getattr(current, field)
            if draft.revision and submitted.get("siting"):
                intent = SiteIntent.model_validate(submitted["siting"])
                if intent != current.siting:
                    siting.orient(intent, draft.site_constraints)
                submitted["siting"] = intent
            else:
                submitted["siting"] = current.siting
        elif draft.direction:
            submitted["siting"] = draft.direction.siting
        plan = Plan.model_validate({
            **submitted, "location_function": draft.location_function, "difficulty": draft.difficulty,
            "include_encounters": draft.include_encounters,
        })
        if isinstance(proposal, FirstLayout) and proposal.finishes:
            finish_layout(plan, proposal.finishes)
        # A loop can return through a space. Named routes record the domain, not a walk sequence.
        for route in plan.routes:
            if isinstance(route, NamedRoute):
                route.spaces = list(dict.fromkeys(route.spaces))
        spaces = [space for _, level in plan.levels() for space in level.spaces]
        check_activities(contract, {act for space in spaces for act in space.activities},
                         {act for space in spaces for act in space.supports})
        if updated := getattr(proposal, "program", None):
            check_activities(contract, {act for space in updated.spaces for act in space.activities},
                             {act for space in updated.spaces for act in space.supports})
            names = {space.name for space in updated.spaces}
            if len(names) != len(updated.spaces):
                raise SpatialError("design", "Give each functional program space a distinct name.")
            if unmatched := names - {space.name for space in spaces}:
                raise SpatialError("design", "Updated functional intent must refer to constructed spaces: "
                                   + ", ".join(sorted(unmatched)) + ".")
            if program and "provisions" not in updated.model_fields_set:
                updated.provisions = program.provisions
            if program and "intentions" not in updated.model_fields_set:
                updated.intentions = program.intentions
            settings.amend([], updated.intentions, [], names)
            building_details.validate(repo, updated)
            program = updated
        if not plan.access and not contract["function"]["definition"].get("placement_requirements", {}).get("perimeter"):
            raise SpatialError("access", "Declare at least one property entrance and its approach.")
    elif stage == FURNISH and isinstance(proposal, SpatialChoice):
        plan = current
        if proposal.adopt:
            lookups = draft.decision.lookups if draft.decision else []
            selected = [r["arguments"] for r in lookups if r["tool"] == "compare_layout"
                        and "error" not in r["result"] and r["arguments"].get("name") == proposal.adopt]
            if len(selected) != 1:
                raise SpatialError("design", "Choose one uniquely named successful trial or null for the original.")
            plan = alternative_plan(repo, draft, Alternative.model_validate(selected[0]))
        draft.composition = proposal
        draft.comparing = False
    elif stage == FURNISH and isinstance(proposal, ComposeArea):
        plan = compose_area(repo, draft, proposal)
        if program and (proposal.new_or_changed or proposal.drop_intentions):
            intentions = settings.amend(program.intentions, proposal.new_or_changed,
                                        proposal.drop_intentions, draft.pending_areas[0])
            program = program.model_copy(update={"intentions": intentions})
    elif stage == FURNISH:
        arrangements = proposal.arrangements
        if draft.pending_areas:
            focus = draft.pending_areas[0]
            if any(spec.space not in focus for spec in arrangements):
                raise SpatialError("design", f"Submit only arrangements in {focus}. Other spaces are retained.")
            arrangements = [spec for spec in current.arrangements if spec.space not in focus] + arrangements
            if len(arrangements) > OMT_SIZE**2:
                raise SpatialError("design", "Too many arrangements. Combine repeated instances with anchors.")
        updates = {"arrangements": arrangements}
        if (population := getattr(proposal, "population", None)) is not None:
            updates["population"] = population
        plan = current.model_copy(update=updates)
    elif stage == SCENE:
        plan = develop_scene(current, proposal)
    else:
        plan = current.model_copy(update={"population": proposal})

    baseline = (Construction(repo, current, restoring=True), draft.construction_scope) if draft.construction_scope else None
    if plan.stocking.rooms != [] or plan.stocking.automatic or plan.stocking.empty:
        scope = baseline
        if draft.baseline and (local := draft.baseline.local_scope()):
            scope = (Construction(repo, draft.baseline.plan, restoring=True), local)
        stocked, report = stocking.stock_plan(repo, plan, revision=scope, refresh=True)
        draft.stock_report = {key: report[key] for key in ("conflicts", "reward_option")}
        plan = stocked.plan
    site = Construction(repo, plan, revision=baseline, final=stage in {POPULATE, SCENE})
    if stage == ARCHITECTURE:
        structures.check_intent(site, current)
    check_site(site, draft.site_constraints)
    if stage == ARCHITECTURE and draft.studio and current is None:
        studio = draft.studio
        if studio.layouts:
            other = studio.layouts[studio.chosen or 0]
            _, prior = build_study(repo, draft, other)
            if (site.boundaries == prior.boundaries and site.thresholds == prior.thresholds
                    and site.space_at == prior.space_at
                    and (not studio.reviews or site.sketch.cells == prior.sketch.cells)):
                raise SpatialError("geometry", "The previous spatial organization is unchanged. "
                                   "Change the footprint, room relationships or thresholds.")
        studio.layouts.append(original_layout)
        draft.pending_areas = []
        if len(studio.layouts) >= 2 or studio.reviews:
            draft.stage = CRITIQUE
        return
    if stage == ARCHITECTURE and (draft.drawing or program and program.study) and not draft.baseline and not draft.pending_areas:
        draft.pending_areas = unfinished_areas(site, program)
    elif stage == ARCHITECTURE and current and draft.pending_areas:
        # After a geometry backtrack, regroup renamed/new spaces and recheck earlier fits.
        remaining = {space.name for space in spaces}
        draft.pending_areas = [[name for name in area if name in remaining] for area in draft.pending_areas]
        draft.pending_areas = [area for area in draft.pending_areas if area]
        covered = {name for area in draft.pending_areas for name in area}
        additional = sorted(name for name in remaining - covered if physical_deficits(site, [name]))
        if additional:
            draft.pending_areas.append(additional)
    if stage == FURNISH and len(draft.pending_areas) > 1:
        if missing := physical_deficits(site, draft.pending_areas[0]):
            raise SpatialError("physical_requirements", "; ".join(missing))
        draft.functional_program = program
        draft.pending_areas.pop(0)
        draft.construction_plan = plan
        draft.revision_route = None
        return site
    deficits = physical_deficits(site)
    if stage == FURNISH and deficits:
        raise SpatialError("physical_requirements", "; ".join(deficits))
    if stage == FURNISH:
        draft.comparing = bool(not draft.drawing and not draft.studio and draft.pending_areas and plan.siting and not draft.revision and not draft.composition
                               and isinstance(proposal, ComposeArea) and proposal.compare)
        draft.pending_areas = []
    if draft.baseline:
        if local := draft.baseline.local_scope():
            site.check_revision(Construction(repo, draft.baseline.plan, restoring=True), local)
        if plan == draft.baseline.plan:
            finish_trial(draft, False, "No change to the validated plan.")
            return site
        draft.functional_program = program
        draft.construction_plan = plan
        draft.stage = "compile"
        return site
    # Native validation and review require complete downstream contracts.
    review_stages = {finding.stage for finding in draft.review_findings if finding.severity != "limitation"}
    needs_initial_population = (stage == FURNISH and not draft.revision and getattr(proposal, "population", None) is None
                                and (isinstance(proposal, ComposeArea) or current.population == ConstructionPopulation()))
    if draft.comparing or draft.pending_areas or deficits or stage == ARCHITECTURE and FURNISH in review_stages:
        draft.stage = FURNISH
    elif (site.design_summary["missing"] or needs_initial_population or stage == ARCHITECTURE and current is None
          or stage in {ARCHITECTURE, FURNISH} and POPULATE in review_stages):
        draft.stage = POPULATE
    elif stage != SCENE and SCENE in review_stages:
        draft.stage = SCENE
    else:
        draft.stage = "compile"
    draft.functional_program = program
    draft.construction_plan = plan
    draft.revision_route = None
    return suggest_stock(repo, draft, site)


def spaces(plan):
    return [
        MapSpace(name=space.name, purpose=", ".join(space.activities), activities=space.activities,
                 supports=space.supports, z=z, bounds=outline_bounds(space.outline()),
                 workgroups=sum(arrangement.space == space.name for arrangement in plan.arrangements))
        for z, level in plan.levels() for space in level.spaces
    ]


def outline_bounds(outline):
    xs, ys = zip(*outline)
    return min(xs), min(ys), max(xs) - 1, max(ys) - 1


def floor_preview(site, draft, z):
    floor = next((floor for floor in site.architecture.floors if floor.z == z), None)
    if floor is None:
        raise ValueError("This construction has no preview for the selected floor.")
    equipment = {(x, y): spec.preview() for spec in site.plan.equipment
                 for x, y, level in site.installations[spec.model_dump_json()] if level == z}
    markers = defaultdict(list)
    for (x, y, level), kind, data in (*site.population_objects, *site.furnishings.native_objects(), *site.nested_objects()):
        if level == z:
            markers[x, y].append({"kind": kind, "data": data})
    docs, segments = [], []
    for tx, ty in sorted(floor.occupied_tiles(), key=lambda tile: tile[::-1]):
        ox, oy = tx * OMT_SIZE, ty * OMT_SIZE
        key = f"draft:{draft.id}:{z}:{tx}:{ty}"
        cells = [
            [{**site.sketch.cells[x, y, z].model_dump(), **equipment.get((x, y), {}), "symbol": "", "warnings": [],
              "locked": "Revise this tile through the construction plan.", "placements": markers[x, y]}
             for x in range(ox, ox + OMT_SIZE)]
            for y in range(oy, oy + OMT_SIZE)
        ]
        docs.append({
            "key": key, "id": draft.content_id, "ids": [draft.content_id], "kind": "draft",
            "placements": [], "file": "", "index": len(docs), "revision": str(draft.version),
            "width": OMT_SIZE, "height": OMT_SIZE, "cells": cells, "warnings": [], "metadata": {},
        })
        segments.append({"key": key, "x": ox, "y": oy, "label": draft.content_id})
    approaches = site.sketch.reserved | site.access_points
    return {
        "segments": segments, "docs": docs, "warnings": [],
        "room_plan": {
            "rooms": [{"name": space.name, "cells": sorted(p[:2] for p in points(space.outline(), z))}
                      for level_z, level in site.plan.levels() if level_z == z for space in level.spaces],
            "approaches": sorted((x, y) for x, y, level in approaches if level == z),
            "preview": [],
        },
    }
