"""Join the banks of open pits. Hazard and cover art stays independent."""

import math
import random

from PIL import Image, ImageDraw
from cata_json import read_json, write_json
from connections import SUBTILES, S, E, W, N

# Corner bit order matches the renderer, separate from the cardinal mask.
CORNERS = ((S, E), (N, E), (N, W), (S, W))


def bank(x, y, edges, corners, deep):
    distances = {S: 31.5 - y, E: 31.5 - x, W: x + 0.5, N: y + 0.5}
    depth, normal = min(
        ((distances[k], k) for k in distances if edges & k), default=(99, 0)
    )
    for bit, (v, h) in enumerate(CORNERS):
        a, b = distances[v], distances[h]
        if corners & (1 << bit):
            d = math.hypot(a, b)
        elif edges & v and edges & h and max(a, b) < 11:
            d = 11 - math.hypot(11 - a, 11 - b)
        else:
            continue
        if d < depth:
            depth, normal = d, v if a >= b else h

    # Periodic roughness keeps courses continuous at cell boundaries.
    u, v = x * math.tau / 32, y * math.tau / 32
    d = math.floor(
        depth
        + 0.65 * math.sin(2 * u + v)
        + 0.5 * math.sin(3 * v - u)
        + 0.3 * math.sin(5 * u + 4 * v)
    )
    if corners and d >= 14:
        return None
    if d < 1:
        return "59483e"
    if d <= 2:
        return "35262a"
    if d <= 4:
        return "c68c59" if normal == N else "a67450"
    if d == 5:
        return "654031"
    bottom = 11 if normal == N else 6 if normal == S else 8
    if d < bottom:
        if normal == N:
            if (x + (y // 5)) % 16 in (2, 3, 12):
                return "50312a"
            return "925638" if d == 7 else "77462f"
        return "54332a"
    if d == bottom:
        return "161a23" if deep else "492f2b"
    if deep:
        return "091925" if d < 13 else "10202a"
    return "784c39" if d < 14 and normal == N else "926246"


def pit(edges, corners, deep, variant=0):
    image = Image.new("RGBA", (32, 32))
    rng = random.Random(602 + variant)
    for y in range(32):
        for x in range(32):
            color = bank(x, y, edges, corners, deep)
            if color:
                noise = rng.choice((-1, 0, 0, 0, 1))
                image.putpixel((x, y), tuple(c + noise for c in bytes.fromhex(color)))
    if not corners:
        pen = ImageDraw.Draw(image)
        for _ in range(5):
            x, y = rng.randrange(2, 26), rng.randrange(2, 29)
            floor = 16 if deep else 146
            if abs(image.getpixel((x, y))[0] - floor) <= 1:
                length = rng.randrange(1, 5)
                pen.line((x, y, x + length, y), "#0b1b25" if deep else "#845438")
                pen.line(
                    (x + 1, y + 1, x + length, y + 1), "#162630" if deep else "#a36f50"
                )
    return image


def apply(source):
    path = source / "pngs_wilds_32x32" / "entries.json"
    extra = source / "pngs_transitions_32x32"
    entries = read_json(path)
    for entry in entries:
        if entry["id"] not in ("t_pit", "t_pit_shallow"):
            continue
        deep = entry["id"] == "t_pit"
        stem = entry["fg"]
        pit(15, 0, deep).save(path.with_name(stem + ".png"))
        children = []
        for shape, masks in SUBTILES.items():
            frames = []
            for mask in masks:
                name = stem if not mask else f"{stem}_join_{mask}"
                if mask:
                    pit(15 ^ mask, 0, deep).save(extra / (name + ".png"))
                frames.append(name)
            if shape == "center":
                frames = [{"sprite": frames[0], "weight": 1}]
                for variant in range(1, 5):
                    name = f"{stem}_floor_{variant}"
                    pit(0, 0, deep, variant).save(extra / (name + ".png"))
                    frames.append({"sprite": name, "weight": 1})
            children.append({"id": shape, "fg": frames, "bg": entry["bg"]})
        entry.update(multitile=True, rotates=True, additional_tiles=children)
    write_json(path, entries)
