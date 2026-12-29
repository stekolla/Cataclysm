"""Editable architectural drawings. Expand the designer's operations into ordinary terrain strokes."""

import secrets
from collections import defaultdict
from dataclasses import dataclass
from typing import Annotated, Literal, TypeVar

from pydantic import AfterValidator, AliasChoices, Field, StrictInt, ValidationError, model_validator
from pydantic.json_schema import SkipJsonSchema

from . import direct_drawing, engine_preview
from .construction import Stair, barrier, doors
from .design import (
    MAX_FLOOR_TILES, OMT_SIZE, Description, Model, Name, Position, Sketch, SpatialError, nearby, polygon,
    reachable_points,
)
from .design_evidence import tile_grid
from .generation_content import DIRECTIONS
from .siting import SiteIntent

Rect = tuple[StrictInt, StrictInt, StrictInt, StrictInt]
PREMISE_COUNT = 5


class ArchitecturalGrammar(Model):
    principles: Description = Field(description="What makes this architecture recognizable across different sites?")
    freedoms: Description = Field(description="Which consequential design choices does this style leave open, and why?")


class Motivation(Model):
    title: Name
    premise: Description = Field(description="A plausible circumstance that matters to the design of this place.")


class Premise(Motivation):
    design_question: Description = Field(description="Which open question in this grammar does the circumstance raise?")


class SiteDesign(Model):
    identity: Description = Field(description="How will this property embody the principles of the style?")
    form: Description = Field(description="What form and siting suit this particular property?")
    organization: Description = Field(description="How do the spatial relationships resolve the design question?")


class ArchitecturalBrief(Model):
    history_and_identity: Description = Field(description="Who used the place and what shaped how it was built?")
    siting: SiteIntent
    # Earlier drafts called the site-specific solution 'grammar'.
    design: SiteDesign = Field(validation_alias=AliasChoices("design", "grammar"))

    def intent(self):
        return self.model_dump(exclude={"siting"})


def distinct(ideas):
    for field in ("title", "premise"):
        values = {" ".join(getattr(idea, field).casefold().split()) for idea in ideas}
        if "" in values or len(values) != PREMISE_COUNT:
            raise ValueError("Give each architectural premise a distinct title and motivation.")
    return ideas


Idea = TypeVar("Idea", bound=Motivation)
Ideas = Annotated[list[Idea], Field(min_length=PREMISE_COUNT, max_length=PREMISE_COUNT), AfterValidator(distinct)]


class Selection(Model):
    # Saved choices can predate design questions and the separate brief.
    ideas: Ideas[Premise | Motivation]
    grammar: SiteDesign | None = None
    index: StrictInt = Field(ge=0, lt=PREMISE_COUNT)

    @property
    def chosen(self):
        return self.ideas[self.index]


class Premises(Model):
    ideas: Ideas[Premise]

    def select(self):
        return Selection(ideas=self.ideas, index=secrets.randbelow(len(self.ideas)))


class DrawingEvidence(Model):
    z: StrictInt = Field(default=0, ge=-4, le=4)
    elements: list[Name] = Field(min_length=1, max_length=12, description="Cite the drawing element IDs on this floor.")
    observed: Description = Field(description="What do these elements visibly accomplish in the rendered plan?")


class StyleEffect(DrawingEvidence):
    different_style: Description = Field(description="Keeping the premise, what would a different style change here?")


class PremiseEffect(DrawingEvidence):
    different_premise: Description = Field(description="Keeping the style, what would another premise change here?")


class Influence(DrawingEvidence):
    """Evidence stored on drawings accepted before the two comparisons."""

    without_premise: Description


class Element(Model):
    id: Name
    relative_to: Name | None = Field(default=None, description="Earlier element on this floor or within this group.")
    corner: Literal["nw", "ne", "sw", "se"] = "nw"


class Polygon(Element):
    op: Literal["polygon"]
    vertices: list[Position] = Field(min_length=4, max_length=24, description=(
        "Wall tile coordinates at successive turns of one orthogonal perimeter. The last edge closes automatically."
    ))
    wall: Name
    floor: Name


