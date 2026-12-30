"""Advisory setting discovery and the designer's choices. No placement or completion rules."""

import re
from collections import Counter, defaultdict
from typing import Annotated, Literal

from pydantic import Field

from . import furniture_examples, parking
from .design import Model, Name, SpatialError
from .repository import display_text

from location_design import physical_roles


class Intent(Model):
    name: Name = Field(description="Short stable label for a significant setting, including original ones.")
    space: Name | None = Field(description="Program space or null for a property-wide decision.")
    emphasis: Literal["defining", "supporting", "distinctive"] = "defining"
    expression: str = Field(min_length=1, max_length=240, description="Purpose and visible physical relationship.")


class Search(Model):
    concepts: list[Annotated[str, Field(min_length=1, max_length=200)]] = Field(min_length=1, max_length=4)
    context: str | None = Field(default=None, max_length=600, description="Local use, available space or constraints.")


def amend(existing, changes, remove, spaces):
    touched = set(remove) | {s.name for s in changes}
    if any(s.space and s.space not in spaces and s.name in touched for s in existing):
        raise SpatialError("design", "Change only intentions for active spaces or the whole property.")
    result = {s.name: s for s in existing if s.name not in remove}
    if len({s.name for s in changes}) != len(changes):
        raise SpatialError("design", "Choose distinct setting names.")
    for entry in changes:
        if entry.space is not None and entry.space not in spaces:
            raise SpatialError("design", f"Choose an active space for {entry.name} or null for site-wide intent.")
        result[entry.name] = entry
    if len(result) > 24:
        raise SpatialError("design", "Combine related settings into at most 24 intentions.")
    return list(result.values())


def project(intents, focus=None):
    return [s.model_dump() for s in intents if not focus or not s.space or s.space in focus]


NOISE = {"an", "in", "to", "at", "for", "of", "and", "the", "with", "room", "area", "station", "corner"}


def words(text):
    def singular(word):
        if word.endswith(("ches", "shes", "xes")):
            return word[:-2]
        return word if word.endswith("ss") else word.removesuffix("s")

    return {singular(w) for w in re.findall("[a-z0-9]+", text.lower()) if len(w) > 1 and w not in NOISE}


KINDS = ("furniture", "terrain", "item_group", "item", "vehicle")


def related_states(repo, asset):
    """Only offer actual targets of registered state transitions."""
    tile = repo.tile_catalog.get(asset, {})
    states = {k: tile.get(k) for k in ("open", "close", "transforms_into")}
    for key in ("bash", "deconstruct"):
        rule = tile.get(key)
        if isinstance(rule, dict):
            states[key] = rule.get("furn_set" if tile["layer"] == "furniture" else "ter_set")
    return {k: v for k, v in states.items() if isinstance(v, str) and v in repo.tile_catalog
            and v not in ("f_null", "t_null", asset) and repo.tile_catalog[v]["//design"]["placement"] != "internal"}


def equipment_info(parts):
    xs, ys = zip(*parts)
    return {"bounds_from_pivot_east": [min(xs), min(ys), max(xs), max(ys)], "occupied": len(parts)}


def equipment_option(repo, ident):
    parts = repo.vehicle_footprints[ident]
    name = display_text(repo.asset_details.get(("vehicle", ident), {}).get("name")) or ident
    return {"id": ident, "kind": "vehicle", "name": name, "place_as": "equipment",
            "design": repo.design.metadata("vehicle", ident), "prototype_offsets": sorted(parts),
            **parking.dimensions(parts), **equipment_info(parts)}


def index(repo):
    """Build only on first free-text search. Refresh with the underlying repository."""
    with repo.lock:
        if repo.setting_index is not None:
            return repo.setting_index
        postings = defaultdict(set)
        for kind in KINDS:
            if kind in ("terrain", "furniture"):
                assets = (a for a, t in repo.tile_catalog.items() if t["layer"] == kind)
            else:
                assets = repo.assets[kind]
            for asset in assets:
                tile = repo.tile_catalog.get(asset, {}) if kind in ("terrain", "furniture") else {}
                name = display_text((tile or repo.asset_details.get((kind, asset), {})).get("name"))
                meta = repo.design.metadata(kind, asset)
                if asset.startswith(("debug_", "test_")) or meta.get("placement") in ("component", "internal"):
                    continue
                labels = [asset, name, *meta.get("roles", ()), *meta.get("activities", ())]
                labels.extend(repo.design.descriptions(kind, asset))
                for term in words(" ".join(labels)):
                    postings[term].add((kind, asset))
        for layout in repo.arrangements.layouts.values():
            stamp = repo.arrangements.stamp(layout)
            if not stamp and not repo.arrangements.native(layout):
                continue
            assets = list(stamp["legend"].values()) if stamp else []
            labels = [layout.id, layout.purpose or "", *layout.tags, *layout.activities, *assets]
            for asset in assets:
                labels.extend(repo.design.metadata("furniture", asset).get("roles", ()))
            for term in words(" ".join(labels)):
                postings[term].add(("layout", layout.id))
        repo.setting_index = postings
        return postings


