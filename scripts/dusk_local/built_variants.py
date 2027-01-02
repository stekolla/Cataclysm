"""Choose structurally interchangeable Dusk frames for runtime composition."""

from finishes import FORTIFICATIONS, GLASS_TRIM, WALLS

# Each group starts with its reference artwork. Connections and views are
# matched separately so each keeps its authored perspective and footprint.
STRUCTURES = (
    (*WALLS, "t_scrap_wall", *(f"t_fortification_{key}" for key in FORTIFICATIONS if key.startswith("domestic"))),
    *((base, f"t_fortification_{key}") for key, base in FORTIFICATIONS.items() if not key.startswith("domestic")),
    ("t_door_metal_o", "t_door_bar_o"),
    ("t_fencegate_c", "t_gate_metal_c"),
    ("t_fencegate_o", "t_gate_metal_o"),
    ("t_door_c", "t_rdoor_c"),
    ("t_door_b", "t_rdoor_b"),
    ("t_door_o", "t_rdoor_o"),
    ("t_window_no_curtains", "t_plastic_window", "t_reinforced_plastic_window"),
    ("t_door_glass_o", "t_door_glass_frosted_o"),
    ("t_wall_wood", "t_wall_log", "t_wall_rammed_earth"),
    ("t_wall_log_chipped", "t_wall_log_broken"),
    ("t_fence_wire", "t_fence_barbed", "t_fence_rope"),
    ("t_fence", "t_privacy_fence"),
    ("t_railing", "t_glass_railing", "t_concrete_railing"),
    ("t_fencegate_c", "t_privacy_fencegate_c", "t_chaingate_c"),
    ("t_fencegate_o", "t_privacy_fencegate_o", "t_chaingate_o"),
    ("t_fencegate_c", "t_fencegate_o"),
    ("t_privacy_fencegate_c", "t_privacy_fencegate_o"),
    ("t_chaingate_c", "t_chaingate_o"),
    ("t_door_c", *(f"t_door_{color}_c" for color in GLASS_TRIM), "t_door_c_peep"),
    ("t_door_o", *(f"t_door_{color}_o" for color in GLASS_TRIM)),
    ("t_door_b", *(f"t_door_{color}_b" for color in GLASS_TRIM)),
    ("t_door_frame", *(f"t_door_{color}_frame" for color in GLASS_TRIM)),
    (
        "t_door_glass_c",
        *(f"t_door_glass_{color}_c" for color in GLASS_TRIM),
        "t_door_glass_frosted_c",
        "t_door_window_c",
        "t_reinforced_door_glass_c",
    ),
    (
        "t_door_glass_o",
        *(f"t_door_glass_{color}_o" for color in GLASS_TRIM),
        "t_door_window_o",
        "t_reinforced_door_glass_o",
    ),
    (
        "t_door_boarded",
        "t_door_boarded_peep",
        "t_door_boarded_damaged",
        "t_door_boarded_damaged_peep",
    ),
    (
        "t_door_metal_c",
        "t_door_metal_bulkhead_c",
        "t_door_metal_welded",
        "t_door_metal_welded_bulkhead",
        "t_door_metal_welded_peephole",
        "t_door_metal_welded_bars",
        "t_door_bar_c",
    ),
    ("t_door_makeshift_c", "t_door_makeshift_o"),
    ("t_door_curtain_c", "t_door_curtain_o"),
    (
        "t_window",
        "t_window_alarm",
        "t_window_domestic",
        "t_window_taped",
        "t_window_empty",
        "t_window_empty_taped",
        "t_window_frame",
        "t_window_boarded",
        "t_window_reinforced",
        "t_window_enhanced",
    ),
    ("t_window_no_curtains_open", "t_window_open"),
    (
        "t_window_bars",
        "t_window_bars_alarm",
        "t_window_bars_domestic",
        "t_window_bars_curtains",
    ),
    ("t_window_stained_green", "t_window_stained_red", "t_window_stained_blue"),
)

