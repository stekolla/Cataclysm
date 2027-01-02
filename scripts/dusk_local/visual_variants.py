"""Select existing vegetation, vehicle, and equipment frames that share artwork."""

from collections import defaultdict


def tile_ids(tile):
    ids = tile["id"]
    return [ids] if isinstance(ids, str) else ids


def sprite_frames(value):
    """Keep the packed foreground order, including weighted variants."""
    if isinstance(value, int):
        return (value,)
    if isinstance(value, dict):
        return sprite_frames(value.get("sprite"))
    if isinstance(value, list):
        return tuple(frame for entry in value for frame in sprite_frames(entry))
    return ()


def matching_frames(base, variants):
    """Align corresponding views without matching a side to the front."""
    frames = [base] + [variant for variant in variants if len(variant) == len(base)]
    for aligned in zip(*frames):
        unique = list(dict.fromkeys(aligned))
        if len(unique) > 1:
            yield unique


def vegetation_groups(foregrounds):
    trees = defaultdict(list)
    for name in foregrounds:
        if not name.startswith("t_tree_") or not foregrounds[name]:
            continue
        parent = name.partition("_season_")[0]
        parent = parent.removesuffix("_harvested").removesuffix("_tapped")
        if parent != name and parent in foregrounds:
            trees[parent].append(name)

    for base, states in trees.items():
        harvested = base + "_harvested"
        if harvested in states:
            states.remove(harvested)
            states.insert(0, base)
            base = harvested
        yield from matching_frames(foregrounds[base], (foregrounds[s] for s in states))

    # These registrations share a harvested sprite across closely related plants.
    # The fruiting forms load first. A cutout can remove fruit at harvest.
    shrub_groups = (
        ("blueberry", "blackberry", "raspberry", "huckleberry"),
        ("strawberry",),
        ("grape", "peanut"),
        ("lilac", "hydrangea", "rose"),
    )
    for species in shrub_groups:
        base = f"t_shrub_{species[0]}"
        states = [base + "_harvested", *(f"t_shrub_{kind}" for kind in species[1:])]
        if "huckleberry" in species:
            states.append("t_shrub_huckleberry_season_summer")
        yield from matching_frames(
            foregrounds.get(base, ()), (foregrounds.get(s, ()) for s in states)
        )

    for base, states in (
        ("f_cattails_harvested", ("f_cattails",)),
        ("f_plant_harvest", ("f_plant_mature", "f_plant_seedling")),
    ):
        yield from matching_frames(
            foregrounds.get(base, ()), (foregrounds.get(s, ()) for s in states)
        )


def vehicle_groups(tiles):
    for tile in tiles:
        if not all(name.startswith("vp_") for name in tile_ids(tile)):
            continue
        components = {
            sub["id"]: sub.get("fg")
            for sub in tile.get("additional_tiles", ())
            if isinstance(sub["id"], str)
        }
        states = [sprite_frames(components.get(state)) for state in ("open", "broken")]
        yield from matching_frames(sprite_frames(tile.get("fg")), states)


EQUIPMENT_SHEETS = {
    "apparel.png",
    "arsenal.png",
    "cutters.png",
    "devices.png",
    "finery.png",
    "gear.png",
    "items.png",
    "loot.png",
    "pantry.png",
    "powered.png",
    "specialties.png",
    "tools.png",
    "wardrobe.png",
}

EQUIPMENT_STATES = (
    "_screen_lit",
    "_off",
    "_on",
    "_lit",
    "_active",
    "_inactive",
    "_raised",
    "_empty",
    "_loaded",
    "_music",
    "_flashlight",
)

EQUIPMENT_FINISHES = (
    # Exposed labels and markings change without changing the package.
    ("can_beans", "pork_beans", "chili", "ravioli", "can_tomato", "can_corn",
     "con_milk", "milk_evap", "can_coconut", "can_chowder", "can_chicken",
     "can_pineapple", "can_peach", "dogfood", "catfood"),
    ("can_tuna", "can_salmon", "can_sardine", "can_herring", "can_clams"),
    ("1st_aid", "1st_aid_ifak"),
    ("quikclot", "bfipowder"),
    ("gold_medal", "silver_medal", "bronze_medal"),
    # Shared cut and hardware in the wardrobe artwork.
    (
        "coat_lab",
        "trenchcoat",
        "coat_rain",
        "cassock",
        "thawb",
        "coat_winter",
        "winter_jacket_army",
    ),
    ("jacket_light", "jacket_leather", "jacket_jean"),
    ("hoodie", "wool_hoodie"),
    ("pants_cargo", "pants_army", "winter_pants_army"),
    ("shorts", "shorts_denim"),
    (
        "judo_belt_white",
        "judo_belt_black",
        "judo_belt_blue",
        "judo_belt_green",
        "judo_belt_brown",
    ),
)


def equipment_groups(equipment_ids, foregrounds):
    states = defaultdict(list)
    for name in equipment_ids:
        for suffix in EQUIPMENT_STATES:
            if name.endswith(suffix):
                states[name.removesuffix(suffix)].append(name)
                break

    # Worn and wielded entries retain their own anchors and art.
    for base, variants in states.items():
        candidates = dict.fromkeys([base + "_off", base] + variants)
        frames = [foregrounds[name] for name in candidates if foregrounds.get(name)]
        if frames:
            yield from matching_frames(frames[0], frames[1:])

    # Match settings by construction, leaving worn anchors alone. The
    # palette pass retains the metal, and the detail pass inlays the gem.
    for shape in ("ring", "ear", "hairpin", "bracelet", "locket", "necklace", "tiara", "cufflinks"):
        settings = []
        for metal in ("gold", "silver", "platinum", "copper"):
            plain = f"{metal}_{shape}"
            if plain in foregrounds:
                settings.append(foregrounds[plain])
            variant = {"ear": "earring", "necklace": "pendant_necklace"}.get(shape, shape)
            suffix = f"_{metal}_{variant}"
            settings.extend(
                foregrounds[key] for key in equipment_ids
                if key.endswith(suffix) and not key.startswith("overlay_")
            )
        if settings:
            yield from matching_frames(settings[0], settings[1:])

    for finished in EQUIPMENT_FINISHES:
        for prefix in ("", "overlay_worn_"):
            base, *variants = (foregrounds.get(prefix + name, ()) for name in finished)
            yield from matching_frames(base, variants)


def families(config):
    """Yield category and packed sprite indices with the preferred base first.

    This selects candidates only. The compositor's pack step checks the frame
    dimensions, reuse cost, and exact reconstruction from the exported parts.
    """
    foregrounds = {}
    equipment_ids = {}
    vehicle_tiles = []
    for sheet in config["tiles-new"]:
        for tile in sheet["tiles"]:
            ids = tile_ids(tile)
            frames = sprite_frames(tile.get("fg"))
            for name in ids:
                foregrounds[name] = frames
            if sheet["file"] in EQUIPMENT_SHEETS:
                equipment_ids.update(dict.fromkeys(ids))
            elif sheet["file"] in {"vehicles.png", "motors.png", "chassis.png"}:
                vehicle_tiles.append(tile)

    for category, groups in (
        ("vegetation", vegetation_groups(foregrounds)),
        ("vehicles", vehicle_groups(vehicle_tiles)),
        ("equipment", equipment_groups(equipment_ids, foregrounds)),
    ):
        seen = set()
        for indices in groups:
            key = frozenset(indices)
            if key not in seen:
                seen.add(key)
                yield category, indices
