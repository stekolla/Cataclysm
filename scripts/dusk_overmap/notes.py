"""Reuse Dusk item and event art for SPRITE notes in the independent overmap pack."""

from collections import defaultdict
from PIL import Image

from inventory import ROOT, definitions, many
from cata_json import read_json
from sprite_layers import restore
from tileset_missing_items import load_items, lookup, resolve_items


def note_sprites(work, folder, reserved):
    local = ROOT / "gfx/cataclysm_dusk"
    config = read_json(local / "tile_config.json")
    direct = {}
    sheets = {}
    shared = {}
    start = 0
    for sheet in config["tiles-new"]:
        image = Image.open(local / sheet["file"]).convert("RGBA")
        width = sheet.get("sprite_width", 32)
        height = sheet.get("sprite_height", 32)
        if "sprite_layers" in sheet:
            restore(image, (width, height), start, sheet["sprite_layers"], shared)
        columns = image.width // width
        sheets[start] = image, columns, width, height
        for tile in sheet["tiles"]:
            for key in many(tile["id"]):
                direct[key] = tile
        start += columns * (image.height // height)

    items, abstract, ignored = load_items([ROOT / "data/json", ROOT / "data/mods"])
    resolved = resolve_items(items, abstract)
    targets = {
        k
        for k, (_, fake) in resolved.items()
        if not fake and items[k].kind != "MONSTER"
    }
    extras = set(
        x["looks_like"] for x in definitions(work, "map_extra") if x["looks_like"]
    )
    missing = []
    grouped = defaultdict(list)
    for key in sorted(targets | extras):
        labels = []
        if key in targets:
            labels.append("dusk_item_" + key)
        if key in extras and key not in reserved:
            labels.append(key)
        if not labels:
            # Map extras may deliberately name an existing overmap terrain.
            continue
        if reserved.intersection(labels):
            raise ValueError(f"Note name collision {labels}")
        match, _ = lookup(key, resolved, direct, {})
        tile = direct.get(match, {})
        frame = tile.get("fg", tile.get("bg"))
        if frame is None:
            if key in ignored:
                missing.append(
                    (key, "internal weapon or ammunition without a ground sprite")
                )
            else:
                raise ValueError(f"Unresolved note sprite {key}")
            continue
        while isinstance(frame, (list, dict)):
            frame = frame[0] if isinstance(frame, list) else frame["sprite"]
        grouped[frame].extend(labels)

    entries = []
    for frame, keys in grouped.items():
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
