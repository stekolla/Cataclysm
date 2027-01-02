"""Side and rear views of Dusk storage furniture.

The production assembler keeps existing south views, including weighted
variations, where the material already reads correctly. Each side shows a
sliver of the usable face at its edge.
"""

from materials import INK, Material, foreground, panel
from PIL import ImageOps

PINE = Material("#c89065", "#99694d", "#825741", "#493232")
OAK = Material("#dba174", "#b27b54", "#865740", "#4a3436")
STEEL = Material("#94b9bd", "#658b99", "#466675", "#2d4757")
PLASTIC = Material("#b2beb1", "#788881", "#606e6e", "#37484d")
GRAY = Material("#c0c1ac", "#89958d", "#647574", "#404e54")
GOLD = "#e9b674"
CAVITY = "#182e38"
GLASS = "#527886"
REFLECTION = "#7dafb4"


def shell(pen, material, side, *, top=2, depth=5, left=3, right=28):
    """Draw the body and keep thickness consistent when turning."""
    bounds = (left, top, right, 29)
    panel(pen, bounds, top + depth, material)
    if side:
        pen.rectangle((right - 4, top + depth, right - 1, 28), material.seam)
    return bounds


def slats(pen, material, ys, left=5, right=26):
    for y in ys:
        pen.line((left, y, right, y), material.seam)
        pen.line((left + 1, y + 1, right - 1, y + 1), material.top)


def wood_cabinet(pen, side, kind):
    top = 3
    if kind == "dresser":
        top = 6
    elif kind == "wardrobe":
        top = 1
    left, right = (6, 26) if side else (2, 29)
    shell(pen, OAK, side, top=top, depth=4, left=left, right=right)
    if side:
        pen.rectangle((9, top + 6, 20, 26), PINE.face, OAK.seam)
        pen.line((10, top + 7, 19, top + 7), OAK.top)
        if kind == "wardrobe":
            pen.line((24, top + 11, 24, 22), OAK.top)
            pen.line((26, 15, 27, 17), GOLD)
        else:
            for y in (20, 25):
                pen.line((23, y - 2, 26, y - 2), PINE.top)
                pen.point((27, y), GOLD)
            if kind == "entertainment":
                pen.rectangle((24, top + 6, 26, 17), CAVITY)
        return
    pen.rectangle((5, top + 5, 26, 26), PINE.face, OAK.seam)
    if kind == "wardrobe":
        pen.line((15, top + 6, 15, 25), PINE.seam)
        pen.line((16, top + 7, 16, 25), OAK.top)
        slats(pen, PINE, (top + 6, 23))
    else:
        slats(pen, PINE, (top + 6, 19, 23))
        if kind == "entertainment":
            pen.rectangle((12, 13, 18, 16), OAK.seam)
            pen.rectangle((14, 14, 16, 15), INK)
    for x in (6, 25):
        pen.point((x, 25), OAK.edge)


def shelf(pen, side, material, warehouse=False):
    ys = (9, 16, 23)
    if side:
        right = 24 if warehouse else 22
        pen.rectangle((8, 5, right + 1, 29), INK)
        pen.rectangle((10, 5, right - 1, 26), CAVITY)
        pen.line((9, 6, 9, 27), material.edge)
        pen.line((right, 6, right, 28), material.face)
        pen.line((8, 5, right, 5), material.top)
        for y in ys:
            pen.rectangle((9, y, right + 1, y + 3), material.face, INK)
            pen.line((10, y, right + 1, y), material.edge)
            pen.line((right, y + 1, right + 2, y + 1), material.top)
        if warehouse:
            pen.line((11, 25, right - 2, 7), material.top)
        else:
            pen.line((10, 8, 10, 25), material.face)
        return

    # Unbacked racks still have open shelves at the rear.
    pen.rectangle((2, 4, 29, 29), INK)
    pen.rectangle((5, 6, 26, 27), CAVITY)
    for y in ys:
        pen.rectangle((5, y, 26, y + 3), material.face)
        pen.line((6, y, 25, y), material.top)
    for x in (4, 27):
        pen.line((x, 5, x, 28), material.top, width=2)
        pen.point((x, 6), material.edge)
    if warehouse:
        pen.line((7, 7, 24, 25), material.face)
        pen.line((7, 25, 24, 7), material.top)
    else:
        pen.line((6, 25, 25, 7), material.face)
    pen.line((4, 4, 27, 4), material.edge)


def utility_shelf():
    """Plastic shelves on dark steel uprights."""
    south, pen = foreground()
    pen.rectangle((2, 3, 29, 29), INK)
    pen.rectangle((5, 5, 26, 26), CAVITY)
    for y in (7, 15, 23):
        pen.rectangle((4, y, 27, y + 4), PLASTIC.face)
        pen.line((5, y, 26, y), PLASTIC.edge)
        pen.line((5, y + 4, 26, y + 4), PLASTIC.seam)
    for x in (4, 26):
        pen.line((x, 5, x, 28), STEEL.seam, width=2)
        pen.point((x, 6), STEEL.edge)
    _, west, north, east = views(shelf, PLASTIC)
    return [south, west, north, east]


