"""Exercise 20. Fixtures and processing states."""

from materials import INK, LOG, OAK, STEEL, STONE, contact, foreground, panel, rail

FAMILIES = {
    "Heating": ["f_fireplace", "f_woodstove", "f_brazier"],
    "Metalwork": ["f_forge", "f_anvil", "f_forge_rock"],
    "Processing": [
        "f_still",
        "f_smoking_rack",
        "f_smoking_rack_active",
        "f_kiln_empty",
        "f_kiln_full",
        "f_kiln_metal_empty",
        "f_kiln_metal_full",
    ],
}
SAMPLES = [
    "f_anvil",
    "f_kiln_full",
    "f_woodstove",
    "f_smoking_rack_active",
    "f_brazier",
    "f_still",
    "f_fireplace",
    "f_forge",
]
SCENES = [
    ("t_floor", ["A..B.", "..@..", "G...C"]),
    ("t_concrete", ["D.E.F", "..@..", "H...I"]),
    ("t_dirt", ["J...K", "..@..", "L...M"]),
]


def masonry(pen, box):
    x, y, end, bottom = box
    pen.rectangle(box, STONE.seam, INK)
    for row in range(y + 1, bottom, 5):
        start = x + 1 if (row - y - 1) % 10 == 0 else x - 3
        for col in range(start, end, 8):
            a, b = max(x + 1, col), min(end - 1, col + 6)
            if b > a:
                pen.rectangle((a, row, b, min(bottom - 1, row + 3)), STONE.face)
                pen.line((a, row, b, row), STONE.top)


def feet(pen, left, right, top):
    for x in (left, right):
        pen.rectangle((x, top, x + 3, 28), STEEL.seam, INK)
        pen.line((x + 1, top + 1, x + 1, 26), STEEL.top)


def heating(pen, key):
    if key == "f_fireplace":
        masonry(pen, (4, 5, 27, 26))
        panel(pen, (2, 3, 29, 9), 6, OAK)
        pen.rectangle((9, 14, 22, 25), INK)
        pen.rectangle((11, 12, 20, 15), INK)
        pen.line((11, 21, 20, 23), LOG.top, 3)
        pen.line((11, 23, 20, 20), LOG.edge)
        pen.rectangle((2, 25, 29, 28), STONE.top, INK)
    elif key == "f_woodstove":
        feet(pen, 7, 21, 21)
        pen.rectangle((18, 2, 23, 12), STEEL.seam, INK)
        pen.line((19, 3, 19, 10), STEEL.top)
        pen.rectangle((17, 2, 24, 4), STEEL.face, INK)
        panel(pen, (5, 10, 26, 25), 15, STEEL)
        pen.ellipse((9, 11, 16, 14), STEEL.seam, INK)
        pen.rectangle((8, 16, 22, 23), INK, STEEL.top)
        pen.line((21, 18, 24, 18), OAK.edge)
        for x in (11, 14, 17):
            pen.line((x, 21, x + 1, 21), STEEL.face)
    else:
        for x in (8, 23):
            rail(pen, [(15, 18), (x, 27)], width=1)
        pen.ellipse((5, 10, 26, 22), STEEL.face, INK)
        pen.ellipse((4, 8, 27, 17), STEEL.top, INK)
        pen.ellipse((6, 10, 25, 15), INK, STEEL.edge)
        for x in (9, 14, 19):
            pen.line((x, 13, x + 2, 12), STONE.seam, 2)


def smithing(pen, key):
    if key == "f_anvil":
        panel(pen, (7, 21, 24, 28), 24, LOG, upright=True)
        pen.polygon(
            [(8, 12), (24, 12), (20, 17), (20, 19), (24, 22), (7, 22), (12, 18)],
            STEEL.face,
            INK,
        )
        pen.line((10, 21, 21, 21), STEEL.top)
        pen.polygon(
            [
                (2, 10),
                (10, 10),
                (10, 7),
                (28, 7),
                (28, 13),
                (22, 13),
                (20, 15),
                (9, 15),
                (4, 13),
            ],
            STEEL.top,
            INK,
        )
        pen.line((11, 8, 27, 8), STEEL.edge)
        pen.line((4, 11, 11, 11), STEEL.edge)
        pen.rectangle((23, 9, 24, 10), INK)
        return
    if "rock" in key:
        masonry(pen, (3, 14, 26, 27))
    else:
        feet(pen, 5, 21, 18)
        pen.line((8, 24, 22, 24), STEEL.face, 2)
    pen.rectangle((7, 2, 13, 9), STEEL.seam, INK)
    pen.line((8, 3, 8, 7), STEEL.top)
    pen.polygon([(2, 12), (7, 6), (14, 6), (20, 12)], STEEL.face, INK)
    pen.line((5, 10, 8, 7), STEEL.top)
    pen.rectangle((3, 12, 5, 16), INK)
    panel(pen, (2, 14, 26, 21), 18, STEEL)
    pen.rectangle((5, 14, 20, 17), INK)
    for x in (6, 10, 14):
        pen.line((x, 15, x + 2, 15), STONE.seam)
    pen.polygon([(16, 15), (25, 6), (30, 9), (28, 13)], LOG.top, INK)
    pen.line((18, 14, 26, 7), OAK.edge)
    pen.line((22, 13, 28, 11), OAK.top)
    pen.line((10, 16, 28, 21), INK, 3)
    pen.line((9, 16, 28, 21), STEEL.edge)
    pen.line((18, 18, 29, 16), STEEL.edge)
    pen.point((18, 18), OAK.edge)


