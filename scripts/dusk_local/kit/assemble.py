"""Join original Dusk art to the named sprites from the everyday release."""

import sys
from pathlib import Path
import shutil

sys.path.insert(0, str(Path("scripts").resolve()))
from cata_json import read_json, write_json
from PIL import Image

base = Path(__file__).resolve().parent
source = Path(sys.argv[1])
shutil.copytree(base / "everyday", source)
info = read_json(source / "tile_info.json")
seen = set()
owners = {}
batches = [
    "edge",
    "tools",
    "gear",
    "salvage",
    "library",
    "apparel",
    "arsenal",
    "pantry",
    "display",
]


def names(e):
    return e["id"] if isinstance(e["id"], list) else [e["id"]]


def register(folder, entries):
    for entry in entries:
        for key in names(entry):
            if key in seen:
                raise ValueError(f"ID already owned: {key}")
            seen.add(key)
    for path in folder.glob("*.png"):
        if path.stem in owners:
            raise ValueError(f"Sprite name already owned: {path.stem}")
        owners[path.stem] = path


# Keep the release indices. Liquid ID art appears on the ground after a spill.
corrections = base / "pantry" / "corrections"
replacement = {
    "water": "dusk_water",
    "water_clean": "loot_clean_water",
    "disinfectant": "loot_antiseptic",
}
for folder in sorted(source.glob("pngs_*")):
    entry_file = folder / "entries.json"
    entries = read_json(entry_file)
    for entry in entries:
        if "disinfectant" in names(entry):
            assert set(names(entry)) == {"disinfectant", "chem_hydrogen_peroxide"}
            entry["id"] = "disinfectant"
            write_json(entry_file, entries)
        key = names(entry)[0]
        if key in replacement:
            assert replacement[key] == entry["fg"]
            shutil.copyfile(
                corrections / f"pantry_{key}.png",
                folder / (replacement.pop(key) + ".png"),
            )
    register(folder, entries)
assert not replacement
assert seen | {"chem_hydrogen_peroxide"} == set(read_json(base / "stock.json"))

wardrobe = {}
for path in sorted((source / "pngs_wardrobe_32x32").glob("*.png")):
    with Image.open(path) as image:
        wardrobe[image.convert("RGBA").tobytes()] = path.stem
for group in batches:
    folder = source / f"pngs_{group}_32x32"
    folder.mkdir()
    original = base / group / "tiles"
    entries = read_json(original / "entries.json")
    if group == "pantry":
        entries.extend(
            e
            for e in read_json(corrections / "entries.json")
            if "chem_hydrogen_peroxide" in names(e)
        )
    unique = {}
    for e in entries:
        assert set(e) <= {"id", "fg", "rotates", "bg"} and not e.get("rotates")
        image = e["fg"] + ".png"
        path = (
            corrections if e["fg"] == "pantry_chem_hydrogen_peroxide" else original
        ) / image
        with Image.open(path) as raw:
            rgba = raw.convert("RGBA")
            assert rgba.size == (32, 32) and rgba.getbbox(), path
            fingerprint = rgba.tobytes()
        if group == "apparel" and fingerprint in wardrobe:
            e["fg"] = wardrobe[fingerprint]
        elif fingerprint in unique:
            e["fg"] = unique[fingerprint]
        else:
            shutil.copyfile(path, folder / image)
            unique[fingerprint] = e["fg"]
    write_json(folder / "entries.json", entries)
    register(folder, entries)
    info.append({group + ".png": {"sprites_across": 16}})
    print(group, len(unique), "images", sum(len(names(e)) for e in entries), "keys")
write_json(source / "tile_info.json", info)
print(len(seen), "keys", len(owners), "referenced images and masks")
