"""Upright profiles for machine controls, patient access and exercise furniture."""

from materials import INK, STEEL, Material, contact, panel, rail
from surface_views import facing_views

WHITE = Material("#d6e8df", "#8db7b9", "#588190", "#375769")
DARK = Material("#9fbac3", "#627e8e", "#344e62", "#27384a")
ROSE = "#c66e86"
AMBER = "#dd9852"
DISPLAY = "#72c3d2"
BELT = "#243e4c"

# Furnished versions share the existing south-facing terminal foreground.
CONSOLE_FRONTS = {
    "f_console_table": "t_console",
    "f_artifact_analyzer_console": "t_console",
    "f_console_broken_table": "t_console_broken",
}


def vent(pen, x, y, width, rows):
    for i in range(rows):
        pen.line((x, y + i * 2, x + width - 1, y + i * 2), INK)
        pen.line((x, y + i * 2 + 1, x + width - 1, y + i * 2 + 1), STEEL.top)


def enclosed(pen, rear, machine):
    accent = {"printer": DISPLAY, "advanced": ROSE, "laser": AMBER}.get(machine)
    contact(pen, (3, 25, 29, 31))
    if rear:
        panel(pen, (3, 3, 28, 29), 12, DARK)
        if machine == "hood":
            panel(pen, (8, 1, 23, 13), 6, WHITE)
        vent(pen, 8, 15, 16, 4)
        pen.rectangle((23, 24, 25, 26), INK)
        rail(pen, [(24, 26), (24, 29), (27, 30)], DARK, 1)
        if accent:
            pen.line((5, 9, 26, 9), accent)
        return
    panel(pen, (4, 4, 25, 28), 10, WHITE if machine == "hood" else DARK)
    vent(pen, 7, 17, 10, 4)
    if machine == "conditioner":
        rail(pen, [(9, 25), (9, 29), (4, 29)], STEEL, 1)
        vent(pen, 23, 11, 4, 4)
    else:
        pen.rectangle((22, 10, 28, 23), STEEL.face, INK)
        pen.rectangle((23, 11, 27, 20), INK)
        pen.line((24, 12, 24, 19), accent or DISPLAY, 2)
        if machine == "hood":
            panel(pen, (8, 1, 20, 12), 7, WHITE)
            pen.line((23, 22, 26, 22), STEEL.edge)
        elif machine == "advanced":
            pen.ellipse((18, 6, 25, 12), ROSE, INK)
            pen.ellipse((20, 8, 23, 10), INK)


def patient_bed(pen, rear):
    contact(pen, (5, 24, 29, 30))
    x, y, end, bottom = (8, 2, 23, 28) if rear else (2, 10, 29, 24)
    for leg in (x + 2, end - 4):
        pen.rectangle((leg, bottom - 3, leg + 2, bottom + 2), STEEL.face, INK)
    panel(pen, (x, y, end, bottom), bottom - 4, DARK)
    x0, y0, x1, y1 = (10, 7, 21, 23) if rear else (6, 12, 24, 19)
    pen.rectangle((x0, y0, x1, y1), WHITE.top, INK)
    if rear:
        pen.rectangle((10, 3, 21, 7), WHITE.edge, INK)
        pen.line((12, 21, 19, 21), DISPLAY)
    else:
        pen.rectangle((23, 12, 27, 19), WHITE.edge, INK)
        rail(pen, [(8, 19), (22, 19)], STEEL, 1)


def medical_cart(pen, rear, kind):
    contact(pen, (4, 26, 27, 31))
    x, right = (5, 26) if rear else (6, 23)
    panel(pen, (x, 8, right, 27), 15, DARK)
    for wheel in (x + 2, right - 4):
        pen.rectangle((wheel, 26, wheel + 2, 29), INK)
    if kind == "autodoc":
        arm = [(19, 18), (19, 7), (13, 4), (8, 8)] if rear else [(16, 19), (16, 9), (25, 5), (28, 12)]
        rail(pen, arm, WHITE, 2)
        pen.rectangle((arm[-1][0] - 1, arm[-1][1], arm[-1][0] + 1, arm[-1][1] + 3), AMBER, INK)
    else:
        panel(pen, (x + 2, 4, right - 2, 16), 11, WHITE)
        vent(pen, x + 4, 18, 8, 3)
        tube = [(9, 17), (8, 21), (13, 25), (17, 22)] if rear else [(21, 14), (27, 18), (27, 23), (23, 25), (21, 22)]
        rail(pen, tube, WHITE, 1)
        if not rear:
            pen.rectangle((21, 10, 25, 15), INK)
            pen.point((23, 11), DISPLAY)


