import io
import json
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

from server.cli import main
from server.locations import location, locations, overlay
from server.repository import ROOT, Repository


def static(ident, **kwargs):
    return {
        "type": "mapgen",
        "method": "json",
        "om_terrain": ident,
        "object": {"fill_ter": "t_test_floor", "rows": ["." * 24] * 24},
        **kwargs,
    }


def special(ident, overmaps, **kwargs):
    return {
        "type": "overmap_special",
        "id": ident,
        "overmaps": [{"point": point, "overmap": terrain} for point, terrain in overmaps],
        **kwargs,
    }


class LocationTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parent)
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.source = self.root / "data/json/fixture.json"
        self.source.parent.mkdir(parents=True)

    def repo(self, *entries):
        terrain = [
            {"type": "terrain", "id": "t_test_floor", "name": "Floor", "move_cost": 2},
            {"type": "terrain", "id": "t_test_wall", "name": "Wall", "flags": ["WALL"]},
            {"type": "terrain", "id": "t_test_inherited_wall", "copy-from": "t_test_wall"},
            {"type": "furniture", "id": "f_test_desk", "name": "Laboratory desk"},
        ]
        self.source.write_text(json.dumps([*terrain, *entries]), encoding="utf-8")
        return Repository(self.root)

    def test_real_hub_surface_and_basement_offsets(self):
        repo = Repository(ROOT)
        listed, = locations(repo, "Hub 01")
        self.assertIn(0, listed["floors"])
        self.assertIn(-2, listed["floors"])

        surface = location(repo, "hub_01", 0)
        hub = next(segment for segment in surface["segments"] if segment["label"] == "robofachq_surface_parking")
        self.assertEqual((hub["x"], hub["y"]), (0, 0))
        self.assertEqual(repo.document(hub["key"])["width"], 96)
        self.assertIn((240, 48), [(segment["x"], segment["y"]) for segment in surface["segments"]])

        below = location(repo, "hub_01", -2)
        self.assertIn((0, -24), [(segment["x"], segment["y"]) for segment in below["segments"]])
        self.assertEqual(below["warnings"], [])

    def test_incomplete_and_ambiguous_footprints_are_not_guessed(self):
        repo = self.repo(
            static(
                [["left", "right"]],
                object={"fill_ter": "t_test_floor", "rows": ["." * 48] * 24},
            ),
            static("competitor"),
            static("competitor"),
            static(["annex", "annex_alias"]),
            static("annex_alias", weight=0),
            special(
                "site",
                [
                    ([0, 0, 0], "left_north"),
                    ([1, 0, 0], "right_east"),
                    ([0, 1, 0], "competitor"),
                ],
                place_nested=[{"point": [-2, 1, -1], "special": "wing"}],
            ),
            special("wing", [([0, 0, 0], "annex_alias")]),
            special("procedural", [], subtype="mutable"),
        )
        self.assertEqual(locations(repo), [{"id": "site", "floors": [-1, 0]}, {"id": "wing", "floors": [0]}])
        ground = location(repo, "site", 0)
        self.assertEqual(ground["segments"], [])
        for warning in ("full mapgen grid", "rotated", "Ambiguous"):
            self.assertTrue(any(warning in item for item in ground["warnings"]), ground)
        lower = location(repo, "site", -1)
        self.assertEqual(lower, {
            "segments": [{"key": repo.resolve("annex"), "x": -48, "y": 24, "label": "annex"}],
            "warnings": [],
        })

    def test_terrain_alias_occupies_the_original_grid_cell(self):
        repo = self.repo(
            static(
                [["left", ["right", "right_alias"]]],
                object={"fill_ter": "t_test_floor", "rows": ["." * 48] * 24},
            ),
            special("site", [([3, 2, 0], "left_north"), ([4, 2, 0], "right_alias_north")]),
        )
        result = location(repo, "site", 0)
        self.assertEqual(result["warnings"], [])
        self.assertEqual([(segment["x"], segment["y"]) for segment in result["segments"]], [(72, 48)])

    def test_overlay_respects_update_phases_and_never_writes(self):
        repo = self.repo(
            static("room"),
            {
                "type": "mapgen",
                "method": "json",
                "update_mapgen_id": "update",
                "object": {
                    "place_furniture": [
                        {"x": 1, "y": 1, "furn": "f_test_desk"},
                        {"x": 0, "y": 0, "furn": "f_null"},
                    ],
                    "set": [
                        {"line": "terrain", "id": "t_test_wall", "x": 0, "y": 0, "x2": 3, "y2": 1},
                        {"square": "furniture", "id": "f_null", "x": 4, "y": 0, "x2": 5, "y2": 1},
                        {"point": "terrain", "id": "t_test_wall", "x": 6, "y": 1, "chance": 2},
                        {"square": "terrain", "id": "t_test_wall", "x": 23, "y": 0, "x2": 24, "y2": 1},
                    ],
                    "place_terrain": [
                        {"x": 1, "y": 1, "ter": "t_test_inherited_wall"},
                        {"x": 2, "y": 1, "ter": "t_test_inherited_wall"},
                        {"x": [8, 9], "y": 0, "ter": "t_test_wall"},
                    ],
                    "place_nested": [{"chunks": ["random"], "x": 12, "y": 2}],
                },
            },
        )
        original = self.source.read_bytes()
        doc = repo.document("room")
        changes = [{"x": 0, "y": 0, "furniture": "f_test_desk"}]
        result = overlay(repo, doc["key"], doc["revision"], changes, "update")
        cells = {(cell["x"], cell["y"]): cell for cell in result["changes"]}
        self.assertEqual(cells[0, 0]["terrain"], "t_test_wall")
        self.assertEqual(cells[0, 0]["furniture"], "f_test_desk")
        self.assertEqual({point for point, cell in cells.items() if cell.get("terrain") == "t_test_wall"},
                         {(0, 0), (1, 0), (3, 1)})
        self.assertEqual(cells[1, 1]["furniture"], "f_test_desk")
        self.assertIsNone(cells[2, 1]["furniture"])
        self.assertIsNone(cells[5, 1]["furniture"])
        for warning in ("place_nested", "outside", "randomized", "not fixed"):
            self.assertTrue(any(warning in item for item in result["warnings"]), result)
        self.assertNotIn((6, 1), cells)
        self.assertNotIn((23, 0), cells)
        self.assertEqual(self.source.read_bytes(), original)
        self.assertNotIn("terrain", changes[0])
        with self.assertRaises(ValueError):
            overlay(repo, doc["key"], "stale", changes, "update")

    def test_overlay_can_target_a_cell_offset_in_a_multitile_map(self):
        repo = self.repo(
            static([["room", "east"]], object={"fill_ter": "t_test_floor", "rows": ["." * 48] * 24}),
            {
                "type": "mapgen",
                "method": "json",
                "update_mapgen_id": "update",
                "object": {"place_furniture": [{"x": 2, "y": 3, "furn": "f_test_desk"}]},
            },
        )
        doc = repo.document("room")
        result = overlay(repo, doc["key"], doc["revision"], [], "update", (24, 0))
        self.assertEqual(result["changes"], [{"x": 26, "y": 3, "furniture": "f_test_desk"}])
        with self.assertRaisesRegex(ValueError, "tile corner"):
            overlay(repo, doc["key"], doc["revision"], [], "update", (23, 0))

    def test_cli_apply_is_dry_run_unless_explicitly_written(self):
        repo = self.repo(static("room"))
        original = self.source.read_bytes()
        revision = repo.document("room")["revision"]
        operations = self.root / "edits.json"
        operations.write_text(json.dumps({
            "revision": revision,
            "changes": [{"x": 1, "y": 1, "terrain": "t_test_wall"}],
        }), encoding="utf-8")
        argv = ["--root", str(self.root), "apply", "--id", "room", "--operations", str(operations)]

        with redirect_stdout(io.StringIO()) as out:
            self.assertEqual(main(argv), 0)
        self.assertTrue(json.loads(out.getvalue())["dry_run"])
        self.assertEqual(self.source.read_bytes(), original)

        with redirect_stdout(io.StringIO()) as out:
            self.assertEqual(main([*argv, "--write"]), 0)
        self.assertFalse(json.loads(out.getvalue())["dry_run"])
        self.assertEqual(repo.document("room")["cells"][1][1]["terrain"], "t_test_wall")

        with redirect_stderr(io.StringIO()) as err:
            self.assertEqual(main([*argv, "--write"]), 1)
        self.assertIn("changed on disk", err.getvalue())
