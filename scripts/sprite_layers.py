"""Resolve the same palette, inheritance and cutouts as the SDL atlas loader."""

from PIL import Image

CLEAR = (0, 0, 0, 0)
CUT = (255, 0, 255, 255)


def box(image, size, local):
    w, h = size
    cols = image.width // w
    x, y = local % cols * w, local // cols * h
    return x, y, x + w, y + h


def compose(base, detail, pairs):
    def rgba(rgb):
        return (*rgb.to_bytes(3, "big"), 255)

    paint = {rgba(a): rgba(b) for a, b in zip(pairs[::2], pairs[1::2], strict=True)}
    result = Image.new("RGBA", base.size)
    result.putdata([
        paint.get(src, src) if not top[3] else CLEAR if top == CUT else top
        for src, top in zip(base.get_flattened_data(), detail.get_flattened_data(), strict=True)
    ])
    return result


def restore(sheet, size, offset, layers, shared):
    """Expand in place for offline review and unpacking."""
    def bounds(index):
        return box(sheet, size, index - offset)

    for source, target, palette in layers["variants"]:
        base = shared[source] if source < offset else sheet.crop(bounds(source))
        area = bounds(target)
        sheet.paste(compose(base, sheet.crop(area), layers["palettes"][palette]), area)
    for index in layers["exports"]:
        shared[index] = sheet.crop(bounds(index))
