"""Dusk terrain material definitions for the shared border masks."""


# Edge rules are keyed by the neighboring material. Unlisted neighbors use a cut.
FAMILIES = {
    "vegetation": {"grass": "soft", "dead": "soft", "moss": "soft", "dirt": "fleck"},
    "soil": {},
    "water": {},
    "pool": {},
    "turf": {},
}

FAMILY_SURFACES = {
    "vegetation": {"reach": 11},
    "soil": {"reach": 11},
    "water": {"reach": 11, "detail": "ripple"},
    "pool": {"reach": 0},
    "turf": {"reach": 0},
}

MATERIALS = {
    "grass": {
        "order": 0,
        "family": "vegetation",
        "detail": "grass",
        "tones": "24463f 284b43 2d5148 345b4c 436953 547857",
        "terrain": (
            "t_grass",
            "t_grass_long",
            "t_grass_tall",
            "t_underbrush",
            "t_fern",
            "t_trunk",
            "t_stump",
            "t_marloss",
            "t_marloss_tree",
            "t_triffid_leaves",
            "t_tree",
        ),
        "prefixes": ("t_tree_", "t_shrub"),
    },
    "dead": {
        "order": 1,
        "family": "vegetation",
        "detail": "straw",
        "tones": "424e3c 435442 3d5445 596348 82764d 9d8856",
        "terrain": ("t_grass_dead",),
    },
    "dirt": {
        "order": 2,
        "family": "soil",
        "detail": "dirt",
        "tones": "443937 4e403b 574740 644f43 795d4b 936f52",
        "terrain": (
            "t_dirt",
            "t_dirtmound",
            "t_grave",
            "t_grave_new",
            "t_woodchips",
            "t_fungus_mound",
            "t_pit",
            "t_slope_up",
            "t_slope_down",
        ),
        "prefixes": ("t_pit_",),
    },
    "moss": {
        "order": 3,
        "family": "vegetation",
        "tones": "21413b 294a40 2e5044 365b48 527253",
        "terrain": ("t_moss", "t_lake_moss"),
    },
    "mud": {
        "order": 4,
        "family": "soil",
        "detail": "mud",
        "reach": 6,
        "tones": "302e32 403635 493e39 54453b 705745",
        "terrain": ("t_mud", "t_clay_bog", "t_bog_iron", "t_alluvial_deposit"),
    },
    "sand": {
        "order": 5,
        "family": "soil",
        "detail": "sand",
        "tones": "715e49 7f694c 897254 957d5a b0956c",
        "terrain": (
            "t_sand",
            "t_sandmound",
            "t_lake_bed",
            "t_ocean_bed",
            "t_floating_plastic_sand",
        ),
    },
    "clay": {
        "order": 6,
        "family": "soil",
        "detail": "clay",
        "tones": "523b3a 6a433d 75493f 815243 9a6047 b27654",
        "terrain": ("t_clay", "t_claymound"),
    },
    "stone": {
        "order": 7,
        "family": "soil",
        "detail": "stone",
        "tones": "213341 2c414d 324854 3a515c 51666e",
        "terrain": ("t_rock_floor", "t_rock_floor_no_roof", "t_slope_down_underground"),
    },
    "pale": {
        "order": 8,
        "family": "vegetation",
        "reach": 9,
        "tones": "173838 214144 26484a 2b5252 436060",
        "terrain": ("t_grass_white", "t_fern_harvested", "t_underbrush_harvested"),
        "edges": {"grass": "cut", "dead": "cut", "moss": "cut", "dirt": "cut"},
    },
    "turf": {
        "order": 9,
        "family": "turf",
        "rgb": (55, 94, 77),
        "terrain": ("t_grass_golf", "t_golf_hole"),
    },
    "paddy": {
        "order": 10,
        "family": "soil",
        "rgb": (92, 85, 66),
        "terrain": ("t_paddy",),
    },
    "water": {
        "order": 11,
        "family": "water",
        "tones": "1c424c 285b65 2e6570 346d76 64969c",
        "terrain": ("t_water_sh", "t_water_moving_sh"),
    },
    "water_deep": {
        "order": 12,
        "family": "water",
        "deep": True,
        "tones": "183c47 234d59 275764 2c5e6a 548691",
        "terrain": (
            "t_water_dp",
            "t_water_moving_dp",
            "t_lake_trunk",
            "t_water_cube",
            "t_floating_plastic",
        ),
    },
    "salt": {
        "order": 13,
        "family": "water",
        "tones": "1c4450 2a5f6a 306976 36707c 679ca3",
        "terrain": ("t_swater_sh",),
    },
    "ocean": {
        "order": 14,
        "family": "water",
        "deep": True,
        "tones": "193e49 254f5e 285a69 2d616e 588b96",
        "terrain": ("t_swater_dp",),
    },
    "murky": {
        "order": 15,
        "family": "water",
        "tones": "214146 305956 38605e 406963 72958e",
        "terrain": ("t_water_murky", "t_water_sh_murky"),
    },
    "pool": {
        "order": 16,
        "family": "pool",
        "rgb": (49, 115, 140),
        "terrain": ("t_water_pool_shallow", "t_water_pool_shallow_outdoors"),
    },
    "pool_deep": {
        "order": 17,
        "family": "pool",
        "rgb": (35, 80, 111),
        "terrain": ("t_water_pool", "t_water_pool_outdoors"),
    },
}

# Materials in isolated groups only join one another, preserving constructed rims.
ISOLATED_FAMILIES = {"pool"}

