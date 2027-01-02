"""Apply the approved landscape studies to the staged named artwork."""

import base64
import json
import subprocess
from pathlib import Path

from PIL import Image

from cata_json import read_json, write_json
from connections import SUBTILES

HERE = Path(__file__).resolve().parent

# Variant counts and terrain registrations stay with their original generators.
GROUND = {
    "dusk_t_grass": 9,
    "dusk_t_grass_dead": 4,
    "land_mud": 2,
    "dusk_t_concrete": 8,
    "dusk_t_carpet_red": 6,
}
PLANTS = {
    "land_fern": 1,
    "land_grass_long": 3,
    "dusk_t_underbrush": 5,
    "flora_leaves_pile": 6,
    "dusk_t_shrub": 8,
    "land_grass_tall": 9,
}
SPECIMENS = {
    "dusk_t_shrub_blueberry": 1,
    "flora_picked_shrub": 4,
    "dusk_t_shrub_rose": 5,
    "flora_dandelion": 6,
    "extra_t_shrub_grape": 7,
    "flora_lotus": 8,
    "dusk_t_shrub_raspberry": 9,
    "flora_cattails_harvested": 10,
    "flora_chamomile": 11,
    "dusk_t_shrub_strawberry": 12,
}
# Related shrubs share the same underlying silhouette. Strawberries and grapes
# keep their low runners and trellis respectively after harvest.
PRODUCE_STATES = {
    "blueberry": ("flora_shrub_no_fruit", 1),
    "raspberry": ("flora_shrub_no_fruit", 1),
    "rose": ("flora_shrub_no_fruit", 1),
    "strawberry": ("flora_strawberry_no_fruit", 12),
    "grape": ("flora_grape_no_fruit", 7),
}
RELIEF = {
    "land_dirtmound": (1, "land_dirt_0"),
    "flora_boulder_small": (3, None),
    "pitfalls_t_pit_covered": (4, None),
    "flora_woodchips": (5, None),
    "land_sandmound": (6, "land_sand_0"),
    "pitfalls_t_pit_glass": (9, None),
    "land_claymound": (10, "land_clay_0"),
    "pitfalls_t_pit_spiked": (11, None),
    "flora_boulder_small_harvested": (12, None),
}
WATER = (
    "water_sh",
    "water_dp",
    "water_moving_sh",
    "water_moving_dp",
    "water_murky",
    "swater_sh",
    "swater_dp",
    "water_pool",
    "water_pool_shallow",
    "sewage",
)
SHORE = ("corner", "t_connection", "edge", "end_piece", "unconnected")


def _rgba(path):
    with Image.open(path) as image:
        if image.size != (32, 32):
            raise ValueError(f"Expected a 32 × 32 sprite at {path}")
        return base64.b64encode(image.convert("RGBA").tobytes()).decode("ascii")


def _route_produce_states(source, jobs):
    # The wilds source owns these state IDs. Preserve its ground references
    # and variant settings while splitting the shared fallback foregrounds.
    folder = source / "pngs_wilds_32x32"
    entries_file = folder / "entries.json"
    updated = []
    replacements = {}
    fallback_sprites = {
        "dusk_t_shrub_00",
        "flora_picked_shrub",
        "flora_picked_vine",
        "flora_picked_hedge",
    }
    for entry in read_json(entries_file):
        if not isinstance(entry["fg"], str) or entry["fg"] not in fallback_sprites:
            updated.append(entry)
            continue
        keys = entry["id"] if isinstance(entry["id"], list) else [entry["id"]]
        remaining = []
        for key in keys:
            stem, _, _ = key.partition("_season_")
            if stem == key and not key.endswith("_harvested"):
                remaining.append(key)
                continue
            species = stem.removesuffix("_harvested").removeprefix("t_shrub_")
            if species not in PRODUCE_STATES:
                remaining.append(key)
                continue
            sprite, drawing = PRODUCE_STATES[species]
            route = replacements.setdefault(
                (sprite, entry["bg"], entry["rotates"]),
                {**entry, "id": [], "fg": sprite},
            )
            route["id"].append(key)
            jobs[folder / f"{sprite}.png"] = {
                "kind": "specimen",
                "type": drawing,
                "variant": 0,
                "produce": False,
            }
        if remaining:
            updated.append(entry if remaining == keys else {**entry, "id": remaining})
    write_json(entries_file, updated + list(replacements.values()))