def search(repo, request, function, activities):
    """Follow matches into actual geometry, related rooms and compatible contents."""
    postings = index(repo)
    active = set(activities)
    roles = {role for name in active & repo.design.public["location_activity"]
             for role in physical_roles(repo.design.activity(name)["definition"])}
    hints = words(request.context or "")
    samples = furniture_examples.samples(repo, furniture_examples.related_maps(function))
    rooms = furniture_examples.room_samples(repo, function)
    observed = Counter()
    for building in furniture_examples.building_samples(repo, function).values():
        observed.update(building.stock)
    result = {}
    for concept in request.concepts:
        terms = words(concept)
        hits = Counter(key for t in terms for key in postings.get(t, ()))
        context = Counter(key for t in hints for key in postings.get(t, ()) if key in hits)

        def priority(key):
            kind, ident = key
            if kind == "layout":
                relevant = active.intersection(repo.arrangements.layouts[ident].activities)
            elif kind in ("furniture", "vehicle"):
                relevant = roles.intersection(repo.design.metadata(kind, ident).get("roles", ()))
            else:
                relevant = active.intersection(repo.design.metadata(kind, ident).get("activities", ()))
            return (ident != concept, -hits[key], -len(terms & words(ident)),
                    not relevant, -context[key], len(ident), ident)

        info = {}
        matches = defaultdict(list)
        for key in sorted(hits, key=priority):
            kind, ident = key
            if hits[key] < min(2, len(terms)) and ident != concept:
                continue
            if len(matches[kind]) < 3:
                matches[kind].append(ident)
        layouts = matches.pop("layout", [])
        fixtures = list(matches.get("furniture", []))
        if not layouts and len(terms) > 1:
            # No close match. Keep partial leads separate so a shared word never
            # implies the assembly itself exists.
            partial = [ident for kind, ident in sorted(hits, key=priority)
                       if kind == "layout" and active.intersection(repo.arrangements.layouts[ident].activities)]
            if partial:
                info["partial_station_ids"] = partial[:3]
        if layouts:
            layout = repo.arrangements.layouts[layouts[0]]
            stamp = repo.arrangements.stamp(layout)
            info.update(station_ids=layouts, purpose=layout.purpose, activities=layout.activities, stamp=stamp)
            if stamp:
                fixtures.extend(a for a in stamp["legend"].values() if a not in fixtures)
            else:
                info.pop("stamp")
                info["native_only"] = layout.id
            native = repo.arrangements.native(layout)
            if native:
                info["nested"] = dict(layout=layout.id, size=native[0], turns=list(native[1]),
                                      stock=any(e for vs in native[1].values() for _, e in vs))
        if matches:
            info["name_or_role_matches"] = dict(matches)
        if vehicles := {v: equipment_option(repo, v) for v in matches.get("vehicle", [])
                        if repo.vehicle_footprints.get(v)}:
            info["equipment"] = vehicles
        if states := {a: links for a in [*fixtures, *matches.get("terrain", [])]
                      if (links := related_states(repo, a))}:
            info["state_targets"] = states
        if fixtures:
            if example := rooms.select(repo, fixtures, limit=1):
                sample = example["examples"][0]
                if len(set(sample["A_onward"]).intersection(fixtures)) >= min(2, len(fixtures)):
                    info["authored"] = sample
            info["observed_sizes"] = {a: samples.sizes[a].most_common(2) for a in fixtures if samples.sizes.get(a)}
            stock = defaultdict(list)
            for (asset, group), _ in observed.most_common():
                if asset in fixtures and len(stock[asset]) < 3 and repo.design.compatible(
                    asset, group, active, function=function,
                ):
                    stock[asset].append(group)
            if any(stock.values()):
                info["observed_stock"] = {a: groups for a, groups in stock.items() if groups}
        limits = {}
        for kind, ids in (("item_group", matches.get("item_group", [])), ("furniture", fixtures)):
            for asset in ids:
                placement = repo.design.metadata(kind, asset).get("placement")
                if placement and placement != "normal":
                    limits[asset] = placement
        if limits:
            info["check_placement"] = limits
        result[concept] = info or {"gap": "Try a shorter term, component, activity or asset ID."}
    return result
