import asyncio

import pytest

from server.engine_preview import OMT_SIZE, PreviewEngine, PreviewUnavailable, segments


def test_rotated_combined_preview_keeps_gaps_and_local_coordinates(tmp_path):
    entry = {"file": "data/json/example.json", "index": 4, "kind": "overmap"}
    parts = segments(entry, {"method": "json", "om_terrain": [["null", "left", "right"]]})
    engine = PreviewEngine(tmp_path)

    async def generate(requests):
        assert [p["id"] for p in requests] == ["left", "right"]
        assert requests[0]["neighbors"] == {"east": "right"}
        assert requests[1]["neighbors"] == {"west": "left"}
        assert all(p["rotation"] == 90 and p["index"] == 4 for p in requests)
        return [{"cells": [[{"terrain": p["id"]}] * OMT_SIZE for _ in range(OMT_SIZE)],
                 "vehicles": [{"footprint": [[1, 2]]}], "warnings": [], "generation_us": 1,
                 "events": [{"position": [p["x"] + 1, 2, 0]}]} for p in requests]

    engine.run = generate
    result = asyncio.run(engine.assemble(parts, 3, 90, True))
    assert (result["width"], result["height"]) == (OMT_SIZE, OMT_SIZE * 3)
    assert [row[0]["terrain"] for row in result["cells"][::OMT_SIZE]] == ["t_null", "left", "right"]
    assert result["events"][1]["position"] == [1, 2 + OMT_SIZE * 2, 0]
    assert result["vehicles"][0]["footprint"] == [[1, 2 + OMT_SIZE]]


def test_interrupted_preview_discards_worker(tmp_path):
    engine = PreviewEngine(tmp_path)
    stopped = []

    async def start():
        engine.worker = object()

    async def exchange(request):
        raise ConnectionResetError

    async def stop():
        stopped.append(engine.worker)
        engine.worker = None

    engine._start, engine._exchange, engine._stop = start, exchange, stop
    with pytest.raises(PreviewUnavailable, match="interrupted"):
        asyncio.run(engine.run([{"id": "example"}]))
    assert len(stopped) == 2 and all(stopped)


def test_resolved_reference_preserves_geometry_and_filters_contents(tmp_path, monkeypatch):
    from threading import Lock
    from types import SimpleNamespace

    from server import generated_rooms

    entry = {"key": "a", "id": "sample", "kind": "overmap", "file": "a.json", "index": 0}
    repo = SimpleNamespace(root=tmp_path, lock=Lock(), assets={"item": {"available"}},
                           structural_families={"edge": "walls"}, maps=lambda q, n: [entry],
                           raw_map=lambda key: {"method": "json", "om_terrain": [["null", "sample"]],
                                                "object": {"place_nested": [{}]}})
    monkeypatch.setattr(generated_rooms.furniture_examples, "room_queries", lambda f: ["sample"])
    monkeypatch.setattr(generated_rooms, "fingerprint", lambda root: "current")
    library = generated_rooms.Library(repo)
    rows = [[{"terrain": "edge" if x in (0, 5) or y in (0, 4) else "floor"}
             for x in range(6)] for y in range(5)]
    for x in range(1, 5):
        rows[1][x].update(furniture="fixture", items=["available", "unknown"])
    result = {"cells": rows, "warnings": [], "vehicles": [{"id": "van", "footprint": [[1, 2]]}],
              "events": [{"position": [OMT_SIZE + 1, 1, 0], "mapgen": ["parent", "child"]}]}
    batches = []

    async def generate(requests, *, allow_errors=False):
        batches.append(len(requests))
        return [result for req in requests]

    library.engine.run = generate
    draft = SimpleNamespace(location_function="sample", decision=SimpleNamespace(room_example=None))
    context = {"workspace": {"shop": {"rows_from_minus_one": ["......", ".AAAA.", "......"],
                                      "legend": {"A": "fixture"}, "footprints": {"fixture": []}}}}

    async def check():
        await library.prepare(draft, context, lambda *args: SimpleNamespace())
        assert len(await library.examples("sample")) == 1
        assert batches == [2, 1]
        assert context["example"]["rows"] == ["AAAA", "....", "...."]
        assert context["example"]["nested"] == ["child"]
        assert context["example"]["vehicles"] == ["van"]
        assert context["example"]["stock_samples"] == {"A": ["available"]}
        assert draft.decision.room_example["request"]["x"] == OMT_SIZE

    asyncio.run(check())


