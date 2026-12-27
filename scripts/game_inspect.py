#!/usr/bin/env python3
"""Run the development-only map inspector and analyze its engine exports."""

import argparse
from collections import Counter, defaultdict
from itertools import chain
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from functools import partial

import artifact_identity
from data_query import load as load_definitions
import mapgen_reuse


ROOT = Path(__file__).resolve().parent.parent
WORKER = Path("out/build/linux-tests/tests/cata_inspect")
DOCKER = Path("build-scripts/run-docker.sh")
CONTAINER_FLAG = "--_inside-inspector-container"
ROTATIONS = (0, 90, 180, 270)
MAX_SEED = 2**32 - 1
MAX_SEEDS = 32
MAX_OVERMAPS = 16
OMT_SIZE = 24
COLLECTIONS = (
    "items", "monsters", "deferred_spawns", "npcs", "vehicles", "fields", "traps", "roads",
)
TILE_FEATURES = ("terrain", "furniture", "doors", "vertical")
INCLUDES = (*COLLECTIONS, *TILE_FEATURES, "loot", "segments", "structure")
TRACE_CATEGORIES = {"terrain": 1, "furniture": 2, "loot": 4, "encounters": 8}


class InspectorError(Exception):
    pass


def bounded(low, high):
    def parse(value):
        try:
            number = int(value)
        except ValueError:
            raise argparse.ArgumentTypeError(f"expected an integer from {low} to {high}") from None
        if not low <= number <= high:
            raise argparse.ArgumentTypeError(f"expected an integer from {low} to {high}")
        return number

    return parse


def seed_value(value):
    return bounded(1, MAX_SEED)(value)


def parse_list(value, parse, limit):
    values = value.split(",")
    if len(values) > limit:
        raise argparse.ArgumentTypeError(f"expected at most {limit} values")
    result = tuple(parse(value.strip()) for value in values)
    if len(set(result)) != len(result):
        raise argparse.ArgumentTypeError("duplicate values are not allowed")
    return result


def seed_list(value):
    return parse_list(value, seed_value, MAX_SEEDS)


def rotation(value):
    if value not in tuple(map(str, ROTATIONS)):
        raise argparse.ArgumentTypeError("expected 0, 90, 180, or 270")
    return int(value)


def rotations(value):
    return ROTATIONS if value == "all" else parse_list(value, rotation, len(ROTATIONS))


def includes(value):
    def category(name):
        if name not in INCLUDES:
            raise argparse.ArgumentTypeError(f"unknown category {name!r}; choose from {', '.join(INCLUDES)}")
        return name

    return parse_list(value, category, len(INCLUDES))


def trace_categories(value):
    def category(name):
        if name not in TRACE_CATEGORIES:
            raise argparse.ArgumentTypeError(f"unknown trace category {name!r}")
        return TRACE_CATEGORIES[name]

    return sum(parse_list(value, category, len(TRACE_CATEGORIES)))


def relative_position(value):
    values = value.split(",")
    if len(values) != 3:
        raise argparse.ArgumentTypeError("expected x,y,z relative to the rotated facility origin")
    return tuple(bounded(-1_000_000, 1_000_000)(part) for part in values)


def overmap_center(value):
    values = value.split(",")
    if len(values) != 2:
        raise argparse.ArgumentTypeError("expected x,y in overmap coordinates")
    return tuple(bounded(-10_000, 10_000)(part) for part in values)


