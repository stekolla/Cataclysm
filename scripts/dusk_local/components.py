"""Sewing materials. Keep silhouettes legible beneath the item highlight."""

from PIL import Image, ImageDraw

MATERIALS = {
    "backing_strip": ("#bb986b", "#ffe3aa"),
    "chitin_panel": ("#538078", "#9bd6b3"),
    "composite_panel": ("#587288", "#abcad3"),
    "hardened_panel": ("#727986", "#dbd8ca"),
    "impact_pad": ("#976154", "#ffad68"),
    "insulation_panel": ("#b48e69", "#fce69e"),
    "kevlar_panel": ("#a07d39", "#f9cd69"),
    "leather_panel": ("#905341", "#d69464"),
    "pocket_assembly": ("#47748b", "#97cfca"),
    "quilted_pad": ("#856378", "#dfaaaa"),
}
INK = "#091925"


def draw(folder):
    entries = []
    sheet = Image.new("RGBA", (160, 64), "#253743")
    for i, (key, (face, light)) in enumerate(MATERIALS.items()):
        img = Image.new("RGBA", (32, 32))
        pen = ImageDraw.Draw(img)
        if key == "backing_strip":
            for y in (9, 17):
                pen.rectangle((3, y, 28, y + 6), face, INK)
                pen.line((5, y + 1, 26, y + 1), light)
                for x in range(6, 28, 4):
                    pen.line((x, y + 4, x + 1, y + 4), INK)
        else:
            pen.rounded_rectangle((5, 6, 27, 27), 5, INK)
            pen.rounded_rectangle((5, 4, 26, 25), 4, face, INK, 2)
            pen.line((9, 6, 22, 6), light)
            pen.line((7, 8, 7, 20), light)
            if key == "pocket_assembly":
                pen.polygon([(8, 8), (23, 8), (23, 13), (16, 16), (8, 13)], light, INK)
                pen.rectangle((15, 11, 16, 12), INK)
                pen.line((10, 15, 10, 21, 21, 21, 21, 15), light)
            elif key in ("quilted_pad", "kevlar_panel", "impact_pad"):
                step = 3 if key == "kevlar_panel" else 6
                for y in range(9, 22, step):
                    for x in range(9, 23, step):
                        pen.rectangle(
                            (x, y, x + step - 2, min(y + step - 2, 22)), light
                        )
                        if key != "impact_pad":
                            pen.line((x, y, x + step - 2, min(y + step - 2, 22)), face)
            elif key in ("chitin_panel", "insulation_panel"):
                for y in (9, 14, 19):
                    pen.line((9, y, 16, y + 3, 22, y), light, 2)
                    pen.line((10, y - 1, 16, y + 1, 21, y - 1), INK)
            else:
                for x in (9, 21):
                    for y in (8, 20):
                        pen.rectangle((x, y, x + 1, y + 1), light)
                if key == "composite_panel":
                    for x in (10, 14, 18):
                        pen.line((x, 18, x + 4, 11), light, 2)
                elif key == "hardened_panel":
                    pen.rectangle((12, 11, 19, 18), light, INK)
                else:
                    pen.arc((8, 9, 23, 18), 10, 165, light, 2)
        name = "sewing_" + key
        img.save(folder / (name + ".png"))
        sheet.alpha_composite(img, (32 * (i % 5), 32 * (i // 5)))
        entries.append({"id": key, "fg": name, "rotates": False})
    sheet.resize((640, 256), Image.Resampling.NEAREST).save(
        folder.parents[1] / "components.png"
    )
    return entries