def kiln(pen, key):
    metal = "metal" in key
    if metal:
        pen.rounded_rectangle((5, 6, 26, 27), 4, STEEL.face, INK)
        pen.rectangle((7, 10, 10, 24), STEEL.top)
        for y in (14, 23):
            pen.rectangle((4, y, 27, y + 2), STEEL.top, INK)
    else:
        for i, (x, y) in enumerate([(2, 21), (2, 16), (4, 11), (7, 6)]):
            pen.rounded_rectangle((x, y, 31 - x, y + 6), 2, STONE.face, INK)
            pen.line((x + 2, y + 1, 29 - x, y + 1), STONE.top)
            for a in range(x + 4 + i % 2 * 2, 30 - x, 7):
                pen.line((a, y + 1, a, y + 4), STONE.seam)
    pen.ellipse((6, 4, 25, 12), STEEL.top if metal else STONE.top, INK)
    pen.ellipse((8, 5, 23, 10), INK)
    if key.endswith("_full"):
        pen.ellipse((6, 4, 25, 11), STEEL.face, INK)
        pen.arc((7, 5, 24, 10), 180, 350, STEEL.edge)
        pen.rectangle((12, 2, 19, 6), INK)
        pen.rectangle((14, 4, 17, 5), STEEL.face)
        pen.line((13, 3, 18, 3), OAK.edge)
        pen.rectangle((14, 10, 17, 13), OAK.top, INK)
    for x in [11, 15, 19]:
        pen.rectangle((x, 20, x + 1, 22), INK)


def processing(pen, key):
    if key.startswith("f_kiln"):
        kiln(pen, key)
    elif key == "f_still":
        pen.ellipse((3, 10, 17, 26), LOG.top, INK)
        pen.line((6, 15, 6, 21), OAK.edge, 2)
        pen.rectangle((7, 7, 13, 12), OAK.top, INK)
        rail(pen, [(10, 8), (10, 5), (21, 5), (24, 10)], OAK, 1)
        pen.rectangle((19, 12, 28, 26), STEEL.face, INK)
        for y in (11, 14, 17, 20):
            pen.ellipse((18, y, 29, y + 3), OAK.top, INK)
            pen.line((20, y + 1, 26, y + 1), OAK.edge)
        pen.line((24, 23, 24, 26), STEEL.edge)
    else:
        active = key.endswith("_active")
        pen.ellipse((5, 20, 26, 28), STEEL.face, INK)
        pen.ellipse((7, 21, 24, 25), INK)
        for x in (5, 24):
            rail(pen, [(x, 7), (x, 26)], OAK)
        rail(pen, [(3, 7), (27, 7)], OAK)
        for x in (10, 15, 20):
            pen.line((x, 8, x, 13), STEEL.edge)
            pen.line((x, 13, x + 2, 13), STEEL.top)
        if active:
            for x in (10, 15, 19):
                pen.line((x, 23, x + 2, 22), "#f38449", 2)
            for x, y in [(10, 14), (17, 11)]:
                pen.line(
                    [(x, y + 6), (x + 2, y + 4), (x - 1, y + 1), (x, y - 2)],
                    "#b6c4bb",
                    2,
                )


def proposals():
    art = {}
    for family, draw in zip(FAMILIES, (heating, smithing, processing), strict=True):
        for key in FAMILIES[family]:
            image, pen = foreground()
            wide = key.startswith(("f_forge", "f_kiln"))
            contact(pen, (3, 24, 28, 29) if wide else (4, 24, 27, 29))
            draw(pen, key)
            art[key] = image
    return art
