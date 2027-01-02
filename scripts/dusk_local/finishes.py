"""Use distinct visible finishes while preserving connected wall geometry."""

from cata_json import read_json, write_json
from layers import references, replace
from PIL import Image, ImageDraw

# Palette roles follow the original wall's pixels. Keep the common outline and
# cast shadow so neighboring wall types meet without changing the silhouette.
WALL_ROLES = (
    "496978",  # top
    "94b1b3",  # lit edge
    "1d3745",  # shadowed edge
    "345160",  # top seam
    "65888e",  # scuffs
    "334652",  # face
    "516873",  # face highlights
)
WALLS = {
    "t_wall_w": ("white", "d2d2bf e8e8d5 535758 a8ab9f dedfcb a5a79c bebfb0"),
    "t_wall": ("plaster", "bdb398 e0d5ba 514d47 9b917d c9bda3 908771 a99e84"),
    "t_wall_paintable": (
        "dark_plaster",
        "898074 b7af9a 413f3e 70685f 9c9383 6a6157 7e7366",
    ),
    "t_wall_r": ("red", "a3574c d89176 492d32 814139 b76d59 773f3a 925047"),
    "t_wall_b": ("blue", "557d9b 90adc1 283d53 446782 6e93ae 3b586f 4e6e87"),
    "t_wall_g": ("green", "65856b 9eb59a 334838 516d56 789778 4a6250 59755c"),
    "t_wall_y": ("yellow", "b8a058 e2ca82 554a30 917e46 c8b36a 88733f a28a49"),
    "t_wall_P": ("pink", "bc8591 e1afbd 5c3f4c a47280 cd96a2 935e70 ab7387"),
    "t_wall_p": ("purple", "8b729a b4a2bd 43334f 745984 9e82ad 685479 80648d"),
    "t_concrete_wall": ("concrete", "929794 bdc1b7 434951 737b7d a3a7a1 697277 818a8c"),
    "t_wall_metal": ("metal", "69848d b0c4c5 283b45 4c6673 8daab0 425c69 7798a2"),
}

LINOLEUM_WHITE = {
    "50666d": "858f86",
    "63787a": "b8c0b4",
    "667a7b": "bcc3b6",
    "65777a": "bbc1b8",
    "788b88": "cdd1c3",
    "566e75": "a0afa6",
}

GLASS_TRIM = {
    "green": {"4d8491": "668054", "92c7c6": "acc18a"},
    "red": {"4d8491": "9e5142", "92c7c6": "dc866a"},
    "white": {"4d8491": "a8ada0", "92c7c6": "e1e2d1"},
    "gray": {"4d8491": "68737b", "92c7c6": "aab6b7"},
}


def recolor(source, colors):
    mapping = {
        (*bytes.fromhex(original), 255): (*bytes.fromhex(replacement), 255)
        for original, replacement in colors.items()
    }
    image = source.copy()
    image.putdata([mapping.get(pixel, pixel) for pixel in source.get_flattened_data()])
    return image


class WallGeometry:
    """A connected frame with shared construction, outline, and material roles."""

    def __init__(self, template):
        self.template = template
        role_ids = {
            (*bytes.fromhex(color), 255): index
            for index, color in enumerate(WALL_ROLES, 1)
        }
        self.roles = Image.new("P", template.size)
        self.roles.putdata(
            [role_ids.get(pixel, 0) for pixel in template.get_flattened_data()]
        )
        self.surface_mask = self.roles.point([0, *([255] * 255)], "L")

    def paint(self, palette):
        layer = self.roles.copy()
        layer.putpalette(b"\x00\x00\x00" + b"".join(palette))
        return Image.composite(layer.convert("RGBA"), self.template, self.surface_mask)


def wall_detail(frame, finish, palette):
    """Keep aggregate, fasteners, and rust inside the common wall profile."""
    detail = Image.new("RGBA", frame.size)
    pen = ImageDraw.Draw(detail)
    surfaces = {(*palette[0], 255), (*palette[5], 255)}
    for x, y in ((9, 8), (21, 12), (14, 23), (23, 25), (5, 10), (28, 10)):
        color = frame.getpixel((x, y))
        if color not in surfaces:
            continue
        if finish == "concrete":
            pen.point((x, y), "#5d676b")
        elif finish == "metal" and frame.getpixel((x, y + 1)) == color:
            pen.point((x, y), "#abc0bb")
            pen.point((x, y + 1), "#3a535f")
        elif finish == "scrap" and frame.getpixel((x + 1, y)) == color:
            pen.line((x, y, x + 1, y), "#b5785a")
            if frame.getpixel((x, y + 1)) == color:
                pen.point((x, y + 1), "#584137")
    return detail


