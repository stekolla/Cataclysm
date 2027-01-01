"""Model-visible state for each construction decision. Tools keep the complete editor state."""

from .. import development as dev, direct_drawing, drawing_workspace
from ..reference_policy import ReferencePolicy


COMMON = {"brief", "revision", "site_constraints", "site_contract", "catalog_coverage", "issue", "recovery",
          "rejected_proposal"}
STYLE = {"architectural_style", "architectural_grammar"}
INTENT = STYLE | {"property_program", "architectural_decision", "prior_intent"}
DRAWING = INTENT | {"spatial_program", "site_scale", "use", "architecture", "drawing_feedback",
                    "architectural_brief", "palette"}
OPTION = INTENT | {"use", "site_scale", "option", "owned_ground_tiles", "reason_to_rethink"}
CHANGE = {"revision_reason", "revision_scope", "review_findings", "revision_history", "map_focus", "experiment"}
FITTING = CHANGE | {"develop_only", "working_spaces", "workspace", "outstanding_requirements", "contract",
                    "fixture_palette", "equipment_options", "empty_workspace", "setting_intentions", "provisions",
                    "program", "last_area", "spacing", "unfinished"}

# Every stage gets just the facts used to make that decision. In particular, the earlier
# style comparisons and the unselected designs cannot follow the winner into detailing.
STAGES = {
    dev.INFER: {"available_functions", "world_plans"},
    dev.PROPERTY: {"use", "site_scale", "space_needs"},
    dev.CONTRAST: {"use", "site_scale", "property_program"},
    dev.GRAMMAR: {"use", "style_study", "site_scale"},
    dev.DECISIONS: STYLE | {"property_program", "use", "site_scale"},
    dev.SPATIAL: OPTION | {"space_needs"},
    dev.OPTIONS: OPTION | {"spatial_program", "palette"},
    dev.COMPARE: STYLE | {"property_program", "use", "site_scale", "proposals", "can_replace"},
    dev.INDEPENDENT: INTENT | {"architectural_brief", "site_scale", "drawing_feedback", "drawn_stairs", "review_focus"},
    dev.POPULATE: CHANGE | {"working_spaces", "contract", "outstanding_requirements", "population",
                            "automatic_population", "stock_report", "stock_requirement_coverage", "current_primary_rewards",
                            "stock_choices", "spatial_evidence", "provisions", "setting_intentions", "program",
                            "equipment", "nested", "floor_bounds"},
    dev.SCENE: CHANGE | {"working_spaces", "workspace", "setting_intentions", "provisions", "program", "direction",
                         "spacing", "structural_review", "signs", "reward_paths", "floor_bounds", "surroundings", "population",
                         "contract", "equipment", "nested", "terrain_layers", "arrangements", "outstanding_requirements"},
    dev.REVISE: CHANGE | {"working_spaces", "contract", "outstanding_requirements", "floor_bounds",
                          "surroundings", "program", "direction"},
}

DECISIONS = {
    drawing_workspace.Detail: DRAWING | {"world", "selected_sketch", "selection_reason", "case_for", "space_needs"},
    drawing_workspace.Review: DRAWING | {"independent_review", "review_focus", "prior_responses",
                                         "addressed_findings", "revision_number"},
    dev.FurnishDrawing: INTENT | {"spatial_program", "architectural_brief", "site_scale", "drawing_feedback",
                                  "space_needs", "fixture_palette", "equipment_options", "architectural_character",
                                  "design_effect", "use"},
    direct_drawing.Registration: {"drawing", "drawn_stairs", "contract", "surroundings", "paint_repairs",
                                  "architectural_intent", "spatial"},
    dev.ComposeArea: FITTING | {"detail_groups", "equipment", "nested"},
    dev.FurnishingFit: FITTING | {"arrangements", "equipment", "nested", "population"},
    dev.Furnishings: FITTING | {"arrangements", "equipment", "nested", "population", "circulation"},
    dev.ArchitecturalRevision: CHANGE | {"current_plan", "site_intent", "surroundings", "floor_bounds",
                                         "outstanding_requirements", "program", "contract"},
}


