"""Exercise 23. Service machines, controls and roadside equipment."""

from electrical_review import station
from materials import INK, OAK, STEEL, contact, foreground, panel, rail

ICE = "#86d8dc"
GOLD = "#f4bd64"
RED = "#ea7559"
GREEN = "#8fc97a"
FAMILIES = {
    "Terminals": ["t_console", "t_console_broken", "t_atm", "t_ticket_vendor"],
    "Access controls": [
        "t_intercom",
        "t_elevator_control",
        "t_card_science",
        "t_card_military",
        "t_card_industrial",
        "t_card_reader_broken",
    ],
    "Gate mechanisms": ["t_gates_mech_control", "t_gates_control_metal", "t_barndoor"],
    "Roadside equipment": [
        "t_gas_pump",
        "t_diesel_pump",
        "t_gas_pump_smashed",
        "t_diesel_pump_smashed",
        "f_recharge_station",
    ],
}
SAMPLES = [
    "t_atm",
    "t_intercom",
    "t_gas_pump",
    "t_console_broken",
    "t_gates_mech_control",
    "t_card_science",
    "t_elevator_control",
    "t_ticket_vendor",
]
SCENES = [
    ("t_floor", ["A.B.E", "..@..", "C.D.F"]),
    ("t_concrete", ["GH.IJ", "..@..", "K.L.M"]),
    ("t_pavement", ["N.O.R", "..@..", "P.Q.."]),
]


def crack(pen, x, y):
    pen.line([(x - 3, y - 4), (x, y), (x - 2, y + 1), (x + 1, y + 4)], STEEL.top)
    pen.line([(x, y), (x + 2, y - 2), (x + 4, y - 2)], STEEL.top)


def terminal(pen, key):
    if key.startswith("t_console"):
        broken = key.endswith("broken")
        panel(pen, (4, 16, 27, 27), 22, STEEL)
        panel(pen, (5, 4, 26, 17), 7, STEEL)
        pen.rectangle((7, 7, 24, 15), INK)
        if broken:
            crack(pen, 15, 11)
        else:
            for y, end in ((9, 19), (11, 15), (13, 18)):
                pen.line((9, y, end, y), ICE)
        pen.rectangle((7, 18, 22, 21), INK)
        for x in range(8, 22, 2):
            pen.point((x, 19), STEEL.edge)
        pen.line((11, 20, 18, 20), STEEL.top)
        return
    cash = key == "t_atm"
    panel(pen, (5, 3, 26, 28), 7, STEEL)
    pen.rectangle((6, 4, 25, 7), GREEN if cash else GOLD)
    pen.rectangle((8, 9, 18, 15), INK)
    pen.rectangle((9, 10, 17, 14), "#285b63")
    pen.line((10, 11, 15, 11), ICE)
    for x in (21, 23):
        for y in (10, 12, 14):
            pen.point((x, y), STEEL.edge)
    pen.rectangle((7, 18, 24, 21), INK)
    if cash:
        pen.rectangle((10, 19, 21, 24), GREEN, INK)
        pen.rectangle((11, 20, 20, 22), "#c0dc95")
        pen.rectangle((15, 20, 17, 22), "#447954")
    else:
        pen.rectangle((11, 19, 19, 26), GOLD, INK)
        pen.line((13, 21, 17, 21), INK)
        for x in (12, 14, 16, 18):
            pen.point((x, 24), INK)


def intercom(pen):
    panel(pen, (6, 4, 25, 27), 7, STEEL)
    pen.rectangle((8, 8, 23, 25), INK)
    for y in (10, 12, 14, 16):
        pen.line((16, y, 21, y), STEEL.top)
    pen.ellipse((16, 19, 21, 24), STEEL.seam, STEEL.top)
    pen.ellipse((17, 20, 20, 23), GOLD)
    pen.line([(11, 10), (9, 13), (9, 20), (11, 22)], STEEL.edge, 2)
    for y in (9, 20):
        pen.rectangle((10, y, 13, y + 3), ICE)
        pen.line((10, y, 13, y), "#e8e8d3")
    pen.line([(11, 24), (11, 28), (6, 28), (4, 26), (4, 20), (6, 20)], INK, 2)


def lift(pen):
    panel(pen, (9, 2, 22, 29), 5, STEEL)
    for mid, d, col in [(10, 1, GOLD), (22, -1, ICE)]:
        pen.rounded_rectangle((10, mid - 5, 21, mid + 5), 3, INK, STEEL.edge)
        pen.polygon([(15, mid - 3 * d), (12, mid), (19, mid), (16, mid - 3 * d)], col)
        pen.rectangle((15, min(mid, mid + d * 3), 16, max(mid, mid + d * 3)), col)


