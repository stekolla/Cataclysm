"""Exercise the data query CLI against small, independent JSON fixtures."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from cata_json import json_paths

SCRIPT = Path(__file__).with_name("data_query.py").resolve()


class DataQueryTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory(dir=SCRIPT.parent)
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.write(
            "definitions.json",
            [
                {
                    "type": "trait",
                    "id": ["alpha", "alias"],
                    "name": {"str": 'Élan {"quoted"}'},
                    "stats": {"points": -2, "enabled": True, "nullable": None},
                    "flags": ["one", "one", "two", 1, 1.0],
                    "direct": "target",
                    "nested": {"weird.key": ["target", "targetish", "alpha"]},
                },
                {
                    "type": "trait",
                    "ident": "beta",
                    "stats": {"points": 0, "enabled": 1},
                    "flags": ["two", True],
                },
                {"type": "trait", "abstract": "base"},
                {"type": "other", "id": "target"},
            ],
        )
        self.write("nested/default.json", {"type": "trait", "id": "alpha"})
        (self.root / "unrelated.txt").write_text("not JSON", encoding="utf-8")

    def write(self, name, data):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
        return path

    def invoke(self, *arguments, code=0):
        result = subprocess.run(
            [sys.executable, str(SCRIPT), *arguments],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, code, result.stderr)
        return result

    def query(self, *arguments, code=0, scope="."):
        result = self.invoke(*arguments, "--path", scope, "--format", "json", code=code)
        return json.loads(result.stdout), result.stderr

    def test_discovery_and_legacy_traversal(self):
        rows, _ = self.query("types", "--path", "nested")
        self.assertEqual(rows, [{"type": "other", "count": 1}, {"type": "trait", "count": 4}])
        for legacy in (False, True):
            with self.subTest(legacy=legacy):
                self.assertEqual(
                    list(json_paths([self.root], legacy=legacy)),
                    [self.root / "definitions.json"],
                )
        rows, _ = self.query("list", "--type", "trait", "--include-abstract")
        self.assertEqual(
            [row["definition"]["id"] for row in rows],
            [["alpha", "alias"], "beta", "base", "alpha"],
        )
        relative_path = self.root.relative_to(SCRIPT.parents[1]) / "nested/default.json"
        self.assertEqual(rows[-1]["source"], {"file": relative_path.as_posix(), "index": 0})

    def test_design_stock_preserves_native_inheritance_and_nested_conditions(self):
        self.write("design.json", [
            {"type": "location_role", "id": "surface", "purpose": "Support packing work."},
            {"type": "location_activity", "id": "packing",
             "requirements": {"surface": {"minimum": 1, "working_access": 1}},
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "location_activity", "id": "sorting",
             "requirements": {"surface": {"minimum": 1, "working_access": 1}},
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "furniture", "abstract": "packing_surface", "flags": ["PLACE_ITEM"],
             "//design": {"contexts": ["universal"], "roles": ["surface"], "placement": "normal"}},
            {"type": "furniture", "id": "f_station", "copy-from": "packing_surface"},
            {"type": "item_group", "id": "stock", "subtype": "collection",
             "//design": {"roles": ["surface"], "activities": ["packing"], "storage_roles": ["surface"],
                          "placement": "normal", "reward_tier": "useful"},
             "entries": [{"group": "nested_stock", "prob": 20}]},
            {"type": "item_group", "id": "nested_stock", "items": [["box", 100]]},
            {"type": "GENERIC", "id": "box", "name": {"str": "cardboard box"}, "volume": "250 ml"},
            {"type": "item_group", "id": "unclassified_stock"},
        ])
        rows, _ = self.query("design", "stock", "f_station", "--activity", "packing", "--include-unclassified")
        self.assertEqual([(row["id"], row["status"]) for row in rows],
                         [("stock", "verified"), ("nested_stock", "unclassified"),
                          ("unclassified_stock", "unclassified")])
        self.assertEqual(rows[0]["declarations"][0]["definition"]["entries"][0]["prob"], 20)
        self.assertEqual([(entry["id"], entry["declarations"][0]["source"]["index"])
                          for entry in rows[0]["contents"]], [("nested_stock", 6), ("box", 7)])
        rows, _ = self.query("design", "stock", "f_station", "--activity", "sorting")
        self.assertEqual(rows, [])
        rows, _ = self.query("design", "assets", "--kind", "item", "--search", "cardboard",
                             "--include-unclassified")
        self.assertEqual([(row["id"], row["status"]) for row in rows], [("box", "unclassified")])

    def test_design_stock_filters_targets_and_placement_independently(self):
        requirement = {"surface": {"minimum": 1, "working_access": 1}}
        self.write("design.json", [
            {"type": "location_role", "id": role, "purpose": role}
            for role in ("surface", "floor", "equipment_stock", "clutter")
        ] + [
            {"type": "location_activity", "id": "sorting", "requirements": {},
             "alternative_requirements": [{"any_of": ["surface", "floor"], "minimum": 1, "working_access": 1}],
             "required_stock_roles": [{"any_of": ["equipment_stock"], "scope": "space"}],
             "suitable_stock_roles": ["clutter"]},
            {"type": "location_activity", "id": "packing", "requirements": requirement,
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "location_activity", "id": "specialized_sorting", "furniture_activity": "sorting",
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "furniture", "id": "f_station",
             "//design": {"roles": ["surface"], "contexts": ["universal"], "placement": "normal"}},
            {"type": "terrain", "id": "t_floor", "//design": {"roles": ["floor"], "contexts": ["universal"]}},
            {"type": "terrain", "id": "t_special",
             "//design": {"roles": ["floor"], "contexts": ["universal"], "activities": ["packing"]}},
            {"type": "location_function", "id": "warehouse"},
        ] + [
            {"type": "item_group", "id": ident, "//design": metadata}
            for ident, metadata in (
                ("parts", {"roles": ["equipment_stock"], "activities": ["packing"], "storage_roles": ["surface"],
                           "placement": "normal", "reward_tier": "useful"}),
                ("spill", {"roles": ["clutter"], "activities": [], "terrain_roles": ["floor"], "placement": "normal"}),
                ("special", {"roles": ["equipment_stock"], "activities": ["packing"], "storage_roles": ["surface"],
                             "placement": "restricted", "location_functions": ["warehouse"]}),
                ("unauthorized", {"roles": ["equipment_stock"], "activities": ["packing"],
                                  "storage_roles": ["surface"], "placement": "restricted"}),
                ("nested", {"roles": ["equipment_stock"], "activities": ["packing"], "placement": "component"}),
            )
        ])
        for filters, expected in (
            (("assets", "--kind", "furniture", "--activity", "specialized_sorting"), ["f_station"]),
            (("assets", "--kind", "terrain", "--activity", "specialized_sorting"), ["t_floor"]),
            (("assets", "--kind", "item_group"), ["parts", "spill"]),
            (("assets", "--role", "equipment_stock", "--storage-role", "surface"), ["parts"]),
            (("assets", "--terrain-role", "floor", "--activity", "sorting"), ["spill"]),
            (("assets", "--terrain-role", "floor", "--tier", "useful"), []),
            (("assets", "--placement", "component"), ["nested"]),
            (("stock", "f_station", "--activity", "packing"), ["parts"]),
            (("stock", "f_station", "--activity", "sorting"), []),
            (("stock", "f_station", "--activity", "packing", "--placement", "restricted"), []),
            (("stock", "f_station", "--activity", "packing", "--placement", "restricted",
              "--function", "warehouse"), ["special"]),
            (("stock", "--terrain", "t_floor", "--activity", "sorting", "--role", "clutter"), ["spill"]),
            (("stock", "--terrain", "t_floor", "--activity", "sorting", "--role", "equipment_stock"), []),
        ):
            with self.subTest(filters=filters):
                rows, _ = self.query("design", *filters)
                self.assertEqual([row["id"] for row in rows], expected)
        rows, _ = self.query("design", "activities")
        child = next(row["definition"] for row in rows if row["definition"]["id"] == "specialized_sorting")
        self.assertEqual(child["alternative_requirements"][0]["any_of"], ["surface", "floor"])
        self.assertFalse(child["required_stock_roles"] or child["suitable_stock_roles"])

    def test_design_item_prose_does_not_classify(self):
        self.write("items.json", [
            {"type": "TOOL", "abstract": "base", "//design": {"description": "Portable air supply"}},
            {"type": "TOOL", "id": "pump", "copy-from": "base"},
            {"type": "TOOL", "id": "bad", "//design": {"description": " "}},
            {"type": "TOOL", "id": "bad_type", "//design": {"description": ["words"]}},
            {"type": "TOOL", "id": "incomplete", "copy-from": "base", "//design": {"reward_tier": "common"}},
        ])
        findings, _ = self.query("design", "validate", code=1)
        self.assertEqual({row["id"] for row in findings}, {"bad", "bad_type", "incomplete"})
        self.write("items.json", [
            {"type": "TOOL", "abstract": "base", "description": {"str": "Inflate rubber tires."}},
            {"type": "TOOL", "id": "pump", "copy-from": "base", "//design": {"description": "Portable air supply"}},
        ])
        args = ("design", "assets", "--kind", "item", "--search", "air supply")
        self.assertEqual(self.query(*args)[0], [])
        matches, _ = self.query(*args, "--include-unclassified")
        self.assertEqual([(row["id"], row["status"]) for row in matches], [("pump", "unclassified")])

        native, _ = self.query(*args[:-1], "rubber tires", "--include-unclassified")
        self.assertEqual(native, matches)

    def test_design_furniture_discovery_respects_activity_and_placement(self):
        requirement = {"surface": {"minimum": 1, "working_access": 1}}
        self.write("design.json", [
            {"type": "location_role", "id": role, "purpose": role}
            for role in ("surface", "seat")
        ] + [
            {"type": "region_settings", "id": "default",
             "omt_population": {"contexts": {"industrial": {}, "commercial": {}}}},
            {"type": "location_activity", "id": "packing", "requirements": requirement, "suitable_roles": ["seat"],
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "location_activity", "id": "sorting", "requirements": requirement,
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "vehicle", "id": "roller", "//design": {"roles": ["seat"], "contexts": ["industrial"]}},
            {"type": "vehicle", "id": "van", "parts": [{"x": 0, "y": 0, "parts": ["seat"]}]},
            {"type": "furniture", "id": "f_seat",
             "//design": {"roles": ["seat"], "contexts": ["universal"], "placement": "normal"}},
            {"type": "furniture", "id": "f_upended", "copy-from": "f_seat",
             "//design": {"roles": [], "contexts": ["universal"], "placement": "variant"}},
            {"type": "furniture", "id": "f_specialized",
             "//design": {"roles": ["surface"], "contexts": ["industrial"], "placement": "normal"}},
            {"type": "furniture", "id": "f_fake",
             "//design": {"roles": [], "contexts": [], "placement": "internal"}},
            {"type": "furniture", "id": "f_missing"},
        ])
        for filters, expected in (
            (("--activity", "packing"), ["f_seat", "f_specialized"]),
            (("--activity", "packing", "--context", "commercial"), ["f_seat"]),
            (("--activity", "sorting", "--context", "industrial"), ["f_specialized"]),
            (("--activity", "sorting", "--role", "seat"), []),
            (("--activity", "packing", "--role", "seat"), ["f_seat"]),
            (("--placement", "variant"), ["f_upended"]),
            (("--placement", "internal"), []),
            (("--placement", "internal", "--activity", "packing"), []),
        ):
            with self.subTest(filters=filters):
                rows, _ = self.query("design", "assets", "--kind", "furniture", *filters)
                self.assertEqual([row["id"] for row in rows], expected)
        self.query("design", "validate")
        rows, _ = self.query("design", "assets", "--kind", "furniture", "--context", "commercial")
        self.assertEqual([row["id"] for row in rows], ["f_missing", "f_seat"])
        vehicles = ("design", "assets", "--kind", "vehicle", "--role", "seat", "--activity")
        rows, _ = self.query(*vehicles, "packing", "--context", "industrial")
        self.assertEqual([row["id"] for row in rows], ["roller"])
        self.assertEqual(self.query(*vehicles, "sorting")[0], [])
        self.assertEqual(self.query(*vehicles, "packing", "--context", "commercial")[0], [])

    def test_design_tile_contexts_and_retired_furniture_activities(self):
        self.write("design.json", [
            {"type": "region_settings", "id": "default", "omt_population": {"contexts": {"industrial": {}}}},
            {"type": "terrain", "id": "t_floor", "alias": ["t_old"], "//design": {"contexts": ["universal"]}},
            {"type": "terrain", "id": "t_child", "copy-from": "t_floor"},
            {"type": "terrain", "id": "t_missing"},
            {"type": "terrain", "id": "t_typo", "//design": {"contexts": ["typo"]}},
            {"type": "terrain", "id": "t_mixed", "//design": {"contexts": ["industrial", "universal"]}},
            {"type": "furniture", "id": "f_obsolete",
             "//design": {"roles": [], "contexts": ["industrial"], "activities": [], "placement": "normal"}},
        ])
        rows, _ = self.query("design", "validate", code=1)
        self.assertEqual({row["id"] for row in rows}, {"t_typo", "t_mixed", "f_obsolete"})
        rows, _ = self.query("design", "assets", "--kind", "terrain", "--context", "industrial",
                             "--placement", "normal")
        self.assertEqual([row["id"] for row in rows], ["t_child", "t_floor", "t_missing"])
        rows, _ = self.query("design", "assets", "--kind", "terrain", "--search", "t_old")
        self.assertEqual([row["id"] for row in rows], ["t_old"])

    def test_design_resolve_requires_a_possible_primary_reward(self):
        requirement = {"surface": {"minimum": 1, "working_access": 1}}
        self.write("design.json", [
            {"type": "location_role", "id": role, "purpose": role}
            for role in ("surface", "locker", "equipment_stock")
        ] + [
            {"type": "location_activity", "id": activity, "requirements": requirement,
             "required_stock_roles": [], "suitable_stock_roles": []}
            for activity in ("packing", "sorting", "delivery")
        ] + [
            {"type": "region_settings", "id": "default",
             "omt_population": {"contexts": {"industrial": {}, "commercial": {}}}},
            {"type": "location_function", "id": "warehouse", "purpose": "Pack orders.",
             "required_activities": ["packing"], "optional_activities": ["sorting"], "population_activities": ["packing"],
             "placement_context": "industrial", "default_encounter_group": "workers"},
            {"type": "location_difficulty", "id": "medium", "rank": 1, "primary_reward_tier": "useful",
             "guaranteed_hostiles": False, "encounter_types": ["group"], "additional_population": [0, 1]},
            {"type": "monstergroup", "name": "workers", "//design": {
                "uses": ["location_population"], "contexts": ["industrial"], "placement": "normal",
                "minimum_difficulty": "medium"}},
            {"type": "furniture", "id": "bench", "flags": ["PLACE_ITEM"], "//design": {
                "roles": ["surface"], "contexts": ["industrial"], "placement": "normal"}},
        ])
        self.write("cabinet.json", {"type": "furniture", "id": "cabinet", "flags": ["PLACE_ITEM"],
                                    "//design": {"roles": ["locker"], "contexts": ["commercial"]}})
        resolve = ("design", "resolve", "warehouse", "--difficulty", "medium")
        stock = {"placement": "restricted", "roles": ["equipment_stock"], "activities": ["packing"],
                 "storage_roles": ["surface"], "reward_tier": "useful"}
        for override in (
            {},
            {"placement": "normal", "activities": ["delivery"]},
            {"placement": "normal", "reward_tier": "common"},
        ):
            with self.subTest(override=override):
                self.write("loot.json", {"type": "item_group", "id": "kit", "//design": stock | override})
                error = self.invoke(*resolve, "--path", ".", code=1).stderr
                self.assertIn("primary reward", error)
                self.assertIn("useful", error)
        for role in ("surface", "locker"):
            self.write("loot.json", {"type": "item_group", "id": "kit",
                                     "//design": stock | {"location_functions": ["warehouse"], "storage_roles": [role]}})
            self.query(*resolve)
        self.write("cabinet.json", [
            {"type": "furniture", "abstract": "base", "flags": ["PLACE_ITEM"], "//design": {"roles": ["locker"]}},
            {"type": "furniture", "id": "cabinet", "copy-from": "base", "extend": {"flags": ["NOITEM"]}},
            {"type": "furniture", "id": "empty", "copy-from": "base", "delete": {"flags": ["PLACE_ITEM"]}},
        ])
        self.assertIn("primary reward", self.invoke(*resolve, "--path", ".", code=1).stderr)
        self.assertIn("primary reward", self.invoke(*resolve, "--location-only", "--path", ".", code=1).stderr)
        self.write("loot.json", {"type": "TOOL", "id": "tool",
                                 "//design": {"activities": ["sorting"], "reward_tier": "useful"}})
        [physical], _ = self.query(*resolve, "--location-only")
        [complete], _ = self.query(*resolve)
        self.assertEqual(physical["activities"], complete["activities"])
        self.assertEqual(physical["placement_context"], complete["placement_context"])
        self.assertNotIn("default_encounter_group", physical["function"]["definition"])
        self.assertNotIn("additional_population", physical["difficulty"]["definition"])
        self.assertEqual(complete["function"]["definition"]["default_encounter_group"], "workers")

    def test_design_monsters_filters_uses_activities_and_function_associations(self):
        requirement = {"surface": {"minimum": 1, "working_access": 1}}
        ordinary = {"contexts": ["industrial"], "placement": "normal"}
        hostile = {**ordinary, "minimum_difficulty": "medium"}
        self.write("design.json", [
            {"type": "region_settings", "id": "default", "omt_population": {"contexts": {"industrial": {}}}},
            {"type": "location_role", "id": "surface", "purpose": "Support work."},
            *({"type": "location_activity", "id": ident, "requirements": requirement,
               "required_stock_roles": [], "suitable_stock_roles": []}
              for ident in ("packing", "sorting")),
            {"type": "location_function", "id": "warehouse", "purpose": "Pack orders.",
             "required_activities": ["packing", "sorting"], "optional_activities": [],
             "population_activities": ["packing"], "placement_context": "industrial",
             "default_encounter_group": "packers"},
            {"type": "location_difficulty", "id": "medium", "rank": 1, "primary_reward_tier": "useful",
             "guaranteed_hostiles": False, "encounter_types": ["group"], "additional_population": [0, 4]},
            {"type": "monstergroup", "id": "packers", "//design": {
                **hostile, "uses": ["location_population"], "activities": ["packing"]}},
            {"type": "monstergroup", "name": "sorters", "//design": {
                **hostile, "uses": ["location_population"], "activities": ["sorting"]}},
            {"type": "monstergroup", "name": "general", "//design": {**hostile, "uses": ["encounter"]}},
            {"type": "monstergroup", "name": "robot", "//design": {
                **ordinary, "uses": ["occupant"], "activities": ["packing"]}},
            {"type": "monstergroup", "name": "hazard", "//design": {
                **hostile, "uses": ["encounter"], "activities": ["packing"],
                "placement": "restricted", "location_functions": ["warehouse"]}},
            {"type": "monstergroup", "name": "component", "//design": {
                "uses": ["internal"], "placement": "internal"}},
        ])
        for filters, expected in (
            (("--context", "industrial", "--difficulty", "medium"), ["general"]),
            (("--function", "warehouse", "--difficulty", "medium", "--activity", "packing"), ["hazard"]),
            (("--function", "warehouse", "--difficulty", "medium", "--use", "location_population"), ["packers"]),
            (("--context", "industrial", "--use", "occupant", "--activity", "packing"), ["robot"]),
        ):
            with self.subTest(filters=filters):
                rows, _ = self.query("design", "monsters", *filters)
                self.assertEqual([row["id"] for row in rows], expected)
        rows, _ = self.query("design", "assets", "--kind", "monstergroup")
        self.assertEqual({row["id"] for row in rows}, {"general", "packers", "robot", "sorters"})
        rows, _ = self.query("get", "--type", "monstergroup", "--id", "component")
        self.assertEqual(rows[0]["definition"]["//design"]["uses"], ["internal"])
        self.assertIn("conflicts", self.invoke("design", "monsters", "--path", ".", "--function", "warehouse",
                                              "--context", "forest", "--difficulty", "medium", code=1).stderr)
        self.assertIn("--difficulty is required",
                      self.invoke("design", "monsters", "--path", ".", "--context", "industrial", code=1).stderr)
        self.assertEqual(self.query("design", "validate")[0], [])

    def test_design_validation_rejects_missing_or_conflicting_monster_classifications(self):
        self.write("design.json", [
            {"type": "monstergroup", "name": "missing"},
            {"type": "monstergroup", "name": "additive", "//design": {"uses": ["internal"], "placement": "internal"}},
            {"type": "monstergroup", "name": "additive", "//design": {"uses": ["scripted"], "placement": "restricted"}},
            {"type": "monstergroup", "id": "duplicate", "//design": {
                "uses": ["scripted", "scripted"], "placement": "restricted"}},
        ])
        rows, _ = self.query("design", "validate", code=1)
        self.assertEqual({row["id"] for row in rows}, {"missing", "additive", "duplicate"})

    def test_design_validation_rejects_unknown_role_references(self):
        self.write("design.json", [
            {"type": "location_role", "id": "surface", "purpose": "Support packing work."},
            {"type": "location_activity", "id": "packing",
             "requirements": {"surface": {"minimum": 1, "working_access": 1}},
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "location_activity", "id": "invalid",
             "requirements": {"typo": {"minimum": 1, "working_access": 1}},
             "required_stock_roles": [], "suitable_stock_roles": []},
            {"type": "furniture", "id": "f_table",
             "//design": {"roles": ["typo"], "contexts": ["universal"], "placement": "normal"}},
            {"type": "item_group", "id": "stock",
             "//design": {"roles": ["surface"], "activities": ["packing"], "storage_roles": ["typo"],
                          "placement": "normal", "reward_tier": "useful"}},
        ])
        rows, _ = self.query("design", "validate", code=1)
        self.assertEqual({row["id"] for row in rows}, {"invalid", "f_table", "stock"})
        self.assertTrue(all("location_role 'typo'" in row["message"] for row in rows))

    def test_design_validation_checks_native_declarations_and_stock_eligibility(self):
        self.write("design.json", [
            {"type": "location_role", "id": role, "purpose": role} for role in ("clutter", "equipment_stock", "floor")
        ] + [
            {"type": "item_group", "id": "missing"},
            {"type": "item_group", "id": "additive"},
            {"type": "item_group", "id": "additive",
             "//design": {"roles": [], "activities": [], "placement": "internal"}},
            {"type": "item_group", "id": "incidental_reward",
             "//design": {"roles": ["clutter"], "activities": [], "placement": "normal",
                          "terrain_roles": ["floor"], "reward_tier": "useful"}},
            {"type": "item_group", "id": "component_target",
             "//design": {"roles": ["equipment_stock"], "activities": [], "placement": "component",
                          "terrain_roles": ["floor"]}},
        ])
        rows, _ = self.query("design", "validate", code=1)
        self.assertEqual({row["id"] for row in rows},
                         {"missing", "additive", "incidental_reward", "component_target"})

    def test_get_preserves_raw_data_and_reports_duplicates(self):
        rows, stderr = self.query("get", "--type", "trait", "--id", "alpha", "--id", "alias")
        self.assertEqual(len(rows), 2)
        self.assertEqual(rows[0]["definition"]["name"], {"str": 'Élan {"quoted"}'})
        self.assertIn("not unique", stderr)
        rows, stderr = self.query(
            "get", "--id", "beta", "--id", "base", "--id", "absent", code=3
        )
        self.assertEqual(len(rows), 2)
        self.assertIn("absent", stderr)

    def test_filter_and_projection(self):
        rows, _ = self.query(
            "find", "--type", "trait",
            "--where", "stats.enabled=true",
            "--where", "stats.points<0",
            "--where", "flags contains one",
            "--fields", "name.str,stats.points,missing",
        )
        self.assertEqual(
            [row["definition"] for row in rows],
            [{"name.str": 'Élan {"quoted"}', "stats.points": -2, "missing": None}],
        )

    def test_operators(self):
        for where, count in (
            ("stats.enabled!=true", 1),
            ("stats.points>=0", 1),
            ("stats.points>-3", 2),
            ("stats.points<=0", 2),
            ("stats.nullable exists", 1),
            ("stats.nullable=null", 1),
            ("stats.nullable missing", 2),
            ("flags contains on", 0),
            ("flags contains true", 1),
            ("name.str contains Élan", 1),
        ):
            with self.subTest(where=where):
                rows, _ = self.query("count", "--type", "trait", "--where", where)
                self.assertEqual(rows, [{"count": count}])

    def test_grouping_and_fields(self):
        rows, _ = self.query("count", "--type", "trait", "--group-by", "flags")
        self.assertCountEqual(
            [(type(row["value"]), row["value"], row["missing"], row["count"]) for row in rows],
            [(str, "one", False, 1), (str, "two", False, 2),
             (bool, True, False, 1), (int, 1, False, 1), (type(None), None, True, 1)],
        )
        rows, _ = self.query("fields", "--type", "trait")
        self.assertIn(
            {"field": "flags", "present": 2, "total": 3, "value_types": ["array"]},
            rows,
        )

    def test_pagination_and_jsonl(self):
        args = ("list", "--type", "trait")
        rows, stderr = self.query(*args, "--limit", "1", "--offset", "1")
        self.assertEqual(rows[0]["definition"]["id"], "beta")
        self.assertIn("Showing 1 of 3 matches.", stderr)
        result = self.invoke(*args, "--path", ".", "--limit", "0", "--format", "jsonl")
        self.assertEqual(len([json.loads(line) for line in result.stdout.splitlines()]), 3)
        self.assertEqual(result.stderr, "")
        self.invoke(*args, "--limit", "-1", code=2)

    def test_default_limit(self):
        path = self.write(
            "many.json", [{"type": "trait", "id": str(i)} for i in range(101)]
        )
        rows, stderr = self.query("list", "--type", "trait", scope=path.name)
        self.assertEqual(len(rows), 100)
        self.assertIn("Showing 100 of 101 matches.", stderr)

    def test_table_name_variants(self):
        path = self.write(
            "names.json",
            {
                "type": "trait",
                "id": "display",
                "name": {"male": {"str_sp": "Actor"}, "female": {"str": "Actress"}},
            },
        )
        result = self.invoke("list", "--type", "trait", "--path", path.name)
        self.assertIn("male: Actor / female: Actress", result.stdout)

    def test_reference_paths_and_exact_matching(self):
        rows, _ = self.query("refs", "--id", "target")
        self.assertEqual([row["path"] for row in rows], ["direct", 'nested["weird.key"][0]'])
        self.assertTrue(
            all(row["type"] == "trait" and row["id"] == ["alpha", "alias"] for row in rows)
        )
        rows, _ = self.query("refs", "--id", "alpha")
        self.assertEqual([row["path"] for row in rows], ['nested["weird.key"][2]'])
        rows, _ = self.query("refs", "--id", "target", "--include-primary")
        self.assertEqual(rows[-1]["path"], "id")
        self.query("refs", "--id", "targ", code=3)

    def test_inheritance(self):
        self.write(
            "inheritance.json",
            [
                {
                    "type": "trait",
                    "id": "child",
                    "copy-from": "middle",
                    "extend": {"flags": ["X"]},
                },
                {"type": "trait", "id": "middle", "copy-from": "base"},
                {"type": "trait", "id": "missing", "copy-from": "unknown"},
                {"type": "trait", "id": "ambiguous", "copy-from": "alpha"},
                {"type": "trait", "id": "cycle", "copy-from": "cycle2"},
                {"type": "trait", "id": "cycle2", "copy-from": "cycle"},
                {"type": "other", "id": "base"},
            ],
        )
        rows, _ = self.query(
            "inheritance", "--type", "trait", "--id", "child", "--id", "missing",
            "--id", "ambiguous", "--id", "cycle",
        )
        self.assertEqual(
            [level["id"] for level in rows[0]["chain"]], ["child", "middle", "base"]
        )
        self.assertTrue(rows[0]["chain"][-1]["abstract"])
        self.assertEqual(rows[0]["chain"][0]["directives"], {"extend": {"flags": ["X"]}})
        self.assertEqual(
            [row["issue"] for row in rows[1:]],
            ["missing parent", "ambiguous parent", "inheritance cycle"],
        )
        self.assertEqual(len(rows[2]["candidates"]), 2)

    def test_validate_and_loading_failures(self):
        rows, _ = self.query("validate")
        self.assertEqual(rows, [{"files": 2, "failed": 0}])
        (self.root / "bad.json").write_text("[\n  {oops}\n]", encoding="utf-8")
        rows, stderr = self.query("validate", code=1)
        self.assertEqual(rows, [{"files": 3, "failed": 1}])
        self.assertIn("bad.json:2:4:", stderr)
        result = self.invoke("types", "--path", ".", "--format", "json", code=1)
        self.assertEqual(result.stdout, "")
        self.assertIn("bad.json:2:4:", result.stderr)
        self.invoke("validate", "--path", "nonexistent", code=1)
        (self.root / "bad.json").write_text("[NaN]", encoding="utf-8")
        _, stderr = self.query("validate", scope="bad.json", code=1)
        self.assertIn("bad.json: NaN is not a JSON value", stderr)


    def test_location_traces_registered_floors_and_layout_dependencies(self):
        self.write("location.json", [
            {"type": "overmap_terrain", "abstract": "base", "flags": ["NO_ROTATE"],
             "land_use": "industrial"},
            {"type": "overmap_terrain", "id": ["workshop", "workshop_roof"], "copy-from": "base"},
            {"type": "city_building", "id": "workshop", "overmaps": [
                {"overmap": "workshop", "point": [0, 0, 0]},
                {"overmap": "workshop_roof", "point": [0, 0, 1]},
            ]},
            {"type": "region_settings", "id": "default",
             "city": {"families": {"workshops": {"weight": 3, "urban_weight": 4}},
                      "catalog": {"workshop": {"family": "workshops", "urban_only": True,
                                               "preferences": ["service_sites"]}}}},
            {"type": "mapgen", "method": "json", "om_terrain": "workshop",
             "object": {"palettes": ["outer"], "place_nested": [
                 {"chunks": [["room", 2], ["null", 1]]},
             ]}},
            {"type": "mapgen", "method": "json", "om_terrain": "workshop_roof", "object": {}},
            {"type": "mapgen", "method": "json", "nested_mapgen_id": "room", "object": {
                "place_monsters": [{"monster": "encounter"}],
                "place_vehicles": [{"vehicle": {"distribution": [["fleet", 2], ["van", 1]]}}],
            }},
            {"type": "palette", "id": "outer", "palettes": ["inner"]},
            {"type": "palette", "id": "inner", "mapping": {"a": {"items": {"item": "tools"}}}},
            {"type": "item_group", "id": "tools"},
            {"type": "monstergroup", "name": "encounter"},
            {"type": "vehicle_group", "id": "fleet", "vehicles": [["van", 1]]},
            {"type": "vehicle", "id": "van"},
        ])
        result = self.invoke("location", "trace", "workshop_roof", "--path", ".", "--json")
        row, = json.loads(result.stdout)
        self.assertEqual(row["registration"]["status"], "registered")
        route, = row["registration"]["paths"]
        self.assertEqual((route["region"], route["weight"], route["urban_weight"]), ("default", 0, 4))
        self.assertEqual(route["family"], "workshops")
        self.assertEqual(route["preferences"], ["service_sites"])
        terrain = next(node for node in row["definitions"] if node["type"] == "overmap_terrain"
                       and node["id"] == "workshop")
        self.assertEqual(terrain["declarations"][-1]["land_use"], "industrial")
        self.assertEqual(route["source"]["index"], 3)
        self.assertTrue(route["source"]["file"].endswith("/location.json"))
        edges = row["relationships"]
        self.assertEqual([edge["point"][2] for edge in edges if edge["kind"] == "tile"], [0, 1])
        for target_type, target_id in (
            ("nested_mapgen", "room"), ("palette", "inner"), ("item_group", "tools"),
            ("monstergroup", "encounter"), ("vehicle_group", "fleet"), ("vehicle", "van"),
        ):
            with self.subTest(target_id=target_id):
                self.assertIn({"type": target_type, "id": target_id}, [edge["to"] for edge in edges])
        self.assertEqual(row["findings"], [])

    def test_location_validation_separates_errors_and_heuristics(self):
        self.write("location.json", [
            {"type": "overmap_terrain", "id": ["a", "b", "roof"]},
            {"type": "overmap_special", "id": "broken", "occurrences": [1, 1],
             "overmaps": [
                 {"overmap": "a_north", "point": [0, 0, 0]},
                 {"overmap": "roof_north", "point": [0, 0, 2]},
                 {"overmap": "bogus_east", "point": [0, 0, 2]},
             ], "place_nested": [{"special": "missing_special", "point": [0, 0, 0]}]},
            {"type": "mapgen", "method": "json", "om_terrain": [["a", "b"]], "object": {
                "palettes": ["missing_palette"], "place_nested": [{"else_chunks": ["missing_room"]}],
                "place_monster": [{"group": "missing_encounter"}],
                "place_loot": [{"group": "missing_loot"}],
                "place_vehicles": [{"vehicle": "missing_vehicle"}],
            }},
        ])
        rows, _ = self.query("location", "validate", "broken", code=1)
        row, = rows
        self.assertEqual(
            {finding["target"]["id"] for finding in row["findings"] if "target" in finding},
            {"missing_palette", "missing_room", "missing_encounter", "missing_loot", "missing_vehicle"},
        )
        self.assertIn(("error", "invalid_nested_special"), {
            (finding["severity"], finding["code"]) for finding in row["findings"]
        })
        issues = {finding["code"]: finding["severity"] for finding in row["findings"]}
        self.assertEqual(issues["invalid_overmap_terrain"], "error")
        self.assertEqual(issues["duplicate_tile_point"], "error")
        self.assertEqual(issues["terrain_without_mapgen"], "warning")
        self.assertEqual(issues["incomplete_footprint"], "warning")
        self.assertEqual(issues["vertical_gap"], "warning")
        self.assertEqual(row["registration"]["status"], "possible")
        self.invoke("location", "trace", "broken", "--path", ".")
        self.invoke("location", "validate", "--all", "--path", ".", code=1)

    def test_location_audit_includes_unregistered_candidates_without_failing(self):
        self.write("location.json", [
            {"type": "overmap_terrain", "id": "scripted", "mapgen": [
                {"method": "builtin", "name": "example"},
            ]},
            {"type": "city_building", "id": "unused_structure", "overmaps": [
                {"overmap": "scripted_north", "point": [0, 0, 0]},
            ]},
            {"type": "mapgen", "method": "json", "om_terrain": "orphan_layout", "object": {}},
            {"type": "mapgen", "method": "json", "update_mapgen_id": "quest_update", "object": {}},
        ])
        result = self.invoke("location", "validate", "--all", "--path", ".", "--format", "jsonl")
        rows = [json.loads(line) for line in result.stdout.splitlines()]
        self.assertEqual([row["id"] for row in rows], ["orphan_layout", "unused_structure"])
        self.assertTrue(all(row["registration"]["status"] == "unregistered" for row in rows))
        self.assertIn("mapgen_without_terrain", [item["code"] for item in rows[0]["findings"]])
        self.assertIn("city_building_without_catalog_weight",
                      [item["code"] for item in rows[1]["findings"]])
        self.assertIn("no_static_placement_path", [
            item["code"] for item in rows[1]["findings"] if item["severity"] == "info"
        ])
        self.invoke("location", "validate", "unknown", "--path", ".", code=3)
        self.invoke("location", "validate", "scripted", "--all", "--path", ".", code=2)

    def test_location_lookup_finds_linear_mapgen_consumer_and_applies_baseline_flags(self):
        self.write("location.json", [
            {"type": "overmap_terrain", "id": "track", "flags": ["LINEAR"],
             "mapgen_end": [{"method": "builtin", "name": "example"}]},
            {"type": "overmap_special", "id": "child", "occurrences": [0, 0],
             "overmaps": [{"overmap": "track_end_north", "point": [0, 0, 0]}]},
            {"type": "overmap_special", "id": "parent", "occurrences": [1, 2], "overmaps": [],
             "flags": ["WILDERNESS"],
             "place_nested": [{"special": "child", "point": [0, 0, 0]}]},
            {"type": "overmap_special", "id": "allowed", "occurrences": [1, 2], "overmaps": [],
             "place_nested": [{"special": "child", "point": [0, 0, 0]}]},
            {"type": "region_settings", "id": "default",
             "overmap_feature_flag_settings": {"blacklist": ["WILDERNESS"]}},
        ])
        rows, _ = self.query("location", "trace", "track_end")
        row, = rows
        self.assertEqual((row["type"], row["id"]), ("mapgen", "track_end"))
        self.assertIn({"type": "overmap_terrain", "id": "track"}, [
            edge["from"] for edge in row["relationships"] if edge["kind"] == "terrain_mapgen"
        ])
        self.assertEqual([(item["id"], item["region"]) for item in row["registration"]["paths"]],
                         [("allowed", "default")])


if __name__ == "__main__":
    unittest.main()