def project(stage, model, data):
    if "local_region" in data or "records" in data or stage in {dev.REVIEW, dev.CRITIQUE}:
        # Existing scoped and final review projections already select individual records.
        return data
    keys = DECISIONS.get(model, STAGES.get(stage))
    if keys is None:
        return data  # Earlier saved workflows have their own submission models.
    if model == dev.FurnishDrawing and "contract" in data:
        function = data["contract"]["function"]
        data["use"] = {key: function[key] for key in ("id", "required_activities") if key in function}
    result = {key: value for key, value in data.items() if key in keys or key in COMMON}
    if data.get("references") and stage in {dev.DETAIL, dev.DIRECTION}:
        result["references"] = data["references"]  # IDs supplied by the user, never the source plans.
    if "contract" in result:
        contract = result["contract"]
        function = contract["function"]
        result["contract"] = {
            "function": {k: function[k] for k in ("id", "required_activities", "population_activities") if k in function},
            "activities": contract["activities"],
        }
        if stage in {dev.POPULATE, dev.FURNISH, dev.REVISE, dev.SCENE}:
            result["contract"]["difficulty"] = contract["difficulty"]
    if "drawing_feedback" in result and model == dev.FurnishDrawing:
        # Furnishing paints absolute cells. The architect's editing graph has no role here.
        result["drawing_feedback"] = {k: v for k, v in result["drawing_feedback"].items() if k != "resolved"}
    if stage == dev.POPULATE:
        # Real stockable cells carry furnishing names and coordinates. Catalogs stay in the lookup.
        result["stock_choices"] = {name: room["targets"] for name, room in data.get("stock_choices", {}).items()}
        result["spatial_evidence"] = {
            name: {k: room[k] for k in ("clear_steps_from_frontage", "steps_if_unlocked") if k in room}
            for name, room in data.get("spatial_evidence", {}).items()
        }
    if model in {dev.FurnishingFit, dev.ComposeArea} and (focus := result.get("develop_only")):
        result["working_spaces"] = [room for room in result["working_spaces"] if room["name"] in focus]
    return result


def prompt_sections(stage, prompt):
    """Partition an already scoped decision. Never fetch another option's state for a cache hit."""
    changing = {"rejected_proposal", "validation_error", "issue", "recovery", "recent_errors",
                "discovered_assets", "furnishing_trials"}
    shared = {"brief", "revision", "site_constraints", "site_scale", "use", "property_program",
              "palette", "fixture_palette", "equipment_options", "space_needs", *STYLE}
    if stage in {dev.SPATIAL, dev.OPTIONS}:
        # Even the lot coordinates can be new in B, once A has chosen the ground parcels.
        changing.update(prompt.keys() - shared)
    reference, working, updates = {}, {}, {}
    for key, value in prompt.items():
        if stage == dev.OPTIONS and key == "site_scale" and "optional_components" in value:
            value = value.copy()
            updates["optional_components"] = value.pop("optional_components")
        if key in changing:
            updates[key] = value
        elif stage in dev.DRAWING_STAGES and key in shared:
            reference[key] = value
        else:
            working[key] = value
    return reference, working, updates


PLAN_FIELDS = {"pattern_index", "precedents", "precedent_key", "structural_examples", "authored_details",
               "material_evidence", "_building_samples", "room_references", "_room_example", "example"}
EXAMPLE_FIELDS = {"furniture_examples", "authored_groups", "studied_group", "usually_wall_backed"}
COMPONENT_FIELDS = {"station_library", "_fit_options"}


def policy(context):
    constraints = context.get("site_constraints") or {}
    return context.get("_reference_policy", ReferencePolicy()).restrict(
        context.get("brief"), context.get("revision"), context.get("message"),
        constraints.get("notes") if isinstance(constraints, dict) else constraints.notes,
    )


