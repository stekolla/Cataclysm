"""Run opt-in batches of location checks against isolated production candidates."""

import hashlib
import json
from pathlib import Path
import subprocess
import time

from . import production
from .generation_content import fingerprint
from .design import OMT_SIZE, rotate, rotate_cell
from .play_routes import plan_route
from .repository import _stage

FEATURES = {"lock", "gate", "stairs", "quest", "vehicle", "terminal", "interaction", "encounters", "ui"}


def required_checks(definitions, brief_features=()):
    required = set(brief_features)
    if required - FEATURES:
        raise ValueError(f"Unknown gameplay checks: {sorted(required - FEATURES)}")

    def assets(value):
        if isinstance(value, str):
            if value.startswith(("t_card_", "t_reader_", "t_door_metal_locked")):
                required.add("lock")
            if value.startswith(("t_gates_", "t_gate_control", "t_win_ch", "t_mechanical_win")):
                required.add("gate")
            if value.startswith(("t_stairs_", "t_ladder_", "t_manhole", "t_slope_")):
                required.add("stairs")
            if value.startswith("t_console"):
                required.add("terminal")
        elif isinstance(value, list):
            for child in value:
                assets(child)
        elif isinstance(value, dict):
            for child in value.values():
                assets(child)

    for definition in definitions:
        if definition.get("site_anchors"):
            required.add("quest")
        if any(a.get("mode") in {"shared", "vehicular"} for a in definition.get("access_openings", [])):
            required.add("vehicle")
        obj = definition.get("object", {})
        for key in ("terrain", "furniture", "place_terrain", "place_furniture", "mapping", "fill_ter"):
            assets(obj.get(key))
        if obj.get("place_computers") or obj.get("computers"):
            required.add("terminal")
        if obj.get("place_monster") or obj.get("place_monsters"):
            required.add("encounters")
    return sorted(required)


def validate_evidence(required, evidence, fingerprint, *, final=False):
    if not required and not evidence:
        return
    if evidence and evidence.get("complete") is not True:
        raise ValueError("Gameplay run has not completed.")
    if not evidence or evidence.get("fingerprint") != fingerprint:
        raise ValueError("Missing or stale gameplay evidence. Run playcheck for this production diff.")
    covered = set()
    for result in evidence.get("runs", []):
        if (result.get("status") != "pass" or not result.get("checkpoints")
                or not result.get("steps_consumed")
                or any(not isinstance(c, dict) or not c.get("name") or not c.get("position")
                       for c in result["checkpoints"])
                or result.get("runtime") not in {"linux-headless", "browser"}):
            raise ValueError("Incomplete or failed gameplay scenario.")
        for feature in result["features"]:
            if result["runtime"] == "browser" or (not final and feature not in {"ui", "terminal", "interaction"}):
                covered.add(feature)
    missing = set(required) - covered
    if missing:
        if final:
            raise ValueError("Run playcheck --final for missing browser checks: " + ", ".join(sorted(missing)))
        raise ValueError("Missing gameplay checks: " + ", ".join(sorted(missing)))


def add_command(command):
    parser = command("playcheck", "validate a resumable batch of prepared production candidates")
    parser.add_argument("--batch", required=True, type=Path, help="JSON list of prepared files and scenarios")
    parser.add_argument("--output", required=True, type=Path, help="directory for reports and validated artifacts")
    parser.add_argument("--final", action="store_true", help="also verify native scenarios in the browser")
    parser.add_argument("--retry", action="store_true", help="rerun successful checks too")


def _native(root, stage, recipe):
    path = stage / "scenario.json"
    path.write_text(json.dumps(recipe))
    process = subprocess.run(["./game-playtest", path, "--no-build", "--draft-root", stage],
                             cwd=root, text=True, capture_output=True, timeout=180)
    if not process.stdout:
        raise ValueError(process.stderr[-1000:] or "Native runner produced no report.")
    report = json.loads(process.stdout)
    if process.returncode and report.get("status") == "pass":
        raise ValueError("Native runner exited unsuccessfully.")
    return report


