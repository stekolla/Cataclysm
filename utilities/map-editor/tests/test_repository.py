import asyncio
import json
import shutil

import httpx
import pytest

from server.app import create_app
from server.repository import ROOT, ConflictError, Repository
from server.tilesets import Tilesets


def put(root, file, value):
    path = root / file
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return path


@pytest.fixture
def checkout(tmp_path):
    assets = put(tmp_path, "data/json/palette.json", [
        {"type": "terrain", "id": "t_floor", "name": "floor", "move_cost": 2},
        {"type": "terrain", "id": "t_wall", "name": "wall", "flags": ["WALL"], "move_cost": 0},
        {"type": "furniture", "id": "f_desk", "name": {"str": "laboratory desk"}},
        {"type": "MONSTER", "id": "mon_test"},
        {"type": "monstergroup", "name": "GROUP_TEST", "default": "mon_test"},
        {"type": "palette", "id": "base", "terrain": {".": "t_floor", "D": "t_floor",
                                                      "#": "t_wall", "e\u0301": "t_floor"},
         "furniture": {"D": "f_desk"}},
        {"type": "palette", "id": "layered", "palettes": ["base"],
         "mapping": {"#": {"terrain": "t_floor"}}, "terrain": {"#": "t_wall"}},
    ])
    first = {"type": "mapgen", "method": "json", "nested_mapgen_id": "room",
             "object": {"rows": [".D#", "!?e\u0301"], "mapgensize": [3, 2],
                        "palettes": ["layered"],
                        "terrain": {"!": [["t_floor", 3], "t_wall"], "?": "t_floor"},
                        "place_terrain": [{"x": 1, "y": 1, "ter": "t_wall"}],
                        "future_metadata": {"keep": ["original", 33]}}}
    second = {"type": "mapgen", "method": "json", "nested_mapgen_id": "second",
              "object": {"rows": ["."], "mapgensize": [1, 1], "palettes": ["base"]}}
    path = put(tmp_path, "data/json/mapgen/test.json", [first, second])
    return tmp_path, assets, path


def test_palette_precedence_and_static_placements(checkout):
    root, *_ = checkout
    repo = Repository(root)
    doc = repo.document("room")
    assert (doc["width"], doc["height"]) == (3, 2)
    assert doc["cells"][0][1]["furniture"] == "f_desk"
    assert doc["cells"][0][2]["terrain"] == "t_wall"
    assert doc["cells"][1][2]["symbol"] == "e\u0301"
    assert doc["cells"][1][0]["terrain"] == "t_floor"
    assert "Representative" in doc["cells"][1][0]["locked"]
    assert doc["cells"][1][1]["terrain"] == "t_wall"
    assert doc["cells"][1][1]["placements"][0]["kind"] == "place_terrain"
    assert repo.tiles("laboratory", "furniture")[0]["id"] == "f_desk"


def test_tile_connections_use_terrain_flags_and_explicit_groups(checkout):
    root, *_ = checkout
    put(root, "data/json/connections.json", [
        {"type": "terrain", "id": "t_frame", "flags": ["CONNECT_TO_WALL"]},
        {"type": "terrain", "id": "t_gate", "copy-from": "t_frame", "connects_to": "CHAINFENCE"},
        {"type": "terrain", "id": "t_opening", "copy-from": "t_gate"},
        {"type": "terrain", "id": "t_gap", "copy-from": "t_frame", "delete": {"flags": ["CONNECT_TO_WALL"]}},
        {"type": "furniture", "id": "f_screen", "flags": ["CONNECT_TO_WALL"]},
        {"type": "furniture", "id": "f_counter", "connects_to": "COUNTER"},
    ])
    repo = Repository(root)
    for ident, expected in (
        ("t_wall", ["WALL"]), ("t_frame", ["WALL"]), ("t_gate", ["CHAINFENCE"]),
        ("t_opening", ["WALL"]), ("t_gap", []), ("f_screen", []), ("f_counter", ["COUNTER"]),
    ):
        tile = repo.tile(ident)
        assert tile["connect_groups"] == tile["connects_to"] == expected


