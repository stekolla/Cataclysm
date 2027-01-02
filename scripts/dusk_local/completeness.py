"""Report visual reuse, four-way coverage and outstanding local Dusk review decisions."""

import argparse
import csv
import hashlib
from html import escape
from collections import Counter, defaultdict
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw
from review import Atlas, ROOT, encode
from finishes import FORTIFICATIONS, WALLS

# A visual requirement must survive removal of a frame or of an entire drawing.
# Include the public IDs that resolve through looks_like.
FACING = set(
    """
f_air_filter f_dishwasher f_dryer f_washer f_oven f_rvoven f_server f_gridcoffeemaker
f_gridsoda_machine f_gridmicrowave f_fireplace f_woodstove f_control_station f_supercomputer
f_sample_freezer f_lab_bench f_shower f_sink f_toilet f_water_dispenser f_arcade_machine
f_piano f_speaker_cabinet f_organ f_armchair f_seat_airplane f_chair f_camp_chair
f_deckchair f_chair_folding f_bookcase f_entertainment_center f_dresser f_glass_cabinet
f_gunsafe_o f_gunsafe_c f_gunsafe_ml f_gunsafe_mj f_gun_safe_el f_locker f_clothing_rail
f_rack f_rack_wood f_safe_c f_safe_l f_safe_o f_wardrobe f_filing_cabinet f_utility_shelf
f_warehouse_shelf f_displaycase f_displaycase_b f_displaycase_o f_counter f_cupboard f_desk
f_workbench f_survivors_workbench f_robobench f_aut_gas_console f_aut_gas_console_o
f_vending_reinforced f_vending_c f_vending_o f_hub_optics f_hub_sample f_hub_surgery
f_hub_talon f_hub_culture f_file_cabinet
f_air_conditioner f_3d_printer f_3d_printer_advanced f_hydraulic_press f_autodoc
f_autodoc_couch f_scan_bed f_fume_hood f_dialysis f_pinball_machine f_treadmill
f_ergometer f_drill_press f_tablesaw f_mitresaw f_bandsaw f_heavy_lathe f_laser_cutter
f_console_table f_console_broken_table f_artifact_analyzer_console f_metal_bench
""".split()
)
for family in (
    "glass_fridge",
    "glass_freezer",
    "fridge",
    "freezer",
    "freezer_industrial",
    "minifridge",
    "minifreezer",
    "grid_air_conditioner",
    "space_heater",
    "space_heater_large",
    "water_purifier",
):
    FACING.update("f_" + family + suffix for suffix in ("", "_off", "_on"))

DISTINCT = [
    tuple(WALLS),
    ("t_floor_wax", "t_floor_waxed", "t_floor_waxed_y"),
    ("t_grave", "t_grave_new", "t_dirtmound"),
    ("t_gate_metal_c", "t_fencegate_c"),
    ("t_gate_metal_o", "t_fencegate_o"),
    ("t_flat_roof", "t_tar_flat_roof", "t_thatch_roof", "t_tile_flat_roof", "t_metal_flat_roof"),
    *((base, "t_fortification_" + key) for key, base in FORTIFICATIONS.items()),
    ("raw_leather", "leather", "raw_fur"),
    (
        "hammer",
        "hammer_sledge",
        "hatchet",
        "saw",
        "hacksaw",
        "shovel",
        "hoe",
        "pliers",
        "scissors",
        "crowbar",
        "pickaxe",
        "chisel",
        "screwdriver",
    ),
    ("bottle_glass", "jar_glass", "bottle_plastic", "box_small"),
    ("t_linoleum_white", "t_linoleum_gray"),
    ("t_floor", "t_adobe_brick_floor", "t_thconc_floor"),
    (
        "t_door_boarded",
        "t_door_boarded_damaged",
        "t_door_boarded_peep",
        "t_window_boarded",
    ),
    ("t_window_reinforced", "t_window_enhanced"),
    ("f_rack", "f_rack_wood", "f_utility_shelf"),
    *(
        tuple(pattern.format(color) for color in ("red", "green", "white", "gray"))
        for pattern in ("t_door_glass_{}_o", "t_door_{}_frame")
    ),
]