def _write(path, value):
    temporary = _stage(path, (json.dumps(value, indent=2, allow_nan=False) + "\n").encode())
    try:
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def _scenario(root, stage, case, prepared):
    if "route" not in case:
        return case["scenario"]
    route = case["route"]
    found = subprocess.run(["./game-inspect", "--no-build", "--draft-root", stage.relative_to(root),
                            "find", prepared["id"], "--seed", str(route["seed"]), "--inspect", "--full",
                            "--max-overmaps", str(route.get("max_overmaps", 4))],
                           text=True, cwd=root, capture_output=True, timeout=180)
    if found.returncode:
        raise ValueError(found.stderr[-1000:])
    sample = json.loads(found.stdout).get("map")
    if not sample:
        raise ValueError("No natural match in search range.")
    return plan_route(sample, route)


def _orientation(site, prepared):
    ox, oy, oz = site["origin"]
    observed = {tuple(t["position"]): t["terrain"] for t in site["segments"]}
    directions = production.DIRECTIONS
    for turns in range(4):
        expected = {}
        for tile in prepared["segments"]:
            x, y, z = tile["point"]
            dx, dy = rotate((x, y), turns)
            terrain = tile["overmap"]
            base, _, direction = terrain.rpartition("_")
            if direction in directions:
                terrain = base + "_" + directions[(directions.index(direction) + turns) % 4]
            expected[ox + dx, oy + dy, oz + z] = terrain
        if expected == observed:
            return turns
    raise ValueError("Scenario segments do not match the prepared location at any rotation.")


def _check_case(case, prepared):
    recipe = case["scenario"]
    site = recipe["site"]
    if site["location"] != prepared["id"] or not site["segments"]:
        raise ValueError("Scenario needs matching production identity and expected terrain segments.")
    turns = _orientation(site, prepared)
    features = set(case["features"])
    if not features or features - FEATURES:
        raise ValueError("Specify the gameplay features exercised by this case.")
    steps = recipe["steps"]
    if not any("key" in step for step in steps) or not any(
        step.get("checkpoint") and step.keys() & {"position", "tiles", "inventory"} for step in steps
    ):
        raise ValueError("A gameplay check requires actions and an observable checkpoint.")
    checkpoints = [step for step in steps if "checkpoint" in step]
    if "lock" in features or "gate" in features:
        states = {}
        for check in checkpoints:
            for tile in check.get("tiles", []):
                states.setdefault(tuple(tile["position"]), set()).add((tile.get("door"), tile.get("terrain")))
        if not any(len(values) >= 2 for values in states.values()):
            raise ValueError("Access checks need before and after door observations.")
    if "stairs" in features and len({step["position"][2] for step in checkpoints if "position" in step}) < 2:
        raise ValueError("Vertical traversal must check both levels.")
    if "encounters" in features and not any(step.get("min_monsters", 0) > 0 for step in checkpoints):
        raise ValueError("Encounter checks must verify active monsters.")
    if "vehicle" in features and len({tuple(step["position"]) for step in checkpoints
                                       if step.get("driving") and "position" in step}) < 2:
        raise ValueError("Verify driving at two distinct positions, including the vehicle approach.")
    if "quest" in features:
        ox, oy, oz = site["origin"]
        for goal in prepared["request"]["config"].get("objectives", []):
            x, y, z = goal["at"]
            x, y = rotate_cell((x, y), turns, OMT_SIZE, OMT_SIZE)
            pos = [ox * OMT_SIZE + x, oy * OMT_SIZE + y, oz + z]
            if not any("position" in step and step["position"][2] == pos[2]
                       and max(abs(a - b) for a, b in zip(step["position"], pos, strict=True)) <= 1
                       and any(t["position"] == pos and goal["fixture"] in (t.get("terrain"), t.get("furniture"))
                               for t in step.get("tiles", []))
                       and (not goal.get("item") or step.get("inventory", {}).get(goal["item"], 0)
                            > recipe.get("supplies", {}).get(goal["item"], 0)) for step in checkpoints):
                raise ValueError(f"Visit objective {goal['id']} and check the fixture and any retrieved item.")
    if case.get("backend", "auto") not in {"auto", "browser"}:
        raise ValueError("Choose auto or browser.")
    return features


