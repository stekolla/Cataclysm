"""Exercise 22. Local power equipment and lighting."""

from materials import INK, STEEL, contact, controls, foreground, panel, rail

AMBER = "#ffc466"
RED = "#f77859"
BLUE = "#87d8df"
FAMILIES = {
    "Solar": ["f_solar_unit", "f_solar_unit_v2", "f_foldable_solar_unit"],
    "Storage": [
        "f_battery_small",
        "f_battery",
        "f_battery_large",
        "f_battery_huge",
        "f_battery_car",
        "f_battery_motorbike",
        "f_battery_motorbike_small",
    ],
    "Charging": ["f_charger", "f_recharge_station"],
    "Lighting": [
        "f_floor_lamp",
        "f_floor_lamp_off",
        "f_floor_lamp_on",
        "f_grid_floodlight",
        "f_grid_floodlight_off",
        "f_grid_floodlight_on",
    ],
}
SAMPLES = [
    "f_solar_unit",
    "f_floor_lamp_off",
    "f_battery_car",
    "f_charger",
    "f_grid_floodlight_on",
    "f_foldable_solar_unit",
    "f_recharge_station",
    "f_battery_huge",
]
SCENES = [
    ("t_grass", ["AAB.C", "..@..", "K...L"]),
    ("t_concrete", ["DE.FG", "..@..", "J.I.H"]),
    ("t_floor", ["M.N.O", "..@..", "P.Q.R"]),
]


def solar(pen, key):
    fold = "foldable" in key
    for x in (7, 24):
        rail(pen, [(x, 19), (x, 26)], width=1)
    surface = "#293857" if key.endswith("v2") else "#245172"
    for left, right in [(2, 14), (17, 29)] if fold else [(2, 29)]:
        pen.rectangle((left, 6, right, 23), STEEL.edge, INK)
        pen.rectangle((left + 2, 8, right - 2, 21), surface)
        for x in range(left + 6, right - 2, 5 if fold else 6):
            pen.line((x, 8, x, 21), STEEL.top)
        for y in (12, 17):
            pen.line((left + 2, y, right - 2, y), STEEL.top)
        pen.line((left + 3, 10, left + 5, 8), BLUE)
    if fold:
        for y in (9, 18):
            pen.rectangle((14, y, 17, y + 2), STEEL.face, INK)
    elif key.endswith("v2"):
        pen.line((3, 21, 28, 21), BLUE)


def battery(pen, key):
    vehicle = key.endswith("car") or "motorbike" in key
    width, height = {
        "f_battery_small": (16, 12),
        "f_battery": (20, 15),
        "f_battery_large": (24, 18),
        "f_battery_huge": (28, 21),
        "f_battery_car": (22, 13),
        "f_battery_motorbike": (16, 14),
        "f_battery_motorbike_small": (14, 11),
    }[key]
    x = 16 - width // 2
    end = x + width - 1
    y = 26 - height
    panel(pen, (x, y, end, 26), y + 5, STEEL)
    pen.rectangle((x + 1, y + 1, end - 1, y + 4), STEEL.seam)
    for a, color in [(x + 2, RED), (end - 5, STEEL.edge)]:
        pen.rectangle((a, y - 2, a + 3, y + 2), color, INK)
    if vehicle:
        pen.rectangle((x + 2, y + 7, end - 2, 24), INK)
    else:
        for a in (x + 2, end - 3):
            pen.rectangle((a, y + 6, a + 1, 25), STEEL.seam)
    cy = (y + 5 + 26) // 2
    pen.line((12, cy, 14, cy), AMBER)
    pen.line((13, cy - 1, 13, cy + 1), AMBER)
    pen.line((17, cy, 19, cy), STEEL.edge)


