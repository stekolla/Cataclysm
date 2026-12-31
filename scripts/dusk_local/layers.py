"""Combine named Dusk layers and reuse identical pixels across drawing batches."""

import hashlib
import shutil

from PIL import Image
from cata_json import read_json, write_json

SHEETS = {
    "field": {
        name: [name]
        for name in [
            "materials",
            "parts",
            "circuitry",
            "workshop",
            "stitch",
            "machines",
            "facility",
            "chassis",
            "wildlife",
        ]
    },
    "rare": {
        "implants": ["implants"],
        "robots": ["robots"],
        "strange": ["strange"],
        "traps": ["hazards", "pitfalls"],
        "powered": ["powered", "chrome"],
        "devices": ["devices", "concert", "service", "provisions"],
        "cutters": ["cutters", "charges"],
    },
    "finish": {
        "specialties": ["arms", "fittings", "pastimes"],
        "finery": ["detail"],
        "boundaries": ["boundaries", "transit"],
        "interiors": ["interiors", "organic"],
    },
}


def identity(p):
    with Image.open(p) as im:
        image = im.convert("RGBA")
        if not image.getbbox():
            raise ValueError(f"Blank image {p}")
        return (image.size, hashlib.sha256(image.tobytes()).digest())


def references(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, list):
        for part in value:
            yield from references(part)
    elif isinstance(value, dict):
        for key in ("fg", "bg", "sprite", "additional_tiles", "masks"):
            if key in value:
                yield from references(value[key])


def replace(value, aliases):
    if isinstance(value, list):
        return [replace(part, aliases) for part in value]
    if isinstance(value, dict):
        return {
            k: replace(v, aliases)
            if k in ("fg", "bg", "sprite", "additional_tiles", "masks")
            else v
            for k, v in value.items()
        }
    return aliases.get(value, value)


def append_sheets(base, previous, source):
    shutil.copytree(previous, source)
    info = read_json(source / "tile_info.json")
    sheets = SHEETS[base.name]
    keys = set()
    owned = {}
    reuse = {}

    def register(entries):
        count = 0
        for e in entries:
            for name in e["id"] if isinstance(e["id"], list) else [e["id"]]:
                if name in keys:
                    raise ValueError(f"Already assigned {name}")
                keys.add(name)
                count += 1
        return count

    for f in sorted(source.glob("pngs_*/entries.json")):
        register(read_json(f))
        for p in sorted(f.parent.glob("*.png")):
            assert p.stem not in owned
            owned[p.stem] = p
            reuse[identity(p)] = p.stem
    assert keys == set(read_json(base / "stock.json"))
    for sheet, groups in sheets.items():
        dest = source / f"pngs_{sheet}_32x32"
        dest.mkdir()
        combined = []
        for name in groups:
            src = base / name / "tiles"
            entries = read_json(src / "entries.json")
            count = register(entries)
            duplicates = {}
            copied = 0
            for stem in sorted(set(references(entries))):
                path = src / (stem + ".png")
                if not path.exists():
                    if stem not in owned:
                        raise ValueError(f"No artwork for {stem}")
                    continue
                assert stem not in owned and stem.startswith(name + "_"), stem
                ident = identity(path)
                assert ident[0] == (32, 32)
                if ident in reuse:
                    duplicates[stem] = reuse[ident]
                    continue
                shutil.copyfile(path, dest / path.name)
                reuse[ident] = stem
                owned[stem] = path
                copied += 1
            if duplicates:
                entries = replace(entries, duplicates)
                print("Shared with other art", duplicates)
            assert set(references(entries)) <= owned.keys()
            combined.extend(entries)
            print(name, count, "new keys", copied, "images")
        write_json(dest / "entries.json", combined)
        info.append(
            {
                sheet + ".png": {
                    "sprites_across": 32
                    if base.name == "finish" or sheet in ("chassis", "wildlife")
                    else 16
                }
            }
        )
    write_json(source / "tile_info.json", info)
    print(len(keys), "keys", len(owned), "art and masks")
