"""Visible surface details on shared ground, court and door artwork."""

from PIL import Image, ImageDraw

from cata_json import read_json, write_json
from connections import E, N, S, W
from materials import INK, STEEL, foreground, fragment
from structures import masks


def court(mask):
    image, pen = foreground()
    for width, color in ((4, "#a76f36"), (3, "#edbd5a")):
        for bit, point in ((S, (16, 32)), (N, (16, -1)), (E, (32, 16)), (W, (-1, 16))):
            if (mask or (E | W)) & bit:
                pen.line(((16, 16), point), color, width)
        pen.rectangle((15, 15, 17, 17), color)
    return image


def grave(fresh):
    image, pen = foreground()
    pen.ellipse((7, 7, 25, 29), "#604337", "#342a2b")
    pen.ellipse((8, 7, 24, 25), "#825f42")
    for x, y in ((10, 11), (17, 12), (13, 16), (10, 21), (17, 21)):
        if fresh:
            fragment(pen, x, y, 6, 4)
        else:
            pen.line((x, y, x + 3, y), "#a57d55")
            pen.line(((x, y - 3), (x + 1, y), (x + 3, y - 4)), "#819351")
            pen.line((x + 1, y, x + 3, y), "#495733")
    if fresh:
        pen.rectangle((14, 1, 18, 13), "#906048", "#392b2a")
        pen.rectangle((9, 4, 23, 8), "#af7749", "#392b2a")
        pen.line((10, 5, 22, 5), "#e3b174")
        pen.point((16, 6), INK)
    return image


def sediment(bog):
    image, pen = foreground()
    pen.ellipse((3, 6, 28, 26), "#322c32", "#534137")
    pen.ellipse((5, 10, 26, 25), "#695247" if bog else "#785d46")
    if bog:
        pen.ellipse((6, 12, 25, 23), "#495150")
        pen.line((9, 15, 15, 15), "#889380")
        pen.line((16, 19, 22, 19), "#889380")
        pen.line((9, 23, 15, 24), "#ac7352", 2)
    else:
        for x, y in ((8, 14), (15, 11), (19, 18), (12, 20)):
            fragment(pen, x, y, 5, 3)
            pen.line((x - 2, y + 3, x, y + 3), "#d4ac64")
    return image


def apply(source):
    folder = source / "pngs_town_32x32"
    path = folder / "entries.json"
    entries = read_json(path)
    art = {p.stem: p for p in source.glob("pngs_*/*.png")}

    def save(name, image):
        image.save(folder / (name + ".png"))
        return name

    floor = next(tile for tile in entries if tile["fg"] == "town_t_floor_waxed")
    if set(floor["id"]) != {"t_floor_waxed", "t_floor_wax", "t_floor_waxed_y"}:
        raise ValueError("Check new wax floor aliases before splitting materials")
    floor["id"] = "t_floor_waxed"
    tile = {"id": "t_floor_waxed_y", "fg": "court_0", "bg": floor["fg"]}
    for mask in range(16):
        save(f"court_{mask}", court(mask))
    masks(tile, "court")
    entries.append(tile)
    # Wax flooring is solid wax. Only waxed hardwood carries court lines.
    wax = Image.new("RGBA", (32, 32), "#ac8854")
    pen = ImageDraw.Draw(wax)
    for x, y in ((3, 6), (14, 18), (23, 7), (6, 25)):
        pen.line(((x, y), (x + 2, y - 3), (x + 6, y - 3)), "#cba66c")
        pen.line(((x + 6, y + 3), (x + 8, y), (x + 6, y - 3)), "#99764c")
    entries.append({"id": "t_floor_wax", "fg": save("solid_wax", wax)})

    for key, image, ground in (
        ("t_grave", grave(False), "land_dirt_0"),
        ("t_grave_new", grave(True), "land_dirt_0"),
        ("t_clay_bog", sediment(True), "land_mud_0"),
        ("t_alluvial_deposit", sediment(False), "land_mud_0"),
    ):
        entries.append({"id": key, "fg": save("surface_" + key, image), "bg": ground})

    # Preserve the approved open footprint, broken gaps and boarding.
    for suffix, stem in (
        ("c", "dusk_t_door_c"),
        ("o", "dusk_t_door_o"),
        ("b", "site_t_door_b"),
        ("boarded", "finish_boarded_site_t_window_boarded"),
        ("boarded_damaged", "finish_boarded_damaged"),
    ):
        with Image.open(art[stem]) as original:
            image = original.convert("RGBA")
        pen = ImageDraw.Draw(image)
        if suffix == "c":
            for y in (7, 20):
                pen.rectangle((5, y, 26, y + 4), "#865037", "#382829")
                pen.line((6, y + 1, 25, y + 1), "#ca8b51")
        for y in (5, 14, 23):
            pen.rectangle((2, y, 5 if suffix == "o" else 8, y + 2), STEEL.face, INK)
            pen.line((3, y + 1, 4, y + 1), STEEL.edge)
        key = "t_rdoor_" + suffix
        entries.append({"id": key, "fg": save("reinforced_" + suffix, image), "bg": "dusk_t_floor_02"})
    write_json(path, entries)