def charger(pen):
    for x, d, col in [(5, 1, RED), (26, -1, STEEL.edge)]:
        wire = [(x, 16), (x - 2 * d, 21), (x, 26), (x + 5 * d, 26), (x + 7 * d, 22)]
        pen.line(wire, INK, 3)
        pen.line(wire, col)
        for side in (-1, 1):
            pen.line(
                [(x + side, 8), (x + side * 2, 12), (x, 14), (x + side * 2, 18)], INK, 3
            )
            pen.line((x + side, 8, x + side * 2, 12), STEEL.edge)
            pen.line((x + side * 2, 12, x + side, 14, x + side * 2, 18), col, 2)
        pen.point((x, 14), INK)
    pen.rectangle((11, 6, 20, 11), STEEL.face, INK)
    pen.rectangle((13, 8, 18, 10), INK)
    panel(pen, (8, 10, 23, 23), 13, STEEL)
    pen.rectangle((10, 15, 20, 21), INK)
    pen.rectangle((21, 17, 21, 19), INK)
    pen.line((11, 18, 13, 18), AMBER)
    pen.line((12, 17, 12, 19), AMBER)
    pen.line((17, 18, 19, 18), STEEL.edge)
    pen.line((10, 13, 14, 13), RED)


def station(pen):
    pen.rectangle((5, 26, 20, 29), STEEL.face, INK)
    pen.rounded_rectangle((8, 2, 17, 27), 2, STEEL.edge, INK)
    pen.rounded_rectangle((5, 2, 20, 18), 3, INK)
    pen.line((8, 3, 17, 3), BLUE)
    pen.polygon(
        [(13, 5), (17, 5), (13, 10), (17, 10), (9, 16), (12, 11), (8, 11)], AMBER
    )
    cable = [(13, 19), (13, 22), (18, 25), (24, 25), (27, 22), (27, 15)]
    pen.line(cable, INK, 4, joint="curve")
    pen.line(cable, BLUE)
    pen.rectangle((23, 9, 30, 15), INK)
    pen.rectangle((24, 10, 29, 13), STEEL.edge)
    pen.rectangle((25, 6, 26, 9), INK)
    pen.rectangle((28, 6, 29, 9), INK)
    for x in (25, 28):
        pen.line((x, 6, x, 8), STEEL.edge)
    pen.line((25, 14, 28, 14), BLUE)


def flood(pen, key):
    on = key.endswith("_on")
    for x in [6, 25]:
        rail(pen, [(15, 17), (x, 28)], width=1)
    rail(pen, [(15, 13), (15, 27)], width=1)
    pen.line([(3, 9), (3, 15), (27, 15), (27, 9)], INK, 3)
    pen.line([(3, 9), (3, 15), (27, 15), (27, 9)], AMBER)
    for x in [3, 16]:
        pen.rounded_rectangle((x, 3, x + 12, 13), 2, INK)
        pen.rectangle((x + 1, 4, x + 11, 12), AMBER)
        pen.rectangle((x + 2, 5, x + 10, 11), INK)
        pen.ellipse((x + 3, 5, x + 9, 11), "#fff8d2" if on else STEEL.top)
        pen.rectangle((x + 5, 7, x + 7, 9), "#ffffff" if on else STEEL.face)
    controls(pen, key, 12, 17)
    if on:
        for x in [1, 29]:
            pen.line((x, 5, x, 6), AMBER)
            pen.line((x, 10, x, 11), AMBER)


def charging(pen, key):
    if key == "f_charger":
        charger(pen)
    else:
        station(pen)


def lighting(pen, key):
    on = key.endswith("_on")
    light = "#fff5c6" if on else STEEL.edge
    if "floor" in key:
        pen.ellipse((7, 24, 24, 29), STEEL.face, INK)
        rail(pen, [(15, 10), (15, 25)], width=1)
        pen.polygon([(10, 3), (21, 3), (26, 14), (5, 14)], light, INK)
        pen.line((8, 13, 23, 13), AMBER if on else STEEL.top)
        pen.line((11, 5, 9, 11), "#ded4a9" if on else "#91a69c")
        controls(pen, key, 12, 23)
    else:
        flood(pen, key)


def proposals():
    art = {}
    for family, draw in zip(
        FAMILIES, (solar, battery, charging, lighting), strict=True
    ):
        for key in FAMILIES[family]:
            image, pen = foreground()
            contact(pen, (5, 24, 26, 29))
            draw(pen, key)
            art[key] = image
    return art
