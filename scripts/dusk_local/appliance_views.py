"""Equipment profiles and rear construction, keeping the approved working faces."""

from functools import cache

from PIL import ImageOps
from materials import INK, STEEL, OAK, Material, controls, foreground, panel, rail

ICE = Material("#daf1dc", "#9abfc1", "#618697", "#324b5b")
DARK = Material("#849faa", "#465c6b", "#293e4e", "#182735")
RUST = Material("#ffc48b", "#cb7751", "#934840", "#562f39")
TEAL = "#79d2d1"


def housing_body(name, side):
    image, p = foreground()
    cold = "fridge" in name or "freezer" in name
    glass = "glass" in name
    vend = "vending" in name or "gas_console" in name
    small = "mini" in name
    low = name in (
        "freezer",
        "freezer_industrial",
        "gridmicrowave",
        "space_heater",
        "space_heater_large",
        "grid_air_conditioner",
    )
    tall = (
        glass
        or vend
        or name in ("server", "supercomputer", "arcade_machine", "speaker_cabinet")
    )
    top = 1 if tall else 12 if small else 9 if low else 5
    x = 7 if small else 5 if side else 2
    right = 31 - x
    body = (
        ICE if cold else RUST if vend and "gas" not in name else DARK if tall else STEEL
    )
    panel(p, (x, top, right, 29), top + 4, body)
    p.line((x + 2, 29, right - 2, 29), INK, 2)

    if side:
        # Working edge, recessed handles and the seam of a hinged door.
        lip = right - 2
        p.rectangle((lip, top, right + 1, 28), body.top, INK)
        if glass:
            p.rectangle((lip - 3, top + 3, lip, 24), "#37657a", INK)
            p.line((lip - 2, top + 5, lip - 2, 19), TEAL)
        if cold or vend or name == "gridmicrowave":
            rail(
                p,
                [
                    (right + 1, top + 5),
                    (right + 2, top + 5),
                    (right + 2, top + 10),
                    (right + 1, top + 10),
                ],
                width=1,
            )
        if name == "freezer":
            p.rectangle((x, top, right, top + 5), ICE.top, INK)
            p.line((x + 1, top + 1, right - 1, top + 1), ICE.edge)
        if vend:
            p.rectangle((x + 3, top + 6, lip - 3, top + 14), body.seam, INK)
            p.line((x + 4, top + 12, lip - 4, top + 7), body.edge, 2)
            if name.endswith("_o"):
                p.line(
                    (lip, top + 4, lip - 1, top + 9, lip + 1, top + 12, lip, top + 16),
                    INK,
                )
        if name == "arcade_machine":
            p.polygon(
                [
                    (right, 3),
                    (right + 3, 4),
                    (right, 15),
                    (right + 4, 17),
                    (right + 4, 20),
                    (right, 20),
                ],
                "#924661",
                INK,
            )
            p.line((right + 2, 6, right, 13), TEAL)
            p.rectangle((x + 3, top + 6, x + 9, top + 13), "#924661", INK)
        if name == "speaker_cabinet":
            p.rectangle((x + 6, 12, x + 13, 17), INK, body.top)
        if name.startswith("space_heater") or name in (
            "air_filter",
            "grid_air_conditioner",
        ):
            for i in range(x + 3, lip - 1, 3):
                p.line((i, top + 6, i, 24), INK)
        else:
            for y in (22, 24, 26):
                p.line((x + 3, y, x + 9, y), INK)
    else:
        p.rectangle((x + 3, top + 6, right - 3, 27), body.seam, INK)
        if cold:
            for y in range(top + 8, 25, 3):
                p.line((x + 5, y, right - 5, y), STEEL.edge)
                col = x + 5 if (y - top) % 2 else right - 5
                p.line((col, y, col, y + 2), STEEL.top)
            p.rectangle((x + 4, 24, x + 9, 27), INK)
        elif name == "speaker_cabinet":
            p.ellipse((10, 9, 21, 20), INK, body.top)
            p.rectangle((12, 22, 19, 25), body.top, INK)
            p.point((14, 23), "#f38d5c")
        else:
            for y in range(top + 8, 22, 3):
                p.line((x + 5, y, right - 5, y), body.top)
            p.rectangle((x + 5, 23, x + 9, 26), INK, body.top)
            p.line((right - 6, 24, right - 6, 29, right - 2, 30), INK, 2)
    return image, (x + 2, top + 2)


@cache
def glass_cabinet_body(side):
    # Both glass cabinets share the authored side profile and condenser back.
    return housing_body("glass_fridge", side)


def power_indicator(origin, powered):
    image, p = foreground()
    x, y = origin
    color = "#88df9a" if powered else "#eead62"
    p.rectangle((x, y, x + 4, y + 3), INK)
    p.rectangle((x + 1, y + 1, x + 3, y + 2), color)
    return image


def housing(key, side):
    name = key.removesuffix("_on").removesuffix("_off")
    if name in ("glass_fridge", "glass_freezer"):
        body, anchor = glass_cabinet_body(side)
        body = body.copy()
    else:
        body, anchor = housing_body(name, side)
    if key != name:
        body.alpha_composite(power_indicator(anchor, key.endswith("_on")))
    return body


