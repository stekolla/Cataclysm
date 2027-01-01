import json

import pytest

from server import playcheck
from server.browser_playcheck import observe
from server.play_routes import plan_route


def test_select_checks_and_require_current_observations():
    definitions = [
        {"type": "overmap_special", "site_anchors": [{"id": "station"}]},
        {"type": "mapgen", "object": {"terrain": {"a": "t_stairs_up", "b": "t_card_science"},
                                     "place_monsters": [{"monster": "workers"}]}},
    ]
    checks = playcheck.required_checks(definitions, ["ui"])
    assert checks == ["encounters", "lock", "quest", "stairs", "ui"]
    evidence = {"fingerprint": "current", "complete": True, "runs": [
        {"runtime": "linux-headless", "features": checks, "status": "pass", "steps_consumed": 2, "checkpoints": [{"name": "arrived", "position": [0,0,0]}]}
    ]}
    with pytest.raises(ValueError, match="stale"):
        playcheck.validate_evidence(checks, evidence, "old")
    with pytest.raises(ValueError, match="ui"):
        playcheck.validate_evidence(checks, evidence, "current")
    evidence["runs"][0]["runtime"] = "browser"
    playcheck.validate_evidence(checks, evidence, "current")
    with pytest.raises(ValueError, match="completed"):
        playcheck.validate_evidence(checks, {**evidence, "complete": False}, "current")


def test_route_checks_a_locked_door_and_returns_downstairs():
    tiles = [{"position": [x, 0, 0], "terrain": "t_floor", "passable": True} for x in range(4)]
    tiles[1].update(terrain="t_door_metal_locked", door="locked", passable=False)
    tiles[3].update(vertical=["up"])
    tiles.extend([
        {"position": [0, 1, 0], "terrain": "t_card_science", "passable": False},
        {"position": [3, 0, 1], "terrain": "t_stairs_down", "passable": True, "vertical": ["down"]},
        {"position": [4, 0, 1], "terrain": "t_floor", "furniture": "f_table", "passable": False},
    ])
    sample = {"generation": {"mode": "natural", "seed": 9, "origin": [0, 0, 0], "location": "test",
                             "settings": {"CITY_SIZE": 8, "CITY_SPACING": 4}},
              "floors": [{"tiles": tiles}], "segments": [{"position": [0, 0, 0], "terrain": "test_north"}],
              "site_anchors": [{"id": "desk", "position": [4, 0, 1]}]}
    route = {"start": [0, 0, 0], "via": [{"anchor": "desk"}]}
    with pytest.raises(ValueError, match="No traversable"):
        plan_route(sample, route)
    route["via"].insert(0, {"at": [0, 1, 0], "unlock": [1, 0, 0]})
    recipe = plan_route(sample, route)
    assert recipe["supplies"] == {"id_science": 1}
    assert [s["key"] for s in recipe["steps"] if "key" in s] == [
        "e", "DOWN", "Y", "RIGHT", "RIGHT", "RIGHT", "RIGHT", "<", ">", "LEFT", "LEFT", "LEFT"]
    assert recipe["steps"][-1]["position"] == recipe["start"]
    prepared = {"id": "test", "segments": [{"point": [0, 0, 0], "overmap": "test_north"}],
                "request": {"config": {"objectives": [{"id": "desk", "at": [4, 0, 1], "fixture": "f_table"}]}}}
    case = {"scenario": recipe, "features": ["quest", "lock", "stairs"]}
    assert playcheck._check_case(case, prepared) == set(case["features"])
    recipe["site"]["origin"][0] = 1
    with pytest.raises(ValueError, match="rotation"):
        playcheck._check_case(case, prepared)


def test_browser_checkpoint_uses_observed_state():
    position = {"x": 17, "y": 3, "z": -1}
    step = {"checkpoint": "open", "position": [17, 3, -1], "inventory": {"card": 0},
            "tiles": [{"position": [17, 3, -1], "door": "closed"}]}
    state = {"player_position": position, "turn": 90, "inventory": {"items": []},
             "map": [{"position": position, "door": "locked"}]}
    with pytest.raises(ValueError, match="locked"):
        observe(step, state)
    state["map"][0]["door"] = "closed"
    assert observe(step, state)["inventory"] == {"card": 0}


def test_batch_continues_after_invalid_job(tmp_path, monkeypatch):
    from types import SimpleNamespace

    args = SimpleNamespace(root=tmp_path, output=tmp_path / "reports", batch=tmp_path / "jobs.json",
                           final=False, retry=False)
    args.batch.write_text(json.dumps([{"prepared": "missing.json"}, {"prepared": "prepared.json"}]))
    (tmp_path / "prepared.json").write_text('{"id":"second"}')
    monkeypatch.setattr(playcheck, "_site", lambda *args: {"checks": []})
    with pytest.raises(ValueError, match="incomplete"):
        playcheck.run(args)
    summary = json.loads((args.output / "summary.json").read_bytes())
    assert [row["status"] for row in summary] == ["blocked", "pass"]


def test_resume_skips_completed_sites_and_refreshes_changed_input(tmp_path, monkeypatch):
    from types import SimpleNamespace

    args = SimpleNamespace(root=tmp_path, output=tmp_path / "reports", batch=tmp_path / "batch.json",
                           final=False, retry=False)
    args.batch.write_text(json.dumps([{"prepared": "one.json"}, {"prepared": "two.json"}]))
    for site in ("one", "two"):
        (tmp_path / f"{site}.json").write_text(json.dumps({
            "id": site, "fingerprint": site, "required_checks": [],
        }))
    calls = []

    def validate(root, prepared, **kwargs):
        site = prepared["id"]
        calls.append(site)
        if site == "two" and calls.count(site) == 1:
            raise ValueError("interrupted")
        return {"validation": {"required_checks": [], "fingerprint": site, "source": playcheck.fingerprint(root)}}

    monkeypatch.setattr(playcheck.production, "validate", validate)
    monkeypatch.setattr(playcheck.production, "_current", lambda *args: None)
    with pytest.raises(ValueError, match="incomplete"):
        playcheck.run(args)
    playcheck.run(args)
    assert calls == ["one", "two", "two"]
    (tmp_path / "data").mkdir()
    (tmp_path / "data" / "changed").write_text("new input")
    playcheck.run(args)
    assert calls[-2:] == ["one", "two"]
