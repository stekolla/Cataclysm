"""Stage Dusk preview artwork as normal named files for the repository composer."""

import sys
import shutil
from pathlib import Path
from collections import defaultdict

sys.path.insert(0, str(Path("scripts").resolve()))
from cata_json import read_json, write_json

base = Path(__file__).resolve().parent / "dusk-build"
study = base.parent / "dusk-state-study/source"
output = Path(sys.argv[1]) if len(sys.argv) > 1 else base.parents[1] / "generated"
output.mkdir(exist_ok=True, parents=True)
groups = defaultdict(list)
ownership = {}
sprites = {}


def read_images(root):
    for f in root.glob("*.png"):
        assert f.stem not in sprites, f.name
        sprites[f.stem] = f


def ids(e):
    return e["id"] if isinstance(e["id"], list) else [e["id"]]


def add(group, entry):
    for name in ids(entry):
        assert name not in ownership, (name, group, ownership.get(name))
        ownership[name] = group
    groups[group].append(entry)


def references(x):
    if isinstance(x, str):
        yield x
    elif isinstance(x, list):
        for child in x:
            yield from references(child)
    elif isinstance(x, dict):
        for k in ("fg", "bg", "sprite", "additional_tiles", "masks"):
            if k in x:
                yield from references(x[k])


def child(entry, key, fg):
    entry["multitile"] = True
    entry.setdefault("additional_tiles", []).append({"id": key, "fg": fg})


def weight(src, numbers):
    for v, n in zip(src, numbers):
        v["weight"] = n


def set_bg(entry, bg):
    for part in [entry] + entry.get("additional_tiles", []):
        part["bg"] = bg


masks = read_json(base / "extra/masks.json")
for folder in ("landscape", "signals", "bases", "sites", "foes", "park", "stock"):
    d = base / folder / "tiles"
    read_images(d)
    for a in read_json(d / "entries.json"):
        k = ids(a)[0]
        if folder in ["landscape", "signals"]:
            group = folder
        elif k.startswith("unknown"):
            group = "fallbacks"
        elif k.startswith(("npc_", "player_", "overlay_", "mon_")):
            group = "actors"
        elif k.startswith("t_"):
            group = "structures"
        elif k.startswith("f_"):
            group = "fixtures"
        else:
            group = "items"
        if k == "f_bed":
            child(
                a,
                "corner",
                ["dusk_f_bed_00", "dusk_f_bed_02", "dusk_f_bed_03", "dusk_f_bed_01"],
            )
        if k == "f_bathtub":
            child(
                a,
                "end_piece",
                [
                    "vertical_f_bathtub_00",
                    "dusk_f_bathtub_00",
                    "vertical_f_bathtub_01",
                    "dusk_f_bathtub_01",
                ],
            )
        if k == "f_sofa":
            child(
                a,
                "end_piece",
                [
                    "vertical_sofa_end_00",
                    "dusk_sofa_end_00",
                    "vertical_sofa_end_01",
                    "dusk_sofa_end_01",
                ],
            )
            child(a, "edge", ["vertical_f_sofa", "dusk_f_sofa"])
        add(group, a)
