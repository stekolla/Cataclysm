"""Measure gameplay transitions in an isolated Chromium benchmark profile."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import statistics
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
WORLD = runpy.run_path(str(ROOT / "scripts/benchmark-world-creation.py"))
MARKER = "cataclysm_benchmark_transition"
DURABLE = ("game", "turn", "dimension", "player_position", "inventory", "map")
MODAL = "not at a supported input boundary"


def browser(*args):
    result = subprocess.run(
        [str(ROOT / "browser"), *args], cwd=ROOT, capture_output=True, text=True, timeout=120
    )
    if result.returncode:
        raise ValueError(f"{' '.join(args[:2])}: {result.stderr.strip() or result.stdout.strip()}")
    return result.stdout


def command(*args):
    return json.loads(browser(*args))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def emit(**row):
    print(json.dumps(row, sort_keys=True), flush=True)


def elapsed_ms(start):
    return (time.perf_counter() - start) * 1000


def keys(*sequence):
    return command("sequence", *sequence, "--timing")["timings"]


def at_boundary(runtime):
    deadline = time.monotonic() + 45
    while time.monotonic() < deadline:
        try:
            observed = command("game", "state")
        except ValueError as error:
            if MODAL not in str(error):
                raise
            continue
        if observed["runtime"] == runtime:
            return observed
        time.sleep(0.1)
    raise ValueError(f"Did not reach {runtime}")


def capture(position):
    coordinates = ",".join(str(position[axis]) for axis in "xyz")
    observed = command(
        "game", "state", "--include", "player,inventory,npc,missions,map,economy,world",
        "--at", coordinates, "--var", MARKER,
    )
    if observed["runtime"] != "gameplay":
        raise ValueError(f"Expected gameplay, got {observed['runtime']}")
    keep = (*DURABLE, "player", "npc", "missions", "economy", "world", "location")
    state = {field: observed[field] for field in keep}
    state["npc"].sort(key=lambda entry: json.dumps(entry, sort_keys=True))
    state["missions"].sort(key=lambda entry: entry["instance_id"])
    state["player"]["effects"].sort(key=lambda entry: (entry["id"], entry["bodypart"]))
    return state


def digest(state):
    return hashlib.sha256(
        json.dumps(state, sort_keys=True, separators=(",", ":")).encode()
    ).hexdigest()


def portable_state(state):
    return {
        **state,
        "game": {key: value for key, value in state["game"].items() if key != "world"},
    }


def continue_sort_key(identity):
    return identity["character"], identity["world"]


def mark(value):
    command("lua", f'gapi.get_avatar():set_value("{MARKER}", {json.dumps(value)}); return true')


def verify_marker(state, value):
    require(state["player"]["variables"].get(MARKER) == value, f"Missing saved marker {value}")


class Replay:
    def __init__(self, args, repetition):
        self.args = args
        self.context = {"repetition": repetition, "label": args.label}
        self.timings = {}
        self.worlds = {}
        self.failures = 0
        self.selected = None

    def record(self, phase, **data):
        if "harness_ms" in data:
            self.timings[phase] = data["harness_ms"]
        emit(**self.context, phase=phase, **data)

    def assert_state(self, phase, expected, actual, fields=None):
        fields = fields or tuple(expected)
        expected_scope = {field: expected[field] for field in fields}
        actual_scope = {field: actual[field] for field in fields}
        differences = {
            field: {"expected": expected[field], "actual": actual[field]}
            for field in fields if expected[field] != actual[field]
        }
        self.failures += bool(differences)
        self.record(
            phase, passed=not differences, differences=differences,
            expected_sha256=digest(expected_scope), observed_sha256=digest(actual_scope),
            comparable_state=portable_state(actual),
        )

    def save_quit(self, phase):
        confirmation = command("lua", 'return gapi.get_option_bool("FORCE_CAPITAL_YN")')
        start = time.perf_counter()
        timings = keys("S", "Y" if confirmation else "y")
        at_boundary("title")
        self.record(phase, harness_ms=elapsed_ms(start), keys=timings)

    def reload(self, phase):
        start = time.perf_counter()
        browser("reload")
        at_boundary("title")
        self.record(phase, harness_ms=elapsed_ms(start))

    def load(self, channel, phase):
        requested = self.worlds[channel]["game"]
        selected = self.worlds[self.selected]["game"]
        # Continue selects the last saved character and sorts by name, then internal world name.
        direction = []
        if channel != self.selected:
            direction += [
                "Up" if continue_sort_key(requested) < continue_sort_key(selected) else "Down"
            ]
        start = time.perf_counter()
        timings = keys("c", "Enter", *direction, "Enter")
        observed = at_boundary("gameplay")
        self.record(phase, harness_ms=elapsed_ms(start), keys=timings, world=observed["game"])
        require(observed["game"] == requested, f"Selected the wrong save during {phase}")
        self.selected = channel

    def overmap(self, phase, before):
        timings = keys("m")
        try:
            command("game", "state")
        except ValueError as error:
            if MODAL not in str(error):
                raise
        else:
            raise ValueError("The overmap key did not enter a modal")
        close = keys("Escape")
        at_boundary("gameplay")
        after = capture(before["player_position"])
        self.record(phase, keys=timings + close)
        self.assert_state(f"{phase}_unchanged", before, after)

    def prepare(self, channel, seed, fixture):
        previous = set(browser("logs", "--tail", "70").splitlines()) if not fixture else set()
        start = time.perf_counter()
        if fixture:
            command("snapshot", "restore", fixture, "--discard")
            self.record(f"fixture_{channel}", harness_ms=elapsed_ms(start), fixture=fixture)
        else:
            command("game", "new", "--seed", str(seed))
            wall = elapsed_ms(start)
            logs = browser("logs", "--tail", "70").splitlines()
            new_log = "\n".join(line for line in logs if line not in previous)
            profile = WORLD["read_sample"](seed, new_log)
            self.record(f"create_{channel}", harness_ms=wall, **profile)
        mark(channel)
        position = at_boundary("gameplay")["player_position"]
        before = capture(position)
        require(before["game"]["seed"] == seed, f"Unexpected seed for world {channel}")
        self.worlds[channel] = before
        self.save_quit(f"save_and_teardown_{channel}")
        self.selected = channel
        self.reload(f"reload_control_{channel}")
        self.load(channel, f"cold_continue_{channel}")
        cold = capture(position)
        verify_marker(cold, channel)
        self.assert_state(f"persisted_{channel}", before, cold, DURABLE)
        self.overmap(f"cold_first_overmap_{channel}", cold)
        self.save_quit(f"control_exit_{channel}")
        return cold

    def autosave(self):
        options = command("lua", """
