"""Retrieve resolved rooms from the native worker. All observations are disposable."""

import asyncio
import logging
from collections import Counter
from dataclasses import dataclass
from itertools import islice, zip_longest
from math import log

from . import furniture_examples
from .design import OMT_SIZE
from .engine_preview import PreviewEngine, segments
from .generation_content import fingerprint
from .room_examples import Rooms
from .settings import words


@dataclass
class Example:
    request: dict
    whole: bool
    assets: frozenset
    grid: tuple
    x: int
    y: int
    outside: bool | None = None

    def geometry(self):
        """Transfer furniture only. The surrounding wall frame is context."""
        return {"rows": ["".join(c if c.isupper() else "." for c in row[1:-1]) for row in self.grid[1:-1]],
                "legend": {chr(65 + i): a for i, a in enumerate(sorted(self.assets))}}


def candidates(repo, function, keywords=()):
    """Interleave related property types so prolific families cannot crowd out others."""
    families = [q.replace(" ", "_") for q in furniture_examples.room_queries(function)]
    queries = [*keywords, *families]
    seen = set()
    with repo.lock:
        for group in zip_longest(*(repo.maps(q, 100) for q in queries)):
            for item in group:
                if not item or item["kind"] != "overmap" or item["key"] in seen:
                    continue
                seen.add(item["key"])
                if "roof" in item["id"]:
                    continue
                if item["id"] not in keywords and not any(q in item["id"] for q in families):
                    continue
                if "house" in families and item["id"] not in keywords and not item["id"].startswith(("house", "cabin")):
                    continue
                raw = repo.raw_map(item["key"])
                try:
                    parts = segments(item, raw)
                except ValueError:
                    continue
                for part in parts:
                    if part["id"] in ("null", None):
                        continue
                    yield {**part, "seed": 1}
                    if any(k in raw.get("object", {}) for k in ("nested", "place_nested")):
                        yield {**part, "seed": 12345}


def outside(repo, terrain):
    families = Counter(repo.structural_families.get(t) for t in terrain)
    if families["outside"] or families["floor"]:
        return families["outside"] > families["floor"]


def rank(examples, workspace, intentions, site=None):
    """Compare actual fitted groups before considering weaker matches on room vocabulary."""
    activities = {s.name: s.activities for _, level in site.plan.levels() for s in level.spaces} if site else {}
    required = set(site.contract["function"]["definition"]["required_activities"]) if site else set()
    defining = {i["space"] for i in intentions if i.get("emphasis") == "defining"}
    vocabulary = {a: words(a) for e in examples for a in e.assets}
    targets = []
    for name, area in workspace.items():
        grid = area.get("rows_from_minus_one")
        if not grid:
            continue
        anchors = set(area.get("footprints", {}))
        # Repeated fixtures (merchandise runs, planting beds) can define a room by themselves.
        counts = Counter(c for row in grid for c in row)
        repeat = {asset for c, asset in area.get("legend", {}).items() if counts[c] >= 4}
        terms = words(name + " " + " ".join(i["expression"] for i in intentions if i["space"] == name))
        wanted = {a for a, tokens in vocabulary.items() if tokens & terms}
        if anchors or wanted:
            setting = outside(site.sketch.repo, (site.sketch.cells[p].terrain
                                               for p in site.sketch.regions[name])) if site else None
            uses = activities.get(name, ())
            priority = (bool(uses), name in defining, bool(required.intersection(uses)),
                        len(uses), area.get("scale", {}).get("cells", 0))
            targets.append((name, anchors, wanted, repeat, len(grid[0]), len(grid),
                            sum(row.count("+") for row in grid), setting, priority))
    frequency = Counter(a for e in examples for a in e.assets)
    weights = {a: 1 + log((1 + len(examples)) / (1 + n)) for a, n in frequency.items()}
    ranked = []
    for e in examples:
        for name, anchors, wanted, repeat, w, h, doors, setting, priority in targets:
            if setting is not None and e.outside is not None and setting != e.outside:
                continue
            if anchors and not anchors.intersection(e.assets):
                continue
            common = (anchors | wanted) & e.assets
            repeated = {a for a, c in zip(sorted(e.assets), "ABCDEFGHIJKLMNOPQRSTUVWXYZ")
                        if a in repeat and sum(row.count(c) for row in e.grid) >= 3}
            if not common or (len(common) == 1 and not repeated and len(anchors) > 2):
                continue
            match = sum(weights[a] * (1 if a in anchors else .7) for a in sorted(common))
            match += sum(weights[a] for a in sorted(repeated))
            shape = min(abs(log(len(e.grid[0]) / width)) + abs(log(len(e.grid) / height))
                        for width, height in ((w, h), (h, w)))
            openings = abs(sum(row.count("+") for row in e.grid) - doors)
            score = match * (w * h) ** .18 / (len(e.assets) ** .35 * (1 + shape + .1 * openings))
            ranked.append(((priority, score * (1.3 if e.whole else 1)), name, e))
    seen = set()
    for _, name, e in sorted(ranked, key=lambda row: row[0], reverse=True):
        if name not in seen:
            seen.add(name)
            yield name, e