EDGE_STYLES = ("cut", "soft", "fleck")
# Digits index shadow, shade, base, lit surface, light and accent. A dot
# leaves the underlying surface visible. Slashes separate pixel rows.
CLUSTERS = {
    "grass": (
        "...3..../.3.4..3./..4.34../..1111..",
        ".3..4/..43./..11.",
        ".4.3../..3.4./..111.",
        "...3/..4./11..",
        "....4..../.3..43..4/..43.3.4./..13434../..01110..",
        "..3...4..../...4.43..3./.3.434..4../..313334.../...0111....",
    ),
    "straw": (
        "...44./..3.../11..3.",
        "4..../.44../..133",
        ".44..3/....4./..11..",
        "...34/..41.",
        ".....34../..4.4..34/...434.../.113.11..",
        "...4..34./....34.../..44..3../11...11..",
    ),
    "dirt": (
        "..44./.4330/..00.",
        ".3..4./00..1.",
        ".44./110.",
        "..443../.43330./..000..",
        "..4443../.433330./.033100./..000...",
        "00...../..000../....0../...1.00",
    ),
    "mud": ("....433/..000../.11..3.", "..334./.11110/..00..", "...43/110.."),
    "sand": ("...44/..3../11...", "....3../..43..3/11.....", "..33/11.."),
    "clay": ("...44./..3300/110...", "11.../..00./...01", "..433/.3310/..00."),
    "stone": ("....333/..31.../11.....", "441../..100", "..33../.1000./0....1"),
}
DETAIL_STYLES = (*CLUSTERS, "ripple", "none")


def check_color(name, field, color):
    if len(color) != 3 or any(
        type(value) is not int or not 0 <= value <= 255 for value in color
    ):
        raise ValueError(f"{name} {field} needs three RGB channels between 0 and 255")


def resolve():
    """Expand family defaults and check terrain assignments before drawing."""
    resolved = []
    exact = {}
    prefixes = {}
    occupied_orders = set()
    for name, material in MATERIALS.items():
        if not name:
            raise ValueError(f"Invalid ground material {name!r}")
        order = material["order"]
        if type(order) is not int or order < 0 or order in occupied_orders:
            raise ValueError(f"{name} uses invalid or occupied ground drawing order {order}")
        occupied_orders.add(order)
        family = material["family"]
        if family not in FAMILIES:
            raise ValueError(f"{name} uses unknown ground material family {family}")
        surfaces = FAMILY_SURFACES.get(family, {}) | material
        reach = surfaces.get("reach", 0)
        if type(reach) is not int or not 0 <= reach <= 11:
            raise ValueError(f"{name} reach must be a whole number between 0 and 11")
        detail = surfaces.get("detail", "none")
        if detail not in DETAIL_STYLES:
            raise ValueError(f"{name} uses unknown ground detail style {detail}")
        if "tones" in surfaces:
            colors = [tuple(bytes.fromhex(c)) for c in surfaces["tones"].split()]
            if len(colors) not in (5, 6):
                raise ValueError(f"{name} needs five tones and an optional accent")
            dark, shade, rgb, lit, light = colors[:5]
            accent = colors[-1]
        else:
            rgb = surfaces["rgb"]
            dark = surfaces.get("dark", rgb)
            light = surfaces.get("light", rgb)
            shade = lit = rgb
            accent = light
        for color in (dark, shade, rgb, lit, light, accent):
            check_color(name, "palette", color)
        edges = FAMILIES[family] | material.get("edges", {})
        for neighbor, style in edges.items():
            if neighbor not in MATERIALS:
                raise ValueError(f"{name} uses unknown neighboring material {neighbor}")
            if style not in EDGE_STYLES:
                raise ValueError(f"{name} uses unknown ground edge style {style}")
        terrain = material.get("terrain", ())
        starts_with = material.get("prefixes", ())
        if not terrain and not starts_with:
            raise ValueError(f"{name} has no terrain assignments")
        for assignments, selectors in ((exact, terrain), (prefixes, starts_with)):
            for selector in selectors:
                if not selector.startswith("t_") or selector == "t_":
                    raise ValueError(f"Invalid terrain selector {selector!r} in {name}")
                if selector in assignments:
                    raise ValueError(f"Duplicate terrain selector {selector} in {name}")
                assignments[selector] = name
        resolved.append(
            {
                "id": name,
                "order": order,
                "rgb": rgb,
                "reach": reach,
                "detail": detail,
                "dark": dark,
                "light": light,
                **({
                    "shade": shade,
                    "lit": lit,
                    "accent": accent,
                    "clusters": CLUSTERS.get(detail, ()),
                    "deep": material.get("deep", False),
                } if reach else {}),
                "group": family if family in ISOLATED_FAMILIES else "",
                "terrain": terrain,
                "prefixes": starts_with,
                "edges": edges,
            }
        )

    if occupied_orders != set(range(len(occupied_orders))):
        raise ValueError("Ground drawing orders must be contiguous and start at zero")

    for prefix, name in prefixes.items():
        for other, owner in prefixes.items():
            if prefix != other and prefix.startswith(other) and name != owner:
                raise ValueError(f"Ground material prefixes overlap: {prefix} and {other}")
        for terrain, owner in exact.items():
            if terrain.startswith(prefix) and name != owner:
                raise ValueError(
                    f"{terrain} and prefix {prefix} assign different ground materials"
                )
    return resolved