class Block(Element):
    op: Literal["block"]
    rect: Rect
    wall: Name
    floor: Name


class Stroke(Element):
    op: Literal["paint", "opening"]
    asset: Name
    cells: list[Position | Rect] = Field(min_length=1, max_length=128)


class Steps(Element):
    op: Literal["stairs"]
    at: Position
    up: Name
    down: Name


Primitive = Polygon | Block | Stroke | Steps


class Group(Model):
    id: Name
    elements: list[Primitive] = Field(min_length=1, max_length=96)


class Transform(Element):
    op: Literal["transform"]
    group: Name
    at: Position
    mirror: Literal["none", "x", "y", "both"] = "none"
    count: StrictInt = Field(default=1, ge=1, le=36)
    step: Position = (0, 0)


Operation = Primitive | Transform


class Level(Model):
    z: StrictInt = Field(default=0, ge=-4, le=4)
    tiles: list[Position] = Field(default=[(0, 0)], min_length=1, max_length=MAX_FLOOR_TILES**2)
    base: Name
    elements: list[Operation] = Field(max_length=576)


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


class Edit(Model):
    z: StrictInt = 0
    id: Name
    value: Operation | None = Field(default=None, description="Replace by ID, append a new ID or omit to delete.")
    after: Name | None = Field(default=None, description="Insert a new element after this ID instead of at the end.")


class Review(Model):
    decision: Literal["accept", "revise"]
    assessment: Description
    character: StyleEffect | None = Field(default=None, description="How the geometry expresses the style.")
    influence: PremiseEffect | None = Field(default=None, description="What the premise changed within that style.")
    edits: list[Edit] = Field(default_factory=list, max_length=96)
    groups: list[Group] | None = Field(default=None, description="Optional replacement list of reusable groups.")
    wall_exceptions: WallExceptions | None = Field(default=None, description="Replace all exceptions on revision.")

    @model_validator(mode="after")
    def separate_acceptance(self):
        changes = bool(self.edits) or self.groups is not None or self.wall_exceptions is not None
        if (self.decision == "revise") != changes:
            raise ValueError("Revise with edits or accept the exact drawing you inspected.")
        return self

    def revised(self, plan):
        result = plan.model_copy(deep=True)
        if self.groups is not None:
            result.groups = self.groups
        if self.wall_exceptions is not None:
            result.wall_exceptions = self.wall_exceptions
        levels = {level.z: level for level in result.levels}
        for edit in self.edits:
            if edit.z not in levels or edit.value and edit.value.id != edit.id:
                raise SpatialError("geometry", f"Check the elevation and ID of {edit.id} on z={edit.z}.")
            elements = levels[edit.z].elements
            by_id = {element.id: i for i, element in enumerate(elements)}
            if edit.id in by_id and edit.after is None:
                index = by_id[edit.id]
                elements[index:index + 1] = [edit.value] if edit.value else []
            elif edit.value and edit.id not in by_id and (edit.after is None or edit.after in by_id):
                elements.insert(by_id[edit.after] + 1 if edit.after else len(elements), edit.value)
            else:
                raise SpatialError("geometry", f"Check the edit target or insertion point for {edit.id}.")
            if len(elements) > 576:
                raise SpatialError("geometry", f"Combine elements on z={edit.z}.")
        return result


@dataclass
class _Mark:
    asset: str
    cells: list
    down: str | None = None
    opening: bool = False


def _bounds(marks):
    rects = [cell if len(cell) == 4 else cell * 2 for mark in marks for cell in mark.cells]
    return (min(r[0] for r in rects), min(r[1] for r in rects), max(r[2] for r in rects), max(r[3] for r in rects))


