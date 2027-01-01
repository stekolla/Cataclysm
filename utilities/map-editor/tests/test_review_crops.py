import asyncio
from types import SimpleNamespace

import pytest

from server.cli import FloorImage
from server.design import SpatialError
from server.generation import render_review_crops, review_crop_targets


@pytest.fixture
def review_context():
    spaces = {
        "left": (0, 4, 3, 7, 0),
        "middle": (8, 12, 10, 13, -1),
        "right": (31, 45, 41, 48, 0),
        "busy": (15, 19, 4, 7, 0),
    }
    regions = {room: {(x, y, z) for x in range(left, right + 1) for y in range(top, bottom + 1)}
               for room, (left, right, top, bottom, z) in spaces.items()}
    approaches = {room: (left, top, z) for room, (left, _, top, _, z) in spaces.items()}
    return {
        "_site": SimpleNamespace(sketch=SimpleNamespace(regions=regions), approaches=approaches),
        "floor_bounds": {0: (0, 0, 71, 71), -1: (0, 0, 23, 23)},
        "_busy_room": "busy",
    }


@pytest.mark.parametrize(("findings", "expected"), [
    ([], ["busy"]),
    ([("left", 0, (1, 6)), ("left", 0, (4, 7))], ["left", "busy"]),
    ([("left", 0, (1, 6)), ("right", 0, (32, 44)), ("middle", -1, (9, 11)),
      ("right", 0, (33, 44))], ["right", "middle"]),
])
def test_review_crops_prioritize_distinct_flagged_rooms(review_context, findings, expected):
    rows = [{"room": room, "z": z, "at": at} for room, z, at in findings]
    args = review_context
    chosen = list(review_crop_targets(args["_site"], reversed(rows), args["_busy_room"], args["floor_bounds"]))
    assert [room for room, _ in chosen] == expected
    for room, (z, (left, top, right, bottom)) in chosen:
        assert all(left <= x <= right and top <= y <= bottom
                   for x, y, level in args["_site"].sketch.regions[room] if level == z)


def test_crop_preserves_fixture_focus_in_large_rooms_and_skips_full_floor():
    site = SimpleNamespace(
        sketch=SimpleNamespace(regions={
            "long": {(x, 5, 0) for x in range(64)},
            "full": {(x, y, -1) for x in range(24) for y in range(24)},
        }), approaches={"full": (0, 0, -1)},
    )
    findings = [{"room": "long", "z": 0, "at": (58, 5)}]
    (_, (z, (left, top, right, bottom))), = review_crop_targets(
        site, findings, "full", {0: (0, 0, 71, 23), -1: (0, 0, 23, 23)},
    )
    assert z == 0
    assert right - left + 1 == 24 and left <= 58 <= right
    assert top <= 5 <= bottom
    assert list(review_crop_targets(site, [], None, {})) == []


def test_optional_crop_failure_keeps_other_view_and_required_evidence(review_context):
    full_floor = FloorImage(0, review_context["floor_bounds"][0], "native generated", b"full")
    review_context["_floor_images"] = [full_floor]
    findings = [{"room": "left", "z": 0, "at": (1, 6)}]
    review_context["fixture_access"] = findings
    attempted = []

    def render(crop, *, remaining):
        assert remaining() > 0
        attempted.append(crop)
        if len(attempted) == 1:
            raise SpatialError("rendering", "The crop is unavailable.")
        return [FloorImage(*crop, "native generated", b"close")]

    image, = asyncio.run(render_review_crops(
        review_context, render, SimpleNamespace(remaining=lambda: 60), lambda: False,
    ))
    assert image.source == "Room detail for busy"
    assert review_context["_floor_images"] == [full_floor]
    assert review_context["fixture_access"] == findings
    assert len(attempted) == 2


def test_optional_crop_respects_remaining_time_and_cancellation(review_context):
    cancelled = False

    def render(crop, *, remaining):
        nonlocal cancelled
        cancelled = True
        return [FloorImage(*crop, "native generated", b"close")]

    is_cancelled = lambda: cancelled
    assert asyncio.run(render_review_crops(
        review_context, render, SimpleNamespace(remaining=lambda: 0), is_cancelled,
    )) == []
    assert not cancelled
    with pytest.raises(InterruptedError):
        asyncio.run(render_review_crops(review_context, render, SimpleNamespace(remaining=lambda: 60), is_cancelled))


def test_sampled_reward_gets_an_annotated_crop(review_context):
    mark = {"at": (1, 5, 0), "id": "tool", "kind": "signature_reward"}
    review_context["_native_capture"] = {"review_samples": {"rooms": {
        "left": {"signature_rewards": [mark], "markers": [mark]},
    }}}
    calls = {}

    def render(crop, *, remaining, overlays=()):
        calls[crop] = overlays
        return [FloorImage(*crop, "native generated", b"close")]

    marked, ordinary = asyncio.run(render_review_crops(
        review_context, render, SimpleNamespace(remaining=lambda: 60), lambda: False,
    ))
    assert marked.source == "Annotated room detail for left"
    assert calls[(marked.z, marked.bounds)] == ("items", "monsters", "vehicles")
    assert calls[(ordinary.z, ordinary.bounds)] == ()
