import asyncio

import pytest

from server.engine_preview import OMT_SIZE, PreviewEngine, segments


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
    with pytest.raises(ValueError, match="interrupted"):
        asyncio.run(engine.run([{"id": "example"}]))
    assert len(stopped) == 1 and stopped[0] is not None
