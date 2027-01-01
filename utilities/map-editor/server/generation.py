"""Durable, bounded autonomous location generation jobs."""

import asyncio
import json
import logging
import os
import re
import threading
import time
from collections import Counter
from io import BytesIO
from zipfile import ZIP_DEFLATED, ZipFile
from contextlib import AsyncExitStack
from typing import Literal, NamedTuple
from uuid import uuid4

from pydantic import AliasChoices, Field, StrictBool, ValidationError, field_validator, model_validator

from . import design_evidence, development, drawing_workspace, engine_preview, generated_rooms, planner, shells, stocking
from .ai import designer
from .cli import render_floor_images
from .construction import Construction, ConstructionScope, Plan
from .design import (
    Architecture, Composition, Concept, Damage, Entity, Finding, Furnishing, Model, Name, Population,
    Position3, Review, Scope, Sketch, SpatialError, XYZ, footprint, nested_effect, points, resolve_regions,
)
from .design_session import Entry, MapPlacement, MapRoomOption, MapSpace, Views, checkpoint_scene, entry
from .generation_content import (
    ContentID, Source, Target, compile_draft, draft_floor, fingerprint, output_fingerprint, read_source, source_maps,
    survey_floor, target_from_map, static_registration, validate_draft,
)
from .locations import site_roles
from .reference_policy import ReferencePolicy, enforce as enforce_reference_policy, for_draft
from .repository import ConflictError, _stage, mapgen_reuse

LOG = logging.getLogger(__name__)
STAGES = ("intent", "concept", "architecture", "furnishing", "storytelling", "gameplay", "review", "compile")


class MapFocus(Model):
    z: int
    bounds: tuple[int, int, int, int] | None = None

    def includes(self, point):
        x, y, z = point
        return z == self.z and (
            self.bounds is None or self.bounds[0] <= x <= self.bounds[2] and self.bounds[1] <= y <= self.bounds[3]
        )


class ContextHint(MapFocus):
    id: Name


class MapSelection(Model):
    key: str
    bounds: tuple[int, int, int, int]


class Intent(Model):
    content_id: ContentID | None
    target: Target | None
    references: list[Name] = Field(max_length=3)
    rationale: str = Field(min_length=1, max_length=500)
    clarification: str | None = Field(max_length=500)


MODELS = dict(zip(STAGES, (Intent, Concept, Architecture, Furnishing, Population, Population, Review)))
SEMANTIC_MODELS = {
    "program": planner.Program, "redevelop": planner.Redevelopment,
    "semantic_review": Review, "local_edit": planner.LocalEdit,
}


LARGE_SITE_TOKENS = 700_000


class Limits(Model):
    calls: int = Field(default=36, ge=7, le=100)
    tokens: int = Field(default=120_000, ge=8000, le=LARGE_SITE_TOKENS)
    seconds: int = Field(default=600, ge=60, le=1800)


class ConstructionLimits(Limits):
    calls: int = Field(default=72, ge=7, le=100)
    tokens: int = Field(default=400_000, ge=8000, le=LARGE_SITE_TOKENS)
    seconds: int = Field(default=900, ge=60, le=1800)

    @classmethod
    def for_site(cls, ground_tiles, overrides):
        defaults = {"tokens": LARGE_SITE_TOKENS, "seconds": 1200} if (ground_tiles or 0) >= 4 else {}
        return cls(**(defaults | overrides))


class Start(Model):
    include_encounters: StrictBool = False
    brief: str = Field(default="", max_length=5000)
    location_function: Name | None = None
    difficulty: Name | None = None
    site_constraints: development.SiteConstraints | None = None
    mode: Literal["develop", "redevelop"] | None = None
    content_id: ContentID | None = None
    references: list[Name] = Field(default_factory=list, max_length=3)
    reference_policy: ReferencePolicy = Field(default_factory=ReferencePolicy)
    target: Target | None = None
    context_hint: ContextHint | None = None
    map_selection: MapSelection | None = None
    limits: Limits = Field(default_factory=Limits)
    provider_consent: Literal[True]


class ManualCell(Model):
    at: XYZ
    terrain: Name | None = None
    furniture: Name | None = None


class UsageTotals(NamedTuple):
    calls: int = 0
    input: int = 0
    output: int = 0
    seconds: float = 0
    reserved: int = 0
    # Older draft checkpoints have only the first five counters.
    cached: int = 0
    written: int = 0

    def since(self, origin):
        return UsageTotals(*(total - start for total, start in zip(self, origin, strict=True)))


class Turn(Model):
    message: str
    stage: str
    status: Literal["paused", "failed", "ready"]
    budget_origin: UsageTotals
    focus: MapFocus | None = None
    checkpoint: str | None = None


class Reply(Model):
    answer: str | None = Field(max_length=1800)
    change: str | None = Field(max_length=4000)


class WorkReport(Model):
    stage: str
    action: str
    elapsed: int
    steps: list[str]
    stopping: bool = False


class StageUsage(Model):
    calls: int = 0
    input_tokens: int = 0
    output_tokens: int = 0
    cached_input_tokens: int = 0
    cache_write_tokens: int = 0
    peak_input_tokens: int = 0
    estimated_input_by_component: dict[str, int] = Field(default_factory=dict)
    model_seconds: float = 0
    lookups: int = 0
    rejections: int = 0
    recent_failures: list[str] = Field(default_factory=list)


class Draft(Start):
    # Generation.start writes the choice explicitly. Missing on disk means a legacy draft.
    include_encounters: StrictBool = True
    id: str
    schema_version: Literal[1] = 1
    version: int = 0
    status: Literal["paused", "running", "failed", "ready", "saved"] = "paused"
    stage: str = "concept"
    sources: list[Source] = Field(default_factory=list)
    semantic: bool = False
    construction_workflow: bool = False
    # Only these defaults may change when the first accepted sketch establishes the actual lot.
    estimated_limits: set[Literal["tokens", "seconds"]] = Field(default_factory=set)
    construction_plan: Plan | None = None
    stock_report: dict | None = None
    construction_revision: int = 0
    native_capture_revision: int | None = None
    comparing: bool = False
    composition: development.SpatialChoice | None = None
    pending_areas: list[list[Name]] = Field(default_factory=list)
    property_program: drawing_workspace.PropertyProgram | None = None
    style_study: drawing_workspace.StyleStudy | None = None
    grammar: drawing_workspace.ArchitecturalGrammar | None = None
    exploration: drawing_workspace.Exploration | None = None
    direction: drawing_workspace.ArchitecturalBrief | development.Direction | development.SiteBrief | None = None
    drawing: development.direct_drawing.Drawing | None = None
    architectural_choice: drawing_workspace.DecisionSelection | drawing_workspace.LegacySelection | None = Field(
        default=None, validation_alias=AliasChoices("architectural_choice", "premises"),
    )
    reconsidered: drawing_workspace.ArchitecturalDecision | None = None
    sketch_revision: int | None = None
    workspace: drawing_workspace.Workspace | None = None
    alternate_sketch: development.Composition | None = None
    sketch_choice: development.SketchChoice | None = None
    studio: development.Studio | None = None
    study_sources: list[str] = Field(default_factory=list, max_length=6)
    functional_program: development.Program | None = None
    discovered_assets: dict[str, set[str]] = Field(default_factory=dict)
    decision: development.DecisionState | None = None
    construction_scope: ConstructionScope | None = None
    review_history: list[development.ReviewRecord] = Field(default_factory=list)
    native_repairs: int = 0
    review_findings: list[development.ReviewFinding] = Field(default_factory=list)
    revision_route: str | None = None
    baseline: development.Baseline | None = None
    revision_log: list[development.RevisionRecord] = Field(default_factory=list)
    rooms: list[planner.RoomProgram] = Field(default_factory=list)
    room_masks: dict[Name, list[XYZ]] = Field(default_factory=dict)
    pending_fit: list[Name] = Field(default_factory=list)
    pending_program: planner.Program | None = None
    fixture_rooms: list[Name] = Field(default_factory=list)
    fit_issues: list[dict] = Field(default_factory=list)
    fit_preview: list[str] = Field(default_factory=list)
    fit_templates: dict[Name, list[MapPlacement]] = Field(default_factory=dict)
    floor_survey: list[dict] = Field(default_factory=list)
    room_reasons: dict[Name, str] = Field(default_factory=dict)
    room_choices: dict[Name, list[MapRoomOption]] = Field(default_factory=dict)
    room_pins: dict[Name, MapFocus] = Field(default_factory=dict)
    budget_origin: UsageTotals = UsageTotals()
    concept: Concept | None = None
    approach: str | None = None
    shell_source: str | None = None
    shell_rejections: list[str] = Field(default_factory=list)
    architecture: Architecture | None = None
    compositions: list[Composition] = Field(default_factory=list)
    storytelling: list[Entity] = Field(default_factory=list)
    damage: list[Damage] = Field(default_factory=list)
    gameplay: list[Entity] = Field(default_factory=list)
    manual: list[ManualCell] = Field(default_factory=list)
    protected_manual: list[XYZ] = Field(default_factory=list)
    revision: str | None = None
    revision_scope: list[XYZ] | None = None
    revision_focus: MapFocus | None = None
    edit_regions: list[Name] = Field(default_factory=list)
    findings: list[Finding] = Field(default_factory=list)
    issues: list[dict] = Field(default_factory=list)
    evidence: list[str] = Field(default_factory=list)
    validated_data: str | None = None
    validated_output: str | None = None
    repairs: int = 0
    backtracks: int = 0
    attempts: int = 0
    input_tokens: int = 0
    output_tokens: int = 0
    unreported_tokens: int = 0
    stage_usage: dict[str, StageUsage] = Field(default_factory=dict)
    calls: int = 0
    seconds: float = 0
    timeline: list[Entry] = Field(default_factory=list)
    turn: Turn | None = None
    last_work: WorkReport | None = None

    def usage_totals(self):
        return UsageTotals(self.calls, self.input_tokens, self.output_tokens, self.seconds, self.unreported_tokens,
                           sum(stage.cached_input_tokens for stage in self.stage_usage.values()),
                           sum(stage.cache_write_tokens for stage in self.stage_usage.values()))

    @model_validator(mode="before")
    @classmethod
    def restore_budget_origins(cls, data):
        """Old allowances recorded raw input at reset but only tracked cache reads for the whole draft."""
        if not isinstance(data, dict):
            return data

        def upgrade(record):
            origin = record.get("budget_origin") if isinstance(record, dict) else None
            if not isinstance(origin, (tuple, list)) or len(origin) != 5:
                return record
            # Credit only reads that must have occurred after the last reset.
            stages = data.get("stage_usage", {}).values()
            cached = sum(s.cached_input_tokens if isinstance(s, StageUsage) else s.get("cached_input_tokens", 0)
                         for s in stages)
            return {**record, "budget_origin": [*origin, min(origin[1], cached), 0]}

        data = upgrade(data)
        if data.get("turn"):
            data = {**data, "turn": upgrade(data["turn"])}
        return data

    @field_validator("decision", "review_history", mode="before")
    @classmethod
    def discard_retired_review_fields(cls, value):
        """Keep older drafts readable without changing the live submission schemas."""
        def clean(record, key):
            if not isinstance(record, dict):
                return record
            record = record.copy()
            record.pop("impression", None)
            if isinstance(record.get(key), dict):
                record[key] = record[key].copy()
                record[key].pop("response_to_blind_read", None)
            return record

        if isinstance(value, list):
            return [clean(entry, "verdict") for entry in value]
        return clean(value, "rejected")

    @property
    def architectural_decision(self):
        if self.exploration and isinstance(self.exploration.proposals, drawing_workspace.ArchitecturalDecision):
            return self.reconsidered or self.exploration.proposals
        if isinstance(self.architectural_choice, drawing_workspace.DecisionSelection):
            return self.reconsidered or self.architectural_choice.chosen
        return None

    def levels(self):
        if self.construction_plan:
            return sorted(z for z, _ in self.construction_plan.levels())
        if self.sources:
            return sorted({source.z for source in self.sources})
        return sorted(floor.z for floor in self.architecture.floors) if self.architecture else []

    def spaces(self):
        if self.construction_plan:
            return development.spaces(self.construction_plan)
        if not self.architecture:
            return []
        parts = {}
        for composition in self.compositions:
            if composition.placed:
                parts.setdefault(composition.spec.region, []).append(composition)
        unfitted = {issue.get("region") for issue in self.fit_issues}
        result = []
        for region in self.architecture.regions:
            mask = self.room_masks.get(region.name)
            if mask:
                xs, ys, _ = zip(*mask)
                bounds = min(xs), min(ys), max(xs), max(ys)
            else:
                xs, ys = zip(*region.outline)
                bounds = min(xs), min(ys), max(xs) - 1, max(ys) - 1
            groups = parts.get(region.name, [])
            assets = [obj.asset for group in groups for obj in group.placed if obj.kind == "nested"]
            result.append(MapSpace(
                name=region.name, purpose=region.purpose, z=region.z, bounds=bounds, workgroups=len(groups),
                templates=assets, fallback_groups=sum(all(obj.kind != "nested" for obj in group.placed)
                                                     for group in groups),
                fit="pending" if region.name in self.pending_fit else "failed" if region.name in unfitted else None,
                reason=self.room_reasons.get(region.name), choices=self.room_choices.get(region.name, []),
                preview=self.fit_templates.get(region.name, []),
            ))
        return result

    def review_report(self):
        blockers = [f.issue for f in self.review_findings if f.severity == "blocking"]
        warnings = [f.issue for f in self.review_findings if f.severity != "blocking"]
        for record in self.revision_log:
            if record.outcome == "required":
                blockers.append(record.evidence)
            elif record.outcome in {"abandoned", "retained"}:
                warnings.append(f"Original retained for {record.objective} ({record.evidence})")
        return {"blockers": list(dict.fromkeys(blockers)), "warnings": list(dict.fromkeys(warnings))}

    def summary(self, *, conversation=True):
        content_id = self.target.id if self.target else self.content_id
        stages = development.STAGES if self.construction_workflow else STAGES
        if self.construction_workflow:
            optional = {development.SCENE, development.FURNISH, development.DRESS, *development.BRIEFING,
                        development.DETAIL, development.INDEPENDENT}
            if self.functional_program or self.studio or self.stage in {development.PROGRAM, development.CRITIQUE}:
                stages = development.LEGACY_STAGES
            stages = tuple(stage for stage in stages
                           if stage not in optional or stage == self.stage or stage in self.stage_usage)
        active_stage = development.RESOLVE if self.stage == development.INFER else self.stage
        result = {
            "id": self.id, "content_id": content_id,
            "construction": self.construction_workflow,
            "review_report": self.review_report(),
            "can_stock": bool(self.construction_workflow and self.construction_plan and not self.baseline
                              and self.construction_plan.location_function and self.construction_plan.difficulty),
            "native_capture_revision": self.native_capture_revision,
            "location_function": self.location_function, "difficulty": self.difficulty,
            "include_encounters": self.include_encounters,
            "title": (self.construction_plan.title if self.construction_plan else
                      self.functional_program.title if self.functional_program else
                      self.concept.title if self.concept else (content_id or self.brief[:72])),
            "status": self.status, "stage": self.stage, "version": self.version, "floors": self.levels(),
            "issues": self.issues, "findings": [finding.model_dump() for finding in self.findings],
            "fixture_choices": self.fixture_choices(),
            "evidence": self.evidence, "input_tokens": self.input_tokens, "output_tokens": self.output_tokens,
            "calls": self.calls, "seconds": round(self.seconds, 1), "target": self.target is not None,
            "protected_edits": len(self.protected_manual), "has_layout": self.architecture is not None or self.construction_plan is not None,
            "pinned_rooms": list(self.room_pins),
            "approach": self.approach, "references": self.references,
            "reference_policy": self.reference_policy.model_dump(),
            "shell_source": self.shell_source,
            "scope": self.target.model_dump() if self.target else None,
            "completed": list(stages[:stages.index(active_stage)]) if active_stage in stages else
            (list(stages) if self.status in {"ready", "saved"} or self.stage == development.PRESENT else []),
        }
        if conversation:
            result["timeline"] = [item.model_dump(mode="json") for item in self.timeline]
            result["spaces"] = [space.model_dump(mode="json") for space in self.spaces()]
            result["work"] = self.last_work.model_dump() if self.last_work else None
            result["floor_survey"] = self.floor_survey
            if self.construction_workflow:
                result["stage_usage"] = {stage: usage.model_dump() for stage, usage in self.stage_usage.items()}
                result["revision_log"] = [row.model_dump() for row in self.revision_log]
                result["review_findings"] = [finding.model_dump() for finding in self.review_findings]
        return result

    def fixture_choices(self):
        if self.stage != "fit_attention":
            return []
        issues = self.issues if self.pending_program is not None else self.fit_issues
        return sorted({issue["region"] for issue in issues if issue.get("fixture_option")})


