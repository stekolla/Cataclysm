"""Exercise 21. Plumbing, water storage and supply equipment."""

from materials import INK, STEEL, contact, controls, foreground, panel, rail
from PIL import Image, ImageDraw

WHITE = "#e2e6d7"
BLUE = "#58b7d3"
DARK = "#235274"
RED = "#db6948"
FAMILIES = {
    "Bathing": ["f_bathtub", "f_shower"],
    "Storage and dispensing": [
        "f_water_heater",
        "f_water_dispenser",
        "f_rain_collector_plumbed",
    ],
    "Supply and treatment": [
        "f_water_purifier",
        "f_water_purifier_off",
        "f_water_purifier_on",
        "f_electric_well_pump",
        "f_electric_well_pump_off",
        "f_electric_well_pump_on",
    ],
}
SAMPLES = [
    "f_water_dispenser",
    "f_bathtub",
    "f_electric_well_pump_on",
    "f_water_heater",
    "f_shower",
    "f_rain_collector_plumbed",
    "f_water_purifier_off",
    "f_electric_well_pump",
]
SCENES = [
    ("t_floor", ["A...B", "..@..", "C...D"]),
    ("t_concrete", ["F.G.H", "..@..", "I.J.K"]),
    ("t_grass", ["E...E", "..@..", "K...H"]),
]


def tub(w, h):
    """One rim per connected rectangle. Use a built-in surround for multi-row blocks."""
    if min(w, h) < 1:
        raise ValueError("Expected positive tile counts")
    rounded = min(w, h) == 1
    img = Image.new("RGBA", (w * 32, h * 32))
    p = ImageDraw.Draw(img)
    a = 2 if rounded else 1
    b = 5 if h == 1 else 2
    r = w * 32 - 1 - a
    s = h * 32 - (10 if h == 1 else 8)
    radius = min(10, 7 + min(w, h)) if rounded else 3

    def box(pad, y, depth, fill, line):
        p.rounded_rectangle(
            (a + pad, b + pad + y, r - pad, s - pad + y + depth),
            max(1, radius - pad),
            fill,
            line,
        )

    box(0, 6, 0, "#09192570", None)
    box(0, 0, 5, STEEL.top, INK)
    box(0, 0, 3, STEEL.edge, INK)
    box(0, 0, 0, WHITE, INK)
    box(3, 0, 0, "#a4c6c7", STEEL.face)
    box(4, 0, 0, "#b5d1cc", STEEL.top)
    if not rounded:
        for x in range(a + 9, r - 2, 9):
            p.line((x, s + 1, x, s + 4), STEEL.top)
    # Drain and controls stay on the short end.
    if rounded and h > w:
        u = (a + r) // 2
        p.ellipse((u - 1, b + 9, u + 1, b + 11), STEEL.face, INK)
        rail(p, [(u, b + 1), (u, b + 6)], width=1)
        for x, col in [(u - 6, RED), (u + 4, BLUE)]:
            p.rectangle((x, b, x + 3, b + 3), col, INK)
        p.line((a + 6, b + 16, a + 6, s - 10), "#d4e4dc")
    else:
        u = (b + s) // 2 if rounded else 16
        p.ellipse((a + 9, u - 1, a + 11, u + 1), STEEL.face, INK)
        rail(p, [(a + 1, u), (a + 6, u)], width=1)
        for y, col in [(u - 5, RED), (u + 3, BLUE)]:
            p.rectangle((a + 1, y, a + 3, y + 2), col, INK)
        if w > 1:
            p.line((a + 16, b + 5, r - 10, b + 5), "#d4e4dc")
    return img


def pump(pen, key):
    pen.ellipse((6, 23, 25, 29), STEEL.face, INK)
    pen.rectangle((10, 18, 21, 26), DARK, INK)
    pen.line((12, 19, 12, 25), BLUE)
    pen.rounded_rectangle((8, 3, 23, 14), 3, STEEL.face, INK)
    for x in (10, 13, 16, 19):
        pen.line((x, 5, x, 11), STEEL.top)
    rail(pen, [(13, 13), (4, 13), (4, 18)], width=3)
    pen.rectangle((1, 16, 7, 18), STEEL.top, INK)
    pen.rounded_rectangle((9, 10, 23, 21), 3, DARK, INK)
    pen.rectangle((10, 12, 12, 18), BLUE)
    pen.rectangle((14, 22, 19, 23), STEEL.top, INK)
    rail(pen, [(22, 14), (27, 14), (27, 23)], width=1)
    pen.line((24, 20, 29, 20), RED, 2)
    controls(pen, key, 14, 13)