def _translate(cell, x, y, flip_x=None, flip_y=None):
    a, b, r, d = cell if len(cell) == 4 else cell * 2
    if a > r or b > d:
        raise SpatialError("geometry", f"Use northwest to southeast inclusive bounds for {cell}.")
    if flip_x is not None:
        a, r = flip_x - r, flip_x - a
    if flip_y is not None:
        b, d = flip_y - d, flip_y - b
    return (a + x, b + y) if len(cell) == 2 else (a + x, b + y, r + x, d + y)


def _polygon_marks(element, x, y):
    """Walk inclusive wall tiles, keeping only the strictly enclosed cells of the filled polygon."""
    vertices = element.vertices
    if vertices[0] == vertices[-1]:
        vertices = vertices[:-1]
    interior = polygon(vertices)
    walls = []
    for (u, v), (r, b) in zip(vertices, vertices[1:] + vertices[:1]):
        left, top, right, bottom = min(u, r), min(v, b), max(u, r), max(v, b)
        walls.append((left + x, top + y, right + x, bottom + y))
        interior.difference_update((i, j) for i in range(left, right + 1) for j in range(top, bottom + 1))
    if not interior:
        raise SpatialError("geometry", f"{element.id} needs at least one interior cell.")
    floor = [(a + x, b + y, r - 1 + x, d - 1 + y) for a, b, r, d in direct_drawing.rectangles(interior)]
    return _Mark(element.wall, walls), _Mark(element.floor, floor)


def _expand(elements, groups):
    bounds, marks = {}, []
    for element in elements:
        if element.id in bounds:
            raise SpatialError("geometry", f"Duplicate element ID {element.id}.")
        x = y = 0
        if element.relative_to:
            if element.relative_to not in bounds:
                raise SpatialError("geometry", f"Define {element.relative_to} before {element.id}.")
            a, b, r, d = bounds[element.relative_to]
            x, y = (a if "w" in element.corner else r), (b if "n" in element.corner else d)
        start = len(marks)
        if isinstance(element, Polygon):
            marks.extend(_polygon_marks(element, x, y))
        elif isinstance(element, Block):
            a, b, r, d = _translate(element.rect, x, y)
            if r - a < 2 or d - b < 2:
                raise SpatialError("geometry", f"{element.id} needs at least one interior cell.")
            marks.extend((_Mark(element.wall, [(a, b, r, d)]), _Mark(element.floor, [(a + 1, b + 1, r - 1, d - 1)])))
        elif isinstance(element, Steps):
            marks.append(_Mark(element.up, [_translate(element.at, x, y)], down=element.down))
        elif isinstance(element, Stroke):
            marks.append(_Mark(element.asset, [_translate(cell, x, y) for cell in element.cells],
                               opening=element.op == "opening"))
        else:
            if element.group not in groups:
                raise SpatialError("geometry", f"Unknown drawing group {element.group}.")
            source = groups[element.group]
            a, b, r, d = _bounds(source)
            fx = a + r if element.mirror in {"x", "both"} else None
            fy = b + d if element.mirror in {"y", "both"} else None
            if len(marks) + len(source) * element.count > 576:
                raise SpatialError("geometry", f"Reduce the number of strokes in {element.id}.")
            for i in range(element.count):
                left = x + element.at[0] + i * element.step[0]
                top = y + element.at[1] + i * element.step[1]
                for mark in source:
                    cells = [_translate(c, left, top, fx, fy) for c in mark.cells]
                    marks.append(_Mark(mark.asset, cells, mark.down, mark.opening))
        bounds[element.id] = _bounds(marks[start:])
        if len(marks) > 576:
            raise SpatialError("geometry", f"Combine strokes near {element.id}.")
    return marks


class Additions(Model):
    z: StrictInt = Field(ge=-4, le=4)
    paint: list[direct_drawing.Paint] = Field(max_length=576)