class Library:
    def __init__(self, repo):
        self.repo = repo
        self.engine = PreviewEngine(repo.root)
        self.cache = {}
        self.lock = asyncio.Lock()
        self.version = None

    async def examples(self, function):
        async with self.lock:
            version = await asyncio.to_thread(fingerprint, self.repo.root)
            if version != self.version:
                self.cache.clear()
                self.version = version
            if function not in self.cache:
                requests = await asyncio.to_thread(lambda: list(islice(candidates(self.repo, function), 80)))
                examples = []
                seen = set()
                rooms = Rooms()
                for req, result in zip(requests, await self.engine.run(requests, allow_errors=True), strict=True):
                    if "error" in result:
                        continue
                    rows = result["cells"]
                    cells = {(x, y): c["furniture"] for y, row in enumerate(rows)
                             for x, c in enumerate(row) if c.get("furniture")}

                    def collect(whole, assets, grid, x, y):
                        setting = outside(self.repo, (rows[y + j][x + i]["terrain"]
                                                      for j, line in enumerate(grid[1:-1])
                                                      for i, glyph in enumerate(line[1:-1]) if glyph.isupper()))
                        if (assets, grid, setting) not in seen:
                            seen.add((assets, grid, setting))
                            examples.append(Example(req, whole, assets, grid, x, y, setting))

                    rooms.observe(self.repo, req["id"], rows, cells, furniture_examples.groups(cells), capture=collect)
                if len(self.cache) >= 8:
                    self.cache.pop(next(iter(self.cache)))
                self.cache[function] = examples
            return self.cache[function]

    async def properties(self, draft, context, render):
        """Give the first drawing whole, resolved examples before any room labels exist."""
        def select():
            terms = words(draft.brief or "")
            families = furniture_examples.room_queries(draft.location_function)
            # A brief may mention delivery, parking or a narrow street. Search for subtypes
            # only where the catalog relates the term to this function's property family.
            keys = [key for key in self.repo.maps_by_id if any(q in key for q in families)]
            keywords = sorted(word for word in terms if len(word) >= 4 and any(
                word in key for key in keys
            ))
            pool = {}
            for request in islice(candidates(self.repo, draft.location_function, keywords[:4]), 80):
                pool.setdefault(request["id"], request)

            def score(key):
                return sum(word in key for word in keywords), -len(key)

            return [pool[key] for key in sorted(pool, key=score, reverse=True)[:3]]

        requests = await asyncio.to_thread(select)
        if not requests:
            return
        samples = await self.engine.run(requests, allow_errors=True)
        for request, sample in zip(requests, samples, strict=True):
            if "error" in sample:
                continue
            key = request["id"]
            cells = sample["cells"]
            for row in cells:
                for cell in row:
                    cell.pop("items", None)
                    cell.pop("charges", None)
                    for asset in (cell["terrain"], cell.get("furniture")):
                        if asset and asset in self.repo.tile_catalog and asset not in context["palette"]:
                            context["palette"].append(asset)
            preview = {"segments": [{"key": key, "x": 0, "y": 0}], "docs": [{"key": key, "cells": cells}]}
            image = await asyncio.to_thread(render, 0, preview, (0, 0, OMT_SIZE - 1, OMT_SIZE - 1))
            image.source = f"Authored reference {key}"
            context.setdefault("_floor_images", []).append(image)

    async def prepare(self, draft, context, render):
        """Freeze the selected source and editable geometry for corrections and resumption."""
        decision = draft.decision
        if not decision or not context.get("workspace"):
            return
        try:
            if not decision.room_example:
                pool = await self.examples(draft.location_function)
                intentions = context.get("setting_intentions", [])
                workspace = context.get("_room_search", context["workspace"])
                matches = rank(pool, workspace, intentions, context.get("_site"))
                primary = next(matches, None)
                if not primary:
                    return
                name, example = primary

                def reference(space, source):
                    return {"for_space": space, "request": source.request, "x": source.x,
                            "y": source.y, "whole": source.whole, **source.geometry()}

                decision.room_example = reference(name, example)
                # One complementary visual, never two views of the same use or repeated room.
                anchors = set(workspace[name].get("footprints", {}))
                for other, candidate in matches:
                    fixtures = set(workspace[other].get("footprints", {}))
                    if len((candidate.assets & fixtures) - anchors) >= 2:
                        decision.companion_example = reference(other, candidate)
                        break
            for field in ("room_example", "companion_example"):
                if ref := getattr(decision, field, None):
                    await self.show(context, render, ref, field == "room_example")
        except (OSError, ValueError) as error:
            logging.getLogger(__name__).warning("Skipping generated room example: %s", error)

    async def show(self, context, render, ref, primary):
        result, = await self.engine.run([{**ref["request"], "trace": True}])
        x, y = ref["x"], ref["y"]
        w, h = len(ref["rows"][0]), len(ref["rows"])
        extent = max(0, x - 1), max(0, y - 1), min(OMT_SIZE - 1, x + w), min(OMT_SIZE - 1, y + h)
        if any(result["cells"][y + j][x + i].get("furniture") != ref["legend"][c]
               for j, row in enumerate(ref["rows"]) for i, c in enumerate(row) if c != "."):
            raise ValueError("The referenced room changed since selection.")
        key = ref["request"]["id"]
        preview = {"segments": [{"key": key, "x": 0, "y": 0}], "docs": [{"key": key, "cells": result["cells"]}]}
        image = await asyncio.to_thread(render, 0, preview, extent)
        image.source = f"Authored example for {ref['for_space']} only, {key}"
        context["_floor_images"] = [*context.get("_floor_images", []), image]
        if primary:
            context["example"] = describe(ref, result, self.repo.assets["item"])


