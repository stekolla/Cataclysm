"""Rebuild the Stage 2 structural artwork in the named local source tree."""

import json
import math
import subprocess
from pathlib import Path

from connections import SUBTILES
from cata_json import read_json, write_json
from PIL import Image, ImageColor

DRAWING = Path(__file__).with_name("drawing.mjs")


def render(size, commands, images):
    """Rasterize integer pixel commands with source-over compositing."""
    image = Image.new("RGBA", size)
    bounds = (0, 0, *size)
    ox = oy = turn = 0
    stack = []

    def box(x, y, width, height):
        points = [(x, y), (x + width, y + height)]
        for _ in range(turn):
            points = [(-v, u) for u, v in points]
        (a, b), (c, d) = points
        ax, bx = sorted((a + ox, c + ox))
        ay, by = sorted((b + oy, d + oy))
        return (
            max(bounds[0], math.floor(ax)),
            max(bounds[1], math.floor(ay)),
            min(bounds[2], math.ceil(bx)),
            min(bounds[3], math.ceil(by)),
        )

    for operation, *args in commands:
        if operation == "save":
            stack.append((bounds, ox, oy, turn))
        elif operation == "restore":
            bounds, ox, oy, turn = stack.pop()
        elif operation == "clip":
            bounds = box(*args)
        elif operation == "translate":
            x, y = args
            for _ in range(turn):
                x, y = -y, x
            ox += x
            oy += y
        elif operation == "rotate":
            turn = (turn + args[0]) % 4
        elif operation == "image":
            with Image.open(images[args[0]]) as source:
                image.alpha_composite(source.convert("RGBA"))
        else:
            if args[2] <= 0 or args[3] <= 0:
                continue
            a, b, c, d = box(*args[:4])
            if c <= a or d <= b:
                continue
            if operation == "clear":
                image.paste((0, 0, 0, 0), (a, b, c, d))
            elif operation == "rect":
                color, opacity = args[4:]
                if color.startswith("rgba("):
                    r, g, blue, alpha = map(float, color[5:-1].split(","))
                    rgba = (int(r), int(g), int(blue), round(255 * alpha * opacity))
                else:
                    r, g, blue, alpha = ImageColor.getcolor(color, "RGBA")
                    rgba = (r, g, blue, round(alpha * opacity))
                if rgba[3] == 255:
                    image.paste(rgba, (a, b, c, d))
                elif rgba[3]:
                    image.alpha_composite(
                        Image.new("RGBA", (c - a, d - b), rgba), (a, b)
                    )
            else:
                raise ValueError(f"Unknown drawing command {operation}")
    if not image.getbbox():
        raise ValueError("Empty structural sprite")
    return image


def masks(entry, prefix):
    """Use the same cardinal mask order as the existing Dusk connected entries."""
    entry["multitile"] = True
    entry["rotates"] = True
    entry["additional_tiles"] = []
    for state, values in SUBTILES.items():
        names = [f"{prefix}_{value}" for value in values]
        tile = {"id": state, "fg": names if len(names) > 1 else names[0]}
        if "bg" in entry:
            tile["bg"] = entry["bg"]
        entry["additional_tiles"].append(tile)


