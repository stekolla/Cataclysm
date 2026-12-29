"""Discover nested layouts and borrow deterministic furniture geometry for construction."""

import re
from typing import Literal
from functools import cached_property

from pydantic import Field

from .design import DIRS, Model, Name, Position, SpatialError
from .repository import mapgen_reuse


class NativeLayout(Model):
    space: Name
    layout: Name
    at: Position
    turn: Literal[0, 1, 2, 3] = 0


class Search(Model):
    query: str = Field(default="", max_length=100)
    activity: Name | None = None
    offset: int = Field(default=0, ge=0)


class Library:
    def __init__(self, index):
        self.index = index
        self._stamps = {}
        self._native = {}

    def native(self, layout):
        if not layout or layout.kind != "furnishings" or not layout.placement:
            return None
        if layout.id not in self._native:
            self._native[layout.id] = None
            try:
                size, rotations = self.index.verified(layout.placement)
            except mapgen_reuse.ContractError:
                return None
            if all(cells == variants[0][0] and not effects - {"loot"}
                   for variants in rotations.values() for cells, effects in variants):
                self._native[layout.id] = size, rotations
        return self._native[layout.id]

    @cached_property
    def layouts(self):
        return {layout.id: layout for layout in self.index.catalog if layout.kind != "connector"}

    def stamp(self, layout):
        """Only copy fixed, unpopulated furniture. Never silently flatten a random or layered nest."""
        contract = layout.placement
        if layout.kind != "furnishings" or not contract:
            return None
        if layout.id not in self._stamps:
            self._stamps[layout.id] = self._resolve(contract)
        return self._stamps[layout.id]

    def _resolve(self, contract):
        try:
            (width, height), rotations = self.index.verified(contract)
        except mapgen_reuse.ContractError:
            return None
        if set(rotations) != {0, 1, 2, 3} or len(rotations[0]) != 1:
            return None
        cells, effects = rotations[0][0]
        if effects or any(t for t, _ in cells.values()):
            return None
        ids = sorted({f for _, f in cells.values() if f})
        if not ids or len(ids) > 26:
            return None
        glyphs = {asset: chr(65 + i) for i, asset in enumerate(ids)}
        rows = ["".join(glyphs.get(cells[x, y][1], ".") for x in range(width)) for y in range(height)]
        return {"rows": rows, "legend": {c: asset for asset, c in glyphs.items()}}

    def drawing(self, ident):
        try:
            layout = self.layouts.get(ident)
            stamp = self.stamp(layout) if layout else None
        except mapgen_reuse.ContractError as error:
            raise SpatialError("design", str(error)) from error
        if not stamp:
            raise SpatialError("design", f"{ident} is unavailable as a station. Use find_arrangements "
                               "and choose a stamp or draw original rows.")
        return stamp

    def search(self, request):
        query = request.query.strip().lower()
        terms = set(re.findall(r"[a-z0-9]+", query)) - {"f"}
        matches = []
        for layout in self.layouts.values():
            if request.activity and request.activity not in layout.activities:
                continue
            info = self.stamp(layout)
            words = [layout.id, layout.purpose, *layout.activities, *layout.tags]
            if info:
                words.extend(info["legend"].values())
            if layout.placement:
                words.extend(layout.placement.capacity)
            tokens = set(re.findall(r"[a-z0-9]+", " ".join(words).lower()))
            score = len(terms & tokens)
            if terms and not score:
                continue
            exact_asset = bool(info and query in info["legend"].values())
            matches.append(((layout.id == query, exact_asset, score, bool(info)), layout))
        matches.sort(key=lambda pair: pair[0], reverse=True)
        results = []
        for _, layout in matches[request.offset:request.offset + 6]:
            row = {"id": layout.id, "activities": layout.activities, "sizes": layout.footprints}
            if layout.purpose:
                row.update(purpose=layout.purpose, tags=layout.tags)
            if layout.placement and layout.placement.capacity:
                row["capacity"] = layout.placement.capacity
            if stamp := self.stamp(layout):
                row["stamp"] = stamp
            if native := self.native(layout):
                size, rotations = native
                row["nested"] = {"size": size, "turns": list(rotations), "host": layout.placement.host,
                                 "stock": any(e for variants in rotations.values() for _, e in variants)}
            elif "stamp" not in row:
                row["reference_only"] = True
            results.append(row)
        return {"total": len(matches), "matches": results}

    def suggestions(self, activities, brief="", *, setting="", installed=(), inventories=None, contract=()):
        """Offer distinct ensembles, including context-specific uses outside the formal contract."""
        try:
            layouts = [l for l in self.layouts.values() if self.stamp(l)]
        except mapgen_reuse.ContractError:
            return {}
        words = set(re.findall(r"[a-z0-9]+", brief.lower())) - {"a", "the", "in", "and", "to", "of", "for", "on"}

        def matches(layout):
            labels = " ".join([layout.id, *layout.tags, *layout.activities])
            return words.intersection(re.findall(r"[a-z0-9]+", labels)) - {setting}

        activities = set(activities)
        contracted = set(contract) | activities
        # Full co-occurrence is evidence for borrowing fixtures, not their exact geometry.
        furniture = {l.id: set(self.stamp(l)["legend"].values()) for l in layouts}
        observed = {key: sum(n for ids, n in (inventories or {}).items() if assets <= ids)
                    for key, assets in furniture.items()}
        shown = set()
        result = {}
        for activity in [*sorted(activities), None]:
            if activity:
                pool = [l for l in layouts if activity in l.activities]
            else:
                # A home can have a sitting corner even if lounging is outside the contract.
                pool = [l for l in layouts if setting in l.tags and not contracted.intersection(l.activities)
                        and observed[l.id]]
            seen = set(installed)
            for slot in range(3):
                def relevance(layout):
                    assets = furniture[layout.id]
                    primary = layout.activities[0] == activity
                    return (bool(assets - seen), slot == 0 and primary, setting in layout.tags,
                            len(matches(layout)), len(activities.intersection(layout.activities)),
                            primary, len(assets - seen) / len(assets), observed[layout.id])

                layout = max((l for l in pool if l.id not in shown), key=relevance, default=None)
                if not layout:
                    break
                info = self.stamp(layout)
                shown.add(layout.id)
                seen.update(info["legend"].values())
                result.setdefault(activity or "companions", {})[layout.id] = ["/".join(info["rows"]), info["legend"]]
        return result