def workshop(pen, rear, tool):
    contact(pen, (3, 25, 30, 31))
    width = 26 if rear or tool == "lathe" else 23
    right = 3 + width
    panel(pen, (3, 17, right, 28), 22, STEEL)
    vent(pen, 6, 23, 8, 2)
    pen.line((right - 8, 25, right - 4, 25), AMBER)
    if tool in ("press", "drill", "bandsaw"):
        upright_width = 4 if tool == "drill" else 6
        panel(pen, (5, 3, 5 + upright_width, 23), 8, DARK)
        panel(pen, (6, 3, right - 3, 12), 8, STEEL)
        if tool == "bandsaw":
            pen.rounded_rectangle((5, 3, 17, 17), 3, DARK.face, INK)
            pen.arc((7, 4, 15, 14), 190, 350, STEEL.edge)
            rail(pen, [(right - 5, 8), (right - 5, 21)], DARK, 1)
        elif tool == "press":
            rail(pen, [(right - 9, 9), (right - 9, 17)], WHITE, 3)
            panel(pen, (right - 13, 16, right - 4, 23), 19, DARK)
        else:
            rail(pen, [(right - 6, 9), (right - 6, 17)], WHITE, 1)
            if not rear:
                rail(pen, [(right - 5, 9), (right, 15)], width=1)
    elif tool == "lathe":
        panel(pen, (4, 7, 12, 21), 12, DARK)
        panel(pen, (23, 10, 29, 20), 14, DARK)
        rail(pen, [(9, 15), (24, 15)], WHITE, 2)
        pen.rectangle((14, 13, 19, 17), STEEL.face, INK)
        if rear:
            panel(pen, (9, 10, 25, 19), 16, DARK)
            vent(pen, 11, 13, 12, 2)
        else:
            rail(pen, [(19, 17), (19, 20), (22, 20)], DARK, 1)
    else:
        blade_x = 19 if rear else 23
        if tool == "mitre":
            rail(pen, [(9, 18), (9, 8), (blade_x, 6)], STEEL, 2)
            pen.line((11, 7, 17, 7), AMBER, 2)
        blade = (blade_x - 4, 9, blade_x + 3, 17) if rear else (blade_x - 2, 7, blade_x + 1, 18)
        pen.ellipse(blade, STEEL.edge, INK)
        pen.point((blade_x, 13), STEEL.face)
        pen.line((7, 17, right - 4, 17), STEEL.edge)


def recreation(pen, rear, machine):
    contact(pen, (2, 26, 30, 31))
    if machine == "cycle":
        cx = 16 if rear else 22
        pen.ellipse((cx - 5, 16, cx + 5, 27), DARK.face, INK)
        rail(pen, [(cx, 19), (cx, 7), (cx + 3, 6)], DARK, 2)
        rail(pen, [(14 if rear else 8, 11), (14 if rear else 8, 22), (cx, 22)], STEEL, 2)
        pen.rectangle((10 if rear else 4, 9, 19 if rear else 12, 12), DARK.face, INK)
        pen.line((cx - 2, 23, cx + 2, 23), AMBER)
        pen.rectangle((cx - 3, 5, cx + 3, 8), STEEL.top, INK)
        return
    if machine == "treadmill":
        belt = (7, 9, 24, 28) if rear else (2, 17, 29, 26)
        panel(pen, belt, belt[3] - 3, DARK)
        x, y, right, bottom = belt
        pen.rectangle((x + 3, y + 2, right - 3, bottom - 4), BELT, INK)
        cx = 16 if rear else 24
        rail(pen, [(cx + 2, 24), (cx + 2, 9), (cx - 3, 9)], STEEL, 1)
        pen.rectangle((cx - 5, 6, cx + 5, 9), DARK.face, INK)
        pen.line((cx - 3, 7, cx + 3, 7), STEEL.edge if rear else DISPLAY)
        return
    # Pinball cabinet. Keep the playfield angled below the tall backbox.
    x, right = (4, 27) if rear else (3, 28)
    post = 7 if rear else 22
    for leg in (x + 3, right - 5):
        pen.rectangle((leg, 20, leg + 2, 29), STEEL.face, INK)
    pen.polygon([(x, 17), (right, 12), (right, 19), (x, 23)], DARK.face, INK)
    pen.line((x + 2, 18, right - 2, 13), AMBER, 2)
    panel(pen, (post - 4, 4, post + 6, 16), 10, DARK)
    pen.line((post - 2, 7, post + 4, 7), STEEL.top if rear else ROSE, 2)


