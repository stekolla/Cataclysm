"""Combine named Dusk sources, verifying ownership before the normal game packer runs."""

from pathlib import Path
import shutil
import sys

sys.path.insert(0, str(Path("scripts").resolve()))
from cata_json import read_json, write_json

base = Path(__file__).resolve().parent
foundation, dest = map(Path, sys.argv[1:3])
if dest.exists():
    raise SystemExit("Select an empty output path to prevent stale artwork.")
shutil.copytree(foundation, dest)
info = read_json(dest / "tile_info.json")
sheets = [
    ("town", "town/tiles", 32),
    ("wardrobe", "wardrobe/tiles", 32),
    ("loot", "loot/tiles", 32),
    ("supplies", "supplies/tiles", 32),
    ("creatures", "creatures/tiles", 32),
    ("wilds", "wilds/tiles", 32),
    ("canopy", "wilds/tall", 96),
    ("hazards", "hazards/tiles", 32),
    ("motors", "motors/tiles", 32),
]
aliases = {
    "t_floor": ["t_floor_noroof", "t_floor_olight"],
    "t_concrete": ["t_strconc_floor", "t_strconc_floor_no_roof"],
    "t_door_metal_c": [
        "t_door_metal_locked",
        "t_door_metal_interior_locked",
        "t_door_metal_pickable",
    ],
    "t_door_metal_o": ["t_door_metal_locked_o", "t_door_metal_o_peep"],
    "t_door_locked_peep": ["t_door_c_peep"],
    "t_door_o": ["t_door_o_peep"],
    "t_door_b": ["t_door_b_peep"],
    "t_wall_glass": ["t_wall_glass_alarm"],
    "corpse": ["corpse_generic_human", "corpse_generic_male", "corpse_generic_female"],
}


def keys(entry):
    return entry["id"] if isinstance(entry["id"], list) else [entry["id"]]


def sprites(node):
    if isinstance(node, str):
        yield node
    if isinstance(node, list):
        for e in node:
            yield from sprites(e)
    if isinstance(node, dict):
        for k in ["fg", "bg", "sprite", "masks", "additional_tiles"]:
            if k in node:
                yield from sprites(node[k])


for f in dest.glob("pngs_*/entries.json"):
    entries = read_json(f)
    for e in entries:
        first = keys(e)[0]
        if first in aliases:
            e["id"] = keys(e) + aliases.pop(first)
    write_json(f, entries)
assert not aliases, aliases
owned = {p.stem for p in dest.glob("pngs_*/*.png")}
for name, sub, edge in sheets:
    folder = dest / f"pngs_{name}_{edge}x{edge}"
    folder.mkdir()
    directory = base / sub
    entries = read_json(directory / "entries.json")
    write_json(folder / "entries.json", entries)
    local = set()
    for stem in set(sprites(entries)):
        art = directory / (stem + ".png")
        if not art.exists():
            assert stem in owned, (name, stem)
            continue
        assert stem not in owned, (name, stem)
        local.add(stem)
        shutil.copyfile(art, folder / art.name)
    owned.update(local)
    opts = (
        {"sprites_across": 16}
        if edge == 32
        else {
            "sprites_across": 4,
            "sprite_width": 96,
            "sprite_height": 96,
            "sprite_offset_x": -32,
            "sprite_offset_y": -64,
        }
    )
    info.append({name + ".png": opts})
    print(name, len(local), "PNGs", sum(len(keys(e)) for e in entries), "IDs")
write_json(dest / "tile_info.json", info)
all_ids = {}
for f in dest.glob("pngs_*/entries.json"):
    for entry in read_json(f):
        for k in keys(entry):
            assert k not in all_ids, (k, f, all_ids.get(k))
            all_ids[k] = f
print("All sheets", len(owned), "PNGs", len(all_ids), "IDs")