def parse_args(argv):
    parser = argparse.ArgumentParser(
        prog="game-inspect", description="Generate and inspect maps with the real game engine.",
    )
    parser.add_argument("--no-build", action="store_true", help="reuse the Linux inspector binary")
    parser.add_argument("--draft-root", type=Path, help=argparse.SUPPRESS)
    commands = parser.add_subparsers(dest="command", required=True)

    def command(name, help_text, *, projection=False, seeded=False):
        sub = commands.add_parser(name, help=help_text)
        if name not in ("inspect", "compare"):
            sub.add_argument("--no-build", action="store_true", default=argparse.SUPPRESS)
        sub.add_argument("--output", "-o", type=Path, help="write JSON to this file instead of stdout")
        sub.add_argument("--json", action="store_true", help="emit JSON (the default)")
        if projection:
            detail = sub.add_mutually_exclusive_group()
            detail.add_argument("--summary", action="store_true", help="show counts and layout summary (default)")
            detail.add_argument("--include", type=includes, default=(), help="comma-separated detail categories")
            detail.add_argument("--full", action="store_true", help="include all native export fields")
        if seeded:
            sub.add_argument("--seed", type=seed_value, help="random seed (default: 1)")
        return sub

    generate = command("generate", "force a location to generate", projection=True, seeded=True)
    generate.add_argument("location")
    generate.add_argument("--rotation", type=rotation, default=0)

    inspect = command("inspect", "inspect an existing map export without Docker", projection=True)
    inspect.add_argument("input", type=Path, help="map export or find result with an embedded map")
    inspect.add_argument("--reuse", help="inspect a nested mapgen reuse contract at a supplied placement")
    inspect.add_argument("--reuse-at", type=relative_position, help="absolute map-square anchor x,y,z")
    inspect.add_argument("--reuse-rotation", type=rotation, help="total clockwise rotation in degrees")

    compare = command("compare", "compare two existing map exports without Docker")
    compare.add_argument("before", type=Path)
    compare.add_argument("after", type=Path)
    compare.add_argument("--mode", choices=("structure", "population", "exact"), default="structure")
    compare.add_argument("--alignment", choices=("absolute", "relative"), default="absolute")
    compare.add_argument("--full", action="store_true", help="include every difference instead of examples")

    export = command("export", "force generation and write a full map export", seeded=True)
    export.add_argument("location")
    export.add_argument("--rotation", type=rotation, default=0)
    export.add_argument("--trace", type=trace_categories, help="terrain,furniture,loot,encounters")
    export.add_argument("--trace-at", type=relative_position, help="limit trace to relative x,y,z")

    explain = command("explain", "explain one generated square", seeded=True)
    explain.add_argument("location")
    explain.add_argument("--rotation", type=rotation, default=0)
    explain.add_argument("--at", required=True, type=relative_position, dest="trace_at")
    explain.add_argument(
        "--include", type=trace_categories, dest="trace", default=3,
        help="trace categories: terrain,furniture (default), loot, encounters",
    )

    find = command("find", "search normal overmap generation for a location", projection=True, seeded=True)
    find.add_argument("location")
    find.add_argument("--max-overmaps", type=bounded(1, MAX_OVERMAPS), default=1)
    find.add_argument("--inspect", action="store_true", help="inspect the first matching map")

    region = command("region", "summarize normal overmap generation", seeded=True)
    region.add_argument("--overmaps", type=bounded(1, MAX_OVERMAPS), default=1)
    region.add_argument("--center", type=overmap_center, help="center of the sample in overmap coordinates (default: 0,0)")
    region.add_argument("--city-size", type=bounded(4, 12), help="override the fresh world's city size")
    region.add_argument("--city-spacing", type=bounded(2, 5), help="override the fresh world's city spacing")
    region.add_argument("--street-layout", action="store_true", help="capture spatial states during street generation")
    region.add_argument("--placements", action="store_true", help="export individual settlement property placements")
    region.add_argument("--generation-order", choices=("forward", "reverse"),
                        help="generate overmaps serially in the requested order instead of in parallel")
    region.add_argument("--warm-repeat", action="store_true", help="time a repeat with warm planning caches")
    region.add_argument("--location", help="filter counts to this exact terrain or special ID")
    region.add_argument("--category", choices=("terrain", "special"), help="report one kind of count")
    region.add_argument("--full", action="store_true", help="report all counts, not only leading IDs")

    sample = command("sample", "measure generated content over seeds and rotations", seeded=True)
    sample.add_argument("location")
    seeds = sample.add_mutually_exclusive_group()
    seeds.add_argument("--seeds", type=bounded(1, MAX_SEEDS), help="number of consecutive seeds (default: 10)")
    seeds.add_argument("--seed-list", type=seed_list, help="comma-separated explicit seeds")
    sample.add_argument("--rotations", type=rotations, default=(0,), help="all or comma-separated degrees")
    sample.add_argument("--findings-only", action="store_true", help="omit distributions and per-sample detail")
    sample.add_argument("--trace-groups", action="store_true", help="measure recorded loot and encounter group placements")

    for sub in (generate, inspect, export, find):
        sub.add_argument("--structure", action="store_true", help="attach derived structural metadata")

    args = parser.parse_args(argv)
    if args.draft_root is not None:
        args.draft_root = (ROOT / args.draft_root).resolve()
        allowed = (ROOT / "out/location-validation").resolve()
        if (args.draft_root.parent != allowed or not (args.draft_root / "data/json").is_dir()
                or not args.no_build or args.command in ("inspect", "compare")):
            parser.error("--draft-root requires an isolated validation directory and --no-build")
    if args.command == "export" and args.output is None:
        parser.error("export requires --output")
    if args.command == "export" and args.trace_at is not None and args.trace is None:
        parser.error("--trace-at requires --trace")
    if args.command == "find" and (args.include or args.structure) and not args.inspect:
        parser.error("find requires --inspect to report map detail")
    if args.command == "inspect":
        if bool(args.reuse) != (args.reuse_at is not None) or (args.reuse_rotation is not None and not args.reuse):
            parser.error("--reuse and --reuse-at must be supplied together")
    if args.command == "sample":
        if args.trace_groups and args.findings_only:
            parser.error("--trace-groups requires distributions")
        if args.seed_list is not None and args.seed is not None:
            parser.error("--seed cannot be combined with --seed-list")
        start = args.seed or 1
        stop = start + (args.seeds or 10)
        if args.seed_list is None and stop - 1 > MAX_SEED:
            parser.error(f"consecutive seeds would exceed {MAX_SEED}")
        args.sample_seeds = args.seed_list or tuple(range(start, stop))
    if hasattr(args, "seed"):
        args.seed = args.seed or 1
    return args


