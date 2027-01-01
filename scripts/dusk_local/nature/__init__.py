"""Apply the approved landscape studies to the staged named artwork."""

import base64
import json
import subprocess
from pathlib import Path

from PIL import Image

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
RELIEF = {
    "land_dirtmound": (1, "land_dirt_0"),
    "flora_pit": (2, None),
    "flora_boulder_small": (3, None),
    "pitfalls_t_pit_covered": (4, None),
    "flora_woodchips": (5, None),
    "land_sandmound": (6, "land_sand_0"),
    "flora_pit_shallow": (7, None),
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
