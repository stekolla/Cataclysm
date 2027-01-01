"""Install the approved local fixture drawings from exercises 19–23."""

from cata_json import read_json, write_json
from connections import SUBTILES, S, E, W, N
import electrical_review
import mechanisms_review
import plumbing_review
import salvage_review
import workshop_review

EXERCISES = {
    19: salvage_review,
    20: workshop_review,
    21: plumbing_review,
    22: electrical_review,
    23: mechanisms_review,
}


def tub_tile(mask):
    """Sample the outside of one basin, with fittings anchored at its first tile."""
    width = 3 if mask & (E | W) else 1
    height = 3 if mask & (N | S) else 1
    x = 0 if not mask & W else 32 if mask & E else 64
    y = 0 if not mask & N else 32 if mask & S else 64
    return plumbing_review.tub(width, height).crop((x, y, x + 32, y + 32))


def connect_tub(path, entry):
    names = {0: entry["fg"]}
    (ends,) = entry["additional_tiles"]
    names.update(zip(SUBTILES["end_piece"], ends["fg"], strict=True))
    children = []
    for shape, masks in SUBTILES.items():
        frames = []
        for mask in masks:
            name = names.get(mask, f"site_f_bathtub_join_{mask:02}")
            tub_tile(mask).save(path.with_name(name + ".png"))
            frames.append(name)
        children.append({"id": shape, "fg": frames})
    entry.update(multitile=True, rotates=True, additional_tiles=children)


def drawings():
    result = {}
    for module in EXERCISES.values():
        for key, image in module.proposals().items():
            if key in result and image != result[key]:
                raise ValueError(f"Conflicting artwork for {key}")
            result[key] = image
    result["t_card_robofac"] = result["t_card_science"]
    result["t_gates_mech_control_lab"] = result["t_gates_mech_control"]
    for material in ("brick", "concrete"):
        result[f"t_gates_control_{material}"] = result["t_gates_control_metal"]
    return result


def apply(source):
    art = drawings()
    for path in sorted(source.glob("pngs_*/entries.json")):
        entries = read_json(path)
        changed = False
        for entry in entries:
            ids = entry["id"]
            for key in [ids] if isinstance(ids, str) else ids:
                if key not in art:
                    continue
                image = art.pop(key)
                if key == "f_bathtub":
                    connect_tub(path, entry)
                    changed = True
                else:
                    image.save(path.with_name(entry["fg"] + ".png"))
        if changed:
            write_json(path, entries)
    if art:
        raise ValueError(f"Missing fixture entries {sorted(art)}")
