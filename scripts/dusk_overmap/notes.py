"""Reuse Dusk item and event art for SPRITE notes in the independent overmap pack."""

from collections import defaultdict
from PIL import Image

from inventory import ROOT, definitions, many
from cata_json import read_json
from tileset_missing_items import load_items, lookup, resolve_items


def note_sprites(work, folder, reserved):
    local = ROOT / "gfx/cataclysm_dusk"
    config = read_json(local / "tile_config.json")
    direct = {}
    sheets = {}
    start = 0
    for sheet in config["tiles-new"]:
        image = Image.open(local / sheet["file"]).convert("RGBA")
        width = sheet.get("sprite_width", 32)
        height = sheet.get("sprite_height", 32)
        columns = image.width // width
        sheets[start] = image, columns, width, height
        for tile in sheet["tiles"]:
            for key in many(tile["id"]):
                direct[key] = tile
        start += columns * (image.height // height)

    items, abstract, ignored = load_items([ROOT / "data/json"])
    resolved = resolve_items(items, abstract)
    targets = {
        k for k, (_, fake) in resolved.items() if not fake and not k.startswith("mon_")
    }
    targets.update(
        x["looks_like"] for x in definitions(work, "map_extra") if x["looks_like"]
    )
    missing = []
    grouped = defaultdict(list)
    for key in sorted(targets):
        if key in reserved:
            missing.append((key, "uses existing overmap key"))
            continue
        match, _ = lookup(key, resolved, direct, {})
        tile = direct.get(match, {})
        frame = tile.get("fg", tile.get("bg"))
        if not frame:
            if key in ignored:
                missing.append(
                    (key, "internal weapon or ammunition without a ground sprite")
                )
            elif items.get(key) and items[key].path.endswith(
                "clothing_components.json"
            ):
                grouped[None].append(key)
            else:
                raise ValueError(f"Unresolved note sprite {key}")
            continue
        while isinstance(frame, (list, dict)):
            frame = frame[0] if isinstance(frame, list) else frame["sprite"]
        grouped[frame].append(key)

    entries = []
    for frame, keys in grouped.items():
        if frame is None:
            # Bundled clothing components have no free-standing item art.
            # Use a stitched fabric patch rather than a missing-tile marker.
            from PIL import ImageDraw

            canvas = Image.new("RGBA", (32, 32))
            draw = ImageDraw.Draw(canvas)
            draw.rectangle((5, 7, 26, 25), fill="#567687", outline="#081922", width=2)
            for x in range(9, 24, 4):
                for y in [10, 21]:
                    draw.line((x, y, x + 1, y), fill="#fff1cc")
            canvas.save(folder / "note_patch.png")
            entries.append(dict(id=keys, fg="note_patch", rotates=False))
            continue
        offset = max(i for i in sheets if i <= frame)
        image, columns, width, height = sheets[offset]
        y, x = divmod(frame - offset, columns)
        icon = image.crop((x * width, y * height, (x + 1) * width, (y + 1) * height))
        if not icon.getbbox():
            raise ValueError(f"Empty note sprite {keys}")
        icon.thumbnail((32, 32), Image.Resampling.NEAREST)
        canvas = Image.new("RGBA", (32, 32))
        canvas.paste(icon, ((32 - icon.width) // 2, (32 - icon.height) // 2))
        name = f"note_frame_{frame}"
        canvas.save(folder / (name + ".png"))
        entries.append(dict(id=keys, fg=name, rotates=False))
    return entries, missing
