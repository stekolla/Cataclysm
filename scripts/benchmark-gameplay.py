"""Replay game-wide performance scenarios in the disposable Chromium harness."""

import argparse
from collections import defaultdict
from contextlib import contextmanager
import hashlib
import json
import math
import os
from pathlib import Path
import runpy
import statistics
import subprocess
import sys
from tempfile import NamedTemporaryFile
import time
import uuid


ROOT = Path(__file__).resolve().parents[1]
BROWSER = ROOT / "browser"
WORLD = runpy.run_path(str(ROOT / "scripts/benchmark-world-creation.py"))
QUEST = runpy.run_path(str(ROOT / "scripts/benchmark-quest-reveal.py"))
TIERS = {"quick": 1, "full": 3, "extended": 20}

# The timed move or activity uses normal gameplay input. These scripts only
# position the player and prepare stable prerequisites.
PAVEMENT = """
local player = gapi.get_avatar()
local here = gapi.get_map()
local origin = player:bub_pos()
local pavement = TerId.new("t_pavement"):int_id()
local no_furniture = FurnId.new("f_null"):int_id()
local function offset(x, y)
    return TripointBubMs.new(origin.x + x, origin.y + y, origin.z)
end
local function clear(x, y)
    local tile = offset(x, y)
    here:set_ter_at(tile, pavement)
    here:set_furn_at(tile, no_furniture)
    assert(here:passable(tile), "Arena tile is blocked")
end
"""

FIELD = 'harness.go_to("field")\n'
EXPLORE = """
local player = gapi.get_avatar()
local center = coords.project_to_omt(player:abs_pos())
for i = 1, COUNT do
    local destination = TripointAbsOmt.new(center.x + i * 8, center.y, 0)
    gapi.place_player_overmap_at(destination)
    assert(coords.project_to_omt(player:abs_pos()) == destination, "Did not load the save fixture tile")
end
return COUNT
"""

SCENARIOS = {
    "startup": ("startup", "ordinary", True),
    "world": ("world", "ordinary", True),
    "world-dense": ("world", "stress", False),
    "walk": ("exploration", "ordinary", True),
    "explore-boundary": ("exploration", "stress", False),
    "combat": ("combat", "ordinary", False),
    "combat-horde": ("combat", "stress", False),
    "wait": ("activities", "ordinary", False),
    "wait-long": ("activities", "stress", False),
    "sleep": ("activities", "ordinary", False),
    "sleep-deep": ("activities", "stress", False),
    "inventory": ("inventory", "ordinary", True),
    "inventory-stockpile": ("inventory", "stress", False),
    "craft": ("crafting", "ordinary", False),
    "craft-stockpile": ("crafting", "stress", False),
    "lighting": ("rendering", "ordinary", False),
    "lighting-multilevel": ("rendering", "stress", False),
    "navigation": ("navigation", "ordinary", False),
    "navigation-distant": ("navigation", "stress", False),
    "save-load": ("persistence", "ordinary", False),
    "save-load-explored": ("persistence", "stress", False),
    "quest-inside": ("quests", "ordinary", True),
    "quest-across": ("quests", "stress", False),
}


def browser(*args):
    result = subprocess.run(
        [str(BROWSER), *args], cwd=ROOT, capture_output=True, text=True, timeout=120
    )
    if result.returncode:
        raise ValueError(f"{' '.join(args[:2])}: {result.stderr.strip() or result.stdout.strip()}")
    return result.stdout


def command(*args):
    return json.loads(browser(*args))


def state(*categories):
    selectors = ("--include", ",".join(categories)) if categories else ()
    return command("game", "state", *selectors)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def elapsed(action, *args):
    started = time.perf_counter()
    result = action(*args)
    return result, (time.perf_counter() - started) * 1000


def measured_keys(*keys):
    timings = command("sequence", *keys, "--timing")["timings"]
    require(len(timings) == len(keys), "The browser did not report timing for all inputs")
    return timings


def last_engine_frame():
    text = browser("logs", "--tail", "40")
    frames = WORLD["FRAME"].findall(text)
    require(frames, "No engine command frame timings in browser log")
    return dict(zip(("engine_command_ms", "engine_next_frame_ms"), map(float, frames[-1])))