class Version(Model):
    version: int


class Resume(Version):
    limits: Limits | None = None
    accept_fixtures: bool = False


class Revision(Version):
    instructions: str = Field(min_length=3, max_length=4000)


class RoomPin(Version):
    room: Name
    focus: MapFocus
    surveyed_seed: XYZ | None = None


class Message(Version):
    message: str = Field(min_length=3, max_length=4000, pattern=r"\S")
    focus: MapFocus | None = None
    checkpoint: str | None = None


class StockOverride(Model):
    at: Position3
    group: str | None


class StockAction(Version):
    room: Name | None = None
    apply: bool = False
    overrides: list[StockOverride] = Field(default_factory=list, max_length=1152)


class Manual(Version):
    changes: list[ManualCell] = Field(min_length=1, max_length=14_400)


class Acceptance(Version):
    confirm_source: bool = False


class Budget:
    def __init__(self, limits, publish, spent=UsageTotals(), *, semantic=False, construction=False, progress=None):
        self.limits = limits
        self.started = time.monotonic()
        self.calls = self.input = self.output = 0
        self.publish = publish
        self.spent = UsageTotals(*spent)
        self.cached = self.written = 0
        self.construction = construction
        self.semantic = semantic
        self.track_reservations = semantic or construction
        self.stage_usage = {}
        self.stage = ""
        self.unreported = self.in_flight = 0
        self.progress_callback = progress

    def progress(self, action, *, done=None):
        if self.progress_callback:
            self.progress_callback(action, done=done)

    def remaining(self):
        return self.limits.seconds - self.spent.seconds - (time.monotonic() - self.started)

    @property
    def budget_tokens(self):
        used = self.spent.input + self.input + self.spent.output + self.output
        if self.construction:
            # Raw input already includes reads and writes. Charge 1/20 for a read
            # and 5/4 for a write, rounding up once across the whole allowance.
            reads = self.spent.cached + self.cached
            writes = self.spent.written + self.written
            used -= (19 * reads - 5 * writes) // 20
        return used + self.spent.reserved + self.unreported

    def exhausted(self, limit, *, needed_tokens=None):
        messages = {"calls": "Model call limit reached", "tokens": "Token budget reached", "time": "Time limit reached"}
        return SpatialError(
            "budget", f"{messages[limit]} for this run.",
            limit=limit, stage=self.stage,
            calls=self.spent.calls + self.calls, call_limit=self.limits.calls,
            input_tokens=self.spent.input + self.input, output_tokens=self.spent.output + self.output,
            cached_input_tokens=self.spent.cached + self.cached, cache_write_tokens=self.spent.written + self.written,
            reserved_tokens=self.spent.reserved + self.unreported, token_limit=self.limits.tokens,
            budget_tokens=self.budget_tokens if self.construction else None,
            seconds=round(max(0, self.limits.seconds - self.remaining()), 1), time_limit=self.limits.seconds,
            needed_tokens=needed_tokens,
        )

    def request(self, estimated_input, *, output_limit=6000):
        # Never depend on a future hit. Reconcile the reservation when usage arrives.
        remaining = self.limits.tokens - self.budget_tokens
        if self.remaining() <= 0:
            raise self.exhausted("time")
        if self.calls + self.spent.calls >= self.limits.calls:
            raise self.exhausted("calls")
        if remaining < 1024 + estimated_input:
            raise self.exhausted("tokens", needed_tokens=1024 + estimated_input)
        self.calls += 1
        self.stage_usage.setdefault(self.stage, StageUsage()).calls += 1
        output = min(output_limit, remaining - estimated_input)
        if self.track_reservations:
            self.in_flight = estimated_input + output
            self.unreported += self.in_flight
        self.publish(self)
        return output

    def decision_activity(self, *, lookups=0, failure=None, model_seconds=0):
        usage = self.stage_usage.setdefault(self.stage, StageUsage())
        usage.lookups += lookups
        usage.model_seconds += model_seconds
        if failure:
            usage.rejections += 1
            usage.recent_failures = [*usage.recent_failures[-3:], failure[:600]]

    def record(self, input_tokens, output_tokens, *, cached=0, written=0, components=None):
        cached = min(input_tokens, max(0, cached))
        written = min(input_tokens - cached, max(0, written))
        self.input += input_tokens
        self.output += output_tokens
        self.cached += cached
        self.written += written
        usage = self.stage_usage.setdefault(self.stage, StageUsage())
        usage.input_tokens += input_tokens
        usage.output_tokens += output_tokens
        usage.cached_input_tokens += cached
        usage.cache_write_tokens += written
        usage.peak_input_tokens = max(usage.peak_input_tokens, input_tokens)
        if components and (total := sum(components.values())):
            # Only the total is metered. Apportion it by estimated size, rounding cumulative
            # boundaries so the per-request estimates always sum to the actual input.
            running = previous = 0
            estimates = usage.estimated_input_by_component
            for key, weight in components.items():
                running += weight
                boundary = round(input_tokens * running / total)
                estimates[key] = estimates.get(key, 0) + boundary - previous
                previous = boundary
        self.unreported -= self.in_flight
        self.in_flight = 0
        self.publish(self)
        if self.budget_tokens > self.limits.tokens:
            raise self.exhausted("tokens")


class Run:
    def __init__(self, stage):
        self.cancelled = threading.Event()
        self.task = None
        self.request = None
        self.started = time.monotonic()
        self.stage = stage
        self.action = "Starting the run"
        self.steps = []

    def update(self, action, *, stage=None, done=None):
        if stage is not None:
            self.stage = stage
        self.action = action
        if done:
            self.steps = [*self.steps[-5:], done]

    def report(self):
        return WorkReport(stage=self.stage, action=self.action, elapsed=int(time.monotonic() - self.started),
                          steps=self.steps, stopping=self.cancelled.is_set())

    def stop(self):
        self.cancelled.set()
        if self.request is not None:
            self.request.cancel()


def source_scene(repo, draft, *, use_revision=True):
    if draft.target:
        base, protected, owners, allowed = read_source(repo, draft.target, draft.sources)
    else:
        base, protected, owners, allowed = {}, set(), {}, None
    sketch = Sketch(repo, base, protected, allowed,
                    preserve_base=not draft.target or draft.target.preserve_architecture)
    if draft.target:
        sketch.site_roles = site_roles(repo, draft.target.id)
        sketch.protected.update(p for role in mapgen_reuse.APPROACH_ROLES
                                for p in sketch.site_roles.get(role, ()) if p in sketch.cells)
    if draft.architecture:
        sketch.architecture(draft.architecture)
        if draft.semantic and not draft.target:
            planner.restrict_travel(sketch)
    if draft.room_masks:
        sketch.regions.update({name: set(cells) for name, cells in draft.room_masks.items()})
        authorized = sketch.allowed
        sketch.allowed = (set().union(*sketch.regions.values()) - sketch.reserved) | {
            change.at for change in draft.manual if change.at in authorized
        }
    if use_revision and draft.revision_scope is not None:
        sketch.allowed = set(draft.revision_scope)
    sketch.replay(draft.compositions)
    for change in draft.damage:
        current = sketch.cells[change.at]
        sketch.cells[change.at] = current.model_copy(update={
            name: value for name in ("terrain", "furniture") if (value := getattr(change, name)) is not None
        })
    for change in draft.manual:
        point = change.at
        if point not in sketch.cells:
            raise SpatialError("manual", f"Protected manual edit at {point} would be lost.")
        sketch.cells[point] = sketch.cells[point].model_copy(update=change.model_dump(exclude={"at"}, exclude_unset=True))
    sketch.protected.update(draft.protected_manual)
    return sketch, owners


def imported_scope(target, sketch):
    focus = MapFocus(z=target.z, bounds=target.bounds)
    return {point for point in sketch.cells if focus.includes(point)}


def require_region_scope(region, scope):
    if scope is not None and not footprint(region) <= scope:
        raise SpatialError("scope", f"The geometry for {region.name} extends outside the editable region.")


def without_scope(draft, scope):
    def affected(comp):
        flags = {point in scope for obj in comp.placed for point, _ in obj.effect}
        if flags == {False, True}:
            raise SpatialError("scope", f"Arrangement {comp.spec.name} crosses the requested scope; select its full region.")
        if True in flags and any(point in draft.protected_manual for obj in comp.placed for point, _ in obj.effect):
            return False
        return True in flags

    draft.compositions = [comp for comp in draft.compositions if not affected(comp)]
    draft.storytelling = [entity for entity in draft.storytelling if entity.at not in scope]
    draft.damage = [change for change in draft.damage if change.at not in scope or change.at in draft.protected_manual]
    draft.gameplay = [entity for entity in draft.gameplay if entity.at not in scope]
    draft.manual = [cell for cell in draft.manual if cell.at not in scope or cell.at in draft.protected_manual]


def apply_architecture(repo, draft, proposal):
    if draft.target:
        if proposal.floors or proposal.stairs or proposal.road:
            raise SpatialError("scope", "Redevelopment cannot change floors, stairs or roads.")
        if draft.target.preserve_architecture and proposal.surfaces:
            raise SpatialError("scope", "Redevelopment preserves the imported architecture; supply semantic regions only.")
    if draft.revision_scope is None:
        if not proposal.regions:
            raise SpatialError("geometry", "The architecture must contain at least one functional region.")
        proposal = proposal.model_copy(update={"regions": resolve_regions(proposal.regions)})
        if draft.target and draft.target.preserve_architecture and not proposal.entries:
            region = proposal.regions[0]
            proposal = proposal.model_copy(update={"entries": [(*region.approach, region.z)]})
        draft.architecture = proposal
        sketch, _ = source_scene(repo, draft)
        for region in proposal.regions:
            require_region_scope(region, sketch.allowed)
        if sketch.allowed is not None and not set(proposal.entries + proposal.reserves) <= sketch.allowed:
            raise SpatialError("scope", "Imported region entries and reserves must be inside the marked rectangle.")
    else:
        old = draft.architecture
        scope = set(draft.revision_scope)
        if proposal.floors or proposal.entries or proposal.reserves or proposal.stairs or proposal.road:
            raise SpatialError("scope", "A scoped revision cannot replace floors, entrances, stairs or roads.")
        before, _ = source_scene(repo, draft)
        kept = [region for region in old.regions if region.name not in draft.edit_regions]
        updated = resolve_regions(kept + proposal.regions)
        proposal = proposal.model_copy(update={"regions": updated[len(kept):]})
        for region in proposal.regions:
            require_region_scope(region, scope)
        if not proposal.regions:
            raise SpatialError("geometry", "A revision must replace the scoped regions, not remove all of them.")
        for surface in proposal.surfaces:
            if not points(surface.outline, surface.z) <= scope:
                raise SpatialError("scope", "A revised surface is outside the selected regions.")
        surfaces = [surface for surface in old.surfaces if not points(surface.outline, surface.z) <= scope]
        draft.architecture = old.model_copy(update={"regions": kept + proposal.regions,
                                                    "surfaces": surfaces + proposal.surfaces})
        draft.edit_regions = [r.name for r in proposal.regions]
        sketch, _ = source_scene(repo, draft)
        if any(sketch.cells[p] != tile for p, tile in before.cells.items() if p not in scope):
            raise SpatialError("scope", "The revised architecture would alter cells outside the selected regions.")
    sketch.check_routes(draft.architecture)


def template_for(repo):
    cache = {}
    index = {entry.id: entry for entry in repo.reuse.contracts()}
    verified = set()

    def template(asset, rotation):
        contract = index.get(asset)
        if contract is None:
            raise SpatialError("template", f"No placement contract for {asset}.")
        if rotation not in contract.rotations:
            return None
        if asset not in verified:
            try:
                repo.reuse.verified(contract)
            except mapgen_reuse.ContractError as error:
                raise SpatialError("template", str(error)) from error
            verified.add(asset)
        key = asset, rotation
        if key not in cache:
            cache[key] = nested_effect(repo, asset, rotation)
        return cache[key]

    return template


def entity_cells(repo, entity):
    if entity.kind != "vehicle":
        return {entity.at}
    offsets = repo.vehicle_footprints.get(entity.asset)
    if not offsets:
        raise SpatialError("vehicle", f"Cannot determine the prototype footprint of {entity.asset}.")
    x, y, z = entity.at
    # Reserve the symmetric envelope: prototype origin and map orientation may differ.
    rx = max(abs(dx) for dx, _ in offsets)
    ry = max(abs(dy) for _, dy in offsets)
    radius = max(rx, ry)
    return {(x + dx, y + dy, z) for dx in range(-radius, radius + 1) for dy in range(-radius, radius + 1)}


def check_population(repo, draft, sketch, population, editable=True):
    occupied = set()
    for entity in population:
        kind = {"monster": "MONSTER", "field": "field_type"}.get(entity.kind, entity.kind)
        if entity.asset not in repo.assets[kind]:
            raise SpatialError("asset", f"Unknown {entity.kind} ID: {entity.asset}.")
        cells = entity_cells(repo, entity)
        if editable:
            for point in cells:
                sketch.require_position(point)
        elif not cells <= sketch.cells.keys():
            raise SpatialError("population", f"{entity.asset} extends outside the draft.")
        if entity.kind in ("vehicle", "monster") and (
            cells & (occupied | sketch.reserved) or any(not sketch.passable(point) for point in cells)
        ):
            raise SpatialError("population", f"{entity.asset} at {entity.at} overlaps a protected route or obstruction.")
        if entity.kind == "vehicle":
            occupied.update(cells)
        if entity.kind == "field" and entity.chance != 100:
            raise SpatialError("population", "Native field placements require chance 100.")
    sketch.check_routes(draft.architecture, extra_blocked=occupied)


def fit_program(repo, draft, program, cancelled):
    try:
        if for_draft(draft).plans:
            draft.architecture, draft.compositions, draft.shell_source, draft.shell_rejections = shells.plan(
                repo, program, draft.references, cancelled, fixture_rooms=draft.fixture_rooms)
        else:
            draft.architecture, draft.compositions = planner.plan(
                repo, program, cancelled, fixture_rooms=draft.fixture_rooms)
            draft.shell_source, draft.shell_rejections = None, []
    except SpatialError as error:
        if not error.issue.get("fixture_option"):
            raise
        draft.pending_program = program
        draft.issues = [error.issue]
        draft.status, draft.stage = "paused", "fit_attention"
        return
    draft.pending_program = None
    draft.fixture_rooms = []
    draft.issues = []
    draft.concept, draft.rooms = program.concept, program.rooms
    if program.props:
        sketch, _ = source_scene(repo, draft)
        draft.storytelling = planner.place_props(sketch, draft.architecture, program.props)
    draft.stage = "semantic_review"