def read_result(path):
    with path.open(encoding="utf-8") as source:
        data = json.load(source)
    if not isinstance(data, dict) or type(data.get("format_version")) is not int or data["format_version"] != 1:
        raise InspectorError(f"{path}: expected a version 1 inspector export")
    return data


def run_worker(mode, location, seed, rotate, limit, *, trace=None, trace_at=None, city_settings=None,
               street_layout=False, placements=False, center=None, generation_order=None,
               warm_repeat=False, draft_root=None):
    scratch = ROOT / "out"
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="game-inspect-", dir=scratch) as directory:
        directory = Path(directory).resolve()
        user = directory / "user"
        user.mkdir()
        output = directory / "result.json"
        companion = directory / "trace.json"
        command = [ROOT / WORKER, mode, location, str(seed), str(rotate), str(limit), user, output]
        if trace is not None:
            command += [companion, str(trace), *(str(value) for value in trace_at or ())]
        captures = [name for name, enabled in (("street-layout", street_layout), ("placements", placements))
                    if enabled]
        if generation_order:
            captures.append(generation_order)
        if warm_repeat:
            captures.append("warm-repeat")
        if city_settings is not None or captures or center is not None:
            command += [str(value) if value is not None else "-" for value in (city_settings or (None, None))]
        if center is not None:
            command += [str(value) for value in center]
        if captures:
            command.append(",".join(captures))
        log = directory / "worker.log"
        with log.open("w+b") as logs:
            result = subprocess.run(
                command,
                cwd=draft_root or ROOT, stdout=logs, stderr=subprocess.STDOUT,
                env={**os.environ, "HOME": str(directory), "TMPDIR": str(directory)},
                timeout=120 if draft_root else None,
            )
            try:
                if result.returncode:
                    raise InspectorError(f"worker exited with status {result.returncode}")
                data = read_result(output)
                if trace is not None:
                    data["_trace"] = read_result(companion)
                return data
            except (OSError, ValueError, InspectorError) as exc:
                logs.seek(max(0, logs.tell() - 8192))
                tail = logs.read().decode("utf-8", errors="replace").strip()
                error = f"{mode} {location} (seed {seed}, rotation {rotate}): {exc}"
                raise InspectorError(f"{error}\n{tail}" if tail else error) from exc


def tiles_for(data):
    return {
        tuple(tile["position"]): tile
        for floor in data["floors"]
        for tile in floor["tiles"]
    }


def neighbors(position):
    x, y, z = position
    return ((x - 1, y, z), (x + 1, y, z), (x, y - 1, z), (x, y + 1, z))


def regions(positions):
    remaining = set(positions)
    result = []
    labels = {}
    for origin in sorted(positions):
        if origin not in remaining:
            continue
        index = len(result)
        pending = [origin]
        remaining.remove(origin)
        for point in pending:
            labels[point] = index
            for neighbor in neighbors(point):
                if neighbor in remaining:
                    remaining.remove(neighbor)
                    pending.append(neighbor)
        result.append({
            "id": index,
            "anchor": origin,
            "tiles": len(pending),
            "bounds": {
                "min": tuple(map(min, zip(*pending))),
                "max": tuple(map(max, zip(*pending))),
            },
        })
    return result, labels