# Review prompts, never an instruction to reveal a concealed state.
QUESTIONS = {
    "Seating and sleeping runs": (
        "f_sofa",
        "f_bench",
        "f_bed",
        "f_bunkbed",
        "f_triple_bunkbed",
        "f_bed_frame",
    ),
    "Lid travel and access": (
        "f_chest",
        "f_coffin_",
        "f_foot_locker",
        "f_crate_",
        "f_counter_gate_",
    ),
    "Rack contents and service side": (
        "f_rack_mushroom",
        "f_smoking_rack",
        "f_metal_smoking_rack",
        "f_butcher_rack",
        "f_metal_butcher_rack",
    ),
    "Unfinished and damaged walls": (
        "t_wall_half",
        "t_wall_paintable_half",
        "t_wall_wattle",
        "t_wall_wood_broken",
        "t_wall_log_broken",
        "t_wall_wood_chipped",
        "t_wall_log_chipped",
        "t_wall_log_half",
    ),
    "Material or opening state": (
        "t_door_bar_o",
        "t_door_glass_frosted_o",
        "t_junk_door_o",
        "t_plastic_window",
        "t_wall_rammed_earth",
        "t_wall_dirt",
        "t_drystone_wall",
    ),
    "Elevation and connected silhouettes": (
        "t_ladder_",
        "t_slope_",
        "t_guardrail",
        "t_screened_porch_wall",
        "t_strconc_wall",
        "t_rock_wall",
    ),
}