def test_tile_sprite_fallback_skips_abstract_definitions(checkout):
    root, *_ = checkout
    put(root, "data/json/fixtures.json", [
        {"type": "furniture", "abstract": "base", "looks_like": "f_desk"},
        {"type": "furniture", "abstract": "intermediate", "copy-from": "base"},
        {"type": "furniture", "id": "f_station", "copy-from": "intermediate"},
        {"type": "furniture", "id": "f_variant", "copy-from": "f_station"},
        {"type": "furniture", "id": "f_custom", "copy-from": "base", "looks_like": "f_station"},
    ])
    repo = Repository(root)
    assert repo.tile("f_station")["parent"] == "f_desk"
    assert repo.tile("f_variant")["parent"] == "f_station"
    assert repo.tile("f_custom")["parent"] == "f_station"


def test_roundtrip_keeps_raw_bytes_and_reuses_shared_symbols(checkout):
    root, assets, path = checkout
    repo = Repository(root)
    original, palette = path.read_bytes(), assets.read_bytes()
    doc = repo.document("room")
    unchanged = repo.save("room", doc["revision"], [{"x": 0, "y": 0, "terrain": "t_floor"}])
    assert unchanged["revision"] == doc["revision"]
    assert path.read_bytes() == original
    saved = repo.save("room", doc["revision"], [{"x": 0, "y": 0, "furniture": "f_desk"}])
    assert saved["cells"][0][0]["furniture"] == "f_desk"
    assert path.read_bytes() == original.replace(b'".D#"', b'"DD#"')
    assert assets.read_bytes() == palette


def test_new_symbol_preserves_other_fields_and_placements(checkout):
    root, assets, path = checkout
    repo = Repository(root)
    original, palette = path.read_bytes(), assets.read_bytes()
    doc = repo.document("room")
    saved = repo.save("room", doc["revision"], [
        {"x": 2, "y": 0, "furniture": "f_desk"},
        {"x": 0, "y": 0, "furniture": "f_desk"},
    ])
    assert saved["cells"][0][2]["terrain"] == "t_wall"
    assert saved["cells"][0][2]["furniture"] == "f_desk"
    assert repo.document("room") == saved
    parsed_before, parsed_after = json.loads(original), json.loads(path.read_bytes())
    assert parsed_before[1] == parsed_after[1]
    for field in ("future_metadata", "palettes", "place_terrain"):
        assert parsed_before[0]["object"][field] == parsed_after[0]["object"][field]
    assert assets.read_bytes() == palette


def test_conflicts_and_locked_cells_do_not_write(checkout):
    root, _, path = checkout
    repo = Repository(root)
    doc = repo.document("room")
    original = path.read_bytes()
    for x in (0, 1):
        with pytest.raises(ValueError, match="cannot be edited"):
            repo.save("room", doc["revision"], [{"x": x, "y": 1, "furniture": "f_desk"}])
        assert path.read_bytes() == original
    path.write_bytes(original + b" ")
    with pytest.raises(ConflictError, match="changed on disk"):
        repo.save("room", doc["revision"], [{"x": 0, "y": 0, "furniture": "f_desk"}])
    assert path.read_bytes() == original + b" "


def test_external_shared_palette_change_blocks_stale_edits(checkout):
    root, assets, path = checkout
    repo = Repository(root)
    doc = repo.document("room")
    original = path.read_bytes()
    assets.write_bytes(assets.read_bytes().replace(b'"D": "f_desk"', b'"D": "f_null"'))
    change = [{"x": 0, "y": 0, "furniture": "f_desk"}]
    with pytest.raises(ConflictError, match="Palette 'base' changed"):
        repo.save("room", doc["revision"], change)
    repo.refresh()
    with pytest.raises(ConflictError, match="palette index"):
        repo.save("room", doc["revision"], change)
    assert path.read_bytes() == original