FURNITURE = (
    (
        "f_glass_fridge",
        "f_glass_fridge_off",
        "f_glass_fridge_on",
        "f_glass_freezer",
        "f_glass_freezer_off",
        "f_glass_freezer_on",
    ),
    ("f_fridge", "f_fridge_off", "f_fridge_on"),
    (
        "f_freezer",
        "f_freezer_off",
        "f_freezer_on",
        "f_freezer_industrial",
        "f_freezer_industrial_off",
        "f_freezer_industrial_on",
        "f_sample_freezer",
    ),
    (
        "f_minifridge",
        "f_minifridge_off",
        "f_minifridge_on",
        "f_minifreezer",
        "f_minifreezer_off",
        "f_minifreezer_on",
    ),
    ("f_water_purifier_off", "f_water_purifier_on"),
    (
        "f_grid_air_conditioner_off",
        "f_grid_air_conditioner_on",
        "f_space_heater_off",
        "f_space_heater_on",
        "f_space_heater_large_off",
        "f_space_heater_large_on",
    ),
    ("f_washer", "f_dryer", "f_dishwasher"),
    ("f_vending_c", "f_vending_o", "f_vending_reinforced", "f_gridsoda_machine"),
    ("f_safe_c", "f_safe_o", "f_gunsafe_c", "f_gunsafe_o", "f_gun_safe_el", "f_safe_l"),
    ("f_floor_lamp", "f_floor_lamp_off", "f_floor_lamp_on"),
    ("f_grid_floodlight", "f_grid_floodlight_off", "f_grid_floodlight_on"),
    ("f_olight_off", "f_olight_on"),
    ("f_light_switch", "f_light_switch_on"),
    ("f_electric_well_pump_off", "f_electric_well_pump_on"),
    ("f_counter_gate_c", "f_counter_gate_o"),
    ("f_filing_cabinet", "f_file_cabinet"),
    ("f_rack", "f_rack_wood", "f_warehouse_shelf", "f_utility_shelf"),
    (
        "f_rack_mushroom",
        "f_rack_mushroom_seed",
        "f_rack_mushroom_seedling",
        "f_rack_mushroom_mature",
        "f_rack_mushroom_harvest",
    ),
    ("f_workbench", "f_survivors_workbench", "f_lab_bench", "f_robobench"),
    ("f_table", "f_tourist_table", "f_coffee_table"),
    ("f_crate_c", "f_crate_o"),
    ("f_kiln_empty", "f_kiln_full", "f_kiln_metal_empty", "f_kiln_metal_full"),
    ("f_arcfurnace_empty", "f_arcfurnace_full"),
    ("f_ore_smelter_empty", "f_ore_smelter_full"),
    (
        "f_smoking_rack",
        "f_smoking_rack_active",
        "f_metal_smoking_rack",
        "f_metal_smoking_rack_active",
    ),
    ("f_cloning_vat", "f_cloning_vat_active"),
    ("f_fvat_empty", "f_fvat_full"),
)


def foregrounds(tile):
    """Index foreground frames by connected shape and facing."""
    frames = {}
    subtiles = tile.get("additional_tiles", [])
    for shape, entry in [(None, tile), *((entry["id"], entry) for entry in subtiles)]:
        fg = entry.get("fg", [])
        if not isinstance(fg, list):
            fg = [fg]
        choices = [variant["sprite"] for variant in fg] if fg and isinstance(fg[0], dict) else [fg]
        for choice in choices:
            facings = choice if isinstance(choice, list) else [choice]
            for facing, index in enumerate(facings):
                if index > 0:
                    frames.setdefault((shape, facing), []).append(index)
    return frames


def families(config):
    """Yield preferred reference and related sprite indices for each frame."""
    tiles = {}
    for sheet in config["tiles-new"]:
        for tile in sheet.get("tiles", []):
            ids = tile["id"] if isinstance(tile["id"], list) else [tile["id"]]
            tiles.update(dict.fromkeys(ids, tile))

    for category, groups in (("structures", STRUCTURES), ("furniture", FURNITURE)):
        seen = set()
        for group in groups:
            frames = {}
            for tile_id in group:
                for frame, indices in foregrounds(tiles[tile_id]).items():
                    frames.setdefault(frame, []).extend(indices)
            for indices in frames.values():
                group_key = tuple(dict.fromkeys(indices))
                if len(group_key) > 1 and group_key not in seen:
                    seen.add(group_key)
                    yield category, list(group_key)
