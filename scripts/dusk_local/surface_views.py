"""Upright profile and rear drawings for indoor surfaces, plumbing, and seats."""

from PIL import Image

from materials import INK, OAK, STEEL, Material, contact, foreground, panel, rail


PORCELAIN = Material("#e2e6d7", "#b3c9c5", "#7c9ba0", "#375364")
WORKTOP = Material("#9ab3b6", "#617279", "#855843", "#4d3739")
DARK = "#142f3d"
RED = "#db6948"
BLUE = "#58b7d3"


def cupboard_apron(pen, box, seams):
    """The work surface stays put. Joinery indicates the cabinet face."""
    x, top, right, bottom = box
    pen.rectangle(box, WORKTOP.face, INK)
    for seam in seams:
        pen.line((seam, top + 1, seam, bottom - 1), WORKTOP.seam)
    pen.line((x + 1, top + 1, right - 1, top + 1), OAK.top)


def counter(pen, rear):
    contact(pen, (3, 25, 30, 31))
    if rear:
        panel(pen, (1, 3, 30, 28), 22, WORKTOP)
        cupboard_apron(pen, (1, 21, 30, 28), (15,))
        pen.rectangle((1, 3, 30, 7), WORKTOP.face, INK)
        pen.line((2, 4, 29, 4), OAK.top)
        pen.line((6, 14, 12, 14), WORKTOP.edge)
    else:
        panel(pen, (3, 1, 26, 30), 23, WORKTOP)
        cupboard_apron(pen, (3, 22, 26, 30), (10, 18))
        pen.rectangle((24, 4, 29, 28), WORKTOP.face, INK)
        pen.line((25, 5, 25, 27), OAK.top)
        for y in (9, 20):
            pen.line((26, y, 28, y), OAK.edge)
        pen.line((9, 9, 9, 15), WORKTOP.edge)


def basin(pen, rear):
    panel(pen, (2, 2, 29, 29), 26, PORCELAIN)
    if rear:
        bowl = (6, 5, 25, 20)
        spout = [(16, 25), (16, 19), (16, 16)]
        controls = [(8, 25, BLUE), (23, 25, RED)]
        drain = (16, 12)
    else:
        bowl = (5, 5, 21, 24)
        spout = [(25, 14), (20, 14), (17, 14)]
        controls = [(25, 8, BLUE), (25, 20, RED)]
        drain = (12, 15)
    pen.rounded_rectangle(bowl, 3, STEEL.face, INK)
    x, y, right, bottom = bowl
    pen.line((x + 2, bottom - 2, right - 2, bottom - 2), STEEL.edge)
    pen.ellipse((drain[0] - 2, drain[1] - 2, drain[0] + 2, drain[1] + 2), DARK)
    rail(pen, spout, width=2)
    for x, y, color in controls:
        pen.rectangle((x - 1, y - 1, x + 1, y + 1), INK)
        pen.point((x, y), color)


def toilet(pen, rear):
    contact(pen, (5, 25, 27, 31))
    if rear:
        bowl = (7, 3, 24, 20)
        tank = (3, 15, 28, 26)
        flush = (6, 19, 9, 19)
    else:
        bowl = (4, 10, 21, 25)
        tank = (19, 4, 28, 22)
        flush = (20, 10, 20, 13)
    pen.ellipse((8, 20, 23, 29), PORCELAIN.face, INK)
    pen.ellipse(bowl, PORCELAIN.top, INK)
    x, y, right, bottom = bowl
    pen.ellipse((x + 4, y + 4, right - 4, bottom - 4), STEEL.top, PORCELAIN.edge)
    pen.ellipse((x + 5, y + 5, right - 5, bottom - 5), DARK)
    panel(pen, tank, tank[1] + 4, PORCELAIN)
    pen.line(flush, PORCELAIN.edge)


def shower(pen, rear):
    pen.polygon([(4, 18), (27, 18), (29, 28), (2, 28)], PORCELAIN.edge, INK)
    pen.line((4, 26, 27, 26), STEEL.top)
    pen.ellipse((14, 21, 18, 23), STEEL.face, INK)
    if rear:
        # Back of the raised tile wall and the exposed supply lines beneath.
        panel(pen, (3, 3, 28, 24), 11, STEEL)
        for x in (5, 13, 21):
            pen.line((x, 13, x, 22), STEEL.seam)
        for x, color in [(11, BLUE), (17, RED)]:
            pen.line((x, 24, x, 26), color, 2)
    else:
        panel(pen, (21, 2, 28, 25), 8, PORCELAIN)
        for y in (8, 14, 20):
            pen.line((21, y, 26, y), STEEL.face)
        rail(pen, [(23, 14), (23, 7), (17, 7), (14, 9)], width=1)
        pen.polygon([(12, 9), (16, 8), (18, 11), (13, 13)], STEEL.face, INK)
        pen.line((13, 11, 17, 10), PORCELAIN.edge)
        pen.point((22, 17), BLUE)
        pen.point((22, 20), RED)
        pen.line((6, 7, 6, 21), STEEL.edge)
        pen.line((8, 17, 8, 25), STEEL.face)


