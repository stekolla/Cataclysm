"""Draw the campsite families approved in local tileset Exercise 18."""

from math import cos, floor, pi, sin, sqrt

from PIL import Image, ImageDraw

from connections import S, E, W, N, SUBTILES
from cata_json import read_json, write_json

SIZE = 32
INK = "#101c25"
SHADOW = "#0b172779"
WOOD, BARK, SUN, CREAM = "#995634", "#59352a", "#e0a05d", "#f1cc89"
METAL, TEAL, SKY, DIM = "#91b2b7", "#417488", "#85c1c8", "#244455"
CLOTH_INK, SHADE, MID, BASE, EDGE, LIGHT, ROPE = (
    "#102230",
    "#243d50",
    "#396177",
    "#507e90",
    "#78acb2",
    "#abd0c7",
    "#e8b86d",
)


def surface():
    image = Image.new("RGBA", (SIZE, SIZE))
    return image, ImageDraw.Draw(image)


def rect(pen, x, y, w, h, color):
    if w > 0 and h > 0:
        pen.rectangle((x, y, x + w - 1, y + h - 1), color)


def oval(pen, x, y, a, b, color):
    for dy in range(-b, b + 1):
        dx = floor(a * sqrt(1 - (dy / b) ** 2) + 0.5)
        rect(pen, x - dx, y + dy, 2 * dx + 1, 1, color)


