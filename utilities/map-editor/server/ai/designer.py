"""Location design stages, read-only tools and typed submissions."""

import asyncio
import logging
import os
from collections import Counter
from contextlib import asynccontextmanager
from math import ceil
from typing import Literal

from pydantic import Field, StrictInt

from .. import (
    arrangements, design_evidence, development, direct_drawing, drawing_workspace, furniture_examples,
    parking, planner, precedents, settings, siting, spatial_observations, structures,
)
from ..cli import FloorImage
from ..construction import Construction, Plan, ScopeRegion, placement_cells
from ..design import OMT_SIZE, Model, Name, Sketch, SpatialError, Tile, points
from ..generation_content import native_tiles
from ..repository import display_text, mapgen_reuse
from ..discovery import Preferences
from ..locations import location, locations
from . import design_context, instructions

MAX_STAGE_LOOKUPS = 9


class FindAsset(Model):
    kind: Literal["fixture", "terrain", "furniture", "item", "monster", "vehicle", "field"] = "fixture"
    query: str = Field(max_length=80)


class InspectAsset(Model):
    kind: Literal["terrain", "furniture", "item", "monster", "vehicle", "field"]
    id: Name


class ReuseQuery(Model):
    kind: mapgen_reuse.ReuseKind
    activities: list[planner.Activity] = Field(min_length=1, max_length=4)


class Area(Model):
    z: int
    bounds: tuple[int, int, int, int]
    step: Literal[1, 2, 4, 8] = 1


class ReferenceArea(Area):
    id: Name


class ImageCrop(Model):
    z: int
    bounds: tuple[int, int, int, int]


class LocationQuery(Model):
    query: str = Field(min_length=2, max_length=80)


class LocationID(Model):
    id: Name


def explain_area(sketch, area):
    x1, y1, x2, y2 = area.bounds
    if not (0 <= x2 - x1 < 32 * area.step and 0 <= y2 - y1 < 32 * area.step):
        raise SpatialError("query", "Use an ordered spatial query with at most 32 by 32 samples; increase step for a survey.")
    legend = []
    indices = {}
    rows = []
    entryway = sketch.entries[0] if sketch.entries else None
    reachable = sketch.reachable(entryway) if entryway is not None else None
    for y in range(y1, y2 + 1, area.step):
        row = []
        for x in range(x1, x2 + 1, area.step):
            p = x, y, area.z
            cell = sketch.cells.get(p)
            entry = (cell.terrain if cell else None, cell.furniture if cell else None, sketch.passable(p),
                     p in sketch.protected or (sketch.allowed is not None and p not in sketch.allowed),
                     p in sketch.reserved, p in reachable if reachable is not None else None)
            if entry not in indices:
                indices[entry] = len(legend)
                legend.append(entry)
            row.append(indices[entry])
        rows.append(row)
    return {"origin": [x1, y1, area.z], "step": area.step, "entryway": entryway,
            "legend_columns": ["terrain", "furniture", "walkable", "protected", "reserved", "reachable_from_entry"],
            "legend": legend, "rows": rows}


def native_area(capture, query):
    x1, y1, x2, y2 = query.bounds
    if not (0 <= x2 - x1 < 8 and 0 <= y2 - y1 < 8):
        raise SpatialError("query", "Use ordered native inspection bounds of at most 8 by 8 cells.")
    selected = {tuple(tile["position"]): p for p, tile in native_tiles(capture).items()
                if p[2] == query.z and x1 <= p[0] <= x2 and y1 <= p[1] <= y2}
    tiles = [{**tile, "position": selected[tuple(tile["position"])]}
             for floor in capture["floors"] for tile in floor["tiles"] if tuple(tile["position"]) in selected]
    entities = {}
    for kind in ("items", "monsters", "deferred_spawns", "vehicles", "npcs", "fields", "traps"):
        if records := [{**item, "position": selected[tuple(item["position"])]}
                       for item in capture.get(kind, []) if tuple(item["position"]) in selected]:
            entities[kind] = records
    return {"tiles": tiles, **entities}


def search_assets(repo, query):
    aliases = {"monster": "MONSTER", "field": "field_type"}
    if query.kind == "fixture":
        ranked = fixture_matches(repo, query.kind, query.query, Preferences())
        return [fixture_info(repo, kind, ident) for kind, ident in ranked[:20]]
    if query.kind in ("terrain", "furniture"):
        return [{"id": tile["id"], "name": tile["name"], "flags": tile["flags"]}
                for tile in repo.tiles(query.query, query.kind, 20)]
    values = repo.assets[aliases.get(query.kind, query.kind)]
    if query.kind == "vehicle":
        values = [i for i in values if repo.design.metadata("vehicle", i)["placement"] != "internal"]
    if query.kind in ("item", "vehicle"):
        return repo.discovery.rank((query.kind,), query.query, values)[:24]
    terms = query.query.casefold().replace("_", " ").split()
    return sorted(ident for ident in values if all(word in ident.casefold().replace("_", " ") for word in terms))[:24]


def inspect_asset(repo, query):
    if query.kind not in {"terrain", "furniture"}:
        category = {"monster": "MONSTER", "field": "field_type"}.get(query.kind, query.kind)
        key = category, query.id
        if key not in repo.asset_details:
            raise ValueError("No indexed asset with that kind and ID.")
        details = {"id": query.id, **repo.asset_details[key]}
        if query.kind == "item":
            details["design"] = repo.design.metadata("item", query.id)
        if query.kind == "vehicle":
            details["design"] = repo.design.metadata("vehicle", query.id)
            if details["design"]["placement"] == "internal":
                raise ValueError("Internal vehicle unavailable for design.")
            parts = repo.vehicle_footprints.get(query.id, ())
            details["prototype_offsets"] = sorted(parts)
            if parts:
                details.update(settings.equipment_option(repo, query.id))
        return details
    tile = repo.tile(query.id)
    if tile["//design"]["placement"] == "internal":
        raise ValueError("Internal tile unavailable for design.")
    if tile["layer"] != query.kind:
        raise ValueError("Asset belongs to a different layer.")
    fields = ("id", "name", "description", "move_cost", "move_cost_mod", "open", "flags", "connect_groups", "workbench")
    return {"design": tile["//design"], **{key: tile[key] for key in fields if key in tile}}


def reference_summary(repo, ident, *, furnished):
    special = repo.definitions["overmap_special"].get(ident)
    if not special:
        return {"id": ident, "problem": "Unknown reference."}
    if special.get("subtype") == "mutable":
        return {"id": ident, "root": special["root"], "pieces": list(special["overmaps"])[:16],
                "phases": len(special["phases"]), "shared": special.get("shared", {})}
    floors = []
    for z in sorted({member["point"][2] for member in special.get("overmaps", [])
                     if isinstance(member, dict) and isinstance(member.get("point"), list)
                     and len(member["point"]) == 3})[:5]:
        info = location(repo, ident, z)
        segments = []
        for seg in info["segments"][:12]:
            doc = repo.document(seg["key"])
            segments.append({
                "origin": [seg["x"], seg["y"]], "width": doc["width"], "height": doc["height"],
                "terrain": Counter(cell["terrain"] for row in doc["cells"] for cell in row).most_common(12),
            })
            if furnished:
                segments[-1].update(
                    furnishing=Counter(cell["furniture"] for row in doc["cells"] for cell in row
                                       if cell["furniture"]).most_common(12),
                    placements=Counter(p["kind"] for p in doc["placements"]).most_common(6),
                )
        floors.append({"z": z, "segments": segments})
    return {"id": ident, "floors": floors}


def reference_area(repo, query, selected, resolved=None):
    if query.id not in selected:
        raise SpatialError("query", "Choose a location from the discovered or selected references.")
    x1, y1, x2, y2 = query.bounds
    if not (0 <= x2 - x1 < 32 * query.step and 0 <= y2 - y1 < 32 * query.step):
        raise SpatialError("query", "Use an ordered reference query with at most 32 by 32 samples.")
    base = {}
    protected = set()
    for segment in location(repo, query.id, query.z)["segments"]:
        doc = resolved[segment["key"]] if resolved is not None else repo.document(segment["key"])
        for y in range(max(0, y1 - segment["y"]), min(doc["height"], y2 - segment["y"] + 1)):
            for x in range(max(0, x1 - segment["x"]), min(doc["width"], x2 - segment["x"] + 1)):
                cell = doc["cells"][y][x]
                point = segment["x"] + x, segment["y"] + y, query.z
                if cell["terrain"]:
                    base[point] = Tile(
                        terrain=cell["terrain"], furniture=cell.get("furniture"))
                if cell.get("locked") or cell.get("placements"):
                    protected.add(point)
    return explain_area(Sketch(repo, base, protected), query)