class Workspace(Model):
    plan: Plan
    drawing: direct_drawing.Drawing
    stairs: list[Stair] = Field(max_length=12)
    revision: int
    assessment: Description | None = None
    character: StyleEffect | DrawingEvidence | None = None
    influence: PremiseEffect | Influence | None = None

    def accept(self, repo, review, *, require_character, require_influence):
        feedback, _, _ = inspect(repo, self)
        if feedback["errors"]:
            raise SpatialError("geometry", " ".join(feedback["errors"]))
        if require_character and not review.character:
            raise SpatialError("design", "Cite the grammar in the plan. What would a different style change here?")
        if require_influence and not review.influence:
            raise SpatialError("design", "Cite the premise in the plan. What would another premise change here?")
        for effect in (review.character, review.influence):
            if not effect:
                continue
            ids = {e.id for level in self.plan.levels if level.z == effect.z for e in level.elements}
            if missing := set(effect.elements) - ids:
                raise SpatialError("design", f"Unknown drawing elements on z={effect.z}: {sorted(missing)}.")
        self.assessment = review.assessment
        self.character = review.character
        self.influence = review.influence

    def furnish(self, repo, additions):
        overlays = {part.z: part.paint for part in additions}
        if len(overlays) != len(additions) or overlays.keys() != {sheet.z for sheet in self.drawing.floors}:
            raise SpatialError("geometry", "Supply additions for each accepted floor exactly once.")
        result = self.drawing.model_copy(deep=True)
        for sheet in result.floors:
            extra = overlays[sheet.z]
            if len(sheet.paint) + len(extra) > 576:
                raise SpatialError("geometry", f"Combine strokes on floor {sheet.z}.")
            terrain, _ = direct_drawing.layers(repo, sheet)
            surfaces, fixtures = direct_drawing.layers(repo, sheet.model_copy(update={"paint": extra}))
            for point in surfaces.keys() | fixtures.keys():
                asset = terrain.get(point, sheet.base)
                if asset == "t_open_air" or repo.structural_families[asset] not in {"floor", "outside", "roof"}:
                    raise SpatialError("geometry", f"Keep {asset} clear at {(*point, sheet.z)}.")
                if point in surfaces and repo.structural_families[surfaces[point]] not in {"services", "security"}:
                    raise SpatialError("geometry", f"Preserve accepted terrain at {(*point, sheet.z)}.")
            sheet.paint.extend(extra)
        return result


