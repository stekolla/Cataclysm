"""Draw irregular cut edges, feathered vegetation and scattered soil grains."""

import math
import random
from functools import lru_cache
from excavations import CORNERS, pit
from ground_materials import EDGE_STYLES
from PIL import Image
from connections import SUBTILES, S, E, W, N


@lru_cache(None)
def contour(mask, diagonal, phase, soft):
    # Four world-aligned quadrants of a periodic 64px displacement field.
    # The two cells sharing a border sample the same curve, even as the camera moves.
    image = Image.new("L", (32, 32))
    rng = random.Random(312 + phase)
    for y in range(32):
        for x in range(32):
            u = ((phase & 1) * 32 + x // 2 * 2) * math.tau / 64
            v = ((phase >> 1) * 32 + y // 2 * 2) * math.tau / 64
            dx = (
                x
                + 0.5
                + 2.7 * math.sin(2 * v + 0.6) * math.cos(u)
                + 1.9 * math.sin(3 * v - u + 1)
                + 0.95 * math.sin(5 * v + 2 * u)
            )
            dy = (
                y
                + 0.5
                + 2.7 * math.sin(2 * u - 0.9) * math.cos(v)
                + 1.9 * math.sin(3 * u + v - 0.4)
                + 0.95 * math.sin(5 * u - 2 * v)
            )
            # Bring the curves together where four cells meet.
            dx = x + 0.5 + (dx - x - 0.5) * min(y, 31 - y, 7) / 7
            dy = y + 0.5 + (dy - y - 0.5) * min(x, 31 - x, 7) / 7
            weights = {
                k: max(0, (11 - d) / 22)
                for k, d in ((S, 32 - dy), (E, 32 - dx), (W, dx), (N, dy))
            }
            if diagonal:
                # A lone diagonal fills only the tip of a concave corner.
                weight = 2.6 * sum(
                    weights[a] * weights[b]
                    for i, (a, b) in enumerate(CORNERS)
                    if mask & (1 << i)
                )
            else:
                weight = 1 - math.prod(1 - w for k, w in weights.items() if mask & k)
            if soft:
                alpha = min(
                    1, max(0, 0.5 + 1.88 * (weight - 0.5) + rng.uniform(-0.095, 0.095))
                )
                alpha = round(round(alpha * 8) * 255 / 8)
            else:
                alpha = 255 if weight >= 0.5 else 0
            image.putpixel((x, y), alpha)
    return image


def ground(mask, color, diagonal, phase, style):
    alpha = contour(mask, diagonal, phase, style == "soft")
    image = Image.new("RGBA", (32, 32), color)
    image.putalpha(alpha)
    if style == "fleck":
        # Scatter a few one- or two-pixel crumbs just beyond the dirt silhouette.
        for direction in (S, E, W, N):
            if not mask & direction:
                continue
            rng = random.Random(151 * phase + direction)
            for start in (5, 13, 21):
                along = start + rng.randrange(6)

                def at(d):
                    return {
                        S: (along, 31 - d),
                        E: (31 - d, along),
                        W: (d, along),
                        N: (along, d),
                    }[direction]

                depth = 0
                while depth < 8 and alpha.getpixel(at(depth)):
                    depth += 1
                x, y = at(depth + rng.randrange(1, 5))
                image.putpixel((x, y), (110, 83, 66, 230))
                if rng.randrange(2):
                    image.putpixel((x + 1, y), (*color, 225))
    return image


def mask_variants():
    for phase in range(4):
        for style in EDGE_STYLES:
            yield f"dusk_margin_mask_{style}_{phase}", False, phase, style
        yield f"dusk_corner_mask_soft_{phase}", True, phase, "soft"


def add_packed_masks(config):
    sheet = next(
        sheet for sheet in config["tiles-new"] if sheet["file"] == "transitions.png"
    )
    tiles = {entry["id"]: entry for entry in sheet["tiles"]}
    indices = set()
    for key, _, _, _ in mask_variants():
        if key not in tiles:
            raise ValueError(f"Packed Dusk tileset is missing ground mask {key}")
        for tile in [tiles[key], *tiles[key]["additional_tiles"]]:
            sprites = tile["fg"]
            indices.update(sprites if isinstance(sprites, list) else [sprites])
    sheet["ground_masks"] = sorted(indices)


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

    # White pixels take the adjacent material's color. Fixed-color dirt grains
    # retain their RGB, and all pixels keep their original alpha.
    for key, diagonal, phase, style in mask_variants():
        layer(
            key,
            lambda mask: ground(mask, (255, 255, 255), diagonal, phase, style),
        )

    layer("dusk_corner_shallow", lambda mask: pit(0, mask, False))
    layer("dusk_corner_deep", lambda mask: pit(0, mask, True))
    return entries
