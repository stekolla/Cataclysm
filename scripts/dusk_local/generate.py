"""Rebuild Dusk's named local sprites in isolation, then pack them in stable order."""

import argparse
import components
import pride
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PACK = ROOT / "gfx/cataclysm_dusk"
sys.path.insert(0, str(HERE.parent))
from cata_json import read_json, write_json
import composition
import nature
import structures
import camps
import fixtures
import transitions
import excavations
import finishes
import site_details
import construction_materials
import facings
import ground_materials
import item_surfaces
from layers import SHEETS, append_sheets


def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)


def index_previous(stage, source):
    records = {}
    for path in sorted(source.glob("pngs_*/entries.json")):
        for tile in read_json(path):
            ids = tile["id"]
            for key in ids if isinstance(ids, list) else [ids]:
                if key in records:
                    raise ValueError(f"Duplicate sprite {key}")
                records[key] = [f"base/{path.parent.name}", tile]
    write_json(stage / "stock.json", sorted(records))
    if stage.name == "finish":
        write_json(stage / "index.json", records)


def assemble(work):
    shutil.copyfile(HERE / "vehicle_art.mjs", work / "vehicle_art.mjs")
    for name in ("foundations", "everyday", "kit", "field", "rare", "finish"):
        shutil.copytree(HERE / name, work / name)
    first = work / "foundations"
    shutil.copyfile(HERE / "tileset.txt", first / "tileset.txt")
    run("node", first / "dusk-state-study/generate.mjs")
    for script in sorted(first.glob("dusk-build/*/generate.mjs")):
        run("node", script)
    run("node", first / "dusk-build/detail.mjs")
    run(sys.executable, "-B", first / "assemble.py", work / "foundation")
    for name, previous, output in [
        ("everyday", "foundation", "kit/everyday"),
        ("kit", "kit/everyday", "field/equipment"),
        ("field", "field/equipment", "rare/field"),
        ("rare", "rare/field", "finish/base"),
        ("finish", "finish/base", "source"),
    ]:
        stage = work / name
        index_previous(stage, work / previous)
        for script in sorted(stage.glob("*/generate.mjs")):
            run("node", script)
        if name in SHEETS:
            append_sheets(stage, work / previous, work / output)
            continue
        inputs = [work / previous] if name == "everyday" else []
        run(sys.executable, "-B", stage / "assemble.py", *inputs, work / output)
    source = work / "source"
    info = read_json(source / "tile_info.json")
    for module in [components, pride, transitions]:
        name = module.__name__
        folder = source / f"pngs_{name}_32x32"
        folder.mkdir()
        write_json(folder / "entries.json", module.draw(folder))
        info.append(
            {name + ".png": {"sprites_across": 48 if module is transitions else 16}}
        )
    write_json(source / "tile_info.json", info)
    for family in (
        nature, structures, camps, fixtures, excavations, finishes,
        site_details, construction_materials, facings,
    ):
        family.apply(source)
    return source


def pack_characters(work, packed, config):
    """Pack the paper doll sheets and their palette and grip definitions."""
    folder = work / "paper"
    folder.mkdir()
    run("node", HERE / "paper_doll.cjs", folder)
    manifest = read_json(folder / "manifest.json")
    for sheet in manifest["sheets"]:
        filename = sheet["file"]
        shutil.copyfile(folder / filename, packed / filename)
    config["paper_doll"] = manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--install", action="store_true")
    args = parser.parse_args()
    materials = ground_materials.resolve()
    (ROOT / "out").mkdir(exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="dusk-local-", dir=ROOT / "out"))
    print(work, flush=True)
    source = assemble(work)
    packed = work / "packed"
    packed.mkdir()
    run(sys.executable, "-B", "scripts/tileset.py", "--pack", source, packed)
    for name in ("fallback.png", "tileset.txt"):
        shutil.copyfile(source / name, packed / name)
    config_path = packed / "tile_config.json"
    config = read_json(config_path)
    config["ground_materials"] = materials
    config["furniture_surfaces"] = item_surfaces.resolve()
    transitions.add_packed_masks(config)
    composition.pack(packed, config)
    pack_characters(work, packed, config)
    write_json(config_path, config)
    run("build-scripts/fmt.sh", "json", config_path)
    if args.install:
        for path in packed.iterdir():
            shutil.copyfile(path, PACK / path.name)
    print(work)


if __name__ == "__main__":
    main()