def tile_detail(tiles, category):
    if category in ("terrain", "furniture"):
        return [
            {"position": point, "id": tile[category]}
            for point, tile in tiles.items()
            if tile.get(category) not in (None, "", "f_null")
        ]
    if category == "doors":
        return [
            {"position": point, "state": tile["door"], "terrain": tile["terrain"], "furniture": tile["furniture"]}
            for point, tile in tiles.items()
            if tile.get("door")
        ]
    return [
        {"position": point, "connections": tile["vertical"]}
        for point, tile in tiles.items()
        if tile.get("vertical")
    ]


def anchor_networks(anchors, labels, vertical_links):
    def region(point):
        return point[2], labels[point]

    edges = defaultdict(set)
    for lower, upper in vertical_links:
        start, end = region(lower), region(upper)
        edges[start].add(end)
        edges[end].add(start)
    members = defaultdict(list)
    for anchor in anchors:
        point = tuple(anchor.get("position", ()))
        if point in labels:
            members[region(point)].append(anchor["id"])
    result, visited = [], set()
    for origin in sorted(members):
        if origin in visited:
            continue
        pending = [origin]
        visited.add(origin)
        for node in pending:
            for neighbor in sorted(edges[node] - visited):
                visited.add(neighbor)
                pending.append(neighbor)
        result.append({
            "anchors": sorted(anchor for node in pending for anchor in members[node]),
            "regions": [{"z": z, "id": index} for z, index in sorted(pending)],
        })
    return result


def structural_analysis(data, tiles):
    by_floor = defaultdict(dict)
    for point, tile in tiles.items():
        by_floor[point[2]][point] = tile
    walkable = {point for point, tile in tiles.items() if tile["passable"]}
    potential = walkable | {
        point for point, tile in tiles.items() if tile.get("door") in ("closed", "locked")
    }
    floors = []
    doors = []
    disconnected = []
    walkable_labels = {}
    for z, floor in sorted(by_floor.items()):
        immediate, labels = regions(walkable.intersection(floor))
        walkable_labels.update(labels)
        possible, _ = regions(potential.intersection(floor))
        # Keep the largest component as the reference, not necessarily the one visited first.
        largest = max(immediate, key=lambda item: item["tiles"], default=None)
        disconnected.extend(
            {"z": z, "anchor": item["anchor"], "tiles": item["tiles"]}
            for item in immediate
            if item is not largest
        )
        floors.append({
            "z": z, "walkable_tiles": len(labels), "blocked_tiles": len(floor) - len(labels),
            "walkable_regions": immediate, "potential_regions": possible,
        })
        for door in tile_detail(floor, "doors"):
            point = door["position"]
            adjacent = sorted({labels[edge] for edge in neighbors(point) if edge in labels})
            doors.append({**door, "adjacent_walkable_regions": adjacent})

    # The worker exports absolute map-square tiles and absolute overmap-tile segments.
    def segment(point):
        x, y, z = point
        return x // OMT_SIZE, y // OMT_SIZE, z

    segment_pairs = {}
    known_segments = {tuple(entry["position"]) for entry in data["segments"]}
    boundary_openings = []
    for point in sorted(tiles):
        edges = neighbors(point)
        if point in potential and any(edge not in tiles for edge in edges):
            boundary_openings.append({"position": point, "passable": point in walkable})
        for neighbor in edges:
            if point >= neighbor or neighbor not in tiles:
                continue
            start, end = segment(point), segment(neighbor)
            if start == end or start not in known_segments or end not in known_segments:
                continue
            pair = segment_pairs.setdefault(
                (start, end),
                {"segments": [start, end], "walkable": 0, "potential": 0, "blocked": 0, "crossings": []},
            )
            if point not in potential or neighbor not in potential:
                pair["blocked"] += 1
                continue
            passable = point in walkable and neighbor in walkable
            pair["walkable"] += passable
            pair["potential"] += 1
            pair["crossings"].append({"tiles": [point, neighbor], "passable": passable})

    site_anchors = []
    vertical_ends = []
    vertical_links = []
    anchors = {tuple(entry["position"]): entry["id"]
               for entry in data.get("site_anchors", []) if "position" in entry}
    for anchor in data.get("site_anchors", []):
        point = tuple(anchor.get("position", ()))
        tile = tiles.get(point)
        report = dict(anchor)
        report["observation_status"] = (
            ("segment_only" if anchor["captured"] else "not_captured") if not point else
            "not_captured" if tile is None else "passable" if tile["passable"] else "blocked"
        )
        if point:
            report["observation"] = None if tile is None else {
                "terrain": tile["terrain"], "furniture": tile["furniture"], "passable": tile["passable"],
                "door": tile.get("door"), "walkable_region": walkable_labels.get(point),
                "adjacent_walkable_regions": sorted({
                    walkable_labels[n] for n in neighbors(point) if n in walkable_labels
                }),
            }
        site_anchors.append(report)
        if not tile or not tile.get("vertical"):
            continue
        for direction, dz, reciprocal in (("up", 1, "down"), ("down", -1, "up")):
            if direction not in tile["vertical"]:
                continue
            x, y, z = point
            opposite = (x, y, z + dz)
            destination = tiles.get(opposite)
            status = ("unavailable" if destination is None else
                      "aligned" if reciprocal in destination.get("vertical", ()) else "no_aligned_feature")
            joins_regions = status == "aligned" and point in walkable_labels and opposite in walkable_labels
            if joins_regions:
                vertical_links.append((point, opposite))
            vertical_ends.append({
                "anchor": anchor["id"], "direction": direction, "destination": opposite, "status": status,
                "destination_anchor": anchors.get(opposite),
                "joins_walkable_regions": joins_regions,
            })
    return {
        "floors": floors,
        "disconnected_walkable_regions": disconnected,
        "doors": doors,
        "boundary_openings": boundary_openings,
        "segment_edges": list(segment_pairs.values()),
        "vertical": tile_detail(tiles, "vertical"),
        "site_anchors": site_anchors,
        "vertical_anchor_ends": vertical_ends,
        "captured_anchor_networks": anchor_networks(site_anchors, walkable_labels, vertical_links),
        "roads": data.get("roads", []),
    }