def draw(repo, plan, constraints=None, revision=1):
    """Resolve named offsets, place instances, then connect stories after all floor strokes."""
    levels = {level.z: level for level in plan.levels}
    if 0 not in levels or len(levels) != len(plan.levels):
        raise SpatialError("geometry", "Include z=0 and give each floor a unique elevation.")
    if constraints and constraints.max_ground_tiles and len(levels[0].tiles) > constraints.max_ground_tiles:
        raise SpatialError("site", f"Limit ground to {constraints.max_ground_tiles} owned OMTs.")
    groups = {group.id: _expand(group.elements, {}) for group in plan.groups}
    if len(groups) != len(plan.groups):
        raise SpatialError("geometry", "Give every group a unique ID.")
    sketch = Sketch(repo)
    sheets, stairs, occupied = {}, [], set()
    openings = defaultdict(set)
    for z, level in levels.items():
        if len(set(level.tiles)) != len(level.tiles) or any(
            not 0 <= v < MAX_FLOOR_TILES for tile in level.tiles for v in tile
        ):
            raise SpatialError("geometry", f"Invalid or repeated tile on z={z}.")
        sketch.asset("terrain", level.base)
        strokes = []
        for mark in _expand(level.elements, groups):
            tile = sketch.asset("terrain", mark.asset)
            if mark.down:
                x, y = mark.cells[0]
                if z + 1 not in levels or (x, y, z) in occupied or (x, y, z + 1) in occupied:
                    raise SpatialError("vertical", f"Check both stair endpoints at {(x, y, z)}.")
                down = sketch.asset("terrain", mark.down)
                if "GOES_UP" not in tile["flags"] or "GOES_DOWN" not in down["flags"]:
                    raise SpatialError("vertical", f"Use paired up and down stairs at {(x, y, z)}.")
                stairs.append(Stair(lower=(x, y, z), upper=(x, y, z + 1), up=mark.asset, down=mark.down))
                occupied.update((stairs[-1].lower, stairs[-1].upper))
            else:
                if repo.structural_families[mark.asset] == "vertical":
                    raise SpatialError("vertical", f"Use a stairs element to pair {mark.asset} with another floor.")
                if mark.opening:
                    if any(len(c) == 4 and c[0] != c[2] and c[1] != c[3] for c in mark.cells):
                        raise SpatialError("opening", f"Use points or straight wall spans for {mark.asset}.")
                    openings[z].add(len(strokes))
                strokes.append(direct_drawing.Paint(asset=mark.asset, cells=mark.cells))
        sheets[z] = direct_drawing.Sheet(z=z, base=level.base, tiles=level.tiles, paint=strokes)
    if len(stairs) > 12:
        raise SpatialError("vertical", "Use at most twelve stair pairs.")
    for sheet in sheets.values():
        terrain, _ = direct_drawing.layers(repo, sheet, opening_indices=openings[sheet.z])
        for stair in stairs:
            for (x, y, z), asset in ((stair.lower, stair.up), (stair.upper, stair.down)):
                if z != sheet.z:
                    continue
                ground = terrain.get((x, y), sheet.base)
                if ((x // OMT_SIZE, y // OMT_SIZE) not in sheet.tiles or ground == "t_open_air"
                        or barrier(repo.tile_catalog[ground]) or len(sheet.paint) >= 576):
                    raise SpatialError("vertical", f"Provide clear floor for stairs at {(x, y, z)}.")
                sheet.paint.append(direct_drawing.Paint(asset=asset, cells=[(x, y)]))
    drawing = direct_drawing.Drawing(title=plan.title, floors=list(sheets.values()))
    return Workspace(plan=plan, drawing=drawing, stairs=stairs, revision=revision)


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


def inspect(repo, workspace):
    """Build renderer input, coordinate grids and structural feedback from the same saved drawing."""
    samples, bounds, grids, errors = [], {}, [], []
    vertical = defaultdict(list)
    walkable, perimeter, thick_walls = set(), set(), set()
    for stair in workspace.stairs:
        vertical[stair.lower].append(stair.upper)
        vertical[stair.upper].append(stair.lower)
    for sheet in workspace.drawing.floors:
        z = sheet.z
        terrain, _ = direct_drawing.layers(repo, sheet)
        walls = set()
        try:
            direct_drawing.lower(repo, sheet, direct_drawing.Labels(z=z, spaces=[]), [])
        except (SpatialError, ValidationError) as error:
            errors.append(f"z={z} {str(error)[:500]}")
        xs, ys = zip(*sheet.tiles)
        bounds[z] = (min(xs) * OMT_SIZE, min(ys) * OMT_SIZE,
                     (max(xs) + 1) * OMT_SIZE - 1, (max(ys) + 1) * OMT_SIZE - 1)
        for a, b in sheet.tiles:
            rows = []
            for y in range(b * OMT_SIZE, (b + 1) * OMT_SIZE):
                row = []
                for x in range(a * OMT_SIZE, (a + 1) * OMT_SIZE):
                    asset = terrain.get((x, y), sheet.base)
                    row.append({"terrain": asset, "furniture": None})
                    tile = repo.tile_catalog[asset]
                    family = repo.structural_families[asset]
                    # Natural bedrock fills underground levels. Openings interrupt a solid run.
                    if family == "walls" and asset != "t_rock" and barrier(tile):
                        walls.add((x, y))
                    if ("NO_FLOOR" not in tile["flags"] and asset != "t_open_air"
                            and family != "windows" and (not barrier(tile) or doors(tile))):
                        walkable.add((x, y, z))
                rows.append(row)
            samples.append({"omt": (a, b, z), "id": f"{a}_{b}_{z}", "cells": rows})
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
    return feedback, engine_preview.draft_floors(samples), bounds
