"""Exercise 19 storage and salvage."""

from materials import (
    CARD,
    INK,
    LOG,
    OAK,
    STEEL,
    Material,
    contact,
    foreground,
    fragment,
    latch,
    panel,
    rail,
)

BRICK = Material("#edab75", "#bb6644", "#914236", "#552f32")
FAMILIES = {
    "Storage": [
        "f_crate_c",
        "f_crate_o",
        "f_cardboard_box",
        "f_chest",
        "f_foot_locker",
    ],
    "Salvage": ["f_rubble", "f_rubble_rock", "f_wreckage", "f_ash"],
    "Waste": ["f_rubble_landfill", "f_rubble_water"],
}
SAMPLES = [
    "f_wreckage",
    "f_crate_o",
    "f_ash",
    "f_chest",
    "f_rubble",
    "f_foot_locker",
    "f_rubble_water",
    "f_crate_c",
]
SCENES = [
    ("t_floor", ["A.B.C", "..@..", "D...E"]),
    ("t_concrete", ["FF..H", "..@.H", "G..II"]),
    ("t_dirt", ["JJ..~", ".@.~~", "..~KK"]),
]


def storage(key):
    image, pen = foreground()
    contact(pen, (2, 22, 30, 30))
    if key in ("f_crate_c", "f_crate_o"):
        panel(pen, (3, 4, 28, 27), 17, OAK, upright=True)
        pen.rectangle((5, 6, 26, 15), LOG.seam, OAK.edge)
        if key == "f_crate_o":
            pen.rectangle((6, 7, 25, 13), INK)
            pen.line((6, 14, 25, 14), LOG.face)
        else:
            for x in range(6, 25, 5):
                pen.rectangle((x, 7, x + 3, 14), OAK.face)
            pen.line((6, 14, 25, 7), OAK.top, 3)
            pen.line((6, 13, 25, 6), OAK.edge)
        pen.rectangle((4, 24, 27, 26), OAK.top, OAK.seam)
    elif key == "f_cardboard_box":
        panel(pen, (4, 5, 27, 27), 16, CARD)
        pen.rectangle((14, 6, 17, 20), CARD.edge)
        pen.line((16, 6, 16, 15), CARD.face)
        pen.rectangle((7, 19, 11, 22), "#dfd2a7")
    else:
        metal = key == "f_foot_locker"
        top = 10 if metal else 6
        panel(pen, (2, top, 29, 26), 17, STEEL if metal else OAK)
        for x in (6, 23):
            pen.rectangle((x, top + 1, x + 2, 25), STEEL.seam, INK)
            pen.line((x + 1, top + 2, x + 1, 16), STEEL.top)
            pen.point((x + 1, 23), STEEL.edge)
        if metal:
            rail(pen, [(12, 21), (12, 23), (19, 23), (19, 21)], width=1)
            for x in (7, 24):
                latch(pen, x, 16)
        else:
            for y in (10, 14):
                pen.line((9, y, 22, y), OAK.face)
            latch(pen, 16, 15, CARD)
    return image


def debris(key):
    image, pen = foreground()
    water = key == "f_rubble_water"
    if not water:
        contact(pen, (1, 15, 30, 28))
    if key == "f_ash":
        pen.ellipse((4, 15, 27, 25), "#44434a")
        pen.polygon(
            [(5, 20), (11, 16), (15, 13), (23, 17), (25, 21), (14, 23)], "#868385"
        )
        for x, y in [(3, 22), (9, 20), (15, 16), (23, 24), (28, 19), (12, 18)]:
            pen.line((x, y, x + 1, y), "#d0c9b8")
        pen.line((11, 19, 17, 21), INK, 2)
        pen.line((17, 18, 22, 16), INK, 2)
    elif key == "f_wreckage":
        rail(pen, [(5, 13), (10, 8), (21, 19), (28, 11)], STEEL)
        rail(pen, [(3, 22), (12, 14), (18, 22), (26, 23)], BRICK)
        pen.polygon([(6, 18), (19, 11), (25, 19), (12, 25)], STEEL.top, INK)
        for x in (9, 13, 17):
            rail(pen, [(x, 18 - (x - 9) // 2), (x + 4, 23 - (x - 9) // 2)], width=1)
        pen.ellipse((18, 16, 26, 24), STEEL.face, INK)
        pen.ellipse((20, 18, 24, 22), INK, STEEL.edge)
    elif key in ("f_rubble", "f_rubble_rock"):
        for args in [
            (3, 15, 11, 9),
            (10, 10, 11, 10),
            (18, 13, 9, 9),
            (8, 19, 10, 8),
            (19, 20, 9, 6),
            (2, 24, 5, 4),
        ]:
            fragment(pen, *args)
        if key == "f_rubble":
            rail(pen, [(6, 10), (19, 20), (27, 18)], OAK, 2)
            for x, y in [(4, 17), (13, 21), (17, 10)]:
                panel(pen, (x, y, x + 8, y + 5), y + 3, BRICK)
    else:
        if not water:
            pen.ellipse((3, 11, 28, 25), "#715141", INK)
            pen.ellipse((7, 9, 20, 16), "#59744c")
            for x in (9, 12, 15):
                pen.line((x, 12, x - 2, 8), "#acbf6e")
        for x, y in [(5, 17), (18, 11), (15, 21)]:
            pen.rectangle((x, y, x + 6, y + 4), CARD.edge, INK)
            pen.line((x + 2, y + 1, x + 2, y + 3), BRICK.face)
            if water:
                pen.line((x - 2, y + 4, x + 8, y + 4), "#9bd4d2")
        pen.rectangle((9, 12, 14, 14), "#61ab89", INK)
        pen.point((15, 13), "#f0dfba")
    return image


def proposals():
    return {
        key: storage(key) if family == "Storage" else debris(key)
        for family, keys in FAMILIES.items()
        for key in keys
    }
