"""Check assembled sites against explicitly reviewed art and layout fingerprints."""

import argparse
from collections import defaultdict
from functools import lru_cache
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile

from PIL import Image, ImageDraw
from inventory import ROOT, many, placement_index, terrain_key
from data_query import load
from cata_json import read_json

REVIEWED = Path(__file__).with_name("reviewed.tsv")
OUTPUT = ROOT / "out/dusk-review"


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"))


def digest(value):
    return hashlib.sha256(canonical(value).encode()).hexdigest()


def order(row):
    return sorted(row or [], key=canonical)


def connection(suffix):
    sides = {
        "end_south": "n",
        "end_west": "e",
        "end_north": "s",
        "end_east": "w",
        "isolated": "",
    }.get(suffix, suffix)
    for form, pattern in [
        ("unconnected", ""),
        ("corner", "se"),
        ("edge", "sn"),
        ("end_piece", "s"),
        ("t_connection", "sew"),
        ("center", "nesw"),
    ]:
        for turn in range(4):
            if set(pattern) == set(sides):
                return form, turn
            pattern = pattern.translate(str.maketrans("senw", "enws"))
    raise ValueError(f"Unknown connection {suffix}")


class Catalog:
    def __init__(self, root):
        data, _, failures = load([root / "data/json", root / "data/mods"])
        if failures:
            raise ValueError("Invalid game data")
        groups = defaultdict(list)
        self.ids = set()
        for record in data:
            if not record.data.get("id"):
                continue
            if record.type == "overmap_terrain":
                self.ids.update(many(record.data["id"]))
            elif record.type in ("city_building", "overmap_special"):
                # An optional zero-occurrence override must not hide the core site.
                if record.data.get("occurrences") != [0, 0] or record.data.get(
                    "overmaps"
                ):
                    groups[record.type].append(record.data)
        self.sites, _ = placement_index(groups, self.ids)
        pack = root / "gfx/cataclysm_dusk_overmap"
        sheet = read_json(pack / "tile_config.json")["tiles-new"][0]
        self.atlas = Image.open(pack / sheet["file"]).convert("RGBA")
        self.tiles = {k: e for e in sheet["tiles"] for k in many(e["id"])}
        self.records = {}
        for site, details in self.sites.items():
            if len(details["positions"]) > 1 or details["nested"] or details["modules"]:
                self.records[site] = self.fingerprint(site)

    def image(self, index):
        y, x = divmod(index, self.atlas.width // 32)
        return self.atlas.crop((x * 32, y * 32, x * 32 + 32, y * 32 + 32))

    @lru_cache(maxsize=None)
    def art(self, key):
        # Digest pixels, never atlas slots or unrelated aliases on a shared tile.
        def resolve(value):
            if isinstance(value, list):
                return [resolve(v) for v in value]
            if isinstance(value, dict):
                return {
                    k: resolve(v)
                    if k in ("fg", "bg", "sprite", "additional_tiles")
                    else v
                    for k, v in value.items()
                }
            return hashlib.sha256(self.image(value).tobytes()).hexdigest()

        return digest(resolve({k: v for k, v in self.tiles[key].items() if k != "id"}))

    @lru_cache(maxsize=None)
    def fingerprint(self, name):
        site = self.sites[name]
        keys = {key for key, _, _ in site["positions"]}
        for cell in site["variants"]:
            for raw, weight in cell["overmap_variants"]:
                if weight:
                    keys.add(terrain_key(raw, self.ids))
        data = dict(site)
        for field in ("positions", "nested", "variants", "flags"):
            data[field] = order(site[field])
        data["children"] = {
            n["special"]: self.fingerprint("overmap_special/" + n["special"])
            for n in data["nested"]
        }
        data["art"] = {key: self.art(key) for key in keys}
        return digest(data)

    @staticmethod
    def variants(entry):
        fg = entry["fg"]
        return fg if isinstance(fg, list) and isinstance(fg[0], dict) else [fg]

    def tile(self, raw, variant):
        key = terrain_key(raw, self.ids)
        entry = self.tiles[key]
        suffix = raw[len(key) + 1 :]
        turns = 0
        if entry.get("multitile"):
            form, turns = connection(suffix)
            entry = next(t for t in entry["additional_tiles"] if t["id"] == form)
        elif entry.get("rotates") and suffix in ("north", "west", "south", "east"):
            turns = ["north", "west", "south", "east"].index(suffix)
        frames = self.variants(entry)
        frame = frames[variant % len(frames)]
        if isinstance(frame, dict):
            frame = frame["sprite"]
        if isinstance(frame, list):
            return self.image(frame[turns % len(frame)])
        return self.image(frame).rotate(90 * turns)

    def layers(self, name, origin=(0, 0, 0)):
        site = self.sites[name]
        levels = defaultdict(list)
        variants = {
            tuple(c["point"]): c["overmap_variants"]
            for c in site["variants"]
            if c.get("point")
        }
        for _, pos, raw in site["positions"]:
            if pos:
                x, y, z = [a + b for a, b in zip(origin, pos, strict=True)]
                levels[f"z{z}"].append((x, y, raw, variants.get(tuple(pos), [])))
        for child in site["nested"] or []:
            offset = tuple(a + b for a, b in zip(origin, child["point"], strict=True))
            for layer, cells in self.layers(
                "overmap_special/" + child["special"], offset
            ).items():
                levels[layer].extend(cells)
        modules = site["modules"]
        for i, (key, (_, _, raw)) in enumerate(sorted(modules.items())):
            levels["modules"].append(
                (i % 8, i // 8, raw, site["module_variants"].get(key, []))
            )
        for phase, rules in enumerate(site["phases"] or []):
            for index, rule in enumerate(rules):
                for cell in rule.get("chunk", []):
                    x, y, z = cell["pos"]
                    key = cell["overmap"]
                    levels[f"chunk{phase}-{index}-z{z}"].append(
                        (x, y, modules[key][2], site["module_variants"].get(key, []))
                    )
        return levels

    def previews(self, name):
        if name not in self.sites:
            return {}
        sheets = {}
        for level, cells in self.layers(name).items():
            xs, ys = zip(*[(x, y) for x, y, _, _ in cells])
            width, height = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
            if width * height > 4096:
                # Sparse boundaries cannot be displayed as one giant canvas.
                cells = [
                    (i % 16, i // 16, raw, alt)
                    for i, (_, _, raw, alt) in enumerate(cells)
                ]
                width, height = 16, (len(cells) + 15) // 16
                xs = ys = [0]
                level += "-inventory"
            choices = [
                (x, y, [raw] + [v for v, w in alt if w]) for x, y, raw, alt in cells
            ]
            count = max(
                len(options)
                * max(
                    len(self.variants(self.tiles[terrain_key(v, self.ids)]))
                    for v in options
                )
                for _, _, options in choices
            )
            for i in range(count):
                image = Image.new("RGBA", (32 * width, 32 * height))
                for x, y, options in choices:
                    image.paste(
                        self.tile(options[i % len(options)], i // len(options)),
                        (32 * (x - min(xs)), 32 * (y - min(ys))),
                    )
                sheets[level + "-" + str(i)] = image
        return sheets


def compare(name, old, current, folder):
    before = old.previews(name) if old else {}
    after = current.previews(name)
    folder.mkdir(parents=True, exist_ok=True)
    for label in sorted(before.keys() | after.keys()):
        pair = [before.get(label), after.get(label)]
        w = max(96, max(im.width for im in pair if im))
        h = max(im.height for im in pair if im)
        sheet = Image.new("RGB", (2 * w + 12, h + 22), "#18242c")
        draw = ImageDraw.Draw(sheet)
        for i, im in enumerate(pair):
            x = i * (w + 12)
            draw.text(
                (x, 2), ("Before" if not i else "After") if im else "Absent", "#eee1bb"
            )
            if im:
                sheet.paste(im, (x, 22), im)
        sheet.save(folder / (label + ".png"))


def previous(ref):
    base = subprocess.check_output(
        ["git", "merge-base", ref, "HEAD"], cwd=ROOT, text=True
    ).strip()
    with tempfile.TemporaryDirectory(dir=OUTPUT) as tmp:
        with subprocess.Popen(
            [
                "git",
                "archive",
                base,
                "data/json",
                "data/mods",
                "gfx/cataclysm_dusk_overmap",
            ],
            cwd=ROOT,
            stdout=subprocess.PIPE,
        ) as proc:
            with tarfile.open(fileobj=proc.stdout, mode="r|") as archive:
                archive.extractall(tmp, filter="data")
            if proc.wait():
                raise ValueError(f"Could not read {base}")
        return Catalog(Path(tmp))


def write(records):
    REVIEWED.write_text(
        "".join(f"{key}\t{value}\n" for key, value in sorted(records.items()))
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--base", help="Compare to the merge base with this Git revision"
    )
    parser.add_argument("--accept", nargs=2, metavar=("SITE", "DIGEST"))
    args = parser.parse_args()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    current = Catalog(ROOT)
    approved = dict(line.split("\t") for line in REVIEWED.read_text().splitlines())
    if args.accept:
        name, expected = args.accept
        if name not in current.records and name not in approved:
            raise SystemExit("Unknown site")
        if current.records.get(name, "removed") != expected:
            raise SystemExit("Artwork or layout changed since review")
        if expected == "removed":
            del approved[name]
        else:
            approved[name] = expected
        write(approved)
    old = previous(args.base) if args.base else None
    changes = {
        name
        for name in approved.keys() | current.records.keys()
        if approved.get(name) != current.records.get(name)
    }
    previews = changes.copy()
    if old:
        previews.update(
            name
            for name in old.records.keys() | current.records.keys()
            if old.records.get(name) != current.records.get(name)
        )
    for name in sorted(previews):
        print(
            "REVIEW" if name in changes else "Accepted",
            name,
            current.records.get(name, "removed"),
        )
        compare(name, old, current, OUTPUT / re.sub(r"[^a-zA-Z0-9_-]", "_", name))
    print(len(current.records), "sites,", len(changes), "pending reviews")
    if changes:
        raise SystemExit(
            "Inspect assembled previews before accepting the exact listed fingerprints."
        )


if __name__ == "__main__":
    main()