def material_wall(geometry, finish, colors):
    palette = [bytes.fromhex(color) for color in colors.split()]
    if len(palette) != len(WALL_ROLES):
        raise ValueError(f"Incomplete wall palette for {finish}")
    frame = geometry.paint(palette)
    if finish in {"concrete", "metal", "scrap"}:
        frame.alpha_composite(wall_detail(frame, finish, palette))
    return frame


def boarded_door(image, *, damaged=False, peephole=False):
    """Keep the solid slab and add scarred boards screwed across its face."""
    pen = ImageDraw.Draw(image)
    for x, y, end in ((3, 9, 26), (5, 16, 28), (3, 22, 27)):
        if damaged and y == 16:
            pen.polygon(
                ((x, y), (17, y + 1), (15, y + 3), (17, y + 4), (x, y + 5)),
                "#8e573d",
                outline="#302831",
            )
            pen.line((6, y + 1, 14, y + 2), "#bc8355")
            pen.line((22, y + 2, 28, y - 1), "#bc8355", width=2)
            continue
        pen.rectangle((x, y, end, y + 4), "#8e573d", outline="#302831")
        pen.line((x + 1, y + 1, end - 1, y + 1), "#bc8355")
        for nail in (x + 3, end - 3):
            pen.point((nail, y + 2), "#b5c0ae")
    if peephole:
        pen.ellipse((14, 13, 17, 16), "#182b33", outline="#a49271")
        pen.point((15, 14), "#acc9c2")
    return image


def makeshift_door(opened):
    image = Image.new("RGBA", (32, 32))
    pen = ImageDraw.Draw(image)
    pen.rectangle((2, 2, 29, 5), "#6a5146", outline="#24313a")
    for y in range(5, 13, 3) if opened else range(5, 28, 4):
        pen.rectangle((3, y, 28, y + 3), "#a47450", outline="#3e3335")
        pen.line((4, y + 1, 27, y + 1), "#c39161")
    for x in (8, 23):
        pen.line((x, 3, x, 12 if opened else 28), "#d3b47b")
        pen.rectangle((x - 1, 5, x + 1, 7), "#e3c68d")
    return image


