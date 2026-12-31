import json
from pathlib import Path
import tempfile
import unittest

import artifact_identity as identity


class ArtifactIdentityTest(unittest.TestCase):
    def setUp(self):
        scratch = identity.ROOT / "out"
        scratch.mkdir(exist_ok=True)
        directory = tempfile.TemporaryDirectory(dir=scratch)
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.build = self.root / "out/build"
        self.put(identity.LAYOUT, json.dumps({
            "mounts": {"data": ["data@/data"], "graphics": ["gfx/tiles@/gfx/tiles"]},
            "visual_roots": ["data/font", "gfx/tiles"],
        }))
        for name in identity.HARNESS_REQUIRED:
            self.put(name, "original")
        self.put("src/engine.cpp", "engine")
        self.put("tests/tools/game_inspect.cpp", "inspector")
        self.put("data/json/monster.json", "{}")
        self.put("gfx/tiles/tileset.png", "pixels")
        for preset in ("linux-tests", "wasm-tiles"):
            directory = self.build / preset
            selected = identity.for_preset(preset)
            previous = identity.file_signatures(directory, selected)
            for name in previous:
                self.put(f"out/build/{preset}/{name}", "artifact")
            self.put(f"out/build/{preset}/CMakeCache.txt", "CMAKE_BUILD_TYPE:STRING=Release\n")
            identity.record_build(self.root, directory, preset, identity.fingerprints(self.root, selected),
                                  previous, set(identity.NINJA_OUTPUT.values()), "abc123")

    def put(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def status(self):
        return identity.status(self.root, self.build)

    def test_input_changes_are_scoped_and_untracked_files_count(self):
        baseline = self.status()
        self.assertEqual({report["status"] for report in baseline.values()}, {"CURRENT"})
        self.put("docs/guide.md", "changed")
        self.put("data/json/guide.md", "changed")
        self.put("data/.DS_Store", "local cache")
        self.assertEqual(self.status(), baseline)

        for path, affected in (
                ("data/json/monster.json", {"game_data"}),
                ("gfx/tiles/tileset.png", {"visual_assets"}),
                ("tests/tools/game_inspect.cpp", {"native_inspector"}),
                ("src/untracked_engine.cpp", {"native_inspector", "wasm_engine"}),
                ("build-data/web/storage.js", {"browser_player"}),
                ("build-data/web/dusk.js", {"browser_player"}),
                ("scripts/browser-harness.mjs", {"browser_harness"}),
        ):
            with self.subTest(path=path):
                file = self.root / path
                previous = file.read_bytes() if file.is_file() else None
                self.put(path, "changed")
                result = self.status()
                self.assertEqual({
                    name for name, report in result.items()
                    if report["input_fingerprint"] != baseline[name]["input_fingerprint"]
                }, affected)
                self.assertEqual({
                    name for name, report in result.items() if report["status"] == "STALE"
                }, affected - {"browser_harness"})
                if previous is None:
                    file.unlink()
                else:
                    file.write_bytes(previous)

    def test_does_not_claim_unverified_or_missing_artifacts(self):
        directory = self.build / "linux-tests"
        identity.receipt_path(directory, "native_inspector").unlink()
        self.assertEqual(self.status()["native_inspector"]["status"], "UNKNOWN")
        (directory / "tests/cata_inspect").unlink()
        self.assertEqual(self.status()["native_inspector"]["status"], "MISSING")
        self.put("out/build/wasm-tiles/web/cataclysm-tiles.wasm", "externally replaced")
        self.assertEqual(self.status()["wasm_engine"]["status"], "UNKNOWN")

    def test_receipts_require_actual_build_and_stable_inputs(self):
        directory = self.build / "linux-tests"
        names = ("native_inspector",)
        sources = identity.fingerprints(self.root, names)
        previous = identity.file_signatures(directory, names)
        self.put("src/engine.cpp", "different")
        identity.record_build(self.root, directory, "linux-tests", sources, previous, set(), "def456")
        self.assertEqual(self.status()["native_inspector"]["status"], "STALE")

        self.put("out/build/linux-tests/tests/cata_inspect", "different worker")
        changed = {"tests/cata_inspect"}
        identity.record_build(self.root, directory, "linux-tests", sources, previous, changed, "def456")
        self.assertEqual(self.status()["native_inspector"]["status"], "UNKNOWN")
        identity.record_build(self.root, directory, "linux-tests", identity.fingerprints(self.root, names),
                              previous, changed, "def456")
        result = self.status()["native_inspector"]
        self.assertEqual(result["status"], "CURRENT")
        self.assertEqual(result["manifest"]["git_revision"], "def456")

    def test_only_asset_refresh_recommended_for_stale_game_data(self):
        self.put("data/json/monster.json", '{"new": true}')
        self.assertEqual(identity.remediation(self.status()), [identity.ACTIONS["game_data"]])

    def test_refreshing_data_records_visual_assets_packaged_with_it(self):
        directory = self.build / "wasm-tiles"
        selected = identity.for_preset("wasm-tiles")
        self.put("data/font/example.ttf", "new font")
        before = identity.fingerprints(self.root, selected)
        previous = identity.file_signatures(directory, selected)
        data = identity.NINJA_OUTPUT["game_data"]
        self.put(f"out/build/wasm-tiles/{data}", "updated")
        identity.record_build(self.root, directory, "wasm-tiles", before, previous, {data}, "abc123")
        result = self.status()
        self.assertEqual(result["game_data"]["status"], "CURRENT")
        self.assertEqual(result["visual_assets"]["status"], "CURRENT")

    def test_selected_disk_artifacts_are_compared_with_loaded_bytes(self):
        before = self.status()
        loaded = {"loaded": before}
        self.put("out/build/wasm-tiles/web/cataclysm-tiles.wasm", "replaced")
        self.put("scripts/browser-harness.mjs", "changed")
        status = self.status()
        matches = identity.compare_loaded(status, loaded)["matches"]
        self.assertEqual({name for name, matches in matches.items() if matches is False},
                         {"browser_harness", "wasm_engine"})
        self.assertIn("Restart the browser session", identity.remediation(status, {"matches": matches})[-1])


if __name__ == "__main__":
    unittest.main()
