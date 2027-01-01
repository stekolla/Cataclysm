"""Measure first-time destination and road reveals in the disposable browser harness."""

import argparse
from contextlib import contextmanager
from itertools import combinations
import json
import math
from pathlib import Path
import re
import sqlite3
import statistics
import subprocess
import sys
import uuid
import zlib


ROOT = Path(__file__).resolve().parents[1]
OVERMAP_SIZE = 180
REGION_RADIUS = 2
REVEAL_LIMIT_MS = 100
REFUGEE_MISSION = "MISSION_REACH_REFUGEE_CENTER"
REFUGEE_LOCATION = "refctr_S3e"
MAJOR_SITES = {"evac_center", "ranch_camp", "hub_01", "Necropolis", "Central Lab", "bandit_camp"}
FRAME = re.compile(r"Gameplay command: ([\d.]+) ms, next frame: ([\d.]+) ms")
ROUTE_MESSAGE = "You mark the refugee center and the road that leads to it"


def browser(*args):
    return subprocess.run(
        [str(ROOT / "browser"), *args],
        cwd=ROOT,
        check=True,
        text=True,
        capture_output=True,
        timeout=120,
    ).stdout


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def save_json(data):
    return json.loads(data.split(b"\n", 1)[1] if data.startswith(b"# version ") else data)


