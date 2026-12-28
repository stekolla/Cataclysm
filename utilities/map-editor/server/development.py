"""Construction-backed stages of a location generation draft."""

from collections import defaultdict
from typing import Literal

from pydantic import Field

from .construction import Construction, ConstructionScope, Edge, Plan, PlanGeometry
from .design import MAX_FLOOR_SIDE, Description, Model, Name, OMT_SIZE, Sketch, SpatialError, points
from .design_session import MapSpace
from .furnishing import FurnishingArrangement
from .population import ConstructionPopulation

RESOLVE = "resolve_contract"
INFER = "infer_function"
PROGRAM = "functional_program"
ARCHITECTURE = "construct_architecture"
FURNISH = "construct_furnishings"
POPULATE = "construct_population"
REVIEW = "construction_review"
REVISE = "construction_revision"
PRESENT = "finish_construction"
STAGES = (RESOLVE, PROGRAM, ARCHITECTURE, FURNISH, POPULATE, "compile", REVIEW)
ACTIONS = {
    RESOLVE: "Resolving the location contract",
    INFER: "Identifying the location function",
    PROGRAM: "Developing the functional program",
    ARCHITECTURE: "Designing the architecture",
    FURNISH: "Arranging the furnishings",
    POPULATE: "Developing stock and populations",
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


class Purpose(Model):
    name: Name
    purpose: Description
    activities: list[Name] = Field(max_length=12)
    supports: list[Name] = Field(default_factory=list, max_length=12)
    capacity: Description
    relationships: Description
    access: Literal["public", "private", "service", "restricted", "shared"]
    requirements: Description


class Program(Model):
    title: Name
    identity: Description
    occupants: Description
    player_experience: Description
    loot: Description
    threats: Description
    site: Description
    spaces: list[Purpose] = Field(min_length=1, max_length=36)


class ArchitecturalSubmission(PlanGeometry):
    program: Program | None = None


class ArchitecturalRevision(Plan, ArchitecturalSubmission):
    """An architectural submission with optional replacements for its dependencies."""


class Furnishings(Model):
    arrangements: list[FurnishingArrangement] = Field(max_length=OMT_SIZE**2)
    population: ConstructionPopulation | None = None


class ReviewFinding(Model):
    severity: Literal["blocking", "significant", "limitation"]
    issue: Description
    correction: Description
    stage: Literal["construct_architecture", "construct_furnishings", "construct_population"]


class Review(Model):
    findings: list[ReviewFinding] = Field(max_length=10)


class RevisionRoute(Model):
    stage: Literal["construct_architecture", "construct_furnishings", "construct_population"]
    reason: Description


MODELS = {
    INFER: FunctionChoice,
    PROGRAM: Program,
    ARCHITECTURE: ArchitecturalSubmission,
    FURNISH: Furnishings,
    POPULATE: ConstructionPopulation,
    REVIEW: Review,
    REVISE: RevisionRoute,
}


def catalog(index):
    return {
        "functions": [
            {"id": ident, "purpose": row["definition"]["purpose"],
             "context": row["definition"]["placement_context"]}
            for ident in sorted(index.public["location_function"])
            for row in [index.require("location_function", ident)]
        ],
        "difficulties": [
            {"id": row["id"], "rank": row["rank"], "primary_reward_tier": row["primary_reward_tier"]}
            for row in sorted(
                (index.difficulty(ident)["definition"] for ident in index.public["location_difficulty"]),
                key=lambda value: (value["rank"], value["id"]),
            )
        ],
    }


def check_activities(contract, performed, supporting):
    function = contract["function"]["definition"]
    required = set(function["required_activities"])
    permitted = required | set(function["optional_activities"])
    if missing := required - performed:
        raise SpatialError("design", f"Missing required activities: {', '.join(sorted(missing))}.")
    if extra := (performed | supporting) - permitted:
        raise SpatialError("design", f"Activities outside this location contract: {', '.join(sorted(extra))}.")
    if missing := supporting - performed:
        raise SpatialError("design", f"Supporting spaces name activities no space performs: {', '.join(sorted(missing))}.")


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


def physical_deficits(site):
    deficits = []
    for space, activities in site.design_summary["activity_coverage"].items():
        for activity, coverage in activities.items():
            for role, missing in coverage["missing_roles"].items():
                deficits.append(f"{space}: {activity} needs {missing} more {role} with working access")
            for rule in coverage["alternatives"]:
                if rule["missing"]:
                    roles = " or ".join(rule["any_of"])
                    arrangement = f" ({rule['arrangement']})" if "arrangement" in rule else ""
                    deficits.append(f"{space}: {activity} needs {rule['missing']} more {roles}{arrangement}")
    return deficits


def construct(repo, draft, *, final=False):
    site = Construction(repo, draft.construction_plan, final=final)
    check_site(site, draft.site_constraints)
    return site


def floor_extents(site):
    extents = {}
    for floor in site.architecture.floors:
        xs, ys = zip(*floor.occupied_tiles())
        extents[floor.z] = (min(xs) * OMT_SIZE, min(ys) * OMT_SIZE,
                            (max(xs) + 1) * OMT_SIZE - 1, (max(ys) + 1) * OMT_SIZE - 1)
    return extents


def context(repo, draft):
    site = construct(repo, draft) if draft.construction_plan else None
    focus = draft.turn.focus if draft.turn else draft.revision_focus
    issue = next((item for item in draft.issues if item["code"] not in {"budget", "cancelled", "interrupted"}), None)
    review_correction = draft.review_findings and draft.stage in {ARCHITECTURE, FURNISH, POPULATE}
    if review_correction and issue and issue["code"] == "construction_review":
        issue = None
    data = {
        "construction_workflow": True, "brief": draft.brief, "references": draft.references,
        "content_id": draft.content_id, "difficulty": draft.difficulty,
        "site_constraints": draft.site_constraints, "issue": issue,
        "revision": draft.revision, "revision_reason": None if review_correction else draft.revision_route,
        "map_focus": focus, "revision_scope": draft.construction_scope,
        "message": draft.turn.message if draft.turn else None,
    }
    if draft.location_function:
        contract = site.contract if site else repo.design.resolve(draft.location_function, draft.difficulty)
        data["contract"] = {
            "function": contract["function"]["definition"],
            "activities": [row["definition"] for row in contract["activities"]],
            "difficulty": contract["difficulty"]["definition"],
            "placement_context": contract["placement_context"]["definition"],
        }
    if draft.functional_program:
        data["program"] = draft.functional_program
    if site:
        data["current_plan"] = site.plan.model_dump(
            mode="json", by_alias=True, exclude_defaults=True, exclude_none=True,
        )
        data["floor_bounds"] = floor_extents(site)
        data["outstanding_requirements"] = site.design_summary["missing"][:24]
    if draft.review_findings:
        data["review_findings"] = [
            finding.model_dump(mode="json") for finding in draft.review_findings
            if draft.stage not in {ARCHITECTURE, FURNISH, POPULATE} or draft.stage == finding.stage
        ]
    return site.sketch if site else Sketch(repo), {
        name: value.model_dump(mode="json") if isinstance(value, Model) else value for name, value in data.items()
    }


def apply(repo, draft, proposal):
    stage = draft.stage
    if stage == INFER:
        if not proposal.location_function:
            raise SpatialError("brief", proposal.explanation)
        repo.design.resolve(proposal.location_function, draft.difficulty)
        draft.location_function = proposal.location_function
        draft.stage = PROGRAM
        return
    contract = repo.design.resolve(draft.location_function, draft.difficulty)
    if stage == PROGRAM:
        if len({space.name for space in proposal.spaces}) != len(proposal.spaces):
            raise SpatialError("design", "Give each proposed space a distinct name.")
        check_activities(contract, {act for space in proposal.spaces for act in space.activities},
                         {act for space in proposal.spaces for act in space.supports})
        draft.functional_program = proposal
        draft.stage = ARCHITECTURE
        return
    if stage == REVISE:
        draft.stage = proposal.stage
        draft.revision_route = proposal.reason
        return

    if isinstance(proposal, RevisionRoute):
        if STAGES.index(proposal.stage) >= STAGES.index(stage):
            raise SpatialError("design", "Revisit is for earlier stages. Submit the current stage to continue forward.")
        if draft.repairs >= 2:
            raise SpatialError("construction_review", proposal.reason)
        draft.repairs += 1
        draft.revision_route = proposal.reason
        draft.stage = proposal.stage
        return

    current = draft.construction_plan
    if stage == REVIEW:
        site = construct(repo, draft)
        if site.design_summary["missing"]:
            raise SpatialError("design", "; ".join(site.design_summary["missing"]))
        draft.review_findings = proposal.findings
        corrections = [finding for finding in proposal.findings if finding.severity != "limitation"]
        if corrections:
            draft.repairs += 1
            if draft.repairs > 2:
                if any(finding.severity == "blocking" for finding in corrections):
                    raise SpatialError("construction_review", "Review still found blocking issues: "
                                       + "; ".join(finding.issue for finding in corrections))
            else:
                draft.stage = min((finding.stage for finding in corrections), key=STAGES.index)
                return
        draft.stage = PRESENT
        return

    program = draft.functional_program
    if stage == ARCHITECTURE:
        if ((proposal.location_function is not None and proposal.location_function != draft.location_function)
                or (proposal.difficulty is not None and proposal.difficulty != draft.difficulty)):
            raise SpatialError("design", "Keep the requested location function and difficulty.")
        submitted = proposal.model_dump(mode="json", by_alias=True, exclude_unset=True, exclude={"program"})
        if current:
            for field in ("arrangements", "population"):
                if field not in proposal.model_fields_set:
                    submitted[field] = getattr(current, field)
        plan = Plan.model_validate({
            **submitted, "location_function": draft.location_function, "difficulty": draft.difficulty,
        })
        spaces = [space for _, level in plan.levels() for space in level.spaces]
        check_activities(contract, {act for space in spaces for act in space.activities},
                         {act for space in spaces for act in space.supports})
        if updated := getattr(proposal, "program", None):
            names = {space.name for space in updated.spaces}
            if len(names) != len(updated.spaces):
                raise SpatialError("design", "Give each functional program space a distinct name.")
            if unmatched := names - {space.name for space in spaces}:
                raise SpatialError("design", "Updated functional intent must refer to constructed spaces: "
                                   + ", ".join(sorted(unmatched)) + ".")
            program = updated
        if not plan.access:
            raise SpatialError("access", "Declare at least one property entrance and its approach.")
    elif stage == FURNISH:
        updates = {"arrangements": proposal.arrangements}
        if proposal.population is not None:
            updates["population"] = proposal.population
        plan = current.model_copy(update=updates)
    else:
        plan = current.model_copy(update={"population": proposal})

    baseline = (Construction(repo, current), draft.construction_scope) if draft.construction_scope else None
    site = Construction(repo, plan, revision=baseline, final=stage == POPULATE)
    check_site(site, draft.site_constraints)
    deficits = physical_deficits(site)
    if stage == FURNISH and deficits:
        raise SpatialError("physical_requirements", "; ".join(deficits))
    # Native validation and review require complete downstream contracts.
    review_stages = {finding.stage for finding in draft.review_findings if finding.severity != "limitation"}
    needs_initial_population = (stage == FURNISH and not draft.revision and proposal.population is None
                                and current.population == ConstructionPopulation())
    draft.stage = (FURNISH if deficits or stage == ARCHITECTURE and (current is None or FURNISH in review_stages)
                   else POPULATE if (site.design_summary["missing"] or needs_initial_population
                                     or stage != POPULATE and POPULATE in review_stages)
                   else "compile")
    draft.functional_program = program
    draft.construction_plan = plan
    draft.revision_route = None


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
    markers = defaultdict(list)
    for (x, y, level), kind, data in (*site.population_objects, *site.furnishings.native_objects()):
        if level == z:
            markers[x, y].append({"kind": kind, "data": data})
    docs, segments = [], []
    for tx, ty in sorted(floor.occupied_tiles(), key=lambda tile: tile[::-1]):
        ox, oy = tx * OMT_SIZE, ty * OMT_SIZE
        key = f"draft:{draft.id}:{z}:{tx}:{ty}"
        cells = [
            [{**site.sketch.cells[x, y, z].model_dump(), "symbol": "", "warnings": [],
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
