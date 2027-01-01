import json

import pytest

from server import production, repository
from server.generation_content import fingerprint


def definitions(ident, cells, *, terrain="t_floor"):
    member = {"type": "overmap_special", "id": ident, "overmaps": [
        {"point": [x, y, z], "overmap": tile + "_north"} for tile, x, y, z in cells
    ]}
    recipes = [
        {"type": "mapgen", "om_terrain": [[tile]], "method": "json", "object": {
            "rows": ["a" * 24] * 24, "terrain": {"a": terrain}, "furniture": {"a": "f_counter"},
        }}
        for tile, *_ in cells
    ]
    return [
        {"type": "overmap_terrain", "id": [tile for tile, *_ in cells], "name": ident},
        member,
        *recipes,
    ]


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data) + "\n")
    return path


@pytest.fixture
def checkout(tmp_path):
    root = tmp_path / "game"
    old = definitions("stable_site", [("ground", 0, 0, 0), ("obsolete_roof", 0, 0, 1)])
    old[1]["site_anchors"] = [{"id": "records", "omt": [0, 0, 1], "square": [2, 3], "role": "archive"}]
    return root, save(root / "data/json/mapgen/site.json", old)


def make_draft():
    return {"native": definitions("draft_site", [("draft_site_ground", 0, 0, 0),
                                                  ("draft_site_wing", 1, 0, 0)])}


def rebuild_config():
    return {
        "mode": "rebuild", "id": "stable_site",
        "anchors": [{"id": "records", "omt": [1, 0, 0], "square": [3, 2]}],
    }


def fake_native(repo, ident, outputs, cancelled, verify, *, find_naturally, roads, samples):
    assert ident == "stable_site"
    assert find_naturally
    return fingerprint(repo.root), ["isolated static, native and natural checks passed"]


def quest_evidence(root, prepared):
    return {"fingerprint": prepared["fingerprint"], "source": fingerprint(root), "complete": True, "runs": [
        {"status": "pass", "steps_consumed": 2, "runtime": "browser", "features": ["quest"],
         "checkpoints": [{"name": "reached objective", "position": [0, 0, 0]}]},
    ]}


def test_rebuild_preserves_references_and_moves_anchor_in_isolation(checkout, monkeypatch):
    root, path = checkout
    external = save(root / "data/json/mission.json", [{"type": "mission_definition", "target": "ground"}])
    original, referenced = path.read_bytes(), external.read_bytes()
    prepared = production.prepare(root, make_draft(), rebuild_config())
    assert path.read_bytes() == original
    assert "obsolete_roof" in production.unified_diff(prepared)
    assert prepared["warnings"]
    with production.staged(root, prepared) as candidate:
        replaced = json.loads((candidate / path.relative_to(root)).read_bytes())
        special = next(d for d in replaced if d["type"] == "overmap_special")
        assert special["id"] == "stable_site"
        assert special["site_anchors"] == [{"id": "records", "omt": [1, 0, 0], "square": [3, 2], "role": "archive"}]
        assert [entry["overmap"] for entry in special["overmaps"]] == ["ground_north", "stable_site_wing_north"]
        assert (candidate / external.relative_to(root)).read_bytes() == referenced
    monkeypatch.setattr(production, "validate_content", fake_native)
    checked = production.validate(root, prepared, find_naturally=True)
    with pytest.raises(ValueError, match="Gameplay evidence"):
        production.apply(root, checked)
    early = quest_evidence(root, prepared)
    early["runs"][0]["runtime"] = "linux-headless"
    with pytest.raises(ValueError, match="--final"):
        production.apply(root, checked, evidence=early)
    assert path.read_bytes() == original
    production.apply(root, checked, evidence=quest_evidence(root, prepared))
    for file, change in prepared["files"].items():
        assert (root / file).read_text() == change["after"]
    assert external.read_bytes() == referenced


