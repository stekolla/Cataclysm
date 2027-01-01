"""Reusable Dusk foreground parts. Coordinates are native pixels, boxes inclusive."""

from typing import NamedTuple

from PIL import Image, ImageDraw


class Material(NamedTuple):
    edge: str
    top: str
    face: str
    seam: str


INK = "#091925"
OAK = Material("#ebbb76", "#bc8050", "#915336", "#5c342b")
LOG = Material("#d68e52", "#965736", "#6d3c2e", "#41252a")
STEEL = Material("#bed6d3", "#748e9a", "#466276", "#283e50")
STONE = Material("#b7b3a4", "#888582", "#59606a", "#393b46")
CARD = Material("#efcb8b", "#cc9960", "#a97042", "#744833")


def foreground():
    image = Image.new("RGBA", (32, 32))
    return image, ImageDraw.Draw(image)


def contact(pen, box):
    """Short footprint only. Leave cast shadows and lighting to the renderer."""
    pen.ellipse(box, "#09192570")


def panel(pen, box, split, material, *, upright=False):
    """A solid lid and a darker usable face with optional upright boards."""
    x, y, right, bottom = box
    if not y + 2 <= split < bottom - 1:
        raise ValueError("Front face must fit below the top")
    pen.rectangle(box, material.face, INK)
    pen.rectangle((x + 1, y + 1, right - 1, split - 1), material.top)
    pen.line((x + 1, y + 1, right - 1, y + 1), material.edge)
    pen.line((x + 1, split, right - 1, split), material.seam)
    if upright:
        for col in range(x + 6, right - 1, 6):
            pen.line((col, y + 2, col, bottom - 1), material.seam)
            pen.point((col - 2, split + 2), INK)


def latch(pen, x, y, material=STEEL):
    pen.rectangle((x - 2, y, x + 2, y + 5), material.top, INK)
    pen.line((x - 1, y + 1, x + 1, y + 1), material.edge)
    pen.point((x, y + 3), INK)


def rail(pen, points, material=STEEL, width=3):
    """Outlined rods, braces, bent scrap and handles with a lit upper edge."""
    pen.line(points, INK, width + 2, joint="curve")
    pen.line(points, material.face, width, joint="curve")
    pen.line([(x, y - width // 2) for x, y in points], material.edge)


def fragment(pen, x, y, width, height, material=STONE):
    """Uneven masonry with a highlighted shoulder and a shaded side."""
    end, base = x + width - 1, y + height - 1
    pen.polygon(
        [
            (x, y + 2),
            (x + 2, y),
            (end - 1, y),
            (end, base - 1),
            (end - 2, base),
            (x + 1, base),
        ],
        material.face,
        INK,
    )
    pen.line((x + 1, y + 2, end - 2, y + 2), material.top, 2)
    pen.line((x + 2, y + 1, end - 2, y + 1), material.edge)


def log_course(pen, x, y, length, *, front=False, end=False):
    """Use the end grain only at a termination or corner."""
    right = x + length - 1
    pen.rectangle((x, y, right, y + 7), LOG.face if front else LOG.top)
    for offset, color in [(1, LOG.top if front else LOG.edge), (6, LOG.seam), (7, INK)]:
        pen.line((x, y + offset, right, y + offset), color)
    if end:
        pen.ellipse((right - 6, y, right, y + 6), OAK.edge, INK)
        pen.ellipse((right - 4, y + 2, right - 2, y + 4), LOG.top)


def controls(pen, key, x, y):
    pen.rectangle((x - 1, y - 1, x + 9, y + 6), INK)
    if key.endswith("_on"):
        pen.rectangle((x + 5, y, x + 7, y + 5), "#98e685")
        pen.line((x, y + 3, x + 2, y + 3), STEEL.face)
    elif key.endswith("_off"):
        pen.rectangle((x, y, x + 4, y + 5), "#f0b867", width=1)
        pen.rectangle((x + 1, y + 1, x + 3, y + 4), INK)
        pen.line((x + 6, y + 3, x + 8, y + 3), STEEL.face)
    else:
        pen.rectangle((x, y, x + 8, y + 5), STEEL.seam)
        pen.line((x + 2, y + 5, x + 6, y), STEEL.top, 2)