def _site(root, output, prepared, cases, final, retry, natural=False):
    from .browser_playcheck import Browser

    digest = prepared["fingerprint"]
    receipt = output / "validated.json"
    evidence = output / "evidence.json"
    source = fingerprint(root)
    previous = json.loads(evidence.read_bytes()) if evidence.exists() and not retry else {}
    if previous.get("source") != source or previous.get("fingerprint") != digest:
        previous = {}
    if previous and receipt.exists():
        production._current(root, prepared)
        validated = json.loads(receipt.read_bytes())
        validation = validated.get("validation", {})
        if validation.get("fingerprint") != digest or validation.get("source") != source:
            raise ValueError("Changed validation receipt. Retry with --retry.")
    if (not previous or not receipt.exists() or "required_checks" not in validation
            or (natural and not validation["natural"])):
        validated = production.validate(root, prepared, find_naturally=natural)
        _write(receipt, validated)

    required = validated["validation"]["required_checks"]
    cases_key = hashlib.sha256(json.dumps([cases, final], sort_keys=True).encode()).hexdigest()
    report = {"source": source, "fingerprint": digest, "scenario_hash": cases_key, "complete": False, "runs": []}
    completed = {r["index"]: r for r in previous.get("runs", [])
                 if r.get("status") == "pass"}
    if previous.get("complete") and previous.get("scenario_hash") == cases_key:
        validate_evidence(required, previous, digest, final=final)
        return {"checks": required, "runs": len(completed), "reused": len(completed)}
    reused = 0
    _write(evidence, report)
    if cases:
        with production.staged(root, prepared) as stage, Browser(root, stage) as browser:
            for index, case in enumerate(cases):
                recipe = _scenario(root, stage, case, prepared)
                features = _check_case({**case, "scenario": recipe}, prepared)
                browser_only = bool(features & {"ui", "terminal", "interaction"}) or case.get("backend") == "browser"
                browser.reuse = any(
                    "scenario" in other and all(other["scenario"].get(k) == recipe.get(k)
                    for k in ("site", "start", "seed", "protect", "settings", "supplies"))
                    for other in cases[index + 1:]
                )
                for backend in (["browser"] if browser_only else ["native", "browser"] if final else ["native"]):
                    key = f"{index}-{backend}"
                    prior = completed.get(key, {})
                    if prior.get("scenario") == recipe and prior["features"] == sorted(features):
                        row = prior
                        reused += 1
                    else:
                        start = time.monotonic()
                        try:
                            row = (browser.run(recipe) if backend == "browser" else _native(root, stage, recipe))
                        except (ValueError, OSError, subprocess.TimeoutExpired) as error:
                            row = {"status": "fail", "error": str(error)}
                        row.update(index=key, scenario=recipe, features=sorted(features), seconds=round(time.monotonic() - start, 2))
                    report["runs"].append(row)
                    _write(evidence, report)
    if failed := [r for r in report["runs"] if r["status"] != "pass"]:
        raise ValueError(failed[0].get("error", "Scenario failed"))
    report["complete"] = True
    validate_evidence(required, report, digest, final=final)
    if source != fingerprint(root):
        raise ValueError("Game data changed during validation. Refresh the production diff.")
    _write(evidence, report)
    return {"checks": required, "runs": len(report["runs"]), "reused": reused}


def run(args):
    root = args.root.resolve()
    if args.output.resolve().is_relative_to(root / "data"):
        raise ValueError("Store validation reports outside game data.")
    jobs = json.loads(args.batch.read_bytes())
    if not isinstance(jobs, list) or not jobs:
        raise ValueError("Supply a nonempty list of production jobs.")
    seen = set()
    summary = []
    for job in jobs:
        start = time.monotonic()
        result = {}
        try:
            if not isinstance(job, dict) or not isinstance(job.get("prepared"), str):
                raise ValueError("Each validation job needs a prepared file.")
            result["prepared"] = job["prepared"]
            prepared = json.loads((args.batch.parent / job["prepared"]).read_bytes())
            ident = production._id(prepared["id"])
            if ident in seen:
                raise ValueError("Use a single job per location.")
            seen.add(ident)
            output = args.output / ident
            output.mkdir(parents=True, exist_ok=True)
            result.update(_site(root, output, prepared, job.get("cases", []), args.final, args.retry,
                                job.get("find_naturally", False)))
            result["status"] = "pass"
        except (OSError, KeyError, TypeError, IndexError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
            result.update(status="blocked", error=str(error))
        result["seconds"] = round(time.monotonic() - start, 2)
        summary.append(result)
        args.output.mkdir(parents=True, exist_ok=True)
        _write(args.output / "summary.json", summary)
    if any(row["status"] != "pass" for row in summary):
        raise ValueError(f"Batch incomplete. See {args.output / 'summary.json'}")
    return summary