def measure_startup():
    _, harness_ms = elapsed(browser, "reset")
    status = command("status", "--json")
    require(status["runtime"] == "initialized", "Runtime did not reach the title")
    require(state()["runtime"] == "title", "Expected the title screen")
    metadata = {field: status[field] for field in (
        "browser", "preset", "viewport", "logicalProcessors", "requestedWorkers",
        "crossOriginIsolated", "storage",
    ) if field in status}
    metadata["artifacts"] = {
        name: artifact["artifact_fingerprint"]
        for name, artifact in status.get("artifactIdentity", {}).get("loaded", {}).items()
        if artifact and artifact.get("artifact_fingerprint")
    }
    return {"startup_harness_ms": harness_ms, "browser": metadata}


def fresh_world(seed, dense=False):
    browser("reset")
    if dense:
        with NamedTemporaryFile("w", suffix=".lua") as script:
            script.write("return {}\n")
            script.flush()
            result = command(
                "scenario", "--file", script.name, "--seed", str(seed),
                "--city-size", "12", "--city-spacing", "2",
            )
        require(result["settings"]["CITY_SIZE"] == 12, "Dense settings were not applied")
    else:
        browser("game", "new", "--seed", str(seed))
    sample = WORLD["read_sample"](seed, browser("logs", "--tail", "50"))
    before = state()
    require(before["runtime"] == "gameplay" and before["game"]["seed"] == seed,
            "Expected a playable world with the requested seed")
    return sample


