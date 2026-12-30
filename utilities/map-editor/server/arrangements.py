"""Discover nested layouts and borrow deterministic furniture geometry for construction."""

import re
from collections import Counter
from functools import cached_property, lru_cache
from typing import Literal

from pydantic import Field, PositiveInt

from .design import DIRS, Model, Name, Position, SpatialError
from .repository import mapgen_reuse
from .discovery import DiscoveryError, Preferences


class NativeLayout(Model):
    space: Name
    layout: Name
    at: Position
    turn: Literal[0, 1, 2, 3] = 0

    def projection(self, library):
        layout = library.layouts.get(self.layout)
        resolved = library.native(layout)
        if not resolved or self.turn not in resolved[1]:
            raise SpatialError("arrangement", f"Choose a verified nested furnishing and turn for {self.layout}.")
        return layout, resolved[1][self.turn][0][0]


class Search(Model):
    query: str = Field(default="", max_length=100)
    activity: Name | None = None
    kind: Literal["stamp", "detail"] | None = None
    capacity: dict[Name, PositiveInt] = Field(default_factory=dict, max_length=8)
    fits: tuple[PositiveInt, PositiveInt] | None = Field(
        default=None, description="Maximum [width,height] in tiles, allowing rotation. Includes walls for details.",
    )
    offset: int = Field(default=0, ge=0)