def instrument(name, side):
    image, p = foreground()
    organ = name == "organ"
    panel(p, (4, 8, 23 if side else 27, 26), 12, OAK)
    if organ:
        for i in range(6 if side else 8):
            x = 5 + i * (2 if side else 3)
            rail(p, [(x, 2 + i % 3), (x, 12)], width=1)
    if side:
        panel(p, (18, 15, 29, 21), 18, OAK)
        p.line((23, 16, 28, 16), ICE.edge, 2)
        p.line((26, 21, 26, 28), INK, 3)
        p.line((9, 12, 9, 24), OAK.seam, 2)
    else:
        for x in (6, 15, 24):
            p.rectangle((x, 13, x + 1, 27), OAK.seam)
        p.line((7, 24, 14, 14), OAK.top, 2)
        p.line((17, 14, 23, 24), OAK.top, 2)
    return image


def hearth(name, side):
    image, p = foreground()
    if name == "fireplace":
        l, r = (7, 24) if side else (2, 29)
        for row in range(5):
            y = 8 + 4 * row
            p.rectangle((l, y, r, y + 3), "#675455", INK)
            for x in range(l + 4 + (row % 2) * 4, r, 9):
                p.line((x, y, x, y + 3), INK)
            p.line((l + 1, y + 1, r - 1, y + 1), "#907465")
        panel(p, (l - 2, 3, r + 2, 9), 6, OAK)
        if side:
            p.rectangle((r - 2, 12, r + 1, 26), INK)
            p.rectangle((r, 21, r + 1, 24), "#b46438")
            p.line((r - 2, 26, r + 4, 26), STEEL.top, 3)
    else:
        x = 10 if side else 16
        rail(p, [(x, 12), (x, 2), (x + 4, 2)], DARK, 4)
        panel(p, (6, 10, 25, 26), 15, DARK)
        for x in (7, 22):
            p.rectangle((x, 26, x + 2, 29), INK)
        if side:
            p.rectangle((23, 16, 27, 25), INK, STEEL.top)
            p.rectangle((27, 17, 29, 19), OAK.top, INK)
        for y in (18, 20, 22):
            p.line((10, y, 19, y), STEEL.top)
    return image


def dispenser(name, side):
    image, p = foreground()
    panel(p, (8, 11, 23, 28), 15, STEEL)
    p.rounded_rectangle((10, 2, 21, 12), 3, DARK.face, INK)
    p.rectangle((11, 5, 20, 9), "#58b7d3")
    p.line((13, 4, 13, 8), ICE.edge)
    if side:
        p.rectangle((21, 15, 24, 22), INK)
        p.rectangle((23, 15, 25, 17), "#58b7d3")
        p.line((21, 23, 25, 23), STEEL.top, 2)
    else:
        rail(p, [(12, 18), (12, 24), (18, 24), (18, 28)], width=1)
    return image


def purifier(key, side):
    image, p = foreground()
    panel(p, (9 if side else 4, 5, 23 if side else 27, 13), 9, STEEL)
    for x in [14] if side else [5, 13, 21]:
        p.rounded_rectangle((x, 12, x + 6, 27), 3, DARK.face, INK)
        p.rectangle((x + 1, 14, x + 5, 23), "#58b7d3" if x == 13 else STEEL.top)
        p.line((x + 2, 15, x + 2, 22), ICE.edge)
    if side:
        rail(p, [(7, 24), (7, 10), (11, 10)], width=1)
    else:
        rail(p, [(4, 18), (27, 18)], width=1)
    controls(p, key, 13 if side else 11, 6)
    return image


def kitchen(name, side):
    image, p = foreground()
    coffee = name == "gridcoffeemaker"
    left = 8 if coffee else 3
    right = 31 - left
    panel(p, (left, 5, right, 26), 9, DARK)
    if side:
        p.rectangle((right - 7, 11, right, 22), INK)
        if coffee:
            p.rounded_rectangle((right - 6, 15, right, 21), 2, "#ad7046", STEEL.top)
        else:
            rail(p, [(right - 5, 12), (right - 5, 16)], width=1)
            p.line((right - 2, 11, right - 2, 15), "#58b7d3")
        p.rectangle((right - 7, 22, right + 2, 24), STEEL.top, INK)
    else:
        for y in (13, 16, 19):
            p.line((left + 3, y, right - 3, y), STEEL.top)
        rail(p, [(13, 23), (13, 29), (18, 29)], width=1)
    return image


def drawings():
    powered = (
        "glass_fridge",
        "glass_freezer",
        "minifridge",
        "minifreezer",
        "freezer",
        "freezer_industrial",
        "space_heater",
        "space_heater_large",
        "grid_air_conditioner",
    )
    single = (
        "vending_c",
        "vending_o",
        "vending_reinforced",
        "aut_gas_console",
        "aut_gas_console_o",
        "gridmicrowave",
        "server",
        "supercomputer",
        "speaker_cabinet",
        "control_station",
        "sample_freezer",
        "air_filter",
        "arcade_machine",
        "piano",
        "organ",
    )
    result = {}
    for key in [
        *single,
        *(name + suffix for name in powered for suffix in ("", "_off", "_on")),
    ]:
        draw = instrument if key in ("piano", "organ") else housing
        east = draw(key, True)
        result["f_" + key] = [None, ImageOps.mirror(east), draw(key, False), east]
    for draw, keys in [
        (hearth, ("woodstove", "fireplace")),
        (kitchen, ("gridcoffeemaker", "gridsoda_machine")),
        (dispenser, ("water_dispenser",)),
        (purifier, ("water_purifier", "water_purifier_on", "water_purifier_off")),
    ]:
        for key in keys:
            east = draw(key, True)
            result["f_" + key] = [None, ImageOps.mirror(east), draw(key, False), east]
    for alias in ("f_hub_sample", "f_hub_culture"):
        result[alias] = result["f_glass_fridge"]
    return result