def apply(source):
    images = {file.stem: file for file in source.glob("pngs_*/*.png")}
    entries = {
        file.parent: read_json(file) for file in source.glob("pngs_*/entries.json")
    }
    changed = set()
    jobs = []
    destinations = []

    def entry(key):
        for sheet, records in entries.items():
            for record in records:
                ids = record["id"]
                if key in (ids if isinstance(ids, list) else [ids]):
                    return sheet, record
        raise KeyError(key)

    def add(name, *args, target=None, size=(32, 32)):
        jobs.append(args)
        destinations.append((target or images[name], size))

    sheet, signal = entry("f_traffic_light")
    tall = source / "pngs_street_32x64"
    entries[sheet].remove(signal)
    entries[tall].append(signal)
    changed.update((sheet, tall))
    add(
        signal["fg"],
        "fixture",
        1,
        0,
        1,
        target=tall / (signal["fg"] + ".png"),
        size=(32, 64),
    )

    guard_sheet, guardrail = entry("t_guardrail")
    horizontal = "transit_t_guardrail_bg_dp_6"
    reflected = horizontal + "_reflector"
    add(horizontal, "fixture", 4, 6, 1, True, target=guard_sheet / f"{reflected}.png")
    edge = next(tile for tile in guardrail["additional_tiles"] if tile["id"] == "edge")
    plain_orientations = edge["fg"]
    edge["fg"] = [
        {"weight": 4, "sprite": plain_orientations},
        {
            "weight": 1,
            "sprite": [
                reflected if name == horizontal else name for name in plain_orientations
            ],
        },
    ]
    changed.add(guard_sheet)

    for mask in range(16):
        if mask in (0, 2, 4, 6):
            add(f"park_bench_{mask:02}", "fixture", 10, mask, 2)
        if mask in (2, 4, 6):
            add(f"transit_t_guardrail_bg_dp_{mask}", "fixture", 4, mask, 1)
        add(f"dusk_t_fence_{mask:02}", "fence", 1, 0, 1, mask)
        add(f"dusk_t_chainfence_{mask:02}", "fence", 2, 0, 2, mask)
        add(f"town_t_privacy_fence_{mask:02}", "fence", 6, 0, 1, mask)
        add(f"boundaries_tmpfence_barbed{mask}", "fence", 4, 0, 1, mask)
        add(f"boundaries_tmpfence_wire{mask}", "fence", 9, 0, 1, mask)
        add(f"boundaries_tmpfence_rope{mask}", "fence", 11, 0, 1, mask)

    for key, material, state in (
        ("t_fencegate_c", 1, 1),
        ("t_fencegate_o", 1, 2),
        ("t_chaingate_c", 2, 1),
        ("t_chaingate_o", 2, 2),
        ("t_privacy_fencegate_c", 6, 1),
        ("t_privacy_fencegate_o", 6, 2),
    ):
        sheet, record = entry(key)
        if material == 2:
            ids = (
                {"t_chaingate_c", "t_chaingate_l"} if state == 1 else {"t_chaingate_o"}
            )
            record["id"] = [value for value in record["id"] if value not in ids]
            name = f"stage2_chain_gate_{state}"
            clone = {**record, "id": sorted(ids), "fg": name}
            entries[sheet].append(clone)
            changed.add(sheet)
        else:
            name = record["fg"]
        add(
            name,
            "fence",
            material,
            state,
            2 if state == 2 or material == 2 else 1,
            target=sheet / f"{name}.png",
        )

    for name, variant, style in (
        ("site_t_window_empty", 4, 2),
        ("dusk_t_door_o", 5, 1),
        ("site_t_window_boarded", 8, 2),
        ("dusk_t_window_open", 9, 1),
        ("site_t_door_b", 10, 2),
        ("display_t_window_bars", 11, 2),
        ("site_t_door_glass_o", 13, 1),
        ("site_t_door_metal_o", 14, 1),
        ("site_t_window_frame", 15, 2),
    ):
        add(name, "opening", variant, style)

    for key, up, metal in (
        ("t_wood_stairs_up", True, False),
        ("t_wood_stairs_down", False, False),
        ("t_stairs_up", True, True),
        ("t_stairs_down", False, True),
    ):
        _, record = entry(key)
        add(record["fg"], "stairs", up, metal)

    for key, up, down in (
        ("t_ladder_up", True, False),
        ("t_ladder_down", False, True),
        ("t_ladder_up_down", True, True),
    ):
        _, record = entry(key)
        add(record["fg"], "ladder", up, down)

    for key, up in (("t_slope_up", True), ("t_slope_down", False)):
        sheet, record = entry(key)
        prefix = record["fg"]
        add(prefix, "relief", 0, up)
        for mask in range(16):
            add(prefix, "relief", mask, up, target=sheet / f"{prefix}_{mask}.png")
        masks(record, prefix)
        changed.add(sheet)

    for mask in range(16):
        for name, log in (("town_t_wall_log", True), ("town_t_wall_wood", False)):
            add(f"{name}_{mask:02}", "timber", log, mask)
        for name, variant in (
            ("town_t_rock_wall", 6),
            ("town_t_strconc_wall", 4),
            ("town_t_screened_porch_wall", 5),
        ):
            if mask & 6:
                add(f"{name}_{mask:02}", "wall", variant, mask)

    for name, variant in (
        ("boundaries_t_bars", 7),
        ("boundaries_t_wall_log_chipped", 10),
        ("boundaries_t_wall_log_broken", 12),
    ):
        add(name, "wall", variant, 6)

    result = subprocess.run(
        ["node", DRAWING],
        input=json.dumps(jobs),
        text=True,
        capture_output=True,
        check=True,
    )
    for (target, size), commands in zip(
        destinations, json.loads(result.stdout), strict=True
    ):
        render(size, commands, images).save(target)
    images[signal["fg"]].unlink()
    for sheet in changed:
        write_json(sheet / "entries.json", entries[sheet])