def _add_aquatic(source, jobs):
    folder = source / "pngs_wilds_32x32"
    entries_file = folder / "entries.json"
    entries = read_json(entries_file)
    def schedule(shape, variant=0, connections=0):
        sprite = f"flora_{shape}_{connections}_{variant}"
        jobs[folder / f"{sprite}.png"] = {
            "kind": "aquatic",
            "type": shape,
            "variant": variant,
            "connections": connections,
        }
        return sprite

    for key, shape in (
        ("f_lake_liverwort", "liverwort"),
        ("f_lake_eelgrass", "eelgrass"),
        ("f_lake_hornwort", "hornwort"),
        ("f_lake_detritus", "detritus"),
    ):
        entries.append({"id": key, "fg": schedule(shape), "rotates": False})

    # Same-furniture neighbors choose the six standard connection subtiles.
    # Generate the view sequence explicitly to keep overhead lighting fixed.
    dam_single = [
        {"sprite": schedule("dam", variant=i), "weight": 1} for i in range(3)
    ]
    entries.append(
        {
            "id": "f_beaver_dam",
            "fg": dam_single,
            "multitile": True,
            "rotates": True,
            "additional_tiles": [
                {
                    "id": name,
                    "fg": dam_single
                    if name == "unconnected"
                    else [schedule("dam", connections=mask) for mask in masks],
                }
                for name, masks in SUBTILES.items()
            ],
        }
    )
    write_json(entries_file, entries)


def apply(source):
    images = {path.stem: path for path in sorted(source.glob("pngs_*/*.png"))}
    jobs = {}

    def add(stem, kind, drawing, *, base=None, input=None, grass=False):
        variants = [
            (int(stem_with_suffix[len(stem) + 1 :]), path)
            for stem_with_suffix, path in images.items()
            if stem_with_suffix.startswith(stem + "_")
            and stem_with_suffix[len(stem) + 1 :].isdigit()
        ]
        if stem in images:
            variants.append((0, images[stem]))
        if not variants:
            raise ValueError(f"No sprite matches {stem} in {source}")
        for variant, path in sorted(variants):
            jobs[path] = {
                "kind": kind,
                "grass": grass,
                "type": drawing,
                "variant": variant,
                "base": _rgba(images[base]) if base else None,
                "input": _rgba(images[input]) if input else None,
            }

    for stem, drawing in GROUND.items():
        add(stem, "ground", drawing)
    for stem, drawing in PLANTS.items():
        on_grass = stem in {"land_fern", "land_grass_long", "land_grass_tall"}
        add(
            stem,
            "plant",
            drawing,
            grass=on_grass,
        )
    for stem, drawing in SPECIMENS.items():
        add(stem, "specimen", drawing, input="flora_lilypad" if drawing == 8 else None)
    _route_produce_states(source, jobs)
    _add_aquatic(source, jobs)
    for stem, (drawing, base) in RELIEF.items():
        add(stem, "relief", drawing, base=base)
    for drawing in WATER:
        add("land_" + drawing, "water", drawing)
    for drawing in SHORE:
        add("land_shore_" + drawing, "shore", drawing)

    rendered = subprocess.run(
        ["node", HERE / "render.mjs"],
        input=json.dumps(list(jobs.values())),
        text=True,
        capture_output=True,
        check=True,
    ).stdout.splitlines()
    for path, data in zip(jobs, rendered, strict=True):
        Image.frombytes("RGBA", (32, 32), base64.b64decode(data)).save(path)
