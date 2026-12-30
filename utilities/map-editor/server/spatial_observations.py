"""Facts about the current drawing. Markers indicate intent and never partition the floor."""

from collections import Counter, defaultdict
from functools import cached_property
from itertools import groupby
from typing import Annotated

from pydantic import Field, StrictInt

from . import design_evidence, direct_drawing, structures, study_geometry
from .construction import barrier, doors
from .design import Model, OMT_SIZE, Position3, SpatialError, nearby, reachable_points
from .generation_content import DIRECTIONS


# Allow a signed floor prefix on an 80-character drawing ID.
Target = Position3 | Annotated[str, Field(min_length=1, max_length=83)]


class Inspection(Model):
    at: Target | None = Field(default=None, description=(
        "Cell [x,y,z], region ID, or drawing element ID including a zone or guide. Use z:id for repeated IDs."
    ))
    to: Target | None = Field(default=None, description="Route to a cell, region or element. Omit at for ground edges.")
    avoid: list[Target] = Field(default_factory=list, max_length=24,
                                description="Temporarily block cells, regions or element footprints.")
    width: StrictInt | None = Field(default=None, ge=1, le=12,
                                    description="Also test a clear square of this side along the route.")
    radius: StrictInt | None = Field(default=None, ge=1, le=12, description="Show a tile grid centered on at.")
    offset: StrictInt = Field(default=0, ge=0, description="Page through regions or wall runs.")


def _components(cells):
    remaining = set(cells)
    for point in sorted(remaining, key=lambda p: p[::-1]):
        if point in remaining:
            component = reachable_points(point, remaining.__contains__, {})
            remaining.difference_update(component)
            yield component


def _bounds(cells):
    xs, ys, _ = zip(*cells)
    return min(xs), min(ys), max(xs), max(ys)


def _position(cells, lot):
    x, y, r, b = lot
    count = len(cells)
    u = 3 * sum(i - x for i, _, _ in cells) // ((r - x + 1) * count)
    v = 3 * sum(j - y for _, j, _ in cells) // ((b - y + 1) * count)
    return ("north", "", "south")[min(2, max(0, v))] + ("west", "", "east")[min(2, max(0, u))] or "center"


def _runs(faces):
    """Compress contiguous cells by side and fixed coordinate, longest first."""
    result = []
    for (side, fixed), entries in groupby(sorted(faces), lambda item: item[:2]):
        for _, run in groupby(enumerate(entries), lambda pair: pair[1][2] - pair[0]):
            span = [cell for _, cell in run]
            start, end = span[0][2], span[-1][2]
            rect = (fixed, start, fixed, end) if side in {"east", "west"} else (start, fixed, end, fixed)
            result.append((len(span), side, rect))
    return sorted(result, key=lambda row: -row[0])


def _face(side, point):
    x, y, _ = point
    return (side, x, y) if side in {"east", "west"} else (side, y, x)


def _across(point):
    x, y, z = point
    for side, (dx, dy) in DIRECTIONS.items():
        yield side, (x + dx, y + dy, z), (x + 2 * dx, y + 2 * dy, z)


def _opening_state(tile):
    flags = tile.get("flags", ())
    if "LOCKED" in flags:
        return "locked"
    if tile.get("open") and "OPENCLOSE_INSIDE" in flags:
        return "inside_only"
    if tile.get("open") or not barrier(tile):
        return "door"
    return "unverified"