class PatternQuery(Model):
    query: Name


class FunctionQuery(Model):
    query: str = Field(default="", max_length=80)
    context: Name | None = None


class ActivityQuery(Model):
    ids: list[Name] = Field(min_length=1, max_length=4)


class StockQuery(Model):
    spaces: list[Name] = Field(min_length=1, max_length=6)


class EncounterQuery(StockQuery):
    query: str = Field(default="", max_length=80)
    group: Name | None = None
    offset: StrictInt = Field(default=0, ge=0)


class ClassifiedQuery(Model):
    kind: Literal["fixture", "furniture", "item_group", "item", "monstergroup", "terrain", "vehicle"] = Field(
        default="fixture", description="Use fixture for furniture and vehicle equipment together, or a specific native kind.",
    )
    activity: Name | None = None
    role: Name | None = None
    query: str = Field(default="", max_length=80)
    reward_tier: Name | None = None
    target: Name | None = None
    target_kind: Literal["furniture", "terrain"] = "furniture"
    use: Literal["encounter", "location_population", "occupant"] = "encounter"
    after: str | None = Field(
        default=None, min_length=1, max_length=96, description="Copy next_after from the previous page.",
    )


class ExactAsset(Model):
    kind: Literal["furniture", "item_group", "item", "monstergroup", "terrain", "vehicle"]
    id: Name


class Palette(Model):
    terms: list[Name] = Field(min_length=1, max_length=8)
    layer: Literal["terrain", "furniture", "vehicle", "fixture"] = Field(
        default="fixture", description="Fixture searches furniture and vehicle equipment. Use terrain for construction.",
    )


class StationOptions(Model):
    space: Name


class TileSamples(Model):
    ids: list[Name] = Field(min_length=1, max_length=24)
    show_runs: bool = Field(default=False, description="Also show connected pairs for furniture.")


def tile_samples(repo, query, render):
    """Compare actual game sprites against a neutral surface in a small editor preview."""
    cells = [[{"terrain": "t_floor", "furniture": None} for _ in range(OMT_SIZE)] for _ in range(OMT_SIZE)]
    for i, ident in enumerate(query.ids):
        tile = repo.tile(ident)
        row, column = divmod(i, 6)
        cells[3 * row + 1][3 * column + 1][tile["layer"]] = ident
        if query.show_runs and tile["layer"] == "furniture":
            cells[3 * row + 1][3 * column + 2]["furniture"] = ident
    preview = {"segments": [{"key": "samples", "x": 0, "y": 0}], "docs": [{"key": "samples", "cells": cells}]}
    bounds = (0, 0, 3 * min(6, len(query.ids)) - 1, 3 * ceil(len(query.ids) / 6) - 1)
    image = render(0, preview, bounds)
    image.source = "tile samples in row order (six per row): " + ", ".join(query.ids)
    if query.show_runs:
        image.source += " (furniture shown in pairs for visual comparison only)"
    return image


class PropSample(Model):
    kind: Literal["item", "item_group", "vehicle", "nested"]
    id: Name
    status: Literal[-1, 0, 1] = -1
    surface: Name | None = None


class PropComparison(Model):
    samples: list[PropSample] = Field(min_length=1, max_length=3)
    seed: Literal[11, 29] = 11