return {
    enabled = gapi.get_option_bool("AUTOSAVE"),
    turns = gapi.get_option_int("AUTOSAVE_TURNS"),
    minutes = gapi.get_option_int("AUTOSAVE_MINUTES")
}
""")
        require(options["enabled"] and options["turns"] > 0, "Autosave is disabled")
        wait = options["minutes"] * 60
        deadline = time.monotonic() + wait + 1
        while (remaining := deadline - time.monotonic()) > 0:
            print(f"Autosave interval: {int(remaining)} seconds remaining", file=sys.stderr, flush=True)
            time.sleep(min(remaining, 60))
        mark("autosave")
        # Place the clock just before its next autosave boundary. Ordinary turns
        # trigger the real save, and reload then checks the committed marker.
        turn = at_boundary("gameplay")["turn"]
        target = (turn // options["turns"] + 1) * options["turns"]
        shift = target - turn - 1
        if shift:
            command("lua", f"""
harness.set_turn(gapi.current_turn() + TimeDuration.from_turns({shift}))
return true
""")
        browser("press", "!")
        start = time.perf_counter()
        timings = keys(".")
        after = at_boundary("gameplay")
        self.record(
            "autosave_trigger_turn", harness_ms=elapsed_ms(start), keys=timings, options=options,
            expected_boundary=target, observed_turn=after["turn"],
        )
        require(after["turn"] >= target, "The autosave trigger did not cross the configured turn boundary")
        self.reload("reload_after_autosave")
        self.load("a", "continue_after_autosave")
        restored = capture(after["player_position"])
        verify_marker(restored, "autosave")
        require(target <= restored["turn"] <= after["turn"], "Autosave restored an unexpected turn")
        self.record("autosave_persisted", passed=True, turn=restored["turn"], sha256=digest(restored))

    def run(self):
        start = time.perf_counter()
        browser("reset")
        at_boundary("title")
        self.record("reset", harness_ms=elapsed_ms(start), browser=command("status", "--json"))
        controls = {
            "a": self.prepare("a", self.args.seed_a, self.args.fixture_a),
            "b": self.prepare("b", self.args.seed_b, self.args.fixture_b),
        }
        for visit, channel in enumerate(("a", "b", "a"), 1):
            step = f"{visit}_{channel}"
            self.load(channel, f"warm_continue_{step}")
            observed = capture(controls[channel]["player_position"])
            verify_marker(observed, channel)
            self.assert_state(f"warm_state_{step}", controls[channel], observed)
            self.overmap(f"warm_first_overmap_{step}", observed)
            if visit == 3 and self.args.autosave:
                self.autosave()
            self.save_quit(f"warm_exit_{step}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--count", type=int, default=1)
    parser.add_argument("--seed-a", type=int, default=12345)
    parser.add_argument("--seed-b", type=int, default=12346)
    parser.add_argument("--fixture-a", help="Restore this named checkpoint for A instead of generating it")
    parser.add_argument("--fixture-b", help="Restore this named checkpoint for B instead of generating it")
    parser.add_argument("--label", default="serial")
    parser.add_argument("--autosave", action="store_true", help="Wait through the production autosave interval")
    args = parser.parse_args()
    if args.count < 1 or not all(0 <= seed < 2**32 for seed in (args.seed_a, args.seed_b)):
        parser.error("Use a positive count and unsigned 32-bit seeds")
    if args.seed_a == args.seed_b and not (args.fixture_a and args.fixture_b):
        parser.error("Use different seeds for newly generated worlds")
    if os.environ.get("CATA_BROWSER_DRAFT"):
        parser.error("The benchmark cannot run in a candidate browser session")
    os.environ["CATA_BROWSER_BENCHMARK"] = "1"

    timings = {}
    failures = 0
    emit(phase="configuration", **vars(args), workers=os.environ.get("CATA_BROWSER_PTHREADS", "0"))
    try:
        require(command("status", "--json")["session"] == "stopped",
                "The benchmark profile is already in use")
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        emit(phase="startup_error", error=str(error))
        return 1
    try:
        for repetition in range(1, args.count + 1):
            replay = Replay(args, repetition)
            try:
                replay.run()
            except (ValueError, KeyError, OSError, subprocess.SubprocessError) as error:
                replay.record("error", error=str(error))
                failures += 1
            failures += replay.failures
            for phase, value in replay.timings.items():
                timings.setdefault(phase, []).append(value)
    finally:
        try:
            browser("stop")
        except (ValueError, OSError, subprocess.SubprocessError) as error:
            emit(phase="cleanup_error", error=str(error))
            failures += 1

    emit(phase="summary", failures=failures, harness_ms={
        phase: {"count": len(values), "median": statistics.median(values), "max": max(values)}
        for phase, values in timings.items()
    })
    return int(bool(failures))


if __name__ == "__main__":
    sys.exit(main())