class Survey:
    """Derive enclosure separately from travel. Furniture affects clearance, never room outlines."""

    def __init__(self, repo, workspace, *, drawing=None, rough=False):
        self.registerable = set()
        self.rough = rough
        self.workspace = workspace
        self._read(workspace, repo, drawing or workspace.drawing)
        floor = self._surfaces(repo, set(workspace.cuts) if rough else set())
        self.regions = {f"R{i}": cells for i, cells in enumerate(_components(floor), 1)}
        self.owner = {p: name for name, cells in self.regions.items() for p in cells}
        self.edge = set().union(*self.edges.values())
        self.edge_regions = {self.owner[p] for p in self.edge & self.walk if p in self.owner}
        self._relationships()
        self.reached = self._from_edge(self.walk)

    @classmethod
    def registration(cls, repo, workspace, drawing):
        """Only advertise regions that round-trip through the manual room tracer."""
        survey = cls(repo, workspace, drawing=drawing)
        sheets = {sheet.z: sheet for sheet in drawing.floors}
        terrain = defaultdict(dict)
        for (x, y, z), asset in survey.terrain.items():
            terrain[z][x, y] = asset
        occupied = survey.reach_ins & survey.furniture.keys()
        for name, cells in survey.regions.items():
            if cells <= survey.outdoor or cells & occupied or name in survey.edge_regions:
                continue
            x, y, z = next(iter(cells))
            try:
                traced = direct_drawing._enclosed_cells(repo, sheets[z], terrain[z], (x, y), name)
                if {(*p, z) for p in traced} != cells:
                    continue
                study_geometry.outline(traced)
            except SpatialError:
                continue
            survey.registerable.add(name)
        return survey

    def _from_edge(self, domain):
        reached, _ = design_evidence.floor_paths(self.edge & domain, domain.__contains__, self.vertical)
        return set(reached)

    def _read(self, workspace, repo, drawing):
        self.terrain, self.furniture, self.lots = {}, {}, {}
        self.equipment = {}
        self.reach_ins = {(*at, sheet.z) for sheet in drawing.floors for at in sheet.reach_ins}
        if drawing is workspace.drawing:
            for fixture in workspace.reservations:
                point = (*fixture.at, fixture.z)
                self.furniture[point] = fixture.asset
                if fixture.reach_in:
                    self.reach_ins.add(point)
        self.zones = defaultdict(list)
        for marker in workspace.zones:
            self.zones[marker.id].append((*marker.at, marker.z))
        for sheet in drawing.floors:
            terrain, furniture = direct_drawing.layers(repo, sheet)
            self.equipment.update(direct_drawing.equipment_cells(repo, sheet, terrain, furniture))
            for a, b in sheet.tiles:
                for y in range(b * OMT_SIZE, (b + 1) * OMT_SIZE):
                    for x in range(a * OMT_SIZE, (a + 1) * OMT_SIZE):
                        self.terrain[x, y, sheet.z] = terrain.get((x, y), sheet.base)
            for pos, index in furniture.items():
                self.furniture[(*pos, sheet.z)] = sheet.paint[index].asset
            self.lots[sheet.z] = _bounds((a * OMT_SIZE + d, b * OMT_SIZE + d, sheet.z)
                                         for a, b in sheet.tiles for d in (0, OMT_SIZE - 1))

        self.stairs = {}
        for stair in workspace.stairs:
            self.stairs[stair.lower] = stair.upper
            self.stairs[stair.upper] = stair.lower
        self.vertical = {p: [q] for p, q in self.stairs.items()}

    def _surfaces(self, repo, cuts):
        self.frame, self.windows, self.outdoor, self.road, self.air = set(), set(), set(), set(), set()
        self.passages, self.edges, self.walk = {}, defaultdict(set), set()
        floor, built = set(), set()
        for p, asset in self.terrain.items():
            tile = repo.tile_catalog[asset]
            family = "floor" if asset == "t_floor" else repo.structural_families.get(asset)
            flags = tile.get("flags", ())
            if asset == "t_open_air" or "NO_FLOOR" in flags:
                self.air.add(p)
                continue
            if asset == "t_rock":
                continue
            if family in {"walls", "windows", "doors", "gates", "floor", "vertical"}:
                built.add(p)
            if family == "outside" and p[2] == 0:
                self.outdoor.add(p)
            if "ROAD" in flags:
                self.road.add(p)
            if family == "windows":
                self.windows.add(p)
            elif doors(tile) or family in {"doors", "gates"}:
                self.passages[p] = _opening_state(tile)
            elif p in cuts and not barrier(tile):
                # A rough t_floor cut denotes a proposed threshold. A finished gap is continuous floor.
                self.passages[p] = "sketch_gap"
            elif direct_drawing.room_boundary(repo, asset):
                self.frame.add(p)
            else:
                floor.add(p)
            if p in self.furniture or p in self.equipment or "DEEP_WATER" in flags:
                continue
            if p in self.passages:
                if self.passages[p] in {"door", "sketch_gap"}:
                    self.walk.add(p)
            elif p in floor and not barrier(tile):
                self.walk.add(p)
            if p[2] == 0 and (p in self.walk or p in self.passages):
                for side, q, _ in _across(p):
                    if q not in self.terrain:
                        self.edges[side].add(p)

        self.footprints = [(next(iter(c))[2], _bounds(c), len(c)) for c in _components(built)]
        return floor

    def _relationships(self):
        self.links, self.shared, self.exposure = defaultdict(set), defaultdict(set), defaultdict(set)
        self.openings, self.wall_faces = defaultdict(dict), defaultdict(list)
        self.faces, self.landings, only_landings = set(), set(), set()
        self.recesses = {}
        for point in self.reach_ins & self.furniture.keys():
            sides = set(nearby(point))
            doors_here = sides & self.passages.keys()
            if len(doors_here) == 1 and len(sides & self.frame) == 3:
                door = next(iter(doors_here))
                if self.passages[door] == "door":
                    self.recesses[door] = point
        walls = []
        self.labels = defaultdict(list)
        for name, markers in self.zones.items():
            for p in markers:
                self.labels[self.owner.get(p)].append((name, p))
        for p, name in self.owner.items():
            if p in self.stairs:
                other = self.stairs[p]
                if other in self.owner and p in self.walk and other in self.walk:
                    self.links[name].add(self.owner[other])
                neighbors = {q for q in nearby(p) if self.owner.get(q) == name and q not in self.stairs}
                self.landings.update(neighbors)
                if len(neighbors & self.walk) == 1:
                    only_landings.update(neighbors & self.walk)
            for side, wall, beyond in _across(p):
                target = self.owner.get(beyond)
                if wall in self.air or (wall in self.outdoor and p not in self.outdoor):
                    self.exposure[name].add(side)
                if wall not in self.frame and wall not in self.windows and wall not in self.passages:
                    continue
                if beyond in self.outdoor or beyond in self.air:
                    self.exposure[name].add(side)
                if wall in self.passages:
                    self.faces.add(p)
                    clear = all(q in self.walk for q in (p, wall, beyond))
                    kind = "reach_in" if wall in self.recesses else self.passages[wall]
                    self.openings[name][wall] = (side, kind, target, clear)
                    if target and target != name and clear:
                        self.links[name].add(target)
                else:
                    if target and target != name:
                        self.shared[name].add(target)
                    if wall in self.windows:
                        self.openings[name][wall] = (side, "window", target, False)
                    else:
                        walls.append((p, side, wall))
        self.bare = self.walk - self.faces - self.stairs.keys() - self.passages.keys() - only_landings
        for p, side, wall in walls:
            if p in self.bare:
                self.wall_faces[self.owner[p]].append(_face(side, wall))

    def fixture_clearance(self):
        """Report physical conflicts without selecting or scoring a candidate."""
        blocked = (self.faces & (self.furniture.keys() | self.equipment.keys())) - set(self.recesses.values())
        stranded = [p for p in self.stairs if not any(
            q in self.walk and q not in self.stairs and self.owner.get(q) == self.owner.get(p) for q in nearby(p)
        )]
        return {"occupied_door_faces": sorted(blocked)[:24], "stairs_without_landing": sorted(stranded),
                "invalid_reach_ins": sorted(self.reach_ins - set(self.recesses.values()))[:24]}

    def region_row(self, name, *, compact=False):
        cells = self.regions[name]
        z = next(iter(cells))[2]
        row = {"id": name, "z": z, "xyxy": _bounds(cells), "area": len(cells),
               "position": _position(cells, self.lots[0])}
        if name in self.registerable:
            row["registerable"] = True
        if name in self.edge_regions:
            row["touches_clear_edge"] = True
        if cells <= self.outdoor:
            row["outside_ground"] = True
        if cells & self.reach_ins:
            row["reach_in_from"] = [door for door, at in self.recesses.items() if at in cells]
        if labels := self.labels.get(name):
            row["intent"] = [(label, p, _position([p], self.lots[0])) for label, p in labels[:12]]
        if self.links[name]:
            row["direct"] = sorted(self.links[name])[:16]
        if self.shared[name]:
            row["across_wall"] = sorted(self.shared[name])[:16]
        if self.exposure[name]:
            row["exposure"] = sorted(self.exposure[name])
        if not compact:
            x, y, r, b = row["xyxy"]
            row["size"] = (r - x + 1, b - y + 1)
            row["from_edge"] = not cells.isdisjoint(self.reached)
            row["clear_xyxy"] = design_evidence.open_rectangle(cells & self.bare)
            runs = _runs(self.wall_faces[name])
            if runs:
                row["longest_wall"] = runs[0]
            if doors_here := [p for p, (_, kind, _, _) in self.openings[name].items() if kind != "window"]:
                row["thresholds"] = sorted(doors_here)[:10]
            if windows := self.windows.intersection(self.openings[name]):
                row["windows"] = sorted(windows)[:10]
            if blocked := (cells & self.faces) - self.walk:
                row["blocked_faces"] = sorted(blocked)[:12]
        return row

    def summary(self, *, compact=False, offset=0):
        limit = 12 if compact else 20
        order = sorted(self.regions, key=lambda r: (not self.labels.get(r), r in self.edge_regions, -len(self.regions[r])))
        result = {
            "lots_xyxy_by_z": self.lots,
            "built_clusters_z_xyxy_cells": sorted(self.footprints, key=lambda row: -row[2])[:10],
            "region_count": len(order),
            "regions": [self.region_row(name, compact=compact) for name in order[offset:offset + limit]],
        }
        if self.equipment:
            result["equipment_cells"] = [(p, spec.prototype) for p, spec in sorted(self.equipment.items())][:96]
        if self.rough:
            result["provisional"] = True
        if self.labels.get(None):
            result["intent_off_floor"] = self.labels[None][:12]
        if not compact:
            self._edge_dependencies(result["regions"])
            if self.passages:
                result["outside_approaches"] = self.approaches()[:12]
            if self.stairs:
                result["stairs"] = [(a, b) for a, b in self.stairs.items() if a[2] < b[2]]
            if restricted := [(p, kind) for p, kind in self.passages.items() if p not in self.walk]:
                result["restricted_thresholds"] = restricted[:16]
        return result

    def _edge_dependencies(self, rows):
        """Only claim a dependency when cutting out the whole region removes every route."""
        reached = {r["id"] for r in rows if r["from_edge"]}
        for row in rows:
            name = row["id"]
            if name not in reached or name in self.edge_regions:
                continue
            if len(self.links[name]) < 2 and self.edge.isdisjoint(self.openings[name]):
                continue
            remaining = self._from_edge(self.walk - self.regions[name])
            lost = sorted(other for other in reached - {name} if remaining.isdisjoint(self.regions[other]))
            if lost:
                row["required_from_edge_for"] = lost
        if locks := {p for p, state in self.passages.items() if state == "locked"}:
            unlocked = self._from_edge(self.walk | locks)
            for row in rows:
                if not row["from_edge"] and not unlocked.isdisjoint(self.regions[row["id"]]):
                    row["from_edge_if_unlocked"] = True

    def approaches(self):
        # Distances end at the property boundary. No inference about a street beyond it.
        entries = [p for p in self.passages if p[2] == 0 and
                   (p in self.edge or any(q in self.outdoor for q in nearby(p)))]
        if not entries:
            return []
        clear = self.walk & self.outdoor
        distances, surfaced = {}, {}
        for side, points in self.edges.items():
            for domain, result in ((clear, distances), (clear & self.road, surfaced)):
                result[side], _ = design_evidence.floor_paths(points & domain, domain.__contains__, {})
        rows = []
        for point in sorted(entries):
            to_edge = {}
            continuous = []
            for side, paths in distances.items():
                lengths = [paths[q] + 1 for q in nearby(point) if q in paths]
                if point in self.edges[side]:
                    to_edge[side] = 0
                elif lengths:
                    to_edge[side] = min(lengths)
                if any(q in surfaced[side] for q in nearby(point)):
                    continuous.append(side)
            rows.append({"at": point, "state": self.passages[point], "outside_steps_to_edge": to_edge,
                         "continuous_ROAD_to_face": continuous})
        return rows

    @cached_property
    def _elements(self):
        index = defaultdict(dict)
        for name, z, op, spans in self.workspace.element_spans():
            index[name][z] = op, spans
        return index

    def _element(self, value):
        floors = self._elements.get(value)
        if floors:
            if len(floors) != 1:
                options = ", ".join(f"{z}:{value}" for z in sorted(floors))
                raise SpatialError("query", f"Ambiguous element {value}. Choose {options}.")
            z = next(iter(floors))
        else:
            prefix, _, name = value.partition(":")
            floors = self._elements.get(name)
            if not floors or prefix not in {str(level) for level in floors}:
                raise SpatialError("query", f"Unknown target {value}. Use [x,y,z], a region ID or a drawing "
                                   "element ID, optionally prefixed with its floor (z:id).")
            z = int(prefix)
        return z, *floors[z]

    def _target(self, value):
        if isinstance(value, tuple):
            if value not in self.terrain:
                raise SpatialError("query", f"{value} falls outside the drawing.")
            return {value}
        if value in self.regions:
            return self.regions[value]
        z, _, spans = self._element(value)
        # Unpainted guides may extend beyond the owned tiles.
        left, top, right, bottom = self.lots[z]
        points = set()
        for span in spans:
            a, b, r, d = span * 2 if len(span) == 2 else span
            points.update((x, y, z) for y in range(max(b, top), min(d, bottom) + 1)
                          for x in range(max(a, left), min(r, right) + 1) if (x, y, z) in self.terrain)
        if not points:
            raise SpatialError("query", f"{value} falls outside the drawing on z={z}.")
        return points

    def _details(self, at, offset):
        points = self._target(at)
        result = {}
        if isinstance(at, str) and at not in self.regions:
            z, op, _ = self._element(at)
            result["element"] = {"id": at, "op": op, "z": z, "xyxy": _bounds(points), "cells": len(points)}
        if len(points) == 1:
            point = next(iter(points))
            result["cell"] = {"at": point, "terrain": self.terrain[point], "furniture": self.furniture.get(point),
                              "opening": self.passages.get(point), "clear": point in self.walk}
            if point in self.equipment:
                result["cell"]["equipment"] = self.equipment[point].model_dump(exclude_defaults=True)
            if point in self.stairs:
                result["cell"]["paired_with"] = self.stairs[point]
        # A shell may contain many rooms. Do not silently select its northwest corner.
        regions = Counter(self.owner[p] for p in points if p in self.owner)
        if not regions:
            adjacent = {q for p in points for q in nearby(p) if q in self.owner}
            result["beside"] = [(q, self.owner[q]) for q in sorted(adjacent)[offset:offset + 24]]
            return result
        if len(regions) > 1:
            result["region_count"] = len(regions)
            result["regions"] = [{"id": name, "cells_in_element": regions[name]}
                                 for name in sorted(regions)[offset:offset + 20]]
            for row in result["regions"]:
                if row["id"] in self.registerable:
                    row["registerable"] = True
            return result
        name = next(iter(regions))
        cells = self.regions[name]
        runs = _runs(self.wall_faces[name])
        openings = sorted(self.openings[name].items())
        bare = cells & self.bare
        result.update(self.region_row(name), clear_cells=len(bare),
                      clear_wall_count=len(runs), clear_walls=runs[offset:offset + 24],
                      opening_count=len(openings), openings=_opening_rows(openings, offset),
                      stair_landings=sorted((p, p in self.walk) for p in cells & self.landings)[:24],
                      clear_samples=sorted(bare, key=lambda p: (p not in self.reached, p[::-1]))[offset:offset + 12])
        return result

    def _route(self, query, walk):
        starts = self._target(query.at) if query.at else self.edge
        ends = self._target(query.to)

        def path(domain):
            distance, previous = design_evidence.floor_paths(sorted(starts & domain), domain.__contains__, self.vertical)
            destination = min((p for p in ends if p in distance), key=lambda p: (distance[p], p), default=None)
            if destination is None:
                return []
            route = [destination]
            while route[-1] in previous:
                route.append(previous[route[-1]])
            return route[::-1]

        route = path(walk)
        if not route:
            locks = {p for p, kind in self.passages.items() if kind == "locked"}
            unlocked = path(walk | (locks - self._blocked(query)))
            return {"connected": False, "if_unlocked": bool(unlocked),
                    "locks_on_one_route": [p for p in unlocked if p in locks][:20]}
        via = [name for name, _ in groupby(self.owner[p] for p in route if p in self.owner)]
        endpoints = starts | ends
        through = [name for name in dict.fromkeys(via) if self.regions[name].isdisjoint(endpoints)]
        crossings = [p for p in route if p in self.passages or p in self.stairs]
        narrow = []
        for p in route:
            n, e, s, w = (q in walk for q in nearby(p))
            if (n and s and not (e or w)) or (e and w and not (n or s)):
                narrow.append(p)
        turns = [p for a, p, b in zip(route, route[1:], route[2:]) if any(
            a[i] - p[i] != p[i] - b[i] for i in range(3)
        )]
        result = {"connected": True, "steps": len(route) - 1, "one_route": via[:32],
                  "start": route[0], "end": route[-1], "turns": turns[:24],
                  "crossings": crossings[:24], "one_cell_wide": narrow[:16],
                  "requires_outside_ground": not path(walk - self.outdoor),
                  "unavoidable_regions": [r for r in through[:16] if not path(walk - self.regions[r])],
                  "unavoidable_crossings": [p for p in crossings[:16] if not path(walk - {p})]}
        if len(through) > 16 or len(crossings) > 16:
            result["checked_first"] = 16
        interior = set(crossings) - endpoints
        if interior and (alternative := path(walk - interior)):
            result["alternative_crossings"] = [p for p in alternative if p in self.passages or p in self.stairs][:24]
        if query.width:
            result["clear_square"] = _square_route(walk, starts, ends, query.width)
            result["ROAD_square"] = _square_route(walk & self.road, starts, ends, query.width)
        return result

    def _blocked(self, query):
        return set().union(*(self._target(value) for value in query.avoid))

    def inspect(self, query):
        if query.width and not query.to:
            raise SpatialError("query", "Include a destination for a width check.")
        walk = self.walk - self._blocked(query)
        if query.to:
            result = self._route(query, walk)
        else:
            result = self._details(query.at, query.offset) if query.at else self.summary(offset=query.offset)
        if query.radius:
            if not query.at:
                raise SpatialError("query", "Specify at for a local tile grid.")
            points = self._target(query.at)
            a, b, r, d = _bounds(points)
            x, y, z = min(points, key=lambda p: ((2 * p[0] - a - r)**2 + (2 * p[1] - b - d)**2, p))
            a, b, r, d = self.lots[z]
            left, top = max(a, x - query.radius), max(b, y - query.radius)
            cells = [[{"terrain": self.terrain.get((i, j, z)), "furniture": self.furniture.get((i, j, z)),
                       "equipment": (spec.prototype if (spec := self.equipment.get((i, j, z))) else None)}
                      for i in range(left, min(r, x + query.radius) + 1)]
                     for j in range(top, min(d, y + query.radius) + 1)]
            result["grid"] = {"origin": (left, top, z), **design_evidence.tile_grid(cells)}
        if query.avoid and not query.to:
            starts = self._target(query.at) if query.at else self.edge

            def reached(domain):
                paths, _ = design_evidence.floor_paths(starts & domain, domain.__contains__, self.vertical)
                return {self.owner[p] for p in paths if p in self.owner}

            result["lost_regions_if_blocked"] = sorted(reached(self.walk) - reached(walk))[:32]
        return result

    def changes_since(self, before):
        """Match by overlapping tiles, independent of region ordering and intent names."""
        # Moving a partition by two cells can make one room overlap *both* originals.
        # Pair each old region just once by greatest overlap. Unpaired fragments are new or removed.
        pairs = Counter((current, before.owner[p]) for p, current in self.owner.items() if p in before.owner)
        matched, used = {}, set()
        for (current, prior), _ in pairs.most_common():
            if current not in matched and prior not in used:
                matched[current] = prior
                used.add(prior)

        rows = []
        for name, cells in self.regions.items():
            if name not in matched:
                rows.append({"region": name, "new_area": len(cells)})
                continue
            old = matched[name]
            old_cells = before.regions[old]
            change = {"area": len(cells) - len(old_cells),
                      "clear": len(cells & self.bare) - len(old_cells & before.bare),
                      "reached_from_edge": len(cells & self.reached) - len(old_cells & before.reached)}
            if any(change.values()) or cells != old_cells:
                rows.append({"region": name, "was": old, "delta": change})
        for name in sorted(before.regions.keys() - used):
            rows.append({"removed": name, "old_area": len(before.regions[name])})
        changed = {p for p in self.passages.keys() | before.passages.keys()
                   if before.passages.get(p) != self.passages.get(p)}
        return {"region_count_delta": len(self.regions) - len(before.regions), "regions": rows[:12],
                "threshold_changes": [(p, before.passages.get(p), self.passages.get(p)) for p in sorted(changed)[:16]]}