def semantic_result(repo, draft, model, cancelled):
    if draft.stage == "program":
        fit_program(repo, draft, model, cancelled)
        return
    if draft.stage == "redevelop":
        current, _ = source_scene(repo, draft, use_revision=False)
        sketch = Sketch(repo, current.base, current.protected, imported_scope(draft.target, current))
        sketch.site_roles = current.site_roles
        resolve = planner.surveyed_assignments(sketch, draft.floor_survey)
        assignments = [resolve(part.room, part.seed, part.bounds) for part in model.rooms]
        draft.architecture, masks = planner.import_rooms(sketch, assignments, cancelled)
        draft.room_reasons = {part.room.name: part.reason for part in model.rooms if part.reason}
        draft.room_choices = {}
        for i, part in enumerate(model.rooms):
            if option := part.alternative:
                name = part.room.name
                other = resolve(part.room, option.seed, option.bounds)
                _, other_masks = planner.import_rooms(sketch, [*assignments[:i], other, *assignments[i + 1:]], cancelled)
                if masks[name] & other_masks[name]:
                    raise SpatialError("scope", f"{name}: alternative areas must be distinct.")
                draft.room_choices[name] = [
                    map_room_option(assignments[i].seed, masks[name], part.reason or "Proposed area"),
                    map_room_option(other.seed, other_masks[name], option.reason),
                ]
        draft.room_masks = {name: sorted(cells) for name, cells in masks.items()}
        draft.concept, draft.rooms = model.concept, [assignment.room for assignment in assignments]
        draft.compositions = []
        draft.pending_fit = [room.name for room in draft.rooms]
        draft.fit_issues = []
        planned, _ = source_scene(repo, draft, use_revision=False)
        planned.check_routes(draft.architecture)
        preview_furnishings(repo, draft, cancelled)
        draft.status, draft.stage = "paused", "fit_existing"
        return
    elif draft.stage == "semantic_review":
        draft.findings = model.findings
        blocking = [f for f in model.findings if f.blocking]
        if draft.fit_issues and not blocking:
            raise SpatialError("review", "Some assigned rooms could not be furnished.",
                               regions=[issue["region"] for issue in draft.fit_issues if "region" in issue],
                               findings=draft.fit_issues)
        if blocking:
            if draft.repairs:
                raise SpatialError("review", "The draft still has unresolved design problems.",
                                   findings=[finding.model_dump() for finding in blocking])
            draft.stage = "local_edit"
        else:
            draft.stage = "compile"
        return
    else:
        apply_local_edit(repo, draft, model, cancelled)
        if draft.pending_fit:
            preview_furnishings(repo, draft, cancelled)
            draft.status, draft.stage = "paused", "fit_existing"
            return
        if draft.fit_issues:
            draft.status, draft.stage = "failed", "fit_attention"
            return
        draft.repairs += 1
    draft.stage = "semantic_review"


def occupied_content(repo, draft):
    excluded = {p for entity in (*draft.storytelling, *draft.gameplay) for p in entity_cells(repo, entity)}
    excluded.update(change.at for change in draft.damage)
    return excluded


def pending_furnishings(repo, draft, cancelled, failures):
    sketch, _ = source_scene(repo, draft, use_revision=False)
    rooms = [room for room in draft.rooms if room.name in draft.pending_fit]
    sketch.allowed.update(p for room in rooms for p in sketch.regions[room.name] & sketch.reserved)
    sketch.allowed.difference_update(occupied_content(repo, draft))
    return planner.furnish(repo, sketch, draft.architecture, rooms, cancelled,
                           failures=failures, fixture_rooms=draft.fixture_rooms)


def describe_furnishings(compositions, failures):
    details = []
    for comp in compositions:
        room = comp.spec.region
        if comp.fallback_reasons:
            details.append(f"{room}: compact fixtures. {' '.join(comp.fallback_reasons)}")
        else:
            authored = ", ".join(f"{obj.asset} at {obj.at} ({obj.rotation * 90} degrees)"
                                 for obj in comp.placed if obj.kind == "nested")
            if authored:
                details.append(f"{room}: {authored}.")
    details.extend(issue["message"] for issue in failures)
    return details


def room_bounds(cells):
    xs, ys, _ = zip(*cells)
    return min(xs), min(ys), max(xs), max(ys)


def map_room_option(seed, cells, reason):
    return MapRoomOption(seed=seed, bounds=room_bounds(cells), reason=reason)


async def _render_plan(repo, floors, bounds, budget, port, label):
    images = await asyncio.to_thread(render_floor_images, repo.root, floors, bounds, port=port,
                                     remaining=budget.remaining)
    if {image.z: image.bounds for image in images} != bounds:
        raise SpatialError("rendering", "The drawing preview must include every complete floor.")
    for image in images:
        image.source = label
    return images


async def render_drawing(repo, context, budget, port=None):
    label = (f"Unfurnished drawing revision {context['revision_number']}"
             if "revision_number" in context else "Unfurnished floor")
    if context.get("drawing_feedback", {}).get("reserved_fixtures"):
        label = "Floor with reserved fixtures"
    context["_floor_images"] = await _render_plan(repo, *context.pop("_drawing_render"), budget, port, label)


async def render_alternatives(repo, context, budget, port=None):
    images = []
    for option, floors, bounds in context.pop("_sketch_renders"):
        images.extend(await _render_plan(repo, floors, bounds, budget, port, f"Sketch {option}"))
    context["_floor_images"] = images


def area_crops(site, focus, bounds):
    """One crop per active floor, retaining the room perimeter and absolute coordinates."""
    cells = {}
    for name in focus:
        for x, y, z in site.sketch.regions[name]:
            cells.setdefault(z, []).append((x, y))
    for z, points in sorted(cells.items()):
        xs, ys = zip(*points)
        a, b, c, d = bounds[z]
        yield z, (max(a, min(xs) - 1), max(b, min(ys) - 1), min(c, max(xs) + 1), min(d, max(ys) + 1))


def review_crop_targets(site, findings, busy_room, bounds, *, reward_targets=()):
    """Choose up to two room views in addition to the full floors."""
    counts = Counter()
    points = {}
    for finding in findings:
        x, y = finding["at"][:2]
        key = (finding["z"], y, x)
        room = finding["room"]
        counts[room] += 1
        points[room] = min(points.get(room, key), key)
    flagged = sorted(counts, key=lambda room: (-counts[room], points[room], room))
    for room, at in reward_targets:
        if room not in points:
            points[room] = (at[2], at[1], at[0])
            flagged.append(room)
    rooms = [*flagged, busy_room] if busy_room and busy_room not in points else flagged
    seen = set(bounds.items())
    added = 0
    for room in rooms:
        if not site.sketch.regions.get(room):
            continue
        (z, (left, top, right, bottom)), = area_crops(site, [room], bounds)
        if room in points:
            _, y, x = points[room]
        else:
            x, y, _ = site.approaches[room]
        # Match the 24-cell detail query limit. Keep the room perimeter if it fits.
        x = min(max(left, x - 12), max(left, right - 23))
        y = min(max(top, y - 12), max(top, bottom - 23))
        crop = z, (x, y, min(x + 23, right), min(y + 23, bottom))
        if crop in seen:
            continue
        seen.add(crop)
        yield room, crop
        added += 1
        if added == 2:
            return


async def render_review_crops(context, render, budget, cancelled):
    # Share a short rendering allowance and leave time for the required review.
    deadline = time.monotonic() + min(10, budget.remaining() - 30)

    def remaining():
        return min(deadline - time.monotonic(), budget.remaining() - 30)

    if cancelled():
        raise InterruptedError("Generation cancelled.")
    if remaining() <= 0:
        return []
    images = []
    rooms = (context.get("_native_capture") or {}).get("review_samples", {}).get("rooms", {})
    # Prefer showing the surrounding room when evidence rests on a particular reward cell.
    rewards = [(name, targets[0]["at"]) for name, report in rooms.items()
               if (targets := report.get("signature_rewards"))]
    for room, crop in review_crop_targets(
        context["_site"], context.get("fixture_access", ()), context["_busy_room"], context["floor_bounds"],
        reward_targets=rewards,
    ):
        time_left = remaining()
        if time_left <= 0:
            break
        annotated = bool(rooms.get(room, {}).get("markers"))
        overlays = {"overlays": ("items", "monsters", "vehicles")} if annotated else {}
        try:
            rendered = await asyncio.wait_for(
                asyncio.to_thread(render, crop, remaining=remaining, **overlays), timeout=time_left,
            )
        except (SpatialError, TimeoutError) as error:
            LOG.debug("Optional review image for %s unavailable: %s", room, error)
            rendered = []
        if cancelled():
            raise InterruptedError("Generation cancelled.")
        for image in rendered:
            if (image.z, image.bounds) == crop:
                image.source = f"Annotated room detail for {room}" if annotated else f"Room detail for {room}"
                images.append(image)
                break
    return images


def preview_furnishings(repo, draft, cancelled):
    failures = []
    compositions = pending_furnishings(repo, draft, cancelled, failures)
    draft.fit_templates = {}
    for comp in compositions:
        for obj in comp.placed:
            if obj.kind == "nested":
                placement = MapPlacement(asset=obj.asset, at=obj.at, rotation=obj.rotation * 90,
                                         bounds=room_bounds(p for p, _ in obj.effect))
                draft.fit_templates.setdefault(comp.spec.region, []).append(placement)
    draft.fit_preview = describe_furnishings(compositions, failures)


def fit_existing_rooms(repo, draft, cancelled):
    draft.fit_issues = [issue for issue in draft.fit_issues if issue.get("region") not in draft.pending_fit]
    draft.compositions.extend(pending_furnishings(repo, draft, cancelled, draft.fit_issues))
    draft.pending_fit = []
    draft.fixture_rooms = []
    draft.fit_preview = []
    draft.fit_templates = {}
    if draft.fit_issues:
        draft.status, draft.stage = "failed", "fit_attention"
    else:
        draft.stage = "semantic_review"


def assign_imported_rooms(repo, draft, assignments, cancelled, *, pin=None):
    if not draft.target or not draft.target.preserve_architecture:
        raise SpatialError("scope", "New assignments are only supported within an imported building.")
    before, _ = source_scene(repo, draft)
    authorized = imported_scope(draft.target, before)
    focus = draft.revision_focus
    scope = {point for point in authorized if not focus or focus.includes(point)}
    rooms = {room.name: room for room in draft.rooms}
    replaced = [item.replaces for item in assignments if item.replaces is not None]
    if replaced and pin is None and (
        not draft.revision or len(replaced) != len(set(replaced)) or not set(replaced) <= rooms.keys()
    ):
        raise SpatialError("scope", "Replace an existing assignment only when requested, and name each one once.")
    if pin is None and (set(replaced) | {item.room.name for item in assignments}) & draft.room_pins.keys():
        raise SpatialError("scope", "A pinned room cannot move unless the user moves it on the map.")
    removed = {point for comp in draft.compositions if comp.spec.region in replaced
               for item in comp.placed for point, _ in item.effect}
    if not removed <= (authorized if pin else scope) - before.protected:
        raise SpatialError("scope", "Add the new assignment without replacing out-of-scope or protected furniture. "
                           "To move an existing workgroup, select both its old and new locations.")
    kept = [region for region in draft.architecture.regions if region.name not in replaced]
    old_masks = {region.name: set(before.regions[region.name]) for region in kept}
    survey = Sketch(repo, before.base, before.protected, authorized)
    survey.site_roles = before.site_roles
    if focus and focus.bounds:
        assignments = [item if item.bounds else item.model_copy(update={"bounds": focus.bounds})
                       for item in assignments]
    addition, masks = planner.import_rooms(survey, assignments, cancelled, focus=focus)
    if masks.keys() & old_masks.keys() or any(cells & other for cells in masks.values()
                                            for other in old_masks.values()):
        raise SpatialError("scope", "Choose an unassigned room or an unassigned part of a shared floor plate.")
    if masks.keys() & {region.name for region in kept}:
        raise SpatialError("scope", "Use distinct names for the original and new spaces.")
    new_rooms = [item.room for item in assignments]
    if not pin and any(room.activity == "flex" for room in new_rooms):
        raise SpatialError("program", "Give each new assignment a concrete function.")
    entries = {(*region.approach, region.z) for region in kept} | set(addition.entries)
    all_masks = {**old_masks, **masks}
    reserves = planner.imported_reserves(survey, all_masks)
    if len(entries) > 12 or len(reserves) > 240:
        raise SpatialError("scope", "The assignments have too many approaches to protect. Use fewer distinct zones.")
    draft.architecture = Architecture(
        floors=[], regions=kept + addition.regions, surfaces=[], stairs=[], road=None,
        entries=sorted(entries), reserves=sorted(reserves),
    )
    draft.room_masks = {name: sorted(cells) for name, cells in all_masks.items()}
    draft.compositions = [comp for comp in draft.compositions if comp.spec.region not in replaced]
    if any(point in reserves for comp in draft.compositions for obj in comp.placed for point, _ in obj.effect):
        raise SpatialError("access", "The new room approaches overlap an existing furniture arrangement.")
    draft.rooms = [room for room in draft.rooms if room.name not in replaced] + new_rooms
    for name in replaced:
        draft.room_choices.pop(name, None)
        draft.room_reasons.pop(name, None)
    draft.pending_fit = sorted((set(draft.pending_fit) - set(replaced)) | set(masks))
    if pin:
        draft.room_pins[pin.room] = pin.focus
    after, _ = source_scene(repo, draft)
    if any(after.cells[p] != tile for p, tile in before.cells.items() if p not in removed):
        raise SpatialError("scope", "Assigning a new room would alter protected or unrelated cells.")
    after.check_routes(draft.architecture)
    draft.fit_issues = [issue for issue in draft.fit_issues if issue.get("region") not in set(masks) | set(replaced)]