def adobe_floor():
    image = Image.new("RGBA", (32, 32), "#65463e")
    pen = ImageDraw.Draw(image)
    for y in range(0, 32, 8):
        for x in range(-8 if y % 16 else 0, 32, 16):
            fill = "#a47458" if (x // 16 + y // 8) % 2 else "#9c6c54"
            pen.rectangle((x + 1, y + 1, x + 15, y + 7), fill)
            pen.line((x + 2, y + 1, x + 11, y + 1), "#ae7d61")
            pen.line((x + 9, y + 5, x + 11, y + 5), "#90634e")
    return image


def window_armor(image, metal):
    """Cover the opening while keeping the outer glazing frame recognizable."""
    pen = ImageDraw.Draw(image)
    if metal:
        pen.rectangle((5, 8, 25, 24), "#4c626d", outline="#162832")
        pen.line((6, 9, 24, 9), "#91a8a7")
        pen.line((6, 15, 24, 15), "#2b414e")
        pen.line((6, 16, 24, 16), "#7f9396")
        for x, y in ((8, 11), (22, 11), (8, 22), (22, 22)):
            pen.point((x, y), "#adc0b2")
            pen.point((x, y + 1), "#243a47")
    else:
        for y in (8, 14, 20):
            pen.rectangle((4, y, 27, y + 5), "#89543e", outline="#302832")
            pen.line((5, y + 1, 26, y + 1), "#b9845d")
            for x in (7, 24):
                pen.point((x, y + 2), "#adb6a1")
    return image


# Preserve each construction and the full set of connection masks. The
# recessed slit stays inside the common cap, including vertical end pieces.
FORTIFICATIONS = {
    "wood": "t_wall_wood",
    "wood_underwater": "t_wall_wood_underwater",
    "log": "t_wall_log",
    "brick": "t_brick_wall",
    "adobe": "t_adobe_brick_wall",
    "stone": "t_rock_wall",
    "drystone": "t_drystone_wall",
    "domestic": "t_wall",
    **{f"domestic_{color}": f"t_wall_{color}" for color in "rwbgyPp"},
}


def firing_slit(image):
    pen = ImageDraw.Draw(image)
    pen.rectangle((9, 10, 22, 16), "#0a1721", "#273039")
    pen.line((10, 11, 21, 11), "#394551")
    pen.line((10, 15, 21, 15), "#d5ba85")
    pen.line((11, 16, 20, 16), "#856746")
    return image


def apply(source):
    paths = {path.stem: path for path in source.glob("pngs_*/*.png")}
    records = {
        path: read_json(path) for path in sorted(source.glob("pngs_*/entries.json"))
    }
    entries = {
        key: (path, entry)
        for path, values in records.items()
        for entry in values
        for key in ([entry["id"]] if isinstance(entry["id"], str) else entry["id"])
    }
    changed = set()
    replaced = set()

    def load(name):
        with Image.open(paths[name]) as image:
            return image.convert("RGBA")

    def split(key, finish, images):
        new_ids = [key] if isinstance(key, str) else list(key)
        path, old = entries[new_ids[0]]
        old_ids = [old["id"]] if isinstance(old["id"], str) else old["id"]
        stems = {}
        for stem in images:
            picture = images[stem]
            base = f"finish_{finish}_{stem}"
            paths[base] = path.with_name(base + ".png")
            picture.save(paths[base])
            stems[stem] = base
            replaced.add(stem)
        new = replace(old, stems)
        new["id"] = new_ids[0] if len(new_ids) == 1 else new_ids
        remaining = [current for current in old_ids if current not in new_ids]
        if remaining:
            old["id"] = remaining
            records[path].append(new)
        else:
            records[path][records[path].index(old)] = new
        entries.update(dict.fromkeys(new_ids, (path, new)))
        changed.add(path)

    def derive(template, ids, name, image, *, bg=False):
        path, original = entries[template]
        image.save(path.with_name(name + ".png"))
        entry = {"id": ids, "fg": name, "rotates": False}
        if bg:
            entry["bg"] = original["bg"]
        records[path].append(entry)
        changed.add(path)

    def wall_frames(entry):
        return {
            stem: WallGeometry(load(stem))
            for stem in sorted(set(references(entry)))
            if stem.startswith("dusk_t_wall_w_")
        }

    painted = wall_frames(entries["t_wall_w"][1])
    for key, (finish, palette) in WALLS.items():
        split(
            key,
            finish,
            {
                stem: material_wall(geometry, finish, palette)
                for stem, geometry in painted.items()
            },
        )

    # Scrap and junk panels reuse one shape. Warm rust specks distinguish them
    # from the fabricated steel walls.
    scrap = "626c67 9fa49a 313f44 4d5757 747f71 465054 687175"
    split(
        ("t_scrap_wall", "t_junk_wall"),
        "scrap",
        {
            stem: material_wall(geometry, "scrap", scrap)
            for stem, geometry in painted.items()
        },
    )

    for stem in references(entries["t_linoleum_white"][1]):
        recolor(load(stem), LINOLEUM_WHITE).save(paths[stem])

    glass_template = "t_door_glass_o"
    glass_frame = load(entries[glass_template][1]["fg"])
    frame_template = "t_door_frame"
    empty_frame = load(entries[frame_template][1]["fg"])
    for finish, trim in GLASS_TRIM.items():
        key = f"t_door_glass_{finish}_o"
        image = recolor(glass_frame, trim)
        if key in entries:
            split(key, finish, {entries[key][1]["fg"]: image})
        else:
            derive(glass_template, key, f"finish_glass_{finish}_open", image, bg=True)
        frame_key = f"t_door_{finish}_frame"
        image = recolor(
            empty_frame, {"714a40": trim["4d8491"], "da9563": trim["92c7c6"]}
        )
        derive(frame_template, frame_key, f"finish_door_{finish}_frame", image, bg=True)

    # Show the tilted glass insert on the open leaf and keep the walking edge clear.
    key = "t_door_window_o"
    stem = entries[key][1]["fg"]
    image = load(stem)
    pen = ImageDraw.Draw(image)
    pen.line((3, 6, 3, 13), "#4d8491")
    pen.line((3, 6, 3, 8), "#a2bfb9")
    split(key, "windowed", {stem: image})

    key = "t_door_boarded"
    solid_door = load(entries["t_door_c"][1]["fg"])
    split(key, "boarded", {entries[key][1]["fg"]: boarded_door(solid_door.copy())})
    derive(
        key,
        "t_door_boarded_peep",
        "finish_boarded_peep",
        boarded_door(solid_door.copy(), peephole=True),
        bg=True,
    )
    derive(
        key,
        "t_door_boarded_damaged",
        "finish_boarded_damaged",
        boarded_door(solid_door.copy(), damaged=True),
        bg=True,
    )
    damaged_peep = "t_door_boarded_damaged_peep"
    split(
        damaged_peep,
        "patched",
        {
            entries[damaged_peep][1]["fg"]: boarded_door(
                solid_door, damaged=True, peephole=True
            )
        },
    )

    for state in ("c", "o"):
        key = f"t_door_makeshift_{state}"
        derive(
            frame_template,
            key,
            f"finish_makeshift_{state}",
            makeshift_door(state == "o"),
            bg=True,
        )
    derive(
        "t_floor",
        ["t_adobe_brick_floor", "t_adobe_brick_floor_noroof"],
        "finish_adobe_floor",
        adobe_floor(),
    )

    key = "t_window_reinforced_noglass"
    old_window = entries[key][1]["fg"]
    clear_window = load(entries["t_window_no_curtains"][1]["fg"])
    split(
        (key, "t_window_reinforced"),
        "reinforced",
        {old_window: window_armor(clear_window, metal=False)},
    )
    key = ("t_window_enhanced", "t_window_enhanced_noglass")
    images = {old_window: window_armor(load(old_window), metal=True)}
    split(key, "armored", images)

    # Fortifications originally aliased solid walls, including every paint.
    # Keep one set of source frames when two builds have the same structure.
    slits = {}
    for kind, base in FORTIFICATIONS.items():
        key = f"t_fortification_{kind}"
        if key in entries:
            path, old = entries[key]
            remaining = [k for k in old["id"] if k != key] if isinstance(old["id"], list) else []
            if remaining:
                old["id"] = remaining
            else:
                records[path].remove(old)
                replaced.update(references(old))
            changed.add(path)
        path, original = entries[base]
        for tile in [original, *original["additional_tiles"]]:
            for stem in references(tile["fg"]):
                if stem not in slits:
                    name = "slit_" + stem
                    firing_slit(load(stem)).save(path.with_name(name + ".png"))
                    slits[stem] = name
        records[path].append({**replace(original, slits), "id": key})
        changed.add(path)

    # Keep a clear path through open leaves. Plastic glazing has a light
    # extruded surround, with steel fasteners on reinforced models.
    for suffix, template in (
        ("", "t_window_no_curtains"),
        ("_open", "t_window_no_curtains_open"),
        ("_with_curtain", "t_curtains"),
        ("_with_curtain_open", "t_window_open"),
        ("_with_curtain_open_window_closed", "t_window_domestic"),
    ):
        for prefix in ("", "reinforced_"):
            key = f"t_{prefix}plastic_window{suffix}"
            image = load(entries[template][1]["fg"])
            pen = ImageDraw.Draw(image)
            for x in (3, 28):
                pen.rectangle((x - 1, 3, x + 1, 28), "#677a7d", "#192933")
                pen.line((x, 4, x, 27), "#dfdec7")
                if prefix:
                    for y in (6, 22):
                        pen.rectangle((x - 1, y, x + 1, y + 3), "#374c5c")
                        pen.point((x, y + 1), "#bbd8dc")
            derive(template, key, "finish_" + key, image, bg=True)

    for key, template in (("t_door_bar_o", "t_door_metal_o"), ("t_door_glass_frosted_o", glass_template)):
        image = load(entries[template][1]["fg"])
        pen = ImageDraw.Draw(image)
        if key == "t_door_bar_o":
            for y in range(5, 27, 5):
                pen.rectangle((1, y, 6, y + 1), "#0c1f2b")
                pen.line((2, y, 5, y), "#a3b4ac")
        else:
            pen.rectangle((2, 4, 4, 26), "#91aaa8")
            pen.line((2, 4, 2, 24), "#d8e2d4")
        derive(template, key, "finish_" + key, image, bg=True)

    # Remove only original finish sprites that have no remaining registrations.
    used = {
        stem
        for values in records.values()
        for entry in values
        for stem in references(entry)
    }
    for stem in replaced - used:
        paths[stem].unlink()
    for path in sorted(changed):
        write_json(path, records[path])