def _opening_rows(openings, offset):
    return [{"at": point, "side": side, "kind": kind, "other": other, "clear_through": clear}
            for point, (side, kind, other, clear) in openings[offset:offset + 24]]


def _square_route(walk, starts, ends, width):
    """Can a square touching the start slide to touch the end on one floor? No vehicle assumptions."""
    possible = walk
    for _ in range(1, width):
        possible = {(x, y, z) for x, y, z in possible
                    if (x + 1, y, z) in possible and (x, y + 1, z) in possible and (x + 1, y + 1, z) in possible}
        if not possible:
            return False

    def touching(points):
        return {(x - i, y - j, z) for x, y, z in points & walk for i in range(width) for j in range(width)
                if (x - i, y - j, z) in possible}

    paths, _ = design_evidence.floor_paths(touching(starts), possible.__contains__, {})
    return not touching(ends).isdisjoint(paths)


def registered_links(site):
    """Use the actual spaces, thresholds and stair endpoints after registration and later edits."""
    links = set()
    for opening in site.opening_specs:
        sides = list(site.faces.get(opening.id, {}))
        if len(sides) == 2:
            links.add((sides[0], sides[1], structures.operation(site, opening)["state"]))
    for lower, upper in site.architecture.stairs:
        links.add((site.space_at.get(lower), site.space_at.get(upper), "stairs"))
    for point, name in site.space_at.items():
        for neighbor in nearby(point):
            other = site.space_at.get(neighbor)
            if other and other != name and name < other and site.walkable(point) and site.walkable(neighbor):
                links.add((name, other, "open"))
    return sorted(links, key=str)[:48]
