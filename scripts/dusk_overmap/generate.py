"""Generate a fresh Dusk overmap candidate, audit it, then optionally install it."""

import argparse
import csv
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from collections import Counter

from PIL import Image
from inventory import ROOT, inventory, placements, project, many
from cata_json import read_json
from notes import note_sprites

HERE = Path(__file__).resolve().parent
PACK = ROOT / "gfx/cataclysm_dusk_overmap"
PARTS = (
    "pixels",
    "base",
    "registry",
    "weather",
    "landmarks",
    "networks",
    "footprints",
    "town",
    "industry",
    "other",
    "lower_levels",
    "sites",
    "civic",
    "plants",
    "countryside",
    "transit",
    "districts",
    "compounds",
    "destinations",
    "public_spaces",
    "facilities",
    "large_sites",
    "rural",
    "submerged",
    "sample",
    "landscape",
    "elevation",
    "discoveries",
    "roadside",
    "encounters",
    "infestations",
    "export",
)


def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)


def dump(path, value):
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n")


def generate(work, data):
    source = work / "source"
    source.mkdir()
    shutil.copyfile(PACK / "tileset.txt", source / "tileset.txt")
    # The drawing files share a pixel canvas. Assemble in a fixed order.
    program = source / "draw.mjs"
    with program.open("w") as stream:
        for part in PARTS:
            if part not in ("pixels", "base", "registry"):
                print(f"batch = '{part}';", file=stream)
            print((HERE / (part + ".js")).read_text(), ";", sep="\n", file=stream)
    run("node", program)
    folder = source / "pngs_atlas_32x32"
    entries = json.loads((folder / "entries.json").read_text())
    # An explicit replacement may have orphaned an earlier preview drawing.
    used = set(references(entries))
    for image in folder.glob("*.png"):
        if image.stem not in used:
            image.unlink()
    owners = json.loads((work / "owners.json").read_text())
    notes = source / "pngs_notes_32x32"
    notes.mkdir()
    markers, missing = note_sprites(work, notes, set(data) | set(owners))
    dump(work / "note_exceptions.json", missing)
    dump(notes / "entries.json", markers)
    dump(
        source / "tile_info.json",
        [
            {"width": 32, "height": 32},
            {"atlas.png": {"sprites_across": 96}},
            {"notes.png": {"sprites_across": 64}},
        ],
    )
    packed = work / "packed"
    packed.mkdir()
    run(
        "build-scripts/fmt.sh",
        "json",
        source / "tile_info.json",
        folder / "entries.json",
        notes / "entries.json",
    )
    run(sys.executable, "-B", "scripts/tileset.py", "--pack", source, packed)
    for path in [source / "tileset.txt", ROOT / "gfx/cataclysm_dusk/fallback.png"]:
        shutil.copyfile(path, packed / path.name)
    run("build-scripts/fmt.sh", "json", packed / "tile_config.json")
    run(sys.executable, "-B", "scripts/data_query.py", "validate", "--path", packed)
    return packed


def references(obj):
    if isinstance(obj, str):
        yield obj
    elif isinstance(obj, dict):
        for k in ("fg", "bg", "sprite", "additional_tiles"):
            if k in obj:
                yield from references(obj[k])
    elif isinstance(obj, list):
        for x in obj:
            yield from references(x)


def audit(work, packed, data, uses):
    config = read_json(packed / "tile_config.json")
    owners = json.loads((work / "owners.json").read_text())
    entries = {}
    offset = 0
    for sheet in config["tiles-new"]:
        path = Path(sheet["file"])
        image = Image.open(packed / path).convert("RGBA")
        if sheet.get("ascii"):
            assert (
                max(e["offset"] for e in sheet["ascii"]) + 256
                <= image.width * image.height // 1024
            )
            continue
        src = work / "source" / f"pngs_{path.stem}_32x32"
        columns = image.width // 32
        checked = {}
        for named, tile in zip(
            read_json(src / "entries.json"), sheet["tiles"], strict=True
        ):
            assert many(named["id"]) == many(tile["id"])
            for key in many(tile["id"]):
                if key in entries:
                    raise ValueError(f"Duplicate tile: {key}")
                entries[key] = tile
            for name, index in zip(references(named), indices(tile), strict=True):
                if name in checked:
                    assert checked[name] == index
                    continue
                y, x = divmod(index - offset, columns)
                assert 0 <= y < image.height // 32, (name, index)
                box = (32 * x, 32 * y, 32 * x + 32, 32 * y + 32)
                frame = image.crop(box)
                assert (
                    frame.getbbox()
                    and frame.tobytes()
                    == Image.open(src / (name + ".png")).convert("RGBA").tobytes()
                ), name
                if any(k in data for k in many(tile["id"])):
                    assert frame.getchannel("A").getextrema() == (255, 255), name
                checked[name] = index
        print(path, image.size, len(checked), "verified frames")
        offset += columns * (image.height // 32)

    def match(key, depth=10):
        if not key or depth <= 0:
            return None
        if key in entries:
            return key
        for candidate in data.get(key, {}).get("looks_like", []):
            depth -= 1
            found = match(candidate, depth)
            if found:
                return found
        return None

    counts = Counter()
    reuse = {}
    with (work / "coverage.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(
            [
                "ID",
                "Label",
                "Shape",
                "Lookup",
                "Key",
                "Source",
                "Sites",
                "Levels",
                "Frames",
            ]
        )
        for key, row in sorted(data.items()):
            found = match(key)
            status = (
                "internal"
                if not key
                else "direct"
                if key == found
                else "inherited"
                if found
                else "unresolved"
            )
            counts[status] += 1
            if found:
                frames = tuple(indices(entries[found]))
                reuse.setdefault(frames, {}).setdefault(row["name"], []).append(key)
            shape = (
                "linear"
                if "LINEAR" in row["flags"]
                else "fixed"
                if "NO_ROTATE" in row["flags"]
                else "rotating"
            )
            writer.writerow(
                [
                    key,
                    row["name"],
                    shape,
                    status,
                    found,
                    owners.get(found),
                    " | ".join(sorted({s for s, p, r in uses[key]})),
                    sorted({p[2] for s, p, r in uses[key] if p}),
                    list(indices(entries.get(found, {}))),
                ]
            )
    dump(
        work / "reuse.json",
        [
            {"frames": frames, "labels": labels}
            for frames, labels in sorted(reuse.items(), key=lambda pair: -len(pair[1]))
            if sum(map(len, labels.values())) > 1
        ],
    )
    print("Terrain lookups", dict(counts))
    return counts


def indices(obj):
    if isinstance(obj, int):
        yield obj
    elif isinstance(obj, dict):
        for k in ("fg", "bg", "sprite", "additional_tiles"):
            if k in obj:
                yield from indices(obj[k])
    elif isinstance(obj, list):
        for x in obj:
            yield from indices(x)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--install",
        action="store_true",
        help="Update the bundled pack after verification",
    )
    args = parser.parse_args()
    (ROOT / "out").mkdir(exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="dusk-overmap-", dir=ROOT / "out"))
    print(work, flush=True)
    project(work)
    data = inventory(work)
    uses = placements(work, data)
    packed = generate(work, data)
    counts = audit(work, packed, data, uses)
    if args.install:
        if counts["unresolved"]:
            raise SystemExit("Review unresolved terrain before installing")
        for path in packed.iterdir():
            shutil.copyfile(path, PACK / path.name)


if __name__ == "__main__":
    main()