def test_batch_validates_all_files_before_writing_and_uses_source_ownership(checkout):
    root, _, first = checkout
    second = put(root, "data/json/mapgen/other.json", [
        {"type": "mapgen", "method": "json", "nested_mapgen_id": "other",
         "object": {"rows": ["."], "mapgensize": [1, 1], "palettes": ["base"]}},
    ])
    repo = Repository(root)
    before = first.read_bytes()
    batch = [
        {"key": "room", "revision": repo.document("room")["revision"],
         "changes": [{"x": 0, "y": 0, "furniture": "f_desk"}]},
        {"key": "other", "revision": repo.document("other")["revision"],
         "changes": [{"x": 1, "y": 0, "terrain": "t_wall"}]},
    ]
    other_before = second.read_bytes()
    with pytest.raises(ValueError, match="out of bounds"):
        repo.save_batch(batch)
    assert first.read_bytes() == before
    assert second.read_bytes() == other_before
    batch[1]["changes"][0]["x"] = 0
    repo.save_batch(batch)
    assert first.read_bytes() == before.replace(b'".D#"', b'"DD#"')
    assert json.loads(second.read_bytes())[0]["object"]["rows"] == ["#"]


def test_batch_keeps_multiple_edits_to_the_same_file(checkout):
    root, _, path = checkout
    repo = Repository(root)
    revision = repo.document("room")["revision"]
    before = path.read_bytes()
    saved = repo.save_batch([
        {"key": "room", "revision": revision, "changes": [{"x": 0, "y": 0, "furniture": "f_desk"}]},
        {"key": "second", "revision": revision, "changes": [{"x": 0, "y": 0, "terrain": "t_wall"}]},
    ])
    assert path.read_bytes() == before.replace(b'".D#"', b'"DD#"').replace(b'      "."\n', b'      "#"\n')
    assert saved[0]["revision"] == saved[1]["revision"] != revision


def test_create_rectangular_nested_and_add_move_delete_placement(checkout):
    root, _, path = checkout
    repo = Repository(root)
    before = json.loads(path.read_bytes())
    doc = repo.create("new_room", path.relative_to(root).as_posix(), "nested", 4, 2, "t_floor", "base")
    assert json.loads(path.read_bytes())[:2] == before
    assert (doc["width"], doc["height"]) == (4, 2)
    marker = {"x": 1, "y": 0, "monster": "mon_test"}
    added = repo.save(doc["key"], doc["revision"], [], [{"kind": "place_monster", "data": marker}])
    assert added["cells"][0][1]["placements"][0]["data"] == marker
    moved = repo.save(doc["key"], added["revision"], [], [
        {"kind": "place_monster", "index": 0, "data": {**marker, "y": 1, "chance": 50}},
    ])
    assert moved["cells"][1][1]["placements"][0]["data"]["chance"] == 50
    removed = repo.save(doc["key"], moved["revision"], [], [{"kind": "place_monster", "index": 0}])
    assert removed["placements"] == []
    group = {"x": 1, "y": 0, "monster": "GROUP_TEST", "chance": 30, "population": [1, 3]}
    with pytest.raises(ValueError, match="population range"):
        repo.save(doc["key"], removed["revision"], [], [
            {"kind": "place_monsters", "data": {**group, "population": [3, 1]}},
        ])
    added_group = repo.save(doc["key"], removed["revision"], [], [{"kind": "place_monsters", "data": group}])
    assert added_group["cells"][0][1]["placements"][0]["data"] == group


def test_guaranteed_exact_placement_round_trip(checkout):
    root, _, path = checkout
    put(root, "data/json/items.json", [{"type": "GENERIC", "id": "test_note"}])
    repo = Repository(root)
    doc = repo.create("store", path.relative_to(root).as_posix(), "nested", 4, 2, "t_floor", "base")
    item = {"x": 1, "y": 1, "item": "test_note", "guaranteed": True, "amount": 2}
    for change in ({"repeat": 2}, {"amount": 0}, {"chance": 99}, {"amount": [1, 2]}, {"guaranteed": 1}):
        with pytest.raises(ValueError):
            repo.save(doc["key"], doc["revision"], [], [{"kind": "place_item", "data": item | change}])
    with pytest.raises(ValueError, match="guaranteed"):
        group = {k: v for k, v in item.items() if k != "amount"}
        repo.save(doc["key"], doc["revision"], [], [{"kind": "place_items", "data": group}])
    saved = repo.save(doc["key"], doc["revision"], [], [{"kind": "place_item", "data": item}])
    moved = {**saved["placements"][0]["data"], "x": 2, "amount": [2, 2]}
    updated = repo.save(doc["key"], saved["revision"], [], [{"kind": "place_item", "index": 0, "data": moved}])
    assert updated["cells"][1][2]["placements"][0]["data"] == item | {"x": 2, "amount": [2, 2]}