read_images(base / "extra")
for folder in sorted(study.glob("pngs_dusk_*")):
    read_images(folder)
    for entry in read_json(folder / "entries.json"):
        k = ids(entry)[0]
        if k.startswith("cataclysm_dusk_") or k in {
            "t_pavement_w",
            "t_pavement_y_solid_ew",
            "player_male",
            "f_bed",
            "f_bathtub",
            "f_sofa",
            "f_bench",
            "t_wood_stairs_down",
        }:
            continue
        if k in (
            "t_grass",
            "t_grass_dead",
            "t_sidewalk",
            "t_pavement",
            "t_concrete",
            "t_floor",
            "t_linoleum_white",
            "t_linoleum_gray",
            "t_carpet_red",
        ):
            group = "ground"
            if k == "t_grass":
                weight(entry["fg"], [6, 6, 6, 6, 1, 2, 1, 2])
            if k == "t_sidewalk":
                weight(entry["fg"], [6, 6, 6, 6, 1, 1])
            if k == "t_pavement":
                weight(entry["fg"], [4, 4, 1, 1, 4, 4, 4])
        elif k.startswith("t_tree"):
            group = "trees"
            set_bg(entry, "tree_base")
        elif k == "f_street_light":
            group = "street"
        elif k.startswith("t_"):
            group = "structures"
            if k == "t_window_no_curtains":
                entry["id"] = ["t_window_no_curtains", "t_window"]
            if k == "t_door_c":
                entry["id"].append("t_door_locked_alarm")
            if k == "t_wall_w":
                entry["id"].extend(
                    [
                        "t_wall_r",
                        "t_wall_b",
                        "t_wall_g",
                        "t_wall_y",
                        "t_wall_P",
                        "t_wall_p",
                        "t_concrete_wall",
                        "t_wall_metal",
                    ]
                )
            if k.startswith(("t_shrub", "t_underbrush", "t_fence")):
                set_bg(entry, "dusk_t_grass_00")
            elif k in (
                "t_atm",
                "t_console_broken",
                "t_chainfence",
                "t_gutter_downspout",
            ):
                set_bg(entry, "dusk_t_sidewalk_00")
            elif k == "t_manhole_cover":
                set_bg(entry, "dusk_t_pavement_01")
            elif k in ("t_wall_w", "t_brick_wall", "t_wall_glass", "t_door_glass_c"):
                set_bg(entry, "dusk_t_concrete_00")
            else:
                set_bg(entry, "dusk_t_floor_02")
        elif k.startswith("f_"):
            group = "fixtures"
        elif k.startswith("vp_"):
            group = "vehicles"
            for part in [entry] + entry.get("additional_tiles", []):
                if part["fg"] in masks:
                    part["masks"] = [{"type": "tint", "fg": masks[part["fg"]]}]
        elif k == "mon_zombie":
            group = "actors"
        elif k in ("highlight_item", "fd_blood"):
            group = "signals"
        else:
            group = "items"
        add(group, entry)
if (base / "extra/entries.json").exists():
    for entry in read_json(base / "extra/entries.json"):
        key = ids(entry)[0]
        group = (
            "structures"
            if key.startswith("t_")
            else "fixtures"
            if key.startswith("f_")
            else "actors"
            if key.startswith("overlay_")
            else "items"
        )
        add(group, entry)
all_names = set()
info = [{"width": 32, "height": 32}]
order = [
    "ground",
    "landscape",
    "structures",
    "fixtures",
    "items",
    "actors",
    "vehicles",
    "signals",
    "fallbacks",
    "trees",
    "street",
]
assert set(groups) == set(order)
for group in order:
    settings = {"sprites_across": 16}
    if group == "trees":
        settings = dict(
            sprites_across=4,
            sprite_width=96,
            sprite_height=96,
            sprite_offset_x=-32,
            sprite_offset_y=-64,
        )
    if group == "street":
        settings = dict(
            sprites_across=1,
            sprite_width=32,
            sprite_height=64,
            sprite_offset_x=0,
            sprite_offset_y=-32,
        )
    info.append({group + ".png": settings})
    folder = output / (
        "pngs_"
        + group
        + "_"
        + str(settings.get("sprite_width", 32))
        + "x"
        + str(settings.get("sprite_height", 32))
    )
    folder.mkdir(exist_ok=True)
    names = set(references(groups[group])) - all_names
    # Shared ground tiles are always owned by the first sheet.
    for name in sorted(names):
        shutil.copyfile(sprites[name], folder / sprites[name].name)
    all_names.update(names)
    write_json(folder / "entries.json", groups[group])
    print(group, len(names), sum(len(ids(e)) for e in groups[group]))
write_json(output / "tile_info.json", info)
shutil.copyfile(base.parent / "tileset.txt", output / "tileset.txt")
shutil.copyfile(base / "glyphs/fallback.png", output / "fallback.png")
print(len(ownership), "keys", len(all_names), "named sprites")
