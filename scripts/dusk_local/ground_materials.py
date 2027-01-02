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
    "soil": {"reach": 9},
    "water": {"reach": 3, "detail": "ripple"},
    "pool": {"reach": 0},
    "turf": {"reach": 0},
}

MATERIALS = {
    "grass": {
        "order": 0,
        "family": "vegetation",
        "rgb": (45, 81, 72),
        "detail": "grass",
        "dark": (35, 71, 64),
        "light": (65, 100, 84),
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
        "rgb": (61, 84, 69),
        "detail": "straw",
        "dark": (71, 77, 61),
        "light": (135, 121, 78),
        "terrain": ("t_grass_dead",),
    },
    "dirt": {
        "order": 2,
        "family": "soil",
        "rgb": (87, 71, 64),
        "detail": "dirt",
        "dark": (69, 59, 58),
        "light": (109, 85, 72),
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
        "rgb": (46, 80, 68),
        "terrain": ("t_moss", "t_lake_moss"),
    },
    "mud": {
        "order": 4,
        "family": "soil",
        "rgb": (73, 62, 57),
        "detail": "mud",
        "dark": (57, 52, 57),
        "light": (96, 75, 60),
        "terrain": ("t_mud", "t_clay_bog", "t_bog_iron", "t_alluvial_deposit"),
    },
    "sand": {
        "order": 5,
        "family": "soil",
        "rgb": (137, 114, 84),
        "detail": "sand",
        "dark": (113, 94, 73),
        "light": (159, 137, 95),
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
        "rgb": (117, 73, 63),
        "detail": "clay",
        "dark": (98, 62, 57),
        "light": (149, 93, 70),
        "terrain": ("t_clay", "t_claymound"),
    },
    "stone": {
        "order": 7,
        "family": "soil",
        "rgb": (50, 72, 84),
        "terrain": ("t_rock_floor", "t_rock_floor_no_roof", "t_slope_down_underground"),
    },
    "pale": {
        "order": 8,
        "family": "vegetation",
        "rgb": (38, 72, 74),
        "reach": 9,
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
        "rgb": (44, 98, 110),
        "dark": (33, 76, 89),
        "light": (93, 145, 149),
        "terrain": ("t_water_sh", "t_water_moving_sh"),
    },
    "water_deep": {
        "order": 12,
        "family": "water",
        "rgb": (25, 57, 85),
        "dark": (17, 44, 65),
        "light": (54, 98, 120),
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
        "rgb": (50, 115, 129),
        "dark": (33, 86, 102),
        "light": (107, 175, 178),
        "terrain": ("t_swater_sh",),
    },
    "ocean": {
        "order": 14,
        "family": "water",
        "rgb": (27, 69, 99),
        "dark": (20, 54, 83),
        "light": (63, 111, 137),
        "terrain": ("t_swater_dp",),
    },
    "murky": {
        "order": 15,
        "family": "water",
        "rgb": (55, 85, 82),
        "dark": (42, 69, 69),
        "light": (83, 116, 111),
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
DETAIL_STYLES = ("grass", "straw", "dirt", "mud", "sand", "clay", "ripple", "none")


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
        rgb = material["rgb"]
        surfaces = FAMILY_SURFACES.get(family, {}) | material
        reach = surfaces.get("reach", 0)
        if type(reach) is not int or not 0 <= reach <= 11:
            raise ValueError(f"{name} reach must be a whole number between 0 and 11")
        detail = surfaces.get("detail", "none")
        if detail not in DETAIL_STYLES:
            raise ValueError(f"{name} uses unknown ground detail style {detail}")
        dark = surfaces.get("dark", rgb)
        light = surfaces.get("light", rgb)
        for field, color in (("rgb", rgb), ("dark", dark), ("light", light)):
            check_color(name, field, color)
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