def apply_local_edit(repo, draft, model, cancelled):
    if model.tradeoff or not (model.changes or model.assignments):
        raise SpatialError("tradeoff", model.tradeoff or "No safe local change would meet this request.",
                           regions=model.tradeoff_regions)
    if model.assignments:
        if model.changes:
            raise SpatialError("scope", "Submit room assignments separately so the room plan can be reviewed first.")
        assign_imported_rooms(repo, draft, model.assignments, cancelled)
        return
    before, _ = source_scene(repo, draft)
    rooms = {room.name: room for room in draft.rooms}
    affected = set()
    for change in model.changes:
        room = rooms.get(change.room)
        if room is None or change.room in affected:
            raise SpatialError("scope", f"Choose a distinct existing space for each change: {change.room}.")
        if change.mode == "refurnish" and room.activity not in (change.activity, "flex"):
            raise SpatialError("tradeoff", f"Replacing {room.name} would remove its existing {room.activity} function.",
                               region=room.name)
        if change.activity == "flex":
            raise SpatialError("tradeoff", f"Removing the function of {room.name} is not a local furnishing change.")
        affected.add(change.room)
    scope = set().union(*(before.regions[name] for name in affected)) - before.reserved - before.protected
    scope.difference_update(change.at for change in draft.damage)
    for entity in (*draft.storytelling, *draft.gameplay):
        scope.difference_update(entity_cells(repo, entity))
    focus = draft.revision_focus
    if focus:
        scope = {p for p in scope if focus.includes(p)}
        if any(not (before.regions[name] & scope) for name in affected):
            raise SpatialError("tradeoff", "The requested workspaces do not have editable cells in the selected area.")
    repaired = set()
    for change in model.changes:
        room = rooms[change.room]
        added = room.model_copy(update={"activity": change.activity, "purpose": change.purpose,
                                        "stations": change.stations, "secondary": None,
                                        "minimum_capacity": room.minimum_capacity
                                        if change.mode == "refurnish" else [],
                                        "approach_roles": room.approach_roles if change.mode == "refurnish" else []})
        if change.mode == "refurnish":
            if room.secondary:
                raise SpatialError("tradeoff", f"Refurnishing {room.name} could displace its {room.secondary.activity} area.")
            if change.stations < room.stations and room.name not in draft.pending_fit and not any(
                issue.get("region") == room.name for issue in draft.fit_issues
            ):
                raise SpatialError("tradeoff", f"Refurnishing {room.name} would reduce its existing capacity.")
            if focus and any(
                not focus.includes(p) for comp in draft.compositions if comp.spec.region == change.room
                for obj in comp.placed for p, _ in obj.effect
            ):
                raise SpatialError("tradeoff", f"Refurnishing {change.room} requires space outside the selection.",
                                   region=change.room)
            draft.compositions = [
                comp for comp in draft.compositions
                if comp.spec.region != change.room or any(
                    p not in scope for obj in comp.placed for p, _ in obj.effect
                )
            ]
        if change.mode == "refurnish" or room.activity == "flex":
            rooms[room.name] = added
        elif room.activity == change.activity:
            total = room.stations + change.stations
            if total > 8:
                raise SpatialError("tradeoff", f"{room.name} exceeds the planner's eight-station capacity limit.")
            rooms[room.name] = room.model_copy(update={"stations": total})
        if room.name in draft.pending_fit:
            if change.mode == "augment" and change.activity != room.activity and room.activity != "flex":
                raise SpatialError("tradeoff", "Assign the additional function to its own space before fitting.")
            continue
        if change.mode == "refurnish" or room.activity == "flex":
            repaired.add(room.name)
        sketch, _ = source_scene(repo, draft)
        sketch.allowed = scope
        draft.compositions.extend(planner.furnish(repo, sketch, draft.architecture, [added], cancelled))
    after, _ = source_scene(repo, draft)
    if any(after.cells[p] != tile for p, tile in before.cells.items() if p not in scope):
        raise SpatialError("scope", "The patch would alter protected or unrelated cells.")
    after.check_routes(draft.architecture)
    draft.rooms = list(rooms.values())
    draft.fit_issues = [issue for issue in draft.fit_issues if issue.get("region") not in repaired]


def stage_result(repo, draft, model, cancelled):
    stage = draft.stage
    if stage in SEMANTIC_MODELS:
        semantic_result(repo, draft, model, cancelled)
        return
    if stage == "intent":
        if model.clarification:
            raise SpatialError("brief", model.clarification)
        if draft.mode == "redevelop" and not model.target:
            raise SpatialError("brief", "Choose an existing location to redevelop, or start a new construction.")
        if bool(model.target) == bool(model.content_id):
            raise SpatialError("intent", "Specify either a new content ID or one existing location to edit.")
        references = model.references if for_draft(draft).plans else []
        try:
            target, draft.sources = resolve_source(repo, model.content_id, model.target, references,
                                                   whole_floor=draft.semantic)
        except (ConflictError, ValueError) as error:
            raise SpatialError("intent", str(error)) from error
        draft.content_id = model.content_id
        draft.target = target
        draft.references = list(dict.fromkeys(references))
        draft.approach = model.rationale
        if draft.semantic:
            if draft.target and not draft.target.preserve_architecture:
                raise SpatialError("tradeoff", "This planner cannot safely replace an imported building's architecture.")
            draft.stage = "redevelop" if draft.target else "program"
            return
    elif stage == "concept":
        draft.concept = model
    elif stage == "revision":
        scope = set()
        for name in model.regions:
            region = next((r for r in draft.architecture.regions if r.name == name), None)
            if region is None:
                raise SpatialError("scope", f"The revision requested an unknown region: {name}.")
            scope.update(footprint(region))
        focus = draft.revision_focus
        if focus and focus.bounds and not all(focus.includes(p) for p in scope):
            raise SpatialError("tradeoff", "This layout revision needs whole rooms within the selected area.")
        draft.revision_scope = sorted(scope)
        draft.edit_regions = model.regions
        without_scope(draft, scope)
        draft.stage = "architecture"
        return
    elif stage == "architecture":
        apply_architecture(repo, draft, model)
    elif stage == "furnishing":
        sketch, _ = source_scene(repo, draft)
        template = template_for(repo)
        names = {(comp.spec.region, comp.spec.name) for comp in draft.compositions}
        for arrangement in model.arrangements:
            if draft.revision_scope is not None and arrangement.region not in draft.edit_regions:
                raise SpatialError("scope", f"Arrangement {arrangement.name} targets an unaffected region.")
            patterns = sketch.arrange(arrangement, draft.architecture, template, cancelled)
            added = {(comp.spec.region, comp.spec.name) for comp in patterns}
            if added & names:
                raise SpatialError("arrangement", f"Duplicate arrangement in {arrangement.region}: {sorted(added & names)}.")
            names.update(added)
            draft.compositions.extend(patterns)
    elif stage in ("storytelling", "gameplay"):
        sketch, _ = source_scene(repo, draft)
        damaged = {}
        for change in model.damage:
            point = change.at
            if stage != "storytelling":
                raise SpatialError("storytelling", "Only the storytelling stage can add environmental damage.")
            sketch.require_position(point)
            if point in damaged or point in sketch.occupied | sketch.reserved:
                raise SpatialError("storytelling", f"Damage overlaps an arrangement or reserved route at {point}.")
            changes = {name: value for name in ("terrain", "furniture")
                       if (value := getattr(change, name)) is not None}
            if not changes or (sketch.preserve_base and "terrain" in changes):
                raise SpatialError("storytelling", "Damage must supply an asset and respect preserved architecture.")
            for name, asset in changes.items():
                sketch.asset(name, asset)
            damaged[point] = sketch.cells[point].model_copy(update=changes)
        sketch.cells.update(damaged)
        draft.damage.extend(model.damage)
        check_population(repo, draft, sketch, model.placements)
        getattr(draft, stage).extend(model.placements)
        check_population(repo, draft, sketch, (*draft.storytelling, *draft.gameplay), editable=False)
    elif stage == "review":
        draft.findings = model.findings
        blocking = [f for f in model.findings if f.blocking]
        if blocking:
            if draft.repairs >= 2:
                raise SpatialError("review", "Independent review still found blocking design problems.",
                                   findings=[finding.model_dump() for finding in blocking])
            next_stage = min((f.stage for f in blocking), key=STAGES.index)
            restart_design(draft, next_stage)
            return
    draft.stage = STAGES[STAGES.index(stage) + 1]


def restart_design(draft, next_stage):
    draft.repairs += 1
    if draft.revision_scope is not None:
        without_scope(draft, set(draft.revision_scope))
        next_stage = "architecture"
    else:
        if STAGES.index(next_stage) <= STAGES.index("furnishing"):
            draft.compositions = [
                comp for comp in draft.compositions
                if any(p in draft.protected_manual for obj in comp.placed for p, _ in obj.effect)
            ]
        if STAGES.index(next_stage) <= STAGES.index("storytelling"):
            draft.storytelling = []
            draft.damage = [change for change in draft.damage if change.at in draft.protected_manual]
        draft.gameplay = []
    draft.stage = next_stage


def prompt_context(repo, draft, cancelled):
    sketch, _ = source_scene(repo, draft)
    rules = for_draft(draft)
    references = draft.references if rules.plans else []
    arch = draft.architecture
    scope = {
        "target": draft.target.model_dump() if draft.target else None,
        "regions": draft.edit_regions,
        "manual_protection": draft.protected_manual[:100],
    }
    if draft.target:
        scope["source_floors"] = sorted({source.z for source in draft.sources})
    context = {
        "brief": draft.brief, "revision": draft.revision, "scope": scope,
        "context_hint": draft.context_hint.model_dump() if draft.context_hint else None,
        "approach": draft.approach,
        "references": [designer.reference_summary(repo, ident, furnished=rules.furnished_examples)
                       for ident in references] if draft.stage in {"concept", "architecture", "review"} else references,
        "concept": draft.concept.model_dump() if draft.concept else None,
        "architecture": arch.model_dump() if arch else None,
        "arrangements": [{"name": comp.spec.name, "region": comp.spec.region, "purpose": comp.spec.purpose,
                          "objects": [[obj.asset, list(obj.at)] for obj in comp.placed]}
                         for comp in draft.compositions],
        "population": [entity.model_dump() for entity in (*draft.storytelling, *draft.gameplay)],
        "damage": [change.model_dump() for change in draft.damage],
        "issues": draft.issues[-4:],
        "review_feedback": [finding.model_dump() for finding in draft.findings] if draft.stage != "review" else [],
    }
    if draft.semantic:
        context.update({
            "semantic": True, "rooms": [room.model_dump() for room in draft.rooms],
            "architecture": None if arch is None else {
                "floors": [floor.model_dump(exclude={"shell"}) for floor in arch.floors],
                "regions": [r.model_dump() for r in arch.regions], "entries": arch.entries,
            },
            "arrangements": [{"room": comp.spec.region, "assets": [obj.asset for obj in comp.placed]}
                             for comp in draft.compositions],
        })
        if arch and draft.stage in {"semantic_review", "local_edit", "conversation"}:
            context["verified_circulation"] = planner.describe_access(sketch, arch, draft.rooms)
        if draft.stage == "program":
            context["reuse_activities"] = planner.reuse_activities(repo)
            context["available_scene_items"] = {
                activity: [item for item in items if item in repo.assets["item"]]
                for activity, items in planner.SCENE_ITEMS.items()
            }
    if draft.turn or draft.revision:
        context["conversation"] = [
            {"role": item.kind, "text": item.text, "map_context": item.context} for item in draft.timeline
            if item.kind in {"user", "reply"}
        ][-8:]
    if draft.turn:
        context["message"] = draft.turn.message
    focus = draft.turn.focus if draft.turn else draft.revision_focus
    if focus:
        context["map_focus"] = focus.model_dump()
    if draft.target and draft.semantic:
        sketch.allowed = imported_scope(draft.target, sketch)
        redevelopment = draft.stage == "redevelop"
        context["existing_floor_plates"] = (
            draft.floor_survey if redevelopment and draft.floor_survey else planner.survey_rooms(
                sketch, None if redevelopment else focus, cancelled=cancelled if redevelopment else None,
                unavailable=occupied_content(repo, draft) if redevelopment else ()))
        if draft.fit_issues:
            context["unfitted_rooms"] = draft.fit_issues
        if draft.pending_fit:
            context["pending_fit"] = draft.pending_fit
            context["furnishing_fit_preview"] = draft.fit_preview
        if redevelopment:
            context["reuse_activities"] = planner.reuse_activities(repo)
        if draft.room_pins:
            context["user_approved_room_locations"] = {
                name: focus.model_dump() for name, focus in draft.room_pins.items()
            }
    return sketch, context


def resolve_source(repo, content_id, target, references, *, whole_floor=False):
    if any(ident not in repo.definitions["overmap_special"] for ident in references):
        raise ValueError("Every reference must be an indexed overmap special.")
    if target:
        sources = source_maps(repo, target)
        if whole_floor:
            target = survey_floor(repo, target, sources)
        elif target.whole_floor:
            raise ValueError("Whole-floor scope must be derived from the source.")
        read_source(repo, target, sources)
        return target, sources
    if content_id is not None:
        path = repo._path(f"data/json/mapgen/generated_{content_id}.json")
        if path.exists() or content_id in repo.definitions["overmap_special"]:
            raise ConflictError(f"Location ID already exists: {content_id}.")
    return None, []


def sample_summary(samples):
    """Distinguish an observed zero from a category the inspector did not capture."""
    yield f"Compared {len(samples['samples'])} generated maps."
    yield "Regional population — " + samples["coverage"]["regional_population"]
    for name, room in samples["rooms"].items():
        measures = [("spawn requests", room["observed_deferred_spawns"]["total"])]
        measures.extend((category.replace("_", " "), values["total"]) for category, values in room["loot"].items())
        facts = [f"{label} {counts['min']}–{counts['max']}" for label, counts in measures
                 if counts["samples"] and counts["max"]]
        if facts:
            yield name + " — " + ", ".join(facts)
        for reward in room.get("signature_rewards", []):
            counts = reward["matching_items_at_target"]
            if counts["samples"]:
                yield f"{name} — {reward['id']} appeared in {counts['present']} of {counts['samples']} samples."
            else:
                yield f"{name} — No item observations for {reward['id']}."


