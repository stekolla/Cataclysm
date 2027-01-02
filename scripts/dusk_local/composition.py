"""Compile approved families into shared bases, palette changes and detail layers."""

import csv
from collections import Counter, defaultdict
from itertools import chain

from PIL import Image

import built_variants
import visual_variants
from sprite_layers import CLEAR, CUT, box, restore


def detail_layer(base, variant):
    """Extract dominant opaque substitutions, preserving every exceptional pixel."""
    pixels = list(zip(base.get_flattened_data(), variant.get_flattened_data(), strict=True))
    votes = defaultdict(Counter)
    for src, dst in pixels:
        if src[3] == dst[3] == 255:
            votes[src][dst] += 1
    paint = {}
    for src, counts in sorted(votes.items()):
        dst, count = counts.most_common(1)[0]
        if count > counts[src] + 2:
            paint[src] = dst
    detail = []
    inherited = 0
    for src, dst in pixels:
        if paint.get(src, src) == dst:
            detail.append(CLEAR)
            inherited += bool(dst[3])
        elif dst == CUT or (not dst[3] and dst != CLEAR):
            return None
        else:
            detail.append(dst if dst[3] else CUT)
    # Keep independent art when the patch would be bigger than the shared form.
    changed = len(detail) - detail.count(CLEAR)
    if inherited < changed or not inherited:
        return None
    layer = Image.new("RGBA", base.size)
    layer.putdata(detail)
    palette = [int.from_bytes(bytes(c[:3]), "big") for pair in paint.items() for c in pair]
    return palette, layer


def audit(path, config, wanted, bases, targets):
    """Track the rendering path of every registered local foreground."""
    counts = Counter()
    with (path.parent / "composition.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["sheet", "ids", "frame", "path", "base"])
        seen = set()
        for sheet in config["tiles-new"]:
            for tile in sheet["tiles"]:
                ids = " | ".join(visual_variants.tile_ids(tile))
                frames = {i for group in built_variants.foregrounds(tile).values() for i in group}
                if not frames:
                    writer.writerow([sheet["file"], ids, "", "background only", ""])
                for index in sorted(frames):
                    if index in targets:
                        role, base = targets[index]
                    elif index in bases:
                        role, base = "shared base", ""
                    elif index in wanted:
                        role, base = "independent variant", ""
                    else:
                        role, base = "direct", ""
                    writer.writerow([sheet["file"], ids, index, role, base])
                    if index not in seen:
                        counts[role] += 1
                        seen.add(index)
    print(f"Audited {len(seen)} foregrounds: {dict(counts)}")


def pack(path, config):
    groups = list(chain(built_variants.families(config), visual_variants.families(config)))
    wanted = {i for _, indices in groups for i in indices}
    frames = {}
    sheets = {}
    offset = 0
    for sheet in config["tiles-new"]:
        size = sheet.get("sprite_width", 32), sheet.get("sprite_height", 32)
        with Image.open(path / sheet["file"]) as png:
            count = png.width // size[0] * (png.height // size[1])
            indices = wanted.intersection(range(offset, offset + count))
            if indices:
                image = png.convert("RGBA")
                sheets[offset] = sheet, size, image
                for index in indices:
                    frames[index] = offset, image.crop(box(image, size, index - offset))
        offset += count

    def layers(start):
        return sheets[start][0].setdefault(
            "sprite_layers", {"palettes": [], "variants": [], "exports": []}
        )

    bases, targets = set(), {}
    for category, (source, *variants) in groups:
        if source in targets:
            continue
        start, base = frames[source]
        for index in variants:
            dest, original = frames[index]
            if dest < start or index in bases or index in targets or original.size != base.size:
                continue
            result = detail_layer(base, original)
            if not result:
                continue
            palette, detail = result
            bases.add(source)
            targets[index] = category, source
            if start != dest and source not in layers(start)["exports"]:
                layers(start)["exports"].append(source)
            data = layers(dest)
            if palette not in data["palettes"]:
                data["palettes"].append(palette)
            data["variants"].append([source, index, data["palettes"].index(palette)])
            _, size, image = sheets[dest]
            image.paste(detail, box(image, size, index - dest))

    shared = {}
    for start, (sheet, size, image) in sheets.items():
        if "sprite_layers" not in sheet:
            continue
        file = path / sheet["file"]
        resolved = image.copy()
        restore(resolved, size, start, sheet["sprite_layers"], shared)
        with Image.open(file) as reference:
            if resolved.tobytes() != reference.convert("RGBA").tobytes():
                raise ValueError(f"Runtime composition changed pixels in {file}")
        if sheet["sprite_layers"]["variants"]:
            image.save(file)
    print(f"Verified {len(targets)} variants from {len(bases)} bases")
    audit(path, config, wanted, bases, targets)