async def compare_props(repo, query, engine, render):
    """Sample real mapgen effects on disposable floor cells. No plan mutations."""
    obj = {"fill_ter": "t_floor"}
    labels = []
    for i, sample in enumerate(query.samples):
        x = i * 8
        ident = sample.id
        if sample.kind == "vehicle":
            parts = repo.vehicle_footprints.get(ident)
            if not parts:
                raise ValueError(f"Unknown vehicle footprint {ident}.")
            left, top, right, bottom = settings.equipment_info(parts)["bounds_from_pivot_east"]
            if right-left >= 8 or bottom-top >= 8:
                raise ValueError("Compare vehicles up to 8 by 8.")
            op = dict(vehicle=ident, rotation=0, chance=100, status=sample.status, merge_wrecks=False,
                      x=x+(7-left-right)//2, y=(7-top-bottom)//2)
            key = "place_vehicles"
        elif sample.kind == "nested":
            layout = repo.arrangements.native(repo.arrangements.layouts.get(ident))
            if not layout or max(layout[0]) > 8 or 0 not in layout[1]:
                raise ValueError("Choose a verified nested arrangement up to 8 by 8 with turn 0.")
            key = "place_nested"
            op = dict(chunks=[ident], x=x+(8-layout[0][0])//2, y=(8-layout[0][1])//2)
        else:
            if ident not in repo.assets[sample.kind]:
                raise ValueError(f"Unknown {sample.kind} {ident}.")
            key = "place_item" if sample.kind == "item" else "place_items"
            op = dict(item=ident, x=x+3, y=3, chance=100)
            if sample.surface:
                if repo.tile(sample.surface)["layer"] != "furniture":
                    raise ValueError("Choose a furniture surface.")
                obj.setdefault("place_furniture", []).append(dict(furn=sample.surface, x=x+3, y=3))
        obj.setdefault(key, []).append(op)
        labels.append(ident)
    sample, = await engine.run([dict(id="prop_samples", draft=obj, seed=query.seed)])
    preview = {"segments": [{"key": "sample", "x": 0, "y": 0}], "docs": [{"key": "sample", "cells": sample["cells"]}]}
    image = await asyncio.to_thread(render, 0, preview, (0, 0, len(labels)*8-1, 7))
    image.source = f"Engine preview left to right, seed {query.seed}, " + ", ".join(labels)
    return image


class SiteQueries(Model):
    queries: list[Name] = Field(min_length=1, max_length=3)


class FurnitureExamples(SiteQueries):
    assets: list[Name] = Field(min_length=1, max_length=8)


class ReferenceFloor(LocationID):
    z: int = 0


class ConstructionReviewQuery(Model):
    space: Name | None = None


def fixture_matches(repo, kind, query, preferences, *, activity=None, role=None):
    kinds = ("furniture", "vehicle") if kind == "fixture" else (kind,)
    candidates = []
    for category in kinds:
        for ident in repo.design.public[category]:
            if category == "vehicle" and not repo.vehicle_footprints.get(ident):
                continue
            if (category == "furniture" and ident == "f_null"
                    or repo.design.metadata(category, ident)["placement"] == "internal"):
                continue
            if (activity or role) and not repo.design.suitable(category, ident, activity=activity, role=role):
                continue
            candidates.append((category, ident))

    def preference(category, ident):
        return preferences.asset(repo.design.metadata(category, ident), activity)

    return repo.discovery.rank_assets(kinds, query, candidates, preference) if candidates else []


def fixture_info(repo, kind, ident):
    if kind == "vehicle":
        return settings.equipment_option(repo, ident)
    tile = repo.tile(ident)
    result = {"id": ident, "kind": kind, "name": tile["name"], "place_as": "furniture",
              "width": 1, "depth": 1, "design": tile["//design"]}
    if "PLANT" in tile["flags"]:
        result["requires_seed"] = True
    result.update({key: tile[key] for key in ("move_cost", "move_cost_mod", "open", "volume") if key in tile})
    return result


def find_classified(repo, query, contract, preferences=None):
    index = repo.design
    function = contract["function"] if contract else {}
    function_id = function.get("id")
    kind = query.kind
    if query.activity:
        index.activity(query.activity)
    activities = (query.activity,) if query.activity else (
        *function.get("required_activities", ()), *function.get("optional_activities", ()),
    )
    if kind in {"monstergroup", "item_group"} and not contract:
        raise SpatialError("query", "Resolve a function and difficulty before searching classified groups.")
    matches = []
    preferences = preferences or Preferences(contract)
    if kind in ("fixture", "vehicle", "furniture"):
        ranked = fixture_matches(repo, kind, query.query, preferences, activity=query.activity, role=query.role)

        def cursor(key):
            category, ident = key
            return f"{category}:{ident}" if kind == "fixture" else ident

        if query.after:
            start = next((i + 1 for i, key in enumerate(ranked) if cursor(key) == query.after), len(ranked))
            ranked = ranked[start:]
        return {"matches": [fixture_info(repo, *key) for key in ranked[:12]],
                "next_after": cursor(ranked[11]) if len(ranked) > 12 else None}
    ranked = repo.discovery.rank(
        (kind,), query.query, index.public[kind],
        lambda i: preferences.asset(index.metadata(kind, i), query.activity),
    )
    if query.after:
        ranked = ranked[ranked.index(query.after) + 1:] if query.after in ranked else []
    for ident in ranked:
        if ident in {"t_null", "f_null"}:
            continue
        if kind == "monstergroup":
            if not index.monster_matches(
                ident, use=query.use, context=function["placement_context"], difficulty=contract["difficulty"]["id"],
                activities=activities if query.activity else None, function=function_id,
            ):
                continue
        elif kind == "item_group":
            if not index.stock_eligible(ident, activities, function=function_id, allow_restricted=True):
                continue
            if not index.stock_matches(ident, role=query.role, tier=query.reward_tier,
                                       placements=("normal", "restricted")):
                continue
            if query.target and not index.compatible(
                query.target, ident, activities, kind=query.target_kind, function=function_id, allow_restricted=True,
            ):
                continue
        elif kind == "terrain":
            if (query.activity or query.role) and not index.suitable(
                kind, ident, activity=query.activity, role=query.role,
            ):
                continue
            if index.metadata(kind, ident).get("placement") == "internal":
                continue
        elif query.activity or query.role or query.reward_tier:
            meta = index.metadata(kind, ident)
            if (query.activity and query.activity not in meta.get("activities", ())
                    or query.role and query.role not in meta.get("roles", ())
                    or query.reward_tier and query.reward_tier != meta.get("reward_tier")):
                continue
        detail = {"id": ident, "design": index.metadata(kind, ident)}
        if kind in {"terrain", "item"}:
            properties = inspect_asset(repo, InspectAsset(kind=kind, id=ident))
            if "PLANT" in properties.get("flags", ()):
                detail["requires_seed"] = True
            detail.update({key: properties[key] for key in ("name", "move_cost", "move_cost_mod", "open", "volume")
                           if key in properties and properties[key] is not None})
        matches.append(detail)
        if len(matches) == 13:
            break
    return {"matches": matches[:12], "next_after": matches[11]["id"] if len(matches) > 12 else None}


def inspect_classified(repo, query):
    if query.kind == "vehicle":
        return inspect_asset(repo, InspectAsset(kind=query.kind, id=query.id))
    index = repo.design
    if query.id not in index.public[query.kind]:
        raise SpatialError("query", "Unknown native asset for that kind.")
    detail = {"id": query.id, "design": index.metadata(query.kind, query.id)}
    if query.kind in {"item_group", "monstergroup"}:
        declarations = index.ancestry(query.kind, query.id)
        # Show immediate members with their native probabilities; deeper groups can be queried by ID.
        detail["declarations"] = [
            {key: value[:24] if isinstance(value, list) else value for key, value in row["definition"].items()}
            for row in declarations[:4]
        ]
    else:
        detail.update(inspect_asset(repo, InspectAsset(kind=query.kind, id=query.id)))
        if query.kind in {"terrain", "furniture"}:
            detail.update(structures.mechanics(repo.tile_catalog[query.id]))
            if states := settings.related_states(repo, query.id):
                detail["state_targets"] = states
            if gate := structures.gates(repo).get(query.id):
                detail["gate"] = gate
    return detail


def construction_tools(repo, stage, context, selected):
    rules = design_context.policy(context)
    tools = _construction_tools(repo, stage, design_context.restricted(context, rules), selected, rules)
    return design_context.filter_tools(tools, rules)


def _construction_tools(repo, stage, context, selected, rules):
    index = repo.design
    contract = context.get("contract")
    preferences = Preferences(contract, context.get("_site"), context.get("develop_only"))
    encounters = context.get("include_encounters", True)

    def find_functions(query):
        return development.find_functions(repo, query.query, query.context, limit=16)

    def activities(query):
        resolved = {activity["id"]: activity for activity in contract["activities"]} if contract else {}
        return [resolved[ident] if ident in resolved else index.activity(ident)["definition"] for ident in query.ids]

    def fixtures(query):
        choices = design_evidence.Choices(repo, contract, preferences)
        if not set(query.ids) <= choices.activities.keys():
            raise SpatialError("query", "Select activities from this property's contract.")
        assets = choices.physical_assets(query.ids, optional=True)
        result = {"fixtures": assets, "stock_surfaces": choices.stock_fixtures(query.ids),
                  "equipment_options": choices.equipment_options(query.ids)}
        if growing := choices.growing_assets(query.ids):
            result["plants"] = growing
        if context.get("empty_workspace"):
            result["detail_groups"] = choices.surface_options(context["_site"], context["develop_only"], assets)
        return result

    def stock(query):
        rooms = {s.name: s for _, level in context["_site"].plan.levels() for s in level.spaces}
        if not set(query.spaces) <= rooms.keys():
            raise SpatialError("query", "Select names from working_spaces.")
        performed = {a for name in query.spaces for a in rooms[name].activities}
        active = performed | {a for name in query.spaces for a in rooms[name].supports}
        choices = design_evidence.Choices(repo, contract)
        return {
            "groups_by_asset": {name: context["stock_choices"].get(name, {}).get("groups_by_asset", {})
                                for name in query.spaces},
            "primary_rewards": choices.primary_rewards(
                active, context.get("current_primary_rewards", []), performed=performed,
            ),
            **({"encounters": context["_encounter_options"](query.spaces)}
               if "_encounter_options" in context else {}),
        }

    def encounter_options(query):
        rooms = {s.name for _, level in context["_site"].plan.levels() for s in level.spaces}
        if not set(query.spaces) <= rooms:
            raise SpatialError("query", "Select names from working_spaces.")
        return context["_encounter_options"](query.spaces, search=query.query, group=query.group, offset=query.offset)

    inspected = None

    def review(query):
        nonlocal inspected
        plan = context.get("current_plan")
        if not plan:
            raise SpatialError("query", "Architecture has not been accepted yet.")
        if inspected is None:
            site = context.get("_site") or Construction(repo, Plan.model_validate(plan))
            inspected = site, site.summary()
        site, summary = inspected
        if query.space:
            if query.space not in summary["spaces"]:
                raise SpatialError("query", "No accepted space with that name.")
            design = site.design_summary["activity_coverage"].get(query.space, {})
            spec = next(space for _, level in site.plan.levels() for space in level.spaces if space.name == query.space)
            return {"space": summary["spaces"][query.space], "coverage": design,
                    "declaration": spec.model_dump(mode="json", exclude_none=True),
                    "reachable_space_cells": len(site.approach_cells[query.space])}
        return {
            "missing": site.design_summary["missing"][:30], "squares": summary["location"]["squares"],
            "spaces": list(summary["spaces"]), "additional_population": site.design_summary["additional_population"][:25],
            "access": [access.model_dump(mode="json") for access in site.plan.access],
            "routes": [route.model_dump(mode="json") for route in site.plan.routes[:24]],
        }

    def find_sites(query):
        matches = locations(repo, query.query)[:8]
        selected.update(match["id"] for match in matches)
        return matches

    def inspect_site(query):
        if query.id not in selected:
            raise SpatialError("query", "Select or discover the reference first.")
        return reference_summary(repo, query.id, furnished=rules.furnished_examples)

    def palette(query):
        result = {}

        for term in query.terms:
            if query.layer == "terrain":
                matches = (("terrain", t["id"]) for t in repo.tiles(
                    term, "terrain", 10, eligible=lambda i: i != "t_null",
                    preference=lambda i: preferences.asset(index.metadata("terrain", i)),
                ))
            else:
                matches = fixture_matches(repo, query.layer, term, preferences)[:10]
            for kind, ident in matches:
                key = ident
                if query.layer == "fixture" and ident in repo.vehicle_footprints and ident in repo.tile_catalog:
                    key = f"{kind}:{ident}"
                if kind == "vehicle":
                    result[key] = fixture_info(repo, kind, ident)
                else:
                    tile = repo.tile(ident)
                    meta = tile["//design"]
                    summary = design_evidence.tile_description(tile, meta)
                    if query.layer == "fixture":
                        result[key] = {"id": ident, "kind": kind, "width": 1, "depth": 1, "summary": summary}
                        if not meta.get("description") and tile.get("description"):
                            result[key]["description"] = tile["description"][:90]
                    else:
                        result[ident] = [summary]
                        if not meta.get("description") and tile.get("description"):
                            result[ident].append(tile["description"][:90])
                if len(result) >= 36:
                    return result
        return result

    engine = context.get("_reference_engine")

    async def resolve_reference(query):
        if query.id not in selected:
            raise SpatialError("query", "Discover the reference first.")
        info = location(repo, query.id, query.z)
        segments = info["segments"]
        if not segments or len(segments) > 16:
            raise SpatialError("query", "Use inspect_location for a large or unresolved reference.")
        docs = []
        for seg in segments:
            if engine:
                sample = await engine.source(repo, seg["key"], seed=11)
                docs.append({**sample, "key": seg["key"]})
            else:
                docs.append(repo.document(seg["key"]))
        if not rules.furnished_examples:
            docs = [design_evidence.terrain_only(doc) for doc in docs]
        left = min(seg["x"] for seg in segments)
        top = min(seg["y"] for seg in segments)
        right = max(seg["x"] + doc["width"] for seg, doc in zip(segments, docs))
        bottom = max(seg["y"] + doc["height"] for seg, doc in zip(segments, docs))
        if max(right - left, bottom - top) > 96:
            raise SpatialError("query", "Use describe_reference for a smaller section of this location.")
        return {**info, "docs": docs}, (left, top, right - 1, bottom - 1)

    async def describe_reference(query):
        if not engine:
            return reference_area(repo, query, selected)
        info, _ = await resolve_reference(query)
        return reference_area(repo, query, selected, {doc["key"]: doc for doc in info["docs"]})

    async def render_reference(query):
        info, bounds = await resolve_reference(query)
        image = await asyncio.to_thread(context["_render_reference"], query.z, info, bounds)
        image.source = f"Engine preview reference {query.id}, seed 11" if engine else f"static reference {query.id}"
        return image

    if stage == development.INFER:
        return {"find_functions": (FunctionQuery, "Find game location functions by purpose, ID or context.", find_functions)}
    discovery = {
        "inspect_activities": (ActivityQuery, "Inspect up to four activity definitions and their requirements.", activities),
        "find_classified_assets": (
            ClassifiedQuery, "Search fixture for furniture and vehicle equipment together. Filter by native kind, "
            "activity, role, reward tier or stock target. For group stock, "
            "target means a furniture or terrain ID. Use after to continue a result list.",
            lambda q: find_classified(repo, q, contract, preferences),
        ),
        "inspect_asset": (ExactAsset, "Inspect a native ID and its design classification.",
                          lambda q: inspect_classified(repo, q)),
        "find_locations": (LocationQuery, "Find related native fixed locations by name or ID.", find_sites),
        "inspect_location": (LocationID, "Summarize a selected or discovered reference's floors.", inspect_site),
        "describe_reference": (ReferenceArea, "Read the actual terrain and furniture of a reference.",
                               describe_reference),
        "review_construction": (ConstructionReviewQuery, "Review the built draft's requirements and access, "
                                "or inspect a named space's coverage and realized placements.", review),
    }
    if contract and stage in {development.DRESS, development.PROGRAM, development.FURNISH, development.SCENE}:
        function = contract["function"]
        active = {a["id"] for a in contract["activities"]}
        discovery["discover_settings"] = (
            settings.Search, "Explore up to four concepts together, such as rolling tool storage or staff lunch. "
            "Search short terms or IDs for nested drawings, assets, authored examples and observed stock. "
            "Confirm mechanics and stock eligibility separately. Equipment bounds are relative to the east-facing pivot.",
            lambda q: settings.search(repo, q, function["id"], active),
        )
    if contract and stage in {development.DRESS, development.FURNISH}:
        discovery["fixture_options"] = (
            ActivityQuery, "Get compatible fixtures by role, stock surfaces and planting options for activity IDs.",
            fixtures,
        )
    compare_tiles = (TileSamples, "Preview up to 24 terrain or furniture IDs in the game tileset.",
                     lambda q: tile_samples(repo, q, context["_render_reference"]))
    reference_layers = "terrain and furniture" if rules.furnished_examples else "terrain only"
    if stage in development.DRAWING_STAGES:
        tools = {
            "study_placement": (SiteQueries, "Find catalog variants by family, form, preference or ID and "
                                "specials by location or ID. Use short terms.",
                                lambda q: siting.discover(repo, q.queries)),
            "study_sites": (SiteQueries, "Compare authored floor grids by up to three map IDs or short search "
                            f"phrases. Shows {reference_layers}. "
                            "? marks rare or unresolved tiles. Static previews exclude random placements.",
                            lambda q: design_evidence.study_sites(repo, q.queries, furnished=rules.furnished_examples)),
            "find_locations": discovery["find_locations"],
        }
        if "_render_reference" in context:
            tools["compare_tiles"] = compare_tiles
            tools["view_reference"] = (ReferenceFloor, f"See a fixed site, {reference_layers}.", render_reference)
        if context.get("architectural_brief"):
            tools.pop("study_placement")
        if "_inspect_drawing" in context:
            stamps_only = stage == development.DRESS
            available = "furniture stamps" if stamps_only else "furniture stamps or architectural details"
            tools["find_arrangements"] = (
                arrangements.Search, f"Find editable {available} by words, activity, footprint, "
                "minimum capacity or ID. Sizes are given before clockwise rotation.",
                lambda q: repo.arrangements.search(q, preferences=preferences, components_only=True,
                                                   stamps_only=stamps_only),
            )
            if "_render_reference" in context:
                tools["view_component"] = (
                    drawing_workspace.ComponentView, "Render one component in game tiles, north up.",
                    lambda q: drawing_workspace.component_preview(repo, q.layout, context["_render_reference"]),
                )
        if "palette" in context:
            if context.get("architectural_drawing"):
                tools["browse_tiles"] = (Palette, "Look up missing building materials by short search terms.", palette)
                return tools
            tools["browse_tiles"] = (Palette, "Find terrain, furniture or vehicle equipment by name, material or use.", palette)
            if "find_arrangements" not in tools:
                tools["find_arrangements"] = (arrangements.Search, "Find verified native layouts and furniture stamps.",
                                              lambda q: repo.arrangements.search(q, preferences=preferences))
            tools["furniture_examples"] = (FurnitureExamples, "Inspect actual fixture footprints and groupings.",
                                           lambda q: furniture_examples.examples(repo, q.queries, q.assets))
        if "discover_settings" in discovery:
            tools["discover_settings"] = discovery["discover_settings"]
        if stage == development.DRESS:
            tools.update({key: discovery[key] for key in ("fixture_options", "inspect_asset", "find_classified_assets")
                          if key in discovery})
        return tools
    eligible = {"discover_settings"}
    if selected or stage == development.ARCHITECTURE:
        eligible.update(("find_locations", "inspect_location", "describe_reference"))
    if stage in {development.PROGRAM, development.ARCHITECTURE, development.FURNISH,
                 development.POPULATE, development.SCENE}:
        eligible.update(("inspect_activities", "find_classified_assets", "inspect_asset"))
    if context.get("current_plan"):
        eligible.add("review_construction")
    tools = {name: definition for name, definition in discovery.items() if name in eligible}
    if stage in {development.ARCHITECTURE, development.PROGRAM, development.SCENE}:
        tools["browse_structures"] = (
            structures.Search, "Browse an architectural family by use, optionally filter by text or flag. "
            "Includes mechanisms, native transitions and frequency in related previews. Ten results per page.",
            lambda q: structures.search(repo, q, context.get("_building_samples", {})),
        )
    if stage in {development.PROGRAM, development.ARCHITECTURE, development.FURNISH, development.SCENE}:
        tools["browse_tiles"] = (Palette, "Search fixtures or terrain by name, material, use, description or flag. "
                                 "Inspect results by their native kind with inspect_asset.", palette)
        if "_render_reference" in context:
            tools["compare_tiles"] = compare_tiles
    if engine and "_render_reference" in context and stage in {development.FURNISH, development.SCENE}:
        async def props(query):
            return await compare_props(repo, query, engine, context["_render_reference"])
        tools["compare_props"] = (
            PropComparison, "See up to three native samples side by side. Place items or groups on optional furniture, "
            "compare vehicle conditions or inspect nested furnishings. Hidden or absent rolls may look empty.", props,
        )
    if "_render_reference" in context and stage in {development.PROGRAM, development.ARCHITECTURE}:
        tools["view_reference"] = (ReferenceFloor, f"See a fixed site, {reference_layers}.", render_reference)
    if stage == development.POPULATE and "stock_choices" in context:
        tools["stock_options"] = (
            StockQuery, "Get compatible stock by fixture and role and primary rewards for named rooms."
            + (" Includes eligible threats." if encounters else ""), stock,
        )
    if stage == development.POPULATE and "_encounter_options" in context:
        tools["encounter_options"] = (
            EncounterQuery, "Find and rank encounter groups for specific rooms. Search by group or activity, "
            "page with next_offset, or supply an exact group to explain why it is excluded.", encounter_options,
        )
    if stage == development.FURNISH and "fixture_options" in discovery:
        tools["fixture_options"] = discovery["fixture_options"]
    if "_room_example" in context:
        async def example(query):
            return await context["_room_example"]()

        tools["room_example"] = (
            Model, "Request an authored room for the active spaces. Returns editable rows and a rendered example.", example,
        )
    if stage in {development.PROGRAM, development.FURNISH} or "study_task" in context:
        tools["find_arrangements"] = (
            arrangements.Search, "Search nested layouts by activity ID and/or words for purpose, setting, "
            "capacity, furniture or exact ID. Returns six matches per page. Use stamps for stations or nested results directly for native placement.",
            lambda q: repo.arrangements.search(q, preferences=preferences),
        )
    if stage in {development.PROGRAM, development.FURNISH}:
        if "_fit_options" in context:
            def station_options(query):
                if query.space not in context["workspace"]:
                    raise SpatialError("design", "Select an active space.")
                return context["_fit_options"](query.space)

            tools["station_options"] = (
                StationOptions, "Suggest library stamps for one active space by activity and ID [rows separated "
                "by /, legend]. Returns independent fits [local x,y,turn,most open side].", station_options,
            )
        if "_preview_area" in context:
            tools["preview_area"] = (
                development.AreaPreview, "Render an active space from compiled mapgen. Optional complete area proposal "
                "on a copy. Seed 29 checks variation. Use when native contents affect the design.", context["_preview_area"],
            )
        if "_check_area" in context:
            tools["check_area"] = (
                development.ComposeArea, "Optional dry run of a complete active area submission. Returns its grid, "
                "corner contacts and wall relationships without applying edits.", context["_check_area"],
            )
        tools["study_rooms"] = (
            FurnitureExamples, "Inspect rooms, open areas and nearby fixtures around specific furniture IDs "
            "in up to three map searches. Use for other ways of organizing the same activity.",
            lambda q: furniture_examples.samples(repo, q.queries).rooms.select(repo, q.assets, limit=3),
        )
        tools["furniture_examples"] = (
            FurnitureExamples, "Measure connected furniture footprints and get usable station rows for exact "
            "furniture IDs in authored maps. queries are map keywords such as house or garage.",
            lambda q: furniture_examples.examples(repo, q.queries, q.assets),
        )
        tools["study_groups"] = (SiteQueries, "Find furnished examples by map keyword or ID, e.g. garage, "
                                 "bakery, cabin. Returns local working groups at actual scale.",
                                 lambda q: design_evidence.reference_groups(repo, q.queries))
    if stage in {development.FURNISH, development.SCENE, development.POPULATE}:
        tools["find_asset"] = (FindAsset, "Find exact item IDs by short name.",
                               lambda q: search_assets(repo, q))
    if stage == development.POPULATE and encounters and "exact" in contract["difficulty"]["encounter_types"]:
        tools["find_asset"] = (FindAsset, "Find native IDs, including exact monsters for authorized encounters.",
                               lambda q: search_assets(repo, q))
    if render := context.get("_render_floors"):
        def inspect_image(query):
            x, y, x1, y1 = query.bounds
            if query.z not in context["floor_bounds"] or not (0 <= x1 - x < 24 and 0 <= y1 - y < 24):
                raise SpatialError("query", "Select an occupied floor and a crop of at most 24 by 24 cells.")
            return render((query.z, query.bounds))[0]

        tools["inspect_floor_image"] = (
            ImageCrop, "Render a detailed image of a small area using location-relative coordinates.", inspect_image,
        )
    if capture := context.get("_native_capture"):
        tools["inspect_native_area"] = (
            ImageCrop, "Read actual generated tiles and entities in up to 8 by 8 location-relative cells.",
            lambda query: native_area(capture, query),
        )
    return tools


DRAWING_MODELS = {drawing_workspace.Plan, drawing_workspace.Detail, drawing_workspace.Review}


def parking_bounds(repo, rows):
    """Show the footprint Construction will paint, including stripes and the drive aisle."""
    def bounds(points):
        xs, ys, _ = zip(*(point for point, _ in points))
        return [min(xs), min(ys), max(xs), max(ys)]

    for record in rows:
        row = parking.ParkingRow.model_validate(record)
        widths = [parking.dimensions(parts)["width"] for vehicle in row.vehicles
                  if (parts := repo.vehicle_footprints.get(vehicle.prototype))]
        yield {"access": row.access, "stalls": bounds(row.cells()), "aisle": bounds(row.cells(True)),
               "minimum_drive_width": max([3, *widths])}


def local_edit_prompt(stage, context):
    """Expose indexed records for the edit. Patches still apply to the complete accepted plan."""
    site = context["_site"]
    region = ScopeRegion.model_validate(context["local_region"])
    z = region.z
    cells = points(region.outline(), z)
    bounds = development.outline_bounds(region.outline())
    step = next(s for s in (1, 2, 4, 8) if max(bounds[2] - bounds[0], bounds[3] - bounds[1]) < 32 * s)
    level = dict(site.plan.levels())[z]
    records = {}

    def include(key, entries, relevant):
        for i, entry in enumerate(entries):
            if relevant(entry):
                records[f"{key}:{i}"] = (entry.model_dump(by_alias=True, exclude_defaults=True)
                                          if isinstance(entry, Model) else entry)

    include("spaces", level.spaces, lambda s: not cells.isdisjoint(site.sketch.regions[s.name]))
    include("arrangements", site.plan.arrangements, lambda a: any(
        not cells.isdisjoint(occupied) for instance in site.furnishings.instances[a.name].values()
        for occupied in instance.values()))
    for key in ("equipment", "nested"):
        include(key, getattr(site.plan, key), lambda e: not cells.isdisjoint(site.installations[e.model_dump_json()]))
    if stage in {development.ARCHITECTURE, development.SCENE}:
        include("areas", level.areas, lambda a: not cells.isdisjoint(points(a.outline(), z)))
    if stage == development.ARCHITECTURE:
        for key in ("boundaries", "openings"):
            include(key, getattr(level, key), lambda b: not cells.isdisjoint(b.span(z)[0]))
        include("fixtures", level.fixtures, lambda f: (*f.at, z) in cells)
        include("reserves", level.reserves, lambda p: (*p, z) in cells)
        include("parking", site.plan.parking, lambda row: any(
            p in cells for aisle in (False, True) for p, _ in row.cells(aisle)))
        include("gutters", site.plan.gutters, lambda g: any(p in cells for p, _ in g.tiles()))
        include("access", site.plan.access, lambda a: not cells.isdisjoint(site.access_starts(a)))
    local = {id(spec) for spec, op in site.population_operations if not cells.isdisjoint(placement_cells(op))}
    for key in development.ConstructionPopulation.model_fields:
        include(key, getattr(site.plan.population, key), lambda spec: id(spec) in local)
    return {"brief": context["brief"], "change": context["review_findings"][0],
            "region": context["local_region"], "records": records,
            "map": explain_area(site.sketch, Area(z=z, bounds=bounds, step=step))}


def review_prompt(prompt):
    """Native images carry the layout. Keep observed use and exceptions alongside them."""
    result = {k: v for k, v in prompt.items() if k in {
        "brief", "revision", "difficulty", "issue", "experiment", "impact", "site_contract",
        "surroundings", "frontage_observed", "structural_review", "signs", "lot_evidence", "direction", "fixture_access",
        "reward_paths", "current_primary_rewards", "verify_after_changes", "outstanding_architecture",
        "provisions", "floor_bounds", "revision_scope", "planned_activities_absent", "registered_connections",
        "generated_review", "prior_generated_review",
    }}
    if contract := prompt.get("contract"):
        result["function"] = contract["function"].get("purpose")
        result["difficulty"] = contract["difficulty"]
    if program := prompt.get("program"):
        result["program"] = {k: program[k] for k in ("identity", "occupants", "player_experience") if k in program}
    result["rooms_key"] = "name,z,inclusive bounds,activities,fixture counts,largest clear inclusive xyxy"
    result["rooms"] = []
    for room in prompt["working_spaces"]:
        observed = prompt.get("spatial_evidence", {}).get(room["name"], {})
        result["rooms"].append([room["name"], room["z"], room["bounds"], room["activities"],
                                observed.get("furniture"), observed.get("largest_clear_xyxy")])
    result["sampled_contents_by_space"] = {
        name: {k: v[:2] if k in {"item_sites", "exposed"} else v for k, v in sample.items()}
        for name, sample in prompt.get("sampled_contents_by_space", {}).items()
    }
    result["access"] = {k: v for k, v in prompt.get("circulation", {}).items()
                        if k in {"property_access", "parking"}}
    return result


def construction_prompt(stage, context, model=None):
    """Project the accepted state for the next decision; tools retain the full inputs."""
    if "local_region" in context:
        return local_edit_prompt(stage, context)
    prompt = {key: value for key, value in context.items() if value is not None and value != "" and not key.startswith("_")}
    contract = context.get("contract")
    plan = context.get("current_plan")
    levels = Plan.model_validate(plan).levels() if plan else []
    if stage in {development.PROGRAM, development.ARCHITECTURE} and prompt.get("direction"):
        # Don't anchor room sizes to the early three-cell thumbnail.
        direction = prompt["direction"]
        prompt["direction"] = {k: v for k, v in direction.items() if k not in {"site", "rationale"}}
        if direction.get("site"):
            prompt["direction"]["tradeoff"] = direction["site"]["tradeoff"]
    if plan and stage == development.ARCHITECTURE and "site_intent" in prompt:
        prompt["current_plan"] = {key: value for key, value in plan.items() if key != "siting"}
    if stage == development.REVIEW and "site_intent" in prompt:
        prompt["site_intent"] = {key: value for key, value in prompt["site_intent"].items()
                                 if key != "setback_and_orientation"}
    if contract:
        if stage == development.PROGRAM:
            activity_fields = ("id", "purpose", "required_stock_roles")
        elif stage == development.ARCHITECTURE:
            activity_fields = ("id", "purpose", "requirements", "alternative_requirements", "required_stock_roles")
        elif stage == development.FURNISH:
            activity_fields = ("id", "requirements", "alternative_requirements", "suitable_roles",
                               "furniture_activity", "required_stock_roles")
        elif stage == development.POPULATE:
            activity_fields = ("id", "required_stock_roles", "suitable_stock_roles")
        else:
            activity_fields = ("id", "purpose")
        if stage in {development.PROGRAM, development.ARCHITECTURE}:
            activity_fields += ("primary_reward_tier",)
        performed = {activity for _, level in levels for space in level.spaces
                     for activity in (*space.activities, *space.supports)} if plan else None
        prompt["contract"] = {
            **contract,
            "activities": [
                {key: activity[key] for key in activity_fields if key in activity and activity[key]}
                for activity in contract["activities"]
                if performed is None or stage == development.ARCHITECTURE or activity["id"] in performed
            ],
        }
    if plan and stage != development.ARCHITECTURE:
        program = prompt.get("program", {})
        intent = {
            entry["name"]: {key: entry[key] for key in ("purpose", "capacity", "relationships", "access", "requirements")}
            for entry in program.get("spaces", [])
        }
        if program:
            prompt["program"] = {key: value for key, value in program.items() if key != "spaces"}
        prompt.pop("current_plan")
        prompt["working_spaces"] = [
            {"name": space.name, "z": z, "bounds": development.outline_bounds(space.outline()),
             "approach": space.approach, "activities": space.activities, "supports": space.supports,
             **({"intent": intent.pop(space.name)} if space.name in intent else {})}
            for z, level in levels for space in level.spaces
        ]
        if intent:
            prompt["program"]["unmatched_space_intent"] = intent
        if stage in {development.FURNISH, development.POPULATE, development.SCENE}:
            prompt["arrangements"] = plan.get("arrangements", [])
            for key in ("equipment", "nested"):
                if key in plan:
                    prompt[key] = plan[key]
            if "population" in plan:
                prompt["population"] = plan["population"]
    if program := prompt.get("program", {}):
        if program.get("study") and plan:
            prompt["program"] = {**program, "study": {k: v for k, v in program["study"].items()
                                                       if k not in {"areas", "patterns", "drawings"}}}
    # Once built, actual geometry and the chosen concept supersede the preliminary study.
    if plan and program.get("study") and stage in {
        development.FURNISH, development.POPULATE, development.SCENE, development.REVIEW,
    }:
        if stage == development.REVIEW or context.get("direction"):
            fields = ("identity", "occupants", "player_experience")
            if stage != development.REVIEW:
                fields += ("loot", "threats")
            prompt["program"] = {key: program[key] for key in fields if key in program}
        if stage != development.FURNISH:
            for space in prompt["working_spaces"]:
                if stage == development.REVIEW:
                    space.pop("intent", None)
                elif intent := space.get("intent"):
                    space["intent"] = {key: intent[key] for key in ("purpose", "access")}
    if stage in {development.SCENE, development.REVIEW} and prompt.get("direction"):
        # The designer can see what matters to the visit without the author's defense of the layout.
        direction = prompt["direction"]
        fields = ("history_and_identity", "approach_and_reveal")
        if stage == development.SCENE:
            fields += ("risk_reward_and_retreat",)
        prompt["direction"] = {key: direction[key] for key in fields if key in direction}
    if focus := context.get("develop_only"):
        for key in ("arrangements", "equipment", "nested"):
            if key in prompt:
                prompt[key] = [] if context.get("empty_workspace") else [
                    spec for spec in prompt[key] if spec["space"] in focus]
        active = set()
        for space in prompt["working_spaces"]:
            if space["name"] in focus:
                active.update(space["activities"])
            else:
                space.pop("intent", None)
        prompt["contract"]["activities"] = [a for a in prompt["contract"]["activities"] if a["id"] in active]
    if stage == development.REVIEW and plan:
        return review_prompt(prompt)
    if model in DRAWING_MODELS:
        function = prompt.pop("contract")["function"]
        prompt["use"] = {k: function[k] for k in ("id", "purpose", "required_activities") if k in function}
        prompt.pop("difficulty", None)
        prompt.pop("architectural_drawing", None)
    return design_context.project(stage, model, prompt)


@asynccontextmanager
async def provider():
    from openai import AsyncOpenAI

    key = os.environ.get("OPENAI_API_KEY")
    if not key:
        logging.getLogger(__name__).warning("Location design request blocked: OPENAI_API_KEY is not set.")
        raise SpatialError("provider", "AI design is unavailable.")
    async with AsyncOpenAI(api_key=key, base_url="https://api.openai.com/v1", timeout=90.0, max_retries=0) as client:
        yield lambda request: request.run(client)


async def compare_rooms(run_decision, repo, context, sketch, budget):
    # Use the existing trial call. Hide chronology, plans and author reasoning from the judge.
    before, after = context["_compare_rooms"]
    candidates = [(before, context["_before_contents"], context.get("prior_generated_review")),
                  (after, context["sampled_contents_by_space"], context.get("generated_review"))]
    candidate = "B"
    if os.urandom(1)[0] % 2:
        candidates.reverse()
        candidate = "A"
    evidence = {"construction_workflow": True, "references": [], "brief": context["brief"],
                "include_encounters": context.get("include_encounters", True),
                "requested_outcome": context["experiment"], "_floor_images": []}
    for label, (images, contents, samples) in zip(("A", "B"), candidates):
        evidence[label] = contents
        if samples:
            evidence.setdefault("generated_review", {})[label] = samples
        evidence["_floor_images"].extend(FloorImage(i.z, i.bounds, f"Map {label}", i.png) for i in images)
    verdict = await decide(run_decision, repo, development.REVIEW, development.RoomComparison, evidence, sketch, budget)
    adopt = verdict.winner == candidate
    return development.TrialVerdict(**verdict.model_dump(exclude={"winner", "findings"}),
                                    findings=verdict.findings if adopt else [],
                                    choice="adopt_candidate" if adopt else "keep_original")


def _stage_tools(repo, stage, model, context, sketch, selected, rules, semantic, local_repair):
    construction = context.get("construction_workflow", False)
    decision = context.get("_decision")
    history = context.get("_history")
    disabled = set()
    handlers = {}

    def offer_repair(name, enabled):
        # Declare possible repairs up front for a stable prefix, but authorize only
        # those that have a valid base and apply to the current failure.
        if enabled:
            return True
        if history is None:
            return False
        disabled.add(name)
        return True

    def restrict_tools(allowed):
        if history is not None and history.messages:
            disabled.update(handlers.keys() - allowed)
            return handlers
        return {k: v for k, v in handlers.items() if k in allowed}

    rejected = context.get("rejected_proposal")
    if not construction and (not semantic or stage == "program"):
        handlers["find_asset"] = (
            FindAsset, "Find supported game IDs by short search terms.", lambda q: search_assets(repo, q),
        )
        if not semantic:
            handlers["inspect_asset"] = (InspectAsset, "Inspect actual tile or gameplay asset properties.",
                                         lambda q: inspect_asset(repo, q))
    inspect_area = not semantic or stage in {"redevelop", "semantic_review", "conversation"}
    if inspect_area and (not construction or context.get("current_plan") or context.get("read_only_checkpoint")):
        handlers["describe_area"] = (
            Area, "Inspect exact cells, occupancy and protected positions in a bounded rectangle. "
            "At most 32 samples per side; use step 2 or 4 for a larger area.", lambda q: explain_area(sketch, q),
        )
    handlers["submit_design"] = (model, "Submit the complete, typed output for this stage.", None)
    if stage in {"program", "redevelop"}:
        handlers["find_layouts"] = (
            ReuseQuery, "Find authored layouts for one kind and up to four exact activities. This does not check fit.",
            lambda q: planner.find_layouts(repo, q.activities, q.kind),
        )
    if stage == development.REVIEW and issubclass(model, development.SiteReview):
        handlers = {"submit_design": handlers["submit_design"]}
    elif stage in {development.CRITIQUE, development.INDEPENDENT, *development.BRIEFING} or model in {
        development.Composition, development.SketchChoice,
    }:
        handlers = {"submit_design": handlers["submit_design"]}
        if "_test_study" in context:
            handlers["test_study"] = (development.Trial, "Check one independent change on a copy. Returns "
                                     "actual plan, clear areas and unmet needs or the construction error.",
                                     context["_test_study"])
    elif construction:
        if decision and rules.plans:
            for lookup in decision.lookups:
                if lookup["tool"] == "find_locations" and isinstance(lookup["result"], list):
                    selected.update(match["id"] for match in lookup["result"])
        handlers.update(_construction_tools(repo, stage, context, selected, rules))
        if (rules.full_plans and stage in {development.PROGRAM, development.ARCHITECTURE}
                and not context.get("current_plan")):
            handlers["study_patterns"] = (
                PatternQuery, "Find two authored architectural precedents by type, pattern or use.",
                lambda q: [precedents.KEY, precedents.examples(repo, precedents.rank("", q.query)[:2])],
            )
        if (model in {development.DesignProgram, development.ComposeArea, development.Scene}
                and offer_repair("replace_assets", rejected and (context.get("issue") or {}).get("code") == "asset")):
            handlers["replace_assets"] = (
                development.AssetCorrection, "Resubmit the rejected design with only ID replacements (old ID to verified "
                "new ID) in drawing legends, seeds, scene items, ground terrain or furniture.", None,
            )
        if model == development.DesignProgram and offer_repair("correct_stations", rejected):
            handlers["correct_stations"] = (
                development.StationCorrection, "Resubmit the program replacing only the named space drawings. "
                "Keep all other spaces and decisions.", None,
            )
        if model in {development.ShellAdjustment, development.ArchitecturalRevision}:
            handlers["patch_shell"] = (
                development.ShellPatch, "Apply edits to rejected_proposal or else current_plan. Each replaces one "
                "whole record by zero-based index, including arrangements. Null value deletes, omit index "
                "to append. Set z for floor records. Indices are before deletions.", None,
            )
        if model == development.FirstLayout and offer_repair("patch_study", context.get("selected_geometry") or rejected):
            handlers["patch_study"] = (
                development.StudyPatch, "Submit a partial architectural revision to rejected_proposal if present, "
                "otherwise selected_geometry. Replace complete records by zero-based index. Null value deletes, "
                "omit index to append. All indices before deletions. Set z for floor records. Shifts replace "
                "offsets by station or space name, null removes a shift. Supply complete redraw and "
                "compact_spaces lists if changing them.", None,
            )
        if model == development.FirstLayout and context.get("study_task") in (None, "first"):
            handlers["rethink_fit"] = (
                development.Replan, "Return to the program to change patterns if no good layout can fit them.", None,
            )
        if stage in {development.FURNISH, development.POPULATE, development.SCENE}:
            handlers["revisit_stage"] = (
                development.RequiredRevisit, "Only for an unmet explicit requirement or impossible construction. "
                "Describe the unmet outcome and why local tools cannot satisfy it. No preferred coordinates.", None,
            )
            editable = any(context.get(key) for key in (
                "rejected_proposal", "revision", "review_findings", "develop_only", "local_region",
            ))
            if (stage != development.SCENE and model != development.ComposeArea
                    and offer_repair("patch_design", editable)):
                description = "Edit the accepted or rejected submission. Keep unmentioned declarations."
                schema = development.PopulationEdit
                if stage == development.FURNISH:
                    schema = (development.FurnishingEdit if model == development.Furnishings
                              else development.FurnishingFitEdit)
                    description += " Replace a furnishing by reusing its name."
                if issubclass(schema, development.PopulationEdit):
                    description += (" To replace a population declaration, remove its field:index (zero-based, "
                                    "for example stock:0) in the chosen base and add its replacement.")
                handlers["patch_design"] = (schema, description, None)
    if model == drawing_workspace.Detail and offer_repair("patch_detail", rejected):
        handlers["patch_detail"] = (
            development.DetailPatch, "Amend the last rejected detail submission. Replace siting or individual "
            "edits. Use zero-based indices before deletions. Null value deletes, omit index to append.", None,
        )
    if model == drawing_workspace.Review and context.get("sketch_revision") is None:
        handlers["redraw_architecture"] = (
            drawing_workspace.Plan, "Replace the entire design for a different footprint or set of levels.", None,
        )
    if model == development.DrawSite and offer_repair("patch_drawing", rejected):
        handlers["patch_drawing"] = (
            development.DrawingPatch, "Repair rejected paint only. Use z and zero-based stroke index. A value "
            "replaces one stroke, null deletes it and omitting index appends.", None,
        )
    if model == direct_drawing.Registration:
        handlers = {k: v for k, v in handlers.items() if k in {
            "submit_design", "browse_structures", "browse_tiles", "inspect_activities", "find_classified_assets",
        }}
        if offer_repair("patch_registration", rejected):
            handlers["patch_registration"] = (
                development.RegistrationPatch, "Repair rejected_proposal. Replace by original zero-based record "
                "index, null deletes, omit index to append. Specify z for floor records. For corrections, "
                "the outer index selects an existing correction. To correct a paint stroke, omit the outer "
                "index and put the stroke index, z and replacement paint inside value.", None,
            )
            if rejected and decision and len(decision.failures) < 3:
                disabled.add("submit_design")
    if "local_region" in context:
        submit = {development.ARCHITECTURE: "patch_shell", development.SCENE: "submit_design"}.get(stage, "patch_design")
        handlers = {key: handler for key, handler in handlers.items()
                    if key in {submit, "browse_tiles", "find_classified_assets"}}
    if context.get("experiment"):
        handlers.pop("revisit_stage", None)
    # A narrow repair should not retransmit the entire site survey and tool catalog.
    repair = (model == development.FirstLayout and context.get("rejected_proposal") is not None
              and (context.get("issue") or {}).get("code") in {"geometry", "parking", "access", "arrangement"}
              and decision and len(set(decision.failures[-2:])) == len(decision.failures[-2:]))
    if repair:
        # A first repair is local. Restore full submission on persistent trouble.
        allowed = {"patch_study", "browse_tiles"}
        if len(decision.failures) >= 3:
            allowed.add("submit_design")
        handlers = restrict_tools(allowed)
    if model == development.SpatialChoice:
        handlers = {
            "compare_layout": (development.Alternative, "Check a named change against the current construction. "
                               "Independent calls compare alternatives from the same base.", context["_trial"]),
            "submit_design": handlers["submit_design"],
            "revisit_stage": handlers["revisit_stage"],
        }
    if stage == "intent":
        hint = context.get("context_hint")
        if hint:
            selected.add(hint["id"])

        def find_sites(query):
            matches = locations(repo, query.query)[:8]
            selected.update(match["id"] for match in matches)
            return matches

        def inspect_site(query):
            if query.id not in selected:
                raise SpatialError("query", "Find the location by name before inspecting its footprint.")
            return reference_summary(repo, query.id, furnished=rules.furnished_examples)

        handlers["find_locations"] = (LocationQuery, "Find up to eight existing fixed locations by name or ID.", find_sites)
        handlers["inspect_location"] = (LocationID, "Summarize the floors and dimensions of a discovered site.", inspect_site)
        if not rules.plans:
            handlers["find_target"] = (
                LocationQuery, "Find the ID of an existing location the user wants to edit.",
                lambda q: [row["id"] for row in find_sites(q)],
            )
    if not construction and ((selected and not semantic) or stage == "intent"):
        handlers["describe_reference"] = (
            ReferenceArea, "Survey a known site's terrain and furniture; use step 4 or 8 for a whole floor.",
            lambda q: reference_area(repo, q, selected),
        )
    if "_inspect_drawing" in context:
        inspection = {
            drawing_workspace.Detail: development.DrawingInspection,
            drawing_workspace.Review: development.DrawingInspection,
            development.FurnishDrawing: development.FurnishingInspection,
            direct_drawing.Registration: spatial_observations.Inspection,
        }.get(model)
        if inspection:
            handlers["inspect_drawing"] = (
                inspection, "Inspect an area, openings, clear wall runs or routes on the current plan. "
                "Use at for detail, to for a route, avoid for temporary closures. All take cells, region IDs "
                "or drawing element IDs (z:id if repeated). The accepted plan stays unchanged.",
                context["_inspect_drawing"],
            )
    handlers = design_context.decision_tools(handlers, stage, model, rules)
    if local_repair:
        allowed = {"patch_registration", "patch_shell", "browse_tiles", "inspect_asset", "find_classified_assets"}
        if stage == development.POPULATE:
            submit = "submit_design" if model == development.PopulationEdit else "patch_design"
            allowed = {submit, "stock_options", "encounter_options", "find_classified_assets", "inspect_asset", "find_asset"}
        handlers = restrict_tools(allowed)
    return handlers, repair, disabled


def _lookup_limit(stage, model, context, semantic):
    if stage in {*development.BRIEFING, development.INDEPENDENT}:
        return 0
    if model == development.SpatialChoice:
        return 2
    if model in {development.FurnishDrawing, development.ComposeArea}:
        return 5
    if context.get("construction_workflow"):
        if stage == development.REVIEW and issubclass(model, development.SiteReview):
            return 0
        # A catalog search may need a second batch to inspect a result or preview a proposal.
        return {
            development.CRITIQUE: int("_test_study" in context),
            development.INFER: 1, development.PROGRAM: 1, development.ARCHITECTURE: 1, development.SCENE: 1,
        }.get(stage, 2)
    if semantic:
        return {"intent": 3, "program": 1, "redevelop": 1, "semantic_review": 1, "conversation": 1}.get(stage, 0)
    return MAX_STAGE_LOOKUPS


async def decide(run_decision, repo, stage, model, context, sketch, budget):
    from .decision import Decision
    from .furnisher import Furnisher

    rules = design_context.policy(context)
    history = context.get("_history")
    decision = context.get("_decision")
    context = design_context.restricted(context, rules)
    if not context.get("construction_workflow"):
        context = {k: v for k, v in context.items() if k != "_reference_policy"}
    if stage == development.INDEPENDENT:
        # Judge the intent and its physical evidence independently of the author's conversation.
        if not context.get("_floor_images"):
            raise SpatialError("rendering", "Independent architectural review needs the rendered floors.")
        intent = {k: context[k] for k in (
            "brief", "revision", "site_constraints", "include_encounters", "property_program", "architectural_style",
            "architectural_grammar", "architectural_brief",
            "architectural_decision", "site_scale", "drawn_stairs", "drawing_feedback", "review_focus",
        ) if k in context}
        reserved = intent.get("drawing_feedback", {}).get("reserved_fixtures")
        label = "Floor with reserved fixtures" if reserved else "Unfurnished floor"
        context = {**intent, "construction_workflow": True, "references": [], "_floor_images": [
            FloorImage(img.z, img.bounds, label, img.png) for img in context["_floor_images"]
        ]}
    construction = context.get("construction_workflow", False)
    selected = {item["id"] if isinstance(item, dict) else item for item in context.get("references", [])}
    if model == development.TrialVerdict and context.get("_compare_rooms"):
        return await compare_rooms(run_decision, repo, context, sketch, budget)

    local_repair = design_context.repair_prompt(model, context)
    handlers, repair, disabled = _stage_tools(repo, stage, model, context, sketch, selected, rules,
                                             budget.semantic, local_repair)
    lookup_limit = _lookup_limit(stage, model, context, budget.semantic)
    prompt = construction_prompt(stage, context, model) if construction else context
    if model == development.ShellAdjustment:
        prompt = {k: v for k, v in prompt.items() if k in {
            "brief", "issue", "revision_reason", "rejected_proposal", "current_plan", "site_constraints",
            "outstanding_requirements", "recovery", "surroundings", "review_findings", "revision_history",
        }}
        if "rejected_proposal" in prompt:
            # Retain the valid starting point when local edits repeatedly fail.
            if "recovery" not in prompt:
                prompt.pop("current_plan", None)
            prompt["rejected_proposal"] = {k: v for k, v in prompt["rejected_proposal"].items()
                                           if k in model.model_fields}
    if repair:
        prompt = {k: v for k, v in prompt.items() if k in {
            "brief", "issue", "strategy", "site_constraints", "rejected_proposal", "change_requested",
            "equipment", "trial_fit", "recovery", "validated_parking_moves",
        }}
        prompt["rejected_proposal"] = development.FirstLayout.model_validate(
            prompt["rejected_proposal"]).model_dump(mode="json", by_alias=True, exclude_defaults=True)
        if rows := prompt["rejected_proposal"].get("parking"):
            prompt["parking_bounds_inclusive"] = list(parking_bounds(repo, rows))
    if (model == development.ArchitecturalRevision and "local_region" not in context
            and (context.get("experiment") or context.get("rejected_proposal"))):
        prompt = {key: value for key, value in prompt.items() if key in {
            "brief", "revision", "issue", "experiment", "review_findings", "revision_history", "site_constraints",
            "surroundings", "rejected_proposal", "current_plan", "revision_scope", "revision_reason",
        }}
        if "rejected_proposal" in prompt:
            prompt.pop("current_plan", None)
    if model == development.TrialVerdict:
        prompt = {key: value for key, value in prompt.items() if key in {
            "brief", "revision", "issue", "experiment", "rooms", "rooms_key", "surroundings", "verify_after_changes",
            "sampled_contents_by_space", "frontage_observed", "reward_paths", "impact",
            "generated_review", "prior_generated_review",
        }}
    if repair or (model in {development.ShellAdjustment, development.ArchitecturalRevision}
                  and "local_region" not in context):
        prompt["recent_errors"] = decision.failures[-3:] if decision else []
        if rejected := prompt.get("rejected_proposal"):
            prompt["spatial_checks"] = development.spatial_checks(rejected)
    lookups = [row for row in decision.lookups if row["tool"] in handlers] if decision else []
    if repair:
        lookups = [row for row in lookups if row["tool"] == "browse_tiles"][-1:]
    images = context.get("_floor_images", [])
    if local_repair:
        prompt = local_repair
        images = []
        lookups = []
    discovered = {}
    if construction and handlers.keys() & {
        "browse_tiles", "browse_structures", "fixture_options", "find_classified_assets", "inspect_asset",
    }:
        discovered = context.get("_discovered_assets", {})
        # An older paused decision may have results but no draft-wide ID history yet.
        for row in lookups:
            design_context.remember_assets(repo, discovered, row)

    def resolve(payload):
        if isinstance(payload, (development.DetailPatch, development.RegistrationPatch, development.DrawingPatch,
                                development.StationCorrection)):
            return payload.apply(context["rejected_proposal"])
        if isinstance(payload, development.ShellPatch):
            source = context.get("rejected_proposal") or context["current_plan"]
            return payload.apply(source, model)
        if isinstance(payload, development.StudyPatch):
            return payload.apply(context.get("rejected_proposal") or context["selected_geometry"])
        if isinstance(payload, development.AssetCorrection):
            return payload.apply(model, context["rejected_proposal"])
        if stage == "intent" and not payload.clarification:
            if not rules.plans:
                payload.references = []
            chosen = set(payload.references) | ({payload.target.id} if payload.target else set())
            if not chosen <= selected:
                raise SpatialError("intent", "Discover or open each chosen location before using it.")
        return payload

    options = dict(
        repo=repo, stage=stage, model=model, construction=construction, budget=budget, checkpoint=decision,
        include_encounters=context.get("include_encounters", True),
        prompt=prompt, images=images, lookups=lookups, discovered=discovered,
        lookup_limit=lookup_limit, handlers=handlers, disabled=disabled, components=rules.use_components, resolve=resolve,
    )
    if history is not None:
        options["history"] = history
    if model is development.SiteVerdict and not local_repair:
        options["review_crops"] = context.get("_review_crops", [])
    if model is development.FurnishDrawing and "_furnish" in context and "inspect_drawing" in handlers:
        request = Furnisher(**options, check=context["_furnish"], render=context.get("_render_reference"))
    elif model is development.ComposeArea and "check_area" in handlers:
        request = Furnisher(**options, check=context["_check_area"], render=context.get("_preview_area"))
    else:
        request = Decision(**options)
    # Compose once, after scoping repairs, filtering references and registering any trial tools.
    request.instructions = instructions.build(
        stage, model, context, prompt, request.handlers, rules, semantic=budget.semantic,
        local_repair=local_repair, repair=repair,
    )
    return await run_decision(request)
