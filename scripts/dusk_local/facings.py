"""Register authored directions without replacing connected shapes or losing variants."""

from cata_json import read_json, write_json
import appliance_views
import station_views
import storage_views
import surface_views


def apply(source):
    views = {}
    for family in (appliance_views, station_views, storage_views, surface_views):
        for key, frames in family.drawings().items():
            if key in views:
                raise ValueError(f"Duplicate directional art for {key}")
            views[key] = frames
    folder = source / "pngs_facings_32x32"
    folder.mkdir()
    write_json(folder / "entries.json", [])
    info = source / "tile_info.json"
    write_json(info, read_json(info) + [{"facings.png": {"sprites_across": 16}}])
    saved = {}

    def save(key, view, image):
        if image.size != (32, 32) or not image.getbbox():
            raise ValueError(f"Invalid {view} view for {key}")
        data = image.tobytes()
        if data not in saved:
            stem = f"facing_{key}_{view}"
            image.save(folder / (stem + ".png"))
            saved[data] = stem
        return saved[data]

    for path in sorted(source.glob("pngs_*/entries.json")):
        entries = read_json(path)
        # Standalone consoles need the terrain console's foreground above the
        # actual room floor. Keep their independent directional registrations.
        direct = {e["id"]: e for e in entries if isinstance(e["id"], str)}
        consoles = [
            {"id": key, "fg": direct[terrain]["fg"]}
            for key, terrain in station_views.CONSOLE_FRONTS.items()
            if terrain in direct
        ]
        output = []
        for entry in entries + consoles:
            keys = entry["id"]
            keys = [keys] if isinstance(keys, str) else keys
            if not any(k in views for k in keys):
                output.append(entry)
                continue
            if entry.get("multitile"):
                raise ValueError(f"Cannot replace connected shape {keys}")
            for key in keys:
                if key not in views:
                    raise ValueError(f"Missing view decision for alias {key}")
                front, *rest = views.pop(key)
                sides = [
                    save(key, face, img)
                    for face, img in zip(("west", "north", "east"), rest, strict=True)
                ]
                fg = entry["fg"]
                if isinstance(fg, list):
                    if front is not None:
                        raise ValueError(f"Unexpected weighted front for {key}")
                    fg = [
                        {**choice, "sprite": [choice["sprite"], *sides]}
                        for choice in fg
                    ]
                else:
                    fg = [
                        save(key, "south", front) if front is not None else fg,
                        *sides,
                    ]
                output.append({**entry, "id": key, "fg": fg, "rotates": True})
        if output != entries:
            write_json(path, output)
    if views:
        raise ValueError(f"Missing furniture registrations {sorted(views)}")