def move_run(stress):
    # Place the player on the last tile of a not yet visited overmap. The
    # measured walk crosses that boundary naturally. The ordinary case moves
    # on a prepared path in a field near the start.
    edge = """
local center = coords.project_to_omt(gapi.get_avatar():abs_pos())
local target = TripointAbsOmt.new(539, center.y, 0)
gapi.place_player_overmap_at(target)
local player = gapi.get_avatar()
local abs = player:abs_pos()
local distance = 23 - abs.x % 24
local p = player:bub_pos()
gapi.place_player_local_at(TripointBubMs.new(p.x + distance, p.y, p.z))
return coords.project_to_omt(player:abs_pos()).x
"""
    if stress:
        require(command("lua", edge) == 539, "Player did not reach the overmap edge")
    browser("press", "!")
    command("lua", ("" if stress else FIELD) + PAVEMENT + """
for x = 0, 19 do clear(x, 0) end
return true
""")
    before = state()
    timings = measured_keys(*(["Right"] * (12 if stress else 6)))
    after = state()
    start = before["player_position"]
    end = after["player_position"]
    require(end["x"] > start["x"] and after["turn"] > before["turn"],
            f"Player did not walk east from {start} to {end}")
    if stress:
        require(end["x"] // 24 >= 540, "Player did not cross the regional boundary")
    return {"keys": timings, "turns": after["turn"] - before["turn"], "end_position": end}


def combat_run(stress):
    count = 70 if stress else 4
    browser("press", "!")
    report = command("lua", FIELD + PAVEMENT + f"""
local count = 0
for y = -10, 10 do
    for x = -16, -6 do
        clear(x, y)
        if count < {count} and not gapi.get_creature_at(offset(x, y)) then
            if gapi.place_monster_at(MonsterTypeId.new("mon_zombie"), offset(x, y)) then
                count = count + 1
            end
        end
    end
end
return count
""")
    require(report == count, f"Prepared {report} monsters instead of {count}")
    before = state()
    timings = measured_keys(*(["5"] * 6))
    after = state()
    require(after["turn"] > before["turn"], "Combat did not advance the turn")
    return {"keys": timings, "spawned_monsters": count, "turns": after["turn"] - before["turn"]}


def await_gameplay(min_turn, timeout_s=45):
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        try:
            after = state()
        except ValueError as error:
            if "not at a supported input boundary" not in str(error):
                raise
            continue
        require(after["runtime"] == "gameplay", "Activity closed the game")
        if after["turn"] >= min_turn:
            return after
        time.sleep(0.1)
    raise ValueError(f"The activity did not reach turn {min_turn}")


def activity_run(name, stress):
    browser("game", "goto", "field")
    # Give the player an alarm clock so the same menus appear in every
    # fixture, regardless of the profession's starting inventory.
    browser("game", "give", "wristwatch")
    browser("press", "!")
    if name.startswith("sleep"):
        command("lua", f"""
local player = gapi.get_avatar()
player:set_fatigue({1200 if stress else 300})
gapi.get_map():set_furn_at(player:bub_pos(), FurnId.new("f_bed"):int_id())
return true
""")
        before_turn = state()["turn"]
        browser("sequence", "$", "Y")
        key, minimum = ("9", 3600) if stress else ("3", 300)
    else:
        before_turn = state()["turn"]
        browser("sequence", "|", "w")
        key, minimum = ("6", 6 * 3600 - 1) if stress else ("1", 5 * 60 - 1)
    # Start timing after the wait/sleep menu is open. Completion is the point
    # at which the gameplay bridge observes elapsed game time again.
    started = time.perf_counter()
    timings = measured_keys(key)
    after = await_gameplay(before_turn + minimum)
    elapsed_seconds = time.perf_counter() - started
    turns = after["turn"] - before_turn
    return {
        "keys": timings, "activity_harness_ms": elapsed_seconds * 1000,
        "turns": turns, "turns_per_harness_second": turns / elapsed_seconds,
    }


def interface_run(name, stress):
    # Use fixed stocks and a commonly available recipe to exercise production
    # filtering and list construction. Opening and closing a menu spends no turn.
    if stress:
        command("lua", """
for _, id in ipairs({"stick", "rag", "bottle_plastic", "string_36", "rock", "hammer", "flashlight"}) do
    harness.give(id, 40, false)
end
return true
""")
    if name.startswith("craft"):
        command("lua", """
local player = gapi.get_avatar()
player:set_skill_level(SkillId.new("fabrication"), 4)
harness.give("rock", 8, false)
harness.give("stick", 8, false)
return true
""")
        opening = "&"
    else:
        opening = "i"
    before = state("inventory")
    timings = measured_keys(opening)
    try:
        state()
    except ValueError as error:
        if "not at a supported input boundary" not in str(error):
            raise
    else:
        raise ValueError(f"The {name} menu did not open")
    timings += measured_keys("Escape")
    after = state("inventory")
    require(after["inventory"] == before["inventory"] and after["turn"] == before["turn"],
            "The menu changed inventory or advanced the turn")
    return {"keys": timings, "inventory_types": len(after["inventory"]["items"])}


def lighting_run(stress):
    browser("game", "goto", "field")
    browser("press", "!")
    if stress:
        # Prepare multiple opaque rooms and light sources without depending
        # on an authored building being present in the selected world.
        command("lua", PAVEMENT + """
local wall = TerId.new("t_brick_wall"):int_id()
local fire = FieldTypeId.new("fd_fire"):int_id()
local age = TimeDuration.from_turns(0)
for level = 0, 2 do
    for y = -11, 11 do
        for x = -11, 11 do
            local tile = TripointBubMs.new(origin.x + x, origin.y + y, origin.z + level)
            local solid = math.abs(x) == 11 or math.abs(y) == 11
                or (x == 3 or x == -3) and math.abs(y) > 2
            here:set_ter_at(tile, solid and wall or pavement)
            here:set_furn_at(tile, no_furniture)
        end
    end
    for _, x in ipairs({-7, 7}) do
        local light = TripointBubMs.new(origin.x + x, origin.y + 2, origin.z + level)
        assert(here:add_field_at(light, fire, 1, age), "Could not prepare the light source")
    end
end
local target = TripointBubMs.new(origin.x, origin.y, origin.z + 1)
assert(here:passable(target), "Upper-floor starting tile is blocked")
gapi.place_player_local_at(target)
assert(player:bub_pos().z == target.z, "Did not reach upper floor")
return target.z
""")
    hour = command("lua", """
local now = gapi.current_turn()
harness.set_turn(now + TimeDuration.from_hours((22 - now:hour_of_day()) % 24))
return gapi.current_turn():hour_of_day()
""")
    require(hour == 22, "Could not prepare the lighting fixture at night")
    before = state("world")
    timings = measured_keys("5", "5", "5")
    after = state("world")
    require(after["turn"] > before["turn"], "Lighting scenario did not advance")
    ambient = command("lua", """
local avatar = gapi.get_avatar()
return gapi.get_map():ambient_light_at(avatar:bub_pos())
""")
    return {"keys": timings, "turns": after["turn"] - before["turn"],
            "location": after["location"], "ambient_light": ambient}


def navigation_run(stress):
    # Explicitly time the engine's overmap lookup, separate from UI frames and
    # from route reveal. The long form searches initially unexplored regions.
    code = """
local origin = coords.project_to_omt(gapi.get_avatar():abs_pos())
local params = OmtFindParams.new()
params:add_type("road", OtMatchType.TYPE)
params:set_search_range(MINIMUM, MAXIMUM)
params:set_search_layers(0, 0)
params.max_results = 1
local road = assert(overmapbuffer.find_closest(origin, params), "No road found")
return { origin = {origin.x, origin.y, origin.z}, target = {road.x, road.y, road.z} }
"""
    bounds = (250, 360) if stress else (0, 25)
    targets = command("lua", code.replace("MINIMUM", str(bounds[0])).replace("MAXIMUM", str(bounds[1])))
    return {**targets, **last_engine_frame()}


@contextmanager
def saved_snapshot():
    name = "performance-" + uuid.uuid4().hex
    try:
        yield name
    finally:
        path = ROOT / "out" / "browser" / "snapshots" / name
        if path.exists():
            browser("snapshot", "delete", name)


def save_load_run(stress):
    if stress:
        require(command("lua", EXPLORE.replace("COUNT", "8")) == 8, "Save fixture did not explore eight tiles")
    before = state("inventory")
    with saved_snapshot() as name:
        _, snapshot_ms = elapsed(browser, "snapshot", "create", name)
        save = last_engine_frame()
        _, restore_ms = elapsed(browser, "snapshot", "restore", name, "--discard")
        load = last_engine_frame()
        after = state("inventory")
    for field in ("player_position", "turn", "inventory", "dimension"):
        require(after[field] == before[field], f"Save and reload changed {field}")
    return {
        "save_engine_ms": save["engine_command_ms"], "save_snapshot_harness_ms": snapshot_ms,
        "load_engine_ms": load["engine_command_ms"], "restore_snapshot_harness_ms": restore_ms,
        "saved_turn": before["turn"],
    }


def fresh_sample(name):
    return name.startswith(("startup", "world", "quest-"))


def restore_fixture(fixture):
    # Earlier scenario failures can leave a modal, an abort or a page crash.
    # Reload from the same unchanged snapshot after restarting if necessary.
    try:
        browser("snapshot", "restore", fixture, "--discard")
    except ValueError:
        browser("reset")
        browser("snapshot", "restore", fixture, "--discard")


def requested_workers():
    return int(os.environ.get("CATA_BROWSER_PTHREADS", 0))


def runtime_probe(seed=0):
    # A world seed controls geography independently from the per-turn random
    # stream. The probe resets the latter only when given a nonzero seed.
    runtime = command("lua", f"""
assert(harness.concurrency_probe, "Build the development player with the concurrency probe")
return harness.concurrency_probe({seed})
""")
    expected = requested_workers()
    require(runtime["workers"] == expected and runtime["dispatched"] == bool(expected),
            f"Requested {expected} pool workers, but the engine reported {runtime}")
    return runtime


def observe_gameplay(name):
    observed = state("player", "inventory", "missions", "world")
    scope = {field: observed[field] for field in (
        "player_position", "dimension", "turn", "location", "player", "inventory", "missions", "world",
    )}
    if name.startswith("combat"):
        scope["monsters"] = command("lua", "return harness.state().monsters")
    # Include observations alongside their digest so different runs can be
    # diagnosed. Do not include the profile, world filename or build identity.
    exact = json.dumps(scope, sort_keys=True, separators=(",", ":")).encode()
    return {"observed_state": scope, "observed_state_sha256": hashlib.sha256(exact).hexdigest()}


def measure(name, seed, fixture=None):
    _, kind, _ = SCENARIOS[name]
    stress = kind == "stress"
    if name == "startup":
        return measure_startup()
    if name.startswith("quest-"):
        sample = QUEST["measure"](seed, name.removeprefix("quest-"), True)
        return {**sample, "runtime_probe": runtime_probe()}

    if name.startswith("world"):
        sample = fresh_world(seed, name == "world-dense")
        return {**sample, "runtime_probe": runtime_probe()}
    if fixture:
        restore_fixture(fixture)
        require(state()["game"]["seed"] == seed, "Restored fixture seed does not match")
    else:
        fresh_world(seed)
    runtime = runtime_probe(seed or 1)
    if name in ("walk", "explore-boundary"):
        sample = move_run(stress)
    elif name.startswith("combat"):
        sample = combat_run(stress)
    elif name.startswith(("wait", "sleep")):
        sample = activity_run(name, stress)
    elif name.startswith(("inventory", "craft")):
        sample = interface_run(name, stress)
    elif name.startswith("lighting"):
        sample = lighting_run(stress)
    elif name.startswith("navigation"):
        sample = navigation_run(stress)
    else:
        sample = save_load_run(stress)
    return {"runtime_probe": runtime, **sample, **observe_gameplay(name)}


def timing_columns(row):
    for field, value in row.items():
        if field.endswith("_ms") and isinstance(value, (int, float)):
            yield field, value
    for key in row.get("keys", []):
        yield "input_next_browser_frame_ms", key["next_browser_frame_ms"]
        yield "input_settled_ms", key["settled_ms"]
        if key.get("sdl_present_ms") is not None:
            yield "input_sdl_present_ms", key["sdl_present_ms"]


def summary(samples, failures):
    for scenario in dict.fromkeys((*samples, *failures)):
        metrics = {}
        for metric, raw in samples.get(scenario, {}).items():
            values = sorted(raw)
            count = len(values)
            data = {"samples": count, "median": statistics.median(values), "max": values[-1]}
            # At least one sample in the tail before offering a percentile.
            for p in (95, 99):
                if count >= 100 / (100 - p):
                    data[f"p{p}"] = values[math.ceil(count * p / 100) - 1]
            metrics[metric] = data
        print(json.dumps({"scenario": scenario, "timings_ms": metrics, "failed": failures[scenario]}),
              file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tier", choices=TIERS, default="quick")
    parser.add_argument("--scenario", choices=SCENARIOS, action="append", help="Override the tier's scenario selection")
    parser.add_argument("--count", type=int, help="Repetitions per scenario")
    parser.add_argument("--seed", type=int, default=12345, help="Replay this seed for every repetition")
    parser.add_argument("--label", default="serial", help="Configuration identifier included in every result")
    fixture_option = parser.add_mutually_exclusive_group()
    fixture_option.add_argument("--fresh", action="store_true", help="Generate a fresh world for every gameplay case")
    fixture_option.add_argument("--fixture", help="Reuse a named snapshot prepared with the selected seed")
    parser.add_argument("--failure-screenshots", action="store_true", help="Save the browser screen after a failure")
    parser.add_argument("--list", action="store_true", help="List scenarios and exit without touching the browser")
    args = parser.parse_args()
    count = args.count if args.count is not None else TIERS[args.tier]
    if count < 1 or not 0 <= args.seed < 2**32:
        parser.error("Use a positive count and unsigned 32-bit seed")
    if args.list:
        for name, (category, kind, quick) in SCENARIOS.items():
            print(f"{name}\t{category}\t{kind}" + ("\tquick" if quick else ""))
        return 0
    os.environ.setdefault("CATA_BROWSER_BENCHMARK", "1")
    try:
        if requested_workers() not in (0, 1, 2, 4):
            raise ValueError
    except ValueError:
        parser.error("CATA_BROWSER_PTHREADS must be 0, 1, 2 or 4")
    if args.fixture:
        try:
            info = command("snapshot", "info", args.fixture)
            require(info["game"]["seed"] == args.seed, "The fixture was saved with a different seed")
        except (ValueError, KeyError, OSError, subprocess.SubprocessError) as error:
            parser.error(str(error))
    names = args.scenario or [name for name, (_, _, quick) in SCENARIOS.items() if quick or args.tier != "quick"]
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    samples = defaultdict(lambda: defaultdict(list))
    failures = defaultdict(int)
    print(json.dumps({"event": "configuration", "tier": args.tier, "count": count,
                      "label": args.label, "revision": revision, "seed": args.seed,
                      "benchmark_session": os.environ.get("CATA_BROWSER_BENCHMARK", ""),
                      "requested_workers": requested_workers(), "fixture": args.fixture,
                      "scenarios": names}), flush=True)
    try:
        if args.fixture and not fresh_sample(names[0]):
            browser("start")
        with saved_snapshot() as snapshot:
            fixture = args.fixture
            for repetition in range(count):
                for name in names:
                    category, kind, _ = SCENARIOS[name]
                    row = {"scenario": name, "category": category, "kind": kind,
                           "repetition": repetition + 1, "seed": args.seed, "label": args.label}
                    try:
                        if not args.fresh and not fresh_sample(name) and fixture is None:
                            fresh_world(args.seed)
                            browser("snapshot", "create", snapshot)
                            fixture = snapshot
                        row.update(measure(name, args.seed, fixture))
                        require("skipped" not in row, f"Quest fixture skipped: {row.get('skipped')}")
                    except (ValueError, KeyError, OSError, subprocess.SubprocessError) as error:
                        failures[name] += 1
                        row["error"] = str(error)
                        if args.failure_screenshots:
                            try:
                                row["screenshot"] = browser("screenshot", "--viewport").strip()
                            except (ValueError, OSError, subprocess.SubprocessError):
                                pass
                    else:
                        for metric, value in timing_columns(row):
                            samples[name][metric].append(value)
                    print(json.dumps(row), flush=True)
    finally:
        try:
            browser("stop")
        except (ValueError, subprocess.SubprocessError) as error:
            print(f"Could not stop browser session: {error}", file=sys.stderr)
    summary(samples, failures)
    return int(any(failures.values()))


if __name__ == "__main__":
    sys.exit(main())
