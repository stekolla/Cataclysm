"""Draw metal gates, plank bridges, and distinct roof surfaces."""

import random

from PIL import Image, ImageDraw

from cata_json import read_json, write_json
from finishes import recolor


def metal_gate(image, opened):
    frame = recolor(
        image,
        {"d49b66": "9aaba8", "97583c": "4f6a77", "5a362f": "2c4655"},
    )
    if not opened:
        # Keep the original jambs and latch. Open bars make the metal frame
        # read differently from the wood gate's panel and diagonal brace.
        pen = ImageDraw.Draw(frame)
        pen.rectangle((5, 13, 26, 23), (0, 0, 0, 0))
        for x in (7, 12, 17, 22):
            pen.rectangle((x, 12, x + 2, 23), "#294451")
            pen.line((x, 13, x, 22), "#80999d")
        pen.line((5, 13, 27, 13), "#a9b9b2")
        pen.line((5, 23, 27, 23), "#5a7681")
        pen.rectangle((23, 17, 29, 20), "#142b36")
        pen.line((24, 17, 28, 17), "#dfb16e")
    return frame


def plank_bridge(variant):
    # Open seams show the level below. Full-width boards meet on successive
    # bridge tiles, with the ladder-like supports staying inside the span.
    image = Image.new("RGBA", (32, 32))
    pen = ImageDraw.Draw(image)
    for x in (4, 26):
        pen.rectangle((x, 0, x + 2, 31), "#3e3230")
    rng = random.Random(114 + variant)
    for y in range(0, 32, 8):
        color = rng.choice(("#8b6249", "#93674d", "#997057"))
        pen.rectangle((0, y, 31, y + 6), color)
        pen.line((0, y, 31, y), "#ae8361")
        pen.line((0, y + 6, 31, y + 6), "#574039")
        x = rng.randrange(8, 19)
        pen.line((x, y + 3, x + 5, y + 3), "#795442")
        for x in (5, 27):
            pen.point((x, y + 4), "#4a4646")
    return image


def roof(material, variant):
    base = {
        "metal": "#647784",
        "thatch": "#967c4d",
        "tile": "#99968a",
        "tar": "#4e5359",
    }[material]
    image = Image.new("RGBA", (32, 32), base)
    pen = ImageDraw.Draw(image)
    rng = random.Random(210 + variant)
    if material == "metal":
        # Standing seams and a few staggered sheet fasteners.
        for x in (0, 8, 16, 24):
            pen.line((x, 0, x, 31), "#4a5d6a")
            pen.line((x + 1, 0, x + 1, 31), "#859691")
            for y in (5, 21):
                pen.point((x + 3, y), "#53636b")
    elif material == "thatch":
        for y in (0, 8, 16, 24):
            pen.line((0, y, 31, y), "#745f41")
            for x in range(0, 32, 3):
                offset = rng.randrange(2, 5)
                pen.line((x, y + 1, x, y + offset), "#af935f")
                if x % 2 == 0:
                    pen.point((x + 1, y + offset + 1), "#7e6847")
    elif material == "tile":
        for y in (0, 8, 16, 24):
            pen.line((0, y, 31, y), "#777970")
            pen.line((0, y + 1, 31, y + 1), "#b1ad9b")
            for x in range((y // 8 % 2) * 4, 32, 8):
                pen.line((x, y, x, y + 7), "#75766d")
    else:
        for y in (0, 16):
            pen.line((0, y, 31, y), "#424951")
            pen.line((0, y + 1, 31, y + 1), "#595c62")
    if material in ("tar", "tile"):
        for _ in range(12):
            x, y = rng.randrange(1, 29), rng.randrange(2, 31)
            if image.getpixel((x, y)) == image.getpixel((2, 3)):
                pen.line(
                    (x, y, x + 1, y),
                    "#585a61" if material == "tar" else "#8b8a80",
                )
    return image


def apply(source):
    paths = {
        path: read_json(path) for path in sorted(source.glob("pngs_*/entries.json"))
    }
    entries = {
        key: (path, row)
        for path, rows in paths.items()
        for row in rows
        for key in ([row["id"]] if isinstance(row["id"], str) else row["id"])
    }
    changed = set()

    def add(template, key, images, **properties):
        path, _ = entries[template]
        frames = []
        for index, image in enumerate(images):
            name = f"construction_{key}_{index}"
            image.save(path.with_name(name + ".png"))
            frames.append({"weight": 1, "sprite": name})
        foreground = frames if len(frames) > 1 else frames[0]["sprite"]
        paths[path].append({"id": key, "fg": foreground, **properties})
        changed.add(path)

    for opened, suffix in ((False, "c"), (True, "o")):
        template = "t_fencegate_" + suffix
        path, entry = entries[template]
        with Image.open(path.with_name(entry["fg"] + ".png")) as original:
            image = metal_gate(original.convert("RGBA"), opened)
        add(template, "t_gate_metal_" + suffix, [image], bg=entry["bg"], rotates=False)

    planks = [plank_bridge(i) for i in range(4)]
    add("t_grate", "t_airbridge_wood", planks, rotates=False)
    for key, material in (
        ("t_metal_flat_roof", "metal"),
        ("t_thatch_roof", "thatch"),
        ("t_tile_flat_roof", "tile"),
        ("t_tar_flat_roof", "tar"),
    ):
        count = 1 if material == "metal" else 4
        surfaces = [roof(material, i) for i in range(count)]
        add("t_flat_roof", key, surfaces, rotates=False)

    for path in sorted(changed):
        write_json(path, paths[path])