def shower(pen):
    pen.rectangle((4, 3, 27, 23), STEEL.top, INK)
    for x in range(5, 26, 7):
        for y in (4, 10, 16):
            pen.rectangle((x, y, x + 6, y + 5), STEEL.edge, STEEL.top)
    pen.polygon([(4, 20), (27, 20), (29, 28), (2, 28)], WHITE, INK)
    pen.line((4, 26, 27, 26), STEEL.top)
    pen.ellipse((14, 22, 18, 24), STEEL.face, INK)
    rail(pen, [(9, 17), (9, 6), (13, 6), (16, 8)], width=1)
    pen.polygon([(13, 10), (18, 5), (21, 8), (16, 13)], STEEL.face, INK)
    pen.line((16, 11, 19, 8), WHITE)
    for x, y in [(18, 13), (21, 11), (23, 10)]:
        pen.line((x, y, x + 1, y + 1), DARK)
    for x, c in [(6, BLUE), (12, RED)]:
        pen.rectangle((x, 15, x + 3, 18), c, INK)
    pen.line((26, 5, 26, 19), WHITE)
    pen.line((24, 5, 24, 19), STEEL.face)


def storage(pen, key):
    if key == "f_water_dispenser":
        panel(pen, (7, 11, 24, 28), 15, STEEL)
        pen.rounded_rectangle((10, 2, 21, 12), 3, DARK, INK)
        pen.rectangle((11, 5, 20, 9), BLUE)
        pen.line((13, 4, 13, 8), WHITE)
        pen.rectangle((9, 15, 22, 23), INK)
        for x, col in [(11, RED), (17, BLUE)]:
            pen.rectangle((x, 16, x + 3, 17), col)
            pen.point((x + 1, 18), WHITE)
        pen.line((10, 22, 21, 22), STEEL.top)
    elif key == "f_water_heater":
        for x, col in [(10, BLUE), (20, RED)]:
            rail(pen, [(x, 9), (x, 3), (x + 3, 3)], width=1)
            pen.rectangle((x - 1, 5, x + 1, 6), col)
        pen.rounded_rectangle((6, 7, 25, 29), 5, STEEL.top, INK)
        pen.rectangle((8, 10, 21, 25), STEEL.edge)
        pen.line((10, 11, 10, 24), WHITE)
        pen.ellipse((6, 6, 25, 12), STEEL.edge, INK)
        pen.ellipse((13, 7, 18, 10), STEEL.face, INK)
        pen.rectangle((13, 19, 19, 26), STEEL.face, INK)
        pen.line((15, 21, 17, 21), RED)
        pen.rectangle((12, 13, 19, 16), WHITE)
    else:
        pen.rounded_rectangle((6, 11, 25, 27), 4, DARK, INK)
        pen.rectangle((8, 13, 11, 24), STEEL.face)
        for y in (15, 22):
            pen.line((6, y, 25, y), INK)
        pen.polygon([(2, 5), (29, 5), (20, 14), (11, 14)], STEEL.face, INK)
        pen.ellipse((2, 3, 29, 10), STEEL.top, INK)
        pen.ellipse((5, 5, 26, 8), DARK, STEEL.edge)
        pen.ellipse((13, 6, 18, 8), INK)
        rail(pen, [(22, 23), (28, 23), (28, 27)], width=1)
        pen.line((24, 20, 28, 20), RED, 2)


def equipment(pen, key):
    if "purifier" in key:
        panel(pen, (4, 5, 27, 13), 9, STEEL)
        for x, col in [(5, STEEL.edge), (13, BLUE), (21, STEEL.edge)]:
            pen.rounded_rectangle((x, 12, x + 6, 27), 3, DARK, INK)
            pen.rectangle((x + 1, 14, x + 5, 23), col)
            pen.line((x + 2, 15, x + 2, 22), WHITE)
            pen.line((x, 14, x + 6, 14), STEEL.seam)
        rail(pen, [(2, 14), (2, 10), (5, 10)], width=1)
        rail(pen, [(27, 10), (29, 10), (29, 14)], width=1)
        controls(pen, key, 12, 6)
    else:
        pump(pen, key)


def proposals():
    art = {"f_bathtub": tub(1, 1)}
    for key in FAMILIES["Bathing"][1:]:
        image, pen = foreground()
        contact(pen, (4, 23, 28, 29))
        shower(pen)
        art[key] = image
    for family, draw in [
        ("Storage and dispensing", storage),
        ("Supply and treatment", equipment),
    ]:
        for key in FAMILIES[family]:
            image, pen = foreground()
            contact(pen, (4, 23, 28, 29))
            draw(pen, key)
            art[key] = image
    return art