def variants(fg):
    if not isinstance(fg, list):
        return [[fg]]
    if fg and isinstance(fg[0], dict):
        return [
            row["sprite"] if isinstance(row["sprite"], list) else [row["sprite"]]
            for row in fg
        ]
    return [fg]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--atlas", type=Path, default=ROOT / "gfx/cataclysm_dusk")
    parser.add_argument(
        "--coverage", type=Path, default=ROOT / "out/dusk-review/coverage.csv"
    )
    parser.add_argument("--out", type=Path, default=ROOT / "out/dusk-review/local")
    args = parser.parse_args()
    atlas = Atlas(args.atlas)
    args.out.mkdir(parents=True, exist_ok=True)

    def frame(n):
        name, box = atlas.frames[n]
        if name not in atlas.loaded:
            with Image.open(atlas.path / name) as sheet:
                atlas.loaded[name] = sheet.convert("RGBA")
        return atlas.loaded[name].crop(box)

    @lru_cache(None)
    def pixels(n):
        image = frame(n)
        return hashlib.sha256(image.tobytes()).hexdigest() if image.getbbox() else ""

    def signature(entry):
        # Include every state and background, independent of packed frame numbers.
        def layer(key):
            return (
                tuple(tuple(pixels(n) for n in group) for group in variants(entry[key]))
                if key in entry
                else ()
            )

        return (
            layer("fg"),
            layer("bg"),
            tuple(
                (child["id"], signature(child))
                for child in entry.get("additional_tiles", [])
            ),
        )

    with args.coverage.open() as f:
        rows = [
            r
            for r in csv.DictReader(f)
            if r["category"] in ("terrain", "furniture", "item")
        ]
    shared = defaultdict(list)
    signatures = {}
    issues = defaultdict(list)
    gallery = []
    for r in rows:
        key = r["key"]
        entry = atlas.entries.get(r["resolution"])
        if not entry:
            if r["status"] != "exempt":
                issues[key].append("Unresolved")
            continue
        sig = signature(entry)
        signatures[key] = sig
        shared[sig].append(key)
        if key in FACING or (
            r["category"] == "furniture"
            and entry.get("rotates")
            and not entry.get("multitile")
        ):
            groups = variants(entry.get("fg", []))
            if (
                not groups
                or not entry.get("rotates")
                or entry.get("multitile")
                or any(
                    len(group) != 4 or len({pixels(n) for n in group if pixels(n)}) != 4
                    for group in groups
                )
            ):
                issues[key].append("Check four distinct directions in every variant")
            else:
                for i, group in enumerate(groups):
                    gallery.append((key, i, group))
        for reason, prefixes in QUESTIONS.items():
            if key.startswith(prefixes):
                issues[key].append(reason)
    for family in DISTINCT:
        for key in family:
            if key in signatures and any(
                signatures.get(other) == signatures[key]
                for other in family
                if other != key
            ):
                issues[key].append("Shared finish or state")
    counts = Counter()
    with (
        (args.out / "inventory.csv").open("w", newline="") as all_rows,
        (args.out / "manual.csv").open("w", newline="") as manual,
    ):
        writers = [csv.writer(stream) for stream in (all_rows, manual)]
        for writer in writers:
            writer.writerow(
                [
                    "category",
                    "key",
                    "target",
                    "art",
                    "shared_pixels",
                    "review",
                    "source",
                ]
            )
        for r in rows:
            key = r["key"]
            entry = atlas.entries.get(r["resolution"], {})
            mode = (
                "connected"
                if entry.get("multitile")
                else "four-way"
                if key in FACING and not issues[key]
                else r["status"]
            )
            peers = [k for k in shared.get(signatures.get(key), []) if k != key]
            record = [
                r["category"],
                key,
                r["resolution"],
                mode,
                " ".join(peers),
                " / ".join(issues[key]),
                r["source"],
            ]
            writers[0].writerow(record)
            if issues[key]:
                writers[1].writerow(record)
            counts.update(issues[key])
    for offset in range(0, len(gallery), 24):
        batch = sorted(gallery)[offset : offset + 24]
        sheet = Image.new("RGB", (520, 42 + len(batch) * 70), "#203540")
        draw = ImageDraw.Draw(sheet)
        for col, name in enumerate(("South", "West", "North", "East")):
            draw.text((204 + col * 80, 12), name)
        for row, (key, i, group) in enumerate(batch):
            top = 38 + 70 * row
            draw.text((9, top + 25), key + (f" #{i + 1}" if i else ""))
            for col, n in enumerate(group):
                tile = frame(n).resize((64, 64), Image.Resampling.NEAREST)
                sheet.paste(tile, (191 + 80 * col, top), tile)
        sheet.save(args.out / f"directions-{offset // 24 + 1}.png")
    with (args.out / "index.html").open("w", encoding="utf-8") as page:
        page.write("""<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Dusk local tile review</title>
<style>
body{background:#13252d;color:#edf2ea;font:16px/1.5 system-ui;max-width:1100px;margin:auto;padding:2rem}
a{color:#9addd4} summary{cursor:pointer;font-size:1.2rem;padding:1rem 0}
section{display:grid;grid-template-columns:repeat(auto-fit,minmax(155px,1fr));gap:6px}
figure{background:#263d47;margin:0;padding:12px;text-align:center;overflow-wrap:anywhere}
img{image-rendering:pixelated;width:96px}code{font-size:13px}
</style><h1>Dusk local tile review</h1>
<p>Base sprites only. Check connected runs, access and visibility in game before changing the art.</p>
<p><a href="inventory.csv">Full inventory</a> · <a href="manual.csv">Review queue</a></p>""")
        for i in range(1, (len(gallery) + 23) // 24 + 1):
            page.write(f'<a href="directions-{i}.png">Four views {i}</a> &nbsp;')
        for reason, count in counts.most_common():
            page.write(
                f"<details open><summary>{escape(reason)} ({count})</summary><section>"
            )
            for r in rows:
                key = r["key"]
                if reason not in issues.get(key, ()):
                    continue
                page.write("<figure>")
                target = r["resolution"]
                if target in atlas.entries:
                    preview = atlas.sprite(target)
                    page.write(f'<img alt="" src="{encode(preview)}">')
                page.write(
                    f"<figcaption><code>{escape(key)}</code></figcaption></figure>"
                )
            page.write("</section></details>")
        page.write("</html>")
    print(Counter(row["category"] for row in rows))
    print(
        len({key for key, _, _ in gallery}),
        "directional IDs,",
        len(gallery),
        "variants",
    )
    print(counts)
    print(args.out)


if __name__ == "__main__":
    main()
