from argparse import Namespace
import contextlib
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import game_inspect as inspect
from map_compare import compare_maps


def generated(seed=1, rotation=0):
    def tile(x, y, z, passable, **flags):
        return {
            "position": [x, y, z], "terrain": "t_fixture", "furniture": "f_null",
            "passable": passable, **flags,
        }

    return {
        "format_version": 1,
        "generation": {"mode": "generate", "seed": seed, "location": "fixture", "rotation": rotation},
        "bounds": {"min": [-2, 0, 0], "max": [1, 0, 1]},
        "segments": [
            {"position": [-1, 0, 0], "terrain": "fixture"},
            {"position": [0, 0, 0], "terrain": "fixture"},
        ],
        "floors": [
            {"z": 0, "tiles": [
                tile(-2, 0, 0, True),
                tile(-1, 0, 0, False, door="locked"),
                tile(0, 0, 0, True, vertical=["up"]),
                tile(1, 0, 0, False),
            ]},
            {"z": 1, "tiles": [tile(0, 0, 1, True, vertical=["down"])]},
        ],
        "items": [
            {"position": [0, 0, 0], "id": "item", "count": seed, "charges": 4, "storage": "furniture"},
        ] if seed == 2 else [],
        "monsters": [],
        "deferred_spawns": [{"position": [0, 0, 0], "id": "monster", "count": 2, "friendly": False}],
    }