OPEN = ".#@,~"


def placements(rows, existing, diagram, backed):
    """Scan the framed grid. Return local origins with the strongest exposed side."""
    shape = diagram.split("/")
    seen = set()
    for angle in range(0, 360, 90):
        if angle:
            shape = ["".join(row) for row in zip(*reversed(shape))]
        if tuple(shape) in seen:
            continue
        seen.add(tuple(shape))
        w, h = len(shape[0]), len(shape)
        parts = [(x, y, c) for y, line in enumerate(shape) for x, c in enumerate(line) if c != "."]
        for j in range(1, len(rows) - h):
            for i in range(1, len(rows[0]) - w):
                if not all(rows[j + y][i + x] == "." for x, y, _ in parts):
                    continue
                if any(rows[j + y][i + x] not in ".#@" for y in range(h) for x in range(w)):
                    continue
                points = {(i + x, j + y): c for x, y, c in parts}
                faces = [0] * 4
                support = pinch = blocked = 0
                for (u, v), c in points.items():
                    sides = [rows[v + dy][u + dx] if (u + dx, v + dy) not in points else "-"
                             for dx, dy in DIRS]
                    support += c in backed and "|" in sides
                    blocked += "+" in sides
                    for k, edge in enumerate(sides):
                        if edge in OPEN:
                            faces[k] += 1
                            # The two cardinal neighbors of this corner must both be open.
                            if sides[k - 1] in OPEN:
                                dx, dy = DIRS[k]
                                ax, ay = DIRS[k - 1]
                                pinch += rows[v + dy + ay][u + dx + ax] in existing
                if max(faces):
                    score = (not blocked, not pinch, support, max(faces), sum(faces))
                    face = "NESW"[faces.index(max(faces))]
                    yield score, [i - 1, j - 1, angle, face]


def fits(info, suggestions, rooms):
    """Rank independent placements. Transparent gaps may share protected clear floor."""
    rows = info.get("rows_from_minus_one")
    if not rows:
        return {}
    result = {}
    for options in suggestions.values():
        for ident, (diagram, legend) in options.items():
            backed = {c for c, asset in legend.items() if rooms.prefers_wall(asset)}
            candidates = sorted(placements(rows, info["legend"], diagram, backed),
                                key=lambda pair: pair[0], reverse=True)
            if not candidates:
                continue
            top, best = candidates[0]
            result[ident] = [best]
            for score, option in candidates[1:]:
                if score[:3] != top[:3]:
                    break
                if abs(best[0] - option[0]) + abs(best[1] - option[1]) >= 3:
                    result[ident].append(option)
                    break
    return result