def workbench(pen, rear, kind):
    metal = kind in ("lab", "robotics")
    base = STEEL if metal else OAK
    top = Material(STEEL.edge, "#71919a", STEEL.face, STEEL.seam) if metal else OAK
    contact(pen, (2, 25, 30, 31))
    x, right = (2, 29) if rear else (4, 26)
    y, split = (6, 19) if rear else (3, 22)
    for left in (x + 2, right - 5):
        pen.rectangle((left, split, left + 3, 29), base.face, INK)
        pen.line((left + 1, split + 2, left + 1, 27), base.top)
    panel(pen, (x, y, right, split + 4), split, top)
    if not metal:
        for row in range(y + 5, split, 5):
            pen.line((x + 2, row, right - 2, row), OAK.face)
    if kind == "lab":
        if rear:
            for col in (7, 13, 19, 25):
                pen.line((col, y + 3, col, y + 6), STEEL.seam)
        else:
            panel(pen, (23, 9, 29, 26), 17, STEEL)
            pen.line((24, 19, 27, 19), STEEL.edge)
    elif kind == "robotics":
        pen.rectangle((20, 10, 25, 16), INK)
        rail(pen, [(22, 13), (22, 6), (15, 5), (12, 10)], OAK, width=2)
        pen.rectangle((10, 9, 13, 13), STEEL.face, INK)
        pen.line((10, 10, 12, 10), STEEL.edge)
    else:
        # A narrow vise projects from the working face.
        if rear:
            jaw = (7 if kind == "wood" else 22, 4)
            pen.line((3, 25, 28, 25), base.face, 2)
        else:
            jaw = (24, 17 if kind == "wood" else 9)
        cx, cy = jaw
        pen.rectangle((cx - 3, cy - 2, cx + 4, cy + 3), STEEL.seam, INK)
        pen.line((cx - 2, cy - 1, cx + 3, cy - 1), STEEL.edge)
        pen.line((cx + 2, cy + 2, cx + 2, cy + 6), STEEL.top)
        pen.line((cx, cy + 5, cx + 4, cy + 5), STEEL.edge)


def fabric_chair(pen, rear, kind):
    deck = kind == "deck"
    fabric = "#6a8469" if deck else "#6c9862"
    muted = "#4a6861" if deck else "#3e6c55"
    stripe = "#bdd2ac"
    contact(pen, (3, 26, 29, 31))
    if rear:
        rail(pen, [(6, 29), (23, 16)], width=1)
        rail(pen, [(25, 29), (9, 16)], width=1)
        panel(
            pen,
            (5, 5, 26, 22 if deck else 19),
            13,
            Material(stripe, fabric, muted, DARK),
        )
        if deck:
            for x in (9, 14, 19, 24):
                pen.line((x, 8, x, 19), stripe)
        else:
            pen.line((7, 15, 24, 15), STEEL.edge)
            pen.line((7, 17, 24, 17), muted)
    else:
        rail(pen, [(5, 29), (22, 17), (27, 27)], width=1)
        rail(pen, [(20, 29), (9, 15), (6, 5)], width=1)
        pen.polygon(
            [(5, 5), (13, 4), (19, 16), (28, 15), (25, 21), (14, 23)], fabric, INK
        )
        pen.line((7, 6, 15, 21, 25, 19), stripe if deck else muted)
        if deck:
            pen.line((10, 6, 18, 19, 25, 17), stripe)
        else:
            rail(pen, [(10, 13), (21, 12), (22, 16)], width=1)


def facing_views(draw, *args):
    east, pen = foreground()
    draw(pen, False, *args)
    rear, pen = foreground()
    draw(pen, True, *args)
    return [None, east.transpose(Image.Transpose.FLIP_LEFT_RIGHT), rear, east]


def drawings():
    """Supply new west, north, and east drawings, preserving the existing south art."""
    wood = facing_views(workbench, "wood")
    lab = facing_views(workbench, "lab")
    result = {
        "f_counter": facing_views(counter),
        "f_sink": facing_views(basin),
        "f_toilet": facing_views(toilet),
        "f_shower": facing_views(shower),
        "f_workbench": wood,
        "f_hub_optics": wood,
        "f_hub_talon": wood,
        "f_survivors_workbench": facing_views(workbench, "survivor"),
        "f_lab_bench": lab,
        "f_hub_surgery": lab,
        "f_robobench": facing_views(workbench, "robotics"),
        "f_deckchair": facing_views(fabric_chair, "deck"),
        "f_camp_chair": facing_views(fabric_chair, "camp"),
    }
    return result