class InspectorTest(unittest.TestCase):
    def test_explain_filters_using_rotated_facility_relative_square(self):
        args = inspect.parse_args([
            "explain", "fixture", "--rotation", "90", "--at=23,0,1", "--include", "loot",
        ])
        data = generated(rotation=90)
        data["generation"]["origin"] = [-1, 0, -1]
        events = [{"position": [-1, 0, 0], "category": "loot", "value": "test_item", "group": "test_group"}]
        data["_trace"] = {
            "format_version": 1, "generation": data["generation"], "events": events, "dropped": 0,
        }

        def worker(*positional, **options):
            self.assertEqual(positional, ("generate", "fixture", 1, 90, 1))
            self.assertEqual(options, {"trace": 4, "trace_at": (23, 0, 1)})
            return data

        report = inspect.execute(args, worker)
        self.assertEqual(report["square"]["position"], [-1, 0, 0])
        self.assertEqual(report["events"], events)
        with self.assertRaisesRegex(inspect.InspectorError, "no generated tile"):
            inspect.explain_square(data, (18, 12, 0))

    def test_group_distributions_use_only_observed_generation_groups(self):
        data = generated(seed=2)
        data["_trace"] = {"events": [
            {"category": "loot", "group": "test_group", "count": 1},
            {"category": "loot", "value": "unattributed_item", "count": 1},
            {"category": "encounters", "group": "test_encounter", "count": 3},
        ]}
        structure = inspect.structural_analysis(data, inspect.tiles_for(data))
        metrics = inspect.metric_counts(data, structure)
        self.assertEqual(metrics["generated_loot_groups"], {"test_group": 1})
        self.assertEqual(metrics["generated_spawn_groups"], {"test_encounter": 3})
        self.assertEqual(metrics["items"], {"item": 2})

    def test_compare_reports_local_changes_separately_from_footprint_and_missing_coverage(self):
        a, b = generated(), generated()
        a["segments"].append({"position": [0, 0, 1], "terrain": "fixture"})
        b["segments"].append({"position": [0, 0, 1], "terrain": "fixture"})
        b["floors"].pop()
        b["coverage"] = {"unavailable_segments": [[0, 0, 1]]}
        b["floors"][0]["tiles"][1].update(terrain="t_open", door="open", passable=True)
        result = compare_maps(a, b, mode="structure", alignment="absolute", full=True)
        self.assertTrue(result["footprint"]["matches"])
        self.assertEqual(result["structure"]["door"]["differences"], [
            {"position": (-1, 0, 0), "before": "locked", "after": "open"},
        ])
        self.assertEqual(result["structure"]["segment_crossings"]["differences"][0]["after"], "walkable")
        self.assertEqual(result["coverage"]["unobserved_tiles"]["count"], 1)
        self.assertIn("coverage", result["not_comparable"])
        self.assertEqual(result["structure"]["removed_tiles"]["count"], 0)
        self.assertFalse(result["equal_on_compared_fields"])

        b["coverage"] = {}
        b["segments"].pop()
        result = compare_maps(a, b, mode="structure", alignment="absolute", full=True)
        self.assertFalse(result["footprint"]["matches"])
        self.assertEqual(result["footprint"]["removed_segments"]["differences"], [(0, 0, 1)])
        self.assertEqual(result["structure"]["removed_tiles"]["count"], 1)

    def test_compare_population_uses_common_squares_and_never_equates_live_and_deferred(self):
        a, b = generated(), generated()
        b["generation"]["runtime"] = "browser"
        b["coverage"] = {"monsters": "active", "deferred_spawns": "stored"}
        b["monsters"] = [{"position": [0, 0, 0], "id": "monster"}]
        b["deferred_spawns"] = [{"position": [0, 0, 0], "id": "monster", "count": 1}]
        a["npcs"] = [{"position": [0, 0, 0], "id": "npc", "name": "NPC"}]
        b["npcs"] = [{**a["npcs"][0], "state": {"attitude": 3}}]
        a["items"] = [{"position": [0, 0, 1], "id": "item", "count": 1}]
        b["floors"].pop()
        result = compare_maps(a, b, mode="population", alignment="absolute", full=True)
        self.assertNotIn("monsters", result["population"])
        self.assertEqual(result["coverage"]["entities"]["monsters"], {"before": "unavailable", "after": "active"})
        self.assertEqual(result["population"]["deferred_spawns"]["count_delta"], -1)
        self.assertEqual(result["population"]["items"]["count_delta"], 0)
        self.assertEqual(result["not_comparable"]["items"]["outside_common_coverage"]["before"], 1)
        self.assertEqual(result["population"]["npcs"]["count"], 0)
        self.assertEqual(result["not_comparable"]["npcs"]["uncaptured_fields"], ["state"])

    def test_compare_wrapper_aligns_facility_origins_and_nested_map_square_coordinates(self):
        scratch = inspect.ROOT / "out"
        scratch.mkdir(exist_ok=True)
        a, b = generated(), generated()
        a["generation"].update(origin=[0, 0, 0], dimension="fixture")
        b["generation"].update(origin=[-2, 1, 3], dimension="fixture")
        a["vehicles"] = [{"id": "vehicle", "position": [0, 0, 0], "footprint": [[1, 0, 0], [0, 0, 0]]}]
        b["vehicles"] = [{"id": "vehicle", "position": [-48, 24, 3], "footprint": [[-48, 24, 3], [-47, 24, 3]]}]
        for coord in [*b["bounds"].values(), *(t["position"] for f in b["floors"] for t in f["tiles"])]:
            coord[:] = [coord[0] - 48, coord[1] + 24, coord[2] + 3]
        for segment in b["segments"]:
            x, y, z = segment["position"]
            segment["position"] = [x - 2, y + 1, z + 3]
        for entity in b["deferred_spawns"]:
            entity["position"] = [-48, 24, 3]
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            before, after, output = (Path(directory) / name for name in ("a.json", "b.json", "diff.json"))
            before.write_text(json.dumps(a), encoding="utf-8")
            after.write_text(json.dumps({"format_version": 1, "map": b}), encoding="utf-8")
            subprocess.run(
                [inspect.ROOT / "game-inspect", "compare", before, after, "--mode", "exact",
                 "--alignment", "relative", "--full", "--output", output],
                check=True,
            )
            result = json.loads(output.read_text(encoding="utf-8"))
        self.assertTrue(result["footprint"]["matches"])
        self.assertTrue(result["equal_on_compared_fields"])
        self.assertEqual(result["population"]["vehicles"]["count"], 0)
        self.assertIn("origin", result["metadata_differences"])
        absolute = compare_maps(a, b, mode="structure", alignment="absolute", full=False)
        self.assertFalse(absolute["footprint"]["matches"])
        self.assertEqual(absolute["coverage"]["common_tiles"], 0)

    def test_structure_keeps_doors_potential_and_floors_separate(self):
        args = Namespace(full=False, structure=False, include=("monsters", "loot", "structure"))
        result = inspect.map_result(generated(seed=2), args)
        structure = result["structure"]
        first, second = structure["floors"]
        self.assertEqual(len(first["walkable_regions"]), 2)
        self.assertEqual(len(first["potential_regions"]), 1)
        self.assertEqual(len(second["potential_regions"]), 1)
        self.assertEqual(structure["doors"][0]["adjacent_walkable_regions"], [0, 1])
        self.assertEqual(structure["segment_edges"][0]["walkable"], 0)
        self.assertEqual(structure["segment_edges"][0]["potential"], 1)
        self.assertEqual(len(structure["vertical"]), 2)
        self.assertEqual(result["monsters"], [])
        self.assertEqual(result["deferred_spawns"][0]["count"], 2)
        self.assertEqual(result["items"][0]["storage"], "furniture")
        self.assertNotIn("floors", result)

    def test_sampling_uses_all_combinations_and_counts_absence(self):
        calls = []

        def worker(*args):
            calls.append(args)
            _, _, seed, rotation, _ = args
            return generated(seed, rotation)

        args = inspect.parse_args(["sample", "fixture", "--seed-list", "2,3", "--rotations", "0,90"])
        result = inspect.execute(args, worker)
        self.assertEqual(
            calls,
            [("generate", "fixture", seed, rotation, 1) for rotation in (0, 90) for seed in (2, 3)],
        )
        self.assertEqual(result["sample_count"], 4)
        for rotation in result["by_rotation"]:
            items = rotation["distributions"]["items"]["item"]
            self.assertEqual(items, {
                "mean": 1, "min": 0, "max": 2, "present": 1, "presence": 0.5, "min_seed": 3, "max_seed": 2,
            })
            self.assertEqual(rotation["samples"][0]["generation"]["rotation"], rotation["rotation"])
            self.assertEqual(rotation["samples"][0]["disconnected_walkable_regions"][0]["z"], 0)

    def test_sampling_prioritizes_blocked_seams_and_regions_not_connected_by_doors(self):
        def worker(_mode, _location, seed, rotation, _limit):
            data = generated(seed, rotation)
            if seed == 3:
                data["floors"][0]["tiles"][1].pop("door")
            return data

        args = inspect.parse_args([
            "sample", "fixture", "--seed-list", "2,3", "--rotations", "90", "--findings-only",
        ])
        result = inspect.execute(args, worker)
        self.assertNotIn("by_rotation", result)
        self.assertEqual(result["finding_count"], 2)
        seam, region = result["findings"]
        self.assertEqual(seam["kind"], "blocked_segment_edge")
        self.assertEqual(seam["segments"], [(-1, 0, 0), (0, 0, 0)])
        self.assertEqual((region["kind"], region["z"], region["tiles"]), ("isolated_region", 0, 1))
        for finding in (seam, region):
            self.assertEqual(finding["reproduce"],
                             "./game-inspect generate fixture --no-build --seed 3 --rotation 90 --include structure")

    def test_find_and_region_do_not_force_placement(self):
        calls = []
        world = {
            "format_version": 1, "generation": {"settings": "fixture"},
            "overmaps": [{"position": [0, 0], "terrain_counts": {"other": 2}, "special_counts": {"fixture": 1}}],
            "matches": [],
        }

        def worker(*args):
            calls.append(args)
            return world

        result = inspect.execute(inspect.parse_args(["find", "fixture", "--max-overmaps", "2"]), worker)
        self.assertFalse(result["found"])
        self.assertEqual(result["overmaps_searched"], 1)
        self.assertNotIn("map", result)
        world.update(matches=[{"position": [0, 0, 0], "rotation": 0}], map=generated())
        result = inspect.execute(inspect.parse_args(["find", "fixture", "--inspect"]), worker)
        self.assertTrue(result["found"])
        self.assertIn("summary", result["map"])
        world.pop("matches")
        world.pop("map")
        result = inspect.execute(
            inspect.parse_args(["region", "--overmaps", "3", "--location", "fixture", "--category", "special"]),
            worker,
        )
        self.assertEqual(result["totals"], {"special_counts": {"fixture": 1}})
        self.assertNotIn("terrain_counts", result["overmaps"][0])
        self.assertEqual(calls, [
            ("find", "fixture", 1, -1, 2),
            ("find", "fixture", 1, 0, 1),
            ("region", "fixture", 1, 0, 3),
        ])

    def test_region_options_are_forwarded_without_overriding_unspecified_values(self):
        calls = []

        def worker(*args, **kwargs):
            calls.append(kwargs)
            return {"format_version": 1, "generation": {}, "overmaps": []}

        inspect.execute(
            inspect.parse_args(["region", "--city-spacing", "5", "--center=-24,24", "--street-layout", "--placements"]),
            worker,
        )
        self.assertEqual(calls, [{"city_settings": (None, 5), "street_layout": True, "placements": True, "center": (-24, 24)}])

    def test_region_placements_do_not_require_street_layout_or_full_counts(self):
        placement = {
            "settlement_center": [25, 40], "settlement_size": 2, "profile": "crossroads",
            "role": "commercial", "id": "fixture", "origin": [24, 41, 0], "rotation": 90,
        }

        def worker(*args, **kwargs):
            self.assertEqual(kwargs, {"placements": True})
            return {"overmaps": [{"position": [0, 0], "placements": [placement],
                                   "terrain_counts": {}, "special_counts": {"fixture": 4}}]}

        result = inspect.execute(inspect.parse_args(["region", "--placements", "--category", "terrain"]), worker)
        self.assertEqual(result["overmaps"][0]["placements"], [placement])
        self.assertNotIn("special_counts", result["overmaps"][0])

    def test_worker_subprocess_contract_and_cleanup(self):
        scratch = inspect.ROOT / "out"
        scratch.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            root = Path(directory)
            worker = root / "mock-worker"
            worker.write_text(
                "#!/usr/bin/env python3\n"
                "import json, os, sys\n"
                "from pathlib import Path\n"
                "mode, location, seed, rotation, limit, user, output, *options = sys.argv[1:]\n"
                "assert Path(user).is_absolute() and Path(user).is_dir()\n"
                "assert Path(user).parent == Path(os.environ['HOME'])\n"
                "if location == 'failure':\n"
                "    sys.exit('synthetic generation failure')\n"
                "with open(output, 'w') as f:\n"
                "    json.dump(dict(format_version=1, inputs=sys.argv[1:6], user=user, options=options), f)\n",
                encoding="utf-8",
            )
            worker.chmod(0o755)
            with patch.multiple(inspect, ROOT=root, WORKER=Path(worker.name)):
                data = inspect.run_worker("find", "fixture", 17, -1, 2)
                self.assertEqual(data["inputs"], ["find", "fixture", "17", "-1", "2"])
                self.assertFalse(Path(data["user"]).parent.exists())
                data = inspect.run_worker("region", "-", 17, 0, 2, city_settings=(None, 5),
                                          street_layout=True, placements=True, center=(-24, 24))
                self.assertEqual(data["options"], ["-", "5", "-24", "24", "street-layout,placements"])
                with self.assertRaisesRegex(inspect.InspectorError, "synthetic generation failure"):
                    inspect.run_worker("generate", "failure", 1, 0, 1)
                self.assertEqual(list((root / "out").iterdir()), [])

    def test_offline_inspect_and_sampling_limits(self):
        scratch = inspect.ROOT / "out"
        scratch.mkdir(exist_ok=True)
        wrapper = inspect.ROOT / "game-inspect"
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            source, output = Path(directory) / "source.json", Path(directory) / "report.json"
            source.write_text(json.dumps(generated()), encoding="utf-8")
            subprocess.run(
                [wrapper, "inspect", source.name, "--full", "--structure", "--output", output.name],
                check=True, cwd=source.parent,
            )
            data = json.loads(output.read_text(encoding="utf-8"))
            self.assertEqual(data["floors"], generated()["floors"])
            self.assertIn("structure", data)
        with contextlib.redirect_stderr(io.StringIO()):
            for bad_args in (
                ["sample", "fixture", "--seeds", "33"],
                ["sample", "fixture", "--seed", str(inspect.MAX_SEED)],
                ["find", "fixture", "--max-overmaps", "17"],
            ):
                with self.assertRaises(SystemExit) as error:
                    inspect.parse_args(bad_args)
                self.assertEqual(error.exception.code, 2)

    def test_docker_output_is_only_published_after_success(self):
        scratch = inspect.ROOT / "out"
        scratch.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            output = Path(directory) / "report.json"
            output.write_text("previous result", encoding="utf-8")
            argv = ["--no-build", "export", "fixture", "--output", str(output)]
            status = 1
            staged = None

            def run(command, cwd, **_):
                nonlocal staged
                marker = command.index(inspect.CONTAINER_FLAG)
                staged = cwd / command[marker + 1]
                staged.write_text('{"format_version":1}\n', encoding="utf-8")
                return subprocess.CompletedProcess(command, status)

            with patch.object(inspect.subprocess, "run", side_effect=run):
                self.assertEqual(inspect.main(argv), 1)
                self.assertEqual(output.read_text(encoding="utf-8"), "previous result")
                self.assertFalse(staged.parent.exists())
                status = 0
                self.assertEqual(inspect.main(argv), 0)
                self.assertEqual(json.loads(output.read_text(encoding="utf-8")), {"format_version": 1})
                self.assertFalse(staged.parent.exists())