def restricted(context, rules):
    if rules.full_plans and rules.use_components:
        return context
    hidden = set() if rules.full_plans else PLAN_FIELDS.copy()
    if not rules.furnished_examples:
        hidden.update(EXAMPLE_FIELDS)
    if not rules.use_components:
        hidden.update(COMPONENT_FIELDS)
    result = {key: value for key, value in context.items() if key not in hidden}
    if not rules.use_components and "site_scale" in result:
        result["site_scale"] = {k: v for k, v in result["site_scale"].items() if k != "optional_components"}
    if rules.full_plans:
        return result
    if not rules.plans:
        result["references"] = []
    if result.get("direction"):
        result["direction"] = {k: v for k, v in result["direction"].items() if k != "reference_lessons"}
    if "_floor_images" in result:
        result["_floor_images"] = [
            image for image in result["_floor_images"]
            if not image.source.startswith(("Engine preview reference ", "static reference ", "Authored example"))
        ]
    return result


def filter_tools(handlers, rules):
    return {key: value for key, value in handlers.items() if rules.allows(key)}


def lookup_assets(repo, row):
    """Keep IDs from catalog results only. Plans, examples and rejected queries are private to the decision."""
    tool, result = row["tool"], row["result"]
    if tool == "find_asset" and isinstance(result, list):
        for entry in result:
            if isinstance(entry, dict) and "kind" in entry:
                yield entry["kind"], entry["id"]
        return
    if not isinstance(result, dict) or "error" in result:
        return
    if tool == "browse_tiles":
        for ident, details in result.items():
            if isinstance(details, dict) and "kind" in details:
                yield details["kind"], details["id"]
            elif ident in repo.tile_catalog:
                yield repo.tile_catalog[ident]["layer"], ident
        return
    elif tool == "browse_structures":
        tiles = result["matches"]
    elif tool == "fixture_options":
        for option in result.get("equipment_options", ()):
            yield option["kind"], option["id"]
        tiles = {ident for section in ("fixtures", "stock_surfaces")
                 for roles in result[section].values() for choices in roles.values() for ident in choices}
        plants = result.get("plants", {})
        tiles.update(plants.get("require_native_plant", []))
        for ident in plants.get("seed_examples", []):
            yield "item", ident
    elif tool in {"find_classified_assets", "inspect_asset"}:
        kind = row["arguments"].get("kind")
        matches = result["matches"] if tool == "find_classified_assets" else [result]
        for match in matches:
            if native := match.get("kind", kind):
                yield native, match["id"]
        return
    else:
        return
    for ident in tiles:
        if ident in repo.tile_catalog:
            yield repo.tile_catalog[ident]["layer"], ident


def remember_assets(repo, discovered, row):
    for kind, ident in lookup_assets(repo, row):
        discovered.setdefault(kind, set()).add(ident)


def remaining_assets(repo, stage, prompt, discovered, lookups):
    """Keep IDs relevant to this decision that are absent from its palettes and retained evidence."""
    if not discovered:
        return {}
    kinds = discovered.keys()
    if stage in {dev.DETAIL, dev.DIRECTION}:
        kinds = kinds & {"terrain"}
    elif stage == dev.POPULATE:
        kinds = kinds & {"item", "item_group", "monstergroup"}
    missing = {kind: discovered[kind].copy() for kind in kinds}
    if "terrain" in missing:
        missing["terrain"].difference_update(prompt.get("palette", ()), prompt.get("building_materials", ()))
    if "furniture" in missing:
        missing["furniture"].difference_update(prompt.get("fixture_palette", ()))
    if "vehicle" in missing:
        missing["vehicle"].difference_update(o["id"] for o in prompt.get("equipment_options", ()))
    for row in lookups:
        for kind, ident in lookup_assets(repo, row):
            if kind in missing:
                missing[kind].discard(ident)
    return {kind: sorted(ids) for kind, ids in sorted(missing.items()) if ids}


def with_discoveries(repo, stage, prompt, discovered, lookups):
    """Keep the working vocabulary when earlier descriptions leave the request."""
    compact = remaining_assets(repo, stage, prompt, discovered, lookups)
    return {**prompt, "discovered_assets": compact} if compact else prompt