def metal_bench(pen, rear):
    contact(pen, (3, 25, 29, 30))
    if rear:
        for x in (5, 23):
            pen.rectangle((x, 17, x + 2, 27), STEEL.face, INK)
        panel(pen, (2, 11, 29, 23), 19, STEEL)
        for y in (13, 16, 19):
            pen.line((4, y, 27, y), DARK.face)
        pen.line((5, 12, 5, 22), STEEL.seam)
        pen.line((25, 12, 25, 22), STEEL.seam)
    else:
        for x, y in ((10, 22), (20, 20), (12, 12), (20, 9)):
            pen.rectangle((x, y, x + 2, y + 5), STEEL.face, INK)
        pen.polygon([(9, 20), (12, 10), (22, 9), (23, 20), (19, 23), (10, 24)], STEEL.top, INK)
        pen.line((10, 20, 21, 18), STEEL.seam)
        rail(pen, [(11, 22), (10, 9), (13, 5), (19, 5), (21, 18)], STEEL, 2)
        pen.line((14, 6, 17, 17), STEEL.seam, 2)


def console(pen, rear, status):
    contact(pen, (4, 26, 29, 31))
    if rear:
        panel(pen, (4, 5, 27, 28), 15, DARK)
        vent(pen, 7, 15, 16, 4)
        if status == "broken":
            pen.line((9, 13, 12, 18, 10, 21, 15, 25), INK)
        return
    panel(pen, (6, 6, 23, 28), 16, DARK)
    pen.polygon([(21, 7), (25, 8), (25, 19), (29, 22), (22, 22)], STEEL.top, INK)
    pen.line((24, 9, 24, 17), INK, 2)
    if status == "broken":
        pen.line((22, 9, 24, 10, 22, 12, 24, 14, 22, 17), STEEL.edge)
        pen.point((27, 20), AMBER)
    else:
        pen.line((25, 10, 25, 16), DISPLAY)
        pen.line((26, 21, 28, 21), STEEL.edge)


def drawings():
    beds = facing_views(patient_bed)
    terminals = facing_views(console, "active")
    return {
        "f_air_conditioner": facing_views(enclosed, "conditioner"),
        "f_3d_printer": facing_views(enclosed, "printer"),
        "f_3d_printer_advanced": facing_views(enclosed, "advanced"),
        "f_laser_cutter": facing_views(enclosed, "laser"),
        "f_fume_hood": facing_views(enclosed, "hood"),
        "f_autodoc_couch": beds,
        "f_scan_bed": beds,
        "f_autodoc": facing_views(medical_cart, "autodoc"),
        "f_dialysis": facing_views(medical_cart, "dialysis"),
        "f_hydraulic_press": facing_views(workshop, "press"),
        "f_drill_press": facing_views(workshop, "drill"),
        "f_bandsaw": facing_views(workshop, "bandsaw"),
        "f_tablesaw": facing_views(workshop, "table"),
        "f_mitresaw": facing_views(workshop, "mitre"),
        "f_heavy_lathe": facing_views(workshop, "lathe"),
        "f_ergometer": facing_views(recreation, "cycle"),
        "f_treadmill": facing_views(recreation, "treadmill"),
        "f_pinball_machine": facing_views(recreation, "pinball"),
        "f_metal_bench": facing_views(metal_bench),
        "f_console_table": terminals,
        "f_artifact_analyzer_console": terminals,
        "f_console_broken_table": facing_views(console, "broken"),
    }