def transformed(rows, at, turn, mirror, repeat, stride):
    """Mirror locally before clockwise rotation. The anchor stays at the transformed NW corner."""
    if mirror:
        rows = [row[::-1] for row in rows]
    for _ in range(turn // 90):
        rows = list(zip(*reversed(rows)))
    for i in range(repeat):
        for y, row in enumerate(rows):
            for x, symbol in enumerate(row):
                if symbol not in ". ":
                    yield (at[0] + x + i * stride[0], at[1] + y + i * stride[1]), symbol


class Placement(Model):
    layout: Name = Field(description="Furniture stamp ID.")
    at: Position = Field(description="NW corner of the transformed stamp.")
    turn: Literal[0, 90, 180, 270] = Field(default=0, description="Clockwise degrees after local mirroring.")
    mirror: bool = False
    repeat: int = Field(default=1, ge=1, le=24)
    stride: Position = Field(default=(0, 0), description="Absolute [dx,dy] between copies. Repeat includes the first.")

    def fixtures(self, repo):
        stamp = repo.arrangements.drawing(self.layout)
        for point, symbol in transformed(stamp["rows"], self.at, self.turn, self.mirror, self.repeat, self.stride):
            yield point, stamp["legend"][symbol]


def _access(contract):
    """Express the required approaches in the same orientation as the catalog drawing."""
    def label(port):
        axis = int(port.direction in ("east", "west"))
        offsets = ",".join(str(i) for i in sorted(p[axis] for p in port.cells))
        mode = "vehicle " if port.mode == "vehicle" else ""
        depth = f" clear {port.clearance}" if port.clearance != 1 else ""
        return f"{mode}{port.direction[0].upper()} {'xy'[axis]}{offsets}{depth}"

    return " or ".join(" and ".join(map(label, choice)) for choice in contract.alternatives())


def _guide(layout, size, fixtures):
    """Summarize verified geometry without carrying editable rows or legends into a sketch."""
    w, h = size
    contract = layout.placement
    detail = contract.detail
    border = 1 if detail else 0
    edges = (0, 0, 0, 0)
    if fixtures:
        xs, ys = zip(*fixtures)
        edges = min(ys), w - max(xs) - 1, h - max(ys) - 1, min(xs)
    margins = " ".join(f"{side}{n - border}" for side, n in zip("NESW", edges) if n > border)
    if detail:
        inside = (w - 2) * (h - 2)
        parts = [f"{w}x{h} outer", f"{w - 2}x{h - 2} inside", f"{inside - len(fixtures)} open"]
        if margins:
            parts[-1] += f" ({margins})"
        if detail == "reach_in":
            parts.append("reach through door")
        elif detail == "stairwell":
            parts.append("two floors")
    else:
        parts = [f"{w}x{h}"]
        if margins:
            north, east, south, west = edges
            parts = [f"{w - west - east}x{h - north - south} in {w}x{h}", f"open {margins}"]
        parts.extend(tag for tag in layout.tags if tag in {"wall", "corner", "island", "repeatable", "freestanding"})
    parts.extend(f"{unit}={count}" for unit, count in contract.capacity.items())
    parts.append(("door " if detail else "access ") + _access(contract))
    if fixtures and (detail or not layout.purpose):
        contents = Counter(asset.removeprefix("f_") for asset in fixtures.values())
        parts.append(" + ".join(f"{n} {asset}" if n > 1 else asset for asset, n in contents.items()))
    return ", ".join(parts) + (f". {layout.purpose}" if layout.purpose else "")


class Library:
    def __init__(self, index, discovery):
        self.discovery = discovery
        self.index = index
        self._stamps = {}
        self._native = {}
        # A repository refresh replaces the library. Reuse rankings across retries and detailing.
        self._rank_area = lru_cache(maxsize=256)(self._search_area)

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
        if layout.kind not in {"furnishings", "room"} or not contract or contract.detail:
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

    @cached_property
    def details(self):
        result = {}
        for layout in self.layouts.values():
            contract = layout.placement
            if not contract or not contract.detail:
                continue
            try:
                size, rotations = self.index.verified(contract)
            except mapgen_reuse.ContractError:
                continue
            result[layout.id] = (size, rotations[0][0][0])
        return result

    def detail(self, ident):
        if ident not in self.details:
            raise SpatialError("design", f"Unknown or unsupported architectural detail {ident}.")
        return self.details[ident]

    def _priority(self, layout, preferences, palette=()):
        stamp = self.stamp(layout)
        fixtures = set(stamp["legend"].values()) if stamp else set()
        missing = preferences.missing
        roles = {role for asset in fixtures if missing
                 for role in self.discovery.repo.design.metadata("furniture", asset).get("roles", ())}
        return (not roles.intersection(missing), not preferences.tags.intersection(layout.tags),
                -len(preferences.required.intersection(layout.activities)),
                -len(preferences.active.intersection(layout.activities)), preferences.setting not in layout.tags,
                len(fixtures.difference(palette)) if palette else 0, not stamp)

    def _guide(self, ident):
        layout = self.layouts[ident]
        if ident in self.details:
            size, cells = self.details[ident]
            fixtures = {p: f or "stairs" for p, (t, f) in cells.items() if f or t == "t_stairs_up"}
        else:
            stamp = self.stamp(layout)
            legend, rows = stamp["legend"], stamp["rows"]
            size = len(rows[0]), len(rows)
            fixtures = {(x, y): legend[c] for y, row in enumerate(rows) for x, c in enumerate(row) if c in legend}
        return _guide(layout, size, fixtures)

    def _search_area(self, query):
        eligible = [item.id for item in self.layouts.values() if item.id in self.details or self.stamp(item)]
        try:
            return self.discovery.rank(("arrangement",), query, eligible) if eligible else []
        except (ImportError, OSError, RuntimeError) as error:
            # LanceDB can fail while opening the local index, before hybrid inference.
            raise DiscoveryError(str(error)) from error

    def _area_guidance(self, program, ordered, include_details):
        groups, details, stamps = {}, {}, {}
        limits = {False: 3, True: 2 if include_details else 0}
        for area in program.areas:
            links = [link.intent for link in program.relationships if area.name in link.between]
            ranked = self._rank_area(" ".join([area.name, area.intent, *links]))
            activities = set(area.activities)
            # Take one shortlist before applying either ceiling. Searching down
            # the tail for the second kind can turn a weak hit into a recommendation.
            hits = [i for i in ranked if include_details or i not in self.details]
            window = hits[:sum(limits.values())]
            picks = {kind: [i for i in window if (i in self.details) == kind][:limit]
                     for kind, limit in limits.items()}
            direct = [item.id for item in ordered if activities.intersection(item.activities)
                      and ((include_details and item.id in self.details) or self.stamp(item))]
            if direct and not any(i in direct for group in picks.values() for i in group):
                # Reserve just one direct match across both kinds, even on a search miss.
                best = next((i for i in hits if i in direct), direct[0])
                kind = best in self.details
                picks[kind] = picks[kind][:limits[kind] - 1] + [best]
            selected = picks[False] + picks[True]
            for ident in selected:
                group = details if ident in self.details else stamps
                if ident not in group:
                    group[ident] = self._guide(ident)
            if selected:
                groups[area.name] = selected
        return {k: v for k, v in (("by_area", groups), ("details", details), ("arrangements", stamps)) if v}

    def guidance(self, context, activities, palette, *, include_details, preferences=None, program=None):
        """Offer area-specific guidance when possible, keeping broad examples for early planning."""
        if preferences is None:
            preferences = Preferences()
            preferences.setting = context
            preferences.active = activities
        ordered = sorted(self.layouts.values(), key=lambda l: (self._priority(l, preferences, palette), l.id))
        if program:
            try:
                return self._area_guidance(program, ordered, include_details)
            except DiscoveryError:
                pass  # Offline editing still has the verified catalog.
        details, arrangements = {}, {}
        for layout in ordered:
            if layout.id in self.details:
                if include_details and {context, "universal"}.intersection(layout.tags):
                    details[layout.id] = self._guide(layout.id)
            elif activities.intersection(layout.activities) and self.stamp(layout):
                arrangements[layout.id] = self._guide(layout.id)
        return {kind: group for kind, group in (("details", details), ("arrangements", arrangements)) if group}

    def search(self, request, *, components_only=False, stamps_only=False, preferences=None):
        query = request.query.strip().lower()
        preferences = preferences or Preferences()
        eligible = []
        for layout in self.layouts.values():
            if request.activity and request.activity not in layout.activities:
                continue
            info = self.stamp(layout)
            detail = self.details.get(layout.id)
            if ((request.kind == "stamp" or stamps_only) and not info or request.kind == "detail" and not detail
                    or components_only and not (info or detail)):
                continue
            if request.fits:
                width, height = request.fits
                if not (info or detail) or not any(
                    (w <= width and h <= height) or (h <= width and w <= height) for w, h in layout.footprints
                ):
                    continue
            if request.capacity and (not layout.placement or any(
                layout.placement.capacity.get(unit, 0) < n for unit, n in request.capacity.items()
            )):
                continue
            eligible.append(layout.id)

        def preference(ident):
            layout = self.layouts[ident]
            info = self.stamp(layout)
            return (not (info and query in info["legend"].values()), *self._priority(layout, preferences))

        matches = self.discovery.rank(("arrangement",), query, eligible, preference) if eligible else []
        results = []
        for ident in matches[request.offset:request.offset + 6]:
            layout = self.layouts[ident]
            row = {"id": layout.id, "activities": layout.activities, "sizes": layout.footprints}
            if layout.purpose:
                row.update(purpose=layout.purpose, tags=layout.tags)
            if layout.placement and layout.placement.capacity:
                row["capacity"] = layout.placement.capacity
            detail = self.details.get(layout.id)
            stamp = self.stamp(layout)
            if detail or stamp:
                row["approach"] = _access(layout.placement)
            if detail:
                (w, h), cells = detail
                row["detail"] = dict(interior=[w - 2, h - 2], access=layout.placement.detail,
                                     doors=[p for port in layout.placement.ports for p in port.cells],
                                     fixtures=[[x, y, f] for (x, y), (_, f) in cells.items() if f])
                results.append(row)
                continue
            if stamp:
                row["stamp"] = stamp
            if not components_only and (native := self.native(layout)):
                size, rotations = native
                row["nested"] = {"size": size, "turns": list(rotations), "host": layout.placement.host,
                                 "stock": any(e for variants in rotations.values() for _, e in variants)}
            elif "stamp" not in row:
                row["reference_only"] = True
            results.append(row)
        return {"total": len(matches), "matches": results}

    def suggestions(self, activities, brief="", *, setting="", installed=(), inventories=None, contract=(),
                    preferences=None):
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
        priorities = {l.id: self._priority(l, preferences) if preferences else () for l in layouts}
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
                    return (not assets - seen, priorities[layout.id], slot == 0 and not primary,
                            setting not in layout.tags, -len(matches(layout)),
                            -len(activities.intersection(layout.activities)), not primary,
                            -len(assets - seen) / len(assets), -observed[layout.id], layout.id)

                layout = min((l for l in pool if l.id not in shown), key=relevance, default=None)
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
            backed = {c for c, asset in legend.items() if rooms and rooms.prefers_wall(asset)}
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
