"""Draw a stepped margin on the receiving side of a visible terrain boundary."""

from PIL import Image
from connections import SUBTILES, S, E, W, N


def margin(mask, color, grassy):
    image = Image.new("RGBA", (32, 32))
    for direction in (S, E, W, N):
        if not mask & direction:
            continue
        for i in range(32):
            # Match ends and break up the outline without dithering the interior.
            step = (1, 1, 0, 0, 2, 3, 2, 1, 0, 0, 1, 2, 2, 0, 1, 1)[i // 2]
            for j, alpha in enumerate([245] * step + [214, 177, 125, 85, 42, 20]):
                x, y = {S: (i, 31 - j), E: (31 - j, i), W: (j, i), N: (i, j)}[direction]
                if grassy and (i * 17 + j * 31) % 23 == 0:
                    alpha = min(255, alpha + 65)
                if image.getpixel((x, y))[3] < alpha:
                    image.putpixel((x, y), (*color, alpha))
    return image


def draw(folder):
    entries = []
    for name, color in (
        ("grass", (45, 81, 72)),
        ("water", (44, 98, 110)),
        ("salt", (50, 115, 129)),
        ("pool", (49, 115, 140)),
    ):
        key = "dusk_margin_" + name
        children = []
        for shape, masks in SUBTILES.items():
            if shape == "unconnected":
                continue
            frames = []
            for mask in masks:
                frame = f"{key}_{mask:02}"
                margin(mask, color, name == "grass").save(folder / (frame + ".png"))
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
    return entries
