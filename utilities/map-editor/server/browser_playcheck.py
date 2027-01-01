"""Replay a gameplay recipe in a disposable browser with the prepared data package."""

import json
import os
import re
import subprocess
import time
from uuid import uuid4


KEYS = {"UP": "ArrowUp", "RIGHT": "ArrowRight", "DOWN": "ArrowDown", "LEFT": "ArrowLeft",
        "ESC": "Escape", "RETURN": "Enter", "ENTER": "Enter", "SPACE": "Space", "TAB": "Tab"}


def _xyz(point):
    if len(point) != 3 or any(type(n) is not int or abs(n) > 1_000_000 for n in point):
        raise ValueError("Expected an absolute position.")
    return ",".join(map(str, point))


def _setup(recipe):
    lines = ["local _, harness, _, scenario = ...", "local p = gapi.get_avatar()"]
    for segment in recipe["site"]["segments"]:
        pos = _xyz(segment["position"])
        terrain = json.dumps(segment["terrain"])
        lines.append(f"assert(overmapbuffer.ter(TripointAbsOmt.new({pos})):str_id():str() == {terrain}, "
                     f"'Site terrain mismatch at {pos}')")
    x, y, z = recipe["start"]
    _xyz([x, y, z])
    lines.extend([f"local origin = {{position={{x={x//24},y={y//24},z={z}}},terrain_id='start'}}",
                  f"scenario.inspect(origin, {{start={{{x%24},{y%24}}}}}, 'start')"])
    for item, count in recipe.get("supplies", {}).items():
        if not re.fullmatch(r"[A-Za-z0-9_.-]+", item) or type(count) is not int or not 1 <= count <= 100:
            raise ValueError("Invalid scenario supplies.")
        lines.append(f'harness.give("{item}", {count}, false)')
    if recipe.get("protect"):
        lines.extend(['p:set_mutation(MutationBranchId.new("DEBUG_CLOAK"))',
                      'p:set_mutation(MutationBranchId.new("DEBUG_NODMG"))'])
    lines.append("return {position={p:abs_pos().x,p:abs_pos().y,p:abs_pos().z}}")
    return "\n".join(lines)


def observe(step, state):
    player = state["player_position"]
    position = [player[axis] for axis in "xyz"]
    if step.get("position", position) != position:
        raise ValueError(f"Player position was {position}, expected {step['position']}")
    inventory = {i["id"]: i["count"] for i in state["inventory"]["items"]}
    for item, expected in step.get("inventory", {}).items():
        if inventory.get(item, 0) != expected:
            raise ValueError(f"Inventory count differs for {item}")
    for expected in step.get("tiles", []):
        point = dict(zip("xyz", expected["position"], strict=True))
        tile = next((t for t in state["map"] if t["position"] == point), None)
        if not tile or any(tile.get(key, "") != value for key, value in expected.items() if key != "position"):
            raise ValueError(f"Expected {expected}, observed {tile}")
    return {"name": step["checkpoint"], "position": position, "turn": state["turn"],
            "inventory": {item: inventory.get(item, 0) for item in step.get("inventory", {})},
            "tiles": state.get("map", [])}


class Browser:
    def __init__(self, root, stage):
        self.root = root
        self.stage = stage
        self.started = False
        self.env = {**os.environ, "CATA_BROWSER_DRAFT": str(stage.relative_to(root))}
        self.snapshots = {}
        self.reuse = False

    def __enter__(self):
        return self

    def __exit__(self, *args):
        if self.started:
            try:
                self.command("stop")
            finally:
                for name in self.snapshots.values():
                    self.command("snapshot", "delete", name)

    def command(self, *args):
        result = subprocess.run(["./browser", *args], cwd=self.root, env=self.env, timeout=190,
                                text=True, capture_output=True)
        if result.returncode:
            raise ValueError((result.stderr or result.stdout)[-1200:])
        return result.stdout

    def setup(self, recipe):
        if not self.started:
            self.started = True
            self.command("start")
            if not json.loads(self.command("status", "--json")).get("candidate"):
                raise ValueError("Browser did not load the isolated candidate.")
        setup = _setup(recipe)
        settings = recipe.get("settings", {})
        identity = (setup, recipe["seed"], tuple(sorted(settings.items())))
        if identity in self.snapshots:
            self.command("snapshot", "restore", self.snapshots[identity], "--discard")
            return
        path = self.stage / "setup.lua"
        path.write_text(setup)
        args = ["scenario", "--file", str(path), "--seed", str(recipe["seed"])]
        for name, value in settings.items():
            args.extend([{"CITY_SIZE": "--city-size", "CITY_SPACING": "--city-spacing"}[name], str(value)])
        initial = json.loads(self.command(*args))
        if (initial["seed"] != recipe["seed"] or initial["state"]["position"] != recipe["start"]
                or any(initial["settings"].get(k) != v for k, v in settings.items())):
            raise ValueError("Scenario setup differs from requested start or settings.")
        self.command("press", "!")
        if self.reuse:
            name = f"candidate-{uuid4().hex}"
            self.command("snapshot", "create", name)
            self.snapshots[identity] = name

    def run(self, recipe):
        self.setup(recipe)
        evidence = {"runtime": "browser", "status": "pass", "seed": recipe["seed"],
                    "start": recipe["start"], "origin": recipe["site"]["origin"], "checkpoints": []}
        keys = []
        deadline = time.monotonic() + 300
        if not 1 <= len(recipe["steps"]) <= 4096 or "checkpoint" not in recipe["steps"][-1]:
            raise ValueError("Expected 1–4096 steps ending in a checkpoint.")
        try:
            for i, step in enumerate(recipe["steps"]):
                if time.monotonic() >= deadline:
                    raise ValueError("Browser scenario exceeded five minutes.")
                if "key" in step:
                    key = step["key"]
                    keys.append(KEYS.get(key, key))
                    if len(keys) >= 24:
                        self.command("sequence", *keys, "--delay", "80")
                        keys.clear()
                    continue
                if keys:
                    self.command("sequence", *keys, "--delay", "80")
                    keys.clear()
                categories = "inventory,map" if step.get("tiles") else "inventory"
                args = ["game", "state", "--include", categories]
                for tile in step.get("tiles", []):
                    args.extend(["--at", _xyz(tile["position"])])
                observed = observe(step, json.loads(self.command(*args)))
                if "driving" in step or "min_monsters" in step:
                    live = json.loads(self.command("lua",
                        "local s=harness.state() return {driving=s.driving, monsters=#s.monsters}"))
                    observed.update(live)
                    if live["monsters"] < step.get("min_monsters", 0):
                        raise ValueError("Too few active monsters")
                    if "driving" in step and step["driving"] != live["driving"]:
                        raise ValueError("Player vehicle control differs from expectation")
                evidence["checkpoints"].append(observed)
                evidence["steps_consumed"] = i + 1
        except (ValueError, subprocess.TimeoutExpired) as error:
            evidence.update(status="fail", error=str(error), failed_step=i)
        evidence["screenshot"] = self.command("screenshot", f"location-{uuid4().hex}.png").strip()
        return evidence