def map_result(data, args):
    if "floors" not in data or "segments" not in data:
        raise InspectorError("input does not contain an inspected map")
    reuse_id = getattr(args, "reuse", None)
    if args.full and not args.structure and not reuse_id:
        return data
    tiles = tiles_for(data)
    reuse = {"reuse_observation": observe_reuse(args, tiles, data.get("site_anchors", []))} if reuse_id else {}
    if args.full:
        return {**data, **reuse, **({"structure": structural_analysis(data, tiles)} if args.structure else {})}
    structure = structural_analysis(data, tiles)
    result = {
        "format_version": data["format_version"],
        "generation": data["generation"],
        "bounds": data["bounds"],
        **reuse,
        **({"artifact_identity": data["artifact_identity"]} if "artifact_identity" in data else {}),
        "summary": {
            "segments": len(data["segments"]),
            "floor_levels": [floor["z"] for floor in data["floors"]],
            "tiles": len(tiles),
            **{name: len(data.get(name, [])) for name in COLLECTIONS},
            "doors": dict(Counter(door["state"] for door in structure["doors"])),
            "walkability": [
                {
                    "z": floor["z"], "walkable_tiles": floor["walkable_tiles"],
                    "blocked_tiles": floor["blocked_tiles"],
                    "walkable_regions": len(floor["walkable_regions"]),
                    "potential_regions": len(floor["potential_regions"]),
                }
                for floor in structure["floors"]
            ],
            **{name: len(structure[name]) for name in (
                "disconnected_walkable_regions", "boundary_openings", "segment_edges", "vertical",
            )},
        },
    }
    for category in args.include:
        if category == "loot":
            result["items"] = data.get("items", [])
        elif category == "structure":
            result["structure"] = structure
        elif category in TILE_FEATURES:
            result[category] = tile_detail(tiles, category)
        else:
            result[category] = data.get(category, [])
            if category == "monsters":
                result["deferred_spawns"] = data.get("deferred_spawns", [])
    if args.structure:
        result["structure"] = structure
    return result