def test_missing_search_model_blocks_editor_startup(tmp_path, monkeypatch):
    from server import discovery

    def missing():
        raise FileNotFoundError("missing weights")

    monkeypatch.setattr(discovery, "_encoder", missing)
    with pytest.raises(discovery.DiscoveryError, match="setup-search"):
        create_app(tmp_path)


def test_http_path_boundaries_and_ai_credentials(checkout, monkeypatch):
    root, _, _ = checkout
    secret = "test-fixture-not-a-real-key"
    monkeypatch.setenv("OPENAI_API_KEY", secret)
    (root / "outside.json").write_text("[]\n")
    (root / "data/json/escaped.json").symlink_to(root / "outside.json")
    async def requests():
        transport = httpx.ASGITransport(app=create_app(root))
        async with httpx.AsyncClient(transport=transport, base_url="http://localhost") as client:
            status = await client.get("/api/status")
            assert status.json()["ai"] is True
            assert secret not in status.text
            data = {"id": "new", "file": "data/json/escaped.json", "kind": "nested",
                    "width": 1, "height": 1, "terrain": "t_floor"}
            assert (await client.post("/api/new", json=data)).status_code == 400
            data["file"] = "data/json/new.json"
            wrong_origin = await client.post("/api/new", json=data, headers={"Origin": "http://elsewhere.invalid"})
            assert wrong_origin.status_code == 403
            assert (await client.get("/api/maps", headers={"Host": "elsewhere.invalid"})).status_code == 400
            assert (await client.post("/api/new", json=data)).status_code == 200
            monkeypatch.delenv("OPENAI_API_KEY")
            assert (await client.get("/api/status")).json()["ai"] is False
            design = await client.post("/api/generation", json={"brief": "Build a depot.", "provider_consent": True})
            assert design.status_code == 503
            assert design.json() == {"detail": "AI design is unavailable."}
            assistant = await client.post("/api/assistant", json={
                "key": "room", "revision": "fixture", "changes": [], "scope": "read",
                "messages": [{"role": "user", "content": "Describe the room."}],
            })
            assert assistant.status_code == 503
            assert assistant.json() == {"detail": "The AI assistant is unavailable."}

    asyncio.run(requests())
    assert (root / "outside.json").read_bytes() == b"[]\n"


def test_bundled_assets_and_real_map_previews():
    repo = Repository()
    tilesets = Tilesets(ROOT)
    config = tilesets.get()
    parts = config["config"]["tiles-new"]
    assert config["atlases"][parts[0]["file"]]["width"] > config["config"]["tile_info"][0]["width"]
    assert set(tilesets.configs) == {"local", "overmap"}
    assert tilesets.get("overmap")["atlases"]
    assert tilesets.atlas("local", parts[0]["file"]).parent == ROOT / "gfx/cataclysm_dusk"
    with pytest.raises(ValueError, match="Unknown Dusk atlas"):
        tilesets.atlas("local", "../../README.md")
    assert repo.maps("hub 01", 1)[0]["id"].startswith("robofachq_")
    for id_, width in (("robofachq_surface_entrance", 96), ("evac_center_11", 120)):
        doc = repo.document(id_)
        assert doc["width"] == width
        assert any(cell["furniture"] for row in doc["cells"] for cell in row)
        assert any(cell["terrain"] and "wall" in cell["terrain"] for row in doc["cells"] for cell in row)
    tacoma = repo.document("tacoma_open_bar")
    assert tacoma["cells"][11][16]["furniture"] == "f_still"
    large = repo.document("data/json/mapgen/nuclear_plant/nuclear_plant_z0.json#0")
    assert (large["width"], large["height"]) == (384, 192)


def test_real_definition_in_temporary_checkout_roundtrips_byte_identically(tmp_path):
    repo = Repository()
    doc = repo.document("robofachq_surface_entrance")
    for relative in (doc["file"], "data/json/mapgen_palettes/robofachq.json"):
        source = ROOT / relative
        if source.is_file():
            target = tmp_path / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
    clone = Repository(tmp_path)
    path = tmp_path / doc["file"]
    before = path.read_bytes()
    loaded = clone.document(doc["key"])
    clone.save(doc["key"], loaded["revision"], [])
    assert path.read_bytes() == before
