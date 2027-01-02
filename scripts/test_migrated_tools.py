"""Regression fixtures for the Python tooling."""

import importlib.util
import json
import subprocess
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from cata_json import read_json, write_json
from PIL import Image
from tileset_missing_items import render, report

SCRIPTS = Path(__file__).resolve().parent


def load_script(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class MigratedToolsTests(unittest.TestCase):
    def test_aside_conversion(self):
        """Check the existing Starlight caution fixture against its expected Markdown."""
        directory = SCRIPTS / "aside_to_gfm"
        converter = load_script(directory / "main.py")
        self.assertEqual(
            converter.aside_to_gfm((directory / "given.md").read_text()),
            (directory / "expected.md").read_text(),
        )

    def test_affected_files(self):
        """Follow quoted includes from a changed header and use the destination of a rename."""
        with TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "src"
            source.mkdir()
            header = source / "common header.h"
            header.write_text("#pragma once\n")
            (source / "reader.cpp").write_text('#include "common header.h"\n')
            (source / "old.cpp").write_text("int value = 42;\n")

            def git(*args):
                subprocess.run(["git", *args], cwd=root, check=True)

            git("init", "--quiet")
            git("config", "user.email", "tool-tests@example.invalid")
            git("config", "user.name", "Tool Tests")
            git("config", "commit.gpgsign", "false")
            git("config", "core.hooksPath", str(root / "no-hooks"))
            git("add", ".")
            git("commit", "--quiet", "-m", "fixture")
            header.write_text("#pragma once\n#define FIXTURE 1\n")
            git("mv", "src/old.cpp", "src/renamed file.cpp")
            git("add", ".")
            git("commit", "--quiet", "-m", "changes")
            output = root / "affected"
            subprocess.run(
                [
                    sys.executable,
                    SCRIPTS / "affected_files.py",
                    "--base",
                    "HEAD^",
                    "--output",
                    output,
                ],
                cwd=root,
                check=True,
                stdout=subprocess.DEVNULL,
            )
            self.assertEqual(
                output.read_text().splitlines(),
                ["src/renamed file.cpp", "src/reader.cpp"],
            )

    def test_missing_sprite_report(self):
        """Distinguish direct, variant, inherited, and missing sprites in each report format."""
        with TemporaryDirectory() as temp:
            root = Path(temp)
            tiles = root / "tile_config.json"
            items = root / "items.json"
            write_json(
                tiles,
                {
                    "tiles-new": [
                        {
                            "tiles": [
                                {
                                    "id": "direct",
                                    "additional_tiles": [
                                        {"id": "overlay_wielded_variant_on"}
                                    ],
                                }
                            ]
                        }
                    ]
                },
            )
            write_json(
                items,
                [
                    {"type": "TOOL", "id": "direct"},
                    {"type": "TOOL", "id": "variant"},
                    {"type": "TOOL", "id": "fallback", "copy-from": "template"},
                    {"type": "TOOL", "abstract": "template", "looks_like": "variant"},
                    {"type": "TOOL", "id": "absent"},
                    {"type": "TOOL", "id": "fake", "copy-from": "fake_item"},
                    {"type": "TOOL", "abstract": "fake_item"},
                ],
            )
            counts, rows = report([str(tiles)], [str(items)])
            self.assertEqual(list(counts.values()), [4, 1, 1, 1, 1])
            self.assertEqual(
                rows["looks_like_only"][0]["chain"], ["fallback", "variant"]
            )
            for output_format in ("md", "text"):
                self.assertIn(
                    "fallback -> variant",
                    render([], [], counts, rows, output_format, 0, True),
                )
            hidden = json.loads(render([], [], counts, rows, "json", 0, False))
            self.assertEqual(
                hidden["looks_like_only"],
                {"total": 1, "shown": 0, "hidden": 1, "entries": []},
            )

    def test_legacy_units(self):
        """Convert relative vehicle units and nested sounds without changing unrelated values."""
        with TemporaryDirectory() as temp:
            data = Path(temp) / "vehicle.json"
            write_json(
                data,
                [
                    {
                        "type": "vehicle_part",
                        "storage": 100,
                        "relative": {
                            "weight": 500,
                            "volume": -2,
                            "barrel_volume": -2,
                            "price": 5000,
                        },
                        "workbench": {"mass": 1000, "volume": 1000},
                        "bash": {"sound_vol": 2, "sound_fail_vol": "80 dB"},
                    }
                ],
            )
            command = [
                sys.executable,
                SCRIPTS / "migrations/3312.migrate_legacy_unit.py",
                "--paths",
                data,
            ]
            subprocess.run(command, check=True)
            actual = read_json(data)
            self.assertEqual(
                actual,
                [
                    {
                        "type": "vehicle_part",
                        "storage": "25 L",
                        "relative": {
                            "weight": "500 g",
                            "volume": "-500 ml",
                            "barrel_volume": "-500 ml",
                            "price": "50 USD",
                        },
                        "workbench": {"mass": "1 kg", "volume": "250 L"},
                        "bash": {"sound_vol": "26 dB", "sound_fail_vol": "80 dB"},
                    }
                ],
            )
            before = data.read_bytes()
            subprocess.run(command, check=True)
            self.assertEqual(data.read_bytes(), before)

    def test_legacy_item_migrations(self):
        """Apply the legacy reach, battery, and harvest changes to isolated data files."""
        with TemporaryDirectory() as temp:
            data = Path(temp) / "items.json"
            write_json(
                data,
                [
                    {"type": "GENERIC", "id": "spear", "flags": ["SPEAR"]},
                    {
                        "type": "GENERIC",
                        "id": "pike",
                        "flags": ["SPEAR", "REACH_ATTACK"],
                    },
                    {
                        "type": "TOOL_ARMOR",
                        "ammo": "battery",
                        "max_charges": 500,
                        "use_action": {"type": "transform", "need_charges": 1},
                    },
                    {"type": "GUN", "ups_charges": 10},
                    {
                        "type": "harvest",
                        "entries": [{"drop": "spider", "flags": ["FILTHY"]}],
                    },
                    {
                        "type": "TOOL",
                        "flags": ["FILTHY", "NO_REPAIR"],
                        "squeamish_penalty": 1,
                        "use_action": {
                            "type": "unpack",
                            "filthy_volume_threshold": "10 L",
                        },
                    },
                ],
            )
            for name, options in (
                ("4214.spear_stab", ["--paths"]),
                ("5259.migrate_energy", []),
                ("6363.remove_filthy", []),
            ):
                subprocess.run(
                    [sys.executable, SCRIPTS / f"migrations/{name}.py", *options, data],
                    check=True,
                )
            spear, pike, battery, gun, harvest, tool = read_json(data)
            self.assertEqual(spear["flags"], ["STAB"])
            self.assertEqual(pike["flags"], ["SPEAR", "REACH_ATTACK", "STAB"])
            self.assertEqual(
                battery,
                {
                    "type": "TOOL_ARMOR",
                    "max_power": "500 kJ",
                    "use_action": {"type": "transform", "need_power": "1 kJ"},
                },
            )
            self.assertEqual(gun["power_draw"], "10 kJ")
            self.assertEqual(harvest["entries"][0]["flags"], [])
            self.assertEqual(
                tool,
                {
                    "type": "TOOL",
                    "flags": ["NO_REPAIR"],
                    "use_action": {"type": "unpack"},
                },
            )

    def test_ground_material_resolution(self):
        """A per-neighbor override must leave the other family rules intact."""
        rules = load_script(SCRIPTS / "dusk_local/ground_materials.py")
        rules.ISOLATED_FAMILIES = {"enclosed"}
        rules.FAMILIES = {"surface": {"a": "soft", "b": "soft"}, "enclosed": {}}
        rules.FAMILY_SURFACES = {"surface": {"reach": 7, "detail": "grass"}}
        common = {"family": "surface", "rgb": (1, 2, 3)}
        rules.MATERIALS = {
            "a": dict(common, order=0, prefixes=("t_one_",), edges={"b": "cut"}, reach=3),
            "b": dict(common, order=1, terrain=("t_two",)),
        }
        first, second = rules.resolve()
        self.assertEqual(first["edges"], {"a": "soft", "b": "cut"})
        self.assertEqual(second["edges"], {"a": "soft", "b": "soft"})
        self.assertEqual((first["reach"], second["reach"]), (3, 7))
        self.assertEqual(first["detail"], "grass")
        self.assertEqual(second["dark"], common["rgb"])
        rules.MATERIALS["a"]["tones"] = "010203 040506 070809 0a0b0c 0d0e0f"
        first, second = rules.resolve()
        self.assertEqual(first["rgb"], (7, 8, 9))
        self.assertEqual(first["accent"], first["light"])
        self.assertEqual(second["rgb"], common["rgb"])
        rules.MATERIALS["b"]["family"] = "enclosed"
        first, second = rules.resolve()
        self.assertNotEqual(first["group"], second["group"])
        for invalid in (
            {"terrain": ("t_one_variant",)},
            {"order": 0},
            {"order": 3},
            {"edges": {"unknown": "cut"}},
            {"edges": {"a": "unknown"}},
            {"rgb": (256, 0, 0)},
            {"reach": -1},
            {"reach": 12},
            {"detail": "unknown"},
            {"tones": "010203 040506"},
            {"light": (0, 0, 256)},
        ):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                rules.MATERIALS["b"] = dict(common, order=1, terrain=("t_two",)) | invalid
                rules.resolve()

    def test_furniture_surface_views(self):
        """Keep absent faces distinct from inherited or duplicate surfaces."""
        rules = load_script(SCRIPTS / "dusk_local/item_surfaces.py")
        front = (16, 14, 18, 2, 22)
        views = (front, (), (), ())
        profile = (("f_fixture", "f_fixture_on"), 1000, views)
        rules.PROFILES = [profile]
        self.assertEqual(rules.resolve()[0]["views"], views)
        for invalid in (
            [profile, profile],
            [(("f_fixture",), 1000, views[:3])],
            [(("f_fixture",), 1000, ((1, 14, 20, 2, 24), (), (), ()))],
            [(("f_fixture",), 1000, ((16, 14, 20, 4, 24), (), (), ()))],
            [(("f_fixture",), 1000, ((16, 14, 20, 2, 12), (), (), ()))],
        ):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                rules.PROFILES = invalid
                rules.resolve()

    def test_sprite_layers(self):
        """Imported bases retain alpha, palette changes and explicit cutouts."""
        from sprite_layers import CLEAR, CUT, restore

        red = (255, 0, 0, 255)
        translucent = (30, 50, 80, 127)
        source = Image.new("RGBA", (4, 1), red)
        source.putpixel((1, 0), translucent)
        shared = {}
        restore(source, source.size, 6, {"exports": [6], "variants": []}, shared)
        sheet = Image.new("RGBA", (8, 1), red)
        sheet.paste(CLEAR, (4, 0, 8, 1))
        sheet.putpixel((6, 0), CUT)
        sheet.putpixel((7, 0), translucent)
        layers = {"palettes": [[0xff0000, 0x112233]], "variants": [[6, 8, 0]], "exports": []}
        restore(sheet, source.size, 7, layers, shared)
        self.assertEqual(
            list(sheet.get_flattened_data()),
            [red] * 4 + [(17, 34, 51, 255), translucent, CLEAR, translucent],
        )

    def test_tileset_pixels(self):
        """Round-trip transparent and opaque sprites and their tint masks."""
        with TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "source"
            packed = root / "packed"
            images = source / "pngs_main_2x2/images0"
            images.mkdir(parents=True)
            (source / "tileset.txt").write_text("JSON: tile_config.json\n")
            write_json(
                source / "tile_info.json",
                [
                    {"width": 2, "height": 2},
                    {"main.png": {"sprites_across": 2}},
                    {"fallback.png": {"fallback": True}},
                ],
            )
            colors = {"alpha": (220, 100, 11, 127), "beta": (10, 20, 30, 255)}
            for name, color in colors.items():
                Image.new("RGBA", (2, 2), color).save(images / f"{name}.png")
            mask_color = (200, 50, 120, 255)
            Image.new("RGBA", (2, 2), mask_color).save(images / "paint.png")
            write_json(
                images / "entries.json",
                [
                    {"id": "alpha", "fg": "alpha"},
                    {
                        "id": "beta",
                        "fg": "beta",
                        "multitile": True,
                        "additional_tiles": [
                            {
                                "id": "broken",
                                "fg": "beta",
                                "masks": [{"type": "tint", "fg": "paint"}],
                            }
                        ],
                    },
                ],
            )
            command = [sys.executable, SCRIPTS / "tileset.py"]
            subprocess.run(
                [*command, "--pack", "--only-json", source, packed], check=True
            )
            self.assertFalse((packed / "main.png").exists())
            subprocess.run([*command, "--pack", source, packed], check=True)
            sheet = read_json(packed / "tile_config.json")["tiles-new"][0]
            sprites = {tile["id"]: tile["fg"] for tile in sheet["tiles"]}
            beta = next(tile for tile in sheet["tiles"] if tile["id"] == "beta")
            mask = beta["additional_tiles"][0]["masks"][0]["fg"]
            with Image.open(packed / "main.png") as atlas:
                row, column = divmod(mask, 2)
                self.assertEqual(atlas.getpixel((column * 2, row * 2)), mask_color)
                for name, color in colors.items():
                    row, column = divmod(sprites[name], 2)
                    self.assertEqual(atlas.getpixel((column * 2, row * 2)), color)
            subprocess.run(
                [*command, "--pack", "--palette-copies", source, packed], check=True
            )
            with Image.open(packed / "main.png8") as palette:
                self.assertEqual(palette.mode, "P")
                for name, color in colors.items():
                    row, column = divmod(sprites[name], 2)
                    self.assertEqual(
                        palette.convert("RGBA").getpixel((column * 2, row * 2)), color
                    )
            (packed / "tileset.txt").write_text("JSON: tile_config.json\n")
            Image.new("RGBA", (2, 2)).save(packed / "fallback.png")
            subprocess.run([*command, "--unpack", packed], check=True)
            (entry,) = packed.glob("pngs_main_*/*/beta_0.json")
            (mask_name,) = read_json(entry)["additional_tiles"][0]["masks"][0]["fg"]
            (sprite,) = packed.glob(f"pngs_main_*/*/{mask_name}.png")
            with Image.open(sprite) as image:
                self.assertEqual(image.tobytes(), bytes(mask_color) * 4)
            for name, color in colors.items():
                (sprite,) = packed.glob(f"pngs_main_*/*/{sprites[name]}_{name}_*.png")
                with Image.open(sprite) as image:
                    self.assertEqual(image.tobytes(), bytes(color) * 4)


if __name__ == "__main__":
    unittest.main()