def observe_reuse(args, tiles, anchors):
    entries, _, failures = load_definitions([ROOT / "data/json"])
    if failures:
        raise InspectorError("Could not load the data for reuse inspection.")
    index = mapgen_reuse.Index((entry.source, entry.data) for entry in entries)
    contract = mapgen_reuse.contract_for(index.families.get(args.reuse, ()), args.reuse)
    if contract is None:
        raise InspectorError(f"No reuse contract for {args.reuse}.")
    evidence = mapgen_reuse.report(contract, index)
    turns = (args.reuse_rotation or 0) // 90
    if evidence["status"] != "verified":
        return evidence

    ports, alternatives = mapgen_reuse.check_access(
        contract, args.reuse_at, turns, evidence["size"],
        lambda point: mapgen_reuse.captured_tile(tiles, point, index.tiles),
        role_anchors=mapgen_reuse.captured_role_anchors(anchors),
    )
    return {
        "id": contract.id, "contract_status": evidence["status"], "contract": evidence["contract"],
        "anchor": args.reuse_at, "rotation": turns * 90, "ports": ports,
        "clear_alternatives": alternatives,
    }


def find_result(data, args):
    result = {
        **data,
        "found": bool(data["matches"]),
        "matching_instances": len(data["matches"]),
        "overmaps_searched": len(data["overmaps"]),
        "max_overmaps": args.max_overmaps,
    }
    if data.get("map") is not None:
        result["map"] = map_result(data["map"], args)
    return result


def region_result(data, args):
    categories = ("terrain", "special") if args.category is None else (args.category,)
    count_keys = tuple(f"{category}_counts" for category in ("terrain", "special"))
    totals = {category: Counter() for category in categories}
    overmaps = []

    def ranked(counts):
        pairs = sorted(counts.items(), key=lambda pair: (-pair[1], pair[0]))
        return dict(pairs if args.full else pairs[:10])

    for overmap in data["overmaps"]:
        projected = {
            key: value for key, value in overmap.items() if key not in count_keys
        }
        for category in categories:
            # The worker already filters by location, and it may report an exact rotated
            # terrain match under its unrotated terrain type ID.
            counts = overmap[f"{category}_counts"]
            totals[category].update(counts)
            projected[f"{category}_counts"] = ranked(counts)
        overmaps.append(projected)
    return {
        **data,
        "overmaps": overmaps,
        "overmaps_searched": len(overmaps),
        "filters": {"location": args.location, "category": args.category},
        "totals": {f"{category}_counts": ranked(counts) for category, counts in totals.items()},
    }


def metric_counts(data, structure):
    metrics = defaultdict(Counter)
    for category in ("items", "monsters", "deferred_spawns", "vehicles", "npcs"):
        for record in data.get(category, []):
            identifier = record.get("id")
            count = record.get("count", 1)
            if identifier is not None:
                metrics[category][identifier] += count
                if category == "items" and record.get("charges", 0) > 0:
                    metrics["item_charges"][identifier] += record["charges"]
            if category in ("items", "deferred_spawns"):
                group_type = "loot_group" if category == "items" else "spawn_group"
                group = record.get(group_type) or record.get("group")
                if group is not None:
                    metrics[f"{group_type}s"][group] += count
    if trace := data.get("_trace"):
        for record in trace["events"]:
            if group := record.get("group"):
                metric = "generated_loot_groups" if record["category"] == "loot" else "generated_spawn_groups"
                metrics[metric][group] += record.get("count", 1)
    metrics["doors"].update(door["state"] for door in structure["doors"])
    metrics["structure"].update({
        key: len(structure[key])
        for key in ("disconnected_walkable_regions", "boundary_openings", "segment_edges", "vertical", "roads")
    })
    metrics["structure"]["blocked_segment_edges"] = sum(
        edge["potential"] == 0 for edge in structure["segment_edges"]
    )
    metrics["structure"].update({
        key: sum(floor[key] for floor in structure["floors"])
        for key in ("walkable_tiles", "blocked_tiles")
    })
    for key in ("walkable_regions", "potential_regions"):
        metrics["structure"][key] = sum(len(floor[key]) for floor in structure["floors"])
    return metrics


def distributions(seeds, metrics):
    output = {}
    for category in sorted(set(chain.from_iterable(metrics))):
        counts = [run.get(category, {}) for run in metrics]
        output[category] = {}
        for key in sorted(set(chain.from_iterable(counts))):
            values = [count.get(key, 0) for count in counts]
            low, high = min(values), max(values)
            present = sum(value > 0 for value in values)
            output[category][key] = {
                "mean": sum(values) / len(values),
                "min": low,
                "max": high,
                "present": present,
                "presence": present / len(values),
                "min_seed": seeds[values.index(low)],
                "max_seed": seeds[values.index(high)],
            }
    return output


