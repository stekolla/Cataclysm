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
        temporary = TemporaryDirectory()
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
        self.assertEqual(
            rows[-1]["source"],
            {"file": str(self.root / "nested/default.json"), "index": 0},
        )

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


if __name__ == "__main__":
    unittest.main()