def describe(ref, result, items):
    x, y = ref["x"], ref["y"]
    req = ref["request"]
    width, height = len(ref["rows"][0]), len(ref["rows"])

    def inside(u, v):
        return x <= u < x + width and y <= v < y + height

    nested = set()
    for event in result.get("events", []):
        u, v, _ = event["position"]
        if inside(u - req["x"], v - req["y"]):
            nested.update(event.get("mapgen", [])[1:])
    contents, exposed = {}, []
    for j, row in enumerate(ref["rows"]):
        for i, glyph in enumerate(row):
            cell = result["cells"][y + j][x + i]
            visual = cell.get("visual", {})
            if visual.get("access") == "exposed" and visual.get("item") in items:
                exposed.append([i, j, visual["item"]])
            if cell.get("items"):
                eligible = [item for item in cell["items"] if item in items]
                if eligible:
                    contents.setdefault(glyph, []).extend(eligible[:2])
    return {**{k: ref[k] for k in ("for_space", "rows", "legend", "whole")}, "origin": [x, y],
            "source": req["id"], "nested": sorted(nested)[:6], "warnings": result["warnings"][:3],
            "exposed_xy_item": exposed[:8],
            "stock_samples": {k: list(dict.fromkeys(v))[:3] for k, v in list(contents.items())[:8]},
            "vehicles": [v["id"] for v in result["vehicles"] if any(inside(*p) for p in v["footprint"])]}