def sample_findings(structure, generation):
    command = shlex.join([
        "./game-inspect", "generate", generation["location"], "--no-build",
        "--seed", str(generation["seed"]), "--rotation", str(generation["rotation"]),
        "--include", "structure",
    ])
    context = {key: generation[key] for key in ("seed", "rotation")}
    context["reproduce"] = command
    for edge in structure["segment_edges"]:
        if edge["potential"] == 0:
            yield {"kind": "blocked_segment_edge", **context, "segments": edge["segments"]}
    for floor in structure["floors"]:
        regions = floor["potential_regions"]
        largest = max(regions, key=lambda region: region["tiles"], default=None)
        for region in regions:
            if region is not largest:
                yield {"kind": "isolated_region", **context, "z": floor["z"], **region}


def sample_result(args, worker):
    by_rotation = []
    findings = {"blocked_segment_edge": [], "isolated_region": []}
    finding_count = 0
    for rotate in args.rotations:
        records = []
        metrics = []
        for seed in args.sample_seeds:
            options = {"trace": 12} if args.trace_groups else {}
            data = worker("generate", args.location, seed, rotate, 1, **options)
            structure = structural_analysis(data, tiles_for(data))
            for finding in sample_findings(structure, data["generation"]):
                findings[finding["kind"]].append(finding)
                finding_count += 1
            for top in findings.values():
                top.sort(key=lambda item: -item.get("tiles", 0))
                del top[10:]
            if args.findings_only:
                continue
            records.append({
                "generation": data["generation"],
                "disconnected_walkable_regions": structure["disconnected_walkable_regions"],
                **({"trace_dropped": data["_trace"]["dropped"]} if args.trace_groups else {}),
            })
            metrics.append(metric_counts(data, structure))
        if not args.findings_only:
            by_rotation.append({
                "rotation": rotate,
                "distributions": distributions(args.sample_seeds, metrics),
                "samples": records,
            })
    return {
        "format_version": 1,
        "generation": {"mode": "sample", "location": args.location},
        "seeds": args.sample_seeds,
        "sample_count": len(args.sample_seeds) * len(args.rotations),
        "finding_count": finding_count,
        "findings": [finding for top in findings.values() for finding in top],
        **({} if args.findings_only else {"by_rotation": by_rotation}),
    }


def explain_square(data, at):
    origin = data["generation"]["origin"]
    position = tuple(axis * OMT_SIZE + offset for axis, offset in zip(origin[:2], at[:2]))
    position += (origin[2] + at[2],)
    tile = tiles_for(data).get(position)
    if tile is None:
        raise InspectorError(f"no generated tile at facility-relative position {','.join(map(str, at))}")
    return {
        **data["_trace"],
        "relative_position": at,
        "square": tile,
    }


def execute(args, worker=run_worker):
    if args.command == "inspect":
        data = read_result(args.input)
        return map_result(data.get("map") or data, args)
    if args.command == "compare":
        from map_compare import compare_maps

        before, after = (read_result(path) for path in (args.before, args.after))
        return compare_maps(
            before.get("map", before), after.get("map", after),
            mode=args.mode, alignment=args.alignment, full=args.full,
        )
    if args.command == "sample":
        return sample_result(args, worker)
    if args.command == "find":
        data = worker("find", args.location, args.seed, 0 if args.inspect else -1, args.max_overmaps)
        return find_result(data, args)
    if args.command == "region":
        city_settings = (args.city_size, args.city_spacing)
        options = {"city_settings": city_settings} if any(value is not None for value in city_settings) else {}
        if args.street_layout:
            options["street_layout"] = True
        if args.placements:
            options["placements"] = True
        if args.center is not None:
            options["center"] = args.center
        if args.generation_order:
            options["generation_order"] = args.generation_order
        if args.warm_repeat:
            options["warm_repeat"] = True
        data = worker("region", args.location or "-", args.seed, 0, args.overmaps, **options)
        return region_result(data, args)
    trace = getattr(args, "trace", None)
    options = {"trace": trace, "trace_at": args.trace_at} if trace is not None else {}
    data = worker("generate", args.location, args.seed, args.rotation, 1, **options)
    if args.command == "explain":
        return explain_square(data, args.trace_at)
    if args.command == "export":
        args.full = True
    return map_result(data, args)


def emit(result, output):
    json.dump(result, output, ensure_ascii=False, separators=(",", ":") if "floors" in result else None)
    output.write("\n")


def trace_path(path):
    return path.with_suffix(".trace.json")