def locker(pen, side, kind, material=STEEL):
    top = 1 if kind == "locker" else 5
    left, right = (7, 25) if side else (3, 28)
    shell(pen, material, side, top=top, left=left, right=right)
    pen.rectangle(
        (left + 2, top + 7, right - 5 if side else right - 2, 26),
        material.top,
        material.seam,
    )
    if side:
        if kind == "locker":
            for y in (13, 16, 19):
                pen.line((22, y, 24, y), INK)
            pen.line((25, 22, 26, 22), GOLD)
        else:
            for y in (13, 19, 25):
                pen.line((22, y, 25, y), INK)
                pen.point((26, y + 1), material.edge)
    elif kind == "locker":
        for x in (11, 21):
            pen.line((x, 9, x, 25), material.face)
            pen.line((x + 1, 9, x + 1, 25), material.edge)
    else:
        slats(pen, material, (top + 9, 22), left + 2, right - 2)
    for x in (left + 3, right - 6 if side else right - 3):
        pen.point((x, 25), material.face)


def glazed(pen, side, kind):
    cabinet = kind == "cabinet"
    material = OAK if cabinet else STEEL
    left, right = (7, 25) if side else (3, 28)
    top = 1 if cabinet else 5
    shell(pen, material, side, top=top, left=left, right=right)
    pen.rectangle((left + 2, top + 5, right - 2, 24), CAVITY, material.seam)
    pen.rectangle((left + 3, top + 6, right - 3, 23), GLASS)
    pen.line((left + 4, 23, right - 3, top + 7), REFLECTION)
    if cabinet:
        pen.line((left + 2, 16, right - 2, 16), material.top)
        pen.line((right - 5, 11, right - 5, 23), material.seam)
        pen.line((right - 1, 16, right - 1, 19), GOLD)
    elif kind == "broken":
        pen.line((left + 3, top + 6, right - 3, 23), INK)
        pen.line((left + 4, 21, right - 6, 13), material.edge)
    elif kind == "unlocked":
        pen.line((left + 4, top + 6, right - 4, top + 6), OAK.top)
    pen.line((left + 1, 26, right - 1, 26), material.edge)


def safe(pen, side, kind, tall):
    top = 2 if tall else 9
    left, right = (8, 23) if side else (4, 27)
    shell(pen, STEEL, side, top=top, left=left, right=right)
    pen.rectangle((left + 2, top + 7, right - 4, 26), STEEL.top, STEEL.seam)
    pen.line((left + 3, top + 8, left + 3, 25), STEEL.edge)
    if side:
        if kind == "open":
            pen.rectangle((20, top + 6, 24, 28), CAVITY)
            pen.line((24, 22, 28, top + 12), STEEL.edge, width=2)
            pen.line((28, top + 12, 28, 24), STEEL.face, width=3)
        elif kind == "electronic":
            pen.line((24, top + 12, 24, top + 16), "#9bc9bb", width=2)
        else:
            pen.line((24, top + 12, 24, top + 15), STEEL.edge, width=2)
    elif kind == "open":
        pen.rectangle((28, top + 8, 29, 26), STEEL.face, INK)
    for x in (left + 3, right - 5):
        pen.point((x, 25), STEEL.seam)


def clothing_rail(pen, side):
    if side:
        pen.line((10, 10, 25, 10), INK, width=4)
        pen.line((10, 9, 25, 9), STEEL.edge, width=2)
        pen.line((15, 10, 15, 26), STEEL.face, width=3)
        pen.line((10, 27, 22, 27), INK, width=4)
        pen.line((12, 26, 21, 26), STEEL.top)
        pen.point((12, 28), STEEL.face)
        pen.point((22, 28), STEEL.face)
        return
    pen.rectangle((4, 9, 27, 12), STEEL.face, INK)
    pen.line((5, 9, 26, 9), STEEL.edge)
    for x in (6, 25):
        pen.rectangle((x - 1, 10, x + 1, 26), STEEL.face, INK)
        pen.rectangle((x - 3, 25, x + 3, 28), STEEL.seam, INK)
        pen.line((x - 1, 25, x + 2, 25), STEEL.top)


def views(draw, *params):
    east, pen = foreground()
    draw(pen, True, *params)
    north, pen = foreground()
    draw(pen, False, *params)
    return [None, ImageOps.mirror(east), north, east]


def drawings():
    pine_shelf = views(shelf, PINE)
    gun_safe = views(safe, "closed", True)
    return {
        "f_dresser": views(wood_cabinet, "dresser"),
        "f_entertainment_center": views(wood_cabinet, "entertainment"),
        "f_wardrobe": views(wood_cabinet, "wardrobe"),
        "f_rack_wood": pine_shelf,
        "f_utility_shelf": utility_shelf(),
        "f_rack": views(shelf, STEEL),
        "f_warehouse_shelf": views(shelf, STEEL, True),
        "f_clothing_rail": views(clothing_rail),
        "f_locker": views(locker, "locker"),
        "f_filing_cabinet": views(locker, "filing"),
        "f_file_cabinet": views(locker, "filing", GRAY),
        "f_glass_cabinet": views(glazed, "cabinet"),
        "f_displaycase": views(glazed, "closed"),
        "f_displaycase_b": views(glazed, "broken"),
        "f_displaycase_o": views(glazed, "unlocked"),
        "f_safe_l": views(safe, "closed", True),
        "f_safe_c": views(safe, "closed", False),
        "f_safe_o": views(safe, "open", False),
        "f_gunsafe_c": gun_safe,
        "f_gunsafe_ml": gun_safe,
        "f_gunsafe_mj": gun_safe,
        "f_gunsafe_o": views(safe, "open", True),
        "f_gun_safe_el": views(safe, "electronic", True),
    }
