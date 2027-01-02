"""Build offline local Dusk review sheets. Never writes to the installed atlas."""

import argparse
import base64
import csv
import hashlib
import io
import json
import string
import sys
from collections import defaultdict
from pathlib import Path

from materials import foreground
from PIL import Image

FLOORS = ["t_pavement", "t_dirt", "t_floor", "t_grass", "t_concrete", "t_water_sh"]

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent))
from cata_json import read_json
from sprite_layers import restore
from fixtures import EXERCISES


class Atlas:
    """Resolve packed sprite references, including references across sheets."""

    def __init__(self, path):
        self.path = path
        self.entries = {}
        self.frames = {}
        self.loaded = {}
        offset = 0
        shared = {}
        for sheet in read_json(path / "tile_config.json")["tiles-new"]:
            name = sheet["file"]
            w, h = sheet.get("sprite_width", 32), sheet.get("sprite_height", 32)
            with Image.open(path / name) as image:
                cols, rows = image.width // w, image.height // h
                if "sprite_layers" in sheet:
                    self.loaded[name] = image.convert("RGBA")
                    restore(self.loaded[name], (w, h), offset, sheet["sprite_layers"], shared)
            for i in range(cols * rows):
                x, y = i % cols * w, i // cols * h
                self.frames[offset + i] = name, (x, y, x + w, y + h)
            offset += cols * rows
            for entry in sheet["tiles"]:
                keys = entry["id"]
                for key in keys if isinstance(keys, list) else [keys]:
                    if key in self.entries:
                        raise ValueError(f"Duplicate registration for {key}")
                    self.entries[key] = entry

    def sprite(self, key, variant=0, *, foreground_only=False):
        entry = self.entries[key]
        result, _ = foreground()
        for field in ("fg",) if foreground_only else ("bg", "fg"):
            if field not in entry:
                continue
            ref = entry[field]
            if isinstance(ref, list):
                if not ref:
                    continue
                ref = ref[variant % len(ref)]
            if isinstance(ref, dict):
                ref = ref["sprite"]
            if isinstance(ref, list):
                ref = ref[variant % len(ref)]
            name, box = self.frames[ref]
            if name not in self.loaded:
                with Image.open(self.path / name) as image:
                    self.loaded[name] = image.convert("RGBA")
            layer = self.loaded[name].crop(box)
            if layer.size != result.size:
                raise ValueError(f"{key} requires a {layer.size} preview")
            result.alpha_composite(layer)
        return result


def inventory(atlas, report, destination):
    """Keep distinct registrations together even when they share a render recipe."""
    groups = defaultdict(list)
    with report.open() as stream:
        for row in csv.DictReader(stream):
            kind = row["category"]
            if kind in {"weather_type", "marker", "note", "overmap_terrain"}:
                continue
            if row["status"] not in {"direct", "reuse"}:
                continue
            key = row["resolution"]
            entry = atlas.entries[key]
            rendering = {k: v for k, v in entry.items() if k not in {"id", "//"}}
            signature = json.dumps(rendering, sort_keys=True)
            groups[kind, signature].append((row["key"], key))
    with destination.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["category", "count", "example", "members", "reuse targets"])
        for (kind, _), members in sorted(
            groups.items(), key=lambda g: (g[0][0], -len(g[1]))
        ):
            writer.writerow(
                [
                    kind,
                    len(members),
                    members[0][1],
                    " | ".join(k for k, _ in members),
                    " | ".join(f"{k} -> {t}" for k, t in members if k != t),
                ]
            )
    print(f"{len(groups)} groups in {destination}")


def encode(image):
    data = io.BytesIO()
    image.save(data, format="PNG")
    return "data:image/png;base64," + base64.b64encode(data.getvalue()).decode()


def inspect(images):
    flags = []
    seen = {}
    for key, image in images.items():
        if image.size != (32, 32):
            raise ValueError(f"{key} must be 32 × 32")
        bounds = image.getbbox()
        if not bounds:
            flags.append(f"{key} is empty")
        elif 0 in bounds[:2] or 32 in bounds[2:]:
            flags.append(f"{key} touches the tile edge")
        if image.getchannel("A").getextrema()[0] == 255:
            flags.append(f"{key} is fully opaque")
        pixels = image.tobytes()
        if pixels in seen:
            flags.append(f"{key} matches {seen[pixels]}")
        seen[pixels] = key
    return flags