def area_of(point):
    return tuple(axis // OVERMAP_SIZE for axis in point[:2])


def in_initial_region(point):
    return max(map(abs, area_of(point))) <= REGION_RADIUS


def absolute(area, tile):
    return tuple(a * OVERMAP_SIZE + b for a, b in zip(area, tile[:2])) + (tile[2],)


@contextmanager
def snapshot():
    name = "reveal-bench-" + uuid.uuid4().hex
    browser("snapshot", "create", name)
    try:
        yield ROOT / "out" / "browser" / "snapshots" / name / "world"
    finally:
        browser("snapshot", "delete", name)


def reserved_sites(plan):
    sites = {}
    for batch in plan["sites"]:
        require(not batch["failed_required"], "Required global placement failed")
        for site in batch["placements"]:
            key = site["special"]
            require(key not in sites, f"Duplicate reservation for {key}")
            require(
                max(map(abs, site["area"])) <= REGION_RADIUS,
                f"{key} is outside the initial region",
            )
            sites[key] = site
    require(len(sites) == 14, f"Expected 14 globally unique sites, found {len(sites)}")
    require(sites["evac_center"]["area"] == [0, 0], "Refugee Center is outside the central overmap")
    return sites


def reserved_refugee_target(plan):
    sites = reserved_sites(plan)
    origins = {key: absolute(site["area"], site["origin"]) for key, site in sites.items()}
    for first, second in combinations(origins, 2):
        pair = {first, second}
        if pair == {"evac_center", "ranch_camp"}:
            continue
        minimum = 180 if pair <= MAJOR_SITES else 60
        require(
            math.dist(origins[first][:2], origins[second][:2]) >= minimum,
            f"{first} and {second} violate their {minimum}-tile spacing",
        )

    unique_tiles = {
        absolute(site["area"], tile)
        for site in sites.values()
        for tile, _ in site["geometry"]["tiles"]
    }
    center = origins["evac_center"][:2]
    require(plan["starts"], "No scenario starts are reserved")
    for key, start in plan["starts"].items():
        require(
            tuple(start) in unique_tiles or math.dist(start[:2], center) <= 120,
            f"{key} violates the Refugee Center start limit",
        )

    center_site = sites["evac_center"]
    targets = [
        absolute(center_site["area"], tile)
        for tile, terrain in center_site["geometry"]["tiles"]
        if terrain == REFUGEE_LOCATION or terrain.startswith(REFUGEE_LOCATION + "_")
    ]
    require(len(targets) == 1, f"Expected one Refugee Center quest target, found {len(targets)}")
    return targets[0]


def seen_tiles(world, character):
    seen = {tuple(tile) for tile in character["deferred_overmap_reveals"]}
    database, = world.glob("#*.sqlite3")
    with sqlite3.connect(database.resolve().as_uri() + "?mode=ro", uri=True) as connection:
        rows = connection.execute("SELECT path, compression, data FROM files WHERE path LIKE '.seen.%'")
        for path, compression, data in rows:
            if compression == "zlib":
                data = zlib.decompress(data)
            else:
                require(not compression, f"Unsupported visibility compression {compression}")
            area = tuple(map(int, path.split(".")[2:]))
            for z, runs in enumerate(save_json(data)["visible"], -10):
                offset = 0
                for visible, length in runs:
                    if visible:
                        seen.update(
                            absolute(area, (index % OVERMAP_SIZE, index // OVERMAP_SIZE, z))
                            for index in range(offset, offset + length)
                        )
                    offset += length
    return seen


def save_character(world):
    filename, = world.glob("*.sav")
    return save_json(filename.read_bytes())


def spawn_giver(approach=True):
    # The Refugee Center lead normally comes from a terminal. The harness invokes
    # its production start handler through normal mission assignment to time the
    # reveal without traveling to and operating the terminal.
    move = 'harness.npc("guard")' if approach else ""
    return """
local avatar = gapi.get_avatar()
local here = gapi.get_map()
local p = avatar:bub_pos()
for _, offset in ipairs({{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) do
    local square = TripointBubMs.new(p.x + offset[1], p.y + offset[2], p.z)
    if here:passable(square) and not gapi.get_creature_at(square) then
        assert(here:place_npc(square, "guard"), "Could not prepare a mission giver")
        -- Approach the giver through the harness so the location is drawn
        -- before acceptance, including after an overmap teleport.
        """ + move + """
        local origin = coords.project_to_omt(avatar:abs_pos())
        return {origin.x, origin.y, origin.z}
    end
end
error("No walkable square for mission setup")
"""


def outside_origin(target, approach):
    # Keep setup on an actual road in an explored overmap beside the initial
    # region. Road search and travel happen before the timed assignment.
    width = OVERMAP_SIZE
    boundary = (-REGION_RADIUS * width, (REGION_RADIUS + 1) * width - 1)
    centers = [
        (boundary[0] - 41, target[1]),
        (boundary[1] + 41, target[1]),
        (target[0], boundary[0] - 41),
        (target[0], boundary[1] + 41),
    ]
    centers.sort(key=lambda position: math.dist(position, target[:2]))
    candidates = ", ".join(f"TripointAbsOmt.new({x}, {y}, 0)" for x, y in centers)
    return f"""
local params = OmtFindParams.new()
params:add_type("road", OtMatchType.TYPE)
params:set_search_range(0, 40)
params:set_search_layers(0, 0)
for _, center in ipairs({{{candidates}}}) do
    local road = overmapbuffer.find_closest(center, params)
    if road then
        gapi.place_player_overmap_at(road)
        break
    end
end
""" + spawn_giver(approach)


def measure(seed, cohort, approach):
    browser("reset")
    browser("game", "new", "--seed", str(seed))
    with snapshot() as world:
        master = save_json((world / "master.gsav").read_bytes())
        target = reserved_refugee_target(master["regional_plan"])
        before = seen_tiles(world, save_character(world)) if cohort == "inside" else None
    setup = outside_origin(target, approach) if cohort == "across" else spawn_giver(approach)
    origin = tuple(json.loads(browser("lua", setup)))
    require(
        in_initial_region(origin) == (cohort == "inside"),
        f"Wrong side of the initial region boundary for origin {origin}",
    )
    setup_frames = FRAME.findall(browser("logs", "--tail", "40"))
    setup_frame_ms = float(setup_frames[-1][1]) if setup_frames else None
    if before is None:
        with snapshot() as world:
            before = seen_tiles(world, save_character(world))
    if target in before:
        return {"seed": seed, "cohort": cohort, "skipped": "Destination was already visible"}

    logs = set(browser("logs", "--tail", "40").splitlines())
    result = json.loads(browser("game", "mission", "assign", REFUGEE_MISSION, "--giver", "guard"))
    # Compare the actual console lines to detect a missing timing sample. Two
    # commands with the same measurements still have distinct console timestamps.
    new_lines = [line for line in browser("logs", "--tail", "40").splitlines() if line not in logs]
    frames = [match.groups() for line in new_lines if (match := FRAME.search(line))]
    require(len(frames) == 1, f"Expected one new assignment timing, found {len(frames)}")
    command_ms, frame_ms = map(float, frames[0])
    require(
        tuple(result["target"][axis] for axis in "xyz") == target,
        f"Mission assigned the wrong Refugee Center tile, expected {target}",
    )
    with snapshot() as world:
        character = save_character(world)
        after = seen_tiles(world, character)
    require(target in after, "Quest target did not become visible")
    messages = character["player_messages"]["messages"]
    require(
        any(ROUTE_MESSAGE in entry["message"] for entry in messages),
        "Production reveal reported that it could not find a road to the Refugee Center",
    )
    if cohort == "across":
        new_tiles = after - before
        require(
            {in_initial_region(point) for point in new_tiles} == {False, True},
            "The reveal did not add visibility on both sides of the initial region boundary",
        )
    return {
        "seed": seed,
        "cohort": cohort,
        "origin": origin,
        "target": target,
        "setup_frame_ms": setup_frame_ms,
        "approached_giver": approach,
        "assignment_ms": command_ms,
        "next_frame_ms": frame_ms,
        "newly_visible_tiles": len(after - before),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--count", type=int, default=20, help="worlds per cohort")
    parser.add_argument("--first-seed", type=int, default=1)
    parser.add_argument("--minimum-samples", type=int, default=20, help="timed reveals per cohort")
    parser.add_argument("--cohort", choices=("both", "inside", "across"), default="both")
    parser.add_argument("--immediate", action="store_true",
                        help="assign immediately after setup without first drawing the meeting")
    args = parser.parse_args()
    if not 0 < args.minimum_samples <= args.count or not 0 <= args.first_seed <= 2**32 - args.count:
        parser.error("Use positive sample counts and an unsigned 32-bit seed range")

    cohorts = ("inside", "across") if args.cohort == "both" else (args.cohort,)
    passed = True
    for cohort in cohorts:
        times = []
        failures = 0
        skipped = 0
        for seed in range(args.first_seed, args.first_seed + args.count):
            try:
                sample = measure(seed, cohort, not args.immediate)
                if "skipped" in sample:
                    skipped += 1
                else:
                    times.append(sample["next_frame_ms"])
            except (ValueError, KeyError, sqlite3.Error, subprocess.SubprocessError) as error:
                failures += 1
                sample = {"seed": seed, "cohort": cohort, "error": str(error)}
                if isinstance(error, subprocess.CalledProcessError):
                    sample["stderr"] = error.stderr.strip()
            print(json.dumps(sample), flush=True)
        times.sort()
        p95 = times[math.ceil(0.95 * len(times)) - 1] if times else None
        cohort_passed = (
            not failures and len(times) >= args.minimum_samples and p95 < REVEAL_LIMIT_MS
        )
        passed &= cohort_passed
        print(json.dumps({
            "cohort": cohort,
            "samples": len(times),
            "skipped": skipped,
            "failures": failures,
            "median_ms": statistics.median(times) if times else None,
            "p95_ms": p95,
            "passed": cohort_passed,
        }), file=sys.stderr)
    return int(not passed)


if __name__ == "__main__":
    sys.exit(main())
