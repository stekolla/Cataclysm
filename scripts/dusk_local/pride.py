"""Draw the bundled pride flags for the Dusk local map."""

from PIL import Image, ImageDraw


INK = "#081922"
STEEL = "#72969c"
PALE_STEEL = "#b6d0ca"
WOOD = "#805746"
GOLD = "#ffcf78"
CREAM = "#fff1cc"

# Preserve the order and contrast of the bands at the scale of a 32-pixel tile.
PALETTES = {
    "trans": ("#75b7d1", "#e5a1b1", "#f4eddc", "#e5a1b1", "#75b7d1"),
    "rainbow": ("#ba4f52", "#e88a53", "#f6cc63", "#6e9c66", "#4f78ae", "#8b629c"),
    "aromantic": ("#4e8859", "#9eb16c", "#f1edd8", "#959a9d", "#24303d"),
    "asexual": ("#26303d", "#8d919b", "#f1e9da", "#855597"),
    "bisexual": ("#c44b7e", "#c44b7e", "#92558d", "#5370ab", "#5370ab"),
    "intersex": ("#efc358",),
    "lesbian": (
        "#a94c38",
        "#d57550",
        "#edaa75",
        "#f1e6d9",
        "#d8909c",
        "#b45e82",
        "#883b6f",
    ),
    "enby": ("#ecc865", "#f3e9d8", "#9b75be", "#22293a"),
    "pansexual": ("#db608c", "#edbd60", "#5ba9cf"),
    "gay": (
        "#377e74",
        "#589a86",
        "#a3c6ad",
        "#efe8da",
        "#8daec8",
        "#5b7cab",
        "#4d5890",
    ),
    "genderfluid": ("#df87a9", "#f3e9dc", "#a06aaa", "#262b38", "#5676ae"),
    "autism": ("#9d3f4a", "#b55149", "#cb6c4a", "#d88756", "#b75446"),
}


def shadow(color):
    red, green, blue = (int(color[index : index + 2], 16) for index in (1, 3, 5))
    return (red * 3 // 4, green * 3 // 4, blue * 3 // 4, 255)


def cloth(painter, x, y, width, height, flag, silhouette="banner"):
    """Draw striped cloth with an outline and a shaded fold."""
    bands = PALETTES[flag]
    center = None
    for column in range(-1, width + 1):
        cloth_column = min(max(column, 0), width - 1)
        if silhouette == "cape":
            shift = (width - cloth_column) // 4
            rise = (width - 1 - cloth_column) // 5
        else:
            shift = int(width // 3 <= cloth_column < 2 * width // 3)
            rise = int(silhouette == "rolled" and cloth_column >= width - 3)
        top, bottom = y + shift, y + shift + height - 1 - rise
        painter.line((x + column, top - 1, x + column, bottom + 1), fill=INK)
    for column in range(width):
        if silhouette == "cape":
            shift = (width - column) // 4
            rise = (width - 1 - column) // 5
        else:
            shift = int(width // 3 <= column < 2 * width // 3)
            rise = int(silhouette == "rolled" and column >= width - 3)
        for row in range(height - rise):
            color = bands[min(row * len(bands) // (height - rise), len(bands) - 1)]
            if column == width - 1 or column in range(
                2 * width // 3, 2 * width // 3 + 2
            ):
                color = shadow(color)
            painter.point((x + column, y + shift + row), fill=color)
        if column == width // 2:
            center = x + column, y + shift + (height - rise) // 2

    cx, cy = center
    if flag == "intersex":
        painter.ellipse((cx - 2, cy - 2, cx + 2, cy + 2), outline="#805297")
    elif flag == "autism":
        painter.line(
            [
                (cx, cy),
                (cx - 2, cy - 2),
                (cx - 3, cy - 2),
                (cx - 4, cy - 1),
                (cx - 4, cy + 1),
                (cx - 3, cy + 2),
                (cx - 2, cy + 2),
                (cx + 2, cy - 2),
                (cx + 3, cy - 2),
                (cx + 4, cy - 1),
                (cx + 4, cy + 1),
                (cx + 3, cy + 2),
                (cx + 2, cy + 2),
                (cx, cy),
            ],
            fill=GOLD,
        )


def pole(painter, x, top, bottom, material):
    color, light = (STEEL, PALE_STEEL) if material == "metal" else (WOOD, "#b98458")
    painter.rectangle((x - 1, top, x + 2, bottom), fill=INK)
    painter.line((x, top + 1, x, bottom - 1), fill=light)
    painter.line((x + 1, top + 1, x + 1, bottom - 1), fill=color)


def draw(folder):
    """Write named 32-pixel sprites and return their tileset definitions."""
    folder.mkdir(parents=True, exist_ok=True)
    tiles = []

    def new_sprite():
        image = Image.new("RGBA", (32, 32))
        return image, ImageDraw.Draw(image)

    def save(image, name):
        image.save(folder / f"{name}.png")
        return name

    image, painter = new_sprite()
    painter.rectangle((11, 24, 19, 27), outline=INK, fill=STEEL)
    painter.line([(14, 24), (14, 16), (17, 12)], fill=INK, width=3)
    painter.line([(14, 23), (14, 16), (17, 13)], fill=WOOD)
    broken_mount = save(image, "pride_mounted_broken")

    for flag in PALETTES:
        item = f"{flag}_flag"
        image, painter = new_sprite()
        painter.ellipse((5, 21, 26, 26), fill=(8, 25, 34, 110))
        cloth(painter, 5, 8, 22, 14, flag, "rolled")
        tiles.append({"id": item, "fg": save(image, f"pride_{item}"), "rotates": False})

        image, painter = new_sprite()
        cloth(painter, 4, 9, 15, 14, flag, "cape")
        painter.line((10, 10, 18, 10), fill=INK, width=2)
        painter.point((15, 10), fill=GOLD)
        worn = f"overlay_worn_{item}"
        tiles.append(
            {"id": worn, "fg": save(image, f"pride_worn_{item}"), "rotates": False}
        )

        image, painter = new_sprite()
        cloth(painter, 18, 10, 12, 9, flag, "rolled")
        wielded = f"overlay_wielded_{item}"
        tiles.append(
            {
                "id": wielded,
                "fg": save(image, f"pride_wielded_{item}"),
                "rotates": False,
            }
        )

        for material in ("metal", "wood"):
            image, painter = new_sprite()
            painter.ellipse((3, 25, 15, 30), fill=(8, 25, 34, 110))
            pole(painter, 7, 1, 29, material)
            cloth(painter, 10, 4, 18, 13, flag)
            painter.point((7, 2), fill=CREAM if material == "metal" else GOLD)
            furniture = f"f_{item}_{material}"
            tiles.append(
                {
                    "id": furniture,
                    "fg": save(image, f"pride_{item}_{material}"),
                    "rotates": False,
                }
            )

        image, painter = new_sprite()
        painter.rectangle((11, 24, 19, 27), outline=INK, fill=STEEL)
        pole(painter, 14, 5, 26, "wood")
        cloth(painter, 17, 7, 13, 12, flag)
        mounted = f"vp_mounted_{item}"
        tiles.append(
            {
                "id": mounted,
                "fg": save(image, f"pride_mounted_{item}"),
                "rotates": True,
                "multitile": True,
                "additional_tiles": [{"id": "broken", "fg": broken_mount}],
            }
        )

    return tiles
