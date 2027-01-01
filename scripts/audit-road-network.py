#!/usr/bin/env python3
"""Audit a game-inspect region --street-layout report without generating a world."""

import argparse
from collections import Counter, defaultdict, deque
from itertools import combinations
import heapq
import json
import math
from pathlib import Path
import sys


DIRECTIONS = ((0, -1, 0), (1, 0, 0), (0, 1, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1))
LAND = frozenset(("+", "-"))


def step(point, direction):
    x, y, z = point
    dx, dy, dz = direction
    return x + dx, y + dy, z + dz


def horizontal_distance(a, b):
    return abs(a[0] - b[0]) + abs(a[1] - b[1])


def planner_radius(settings):
    # The same size bands and density calculation as overmap_generation_plan.h.
    size = settings["CITY_SIZE"]
    if size <= 0:
        return 0
    spacing = settings["CITY_SPACING"]
    area = 0
    for first, last, weight in ((1, 2, 25), (3, 5, 45), (6, 9, 23), (10, 13, 6), (14, 18, 1)):
        low = max(1, (first * size + 4) // 8)
        high = max(1, (last * size + 4) // 8)
        area += weight * sum(
            (2 * (town + town // 4) + 1) ** 2 for town in range(low, high + 1)
        ) / (100 * (high - low + 1))
    return math.ceil(math.sqrt(4 * math.log(20) * area * 2**spacing / math.pi))


class Network:
    def __init__(self, areas):
        if not areas:
            raise ValueError("report contains no overmaps")
        self.graph = defaultdict(set)
        self.frontier = set()
        self.broken_exits = set()
        self.ambiguous_exits = set()
        self.cities = []
        self.rural = []
        self.tracks = {}
        self.surface = {}
        self.approximate = False
        self.dimensions = (0, 0)
        self.measurements = []
        links = {}
        exits = []
        for area in areas:
            self.read_area(area, links, exits)
        self.unmatched_links = set()
        for position, mask in links.items():
            self.graph[position]
            for index, direction in enumerate(DIRECTIONS):
                if not mask & (1 << index):
                    continue
                neighbor = step(position, direction)
                reverse = (index + 2) % 4 if index < 4 else 9 - index
                if links.get(neighbor, 0) & (1 << reverse):
                    self.graph[position].add(neighbor)
                else:
                    self.unmatched_links.add((position, neighbor))
        # Adjacent captures can be combined to trace a route beyond a sample.
        # Each endpoint still has its physical outward bits even if its original
        # report did not include the neighbor.
        published = dict(exits)
        for position, exit_info in exits:
            self.connect_exit(position, exit_info, published)

    def read_area(self, area, links, exits):
        complete = next(
            (entry for entry in area.get("street_layout", []) if entry["stage"] == "complete"),
            None,
        )
        if complete is None or "physical_road_links" not in complete:
            raise ValueError("capture each overmap with game-inspect region --street-layout")
        rows = complete["rows"]
        if not rows or not rows[0]:
            raise ValueError("empty overmap grid")
        width, height = len(rows[0]), len(rows)
        if self.dimensions not in ((0, 0), (width, height)):
            raise ValueError("overmap grids have inconsistent dimensions")
        self.dimensions = width, height
        ox, oy = area["position"]
        key = ox, oy
        if key in self.surface:
            raise ValueError(f"duplicate overmap {key}")

        def absolute(local):
            x, y, *levels = local
            return ox * width + x, oy * height + y, levels[0] if levels else 0

        cover = area["land_cover"]
        eligible = area.get("feasible_road_rows")
        if eligible is None:
            self.approximate = True
            eligible = [
                "".join(
                    " " if tile == "B" else "~" if ground == "~"
                    else "+" if ground in ".f" or tile in "ACr" else " "
                    for tile, ground in zip(layout, land)
                )
                for layout, land in zip(rows, cover)
            ]
        if len(eligible) != height or any(len(row) != width for row in eligible):
            raise ValueError(f"incomplete road construction grid in overmap {key}")
        self.surface[key] = eligible
        links.update((absolute((x, y, z)), mask) for x, y, z, mask in complete["physical_road_links"])
        exits.extend((absolute(item["position"]), item) for item in area["road_exits"])
        self.cities.extend(
            {**city, "position": absolute(city["center"])} for city in area["cities"]
        )
        for x, y, kind, rotation, *_ in area.get("agricultural_tiles", []):
            if kind in ("agricultural_track", "agricultural_track_tee"):
                heading = rotation // 90
                self.tracks[absolute((x, y))] = (
                    {heading, (heading + 2) % 4} if kind == "agricultural_track"
                    else set(range(4)) - {heading}
                )
        self.rural.extend(
            {
                "id": site["id"],
                "position": absolute(site["origin"]),
                "entrances": [absolute(access["position"]) for access in site["access"]],
            }
            for site in area.get("rural_sites", [])
        )
        placement_counts = Counter(item["id"] for item in area.get("placements", []))
        self.measurements.append({
            "position": key,
            "land_cover": dict(Counter("".join(cover))),
            "road_tiles": area.get("road_tiles"),
            "arterial_edges": area.get("arterial_horizontal_edges"),
            "collector_edges": area.get("collector_horizontal_edges"),
            "bridge_deck_tiles": area.get("bridge_deck_tiles"),
            "placements": dict(placement_counts) if "placements" in area else None,
            "generation_ms": area.get("generation_ms"),
            "road_generation": area.get("road_generation"),
        })

    def overmap(self, position):
        width, height = self.dimensions
        return position[0] // width, position[1] // height

    def tile(self, position):
        if position[2] != 0:
            return " "
        rows = self.surface.get(self.overmap(position))
        if rows is None:
            return " "
        width, height = self.dimensions
        return rows[position[1] % height][position[0] % width]

    def connect_exit(self, position, exit_info, published):
        area = self.overmap(position)
        directions = [
            (index, neighbor)
            for index, direction in enumerate(DIRECTIONS[:4])
            if self.overmap(neighbor := step(position, direction)) != area
        ]
        if not exit_info["outward"] or not directions:
            self.broken_exits.add(position)
            return
        if "outward_links" not in exit_info and len(directions) != 1:
            self.ambiguous_exits.add(position)
            self.frontier.add(position)
            return
        for index, neighbor in directions:
            outward = exit_info.get("outward_links", 1 << index)
            if not outward & (1 << index):
                continue
            if self.overmap(neighbor) not in self.surface:
                self.frontier.add(position)
                self.graph[position]
            elif (
                exit_info.get("reciprocal_links", (1 << index) if exit_info.get("reciprocal") else 0)
                & (1 << index)
                or (
                    "reciprocal" not in exit_info
                    and published.get(neighbor, {}).get("outward_links", 0)
                    & (1 << ((index + 2) % 4))
                )
            ):
                self.graph[position].add(neighbor)
                self.graph[neighbor].add(position)
            else:
                self.broken_exits.add(position)

    def components(self):
        labels = {}
        open_components = set()
        sizes = []
        for start in sorted(self.graph):
            if start in labels:
                continue
            label = len(sizes)
            queue = [start]
            labels[start] = label
            for position in queue:
                if position in self.frontier:
                    open_components.add(label)
                for neighbor in self.graph[position]:
                    if neighbor not in labels:
                        labels[neighbor] = label
                        queue.append(neighbor)
            sizes.append(len(queue))
        return labels, open_components, sizes

    def road_distances(self, start):
        distances = {start: 0}
        queue = deque([start])
        while queue:
            position = queue.popleft()
            for neighbor in self.graph.get(position, ()):
                cost = int(position[2] == neighbor[2])
                distance = distances[position] + cost
                if distance >= distances.get(neighbor, math.inf):
                    continue
                distances[neighbor] = distance
                if cost:
                    queue.append(neighbor)
                else:
                    queue.appendleft(neighbor)
        return distances

    def possible_edges(self, position, incoming):
        built = self.graph.get(position, ())
        terrain = self.tile(position)
        for neighbor in built:
            if neighbor[2] == position[2]:
                heading = DIRECTIONS.index(tuple(b - a for a, b in zip(position, neighbor)))
                if terrain == "-" and incoming not in (None, heading):
                    continue
                yield neighbor, heading, 1, 0, 0
            else:
                yield neighbor, None, 0, 0, 0
        if terrain not in LAND:
            return
        area = self.overmap(position)
        for heading, direction in enumerate(DIRECTIONS[:4]):
            if terrain == "-" and incoming not in (None, heading):
                continue
            neighbor = step(position, direction)
            if neighbor in built:
                continue
            target = self.tile(neighbor)
            if target in LAND:
                yield neighbor, heading, 1, 1, 0
            elif target == "~" and self.overmap(neighbor) == area:
                span = 1
                while self.tile(neighbor) == "~" and self.overmap(neighbor) == area:
                    neighbor = step(neighbor, direction)
                    span += 1
                if self.tile(neighbor) in LAND and self.overmap(neighbor) == area:
                    yield neighbor, heading, span, span, span - 1

    def feasible_trip(self, start, end):
        # Distance is horizontal OMT travel. A ramp's vertical step adds no OMTs.
        # Prefer less construction for equally short routes.
        start_state = (start, None)
        costs = {start_state: (0, 0, 0)}
        order = 0
        pending = [(horizontal_distance(start, end), 0, 0, order, start_state)]
        while pending:
            estimate, new_edges, bridge_tiles, _, state = heapq.heappop(pending)
            position, heading = state
            cost = estimate - horizontal_distance(position, end)
            if costs[state] != (cost, new_edges, bridge_tiles):
                continue
            if position == end:
                return cost, new_edges, bridge_tiles
            for to, arrival, travel, added, bridge in self.possible_edges(position, heading):
                # Arrival direction only affects legal construction on straight terrain.
                next_state = (to, arrival if self.tile(to) == "-" else None)
                candidate = cost + travel, new_edges + added, bridge_tiles + bridge
                if candidate >= costs.get(next_state, (math.inf, 0, 0)):
                    continue
                costs[next_state] = candidate
                order += 1
                heapq.heappush(
                    pending,
                    (candidate[0] + horizontal_distance(to, end), *candidate[1:], order, next_state),
                )
        return None

    def dead_end_lengths(self):
        lengths = []
        for start, links in self.graph.items():
            if len(links) != 1 or start in self.frontier:
                continue
            before, current = start, next(iter(links))
            length = int(before[2] == current[2])
            while len(self.graph[current]) == 2 and current not in self.frontier:
                neighbor = next(point for point in self.graph[current] if point != before)
                length += int(current[2] == neighbor[2])
                before, current = current, neighbor
            if len(self.graph[current]) >= 3:
                lengths.append(length)
        return sorted(lengths)


def route_report(network, start, end, actual):
    distance = actual.get(end)
    minimum_outside = min(
        (actual[exit_point] + horizontal_distance(exit_point, end)
         for exit_point in network.frontier if exit_point in actual),
        default=math.inf,
    )
    # Routes outside the sample might shorten the observed trip. The report only
    # classifies the trip within this sample.
    report = {
        "start": start,
        "end": end,
        "road_tiles": distance,
        "road_route_may_leave_sample": distance is None and minimum_outside < math.inf
        or distance is not None and minimum_outside <= distance,
    }
    feasible = network.feasible_trip(start, end)
    if feasible is None:
        return {**report, "status": "no_sampled_route"}
    shortest, new_edges, bridge_tiles = feasible
    status = "no_built_route" if distance is None else (
        "excessive" if distance - shortest > 4 and 2 * distance > 3 * shortest else "within_limit"
    )
    return {
        **report,
        "status": status,
        "shortest_feasible_tiles": shortest,
        "travel_saved": None if distance is None else distance - shortest,
        "new_road_edges": new_edges,
        "new_bridge_tiles": bridge_tiles,
        "manhattan_lower_bound": horizontal_distance(start, end),
    }


def audit(report, radius, trips):
    network = Network(report["overmaps"])
    labels, open_components, sizes = network.components()
    mainland = [city for city in network.cities if not city["island_town"]]
    city_counts = Counter(
        labels[city["position"]] for city in mainland if city["position"] in labels
    )
    main = max(city_counts, key=lambda label: (city_counts[label], sizes[label], -label), default=None)

    island_components = {
        labels[city["position"]] for city in network.cities
        if city["island_town"] and city["position"] in labels
    } - city_counts.keys()

    def access_status(position):
        label = labels.get(position)
        if label is None:
            return "no_road"
        if label == main:
            return "mainland_network"
        if label in island_components:
            return "island_network"
        return "unresolved_boundary" if label in open_components and main in open_components else (
            "separate_component"
        )

    towns = [
        {**city, "access": "island" if city["island_town"] else access_status(city["position"])}
        for city in network.cities
    ]
    def entrance(position):
        # A private farm approach can reach a public road without becoming
        # a public shortcut between towns.
        if position not in network.tracks:
            return {"position": position, "access": access_status(position)}
        visited = {position}
        pending = deque([position])
        while pending:
            tile = pending.popleft()
            for heading in sorted(network.tracks[tile]):
                neighbor = step(tile, DIRECTIONS[heading])
                if neighbor in labels:
                    return {"position": position, "access": access_status(neighbor),
                            "private_approach": neighbor}
                if (neighbor not in visited
                        and (heading + 2) % 4 in network.tracks.get(neighbor, ())):
                    pending.append(neighbor)
                    visited.add(neighbor)
        return {"position": position, "access": "unresolved_private_approach"}

    rural = [
        {
            **site,
            "entrances": [
                entrance(position) for position in site["entrances"]
            ],
        }
        for site in network.rural
    ]
    pairs = defaultdict(set)
    for a, b in combinations(sorted(city["position"] for city in mainland), 2):
        if (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 <= radius**2:
            pairs[a].add(b)
    for a, b in trips:
        if network.overmap(a) not in network.surface or network.overmap(b) not in network.surface:
            raise ValueError(f"trip endpoints must lie inside the sampled overmaps: {a}, {b}")
        pairs[a].add(b)
    routes = []
    for start, ends in sorted(pairs.items()):
        distances = network.road_distances(start)
        routes.extend(route_report(network, start, end, distances) for end in sorted(ends))
    return {
        "generation": report.get("generation"),
        "pair_radius": radius,
        "feasible_model": "estimated_from_land_cover" if network.approximate else "exported_terrain",
        "town_access_counts": dict(Counter(town["access"] for town in towns)),
        "towns": towns,
        "published_crossings_with_broken_links": sorted(network.broken_exits),
        "crossings_to_unsampled_overmaps": sorted(network.frontier),
        "ambiguous_crossings": sorted(network.ambiguous_exits),
        "one_way_internal_links": sorted(network.unmatched_links),
        "road_component_sizes": sorted(sizes, reverse=True),
        "road_cycle_rank": sum(map(len, network.graph.values())) // 2 - len(labels) + len(sizes),
        "dead_end_branch_lengths": network.dead_end_lengths(),
        "route_counts": dict(Counter(route["status"] for route in routes)),
        "routes": routes,
        "rural_access": rural,
        "overmaps": network.measurements,
    }


def parse_trip(value):
    try:
        points = []
        for endpoint in value.split(":"):
            coords = tuple(map(int, endpoint.split(",")))
            if len(coords) == 2:
                coords += (0,)
            if len(coords) != 3 or coords[2] not in (0, 1):
                raise ValueError
            points.append(coords)
        if len(points) != 2 or points[0] == points[1]:
            raise ValueError
        return tuple(points)
    except ValueError:
        raise argparse.ArgumentTypeError("expected distinct x,y[,z]:x,y[,z] positions") from None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path, help="JSON from game-inspect region --street-layout")
    parser.add_argument("--radius", type=int, help="override nearby town pair radius in OMTs")
    parser.add_argument("--trip", type=parse_trip, action="append", default=[],
                        help="also compare a specific absolute OMT trip, x,y[,z]:x,y[,z]")
    args = parser.parse_args()
    try:
        report = json.loads(args.report.read_text())
        radius = args.radius
        if radius is None:
            radius = planner_radius(report["generation"]["settings"])
        if radius < 0:
            raise ValueError("pair radius must be nonnegative")
        result = audit(report, radius, args.trip)
    except (KeyError, TypeError, ValueError, OSError) as error:
        parser.exit(2, f"{parser.prog}: {error}\n")
    json.dump(result, sys.stdout, indent=2)
    print()


if __name__ == "__main__":
    main()
