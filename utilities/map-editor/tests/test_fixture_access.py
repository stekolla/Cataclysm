import json

import pytest

from server.construction import Construction, Plan
from server.design_evidence import fixture_access
from server.repository import Repository


@pytest.fixture
def repo(tmp_path):
    data = tmp_path / "data/json"
    (data / "mapgen").mkdir(parents=True)
    (data / "assets.json").write_text(json.dumps([
        {"type": "terrain", "id": "t_floor", "name": "floor", "move_cost": 2},
        {"type": "furniture", "id": "f_seat", "move_cost_mod": 0, "name": "seat",
         "//design": {"roles": ["seat"]}},
        {"type": "furniture", "id": "f_chiller", "move_cost_mod": -1, "name": "chiller",
         "//design": {"roles": ["refrigerator"]}},
        {"type": "furniture", "id": "f_basin", "move_cost_mod": -1, "name": "basin",
         "//design": {"roles": ["washbasin"]}},
        {"type": "furniture", "id": "f_bench", "move_cost_mod": -1, "name": "bench",
         "//design": {"roles": ["workbench"]}},
    ]))
    return Repository(tmp_path)


def arrangement(name, room, asset, *anchors, rect=None):
    part = {"rect": rect} if rect else {"at": [0, 0]}
    return {"name": name, "space": room, "anchors": list(anchors), "parts": [{"asset": asset, **part}]}


def test_blocked_appliance_is_advisory_and_distinct_from_its_neighbor(repo):
    room = "kitchen"
    plan = {
        "title": "Fixture access", "base": "t_floor",
        "spaces": [{"name": room, "rect": [0, 0, 7, 6], "approach": [0, 0]}],
        "arrangements": [
            arrangement("chillers", room, "f_chiller", [2, 2], [3, 2]),
            arrangement("seats", room, "f_seat", [2, 1], [1, 2], [2, 3]),
        ],
    }
    blocked = Construction(repo, Plan.model_validate(plan))
    before = blocked.plan.model_dump()
    findings, busy_room = fixture_access(blocked)
    assert [(f["fixture"], f["room"], f["z"], f["at"]) for f in findings] == [
        ("f_chiller", room, 0, [2, 2]),
    ]
    assert busy_room is None
    assert blocked.plan.model_dump() == before

    plan["arrangements"][1]["anchors"].remove([2, 1])
    clear = Construction(repo, Plan.model_validate(plan))
    assert fixture_access(clear) == ([], room)


def test_clear_tile_behind_seating_does_not_count_as_reachable(repo):
    room = "canteen"
    plan = Plan.model_validate({
        "title": "Unreachable floor", "base": "t_floor",
        "spaces": [{"name": room, "rect": [0, 0, 7, 6], "approach": [0, 0]}],
        "arrangements": [
            arrangement("basin", room, "f_basin", [5, 2]),
            arrangement("seating", room, "f_seat", [3, 0], rect=[0, 0, 0, 5]),
        ],
    })
    site = Construction(repo, plan)
    assert site.walkable((4, 2, 0))
    findings, busy_room = fixture_access(site)
    assert [(f["fixture"], f["at"]) for f in findings] == [("f_basin", [5, 2])]
    assert busy_room is None


def test_reachable_part_of_continuous_bench_is_sufficient(repo):
    room = "workshop"
    plan = Plan.model_validate({
        "title": "Partial access", "base": "t_floor",
        "spaces": [{"name": room, "rect": [0, 0, 7, 6], "approach": [0, 0]}],
        "arrangements": [
            arrangement("working surface", room, "f_bench", [2, 2], rect=[0, 0, 1, 0]),
            arrangement("seats", room, "f_seat", [3, 1], [4, 2], [3, 3]),
        ],
    })
    assert fixture_access(Construction(repo, plan)) == ([], None)


def test_neighboring_named_space_can_provide_access(repo):
    room = "wash area"
    plan = Plan.model_validate({
        "title": "Open space", "base": "t_floor",
        "spaces": [
            {"name": room, "rect": [0, 0, 3, 5], "approach": [0, 0]},
            {"name": "hall", "rect": [3, 0, 6, 5], "approach": [3, 0]},
        ],
        "arrangements": [
            arrangement("basin", room, "f_basin", [2, 2]),
            arrangement("seats", room, "f_seat", [2, 1], [1, 2], [2, 3]),
        ],
    })
    site = Construction(repo, plan)
    assert (3, 2, 0) not in site.approach_cells[room]
    assert (3, 2, 0) in site.approach_cells["hall"]
    assert fixture_access(site) == ([], None)