def decision_tools(handlers, stage, model, rules):
    """Keep the operations meaningful for the decision, including its recovery path."""
    handlers = filter_tools(handlers, rules)
    if model == dev.PopulationEdit and "submit_design" in handlers:
        handlers.pop("patch_design", None)
    if model == dev.ComposeArea:
        allowed = {"submit_design", "replace_assets", "revisit_stage", "preview_area", "check_area", "room_example",
                   "fixture_options", "browse_tiles", "find_classified_assets", "inspect_asset", "find_asset",
                   "find_arrangements", "discover_settings", "compare_tiles", "study_rooms", "furniture_examples",
                   "station_options", "compare_props"}
    elif stage == dev.POPULATE:
        allowed = {"submit_design", "patch_design", "revisit_stage", "stock_options", "encounter_options", "find_classified_assets",
                   "inspect_asset", "find_asset", "review_construction", "describe_area"}
    elif model == dev.FurnishDrawing:
        allowed = {"submit_design", "inspect_drawing", "fixture_options", "find_classified_assets", "inspect_asset", "browse_tiles",
                   "discover_settings", "furniture_examples", "find_arrangements", "view_component", "compare_tiles"}
    elif model in {drawing_workspace.Detail, drawing_workspace.Review}:
        allowed = {"submit_design", "patch_detail", "inspect_drawing", "redraw_architecture", "browse_tiles",
                   "study_sites", "find_locations", "view_reference", "find_arrangements", "view_component", "compare_tiles"}
    elif model in {dev.Furnishings, dev.FurnishingFit}:
        allowed = {"submit_design", "patch_design", "revisit_stage", "fixture_options", "inspect_asset",
                   "find_classified_assets", "discover_settings", "browse_tiles", "compare_tiles", "review_construction",
                   "describe_area", "find_arrangements", "study_rooms", "find_asset"}
    else:
        return handlers
    return {key: value for key, value in handlers.items() if key in allowed}


def stock_repair(context, rejected, position):
    site = context["_site"]
    name = site.space_at.get(tuple(position))
    if not name:
        return None
    targets = context["stock_choices"].get(name, {}).get("targets", [])
    fixtures = {a.name for a in site.plan.arrangements if a.space == name}
    records = {}
    for key in dev.ConstructionPopulation.model_fields:
        for index, row in enumerate(rejected.get(key, [])):
            at = row.get("at")
            if (row.get("space") == name or row.get("furnishing") in fixtures
                    or at and tuple(at) in {tuple(position), tuple(position[:2])}):
                records[f"{key}:{index}"] = row
    if not records:
        return None
    space = next(s for _, level in site.plan.levels() for s in level.spaces if s.name == name)
    return {"brief": context["brief"], "issue": context["issue"], "records": records,
            "space": name, "activities": space.activities, "supports": space.supports,
            "stock_choices": {name: targets}, "primary_reward_tier": context["contract"]["difficulty"]["primary_reward_tier"]}