def game_data_fingerprint(draft_root):
    if draft_root is None:
        return artifact_identity.fingerprints(ROOT, ("game_data",))["game_data"]
    return artifact_identity.digest_mapping({
        name: artifact_identity.file_hash(draft_root / name)
        for name in artifact_identity.tree(draft_root, "data")
    })


def check_build_overlap():
    commands = subprocess.run(
        ["docker", "ps", "--no-trunc", "--format", "{{.Command}}"],
        check=True, text=True, stdout=subprocess.PIPE,
    ).stdout.splitlines()
    for command in commands:
        if re.search(r"build-preset\.sh|build-metrics\.py|cmake --build|ninja -C", command) or (
            CONTAINER_FLAG in command and "--no-build" not in command
        ):
            raise InspectorError("a Docker build is already running; wait for it or pass --no-build")


def docker_inspect(argv, args):
    if not args.no_build:
        check_build_overlap()
    scratch = ROOT / "out"
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="game-inspect-output-", dir=scratch) as directory:
        staged = Path(directory) / "result.json"
        command = [
            "bash", DOCKER, "python3", "scripts/game_inspect.py",
            CONTAINER_FLAG, staged.relative_to(ROOT), *argv,
        ]
        env = {**os.environ, "CATA_DOCKER_INTERACTIVE": "0"}
        # Docker setup and build output must not be mixed with inspector JSON.
        result = subprocess.run(command, cwd=ROOT, env=env, stdout=sys.stderr)
        if result.returncode:
            return result.returncode
        with staged.open(encoding="utf-8") as source:
            if args.output is None:
                shutil.copyfileobj(source, sys.stdout)
            else:
                with args.output.open("w", encoding="utf-8") as output:
                    shutil.copyfileobj(source, output)
        if args.command == "export" and args.trace is not None:
            shutil.copyfile(trace_path(staged), trace_path(args.output))
    return 0


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    staged = None
    if len(argv) >= 2 and argv[0] == CONTAINER_FLAG:
        staged = Path(argv[1])
        argv = argv[2:]
    args = parse_args(argv)
    try:
        if staged is not None:
            if not args.no_build:
                with tempfile.TemporaryDirectory(prefix="game-inspect-build-", dir=ROOT / "out") as scratch:
                    build = subprocess.run(
                        ["bash", "build-scripts/build-preset.sh", "linux-tests", "--target", "cata_inspect"],
                        cwd=ROOT, env={**os.environ, "TMPDIR": scratch},
                    )
                if build.returncode:
                    return build.returncode
            if not os.access(ROOT / WORKER, os.X_OK):
                raise InspectorError("Linux inspector binary unavailable; run without --no-build")
            identity = artifact_identity.status(
                ROOT, ROOT / "out/build", selected=("native_inspector",)
            )["native_inspector"]
            if identity["status"] != "CURRENT":
                print(f"game-inspect: warning: native inspector is {identity['status']}: {identity['reason']}",
                      file=sys.stderr)
            data_before = game_data_fingerprint(args.draft_root)
            result = execute(args, partial(run_worker, draft_root=args.draft_root))
            data_after = game_data_fingerprint(args.draft_root)
            data_identity = {
                "source": "draft" if args.draft_root else "checkout",
                "status": "CURRENT" if data_before == data_after else "UNKNOWN",
                "input_fingerprint": data_before if data_before == data_after else None,
            }
            if data_identity["status"] == "UNKNOWN":
                print("game-inspect: warning: live game data changed during the inspection", file=sys.stderr)
            result["artifact_identity"] = {"native_inspector": identity, "game_data": data_identity}
            if isinstance(result.get("map"), dict):
                result["map"]["artifact_identity"] = result["artifact_identity"]
            if companion := result.pop("_trace", None):
                companion["artifact_identity"] = result["artifact_identity"]
                with trace_path(ROOT / staged).open("w", encoding="utf-8") as output:
                    emit(companion, output)
            with (ROOT / staged).open("w", encoding="utf-8") as output:
                emit(result, output)
        elif args.command in ("inspect", "compare"):
            result = execute(args)
            if args.output is None:
                emit(result, sys.stdout)
            else:
                with args.output.open("w", encoding="utf-8") as output:
                    emit(result, output)
        else:
            return docker_inspect(argv, args)
    except (InspectorError, OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as exc:
        print(f"game-inspect: {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130
    return 0


if __name__ == "__main__":
    sys.exit(main())