def test_rebuild_rejects_removed_reference_and_stale_source(checkout, monkeypatch):
    root, path = checkout
    external = save(root / "data/json/mission.json", [{"type": "mission_definition", "target": "obsolete_roof_north"}])
    with pytest.raises(ValueError, match="unresolved references"):
        production.prepare(root, make_draft(), rebuild_config())
    external.unlink()
    prepared = production.prepare(root, make_draft(), rebuild_config())
    monkeypatch.setattr(production, "validate_content", fake_native)
    checked = production.validate(root, prepared, find_naturally=True)
    path.write_bytes(path.read_bytes() + b" ")
    changed = path.read_bytes()
    with pytest.raises(ValueError, match="changed"):
        production.apply(root, checked, evidence=quest_evidence(root, prepared))
    assert path.read_bytes() == changed


def test_failed_write_rolls_back_the_entire_production_diff(checkout, monkeypatch):
    root, path = checkout
    authored = path.read_bytes()
    prepared = production.prepare(root, make_draft(), rebuild_config())
    monkeypatch.setattr(production, "validate_content", fake_native)
    checked = production.validate(root, prepared, find_naturally=True)
    replace = repository.os.replace
    failed = False

    def fail_last_write(source, destination):
        nonlocal failed
        if destination == path and not failed:
            failed = True
            raise OSError("simulated write failure")
        return replace(source, destination)

    monkeypatch.setattr(repository.os, "replace", fail_last_write)
    with pytest.raises(OSError, match="simulated write failure"):
        production.apply(root, checked, evidence=quest_evidence(root, prepared))
    assert path.read_bytes() == authored
    assert not (root / "data/json/mapgen/production_stable_site.json").exists()


def test_refresh_rejects_geometry_and_renovate_rejects_footprint_changes(tmp_path):
    root = tmp_path / "game"
    save(root / "data/json/mapgen/site.json", definitions("stable_site", [("ground", 0, 0, 0)]))
    remodel = definitions("draft_site", [("draft_site_ground", 0, 0, 0)], terrain="t_wall")
    with pytest.raises(ValueError, match="preserve all terrain"):
        production.prepare(root, {"native": remodel}, {"mode": "refresh", "id": "stable_site"})
    with pytest.raises(ValueError, match="preserve the footprint"):
        production.prepare(root, make_draft(), {"mode": "renovate", "id": "stable_site"})


def test_rotated_quest_goal_checks_coordinate_and_fixture():
    site = definitions("stable_site", [("ground", 0, 0, 0)])[1]
    objectives = [{"id": "records", "kind": "records_access", "at": [3, 2, 0], "fixture": "f_counter"}]
    production._bind_anchors(site, {}, [], [], objectives)
    position = [23 - 2, 3, 0]
    sample = {
        "generation": {"origin": [0, 0, 0], "rotation": 90},
        "site_anchors": [{"id": "records", "overmap_tile": [0, 0, 0], "captured": True, "position": position}],
        "floors": [{"tiles": [{"position": position, "furniture": "f_counter"}]}],
    }
    production._verify_anchors(sample, site, objectives)
    sample["floors"][0]["tiles"][0]["furniture"] = "f_null"
    with pytest.raises(ValueError, match="lost fixture"):
        production._verify_anchors(sample, site, objectives)


def test_generated_interaction_adds_a_required_check(checkout, monkeypatch):
    root, _ = checkout
    prepared = production.prepare(root, make_draft(), rebuild_config())

    def sample(repo, ident, outputs, cancelled, verify, **options):
        verify({"generation": {"origin": [0, 0, 0], "rotation": 0},
                "site_anchors": [{"id": "records", "overmap_tile": [1, 0, 0],
                                  "position": [27, 2, 0], "captured": True}],
                "floors": [{"tiles": [{"terrain": "t_stairs_up"}]}]})
        return fingerprint(repo.root), ["generated"]

    monkeypatch.setattr(production, "validate_content", sample)
    checked = production.validate(root, prepared)
    assert checked["validation"]["required_checks"] == ["quest", "stairs"]
    with pytest.raises(ValueError, match="stairs"):
        production.apply(root, checked, evidence=quest_evidence(root, prepared))