def reader(pen, key):
    broken = key.endswith("broken")
    panel(pen, (7, 5, 24, 24), 8, STEEL)
    pen.rectangle((9, 9, 22, 22), INK)
    if broken:
        crack(pen, 16, 13)
        pen.line([(10, 18), (17, 18), (22, 21)], STEEL.top)
        pen.line([(15, 19), (14, 25), (17, 27)], RED)
        return
    color = {
        "t_card_science": ICE,
        "t_card_military": GREEN,
        "t_card_industrial": GOLD,
    }[key]
    pen.rectangle((10, 10, 12, 11), RED)
    pen.line((17, 11, 21, 11), color)
    pen.rectangle((9, 14, 22, 16), STEEL.top)
    pen.line((10, 15, 21, 15), INK)
    pen.polygon([(10, 16), (21, 16), (26, 25), (11, 25)], INK)
    pen.polygon([(11, 16), (20, 16), (24, 24), (12, 24)], color)
    pen.rectangle((11, 18, 22, 19), INK)
    pen.rectangle((14, 21, 16, 22), "#fff3d2")


def access(pen, key):
    if key == "t_intercom":
        intercom(pen)
    elif key == "t_elevator_control":
        lift(pen)
    else:
        reader(pen, key)


def winch(pen):
    panel(pen, (2, 18, 25, 25), 21, STEEL)
    pen.rectangle((5, 10, 21, 20), INK)
    for x in range(6, 20, 3):
        pen.line([(x, 19), (x + 2, 11)], "#b9844f", 2)
        pen.line([(x, 17), (x + 1, 12)], "#f6cc86")
    for x in (3, 19):
        pen.rounded_rectangle((x, 7, x + 4, 21), 2, STEEL.face, INK)
        pen.line((x + 1, 9, x + 1, 18), STEEL.edge)

    pen.ellipse((16, 7, 30, 21), INK)
    pen.ellipse((17, 8, 29, 20), STEEL.seam, RED, 2)
    for x, y in [(23, 9), (18, 18), (28, 18)]:
        pen.line((23, 14, x, y), STEEL.edge)
    pen.ellipse((21, 12, 25, 16), STEEL.top, INK)


def gate(pen, key):
    if key == "t_barndoor":
        rail(pen, [(7, 4), (24, 4)], OAK)
        pen.ellipse((9, 5, 22, 18), STEEL.face, INK)
        pen.ellipse((12, 8, 19, 15), INK, STEEL.edge)
        pen.line([(9, 25), (9, 10), (13, 6), (18, 6), (22, 10), (22, 21)], GOLD, 2)
        pen.rectangle((20, 21, 24, 25), OAK.top, INK)
    elif key == "t_gates_control_metal":
        panel(pen, (5, 16, 26, 26), 22, STEEL)
        pen.rectangle((9, 18, 22, 20), INK)
        rail(pen, [(15, 19), (22, 7)], width=2)
        pen.ellipse((19, 4, 25, 10), RED, INK)
    else:
        winch(pen)


def roadside(pen, key):
    if key == "f_recharge_station":
        station(pen)
        return
    diesel = "diesel" in key
    broken = key.endswith("smashed")
    color = GREEN if diesel else RED
    pen.rectangle((2, 25, 23, 28), STEEL.face, INK)
    pen.rounded_rectangle((4, 3, 21, 26), 2, color, INK)
    pen.rectangle((6, 6, 19, 14), STEEL.edge, INK)
    pen.rectangle((8, 8, 17, 12), INK)
    if broken:
        crack(pen, 12, 10)
        pen.polygon([(6, 16), (13, 18), (17, 15), (19, 22), (10, 25), (7, 22)], INK)
        pen.line([(10, 18), (14, 22), (11, 24)], STEEL.top)
        rail(pen, [(21, 20), (26, 26), (29, 24)], width=1)
    else:
        pen.line((9, 10, 15, 10), ICE)
        rail(pen, [(21, 20), (24, 24), (28, 22), (28, 14), (25, 11)], width=1)
        pen.rectangle((22, 10, 26, 16), INK)
        pen.line((23, 11, 25, 13), color, 2)
        pen.line((22, 10, 25, 7), STEEL.edge, 2)
        pen.rectangle((6, 16, 19, 23), INK)
        if diesel:
            pen.line(
                [(11, 17), (14, 17), (16, 19), (16, 21), (14, 22), (11, 22), (11, 17)],
                GREEN,
            )
        else:
            pen.polygon([(13, 17), (10, 21), (12, 22), (14, 22), (16, 21)], RED)


def proposals():
    art = {}
    for family, draw in zip(FAMILIES, (terminal, access, gate, roadside), strict=True):
        for key in FAMILIES[family]:
            image, pen = foreground()
            contact(
                pen,
                (2, 22, 28, 27) if key == "t_gates_mech_control" else (5, 24, 26, 29),
            )
            draw(pen, key)
            art[key] = image
    return art