def repair_prompt(model, context):
    """Index nearby declarations in the actual rejected submission, never in a cropped copy."""
    if model not in {direct_drawing.Registration, dev.ArchitecturalRevision, dev.ShellAdjustment,
                     dev.ConstructionPopulation, dev.PopulationEdit}:
        return None
    decision = context.get("_decision")
    issue = context.get("issue") or {}
    rejected = context.get("rejected_proposal")
    position = issue.get("position")
    if (not rejected or "local_region" in context or context.get("recovery")
            or (decision and len(decision.failures) >= 3) or not position or len(position) != 3):
        return None
    if model in {dev.ConstructionPopulation, dev.PopulationEdit}:
        return stock_repair(context, rejected, position) if context.get("_site") else None
    if issue.get("code") not in {"access", "geometry", "vehicle", "arrangement", "region", "opening"}:
        return None
    x, y, z = position
    levels = rejected.get("floors") or [rejected]
    level = next((floor for floor in levels if floor.get("z", 0) == z), None)
    if level is None:
        return None

    centers = [(x, y), *(p[:2] for p in issue.get("footprint", []))]
    for blocker in issue.get("blockers", []):
        centers.append(blocker["at"][:2])
        centers.extend(p[:2] for p in blocker.get("move_options", []))
    for key in ("pivot", "approach"):
        if issue.get(key):
            centers.append(issue[key][:2])
    xs, ys = zip(*centers)
    left, top, right, bottom = max(0, min(xs) - 4), max(0, min(ys) - 4), max(xs) + 4, max(ys) + 4

    def near(shape):
        if len(shape) == 3 and shape[2] != z:
            return False
        a, b = shape[:2]
        c, d = shape[2:] if len(shape) == 4 else (a, b)
        return min(a, c) <= right and max(a, c) >= left and min(b, d) <= bottom and max(b, d) >= top

    survey = context.get("_survey") if model == direct_drawing.Registration else None
    ids = {room["region"] for room in level.get("spaces", []) if "region" in room}
    if ids and (not survey or not ids <= survey.registerable):
        return None
    nearby_regions = set()
    if survey:
        nearby_regions = {name for name, cells in survey.regions.items() if any(map(near, cells))}
        if issue["code"] == "region":
            # An uncovered exterior or unsupported outline needs a manual mask.
            # A local patch cannot inspect the rest of that footprint.
            owner = survey.owner.get((x, y, z))
            if not owner or (owner not in survey.registerable and not all(map(near, survey.regions[owner]))):
                return None

    def relevant(row):
        if not isinstance(row, dict):
            return near(row)
        if (row.get("region") in nearby_regions or row.get("name") in names or row.get("space") in names
                or issue.get("opening") and row.get("id") == issue["opening"]):
            return True
        if row.get("polygon"):
            xx, yy = zip(*row["polygon"])
            return near((min(xx), min(yy), max(xx), max(yy)))
        if row.get("from") and row.get("to"):
            return near((*row["from"], *row["to"]))
        return (any(near(row[key]) for key in ("at", "rect", "approach", "lower", "upper") if row.get(key))
                or any(near(p) for p in row.get("anchors", []))
                or any(name in names for name in row.get("connects") or ()))

    records = {}
    names = {issue[key] for key in ("space", "other_space") if issue.get(key)}
    floor_names = {room["name"] for room in level.get("spaces", [])}
    for owner, fields in (
        (level, ("spaces", "openings", "boundaries", "areas", "reserves", "fixtures")),
        (rejected, ("stairs", "access", "equipment", "nested", "arrangements", "routes", "parking", "gutters")),
    ):
        for field in fields:
            for i, row in enumerate(owner.get(field, [])):
                if field in {"equipment", "nested", "arrangements"} and row["space"] not in floor_names:
                    continue
                if field == "parking" and z != 0:
                    continue
                if relevant(row):
                    records[f"{field}:{i}"] = row
                    if field == "spaces":
                        names.add(row["name"])

    result = {"brief": context.get("brief", ""), "issue": issue, "records": records,
              "region": {"z": z, "inclusive": [left, top, right, bottom]}}
    if model == direct_drawing.Registration:
        if survey:
            relevant_ids = nearby_regions | {row["region"] for key, row in records.items()
                                             if key.startswith("spaces:") and "region" in row}
            if len(relevant_ids) > 20 or any(next(iter(survey.regions[r]))[2] != z for r in relevant_ids):
                return None
            result["spatial"] = {"regions": [survey.region_row(r) for r in sorted(relevant_ids)]}
        level = next((floor for floor in context["drawing"]["floors"] if floor["z"] == z), None)
        if level is None:
            return None
        for i, spec in enumerate(level.get("equipment", [])):
            if near(spec["at"]) or issue.get("equipment_index") == i:
                records[f"drawn_equipment:{i}"] = spec
        for i, change in enumerate(rejected.get("equipment_corrections", [])):
            if change.get("z", 0) == z:
                records[f"equipment_corrections:{i}"] = change
        for i, stroke in enumerate(level["paint"]):
            if any(near(cell) for cell in stroke["cells"]):
                records[f"paint:{i}"] = stroke
        for i, change in enumerate(rejected.get("corrections", [])):
            cells = (change.get("value") or {}).get("cells", [])
            index = change.get("index")
            if change.get("z", 0) == z and (f"paint:{index}" in records or any(map(near, cells))):
                records[f"corrections:{i}"] = change
                if index is not None:
                    if index >= len(level["paint"]):
                        return None
                    records[f"paint:{index}"] = level["paint"][index]
        if context.get("paint_repairs"):
            result["paint_repairs"] = context["paint_repairs"]
    for key in ("base", "tiles"):
        if key in level:
            result["region"][key] = level[key]
    return result if records else None