def test_reference_selection_uses_fitted_groups_and_surface_context():
    from types import SimpleNamespace

    from server.generated_rooms import Example, rank

    spaces = [SimpleNamespace(name="approach", activities=[]), SimpleNamespace(name="work", activities=["use"])]
    sketch = SimpleNamespace(repo=SimpleNamespace(structural_families={"path": "outside", "floor": "floor"}),
                             regions={"approach": [0], "work": [1]},
                             cells=[SimpleNamespace(terrain="path"), SimpleNamespace(terrain="floor")])
    site = SimpleNamespace(plan=SimpleNamespace(levels=lambda: [(0, SimpleNamespace(spaces=spaces))]),
                           sketch=sketch, contract={"function": {"definition": {"required_activities": ["use"]}}})
    grid = ("||||", "|AB|", "||||")
    refs = [Example({"id": "out"}, False, frozenset({"a", "b"}), grid, 0, 0, True),
            Example({"id": "in"}, True, frozenset({"a", "b"}), grid, 0, 0, False)]
    workspace = {s.name: {"footprints": {"a": [], "b": []}, "rows_from_minus_one": grid} for s in spaces}
    intentions = [{"space": "approach", "emphasis": "defining", "expression": "a"}]
    assert list(rank(refs, workspace, intentions, site)) == [("work", refs[1]), ("approach", refs[0])]


def test_preview_capture_preserves_footprints_and_hidden_items():
    from server.engine_preview import draft_capture

    sample = {"omt": [2, 1, -1], "seed": 11, "id": "draft", "warnings": [],
              "vehicles": [{"id": "cart", "origin": [1, 0], "footprint": [[1, 0], [2, 0]]}],
              "events": [{"category": "encounters", "position": [48, 24, -1], "value": "test",
                          "group": "GROUP_TEST", "count": 2}],
              "cells": [[{"terrain": "floor", "passable": True, "furniture": "locker",
                          "items": ["wrench"], "charges": [0], "visual": {"access": "sealed"}}]]}
    capture = draft_capture([sample])
    assert capture["vehicles"][0]["footprint"] == [[49, 24, -1], [50, 24, -1]]
    assert capture["vehicles"][0]["position"] == [49, 24, -1]
    assert capture["items"][0]["position"] == [48, 24, -1]
    assert capture["items"][0]["container"] == "locker"
    assert capture["floors"][0]["tiles"][0]["visual"] == {"access": "sealed"}
    assert capture["deferred_spawns"] == [
        {"id": "test", "position": [48, 24, -1], "count": 2, "group": "GROUP_TEST"},
    ]

@pytest.mark.parametrize("failure", [EOFError, TimeoutError, BrokenPipeError, asyncio.CancelledError])
def test_worker_replay_is_scoped_to_interrupted_request(tmp_path, failure):
    from unittest.mock import AsyncMock

    engine = PreviewEngine(tmp_path)
    engine._start = AsyncMock()
    engine._stop = AsyncMock(return_value=137)
    engine._exchange = AsyncMock(side_effect=[{"id": 1}, failure(), {"id": 2}, {"error": "bad plan"}])
    calls = engine.run([1, 2, 3], allow_errors=True)
    if failure is asyncio.CancelledError:
        with pytest.raises(asyncio.CancelledError):
            asyncio.run(calls)
        assert engine.recoveries == 0
    else:
        assert asyncio.run(calls) == [{"id": 1}, {"id": 2}, {"error": "bad plan"}]
        assert [call.args[0] for call in engine._exchange.await_args_list] == [1, 2, 2, 3]
        assert engine.recoveries == 1
    engine._stop.assert_awaited_once()


def test_worker_does_not_replay_against_changed_data(tmp_path, monkeypatch):
    from unittest.mock import AsyncMock, Mock
    from server.repository import ConflictError

    engine = PreviewEngine(tmp_path)
    monkeypatch.setattr("server.engine_preview.fingerprint", Mock(side_effect=["a", "b"]))
    engine._start = AsyncMock()
    engine._exchange = AsyncMock(side_effect=EOFError)
    with pytest.raises(ConflictError, match="data changed"):
        asyncio.run(engine.preflight())
    engine._exchange.assert_awaited_once()
