"""Small, co-registered views of a constructed study for architectural comparison."""

from collections import Counter
from struct import pack
from zlib import compress, crc32

from .cli import FloorImage


def png(rows):
    """Encode flat RGB panels without requiring a graphics library or a display."""
    def chunk(kind, data):
        return pack(">I", len(data)) + kind + data + pack(">I", crc32(kind + data))

    header = pack(">IIBBBBB", len(rows[0]) // 3, len(rows), 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", compress(b"".join(b"\0" + row for row in rows))) + chunk(b"IEND", b""))


KEY = ("From left: figure-ground (built dark, paving grey, landscape pale), architectural plan "
       "(solid black, glazing cyan, doors orange, open passages yellow, fixtures grey), "
       "space masks (colors in list, furniture black). White seams mark space edges. North up.")
COLORS = ("ef9985", "9ddbe2", "b4ce77", "c3a2eb", "ffcf68", "83aef2", "eea0c9", "82c6a1")


def drawings(site, number, bounds):
    catalog = site.sketch.repo.tile_catalog
    families = site.sketch.repo.structural_families
    cells = site.sketch.cells
    spaces = {s.name: s for _, level in site.plan.levels() for s in level.spaces}
    colors = {name: COLORS[i % len(COLORS)] for i, name in enumerate(spaces)}
    summary = []
    for name, space in spaces.items():
        mask = site.sketch.regions[name]
        doors = [o.id for o in site.opening_specs if name in o.connects]
        fixtures = Counter(cells[p].furniture for p in mask if cells[p].furniture)
        summary.append([name, colors[name], site.approaches[name], len(mask), doors, dict(fixtures)])
    images = []
    for z, extent in bounds.items():
        x0, y0, x1, y1 = extent
        scale = max(3, min(13, 500 // (x1 - x0 + 1)))
        rows = []

        def tile(p):
            if p not in cells:
                return ("ffffff",) * 3
            item = cells[p]
            family = families.get(item.terrain)
            name = site.space_at.get(p)
            built = p in site.boundaries or family in {"roof", "floor", "walls", "windows", "doors"}
            ground = "293545" if built else "b4b6ba" if "ROAD" in catalog[item.terrain]["flags"] else "e1ecd9"
            if p in site.thresholds:
                line = "ef8626" if family in {"doors", "gates"} else "ffdb55"
            elif family == "windows" or "glass" in item.terrain and p in site.boundaries:
                line = "28baca"
            elif p in site.boundaries:
                line = "161924"
            else:
                line = "acb1be" if item.furniture else "faf7ec" if built else "e3eddc"
            return ground, line, "293545" if item.furniture else colors.get(name, line)

        for y in range(y0, y1 + 1):
            panels = [bytearray() for _ in range(3)]
            top = bytearray()
            for x in range(x0, x1 + 1):
                p = (x, y, z)
                name = site.space_at.get(p)
                for i, color in enumerate(tile(p)):
                    pixel = bytes.fromhex(color)
                    left = i == 2 and name and name != site.space_at.get((x - 1, y, z))
                    panels[i].extend((b"\xff" * 3 if left else pixel) + pixel * (scale - 1))
                top.extend(b"\xff" * (scale * 3) if name and name != site.space_at.get((x, y - 1, z))
                           else panels[2][-scale * 3:])
            line = b"\xff" * 24
            rows.append(line.join([*panels[:2], top]))
            rows.extend([line.join(panels)] * (scale - 1))
        images.append(FloorImage(z, extent, f"study {number} plans", png(rows)))
    return summary, images


def open_ground(site):
    """Separate a clear bay from the parts already serving entrances, equipment and access."""
    from .design import nearby
    from .design_evidence import open_rectangle

    faces = {p for by_space in site.faces.values() for side in by_space.values() for p in side}
    reserved = site.sketch.reserved | site.access_points | faces
    result = []
    for name, mask in site.sketch.regions.items():
        clear = {p for p in mask if site.walkable(p)}
        if not clear:
            continue
        occupied = {p for p in mask if site.sketch.cells[p].furniture}
        working = {q for p in occupied for q in nearby(p)}
        residual = clear - working - reserved
        result.append([name, len(clear), open_rectangle(clear), len(residual), open_rectangle(residual)])
    return result


def trial_grid(site, z):
    level = {p for p in site.sketch.cells if p[2] == z}
    xs, ys, _ = zip(*level)

    def cell(p):
        if p in site.thresholds:
            return "+"
        if p in site.boundaries:
            return "#"
        if p in level and site.sketch.cells[p].furniture:
            return "X"
        return "." if p in site.space_at else " "

    return "\n".join("".join(cell((x, y, z)) for x in range(min(xs), max(xs) + 1)).rstrip()
                     for y in range(min(ys), max(ys) + 1))
