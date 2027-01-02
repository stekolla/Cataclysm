"""Place existing item sprites within the usable parts of authored furniture views."""

# Views follow facings.py (south, west, north, east). Each anchor gives the
# center, size of the full transparent sprite, capacity and front clipping edge
# in 32px artwork coordinates. Empty views use the ordinary item overlay.
SHELF = (16, 15, 18, 2, 23)
SIDE = (16, 15, 15, 1, 23)
DESK = (16, 12, 22, 2, 21)
PROFILES = (
    (("f_table", "f_hub_receiving"), 6000, ((16, 13, 24, 3, 24),) * 4),
    (
        ("f_counter", "f_desk"),
        4500,
        (DESK, (13, 12, 20, 2, 22), (16, 13, 22, 2, 22), (19, 12, 20, 2, 22)),
    ),
    (
        (
            "f_workbench",
            "f_survivors_workbench",
            "f_lab_bench",
            "f_hub_optics",
            "f_hub_talon",
            "f_hub_surgery",
        ),
        6000,
        (DESK, (13, 13, 18, 1, 21), (16, 12, 20, 2, 19), (19, 13, 18, 1, 21)),
    ),
    (
        ("f_chair", "f_chair_folding", "f_armchair", "f_seat_airplane", "f_camp_chair"),
        1500,
        ((16, 16, 18, 1, 23), (13, 15, 16, 1, 22), (), (19, 15, 16, 1, 22)),
    ),
    (
        ("f_tourist_table", "f_coffee_table", "f_alien_table"),
        3500,
        ((16, 14, 22, 2, 23),) * 4,
    ),
    (
        ("f_bed", "f_makeshift_bed", "f_straw_bed", "f_sofa"),
        4500,
        ((16, 16, 22, 2, 25),) * 4,
    ),
    (
        ("f_autodoc_couch", "f_scan_bed", "f_metal_bench", "f_bench"),
        1500,
        ((16, 16, 16, 1, 22),) * 4,
    ),
    (("f_stool", "f_logstool"), 1000, ((16, 14, 14, 1, 21),) * 4),
    (("f_bookcase",), 2000, (SHELF, (), (), ())),
    (
        ("f_rack", "f_rack_wood", "f_warehouse_shelf", "f_utility_shelf"),
        3000,
        (SHELF, SIDE, SHELF, SIDE),
    ),
    (
        (
            "f_glass_cabinet",
            "f_displaycase",
            "f_displaycase_o",
            "f_displaycase_b",
            "f_glass_fridge",
            "f_glass_fridge_off",
            "f_glass_fridge_on",
            "f_glass_freezer",
            "f_glass_freezer_off",
            "f_glass_freezer_on",
        ),
        2500,
        ((15, 15, 18, 2, 22), (), (), ()),
    ),
    (("f_safe_o", "f_gunsafe_o"), 1500, ((13, 17, 15, 1, 23), (), (), ())),
)


def resolve():
    assigned = set()
    result = []
    for ids, limit, views in PROFILES:
        if len(views) != 4 or limit <= 0:
            raise ValueError(f"Invalid furniture profile for {ids}")
        for key in ids:
            if key in assigned:
                raise ValueError(f"Duplicate furniture surface for {key}")
            assigned.add(key)
        for view in views:
            if not view:
                continue
            x, y, size, capacity, lip = view
            if not (
                1 <= capacity <= 3
                and 0 < size <= 32
                and size <= 2 * min(x, 32 - x, y, 32 - y)
                and y < lip <= 32
            ):
                raise ValueError(f"Invalid furniture anchor {view} for {ids}")
        result.append({"furniture": ids, "max_ml": limit, "views": views})
    return result