def line(pen, x, y, end, bottom, color, width=1):
    steps = max(abs(end - x), abs(bottom - y), 1)
    for i in range(steps + 1):
        a = floor(x + (end - x) * i / steps + 0.5)
        b = floor(y + (bottom - y) * i / steps + 0.5)
        rect(pen, a - width // 2, b - width // 2, width, width, color)


def rod(pen, x, y, end, bottom, color):
    line(pen, x, y, end, bottom, INK, 3)
    line(pen, x, y, end, bottom, color)


def hash32(value):
    value = ((value ^ (value >> 16)) * 0x7FEB352D) & 0xFFFFFFFF
    value = ((value ^ (value >> 15)) * 0x846CA68B) & 0xFFFFFFFF
    return value ^ (value >> 16)


def lean_to(pine=False, leather=False):
    image, pen = surface()
    face, highlight = (WOOD, CREAM) if leather else (TEAL, SKY)
    oval(pen, 16, 25, 15, 3, SHADOW)
    for i in range(19):
        left = 12 - floor(i * 0.55 + 0.5)
        right = 23 + floor(i * 0.36 + 0.5)
        rect(pen, left, 6 + i, right - left, 1, INK)
        middle = 12 + floor(i * 0.46)
        rect(pen, middle, 6 + i, 11, 1, "#345640" if pine else face)
        if not pine:
            rect(pen, middle, 6 + i, 2, 1, highlight)
            rect(pen, middle + 7, 6 + i, 1, 1, BARK if leather else "#34596d")
    rect(pen, 4, 23, 15, 2, BARK)
    rod(pen, 11, 5, 2, 25, SUN)
    rod(pen, 11, 5, 21, 25, SUN)
    rod(pen, 11, 5, 23, 5, WOOD if pine else highlight)
    if pine:
        for row in range(5):
            for col in range(10):
                height = 3 + hash32(row * 21 + col) % 4
                x, y = 13 + row * 2 + col, 6 + row * 4
                rect(pen, x, y, 1, height, "#1a382d")
                rect(pen, x, y, 1, height - 2, "#55814d")
                if col % 3 != 1:
                    rect(pen, x, y, 1, 2, "#96b963")
    else:
        line(pen, 22, 7, 30, 24, highlight)
        line(pen, 20, 24, 30, 24, BARK if leather else DIM, 2)
        line(pen, 12, 5, 2, 23, CREAM if leather else "#8fb9bf")
        rect(pen, 1, 23, 2, 4, INK)
        rect(pen, 29, 23, 2, 4, INK)
    return image


def fire_ring():
    image, pen = surface()
    oval(pen, 16, 19, 14, 9, SHADOW)
    oval(pen, 16, 18, 12, 8, INK)
    oval(pen, 16, 18, 9, 5, "#44302b")
    for i in range(10):
        x = 16 + round(11 * cos(i * pi / 5))
        y = 18 + round(7 * sin(i * pi / 5))
        oval(pen, x, y, 3, 3, INK)
        oval(pen, x, y, 2, 2, "#64656a")
        rect(pen, x - 1, y - 2, 3, 2, "#a6a597")
    rod(pen, 11, 16, 20, 20, WOOD)
    rod(pen, 12, 20, 19, 16, "#bd7646")
    rect(pen, 15, 17, 3, 1, "#c4bbae")
    return image


def log_stool():
    image, pen = surface()
    oval(pen, 16, 25, 10, 3, SHADOW)
    oval(pen, 16, 23, 8, 4, INK)
    rect(pen, 8, 13, 17, 11, INK)
    rect(pen, 9, 14, 15, 10, BARK)
    oval(pen, 16, 23, 7, 2, BARK)
    for x in (10, 13, 17, 21):
        rect(pen, x, 15, 2, x % 3 + 7, WOOD)
    for a, b, color in [
        (8, 5, INK),
        (7, 4, CREAM),
        (5, 2, "#b8743c"),
        (3, 1, SUN),
        (2, 1, BARK),
    ]:
        oval(pen, 16, 13, a, b, color)
    return image


def camp_chair():
    image, pen = surface()
    oval(pen, 16, 27, 12, 2, SHADOW)
    for x in (7, 22):
        rod(pen, x, 6, x, 20, METAL)
    for x in (7, 24):
        rod(pen, x, 18, 31 - x, 27, METAL)
    rect(pen, 6, 5, 20, 10, INK)
    rect(pen, 8, 6, 16, 7, "#48836c")
    rect(pen, 8, 6, 16, 2, "#97be84")
    rect(pen, 10, 12, 12, 1, "#346253")
    rect(pen, 6, 15, 20, 6, INK)
    rect(pen, 8, 16, 16, 4, "#78a370")
    rect(pen, 8, 19, 16, 1, "#477453")
    for x in (4, 24):
        rect(pen, x, 13, 4, 7, INK)
        rect(pen, x + 1, 14, 2, 4, METAL)
    rect(pen, 15, 22, 2, 2, CREAM)
    return image


def groundsheet():
    image, pen = surface()
    rect(pen, 0, 0, 32, 32, "#355561")
    rect(pen, 0, 0, 32, 1, METAL)
    rect(pen, 0, 0, 1, 32, METAL)
    rect(pen, 1, 1, 30, 30, "#50727a")
    for x in (2, 27):
        for y in (2, 27):
            rect(pen, x, y, 3, 3, INK)
            rect(pen, x + 1, y + 1, 1, 1, METAL)
    line(pen, 5, 4, 11, 9, "#739698")
    line(pen, 27, 26, 20, 21, "#3d6169")
    line(pen, 5, 26, 11, 23, "#698990")
    return image


def cloth(flap=None):
    image, pen = surface()
    for x in range(SIZE):
        sag = round(3 * sin(x * pi / 31))
        top = 3 + sag
        bottom = 27 - sag // 2
        d = min(x, 31 - x)
        rect(pen, x, top, 1, 4 if flap == "open" else 3, CLOTH_INK)
        if flap == "open":
            rect(pen, x, top + 1, 1, 2, EDGE)
            continue
        rect(pen, x, top + 2, 1, bottom - top, CLOTH_INK)
        rect(pen, x, top + 2, 1, bottom - top - 2, BASE)
        rect(pen, x, top + 2, 1, 2, EDGE)
        rect(pen, x, bottom - 5, 1, 4, MID)
        rect(pen, x, bottom - 2, 1, 1, SHADE)
        if flap:
            rect(pen, x, top + 4, 1, 3, MID)
            rect(pen, x, top + 4, 1, 1, SHADE)
            if x in (2, 3, 9, 22, 28):
                rect(pen, x, top + 6, 1, x % 3 + 10, MID)
            if x in (4, 10, 23, 29):
                rect(pen, x, top + 6, 1, 10, EDGE)
        else:
            if d < 8:
                rect(pen, x, top + 4, 1, 15 - 2 * d, MID)
                rect(pen, x, top + 4, 1, 11 - 2 * d, SHADE)
            if 4 <= d <= 8:
                rect(pen, x, top + 4 + (d - 4) * 2, 1, 2, "#62919c")
    if flap == "closed":
        rect(pen, 5, 8, 22, 19, CLOTH_INK)
        rect(pen, 6, 8, 20, 17, MID)
        rect(pen, 7, 9, 17, 14, BASE)
        rect(pen, 6, 9, 1, 15, LIGHT)
        rect(pen, 23, 10, 1, 12, MID)
        rect(pen, 7, 23, 18, 1, EDGE)
        for x in (9, 21):
            rect(pen, x, 7, 2, 5, SHADE)
            rect(pen, x, 8, 1, 3, ROPE)
            rect(pen, x, 24, 2, 3, ROPE)
    elif flap == "open":
        for x in (0, 27):
            rect(pen, x, 5, 5, 23, CLOTH_INK)
            rect(pen, x + 1, 5, 3, 23, MID)
            rect(pen, x + 2, 5, 1, 23, EDGE)
        rect(pen, 3, 5, 26, 8, CLOTH_INK)
        rect(pen, 4, 6, 24, 6, MID)
        rect(pen, 4, 6, 24, 3, EDGE)
        rect(pen, 5, 7, 22, 1, LIGHT)
        for x in (9, 21):
            rect(pen, x - 1, 4, 4, 9, SHADE)
            rect(pen, x, 5, 2, 7, ROPE)
    rect(pen, 0, 3, 1, 25, SHADE)
    rect(pen, 0, 4, 2, 2, ROPE)
    rect(pen, 30, 4, 2, 2, ROPE)
    return image


def canvas_corner(mask):
    image, pen = surface()
    for x in range(SIZE):
        for y in range(SIZE):
            u, v = x - 4, y - 3
            depth = min(u, v)
            if not 0 <= depth < 25 or x + y < 19:
                continue
            bend = round(2 * sin(pi * max(u, v) / 28))
            edge = depth - bend
            if edge < 0:
                continue
            color = BASE
            if edge < 4:
                color = CLOTH_INK if edge < 2 else EDGE
            elif edge >= 20:
                color = CLOTH_INK if edge >= 23 else MID
            if x + y < 23:
                color = CLOTH_INK if x + y < 21 else EDGE
            if 5 <= depth < 20 and abs(u - v) < 3:
                color = MID if u < v else SHADE
            if 6 <= depth < 15 and abs(u - v) == 3:
                color = "#6795a3"
            pen.point((x, y), color)
    line(pen, 4, 4, 12, 12, "#162533")
    line(pen, 5, 4, 13, 12, ROPE)
    rect(pen, 2, 1, 5, 5, CLOTH_INK)
    rect(pen, 3, 2, 3, 3, ROPE)
    rect(pen, 4, 3, 2, 2, "#956647")
    for i in range(5):
        line(
            pen,
            8 + i,
            13 + i,
            14 + i,
            7 + i,
            CLOTH_INK if i == 0 else ROPE if i == 2 else SHADE,
        )
    line(pen, 16, 15, 26, 25, SHADE)
    if mask & W:
        image = image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    if mask & N:
        image = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    return image


def canvas(mask, flap=None):
    if not flap and mask in SUBTILES["corner"]:
        return canvas_corner(mask)
    return connected_runs(cloth(flap), mask)


def sandbags(count):
    image, pen = surface()
    rect(pen, 0, 25, 32, 4, SHADOW)
    for row in range(count - 1, -1, -1):
        for x in range(-8 if row % 2 else 0, 32, 16):
            y = 20 - row * 5
            for dx, dy, w, h, color in [
                (2, 0, 12, 8, INK),
                (0, 2, 16, 4, INK),
                (2, 1, 12, 6, "#866346"),
                (1, 2, 14, 4, "#b18e5f"),
                (3, 1, 10, 3, "#c7aa75"),
                (4, 1, 6, 1, "#edcf90"),
                (2, 3, 2, 1, "#886643"),
                (12, 4, 2, 1, "#856242"),
                (10, 2, 1, 1, "#ae8652"),
            ]:
                rect(pen, x + dx, y + dy, w, h, color)
    return image


def windbreak():
    image, pen = surface()
    oval(pen, 16, 26, 15, 2, SHADOW)
    for y in (12, 17, 22):
        rect(pen, 0, y, 32, 6, INK)
        rect(pen, 1, y + 1, 30, 4, BARK)
        rect(pen, 1, y + 1, 30, 2, WOOD)
        rect(pen, 1, y + 1, 30, 1, "#c98646")
        rect(pen, y, y + 2, 3, 1, BARK)
    for x in (4, 23):
        rect(pen, x, 8, 5, 21, INK)
        rect(pen, x + 1, 9, 3, 18, BARK)
        rect(pen, x + 1, 9, 1, 17, SUN)
        rect(pen, x + 1, 9, 3, 2, CREAM)
        rect(pen, x, 15, 5, 1, "#d1b784")
        rect(pen, x, 17, 5, 1, "#d1b784")
    return image


def connected_runs(image, mask):
    """Extend straight native runs into the neighbors present in the mask."""
    vertical = image.transpose(Image.Transpose.ROTATE_270)
    if mask == S | N:
        return vertical
    if mask in (0, E | W):
        return image
    result = Image.new("RGBA", (SIZE, SIZE))
    if mask & N:
        result.alpha_composite(vertical.crop((0, 0, 32, 16)))
    if mask & S:
        result.alpha_composite(vertical.crop((0, 16, 32, 32)), (0, 16))
    if mask & (E | W):
        # Keep the overlap solid at a junction and cap the free side of an endpoint.
        left = 0 if mask & W else 4 if not mask & (N | S) else 16
        right = 32 if mask & E else 28 if not mask & (N | S) else 16
        result.alpha_composite(image.crop((left, 0, right, 32)), (left, 0))
    if mask in (N, S):
        top, bottom = (0, 27) if mask == N else (5, 32)
        result.paste(vertical.crop((0, top, 32, bottom)), (0, top))
    return result


SIMPLE = {
    "t_leanto": lambda: lean_to(pine=True),
    "f_tarptent": lean_to,
    "f_tarptent_leather": lambda: lean_to(leather=True),
    "f_firering": fire_ring,
    "f_logstool": log_stool,
    "f_camp_chair": camp_chair,
    "f_groundsheet": groundsheet,
    "f_large_groundsheet": groundsheet,
}

CONNECTED = {
    "f_sandbag_wall": lambda mask: connected_runs(sandbags(4), mask),
    "f_sandbag_half": lambda mask: connected_runs(sandbags(2), mask),
    "f_barricade_windbreak": lambda mask: connected_runs(windbreak(), mask),
    "f_canvas_wall": canvas,
    "f_canvas_door": lambda mask: canvas(mask, "closed"),
    "f_canvas_door_o": lambda mask: canvas(mask, "open"),
    "f_large_canvas_wall": canvas,
    "f_large_canvas_door": lambda mask: canvas(mask, "closed"),
    "f_large_canvas_door_o": lambda mask: canvas(mask, "open"),
}


def apply(source):
    """Refresh named campsite sprites and register their connected shapes."""
    pending = SIMPLE.keys() | CONNECTED.keys()
    for path in sorted(source.glob("pngs_*/entries.json")):
        entries = read_json(path)
        changed = False
        for entry in entries:
            ids = entry["id"]
            targets = pending.intersection([ids] if isinstance(ids, str) else ids)
            if not targets:
                continue
            (key,) = targets
            pending.remove(key)
            stem = entry["fg"]
            if key in SIMPLE:
                SIMPLE[key]().save(path.with_name(stem + ".png"))
                continue
            draw = CONNECTED[key]
            draw(0).save(path.with_name(stem + ".png"))
            children = []
            for shape, masks in SUBTILES.items():
                files = []
                for mask in masks:
                    name = stem if mask == 0 else f"{stem}_join_{mask:02}"
                    if mask:
                        draw(mask).save(path.with_name(name + ".png"))
                    files.append(name)
                children.append({"id": shape, "fg": files})
            entry.update(multitile=True, rotates=True, additional_tiles=children)
            changed = True
        if changed:
            write_json(path, entries)
    if pending:
        raise ValueError(f"Missing campsite registrations {sorted(pending)}")