def batch(args, atlas):
    if not args.ids:
        module = EXERCISES[args.exercise]
        return (
            module.FAMILIES,
            module.SAMPLES,
            module.SCENES,
            module.proposals(),
        )
    if len(set(args.ids)) != len(args.ids):
        raise ValueError("Provide each ID once")
    art = {}
    for key in args.ids:
        current = atlas.sprite(key, args.variant)
        if args.proposals:
            with Image.open(args.proposals / (key + ".png")) as source:
                current = source.convert("RGBA")
        art[key] = current
    if args.layout:
        rows = args.layout.split("/")
        valid = set(string.ascii_uppercase[: len(art)] + ".@~")
        if not rows[0] or any(
            len(row) != len(rows[0]) or set(row) - valid for row in rows
        ):
            raise ValueError(
                "Use equal-width rows with one letter per selected ID, . @ or ~"
            )
        return {"Selection": args.ids}, args.ids[:8], [(args.ground, rows)], art
    scenes = []
    for i in range(0, len(art), 6):
        cells = string.ascii_uppercase[i : i + 6].ljust(6, ".")
        scenes.append((args.ground, [cells[:3], ".@.", cells[3:]]))
    return {"Selection": args.ids}, args.ids[:8], scenes, art


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "ids", nargs="*", help="Up to 26 direct IDs. Default is Exercise 19."
    )
    parser.add_argument("--atlas", type=Path, default=ROOT / "gfx/cataclysm_dusk")
    parser.add_argument("--out", type=Path, default=ROOT / "out/dusk-local-review")
    parser.add_argument(
        "--coverage", type=Path, help="Group registrations in this coverage CSV"
    )
    parser.add_argument(
        "--proposals", type=Path, help="Replacement foregrounds named ID.png"
    )
    parser.add_argument("--variant", type=int, default=0, help="Frame or variant index")
    parser.add_argument("--baseline", type=Path, help="Previous fingerprints.json")
    parser.add_argument("--layout", help="Rows separated by / with A–Z in ID order")
    parser.add_argument("--ground", choices=FLOORS, default="t_concrete")
    parser.add_argument("--exercise", type=int, choices=EXERCISES, default=19)
    args = parser.parse_args()
    if args.exercise != 19 and args.ids:
        parser.error("Choose an exercise or supply direct IDs")
    if len(args.ids) > 26 or ((args.proposals or args.layout) and not args.ids):
        parser.error("Use 1–26 IDs with --proposals or --layout")
    atlas = Atlas(args.atlas)
    args.out.mkdir(exist_ok=True, parents=True)
    if args.coverage:
        inventory(atlas, args.coverage, args.out / "groups.csv")
    families, samples, scenes, proposed = batch(args, atlas)
    if [key for keys in families.values() for key in keys] != list(proposed):
        raise ValueError("Scene letter order must match the family inventory")
    current = {
        key: atlas.sprite(key, args.variant, foreground_only=not args.ids)
        for key in proposed
    }
    flags = inspect(proposed)
    if len(samples) != len(set(samples)) or not set(samples) <= proposed.keys():
        raise ValueError("Invalid blind sample")
    fingerprints = {
        key: hashlib.sha256(current[key].tobytes() + image.tobytes()).hexdigest()
        for key, image in proposed.items()
    }
    previous = read_json(args.baseline) if args.baseline else {}
    changed = (
        [
            k
            for k in sorted(previous.keys() | fingerprints.keys())
            if previous.get(k) != fingerprints.get(k)
        ]
        if args.baseline
        else []
    )
    assets = {k: [encode(atlas.sprite(k, i)) for i in range(4)] for k in FLOORS}
    for key in ("player_female", "hammer", "flashlight"):
        assets[key] = encode(atlas.sprite(key))
    data = {
        "families": families,
        "samples": samples,
        "scenes": scenes,
        "assets": assets,
        "flags": flags,
        "changed": changed,
        "baseline": bool(args.baseline),
        "keys": list(proposed),
        "exercise": args.exercise,
        "custom": bool(args.ids),
        "original_only": bool(args.ids and not args.proposals),
        "pairs": {k: [encode(current[k]), encode(v)] for k, v in proposed.items()},
    }
    template = (HERE / "review.html").read_text()
    payload = json.dumps(data, ensure_ascii=True).replace("<", r"\u003c")
    (args.out / "index.html").write_text(template.replace("/*BATCH*/", payload))
    (args.out / "fingerprints.json").write_text(
        json.dumps(fingerprints, indent=2) + "\n"
    )
    print(args.out / "index.html", len(proposed), "sprites", len(flags), "flags")


if __name__ == "__main__":
    main()