class Generation:
    def __init__(self, repo, *, provider=designer.provider, decide=designer.decide, validate=None, render_port=None):
        self.repo = repo
        self.directory = repo.root / "out/location-drafts"
        self.views = Views(self.directory / "views")
        self.provider = provider
        self.decide = decide
        self.validate = validate
        self.render_port = render_port
        self.room_library = generated_rooms.Library(repo)
        self.runs = {}

    def path(self, ident):
        if not re.fullmatch(r"[0-9a-f]{32}", ident):
            raise ValueError("Invalid location draft ID.")
        return self.directory / f"{ident}.json"

    def load(self, ident):
        path = self.path(ident)
        if not path.is_file():
            raise ValueError("Location draft not found.")
        draft = Draft.model_validate_json(path.read_bytes())
        issue = next(iter(draft.issues), {})
        for item in draft.timeline:
            if item.kind != "problem" or item.details:
                continue
            if issue.get("code") in {"tradeoff", "review"} and item.text == issue.get("message"):
                item.details = [item.text]
                item.text = ("The requested layout is incomplete." if draft.architecture
                             else "I couldn't fit a layout within the current scope.")
        if not draft.timeline:
            draft.timeline = [Entry(id="original", kind="user", text=draft.brief)]
            if draft.revision:
                draft.timeline.append(Entry(id="previous-revision", kind="user", text=draft.revision))
        if draft.status == "running" and ident not in self.runs:
            draft.status = "paused"
            draft.issues = [{"code": "interrupted", "message": "Run interrupted. Resume from the last checkpoint."},
                            *(draft.issues[:1] if draft.construction_workflow else [])]
        return draft

    def store(self, draft):
        draft.version += 1
        self.directory.mkdir(parents=True, exist_ok=True, mode=0o700)
        data = draft.model_dump(mode="json", exclude={"manual", "construction_plan", "studio", "baseline"})
        if draft.baseline:
            data["baseline"] = draft.baseline.model_dump(mode="json", by_alias=True)
        if draft.studio is not None:
            data["studio"] = draft.studio.model_dump(mode="json", by_alias=True, exclude_defaults=True)
        if draft.construction_plan is not None:
            data["construction_plan"] = draft.construction_plan.model_dump(mode="json", by_alias=True)
        data["manual"] = [change.model_dump(mode="json", exclude_unset=True) for change in draft.manual]
        staged = _stage(self.path(draft.id), json.dumps(data, ensure_ascii=False).encode())
        try:
            staged.replace(self.path(draft.id))
        finally:
            staged.unlink(missing_ok=True)

    def list(self):
        summaries = []
        for path in sorted(self.directory.glob("*.json"), key=lambda file: file.stat().st_mtime, reverse=True):
            if not re.fullmatch(r"[0-9a-f]{32}", path.stem):
                continue
            try:
                draft = self.load(path.stem)
            except ValidationError as error:
                # Old experimental records may contain retired fields. Never rewrite them on discovery.
                LOG.warning("Cannot list %s, %d validation errors. Kept the original draft.", path, error.error_count())
                continue
            if draft.status != "saved" or any(item.view for item in draft.timeline):
                summaries.append(draft.summary(conversation=False))
        return summaries

    def check(self, ident, version):
        draft = self.load(ident)
        if draft.version != version or ident in self.runs:
            raise ConflictError("This draft changed or is running; refresh the draft and try again.")
        if draft.status == "saved":
            raise ConflictError("This draft was already saved.")
        return draft

    def start(self, options, *, semantic=True):
        policy = options.reference_policy
        if options.references and "plans" not in policy.model_fields_set:
            policy = policy.model_copy(update={"plans": True})
        policy = policy.restrict(options.brief, options.site_constraints.notes if options.site_constraints else None)
        options = options.model_copy(update={"reference_policy": policy,
                                             "references": options.references if policy.plans else []})
        if selected := options.map_selection:
            if options.target or options.content_id:
                raise ValueError("Choose either the open map selection or an explicit design target.")
            target = target_from_map(self.repo, selected.key, selected.bounds)
            options = options.model_copy(update={"target": target, "map_selection": None})
        _, sources = resolve_source(self.repo, options.content_id, options.target, options.references)
        source_workflow = options.target is not None or options.mode == "redevelop"
        if options.target and options.mode == "develop":
            raise ValueError("A new construction cannot edit a source-map selection.")
        if source_workflow and (options.location_function or options.difficulty or options.site_constraints):
            raise ValueError("Use construction options when developing a new location.")
        if semantic and not source_workflow:
            if not options.difficulty:
                raise ValueError("Select a location difficulty.")
            if not options.location_function and len(options.brief.strip()) < 3:
                raise ValueError("Select a location function or describe the location to develop.")
            self.repo.design.difficulty(options.difficulty)
            if options.location_function:
                self.repo.design.resolve(options.location_function, options.difficulty,
                                         include_encounters=options.include_encounters)
            ident = uuid4().hex
            if not options.content_id:
                stem = re.sub(r"[^a-z0-9_]", "_", (options.location_function or "site").lower())[:25]
                options = options.model_copy(update={"content_id": f"draft_{stem}_{ident[:8]}"})
            values = options.model_dump()
            maximum = options.site_constraints.max_ground_tiles if options.site_constraints else None
            overrides = options.limits.model_dump(exclude_unset=True)
            values["limits"] = ConstructionLimits.for_site(maximum, overrides)
            values["estimated_limits"] = {"tokens", "seconds"} - overrides.keys()
            draft = Draft(**values, id=ident, construction_workflow=True, stage=development.RESOLVE)
            label = options.location_function or "Infer location function"
            message = f"Develop {label.replace('_', ' ')} · {options.difficulty.replace('_', ' ')}"
            draft.timeline.append(entry("user", f"{message}\n{options.brief}" if options.brief else message))
            return self.launch(draft)
        if len(options.brief.strip()) < 3:
            raise ValueError("Describe the existing location and the changes you want.")
        if semantic and options.target and not options.target.preserve_architecture:
            raise SpatialError("tradeoff", "This planner cannot safely replace an imported building's architecture.")
        stage = ("redevelop" if options.target else "program") if semantic else "concept"
        if not (options.content_id or options.target):
            stage = "intent"
        draft = Draft(**options.model_dump(), id=uuid4().hex, sources=sources, stage=stage, semantic=semantic)
        draft.timeline.append(entry("user", draft.brief))
        return self.launch(draft)

    def launch(self, draft):
        enforce_reference_policy(draft)
        run = Run(draft.stage)
        draft.status = "running"
        draft.last_work = None
        self.store(draft)
        self.runs[draft.id] = run
        run.task = asyncio.create_task(self.execute(draft, run))
        return self.status(draft.id, draft)

    def status(self, ident, draft=None):
        draft = draft if draft is not None else self.load(ident)
        result = draft.summary()
        if draft.status == "running" and (run := self.runs.get(ident)):
            result["work"] = run.report().model_dump()
        return result

    def resume(self, ident, request):
        draft = self.check(ident, request.version)
        if scope_issue := next((issue for issue in draft.issues if issue["code"] == "population_scope"), None):
            raise SpatialError("population_scope", scope_issue["message"])
        if draft.construction_workflow and any(issue["code"] == "budget" for issue in draft.issues):
            self.reset_budget(draft)
        # Retain the exact drawing on drafts paused in the old sketch loop or awaiting placement.
        if draft.stage == "architectural_sketch" or (draft.stage == development.BRIEF and draft.workspace):
            if draft.workspace:
                draft.sketch_revision = draft.workspace.revision
                draft.stage = development.DETAIL
            else:
                draft.stage = development.DECISIONS if draft.grammar else development.GRAMMAR
            draft.decision = None
            draft.issues = []
        elif draft.stage == "architectural_premise":
            draft.stage = development.DECISIONS if draft.grammar else development.GRAMMAR
            draft.decision = None
        if draft.stage == "fit_existing" and draft.room_choices:
            raise SpatialError("scope", "Choose an area for each room with alternatives before fitting furnishings.")
        if request.accept_fixtures:
            rooms = draft.fixture_choices()
            if not rooms:
                raise SpatialError("arrangement", "This draft has no compact furnishing options awaiting approval.")
            draft.fixture_rooms = sorted(set(draft.fixture_rooms) | set(rooms))
            if draft.pending_program is not None:
                draft.stage = "fit_program"
            else:
                draft.pending_fit = rooms
                draft.stage = "fit_existing"
            draft.issues = []
            draft.timeline.append(entry("user", f"Try compact furnishings for {', '.join(rooms)}."))
        elif draft.stage == "fit_attention":
            raise SpatialError("arrangement", "Reassign or revise the rooms that did not fit, or approve a compact alternative if offered.")
        revalidating = draft.status == "ready"
        if revalidating:
            draft.stage = "compile"
            draft.validated_data = None
            draft.evidence = []
        if request.limits:
            draft.estimated_limits.difference_update(request.limits.model_fields_set)
            draft.limits = (Limits(**(draft.limits.model_dump() | request.limits.model_dump(exclude_unset=True)))
                            if draft.construction_workflow else request.limits)
        if draft.stage == "fit_existing" and (
            not draft.issues or draft.issues[0]["code"] in {"budget", "manual"}
        ):
            self.reset_budget(draft)
        draft.attempts = 0
        if draft.decision and draft.status == "failed":
            draft.decision.failures = []
        if not draft.construction_workflow or revalidating:
            draft.native_repairs = draft.repairs = draft.backtracks = 0
        elif any(issue["code"] == "construction_review" for issue in draft.issues):
            draft.native_repairs = draft.repairs = draft.backtracks = 0
            # A completed verdict needs the requested edits, not a new vote on the same images.
            if draft.stage == development.REVIEW and (stage := development.correction_stage(draft.review_findings)):
                draft.stage = stage
                draft.repairs = 1
                draft.decision = None
        return self.launch(draft)

    def pin_room(self, ident, request):
        draft = self.check(ident, request.version)
        if draft.construction_workflow:
            raise SpatialError("scope", "Use the construction conversation to revise space boundaries.")
        if not draft.target or not draft.semantic or not draft.architecture or not request.focus.bounds:
            raise ValueError("Select an area in an existing building draft before assigning a room.")
        room = next((room for room in draft.rooms if room.name == request.room), None)
        if room is None:
            raise ValueError("That room is not assigned in this draft.")
        bounds = request.focus.bounds
        target = draft.target
        if (request.focus.z != target.z or not target.bounds[0] <= bounds[0] <= bounds[2] <= target.bounds[2]
                or not target.bounds[1] <= bounds[1] <= bounds[3] <= target.bounds[3]):
            raise SpatialError("scope", "Pin the room within the original renovation area.")
        current, _ = source_scene(self.repo, draft, use_revision=False)
        survey = Sketch(self.repo, current.base, current.protected, imported_scope(draft.target, current))
        selected = next((option for option in draft.room_choices.get(room.name, [])
                         if option.seed == request.surveyed_seed and option.bounds == bounds), None)
        if request.surveyed_seed and not selected:
            raise SpatialError("scope", "This surveyed option is not part of the current room plan.")
        assignment = (planner.ExistingRoom(room=room, seed=selected.seed, bounds=bounds) if selected
                      else planner.selected_room(survey, room, request.focus))
        draft.revision_focus = request.focus
        draft.revision_scope = None
        item = planner.RoomAssignment(room=room, seed=assignment.seed, bounds=assignment.bounds, replaces=room.name)
        assign_imported_rooms(self.repo, draft, [item], lambda: False, pin=request)
        if selected:
            draft.room_reasons[room.name] = selected.reason
        draft.status, draft.stage = "paused", "fit_existing"
        draft.fit_issues = [issue for issue in draft.fit_issues if issue.get("region") != room.name]
        draft.issues = draft.evidence = []
        draft.validated_data = None
        draft.revision = f"Use the user-selected area for {room.name} without changing its function."
        draft.turn = None
        preview_furnishings(self.repo, draft, lambda: False)
        view = self.snapshot(draft, "Show pinned room", scope=(request.focus.z, request.focus.bounds))
        draft.timeline.append(entry("activity", f"Pinned {room.name} to the selected area. Fit furnishings when ready.",
                                    view=view, details=draft.fit_preview))
        self.store(draft)
        return draft.summary()

    def revise(self, ident, request):
        draft = self.check(ident, request.version)
        draft.timeline.append(entry("user", request.instructions))
        self.prepare_revision(draft, request.instructions)
        return self.launch(draft)

    def send(self, ident, request):
        draft = self.check(ident, request.version)
        message = request.message.strip()
        if len(message) < 3:
            raise ValueError("Write a message before sending.")
        view = self.view(draft, request.checkpoint) if request.checkpoint is not None else None
        if focus := request.focus:
            if focus.z not in (view.floors if view else draft.levels()):
                raise ValueError("The selected floor is not part of this design.")
            if focus.bounds and (focus.bounds[0] > focus.bounds[2] or focus.bounds[1] > focus.bounds[3]):
                raise ValueError("The selected area has invalid bounds.")
        if view and not focus:
            raise ValueError("Open a floor of the checkpoint before asking a question about it.")
        context = None
        if focus:
            base = "Checkpoint" if view else "Working draft"
            space = next((space for space in (view.spaces if view else draft.spaces())
                          if space.z == focus.z and space.bounds == focus.bounds), None)
            context = f"{base} / Floor {focus.z}"
            if space:
                context += f" / {space.name.replace('_', ' ')}"
            elif focus.bounds:
                x1, y1, x2, y2 = focus.bounds
                context += f" / {x2 - x1 + 1} x {y2 - y1 + 1} selection"
        draft.timeline.append(entry("user", message, context=context))
        if (request.checkpoint is None and draft.stage in {"intent", development.INFER}
                and any(issue["code"] == "brief" for issue in draft.issues)):
            self.prepare_revision(draft, message)
        else:
            if draft.turn is None:
                draft.turn = Turn(message=message, stage=draft.stage, status=draft.status,
                                  budget_origin=draft.budget_origin, focus=focus, checkpoint=request.checkpoint)
            else:
                draft.turn.message = message
                draft.turn.focus = focus
                draft.turn.checkpoint = request.checkpoint
            draft.stage = "conversation"
            if draft.semantic or draft.construction_workflow:
                self.reset_budget(draft)
        return self.launch(draft)

    @staticmethod
    def reset_budget(draft):
        draft.budget_origin = draft.usage_totals()

    def prepare_revision(self, draft, instructions, *, reset_budget=True, focus=None):
        draft.reference_policy = draft.reference_policy.restrict(instructions)
        if draft.construction_workflow:
            if reset_budget:
                self.reset_budget(draft)
            draft.revision = instructions
            draft.revision_focus = focus
            draft.construction_scope = None
            if draft.construction_plan:
                if focus:
                    site = development.construct(self.repo, draft)
                    draft.construction_scope = development.construction_scope(site, focus)
                draft.stage = development.REVISE
            else:
                draft.property_program = draft.style_study = draft.grammar = draft.exploration = None
                draft.architectural_choice = None
                draft.reconsidered = draft.sketch_revision = None
                if draft.drawing or draft.workspace or isinstance(draft.direction, drawing_workspace.ArchitecturalBrief):
                    draft.drawing = draft.direction = draft.workspace = None
                # A changed brief invalidates candidates from the previous comparison.
                if draft.studio is not None:
                    draft.studio = development.Studio()
                draft.stage = development.RESOLVE if not draft.functional_program else development.ARCHITECTURE
            draft.issues = []
            draft.review_findings = []
            draft.revision_log = []
            draft.baseline = None
            draft.revision_route = None
            draft.decision = None
            draft.native_repairs = draft.repairs = draft.backtracks = draft.attempts = 0
            return
        draft.pending_program = None
        draft.fixture_rooms = []
        if draft.architecture is None:
            brief = f"{draft.brief}\nClarification: {instructions}"
            if len(brief) > 5000:
                raise ValueError("The combined brief is too long. Start a fresh draft with a shorter brief.")
            draft.brief = brief
            draft.stage = ("redevelop" if draft.target else "program" if draft.semantic else "concept") if (
                draft.content_id or draft.target
            ) else "intent"
            draft.attempts = 0
            draft.issues = []
            return
        draft.revision = instructions
        draft.revision_focus = focus
        draft.revision_scope = None
        draft.edit_regions = []
        if draft.semantic:
            if reset_budget:
                self.reset_budget(draft)
            draft.stage = "local_edit"
        else:
            draft.stage = "revision"
        draft.evidence = []
        draft.validated_data = None
        draft.repairs = draft.attempts = 0
        draft.issues = draft.findings = []

    def answer(self, draft, reply):
        turn = draft.turn
        if (turn is None or bool(reply.answer and reply.answer.strip()) == bool(reply.change and reply.change.strip())):
            raise SpatialError("design", "A reply must either answer the question or propose a map change.")
        draft.stage = turn.stage
        draft.turn = None
        if turn.checkpoint or (reply.answer and reply.answer.strip()):
            draft.status = turn.status
            draft.budget_origin = turn.budget_origin
            answer = reply.answer.strip() if reply.answer else (
                "This checkpoint is read-only. Return to the working draft to make that change.")
            context = next((item.context for item in reversed(draft.timeline) if item.kind == "user"), None)
            draft.timeline.append(entry("reply", answer, context=context if turn.checkpoint else None))
            return
        self.prepare_revision(draft, reply.change.strip(), reset_budget=False, focus=turn.focus)

    def snapshot(self, draft, label, *, scope=None, site=None):
        levels = draft.levels()
        if not levels:
            return None
        with self.repo.lock:
            if draft.construction_workflow:
                if site is None:
                    site = development.construct(self.repo, draft)
                floors = {str(z): development.floor_preview(site, draft, z) for z in levels}
            else:
                sketch, _ = source_scene(self.repo, draft, use_revision=False)
                floors = {str(z): draft_floor(self.repo, draft, sketch, z) for z in levels}
        return self.views.add(draft, floors, label, scope=scope)

    def stage_entry(self, draft, stage):
        if stage == "intent" and draft.target:
            target = draft.target
            view = self.snapshot(draft, "Show editing area", scope=(target.z, target.bounds))
            note = ("I’ll survey the supported floor before proposing changes, and keep the shell unchanged."
                    if target.whole_floor and target.preserve_architecture else
                    "I’ll keep the existing architecture and everything outside this area unchanged."
                    if target.preserve_architecture else "I’ll keep everything outside this area unchanged.")
            draft.timeline.append(entry("activity", f"I found {target.id.replace('_', ' ')}. {note}", view=view))
        elif stage in {"program", "redevelop", "fit_existing", "architecture", "furnishing", "storytelling", "gameplay"}:
            count = len(draft.architecture.regions)
            stations = len(draft.compositions)
            workgroups = f"{stations} workgroup{'s' if stations != 1 else ''}"
            furnished = [space.name.replace("_", " ") for space in draft.spaces() if space.workgroups]
            furnished_summary = f"Fitted workspaces: {', '.join(furnished)}." if furnished else "No workspaces fitted."
            messages = {
                "program": f"Mapped {count} spaces. {furnished_summary}",
                "redevelop": f"Assigned {count} spaces in the existing shell. "
                            "Review the layout on the map, then fit furnishings or ask for a correction.",
                "fit_existing": furnished_summary,
                "architecture": f"I laid out {count} areas and checked access between them.",
                "furnishing": f"The draft now has {workgroups}.",
                "storytelling": "I added environmental details to the draft.",
                "gameplay": "I added gameplay placements to the draft.",
            }
            if stage == "storytelling" and not (draft.storytelling or draft.damage):
                return
            if stage == "gameplay" and not draft.gameplay:
                return
            label = {"redevelop": "Review room assignments", "fit_existing": "Show furnished rooms",
                     "program": "Show fitted layout", "architecture": "Show fitted layout"}.get(stage, "Show changes")
            scope = (draft.target.z, draft.target.bounds) if stage == "redevelop" else None
            view = self.snapshot(draft, label, scope=scope)
            details = []
            failed = stage == "fit_existing" and bool(draft.fit_issues)
            if stage == "redevelop":
                details = draft.fit_preview
                if draft.room_choices:
                    messages[stage] += " Choose an area for each room with alternatives before fitting."
            elif stage == "fit_existing":
                details = describe_furnishings(draft.compositions, draft.fit_issues)
                if failed:
                    messages[stage] += " Some rooms did not fit. Select a different space or revise the room requirements."
                    if draft.fixture_choices():
                        messages[stage] += " You can also approve compact furnishings for the listed rooms."
            elif stage == "program":
                if draft.shell_source:
                    messages[stage] += f" Reused the shell of {draft.shell_source.replace('_', ' ')}."
                else:
                    messages[stage] += " Generated a shell; no eligible authored shell fit."
                details = [*draft.shell_rejections, *describe_furnishings(draft.compositions, ())]
            draft.timeline.append(entry("problem" if failed else "activity", messages[stage], view=view, details=details))

    def issue_view(self, draft, issue):
        names = {*issue.get("regions", ()), issue.get("region")}
        regions = [region for region in draft.architecture.regions if region.name in names] if draft.architecture else []
        if regions:
            z = regions[0].z
            cells = set().union(*(footprint(region) for region in regions if region.z == z))
            xs, ys = zip(*(point[:2] for point in cells))
            return self.snapshot(draft, "Show the affected area", scope=(z, (min(xs), min(ys), max(xs), max(ys))))
        previous = next((event.view for event in reversed(draft.timeline) if event.view), None)
        return previous.model_copy(update={"label": "Show last checkpoint"}) if previous else None

    def stop(self, ident):
        if run := self.runs.get(ident):
            run.stop()
        return self.status(ident)

    def discard(self, ident, version):
        draft = self.check(ident, version)
        self.views.discard(draft)
        self.path(ident).unlink()
        if capture := self.capture_path(draft):
            capture.unlink(missing_ok=True)
        return {"discarded": True}

    def view(self, draft, checkpoint):
        view = next((item.view for item in reversed(draft.timeline)
                     if item.view and (checkpoint is None or item.view.id == checkpoint)), None)
        if not view:
            raise ValueError("This map checkpoint is not part of the design.")
        return view

    def checkpoint_context(self, draft):
        turn = draft.turn
        view = self.view(draft, turn.checkpoint)
        focus = turn.focus
        floor = self.views.read(draft, view)[str(focus.z)]
        return checkpoint_scene(self.repo, floor, focus.z), {
            "brief": draft.brief,
            "references": [],
            "message": turn.message,
            "map_focus": focus.model_dump(),
            "read_only_checkpoint": view.label,
            "spaces": [space.model_dump() for space in view.spaces if space.z == focus.z],
        }

    def floor(self, ident, z, checkpoint=None):
        draft = self.load(ident)
        if checkpoint is not None or draft.status == "saved":
            view = self.view(draft, checkpoint)
            if z not in view.floors:
                raise ValueError("This map checkpoint has no preview for the selected floor.")
            return {**self.views.read(draft, view)[str(z)], "version": draft.version}
        if draft.construction_workflow:
            if draft.construction_plan is None:
                raise ValueError("No construction floor has been accepted yet.")
            with self.repo.lock:
                floor = development.floor_preview(development.construct(self.repo, draft), draft, z)
            return {**floor, "version": draft.version}
        sketch, _ = source_scene(self.repo, draft, use_revision=False)
        return {**draft_floor(self.repo, draft, sketch, z), "version": draft.version}

    def stock(self, ident, request):
        draft = self.check(ident, request.version)
        plan = draft.construction_plan
        if not plan or not draft.construction_workflow or draft.baseline:
            raise SpatialError("population", "Open a registered construction outside a revision trial.")
        overrides = {change.at: change.group for change in request.overrides}
        if len(overrides) != len(request.overrides):
            raise SpatialError("population", "Edit each stock target once.")
        with self.repo.lock:
            baseline = (Construction(self.repo, plan), draft.construction_scope) if draft.construction_scope else None
            site, report = stocking.stock_plan(self.repo, plan, room=request.room, overrides=overrides, revision=baseline)
            development.check_site(site, draft.site_constraints)
        if not request.apply:
            return report
        draft.construction_plan = site.plan
        draft.stock_report = {key: report[key] for key in ("conflicts", "reward_option")}
        draft.construction_revision += 1
        draft.native_capture_revision = draft.validated_data = draft.validated_output = None
        draft.evidence = []
        draft.decision = None
        draft.status = "paused"
        if draft.stage in {"compile", "done", development.REVIEW, development.PRESENT, development.POPULATE}:
            draft.stage = development.POPULATE if site.design_summary["missing"] else "compile"
        draft.issues = [issue for issue in draft.issues if issue.get("code") != "population"]
        draft.issues.extend({"code": "population", "message": message} for message in report["conflicts"])
        draft.timeline.append(entry("activity", "Updated stock. Revalidate before exporting native maps."))
        self.store(draft)
        return draft.summary()

    def manual(self, ident, request):
        draft = self.check(ident, request.version)
        if draft.construction_workflow:
            raise SpatialError("manual", "Use the design conversation to revise a construction plan.")
        sketch, _ = source_scene(self.repo, draft, use_revision=False)
        nested = {p for comp in draft.compositions for obj in comp.placed if obj.kind == "nested" for p, _ in obj.effect}
        for change in request.changes:
            fields = change.model_fields_set - {"at"}
            point = change.at
            if (not fields or point not in sketch.cells or point in nested
                    or (point in sketch.protected and point not in draft.protected_manual)):
                raise SpatialError("manual", f"Cannot edit draft cell {point}.")
            if sketch.allowed is not None and (point not in sketch.allowed
                                               or ("terrain" in fields and sketch.preserve_base)):
                raise SpatialError("manual", "Manual edits must respect the imported area and architecture protection.")
            if "terrain" in fields:
                sketch.asset("terrain", change.terrain)
            if "furniture" in fields and change.furniture is not None:
                sketch.asset("furniture", change.furniture)
        by_point = {change.at: change for change in draft.manual}
        for change in request.changes:
            if old := by_point.get(change.at):
                change = old.model_copy(update=change.model_dump(exclude_unset=True))
            by_point[change.at] = change
        draft.manual = list(by_point.values())
        draft.protected_manual = sorted(set(draft.protected_manual) | {change.at for change in request.changes})
        if draft.stage != "fit_attention":
            draft.status = "paused"
        draft.stage = "compile" if draft.stage in {"compile", "done"} else draft.stage
        draft.evidence = []
        draft.validated_data = None
        draft.issues = [{"code": "manual", "message": "Manual edits are protected; revalidate before saving."}]
        if draft.pending_fit:
            preview_furnishings(self.repo, draft, lambda: False)
        draft.timeline.append(entry("activity", "I kept your manual changes and protected those tiles.",
                                    view=self.snapshot(draft, "Show manual changes")))
        self.store(draft)
        return draft.summary()

    def unlock(self, ident, version):
        draft = self.check(ident, version)
        draft.protected_manual = []
        if draft.pending_fit:
            preview_furnishings(self.repo, draft, lambda: False)
            draft.timeline.append(entry("activity", "I refreshed the trial fit after unlocking direct edits.",
                                        view=self.snapshot(draft, "Show updated fit")))
        self.store(draft)
        return draft.summary()

    def prepare(self, draft):
        if draft.pending_fit or draft.fit_issues:
            raise SpatialError("arrangement", "Finish fitting the assigned rooms before validating.")
        with self.repo.lock:
            sketch, owners = source_scene(self.repo, draft, use_revision=False)
            if draft.target and draft.semantic and draft.architecture:
                sketch.check_routes(draft.architecture)
            check_population(self.repo, draft, sketch, (*draft.storytelling, *draft.gameplay), editable=False)
            return compile_draft(self.repo, draft, sketch, owners)

    def export(self, ident, version):
        draft = self.check(ident, version)
        if not draft.construction_plan:
            raise ValueError("This draft has no construction plan to export.")
        buffer = BytesIO()
        with ZipFile(buffer, "w", compression=ZIP_DEFLATED) as bundle:
            bundle.writestr("construction-plan.json", draft.construction_plan.model_dump_json(by_alias=True, indent=2))
            if draft.status == "ready":
                with self.repo.lock:
                    if not draft.validated_data or fingerprint(self.repo.root) != draft.validated_data:
                        raise ConflictError("Game data changed since validation. Revalidate before exporting.")
                    site = development.construct(self.repo, draft, final=True)
                    outputs = site.compile(draft.content_id)
                    if output_fingerprint(self.repo.root, outputs) != draft.validated_output:
                        raise ConflictError("The compiler no longer produces the validated files. Revalidate before exporting.")
                for path, (_, data) in outputs.items():
                    bundle.writestr(path.name, data)
                if capture := self.capture_path(draft):
                    bundle.write(capture, "native-capture.json")
                    if samples := json.loads(capture.read_bytes()).get("review_samples"):
                        bundle.writestr("review-samples.json", json.dumps(samples, indent=2))
                report = draft.review_report()
                bundle.writestr("validation.json", json.dumps(report, indent=2))
                bundle.writestr("validation.txt", "\n".join([
                    "Evaluation bundle. Production placement requires separate integration.", *draft.evidence,
                    *("Blocked: " + reason for reason in report["blockers"]),
                    *("Warning: " + reason for reason in report["warnings"]), "",
                ]))
        return draft.content_id, buffer.getvalue()

    def baseline_path(self, draft):
        return self.directory / "native" / f"{draft.id}-{draft.baseline.revision}.json"

    def capture_path(self, draft):
        revision = draft.native_capture_revision
        if draft.construction_plan is not None and revision == draft.construction_revision:
            return self.directory / "native" / f"{draft.id}-{revision}.json"
        return None

    def native_capture(self, ident, revision):
        draft = self.load(ident)
        capture = self.capture_path(draft)
        if capture is None or revision != draft.native_capture_revision:
            raise ValueError("This construction revision has no current native capture.")
        try:
            return capture.read_bytes()
        except FileNotFoundError as error:
            raise ValueError("The native capture is missing. Revalidate the construction to regenerate it.") from error

    def store_capture(self, draft, result):
        if result is None:
            raise SpatialError("native_content", "Native validation returned no generated map capture.")
        revision = draft.construction_revision
        path = self.directory / "native" / f"{draft.id}-{revision}.json"
        path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
        staged = _stage(path, json.dumps(result, ensure_ascii=False).encode())
        try:
            staged.replace(path)
        finally:
            staged.unlink(missing_ok=True)
        draft.native_capture_revision = revision

    def render_floors(self, draft, bounds, *, budget, capture=None, origin=(0, 0, 0), crop=None, remaining=None,
                      overlays=()):
        if capture is None:
            with self.repo.lock:
                site = development.construct(self.repo, draft)
                levels = bounds if crop is None else (crop[0],)
                source = {z: development.floor_preview(site, draft, z) for z in levels}
        else:
            source = capture
        return render_floor_images(self.repo.root, source, bounds, port=self.render_port, origin=origin,
                                   crop=crop, remaining=remaining or budget.remaining, overlays=overlays)

    async def sample_construction(self, outputs, seed, budget, **selection):
        return await asyncio.wait_for(
            engine_preview.preview_draft(self.repo, outputs, seed, engine=self.room_library.engine, **selection),
            timeout=budget.remaining(),
        )

    async def preview_area(self, draft, query, budget, render):
        if not draft.pending_areas or query.space not in draft.pending_areas[0]:
            raise ValueError("Select an active space.")

        def compile_area():
            plan = (development.compose_area(self.repo, draft, query.proposal) if query.proposal
                    else draft.construction_plan)
            site = Construction(self.repo, plan, restoring=True)
            (z, extent), = area_crops(site, [query.space], development.floor_extents(site))
            return site.compile(draft.content_id), z, extent

        outputs, z, extent = await asyncio.to_thread(compile_area)
        samples = await self.sample_construction(outputs, query.seed, budget, extent=extent, level=z)
        image = await asyncio.to_thread(render, z, engine_preview.draft_floors(samples)[z], extent)
        image.source = f"Engine preview of {query.space}, seed {query.seed}"
        return image

    async def render_assembled(self, draft, bounds, budget, *, crops=()):
        def compile_plan():
            return development.construct(self.repo, draft).compile(draft.content_id)
        outputs = await asyncio.to_thread(compile_plan)
        samples = await self.sample_construction(outputs, 11, budget)
        floors = engine_preview.draft_floors(samples)
        images = []
        for crop in crops or (None,):
            images.extend(await asyncio.to_thread(
                render_floor_images, self.repo.root, floors, bounds,
                port=self.render_port, remaining=budget.remaining, crop=crop,
            ))
        for image in images:
            image.source = "Engine preview, seed 11"
        return images

    async def validate_construction(self, draft, cancelled, budget, run):
        def compile_plan():
            with self.repo.lock:
                data_hash = fingerprint(self.repo.root)
                site = development.construct(self.repo, draft, final=True)
                return site, site.compile(draft.content_id), data_hash

        site, outputs, data_hash = await asyncio.to_thread(compile_plan)
        # Reconsidering a finding without editing the plan should not reroll the sample.
        capture_path = self.capture_path(draft)
        if (draft.review_findings and capture_path and capture_path.is_file()
                and draft.validated_data == data_hash
                and draft.validated_output == output_fingerprint(self.repo.root, outputs)):
            run.update("Reusing the validated sample for the unchanged construction")
            return outputs, data_hash, draft.evidence, json.loads(capture_path.read_bytes())
        run.update("Checking the isolated evaluation location", done="Compiled the construction plan.")
        if self.validate:
            validated, evidence, capture = await asyncio.to_thread(self.validate, self.repo, draft, outputs, cancelled)
            if validated != data_hash:
                raise ConflictError("Game data changed after compilation. Revalidate the draft.")
        else:
            run.update("Checking static registration and references")
            await asyncio.to_thread(static_registration, self.repo.root, draft.content_id, outputs,
                                    cancelled, budget.remaining)
            captures = []
            for seed, rotation in ((11, 0), (29, 0), (11, 90), (11, 180), (11, 270)):
                if cancelled():
                    raise InterruptedError("Generation cancelled.")
                run.update(f"Checking content-only engine sample at seed {seed}, {rotation}°")
                try:
                    samples = await self.sample_construction(outputs, seed, budget, rotation=rotation)
                    captures.append(engine_preview.draft_capture(samples))
                except ConflictError:
                    raise
                except ValueError as error:
                    raise SpatialError("native_content", str(error)) from error
            evidence, capture = site.validate_native(draft.content_id, outputs, samples=captures)
            evidence.insert(0, "Static registration and references passed.")
            evidence.extend(sorted({warning for c in captures for warning in c["warnings"]}))
        if await asyncio.to_thread(fingerprint, self.repo.root) != data_hash:
            raise ConflictError("Game data changed after compilation. Revalidate the draft.")
        return outputs, data_hash, evidence, capture

    def save(self, ident, request):
        draft = self.check(ident, request.version)
        if draft.construction_workflow:
            raise ValueError("Export the construction bundle. Production registration is a separate step.")
        if draft.status != "ready" or not draft.validated_data:
            raise ValueError("Run isolated static and native validation successfully before saving.")
        if draft.target and not request.confirm_source:
            raise ValueError("Confirm saving the redevelopment back to the original location.")
        with self.repo.lock:
            if fingerprint(self.repo.root) != draft.validated_data:
                raise ConflictError("Game data changed since validation. Revalidate before saving.")
            outputs = self.prepare(draft)
            if output_fingerprint(self.repo.root, outputs) != draft.validated_output:
                raise ConflictError("The compiler no longer produces the validated files. Revalidate before saving.")
            view = next((item.view for item in reversed(draft.timeline) if item.view), None)
            if view is None:
                view = self.snapshot(draft, "Show saved map")
            self.repo._write(outputs)
            self.repo.refresh()
        draft.status = "saved"
        draft.timeline.append(entry("result", "Saved to game data.", view=view))
        self.store(draft)
        return draft.summary()

    async def shutdown(self):
        for run in self.runs.values():
            run.stop()
        await asyncio.gather(*(run.task for run in self.runs.values()))
        await self.room_library.engine.close()

    async def execute(self, draft, run):
        cancelled = run.cancelled.is_set
        totals = draft.usage_totals()
        checkpoint = draft
        stage_totals = draft.stage_usage.copy()

        def usage(budget):
            checkpoint.calls = totals.calls + budget.calls
            checkpoint.input_tokens = totals.input + budget.input
            checkpoint.output_tokens = totals.output + budget.output
            checkpoint.seconds = totals.seconds + time.monotonic() - budget.started
            checkpoint.unreported_tokens = totals.reserved + budget.unreported
            if draft.construction_workflow:
                checkpoint.stage_usage = stage_totals.copy()
                for stage, current in budget.stage_usage.items():
                    previous = stage_totals.get(stage, StageUsage())
                    checkpoint.stage_usage[stage] = StageUsage(
                        calls=previous.calls + current.calls,
                        input_tokens=previous.input_tokens + current.input_tokens,
                        output_tokens=previous.output_tokens + current.output_tokens,
                        cached_input_tokens=previous.cached_input_tokens + current.cached_input_tokens,
                        cache_write_tokens=previous.cache_write_tokens + current.cache_write_tokens,
                        peak_input_tokens=max(previous.peak_input_tokens, current.peak_input_tokens),
                        estimated_input_by_component={
                            key: previous.estimated_input_by_component.get(key, 0)
                            + current.estimated_input_by_component.get(key, 0)
                            for key in previous.estimated_input_by_component.keys() | current.estimated_input_by_component.keys()
                        },
                        model_seconds=round(previous.model_seconds + current.model_seconds, 2),
                        lookups=previous.lookups + current.lookups,
                        rejections=previous.rejections + current.rejections,
                        recent_failures=[*previous.recent_failures, *current.recent_failures][-4:],
                    )
            self.store(checkpoint)
            draft.version = checkpoint.version

        limits = draft.limits
        spent = totals.since(draft.budget_origin) if draft.semantic or draft.construction_workflow else UsageTotals()
        if draft.semantic:
            limits = Limits(calls=min(limits.calls, 8), tokens=min(limits.tokens, 30_000),
                            seconds=min(limits.seconds, 300))
        budget = Budget(limits, usage, spent, semantic=draft.semantic,
                        construction=draft.construction_workflow, progress=run.update)

        answered = False
        try:
            async with AsyncExitStack() as stack:
                run_decision = None
                history = None
                rejected = None
                rejected_layout = None
                review_images = None
                while True:
                    budget.stage = draft.stage
                    if cancelled():
                        raise InterruptedError("Generation cancelled.")
                    if budget.remaining() <= 0:
                        raise budget.exhausted("time")
                    if draft.stage == development.RESOLVE:
                        run.update(development.ACTIONS[draft.stage], stage=draft.stage)
                        if draft.location_function:
                            self.repo.design.resolve(draft.location_function, draft.difficulty,
                                                     include_encounters=draft.include_encounters)
                            draft.stage = development.PROPERTY
                        else:
                            draft.stage = development.INFER
                        usage(budget)
                        continue
                    if draft.stage in {"fit_existing", "fit_program"}:
                        fitting = draft.stage
                        run.update("Fitting rooms to the approved layout", stage=fitting)
                        candidate = draft.model_copy(deep=True)
                        stopped = lambda: cancelled() or budget.remaining() <= 0
                        if fitting == "fit_existing":
                            await asyncio.to_thread(fit_existing_rooms, self.repo, candidate, stopped)
                        else:
                            if candidate.pending_program is None:
                                raise SpatialError("program", "The approved room program is missing. Revise the draft.")
                            await asyncio.to_thread(fit_program, self.repo, candidate, candidate.pending_program, stopped)
                        if cancelled():
                            raise InterruptedError("Generation cancelled.")
                        if budget.remaining() <= 0:
                            raise TimeoutError
                        if fitting == "fit_existing" or candidate.stage != "fit_attention":
                            await asyncio.to_thread(self.stage_entry, candidate,
                                                    "fit_existing" if fitting == "fit_existing" else "program")
                        if cancelled():
                            raise InterruptedError("Generation cancelled.")
                        draft = checkpoint = candidate
                        usage(budget)
                        if draft.stage == "fit_attention":
                            break
                        continue
                    if draft.stage == "compile":
                        try:
                            run.update("Compiling a candidate without writing game data", stage="compile")
                            stopped = lambda: cancelled() or budget.remaining() <= 0
                            if draft.construction_workflow:
                                outputs, data_hash, evidence, capture = await self.validate_construction(
                                    draft, stopped, budget, run,
                                )
                            else:
                                outputs = await asyncio.to_thread(self.prepare, draft)
                                check = self.validate or validate_draft
                                run.update("Checking the compiled candidate", done="Compiled the candidate map.")
                                options = {} if self.validate else {"remaining": budget.remaining, "progress": run.update}
                                data_hash, evidence = await asyncio.to_thread(check, self.repo, draft, outputs, stopped,
                                                                             **options)
                        except SpatialError as error:
                            recoverable = {"static_content", "native_content", "compile"}
                            if draft.construction_workflow:
                                if draft.baseline and error.issue["code"] in recoverable:
                                    development.finish_trial(draft, False, error.issue["message"])
                                    usage(budget)
                                    continue
                                if (error.issue["code"] not in recoverable
                                        or draft.native_repairs >= development.MAX_REVIEW_CORRECTIONS):
                                    raise
                                draft.issues = [error.issue]
                                draft.timeline.append(entry(
                                    "activity", "Native validation found an issue.", details=[error.issue["message"]],
                                ))
                                draft.native_repairs += 1
                                draft.stage = (development.FURNISH if error.issue["code"] == "compile"
                                               else development.ARCHITECTURE)
                                usage(budget)
                                continue
                            if (draft.semantic or draft.repairs >= 2 or error.issue["code"] not in recoverable
                                    or (run_decision is None and not os.environ.get("OPENAI_API_KEY"))):
                                raise
                            draft.issues = [error.issue]
                            restart_design(draft, "furnishing" if draft.target or error.issue["code"] == "compile"
                                           else "architecture")
                            usage(budget)
                            continue
                        if cancelled():
                            raise InterruptedError("Generation cancelled.")
                        if budget.remaining() <= 0:
                            raise TimeoutError
                        if draft.construction_workflow:
                            await asyncio.to_thread(self.store_capture, draft, capture)
                            draft.validated_data, draft.evidence = data_hash, evidence
                            draft.validated_output = output_fingerprint(self.repo.root, outputs)
                            draft.stage = development.REVIEW
                            review_images = None
                            draft.issues = []
                            usage(budget)
                            continue
                    if draft.stage in {"compile", development.PRESENT}:
                        capture = self.capture_path(draft)
                        if draft.construction_workflow and not (capture and capture.is_file()):
                            draft.stage = "compile"
                            continue
                        has_view = any(event.view for event in draft.timeline)
                        if draft.revision_log and draft.revision_log[-1].outcome == "abandoned":
                            has_view = False
                        if draft is not checkpoint or not has_view:
                            view = await asyncio.to_thread(self.snapshot, draft, "Show validated changes")
                        else:
                            view = None
                        if cancelled():
                            raise InterruptedError("Generation cancelled.")
                        if budget.remaining() <= 0:
                            raise TimeoutError
                        if blockers := draft.review_report()["blockers"]:
                            raise SpatialError("construction_review", "; ".join(blockers))
                        draft.status, draft.stage = "ready", "done"
                        draft.revision_focus = None
                        if draft.construction_workflow:
                            draft.construction_scope = None
                            draft.revision = None
                            draft.revision_route = None
                        else:
                            draft.validated_data, draft.evidence = data_hash, evidence
                            draft.validated_output = output_fingerprint(self.repo.root, outputs)
                        draft.issues = []
                        if draft is not checkpoint:
                            names = sorted({room.name for room in draft.rooms if
                                            [part for part in draft.compositions if part.spec.region == room.name] !=
                                            [part for part in checkpoint.compositions if part.spec.region == room.name]
                                            or draft.room_masks.get(room.name) != checkpoint.room_masks.get(room.name)})
                            if names:
                                added = {room.name for room in draft.rooms} - {room.name for room in checkpoint.rooms}
                                label = "Assigned and furnished" if set(names) <= added else "Updated workspaces in"
                                draft.timeline.append(entry("activity", f"{label}: {', '.join(names)}.", view=view))
                                view = None
                        result = ("Native validation and visual review are complete. The location is ready to export."
                                  if draft.construction_workflow else
                                  "The draft passed validation. Nothing has been saved to the game.")
                        details = [*draft.evidence, *(finding.issue for finding in draft.review_findings)]
                        if capture and (samples := json.loads(capture.read_bytes()).get("review_samples")):
                            details.extend(sample_summary(samples))
                        draft.timeline.append(entry("result", result, view=view, details=details))
                        run.update("Validation passed", done="Validated the candidate without saving to game data.")
                        checkpoint = draft
                        break
                    stage = draft.stage
                    capture = self.capture_path(draft)
                    if stage == development.REVIEW and not (capture and capture.is_file()):
                        draft.stage = "compile"
                        continue
                    run.update(development.ACTIONS.get(stage, "Reading the construction draft") if draft.construction_workflow else
                               "Checking where authored room templates fit" if stage == "redevelop" else
                               "Surveying existing floor plates and doors" if draft.target and not (
                                   draft.turn and draft.turn.checkpoint) else "Reading the map and design constraints",
                               stage=stage)
                    if run_decision is None:
                        if draft.construction_workflow and not self.validate and self.provider is designer.provider:
                            run.update("Checking native preview availability")
                            await asyncio.wait_for(self.room_library.engine.preflight(), budget.remaining())
                        run_decision = await stack.enter_async_context(self.provider())
                    proposal = None
                    candidate = None
                    site = None
                    try:
                        if stage == "conversation" and draft.turn and draft.turn.checkpoint:
                            sketch, context = await asyncio.to_thread(self.checkpoint_context, draft)
                            if draft.construction_workflow:
                                context["construction_workflow"] = True
                                context["include_encounters"] = draft.include_encounters
                        elif draft.construction_workflow:
                            if stage != "conversation" and (draft.decision is None or draft.decision.stage != stage):
                                draft.decision = development.DecisionState(stage=stage)
                            sketch, context = await asyncio.to_thread(development.context, self.repo, draft)
                            if stage != "conversation":
                                # A checkpoint belongs to just one decision, even for consecutive sketches.
                                if history is None or history.checkpoint is not draft.decision:
                                    from .ai.decision import DecisionHistory

                                    history = DecisionHistory(draft.decision)
                                context["_history"] = history
                                if history.images and ("_sketch_renders" in context or "_drawing_render" in context):
                                    # A rejected edit never modifies the accepted drawing.
                                    context.pop("_sketch_renders", None)
                                    context.pop("_drawing_render", None)
                                    context["_floor_images"] = history.images
                            if stage in {*development.DRAWING_STAGES, development.PROGRAM,
                                         development.ARCHITECTURE, development.FURNISH, development.SCENE}:
                                context["_reference_engine"] = self.room_library.engine
                                context["_render_reference"] = lambda z, floor, extent: render_floor_images(
                                    self.repo.root, {z: floor}, {z: extent}, port=self.render_port,
                                    remaining=budget.remaining, crop=(z, extent),
                                )[0]
                            if "_sketch_renders" in context:
                                run.update("Rendering all three architectural alternatives")
                                await render_alternatives(self.repo, context, budget, self.render_port)
                            if "_drawing_render" in context:
                                run.update("Rendering the architecture")
                                await render_drawing(self.repo, context, budget, self.render_port)
                            if stage == development.CRITIQUE:
                                run.update("Rendering architectural studies")
                                for number, trial, bounds, images in context.pop("_render_studies"):
                                    context["_floor_images"].extend(images)
                                    rendered = await asyncio.to_thread(self.render_floors, trial, bounds, budget=budget)
                                    for image in rendered:
                                        image.source = f"study {number} game rendering"
                                    context["_floor_images"].extend(rendered)
                            if "local_region" not in context and (stage == development.SCENE or (
                                stage == development.FURNISH and (draft.drawing or draft.functional_program
                                and draft.functional_program.study)
                            )):
                                bounds = context["floor_bounds"]
                                focus = context.get("develop_only")
                                crops = list(area_crops(context["_site"], focus, bounds)) if focus else []
                                if crops or review_images is None:
                                    run.update("Rendering the assembled property")
                                    display = context.get("_display_draft", draft)
                                    if self.validate:
                                        rendered = []
                                        for crop in crops or (None,):
                                            rendered.extend(await asyncio.to_thread(
                                                self.render_floors, display, bounds, budget=budget, crop=crop,
                                            ))
                                    else:
                                        rendered = await self.render_assembled(display, bounds, budget, crops=crops)
                                    if not crops:
                                        review_images = rendered
                                context["_floor_images"] = rendered if crops else review_images
                                if "_check_area" in context:
                                    async def preview_area(query):
                                        display = draft if query.proposal else context.get("_display_draft", draft)
                                        return await self.preview_area(display, query, budget, context["_render_reference"])
                                    context["_preview_area"] = preview_area
                                    if draft.reference_policy.full_plans:
                                        async def room_example():
                                            # Keep reference images separate from the project's own renders.
                                            sample = {**context, "_floor_images": []}
                                            try:
                                                await asyncio.wait_for(
                                                    self.room_library.prepare(draft, sample, context["_render_reference"]),
                                                    timeout=min(20, budget.remaining()),
                                                )
                                            except TimeoutError:
                                                raise SpatialError("query", "Room example timed out.") from None
                                            return sample.get("example"), sample["_floor_images"]

                                        context["_room_example"] = room_example
                            if stage in {development.REVIEW, "conversation"} and draft.construction_plan:
                                bounds = context["floor_bounds"]
                                native = None
                                if capture and capture.is_file():
                                    native = json.loads(await asyncio.to_thread(capture.read_bytes))
                                    context["_native_capture"] = native
                                origin = tuple(native["generation"]["origin"]) if native else (0, 0, 0)

                                def render(crop=None, *, remaining=None, overlays=()):
                                    return self.render_floors(
                                        draft, bounds, budget=budget, capture=capture if native else None,
                                        origin=origin, crop=crop, remaining=remaining, overlays=overlays,
                                    )

                                context["_render_floors"] = render
                                if stage == development.REVIEW:
                                    if review_images is None:
                                        run.update("Rendering every generated floor for visual review")
                                        review_images = await asyncio.to_thread(render)
                                        if {image.z: image.bounds for image in review_images} != bounds:
                                            raise SpatialError("rendering", "The renderer did not return every complete floor.")
                                        if cancelled():
                                            raise InterruptedError("Generation cancelled.")
                                        run.update("Preparing the visual review", done="Rendered all occupied floors.")
                                    context["_floor_images"] = review_images
                                    if draft.baseline:
                                        path = self.baseline_path(draft)
                                        original = json.loads(await asyncio.to_thread(path.read_bytes))
                                        before = await asyncio.to_thread(
                                            self.render_floors, draft, draft.baseline.bounds, budget=budget,
                                            capture=path, origin=tuple(original["generation"]["origin"]),
                                        )
                                        for image in before:
                                            image.source = "original validated"
                                        context["_floor_images"] = [*review_images, *before]
                                        if development.correction_stage(draft.baseline.findings) == development.FURNISH:
                                            context["_compare_rooms"] = (before, review_images)
                                            baseline = Construction(self.repo, draft.baseline.plan, restoring=True)
                                            context["_before_contents"] = design_evidence.observed_contents(baseline, original)
                                    context["sampled_contents_by_space"] = await asyncio.to_thread(
                                        design_evidence.observed_contents, context["_site"], native,
                                    )
                                    context["generated_review"] = design_evidence.review_digest(
                                        native.get("review_samples"),
                                    )
                                    if draft.baseline:
                                        context["prior_generated_review"] = design_evidence.review_digest(
                                            original.get("review_samples"),
                                        )
                        else:
                            sketch, context = await asyncio.to_thread(prompt_context, self.repo, draft,
                                                                       lambda: cancelled() or budget.remaining() <= 0)
                        if stage == "redevelop" and not draft.floor_survey:
                            draft.floor_survey = context["existing_floor_plates"]
                            if not draft.floor_survey:
                                raise SpatialError("brief", "No usable floor plates were found in the current scope.")
                            if draft is checkpoint:
                                self.store(draft)
                        if rejected is not None and not draft.construction_workflow:
                            context["rejected_proposal"] = rejected.model_dump(
                                mode="json", by_alias=True,
                            )
                        if rejected_layout is not None:
                            try:
                                sketch, _ = await asyncio.to_thread(source_scene, self.repo, rejected_layout)
                            except SpatialError as error:
                                context["rejected_layout_issue"] = error.issue
                            else:
                                context["describe_area_reads"] = "rejected_layout"
                        if stage == "conversation":
                            model = Reply
                        elif stage == "revision":
                            model = Scope
                        elif draft.construction_workflow:
                            model = development.submission_model(draft)
                        else:
                            model = SEMANTIC_MODELS.get(stage) or MODELS[stage]
                        if model is development.SiteVerdict and "_busy_room" in context:
                            context["_review_crops"] = await render_review_crops(
                                context, context["_render_floors"], budget, cancelled,
                            )
                        context["_reference_policy"] = for_draft(draft)
                        run.update("Waiting for the designer")
                        run.request = asyncio.create_task(
                            self.decide(run_decision, self.repo, stage, model, context, sketch, budget))
                        try:
                            proposal = await asyncio.wait_for(run.request, max(0.01, budget.remaining()))
                        finally:
                            run.request = None
                        if isinstance(proposal, development.SiteReview):
                            # Keep the verdict even when the correction limit stops this run.
                            record = development.ReviewRecord(
                                calls=budget.calls, scope_notes=draft.decision.scope_notes, verdict=proposal,
                            )
                            draft.review_history = [*draft.review_history[-3:], record]
                        candidate = draft.model_copy(deep=True)
                        run.update("Checking the designer’s response" if stage == "conversation"
                                   else "Testing the proposal against the map")
                        if stage == "conversation":
                            self.answer(candidate, proposal)
                        elif draft.construction_workflow:
                            if isinstance(proposal, development.Edit):
                                proposal = development.edit_submission(self.repo, candidate, proposal)
                            site = await asyncio.to_thread(development.apply, self.repo, candidate, proposal)
                        else:
                            await asyncio.to_thread(stage_result, self.repo, candidate, proposal,
                                                    lambda: cancelled() or budget.remaining() <= 0)
                    except SpatialError as error:
                        code = error.issue["code"]
                        if code == "construction_review" and draft.construction_workflow:
                            if isinstance(proposal, (development.Review, development.SiteReview)):
                                draft.review_findings = proposal.findings
                            budget.decision_activity(failure=error.issue["message"])
                        if code in {"budget", "provider", "brief", "tradeoff", "review", "construction_review",
                                    "rendering", "population_scope"} or (
                            stage == "program" and code in planner.LAYOUT_BLOCKERS | planner.INCOMPLETE_FIT
                        ):
                            raise
                        rejected = proposal
                        rejected_layout = (
                            candidate if stage == "architecture" and candidate is not None
                            and candidate.architecture != draft.architecture else None
                        )
                        draft.issues = [error.issue]
                        draft.attempts += 1
                        stop_retrying = draft.attempts >= 3
                        if draft.construction_workflow and stage != "conversation":
                            decision = draft.decision
                            if draft.baseline:
                                draft.baseline.attempts += 1
                            if isinstance(proposal, model) or (
                                stage == development.POPULATE and isinstance(proposal, development.ConstructionPopulation)
                            ):
                                decision.rejected = proposal.model_dump(mode="json", by_alias=True, exclude_unset=True)
                            decision.issue = error.issue
                            message = error.issue["message"]
                            decision.failures = [*decision.failures[-5:], message]
                            budget.decision_activity(failure=message)
                            stop_retrying = decision.failures.count(message) >= 3 or draft.attempts >= 6
                        if draft.baseline and (draft.baseline.local_scope() or draft.baseline.attempts >= 2):
                            development.finish_trial(draft, False, message)
                            usage(budget)
                            continue
                        if (stage == development.ARCHITECTURE and draft.studio and draft.studio.layouts
                                and draft.construction_plan is None and stop_retrying):
                            # Preserve a validated option when experimentation stops making progress.
                            draft.studio.discarded.append(error.issue["message"])
                            draft.stage = development.CRITIQUE
                            draft.decision = None
                            draft.attempts = 0
                            draft.issues = []
                            run.update("Reviewing the viable studies after unsuccessful alternatives")
                            usage(budget)
                            continue
                        if draft is checkpoint:
                            usage(budget)
                        if stop_retrying:
                            raise
                        run.update("Revising a proposal that didn’t pass the checks",
                                   done="Rejected a proposal that did not pass the checks.")
                        continue
                    if cancelled():
                        raise InterruptedError("Generation cancelled.")
                    if candidate.construction_workflow:
                        previous_capture = None
                        if draft.baseline and not candidate.baseline:
                            # The chosen plan already has a matching validated render. Never reroll it.
                            if candidate.construction_revision != draft.construction_revision:
                                previous_capture = self.capture_path(draft)
                            elif candidate.construction_revision != draft.baseline.revision:
                                previous_capture = self.baseline_path(draft)
                            candidate.timeline.append(entry("activity", candidate.revision_log[-1].evidence))
                        elif candidate.construction_plan != draft.construction_plan:
                            previous_capture = self.capture_path(draft)
                            candidate.construction_revision += 1
                            candidate.native_capture_revision = None
                            candidate.validated_data = candidate.validated_output = None
                            candidate.evidence = []
                            review_images = None
                            label = {
                                development.ARCHITECTURE: "Accepted architecture",
                                development.CRITIQUE: "Selected architecture",
                                development.FURNISH: "Compared layouts" if draft.comparing else "Accepted furnishings",
                                development.POPULATE: "Accepted stock and population",
                                development.SCENE: "Accepted environmental details",
                            }[stage]
                            if candidate.baseline:
                                label = "Preview optional revision"
                            focus = candidate.revision_focus
                            scope = (focus.z, focus.bounds) if focus else None
                            view = await asyncio.to_thread(self.snapshot, candidate, f"View {label.lower()}",
                                                           scope=scope, site=site)
                            candidate.timeline.append(entry("activity", label, view=view))
                        if cancelled():
                            raise InterruptedError("Generation cancelled.")
                        # Retaining a trial can advance the active area without changing the plan.
                        if stage == development.FURNISH and candidate.pending_areas != draft.pending_areas:
                            review_images = None
                        if stage == development.OPTIONS and candidate.estimated_limits:
                            # All alternatives share the same ground parcels. Keep time and usage already spent.
                            count = len(candidate.exploration.ground_tiles())
                            fixed = candidate.limits.model_dump(exclude=candidate.estimated_limits)
                            budget.limits = candidate.limits = ConstructionLimits.for_site(count, fixed)
                            candidate.estimated_limits.clear()
                        draft = checkpoint = candidate
                        if stage == "conversation" and draft.status != "running":
                            answered = True
                            break
                        draft.decision = None
                        history = None
                        rejected = None
                        draft.attempts = 0
                        draft.issues = []
                        usage(budget)
                        if previous_capture and not draft.baseline:
                            previous_capture.unlink(missing_ok=True)
                        continue
                    if stage == "program" and candidate.stage == "fit_attention":
                        draft = checkpoint = candidate
                        break
                    layout_review = candidate.stage == "fit_existing" and stage in {"redevelop", "local_edit"}
                    partial_fit = candidate.stage == "fit_attention" and stage == "local_edit"
                    pending = not (layout_review or partial_fit) and draft.semantic and (
                        stage == "local_edit" or draft is not checkpoint
                    )
                    if not pending:
                        checkpoint_stage = "redevelop" if layout_review else "fit_existing" if partial_fit else stage
                        await asyncio.to_thread(self.stage_entry, candidate, checkpoint_stage)
                    if cancelled():
                        raise InterruptedError("Generation cancelled.")
                    draft = candidate
                    if stage == "semantic_review" and draft.stage == "local_edit":
                        run.update("Checking whether the missing work can fit",
                                   done="Review found gaps; checking whether they can be resolved within scope.")
                    elif stage in {"program", "redevelop", "architecture", "furnishing", "local_edit"}:
                        run.update("Preparing the next check", done=(
                            "Fitted a candidate revision; it has not been applied." if pending else
                            "Fitted a candidate layout on the draft map."
                        ))
                    if not pending:
                        checkpoint = draft
                    if layout_review:
                        draft.attempts = 0
                        draft.issues = []
                        run.update("Room assignments ready for review")
                        break
                    if partial_fit:
                        draft.issues = []
                        break
                    if stage == "conversation" and draft.status != "running":
                        answered = True
                        break
                    rejected = None
                    rejected_layout = None
                    draft.attempts = 0
                    draft.issues = []
                    usage(budget)
        except (asyncio.CancelledError, InterruptedError):
            if cancelled():
                draft.status = "paused"
                draft.issues = [{"code": "cancelled", "message": "Cancelled. Resume from the last completed checkpoint."},
                                *(draft.issues[:1] if draft.construction_workflow else [])]
            else:
                draft.status = "failed"
                draft.issues = [budget.exhausted("time").issue if budget.remaining() <= 0 else
                                {"code": "interrupted", "message": "Execution stopped before this stage was complete."}]
        except TimeoutError:
            draft.status = "failed"
            prior = [issue for issue in draft.issues if issue["code"] not in {"budget", "cancelled", "interrupted"}]
            draft.issues = [budget.exhausted("time").issue,
                            *(prior[:1] if draft.construction_workflow else [])]
        except engine_preview.PreviewUnavailable as error:
            draft.status = "paused"
            draft.issues = [{"code": "preview_unavailable", "message": str(error)}]
        except (ValueError, OSError) as error:
            draft.status = "failed"
            issue = error.issue if isinstance(error, SpatialError) else {"code": "draft", "message": str(error)}
            prior = [item for item in draft.issues if item["code"] not in {"budget", "cancelled", "interrupted"}]
            draft.issues = [issue, *(prior[:1] if draft.construction_workflow and issue["code"] == "budget" else [])]
        except Exception:
            LOG.exception("Unexpected location draft error for %s", draft.id)
            draft.status = "failed"
            draft.issues = [{"code": "internal", "message": "Generation failed unexpectedly. See the editor server log."}]
        finally:
            try:
                if draft is not checkpoint:
                    checkpoint.status, checkpoint.issues = draft.status, draft.issues
                    draft = checkpoint
                if (draft.baseline and not draft.review_report()["blockers"] and draft.status == "failed" and draft.issues
                        and draft.issues[0]["code"] == "budget" and self.baseline_path(draft).is_file()
                        and fingerprint(self.repo.root) == draft.baseline.data_hash):
                    development.finish_trial(draft, False, "Optional revision exhausted the run budget.")
                    draft.status, draft.stage = "ready", "done"
                    draft.revision_focus = draft.construction_scope = draft.revision = None
                    draft.timeline.append(entry("result", "Retained the validated original after the trial budget ran out.",
                                                view=self.snapshot(draft, "Show retained original")))
                if not answered and draft.status in {"paused", "failed"} and draft.issues:
                    issue = draft.issues[0]
                    try:
                        view = await asyncio.to_thread(self.issue_view, draft, issue)
                    except (ConflictError, OSError):
                        LOG.warning("Could not focus the affected area of draft %s.", draft.id, exc_info=True)
                        view = self.issue_view(draft, {})
                    message = issue["message"]
                    details = []
                    if issue["code"] == "cancelled":
                        message = "I stopped at the last completed checkpoint."
                    elif issue["code"] == "budget" and issue.get("limit"):
                        used = issue.get("budget_tokens")
                        if used is None:
                            used = issue["input_tokens"] + issue["output_tokens"]
                            tokens = f"{used:,} of {issue['token_limit']:,} tokens reported"
                        else:
                            tokens = f"{used:,} of {issue['token_limit']:,} budget tokens used"
                        details = [
                            f"{issue['calls']:,} of {issue['call_limit']:,} model calls",
                            tokens,
                            f"{issue['seconds']:g} of {issue['time_limit']:g} seconds elapsed",
                        ]
                        if issue.get("needed_tokens"):
                            details.append(f"The next request needs about {issue['needed_tokens']:,} tokens.")
                        if issue.get("reserved_tokens"):
                            details.append(f"{issue['reserved_tokens']:,} tokens reserved for unreported requests.")
                    elif issue["code"] in {"tradeoff", "review"}:
                        details = [message]
                        message = ("The requested layout is incomplete." if draft.architecture
                                   else "I couldn't fit a layout within the current scope.")
                    draft.timeline.append(entry("problem", message, view=view, details=details))
                draft.last_work = run.report()
                usage(budget)
            finally:
                self.runs.pop(draft.id, None)
