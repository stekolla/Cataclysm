"""Draw a stepped margin on the receiving side of a visible terrain boundary."""

import math
import random
from excavations import CORNERS, pit
from PIL import Image
from connections import SUBTILES, S, E, W, N


def water(mask, color):
    image = Image.new("RGBA", (32, 32))
    for direction in (S, E, W, N):
        if not mask & direction:
            continue
        for i in range(32):
            # Match ends and break up the outline without dithering the interior.
            step = (1, 1, 0, 0, 2, 3, 2, 1, 0, 0, 1, 2, 2, 0, 1, 1)[i // 2]
            for j, alpha in enumerate([245] * step + [214, 177, 125, 85, 42, 20]):
                x, y = {S: (i, 31 - j), E: (31 - j, i), W: (j, i), N: (i, j)}[direction]
                if image.getpixel((x, y))[3] < alpha:
                    image.putpixel((x, y), (*color, alpha))
    return image


def ground(mask, color, diagonal):
    image = Image.new("RGBA", (32, 32))
    rng = random.Random(312)
    for y in range(32):
        for x in range(32):
            u, v = (x // 2 * 2) * math.tau / 32, (y // 2 * 2) * math.tau / 32
            # Warp the boundary in the same direction on both sides of a join.
            dx = (
                x
                + 0.5
                + 2.4 * math.sin(v)
                + 1.4 * math.sin(3 * v + u)
                + math.sin(4 * v - 2 * u)
            )
            dy = (
                y
                + 0.5
                + 2.4 * math.cos(u)
                + 1.4 * math.sin(3 * u - v)
                + math.cos(4 * u + 2 * v)
            )
            weights = {
                k: max(0, (8 - d) / 16)
                for k, d in ((S, 32 - dy), (E, 32 - dx), (W, dx), (N, dy))
            }
            if diagonal:
                weight = sum(
                    weights[a] * weights[b]
                    for i, (a, b) in enumerate(CORNERS)
                    if mask & (1 << i)
                )
            else:
                weight = 1 - math.prod(1 - w for k, w in weights.items() if mask & k)
            weight += rng.uniform(-0.085, 0.085) * weight * (1 - weight) * 4
            alpha = round(weight * 6) * 42
            if alpha:
                image.putpixel((x, y), (*color, alpha))
    return image


def draw(folder):
    entries = []

    def layer(key, draw_frame):
        children = []
        for shape, masks in SUBTILES.items():
            if shape == "unconnected":
                continue
            frames = []
            for mask in masks:
                frame = f"{key}_{mask:02}"
                draw_frame(mask).save(folder / (frame + ".png"))
                frames.append(frame)
            children.append({"id": shape, "fg": frames})
        entries.append(
            {
                "id": key,
                "fg": key + "_01",
                "multitile": True,
                "rotates": True,
                "additional_tiles": children,
            }
        )

    for name, color in (
        ("water", (44, 98, 110)),
        ("salt", (50, 115, 129)),
        ("pool", (49, 115, 140)),
    ):
        layer("dusk_margin_" + name, lambda mask: water(mask, color))
    for name, color in (
        ("grass", (45, 81, 72)),
        ("dead", (86, 89, 65)),
        ("dirt", (87, 71, 63)),
    ):
        layer("dusk_margin_" + name, lambda mask: ground(mask, color, False))
        layer("dusk_corner_" + name, lambda mask: ground(mask, color, True))
    layer("dusk_corner_shallow", lambda mask: pit(0, mask, False))
    layer("dusk_corner_deep", lambda mask: pit(0, mask, True))
    return entries
