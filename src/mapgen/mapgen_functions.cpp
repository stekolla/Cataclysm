#include "mapgen_functions.h"

#include "../overmap/overmap.h"
#include "calendar.h"
#include "character_id.h"
#include "debug.h"
#include "enums.h"
#include "flood_fill.h"
#include "game.h"
#include "game_constants.h"
#include "int_id.h"
#include "line.h"
#include "map/field_type.h"
#include "map/mapdata.h"
#include "map_iterator.h"
#include "mapgen.h"
#include "mapgen_constructor.h"
#include "mapgendata.h"
#include "mapgenformat.h"
#include "overmap/city_neighborhood.h"
#include "overmap/omdata.h"
#include "overmap/overmap_generation_plan.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "overmap/property_access.h"
#include "overmap/road_network.h"
#include "overmap/road_profile.h"
#include "point.h"
#include "regional_settings.h"
#include "rng.h"
#include "string_id.h"
#include "trap.h"
#include "vehicle/vehicle_group.h"
#include "weighted_list.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <map>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

static const itype_id itype_hat_hard("hat_hard");
static const itype_id itype_jackhammer("jackhammer");
static const itype_id itype_mask_dust("mask_dust");

static const mtype_id mon_bee("mon_bee");
static const mtype_id mon_beekeeper("mon_beekeeper");
static const mtype_id mon_zombie_jackson("mon_zombie_jackson");


class npc_template;

auto rotate_point(const tripoint_omt_ms& p, int rotations) -> tripoint_omt_ms {
    if (p.x() < 0 || p.x() >= SEEX * 2 || p.y() < 0 || p.y() >= SEEY * 2) {
        debugmsg("Point out of range: %d,%d,%d", p.x(), p.y(), p.z());
        // Mapgen is vulnerable, don't supply invalid points, debugmsg is enough
        return tripoint_omt_ms(0, 0, p.z());
    }

    rotations = rotations % 4;

    tripoint_omt_ms ret = p;
    switch (rotations) {
        case 0:
            break;
        case 1:
            ret.x() = p.y();
            ret.y() = SEEX * 2 - 1 - p.x();
            break;
        case 2:
            ret.x() = SEEX * 2 - 1 - p.x();
            ret.y() = SEEY * 2 - 1 - p.y();
            break;
        case 3:
            ret.x() = SEEY * 2 - 1 - p.y();
            ret.y() = p.x();
            break;
    }

    return ret;
}

building_gen_pointer get_mapgen_cfunction(const std::string& ident) {
    static const std::map<std::string, building_gen_pointer> pointers = {{
        {"null", &mapgen_null},
        {"test", &mapgen_test},
        {"crater", &mapgen_crater},
        {"field", &mapgen_field},
        {"forest", &mapgen_forest},
        {"forest_trail_straight", &mapgen_forest_trail_straight},
        {"forest_trail_curved", &mapgen_forest_trail_curved},
        // TODO: Add a dedicated dead-end function. For now it copies the straight section above.
        {"forest_trail_end", &mapgen_forest_trail_straight},
        {"forest_trail_tee", &mapgen_forest_trail_tee},
        {"forest_trail_four_way", &mapgen_forest_trail_four_way},
        {"hive", &mapgen_hive},
        {"road_straight", &mapgen_road},
        {"road_curved", &mapgen_road},
        {"road_end", &mapgen_road},
        {"road_tee", &mapgen_road},
        {"road_four_way", &mapgen_road},
        {"highway", &mapgen_highway},
        {"railroad_straight", &mapgen_railroad},
        {"railroad_curved", &mapgen_railroad},
        {"railroad_end", &mapgen_railroad},
        {"railroad_tee", &mapgen_railroad},
        {"railroad_four_way", &mapgen_railroad},
        {"railroad_bridge", &mapgen_railroad_bridge},
        {"river_center", &mapgen_river_center},
        {"river_curved_not", &mapgen_river_curved_not},
        {"river_straight", &mapgen_river_straight},
        {"river_curved", &mapgen_river_curved},
        {"river_shore", &mapgen_river_shore},
        {"parking_lot", &mapgen_parking_lot},
        {"cavern", &mapgen_cavern},
        {"open_air", &mapgen_open_air},
        {"rift", &mapgen_rift},
        {"hellmouth", &mapgen_hellmouth},
        // New rock function - should be default, but isn't yet for compatibility reasons (old
        // overmaps)
        {"empty_rock", &mapgen_rock},
        // Old rock behavior, for compatibility and near caverns and slime pits
        {"rock", &mapgen_rock_partial},

        {"subway_straight", &mapgen_subway},
        {"subway_curved", &mapgen_subway},
        {"subway_end", &mapgen_subway},
        {"subway_tee", &mapgen_subway},
        {"subway_four_way", &mapgen_subway},

        {"sewer_straight", &mapgen_sewer},
        {"sewer_curved", &mapgen_sewer},
        {"sewer_end", &mapgen_sewer},
        {"sewer_tee", &mapgen_sewer},
        {"sewer_four_way", &mapgen_sewer},

        {"lake_shore", &mapgen_lake_shore},
        {"pd_border", &mapgen_pd_border},
    }};
    const auto iter = pointers.find(ident);
    return iter == pointers.end() ? nullptr : iter->second;
}

auto grass_or_dirt() -> ter_id {
    if (one_in(4)) { return t_grass; }
    return t_dirt;
}

auto clay_or_sand() -> ter_id {
    if (one_in(16)) { return t_alluvial_deposit; }
    if (one_in(16)) { return t_sand; }
    return t_clay;
}

/////////////////////////////////////////////////////////////////////////////////////////////////
///// builtin terrain-specific mapgen functions. big multi-overmap-tile terrains are located in
///// mapgen_functions_big.cpp

void mapgen_null(mapgendata& dat) {
    debugmsg("Generating null terrain, please report this as a bug");
    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            dat.m.ter_set(point_omt_ms(i, j), t_null);
            dat.m.set_radiation(point_omt_ms(i, j), 0);
        }
    }
}

void mapgen_test(mapgendata& dat) {
    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            dat.m.ter_set(point_omt_ms(i, j), t_grass);
            dat.m.set_radiation(point_omt_ms(i, j), 0);
        }
    }
}

void mapgen_crater(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    for (int i = 0; i < 4; i++) {
        if (dat.t_nesw[i] != "crater") { dat.set_dir(i, 6); }
    }

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if (rng(0, dat.w_fac) <= i && rng(0, dat.e_fac) <= SEEX * 2 - 1 - i
                && rng(0, dat.n_fac) <= j && rng(0, dat.s_fac) <= SEEX * 2 - 1 - j) {
                m->ter_set(point_omt_ms(i, j), t_pit_shallow);
                m->make_rubble(point_omt_ms(i, j), f_rubble_rock);
                m->set_radiation(point_omt_ms(i, j), rng(0, 4) * rng(0, 2));
            } else {
                m->ter_set(point_omt_ms(i, j), dat.groundcover());
                m->set_radiation(point_omt_ms(i, j), rng(0, 2) * rng(0, 2) * rng(0, 2));
            }
        }
    }
    m->place_items(item_group_id("wreckage"), 83, point_omt_ms::zero(),
                   point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1), true, dat.when());
}

// TODO: make void map::ter_or_furn_set(const int x, const int y, const ter_furn_id & tfid);
static void ter_or_furn_set(mapgen_constructor* m, const point_omt_ms& p, const ter_furn_id& tfid) {
    if (tfid.ter != t_null) {
        m->ter_set(p, tfid.ter);
    } else if (tfid.furn != f_null) {
        m->furn_set(p, tfid.furn);
    }
}

/*
 * Default above ground non forested 'blank' area; typically a grassy field with a scattering of
 * shrubs, using the shared field coverage weights
 */
void mapgen_field(mapgendata& dat) {
    const auto& coverage = get_mapgen_settings().field_coverage;
    mapgen_constructor* const m = &dat.m;
    // random area of increased vegetation. Or lava / toxic sludge / etc
    const bool boosted_vegetation = (coverage.boost_chance > rng(0, 1000000));
    const int& mpercent_bush =
        (boosted_vegetation ? coverage.boosted_mpercent_coverage : coverage.mpercent_coverage);

    // one dominant plant type ( for boosted_vegetation == true )
    ter_furn_id altbush = coverage.pick(true);

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            const point_omt_ms p(i, j);
            // default is
            m->ter_set(p, dat.groundcover());
            // yay, a shrub ( or tombstone )
            if (mpercent_bush > rng(0, 1000000)) {
                if (boosted_vegetation && coverage.boosted_other_mpercent > rng(0, 1000000)) {
                    // already chose the lucky terrain/furniture/plant/rock/etc
                    ter_or_furn_set(m, p, altbush);
                } else {
                    // pick from weighted list
                    ter_or_furn_set(m, p, coverage.pick(false));
                }
            }
        }
    }

    // FIXME: take 'rock' out and add as regional biome setting
    m->place_items(item_group_id("field"), 60, point_omt_ms::zero(),
                   point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1), true, dat.when());
}

void mapgen_hive(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    // Start with a basic forest pattern
    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            int rn = rng(0, 14);
            if (rn > 13) {
                m->ter_set(point_omt_ms(i, j), t_tree);
            } else if (rn > 11) {
                m->ter_set(point_omt_ms(i, j), t_tree_young);
            } else if (rn > 10) {
                m->ter_set(point_omt_ms(i, j), t_underbrush);
            } else {
                m->ter_set(point_omt_ms(i, j), dat.groundcover());
            }
        }
    }

    // j and i loop through appropriate hive-cell center squares
    const bool is_center =
        dat.t_nesw[0] == "hive" && dat.t_nesw[1] == "hive" && dat.t_nesw[2] == "hive"
        && dat.t_nesw[3] == "hive";
    for (int j = 5; j < SEEY * 2 - 5; j += 6) {
        for (int i = (j == 5 || j == 17 ? 3 : 6); i < SEEX * 2 - 5; i += 6) {
            if (!one_in(8)) {
                // Caps are always there
                m->ter_set(point_omt_ms(i, j - 5), t_wax);
                m->ter_set(point_omt_ms(i, j + 5), t_wax);
                for (int k = -2; k <= 2; k++) {
                    for (int l = -1; l <= 1; l++) {
                        m->ter_set(point_omt_ms(i + k, j + l), t_floor_wax);
                    }
                }
                m->add_spawn(mon_bee, 2, {i, j});
                m->add_spawn(mon_beekeeper, 1, {i, j});
                m->ter_set(point_omt_ms(i, j - 3), t_floor_wax);
                m->ter_set(point_omt_ms(i, j + 3), t_floor_wax);
                m->ter_set(point_omt_ms(i - 1, j - 2), t_floor_wax);
                m->ter_set(point_omt_ms(i, j - 2), t_floor_wax);
                m->ter_set(point_omt_ms(i + 1, j - 2), t_floor_wax);
                m->ter_set(point_omt_ms(i - 1, j + 2), t_floor_wax);
                m->ter_set(point_omt_ms(i, j + 2), t_floor_wax);
                m->ter_set(point_omt_ms(i + 1, j + 2), t_floor_wax);

                // Up to two of these get skipped; an entrance to the cell
                int skip1 = rng(0, SEEX * 2 - 1);
                int skip2 = rng(0, SEEY * 2 - 1);

                m->ter_set(point_omt_ms(i - 1, j - 4), t_wax);
                m->ter_set(point_omt_ms(i, j - 4), t_wax);
                m->ter_set(point_omt_ms(i + 1, j - 4), t_wax);
                m->ter_set(point_omt_ms(i - 2, j - 3), t_wax);
                m->ter_set(point_omt_ms(i - 1, j - 3), t_wax);
                m->ter_set(point_omt_ms(i + 1, j - 3), t_wax);
                m->ter_set(point_omt_ms(i + 2, j - 3), t_wax);
                m->ter_set(point_omt_ms(i - 3, j - 2), t_wax);
                m->ter_set(point_omt_ms(i - 2, j - 2), t_wax);
                m->ter_set(point_omt_ms(i + 2, j - 2), t_wax);
                m->ter_set(point_omt_ms(i + 3, j - 2), t_wax);
                m->ter_set(point_omt_ms(i - 3, j - 1), t_wax);
                m->ter_set(point_omt_ms(i - 3, j), t_wax);
                m->ter_set(point_omt_ms(i - 3, j - 1), t_wax);
                m->ter_set(point_omt_ms(i - 3, j + 1), t_wax);
                m->ter_set(point_omt_ms(i - 3, j), t_wax);
                m->ter_set(point_omt_ms(i - 3, j + 1), t_wax);
                m->ter_set(point_omt_ms(i - 2, j + 3), t_wax);
                m->ter_set(point_omt_ms(i - 1, j + 3), t_wax);
                m->ter_set(point_omt_ms(i + 1, j + 3), t_wax);
                m->ter_set(point_omt_ms(i + 2, j + 3), t_wax);
                m->ter_set(point_omt_ms(i - 1, j + 4), t_wax);
                m->ter_set(point_omt_ms(i, j + 4), t_wax);
                m->ter_set(point_omt_ms(i + 1, j + 4), t_wax);

                if (skip1 == 0 || skip2 == 0) {
                    m->ter_set(point_omt_ms(i - 1, j - 4), t_floor_wax);
                }
                if (skip1 == 1 || skip2 == 1) { m->ter_set(point_omt_ms(i, j - 4), t_floor_wax); }
                if (skip1 == 2 || skip2 == 2) {
                    m->ter_set(point_omt_ms(i + 1, j - 4), t_floor_wax);
                }
                if (skip1 == 3 || skip2 == 3) {
                    m->ter_set(point_omt_ms(i - 2, j - 3), t_floor_wax);
                }
                if (skip1 == 4 || skip2 == 4) {
                    m->ter_set(point_omt_ms(i - 1, j - 3), t_floor_wax);
                }
                if (skip1 == 5 || skip2 == 5) {
                    m->ter_set(point_omt_ms(i + 1, j - 3), t_floor_wax);
                }
                if (skip1 == 6 || skip2 == 6) {
                    m->ter_set(point_omt_ms(i + 2, j - 3), t_floor_wax);
                }
                if (skip1 == 7 || skip2 == 7) {
                    m->ter_set(point_omt_ms(i - 3, j - 2), t_floor_wax);
                }
                if (skip1 == 8 || skip2 == 8) {
                    m->ter_set(point_omt_ms(i - 2, j - 2), t_floor_wax);
                }
                if (skip1 == 9 || skip2 == 9) {
                    m->ter_set(point_omt_ms(i + 2, j - 2), t_floor_wax);
                }
                if (skip1 == 10 || skip2 == 10) {
                    m->ter_set(point_omt_ms(i + 3, j - 2), t_floor_wax);
                }
                if (skip1 == 11 || skip2 == 11) {
                    m->ter_set(point_omt_ms(i - 3, j - 1), t_floor_wax);
                }
                if (skip1 == 12 || skip2 == 12) { m->ter_set(point_omt_ms(i - 3, j), t_floor_wax); }
                if (skip1 == 13 || skip2 == 13) {
                    m->ter_set(point_omt_ms(i - 3, j - 1), t_floor_wax);
                }
                if (skip1 == 14 || skip2 == 14) {
                    m->ter_set(point_omt_ms(i - 3, j + 1), t_floor_wax);
                }
                if (skip1 == 15 || skip2 == 15) { m->ter_set(point_omt_ms(i - 3, j), t_floor_wax); }
                if (skip1 == 16 || skip2 == 16) {
                    m->ter_set(point_omt_ms(i - 3, j + 1), t_floor_wax);
                }
                if (skip1 == 17 || skip2 == 17) {
                    m->ter_set(point_omt_ms(i - 2, j + 3), t_floor_wax);
                }
                if (skip1 == 18 || skip2 == 18) {
                    m->ter_set(point_omt_ms(i - 1, j + 3), t_floor_wax);
                }
                if (skip1 == 19 || skip2 == 19) {
                    m->ter_set(point_omt_ms(i + 1, j + 3), t_floor_wax);
                }
                if (skip1 == 20 || skip2 == 20) {
                    m->ter_set(point_omt_ms(i + 2, j + 3), t_floor_wax);
                }
                if (skip1 == 21 || skip2 == 21) {
                    m->ter_set(point_omt_ms(i - 1, j + 4), t_floor_wax);
                }
                if (skip1 == 22 || skip2 == 22) { m->ter_set(point_omt_ms(i, j + 4), t_floor_wax); }
                if (skip1 == 23 || skip2 == 23) {
                    m->ter_set(point_omt_ms(i + 1, j + 4), t_floor_wax);
                }

                if (is_center) {
                    m->place_items(item_group_id("hive_center"), 90, point_omt_ms(i - 2, j - 2),
                                   point_omt_ms(i + 2, j + 2), false, dat.when());
                } else {
                    m->place_items(item_group_id("hive"), 80, point_omt_ms(i - 2, j - 2),
                                   point_omt_ms(i + 2, j + 2), false, dat.when());
                }
            }
        }
    }

    if (is_center) { m->place_npc(point_omt_ms(SEEX, SEEY), string_id<npc_template>("apis")); }
}

auto terrain_type_to_nesw_array(oter_id terrain_type, bool array[4]) -> int {
    // count and mark which directions the road goes
    const auto& oter(*terrain_type);
    int num_dirs = 0;
    for (const auto dir : om_direction::all) {
        num_dirs += (array[static_cast<int>(dir)] = oter.has_connection(dir));
    }
    return num_dirs;
}

// perform dist counterclockwise rotations on a nesw or neswx array
template <typename T> void nesw_array_rotate(T* array, size_t len, size_t dist) {
    if (len == 4) {
        while (dist--) {
            T temp = array[0];
            array[0] = array[1];
            array[1] = array[2];
            array[2] = array[3];
            array[3] = temp;
        }
    } else {
        while (dist--) {
            // N E S W NE SE SW NW
            T temp = array[0];
            array[0] = array[4];
            array[4] = array[1];
            array[1] = array[5];
            array[5] = array[2];
            array[2] = array[6];
            array[6] = array[3];
            array[3] = array[7];
            array[7] = temp;
        }
    }
}

// take x/y coordinates in a map and rotate them counterclockwise around the center
static void coord_rotate_cw(int& x, int& y, int rot) {
    for (; rot--;) {
        int temp = y;
        y = x;
        x = (SEEY * 2 - 1) - temp;
    }
}

static auto compare_neswx(bool* a1, std::initializer_list<int> a2) -> bool {
    return std::equal(std::begin(a2), std::end(a2), a1, [](int a, bool b) {
        return static_cast<bool>(a) == b;
    });
}

namespace {

using road_profile::in_settlement;

const ter_str_id white_pavement_ns("t_pavement_w");
const ter_str_id white_pavement_ew("t_pavement_w_ew");
const ter_str_id solid_yellow_pavement_ns("t_pavement_y_solid");
const ter_str_id solid_yellow_pavement_ew("t_pavement_y_solid_ew");
const ter_str_id solid_yellow_pavement_ne("t_pavement_y_solid_ne");
const ter_str_id solid_yellow_pavement_es("t_pavement_y_solid_es");
const ter_str_id solid_yellow_pavement_sw("t_pavement_y_solid_sw");
const ter_str_id solid_yellow_pavement_wn("t_pavement_y_solid_wn");

auto is_carriageway(const ter_id& terrain) -> bool {
    return terrain == t_pavement || terrain == t_pavement_y || terrain == white_pavement_ns.id()
        || terrain == white_pavement_ew.id() || terrain == solid_yellow_pavement_ns.id()
        || terrain == solid_yellow_pavement_ew.id() || terrain == solid_yellow_pavement_ne.id()
        || terrain == solid_yellow_pavement_es.id() || terrain == solid_yellow_pavement_sw.id()
        || terrain == solid_yellow_pavement_wn.id();
}

enum class roadside_surface { sidewalk, verge, paved_shoulder };
enum class face_end { open, same_surface, sidewalk };

struct roadside_face {
    std::optional<roadside_surface> surface;
    std::optional<roadside_surface> local_surface;
    face_end before = face_end::open;
    face_end after = face_end::open;
    bool commercial = false;
    bool rural_arterial = false;
};

struct roadside_weights {
    unsigned int verge;
    unsigned int paved_shoulder;
};

auto roadside_preferences(std::string_view profile) -> roadside_weights {
    if (profile == "lower_income") { return {30, 5}; }
    if (profile == "middle_income") { return {55, 5}; }
    if (profile == "upper_income") { return {70, 5}; }
    if (profile == "urban_mixed_use") { return {30, 10}; }
    if (profile == "suburban_commercial") { return {25, 40}; }
    if (profile == "industrial") { return {10, 65}; }
    return {15, 10};
}

auto rural_roadside_at(const overmap& om, tripoint_om_omt front, const point& across)
    -> std::optional<roadside_surface> {
    if (!om.inbounds(front)) { return std::nullopt; }
    const auto special = om.overmap_special_at(front);
    if (!special) { return std::nullopt; }
    if (special->obj().has_flag("RURAL_ROADSIDE")) { return roadside_surface::sidewalk; }
    if (special->obj().has_flag("RURAL_HOMESTEAD")) {
        for (int depth = 0; depth < 3; ++depth) {
            const auto property = front + across * depth;
            if (!om.inbounds(property) || om.overmap_special_at(property) != special) { break; }
            if (om.ter(property)->get_type_id()->land_use == oter_land_use::residential) {
                return roadside_surface::verge;
            }
        }
    }
    return std::nullopt;
}

auto block_faces(
    const overmap& om, tripoint_om_omt road, om_direction::type axis, unsigned int seed, bool urban)
    -> std::array<roadside_face, 2> {
    std::array<roadside_face, 2> result{};
    if (!urban && om.neighborhoods().empty()) { return result; }
    const auto reverse = om_direction::opposite(axis);
    const auto left = om_direction::turn_left(axis);
    const auto right = om_direction::turn_right(axis);
    const auto along = om_direction::displace(axis);
    const auto straight = [&](tripoint_om_omt p) {
        if (!om.inbounds(p)) { return false; }
        const auto id = om.ter(p);
        return id->get_type_id().str() == "road" && id->has_connection(axis)
            && id->has_connection(reverse) && !id->has_connection(left)
            && !id->has_connection(right);
    };
    if (!straight(road)) { return result; }

    // Long through routes are not city blocks. All tiles on a run above the limit fall back.
    constexpr int max_block = 32;
    auto first = road;
    auto last = road;
    int length = 1;
    int index = 0;
    while (straight(first + along)) {
        if (!om.inbounds(first + along, 1) || ++length > max_block) { return result; }
        first += along;
        ++index;
    }
    while (straight(last - along)) {
        if (!om.inbounds(last - along, 1) || ++length > max_block) { return result; }
        last -= along;
    }

    struct context {
        std::string_view profile;
        int begin;
        int end;
        bool industrial;
        bool commercial;
        bool residential;
    };
    const auto frontage = [&](point across) -> context {
        std::array<std::string_view, max_block> profiles{};
        for (int i = 0; i < length; ++i) {
            if (const auto* district = om.neighborhood_at((first - along * i + across).xy())) {
                profiles[i] = district->profile;
            }
        }
        int begin = 0;
        int end = length;
        constexpr int sustained = 3;
        for (int i = sustained; i <= length - sustained; ++i) {
            const auto before = profiles[i - 1];
            const auto after = profiles[i];
            if (before.empty() || after.empty() || before == after
                || !std::all_of(profiles.begin() + i - sustained, profiles.begin() + i,
                                [&](auto profile) { return profile == before; })
                || !std::all_of(profiles.begin() + i, profiles.begin() + i + sustained,
                                [&](auto profile) { return profile == after; })) {
                continue;
            }
            if (i <= index) {
                begin = i;
            } else {
                end = i;
                break;
            }
        }
        std::map<std::string_view, int> votes;
        int industrial = 0;
        int commercial = 0;
        int residential = 0;
        for (int i = begin; i < end; ++i) {
            if (!profiles[i].empty()) { ++votes[profiles[i]]; }
            const auto use = om.ter(first - along * i + across)->get_type_id()->land_use;
            industrial += use == oter_land_use::industrial;
            commercial += use == oter_land_use::commercial || use == oter_land_use::mixed_use;
            residential += use == oter_land_use::residential;
        }
        std::string_view profile;
        int count = 0;
        for (const auto& [candidate, weight] : votes) {
            if (weight > count) {
                profile = candidate;
                count = weight;
            }
        }
        const int size = end - begin;
        return {
            profile,
            begin,
            end,
            industrial * 2 > size,
            commercial * 2 > size,
            residential * 2 > size || profile == "lower_income" || profile == "middle_income"
                || profile == "upper_income"};
    };
    const auto left_frontage = frontage(om_direction::displace(left));
    const auto right_frontage = frontage(om_direction::displace(right));
    bool rural_arterial = false;
    if (!urban) {
        if (left_frontage.profile.empty() && right_frontage.profile.empty()) { return result; }
        for (int i = 0; i <= length; ++i) {
            const auto p = first - along * i;
            if (om.road_class_at(p, p + along) == road_network::road_class::arterial) {
                rural_arterial = true;
                break;
            }
        }
    }
    const auto base = om.global_base_point();
    const auto block_seed = overmap_generation::
        sample(overmap_generation::mix(seed, 4679), {base.x() + first.x(), base.y() + first.y()});
    const bool shared =
        left_frontage.profile == right_frontage.profile
        && left_frontage.industrial == right_frontage.industrial
        && left_frontage.commercial == right_frontage.commercial && left_frontage.begin == 0
        && right_frontage.begin == 0 && left_frontage.end == length && right_frontage.end == length
        && block_seed % 4 != 0;
    const auto choose = [&](const context& face, om_direction::type side) -> roadside_face {
        if (face.profile.empty()
            && !(urban && (face.residential || face.commercial || face.industrial))) {
            return {};
        }
        auto weights = roadside_preferences(face.profile);
        if (rural_arterial || face.industrial) {
            const auto shifted = std::min(weights.verge, 10U);
            weights.verge -= shifted;
            weights.paved_shoulder += shifted;
        } else if (face.commercial) {
            weights.verge -= std::min(weights.verge, 10U);
        }
        const auto roll =
            overmap_generation::
                sample(block_seed, {face.begin, shared ? -1 : static_cast<int>(side)})
            % 100;
        const auto surface =
            roll < weights.verge ? roadside_surface::verge
            : roll < weights.verge + weights.paved_shoulder
                ? roadside_surface::paved_shoulder
                : roadside_surface::sidewalk;
        const bool industrial = face.industrial || face.profile == "industrial";
        const bool commercial = face.commercial || face.profile == "suburban_commercial";
        const auto local_surface =
            industrial || commercial
                ? (surface == roadside_surface::verge ? roadside_surface::sidewalk : surface)
            : face.residential
                ? roadside_surface::verge
                : surface;
        return {
            .surface = surface,
            .local_surface = local_surface,
            .before = index > face.begin ? face_end::same_surface
                    : face.begin > 0     ? face_end::sidewalk
                                         : face_end::open,
            .after = index + 1 < face.end ? face_end::same_surface
                   : face.end < length
                       ? face_end::sidewalk
                       : face_end::open,
            .commercial = commercial || face.profile == "urban_mixed_use",
            .rural_arterial = rural_arterial,
        };
    };
    return {choose(left_frontage, left), choose(right_frontage, right)};
}

void apply_roadside(mapgendata& dat, bool rural_tee, const road_profile::layout& profile) {
    using direction = om_direction::type;
    using road_class = road_network::road_class;
    const bool urban = profile.location == road_profile::setting::urban;
    const bool rural = profile.location == road_profile::setting::rural;
    const auto local = dat.get_overmapbuffer().get_existing_om_global(dat.pos);
    if (!local || !local.om->inbounds(local.local, 1)) { return; }
    const auto& om = *local.om;
    const bool north_south =
        dat.terrain_type()->has_connection(direction::north)
        && dat.terrain_type()->has_connection(direction::south);
    const auto axis = north_south ? direction::north : direction::west;
    const auto opposite = om_direction::opposite(axis);
    const auto along = om_direction::displace(axis);
    constexpr int extent = SEEX * 2;
    constexpr int shoulder = 4;
    constexpr int transition = 4;
    const auto& first_arm = profile.edges[static_cast<int>(axis)];
    const auto& last_arm = profile.edges[static_cast<int>(opposite)];
    const auto is_collector = [](const road_profile::edge& arm, const road_profile::edge& other) {
        // A driveway or fixed seam does not change the class of the road approaching it.
        const auto& road =
            other.width() && (!arm.width() || (arm.fixed && !other.fixed)) ? other : arm;
        return !road.major && road.markings != road_profile::paint::none;
    };
    const bool treat_first = !rural || is_collector(first_arm, last_arm);
    const bool treat_last = !rural || is_collector(last_arm, first_arm);
    if (!treat_first && !treat_last) { return; }
    const auto treat_at = [&](int length) {
        return length < extent / 2 ? treat_first : treat_last;
    };
    const auto kind_at = [&](int length) {
        return (length < extent / 2 ? first_arm : last_arm).kind;
    };
    const auto aligned = [&](const oter_id& id) {
        return id->get_type_id().str() == "road" && id->has_connection(axis)
            && id->has_connection(opposite);
    };
    const auto side_roads = [&](const oter_id& id) {
        return static_cast<int>(id->has_connection(om_direction::turn_left(axis)))
             + static_cast<int>(id->has_connection(om_direction::turn_right(axis)));
    };
    const auto at_end = [&](tripoint_om_omt next, direction connection) {
        const auto id = om.ter(next);
        return side_roads(id) > 0 && id->has_connection(connection)
            && (id->get_type_id().str() == "road" || id == "road_nesw_manhole")
            && in_settlement(dat.get_overmapbuffer(), dat.pos + (next - local.local));
    };
    const auto first = local.local + along;
    const auto last = local.local - along;
    const bool junction_first = !rural_tee && at_end(first, opposite);
    const bool junction_last = !rural_tee && at_end(last, axis);
    const auto seed = g->get_seed();
    const auto faces =
        rural_tee ? std::array<roadside_face, 2>{} : block_faces(om, local.local, axis, seed, urban);
    static const furn_str_id light("f_street_light");
    static const furn_str_id planter("f_planter");
    std::size_t face_index = 0;
    for (const auto side : {om_direction::turn_left(axis), om_direction::turn_right(axis)}) {
        const auto& face = faces[face_index++];
        const auto across = om_direction::displace(side);
        const auto front = local.local + across;
        auto core = face.surface;
        auto start = face.before == face_end::same_surface ? core : std::nullopt;
        auto finish = face.after == face_end::same_surface ? core : std::nullopt;
        const bool paved_start = junction_first || face.before == face_end::sidewalk;
        const bool paved_finish = junction_last || face.after == face_end::sidewalk;
        if (!core) {
            const auto own = rural_roadside_at(om, front, across);
            if (rural_tee && !own) { continue; }
            const auto rural_neighbor = [&](tripoint_om_omt neighbor) {
                if (rural_tee || !om.inbounds(neighbor, 1) || !aligned(om.ter(neighbor))
                    || side_roads(om.ter(neighbor)) == 2) {
                    return std::optional<roadside_surface>{};
                }
                return rural_roadside_at(om, neighbor + across, across);
            };
            const auto before = rural_neighbor(first);
            const auto after = rural_neighbor(last);
            core = own ? own : before ? before : after;
            const auto straight_neighbor = [&](tripoint_om_omt p) {
                return om.inbounds(p, 1) && aligned(om.ter(p)) && side_roads(om.ter(p)) == 0;
            };
            if (before || (own && straight_neighbor(first))) { start = roadside_surface::sidewalk; }
            if (after || (own && straight_neighbor(last))) { finish = roadside_surface::sidewalk; }
        }
        if (paved_start) { start = roadside_surface::sidewalk; }
        if (paved_finish) { finish = roadside_surface::sidewalk; }
        if (!urban && !core && !start && !finish) { continue; }
        const bool low_side = side == direction::north || side == direction::west;
        const auto square_at = [&](int length, int width) {
            const int cross = low_side ? width : extent - 1 - width;
            return north_south ? point_omt_ms(cross, length) : point_omt_ms(length, cross);
        };
        for (int length = 0; length < extent; ++length) {
            if (!treat_at(length)) { continue; }
            auto surface =
                length < transition             ? start
                : length >= extent - transition ? finish
                : rural_tee                     ? std::nullopt
                                                : core;
            if (urban && kind_at(length) == road_class::arterial) {
                surface = roadside_surface::sidewalk;
            } else if (urban && kind_at(length) == road_class::local && face.local_surface
                       && !(length < transition && paved_start)
                       && !(length >= extent - transition && paved_finish)) {
                surface = face.local_surface;
            }
            if (!surface) { continue; }
            for (int width = 0; width < shoulder; ++width) {
                const auto p = square_at(length, width);
                if ((rural_tee || rural || urban) && is_carriageway(dat.m.ter(p))) { continue; }
                dat.m.ter_set(
                    p,
                    width < 2 || *surface == roadside_surface::sidewalk ? t_sidewalk
                    : *surface == roadside_surface::verge
                        ? t_grass
                        : t_pavement);
            }
        }
        const auto roll = overmap_generation::sample(
            overmap_generation::mix(seed, 7109 + static_cast<unsigned int>(side)),
            {dat.pos.x(), dat.pos.y()});
        const auto furnish = [&](int length, const furn_id& fixture, bool tree = false) {
            for (int width = shoulder - 1; width >= 2; --width) {
                const auto p = square_at(length, width);
                const auto terrain = dat.m.ter(p);
                if (is_carriageway(terrain)) { continue; }
                if (dat.m.veh_at(p) || dat.m.has_furn(p)) { return; }
                if (tree) {
                    if (terrain == t_grass
                        || (terrain == t_sidewalk && kind_at(length) == road_class::arterial)) {
                        dat.m.ter_set(p, t_tree_young);
                    }
                } else if (terrain == t_sidewalk || terrain == t_grass) {
                    dat.m.furn_set(p, fixture);
                }
                return;
            }
        };
        if (urban) {
            for (const int length : {6, 18}) {
                const auto kind = kind_at(length);
                if (kind == road_class::arterial) {
                    furnish(length, light.id());
                    if (face.commercial && roll % 5 == 0) {
                        const auto fixture = roll / 5 % 3;
                        furnish(
                            length + 2,
                            fixture == 0 ? planter.id()
                            : fixture == 1
                                ? f_bench
                                : f_trashcan);
                    } else if (roll % 8 == 0 && length == 6 + 12 * (roll / 8 % 2)) {
                        furnish(length + 2, f_null, true);
                    }
                } else if (kind == road_class::local) {
                    if (length == 6 && roll % 8 == 0) {
                        furnish(length, light.id());
                    } else if (face.local_surface == roadside_surface::verge) {
                        furnish(length, f_null, true);
                    }
                } else if (face.surface && roll % 4 != 0 && length == 6 + 12 * (roll / 4 % 2)) {
                    if (roll / 8 % 2 == 0) {
                        furnish(length, light.id());
                    } else if (face.surface == roadside_surface::verge) {
                        furnish(length, f_null, true);
                    } else {
                        furnish(length, roll / 16 % 2 == 0 ? f_bench : f_trashcan);
                    }
                }
            }
            continue;
        }
        if (!face.surface || om.overmap_special_at(front)
            || om.ter(front)->get_type_id().str() != "field"
            || roll % (face.rural_arterial ? 3 : 4) != 0) {
            continue;
        }
        const int length = 7 + roll / 4 % 10;
        if (!treat_at(length)) { continue; }
        const auto p = square_at(length, shoulder - 1);
        if (dat.m.veh_at(p) || dat.m.has_furn(p) || (rural && is_carriageway(dat.m.ter(p)))) {
            continue;
        }
        switch (roll / 40 % 4) {
            case 0:
                dat.m.furn_set(p, light.id());
                break;
            case 1:
                if (dat.m.ter(p) == t_grass) {
                    dat.m.ter_set(p, t_tree_young);
                } else {
                    dat.m.furn_set(p, planter.id());
                }
                break;
            case 2:
                dat.m.furn_set(p, f_bench);
                break;
            case 3:
                dat.m.furn_set(p, f_trashcan);
                break;
        }
    }
}

void connect_property_openings(
    mapgendata& dat, bool preserve_sidewalks, const road_profile::layout& profile) {
    if (dat.pos.z() != 0) { return; }
    using direction = om_direction::type;
    constexpr int extent = SEEX * 2;
    constexpr int roadside = 4;
    enum class approach { none, walk, drive, keep_surface };
    std::array<std::array<approach, extent>, extent> approaches{};
    const auto origin = project_to<coords::ms>(dat.pos).xy().raw();
    const bool profiled = profile.location != road_profile::setting::legacy;
    for (const auto side : om_direction::all) {
        const bool has_connection = dat.terrain_type()->has_connection(side);
        if (has_connection && (!profiled || profile.edges[static_cast<int>(side)].width() != 0)) {
            continue;
        }
        const bool horizontal_edge = side == direction::north || side == direction::south;
        const bool low_edge = side == direction::north || side == direction::west;
        const auto square_at = [&](int along, int depth) {
            const int across = low_edge ? depth : extent - 1 - depth;
            return horizontal_edge ? point_omt_ms(along, across) : point_omt_ms(across, along);
        };
        // Roads opt out of mapgendata's rotation of adjacent terrain IDs.
        const auto openings = property_access::openings_for(*dat.t_nesw[static_cast<int>(side)]);
        if (!openings) { continue; }
        const auto road_at = [&](int along, int depth) {
            const auto square = square_at(along, depth);
            return is_carriageway(dat.m.ter(square))
                && profile.at(square.raw(), origin) != road_profile::surface::roadside;
        };
        for (const auto& opening : *openings) {
            if (opening.side != om_direction::opposite(side)) { continue; }
            const bool drive = opening.use != property_access::mode::pedestrian;
            const auto add = [&](int along, int depth, bool reaches_road) {
                const auto square = square_at(along, depth);
                const auto ter = dat.m.ter(square);
                auto& cell = approaches[square.y()][square.x()];
                if (is_carriageway(ter)
                    || (ter == t_sidewalk && (depth < 2 || preserve_sidewalks || !reaches_road))) {
                    cell = approach::keep_surface;
                } else if (reaches_road && drive && cell != approach::keep_surface) {
                    cell = approach::drive;
                } else if (reaches_road && cell == approach::none) {
                    cell = approach::walk;
                }
            };
            if (profiled && (opening.required || !opening.alternative.empty())) {
                if (const auto landing = road_profile::vehicle_landing_depth(profile, opening)) {
                    for (int along = opening.first; along <= opening.last; ++along) {
                        for (int depth = 0; depth < *landing; ++depth) { add(along, depth, true); }
                    }
                    continue;
                }
            }
            for (int along = opening.first; along <= opening.last; ++along) {
                int edge = roadside;
                bool angle_in = false;
                const auto approach_column = [&](int depth) {
                    if (!angle_in) { return along; }
                    return along < extent / 2
                             ? std::min(along + depth, extent / 2 - 1)
                             : std::max(along - depth, extent / 2);
                };
                if (profiled) {
                    edge = 0;
                    while (edge <= extent / 2 && !road_at(along, edge)) { ++edge; }
                    if (edge > extent / 2) {
                        if (!has_connection) { continue; }
                        // Angle an offset opening into the road end instead of paving across it.
                        angle_in = true;
                        edge = 1;
                        while (edge <= extent / 2 && !road_at(approach_column(edge), edge)) {
                            ++edge;
                        }
                        if (edge > extent / 2) { continue; }
                    }
                }
                const bool reaches_road =
                    profiled || is_carriageway(dat.m.ter(square_at(along, edge)));
                for (int depth = 0; depth <= edge; ++depth) {
                    const int x = approach_column(depth);
                    if (depth < edge) { add(x, depth, reaches_road); }
                    if (angle_in && depth > 0 && approach_column(depth - 1) != x) {
                        add(approach_column(depth - 1), depth, reaches_road);
                    }
                }
            }
        }
    }
    for (int y = 0; y < extent; ++y) {
        for (int x = 0; x < extent; ++x) {
            const auto approach = approaches[y][x];
            if (approach == approach::none) { continue; }
            const point_omt_ms square(x, y);
            if (approach != approach::keep_surface) {
                dat.m.ter_set(square, approach == approach::drive ? t_pavement : t_sidewalk);
            }
            if (dat.m.has_furn(square)) { dat.m.furn_set(square, f_null); }
        }
    }
}

} // namespace

// mapgen_road replaces previous mapgen_road_straight _end _curved _tee _four_way
void mapgen_road(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    // start by filling the whole map with grass/dirt/etc
    dat.fill_groundcover();
    const auto profile =
        road_profile::resolve(dat.get_overmapbuffer(), dat.pos, *dat.terrain_type());
    const bool rural = profile.location == road_profile::setting::rural;
    const bool urban = profile.location == road_profile::setting::urban;

    // which and how many neighbors have sidewalks?
    bool sidewalks_neswx[8] = {};
    int neighbor_sidewalks = 0;
    // N E S W NE SE SW NW
    for (int dir = 0; dir < 8; dir++) {
        sidewalks_neswx[dir] = dat.t_nesw[dir]->has_flag(oter_flags::has_sidewalk);
        neighbor_sidewalks += sidewalks_neswx[dir];
    }

    // which of the cardinal directions get roads?
    bool roads_nesw[4] = {};
    int num_dirs = terrain_type_to_nesw_array(dat.terrain_type(), roads_nesw);
    // if this is a dead end, extend past the middle of the tile
    int dead_end_extension = (num_dirs == 1 ? 8 : 0);

    // which way should our roads curve, based on neighbor roads?
    int curvedir_nesw[4] = {};
    bool square_neighbors[4] = {};
    // N E S W
    for (int dir = 0; dir < 4; dir++) {
        if (!roads_nesw[dir] || dat.t_nesw[dir]->get_type_id().str() != "road") { continue; }

        // n_* contain details about the neighbor being considered
        bool n_roads_nesw[4] = {};
        // TODO: figure out how to call this function without creating a new oter_id object
        int n_num_dirs = terrain_type_to_nesw_array(dat.t_nesw[dir], n_roads_nesw);
        // if 2-way neighbor has a road facing us
        if (n_num_dirs == 2 && n_roads_nesw[(dir + 2) % 4]) {
            if (n_roads_nesw[dir]) { continue; }
            square_neighbors[dir] = in_settlement(
                dat.get_overmapbuffer(),
                dat.pos + om_direction::displace(static_cast<om_direction::type>(dir)));
            if (square_neighbors[dir]) { continue; }
            // curve towards the direction the neighbor turns
            // our road curves counterclockwise
            if (n_roads_nesw[(dir - 1 + 4) % 4]) { curvedir_nesw[dir]--; }
            // our road curves clockwise
            if (n_roads_nesw[(dir + 1) % 4]) { curvedir_nesw[dir]++; }
        }
    }

    // calculate how far to rotate the map so we can work with just one orientation
    // also keep track of corners and plazas
    int rot = 0;
    bool corner = false;
    int plaza_dir = -1;
    bool fourways_neswx[8] = {};
    // TODO: reduce amount of logical/conditional constructs here
    // TODO: make plazas include adjacent tees
    switch (num_dirs) {
        case 4:
            if (rural) { break; }
            // 4-way intersection
            for (int dir = 0; dir < 8; dir++) {
                fourways_neswx[dir] =
                    (dat.t_nesw[dir].id() == "road_nesw"
                     || dat.t_nesw[dir].id() == "road_nesw_manhole");
            }
            // is this the middle, or which side or corner, of a plaza?
            plaza_dir =
                compare_neswx(fourways_neswx, {1, 1, 1, 1, 1, 1, 1, 1})   ? 8
                : compare_neswx(fourways_neswx, {0, 1, 1, 0, 0, 1, 0, 0}) ? 7
                : compare_neswx(fourways_neswx, {1, 1, 0, 0, 1, 0, 0, 0}) ? 6
                : compare_neswx(fourways_neswx, {1, 0, 0, 1, 0, 0, 0, 1}) ? 5
                : compare_neswx(fourways_neswx, {0, 0, 1, 1, 0, 0, 1, 0}) ? 4
                : compare_neswx(fourways_neswx, {1, 1, 1, 0, 1, 1, 0, 0}) ? 3
                : compare_neswx(fourways_neswx, {1, 1, 0, 1, 1, 0, 0, 1}) ? 2
                : compare_neswx(fourways_neswx, {1, 0, 1, 1, 0, 0, 1, 1}) ? 1
                : compare_neswx(fourways_neswx, {0, 1, 1, 1, 0, 1, 1, 0})
                    ? 0
                    : -1;
            if (plaza_dir > -1) { rot = plaza_dir % 4; }
            break;
        case 3:
            // tee
            // E/S/W, rotate 180 degrees
            if (!roads_nesw[0]) {
                rot = 2;
                break;
            }
            // N/S/W, rotate 270 degrees
            if (!roads_nesw[1]) {
                rot = 3;
                break;
            }
            // N/E/S, rotate  90 degrees
            if (!roads_nesw[3]) {
                rot = 1;
                break;
            }
            // N/E/W, don't rotate
            break;
        case 2:
            // straight or diagonal
            // E/W, rotate  90 degrees
            if (roads_nesw[1] && roads_nesw[3]) {
                rot = 1;
                break;
            }
            // E/S, rotate  90 degrees
            if (roads_nesw[1] && roads_nesw[2]) {
                rot = 1;
                corner = true;
                break;
            }
            // S/W, rotate 180 degrees
            if (roads_nesw[2] && roads_nesw[3]) {
                rot = 2;
                corner = true;
                break;
            }
            // W/N, rotate 270 degrees
            if (roads_nesw[3] && roads_nesw[0]) {
                rot = 3;
                corner = true;
                break;
            }
            // N/E, don't rotate
            if (roads_nesw[0] && roads_nesw[1]) {
                corner = true;
                break;
            }
            // N/S, don't rotate
            break;
        case 1:
            // dead end
            // E, rotate  90 degrees
            if (roads_nesw[1]) {
                rot = 1;
                break;
            }
            // S, rotate 180 degrees
            if (roads_nesw[2]) {
                rot = 2;
                break;
            }
            // W, rotate 270 degrees
            if (roads_nesw[3]) {
                rot = 3;
                break;
            }
            // N, don't rotate
            break;
    }

    // rotate the arrays left by rot steps
    nesw_array_rotate<bool>(sidewalks_neswx, 8, rot * 2);
    nesw_array_rotate<bool>(roads_nesw, 4, rot);
    nesw_array_rotate<int>(curvedir_nesw, 4, rot);
    nesw_array_rotate<bool>(square_neighbors, 4, rot);

    // now we have only these shapes: '   |   '-   -'-   -|-

    const bool settlement = urban || (!rural && in_settlement(dat.get_overmapbuffer(), dat.pos));
    const bool square_corner = corner && settlement;
    const bool urban_junction = num_dirs >= 3 && settlement;
    const auto draw_profile = [&] {
        const auto origin = project_to<coords::ms>(dat.pos).xy().raw();
        const auto white_ns = white_pavement_ns.id();
        const auto white_ew = white_pavement_ew.id();
        const auto solid_ns = solid_yellow_pavement_ns.id();
        const auto solid_ew = solid_yellow_pavement_ew.id();
        for (int y = 0; y < SEEY * 2; ++y) {
            for (int x = 0; x < SEEX * 2; ++x) {
                int world_x = x;
                int world_y = y;
                coord_rotate_cw(world_x, world_y, rot);
                const auto p = point_omt_ms(x, y);
                switch (profile.at({world_x, world_y}, origin)) {
                    case road_profile::surface::roadside:
                        break;
                    case road_profile::surface::pavement:
                        m->ter_set(p, t_pavement);
                        break;
                    case road_profile::surface::yellow:
                        m->ter_set(p, t_pavement_y);
                        break;
                    case road_profile::surface::solid_ns:
                        m->ter_set(p, solid_ns);
                        break;
                    case road_profile::surface::solid_ew:
                        m->ter_set(p, solid_ew);
                        break;
                    case road_profile::surface::solid_ne:
                        m->ter_set(p, solid_yellow_pavement_ne.id());
                        break;
                    case road_profile::surface::solid_es:
                        m->ter_set(p, solid_yellow_pavement_es.id());
                        break;
                    case road_profile::surface::solid_sw:
                        m->ter_set(p, solid_yellow_pavement_sw.id());
                        break;
                    case road_profile::surface::solid_wn:
                        m->ter_set(p, solid_yellow_pavement_wn.id());
                        break;
                    case road_profile::surface::white_ns:
                        m->ter_set(p, white_ns);
                        break;
                    case road_profile::surface::white_ew:
                        m->ter_set(p, white_ew);
                        break;
                }
            }
        }
    };
    if (rural) {
        draw_profile();
    } else if (urban && square_corner) {
        fill_background(m, t_sidewalk);
        draw_profile();
    } else if (square_corner) {
        constexpr int roadside = 4;
        constexpr int east_edge = SEEX * 2 - 1;
        for (int y = 0; y < SEEY * 2; ++y) {
            for (int x = 0; x <= east_edge; ++x) {
                const bool outside = x < roadside || y >= SEEY * 2 - roadside;
                const bool inside = x > east_edge - roadside && y < roadside;
                const bool center_x = x == SEEX - 1 || x == SEEX;
                const bool center_y = y == SEEY - 1 || y == SEEY;
                const bool marked =
                    (center_x && center_y) || (center_x && y < SEEY - 1 && (y + rot / 2) % 4 != 0)
                    || (center_y && x > SEEX && (east_edge - x + (rot + 1) / 2 % 2) % 4 != 0);
                m->ter_set(
                    point_omt_ms(x, y),
                    outside || inside ? t_sidewalk
                    : marked          ? t_pavement_y
                                      : t_pavement);
            }
        }
    } else if (corner) {
        // diagonal roads get drawn differently from all other types
        // draw sidewalks if a S/SW/W neighbor has_sidewalk
        if (sidewalks_neswx[4] || sidewalks_neswx[5] || sidewalks_neswx[6]) {
            for (int y = 0; y < SEEY * 2; y++) {
                for (int x = 0; x < SEEX * 2; x++) {
                    if (x > y - 4 && (x < 4 || y > SEEY * 2 - 5 || y >= x)) {
                        m->ter_set(point_omt_ms(x, y), t_sidewalk);
                    }
                }
                // Match the curb at a seam with a settlement corner without replacing this curve.
                for (int dir = 0; dir < 2; ++dir) {
                    if (!square_neighbors[dir]) { continue; }
                    for (int x = 0; x < SEEX * 2; ++x) {
                        int edge_x = x;
                        int edge_y = 0;
                        coord_rotate_cw(edge_x, edge_y, dir);
                        const auto p = point_omt_ms(edge_x, edge_y);
                        if (x < 4 || x >= SEEX * 2 - 4) {
                            m->ter_set(p, t_sidewalk);
                        } else if (m->ter(p) != t_pavement_y) {
                            m->ter_set(p, t_pavement);
                        }
                    }
                }
            }
        }
        // draw diagonal road
        for (int y = 0; y < SEEY * 2; y++) {
            for (int x = 0; x < SEEX * 2; x++) {
                if (x > y && // definitely only draw in the upper right half of the map
                    ((x > 3 && y < (SEEY * 2 - 4)) ||   // middle, for both corners and diagonals
                     (x < 4 && curvedir_nesw[0] < 0) || // diagonal heading northwest
                     (y > (SEEY * 2 - 5) && curvedir_nesw[1] > 0))) { // diagonal heading southeast
                    if ((x + rot / 2) % 4
                        && (x - y == SEEX - 1 + (1 - (rot / 2))
                            || x - y == SEEX + (1 - (rot / 2)))) {
                        m->ter_set(point_omt_ms(x, y), t_pavement_y);
                    } else {
                        m->ter_set(point_omt_ms(x, y), t_pavement);
                    }
                }
            }
        }
    } else { // normal road drawing
        if (urban_junction && plaza_dir < 0) { fill_background(m, t_sidewalk); }
        bool cul_de_sac = false;
        // dead ends become cul de sacs, 1/3 of the time, if a neighbor has_sidewalk
        if (num_dirs == 1 && one_in(3) && neighbor_sidewalks) {
            cul_de_sac = true;
            fill_background(m, t_sidewalk);
        }

        // draw normal sidewalks
        for (int dir = 0; dir < 4; dir++) {
            if (roads_nesw[dir]) {
                const bool arterial =
                    urban
                    && profile.edges[(dir + rot) % 4].kind == road_network::road_class::arterial;
                // sidewalk west of north road, etc
                if (arterial || square_neighbors[dir] || sidewalks_neswx[(dir + 3) % 4]
                    || sidewalks_neswx[(dir + 3) % 4 + 4] || sidewalks_neswx[dir]) {
                    int x1 = 0;
                    int y1 = 0;
                    int x2 = 3;
                    int y2 = SEEY - 1 + dead_end_extension;
                    coord_rotate_cw(x1, y1, dir);
                    coord_rotate_cw(x2, y2, dir);
                    square(m, t_sidewalk, point_omt_ms(x1, y1), point_omt_ms(x2, y2));
                }
                // sidewalk east of north road, etc
                if (arterial || square_neighbors[dir] || sidewalks_neswx[(dir + 1) % 4]
                    || sidewalks_neswx[dir + 4] || sidewalks_neswx[dir]) {
                    int x1 = SEEX * 2 - 5;
                    int y1 = 0;
                    int x2 = SEEX * 2 - 1;
                    int y2 = SEEY - 1 + dead_end_extension;
                    coord_rotate_cw(x1, y1, dir);
                    coord_rotate_cw(x2, y2, dir);
                    square(m, t_sidewalk, point_omt_ms(x1, y1), point_omt_ms(x2, y2));
                }
            }
        }

        // draw dead end sidewalk
        if (dead_end_extension > 0 && sidewalks_neswx[2]) {
            square(m, t_sidewalk, point_omt_ms(0, SEEY + dead_end_extension),
                   point_omt_ms(SEEX * 2 - 1, SEEY + dead_end_extension + 4));
        }

        if (urban) {
            draw_profile();
        } else {
            // Draw the legacy pavement, including approaches to diagonal neighbors.
            for (int dir = 0; dir < 4; dir++) {
                if (roads_nesw[dir]) {
                    int x1 = 4;
                    int y1 = 0;
                    int x2 = SEEX * 2 - 1 - 4;
                    int y2 = SEEY - 1 + dead_end_extension;
                    coord_rotate_cw(x1, y1, dir);
                    coord_rotate_cw(x2, y2, dir);
                    square(m, t_pavement, point_omt_ms(x1, y1), point_omt_ms(x2, y2));
                    if (curvedir_nesw[dir] != 0) {
                        for (int x = 1; x < 4; x++) {
                            for (int y = 0; y < x; y++) {
                                int ty = y, tx = (curvedir_nesw[dir] == -1 ? x : SEEX * 2 - 1 - x);
                                coord_rotate_cw(tx, ty, dir);
                                m->ter_set(point_omt_ms(tx, ty), t_pavement);
                            }
                        }
                    }
                }
            }

            // Draw yellow dots on the legacy pavement.
            for (int dir = 0; dir < 4; dir++) {
                if (roads_nesw[dir]) {
                    const int max_y = num_dirs == 4 || (num_dirs == 3 && dir == 0) ? 4 : SEEY;
                    for (int x = SEEX - 1; x <= SEEX; x++) {
                        for (int y = 0; y < max_y; y++) {
                            if ((y + ((dir + rot) / 2 % 2)) % 4) {
                                int xn = x;
                                int yn = y;
                                coord_rotate_cw(xn, yn, dir);
                                m->ter_set(point_omt_ms(xn, yn), t_pavement_y);
                            }
                        }
                    }
                }
            }
        }

        // draw round pavement for cul de sac late, to overdraw the yellow dots
        if (cul_de_sac) { circle(m, t_pavement, double(SEEX) - 0.5, double(SEEY) - 0.5, 11.0); }

        // overwrite part of intersection with rotary/plaza
        if (plaza_dir > -1) {
            if (plaza_dir == 8) {
                // plaza center
                fill_background(m, t_sidewalk);
                // TODO: something interesting here
            } else if (plaza_dir < 4) {
                // plaza side
                square(m, t_pavement, point_omt_ms(0, SEEY - 10),
                       point_omt_ms(SEEX * 2 - 1, SEEY - 1));
                square(m, t_sidewalk, point_omt_ms(0, SEEY - 2),
                       point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1));
                if (one_in(3)) {
                    line(m, t_tree_young, point_omt_ms(1, SEEY), point_omt_ms(SEEX * 2 - 2, SEEY));
                }
                if (one_in(3)) {
                    line_furn(m, f_bench, point_omt_ms(2, SEEY + 2), point_omt_ms(5, SEEY + 2));
                    line_furn(m, f_bench, point_omt_ms(10, SEEY + 2), point_omt_ms(13, SEEY + 2));
                    line_furn(m, f_bench, point_omt_ms(18, SEEY + 2), point_omt_ms(21, SEEY + 2));
                }
            } else { // plaza corner
                circle(m, t_pavement, point_omt_ms(0, SEEY * 2 - 1), 21);
                circle(m, t_sidewalk, point_omt_ms(0, SEEY * 2 - 1), 13);
                if (one_in(3)) {
                    circle(m, t_tree_young, point_omt_ms(0, SEEY * 2 - 1), 11);
                    circle(m, t_sidewalk, point_omt_ms(0, SEEY * 2 - 1), 10);
                }
                if (one_in(3)) { circle(m, t_water_sh, point_omt_ms(4, SEEY * 2 - 5), 3); }
            }
        }
    }

    // spawn some vehicles
    if (profile.is_diagonal()) {
        m->with_vehicle_terrain(is_carriageway, [&] {
            vspawn_id("default_country").obj().apply(*m, "road_diagonal");
        });
    } else if (plaza_dir != 8) {
        vspawn_id(neighbor_sidewalks || square_corner ? "default_city" : "default_country")
            .obj()
            .apply(*m,
                   num_dirs == 4   ? "road_four_way"
                   : num_dirs == 3 ? "road_tee"
                   : num_dirs == 1 ? "road_end"
                   : corner        ? "road_curved"
                                   : "road_straight");
    }

    if (neighbor_sidewalks) {
        // 1 per 10 overmaps
        if (one_in(10000)) { m->add_spawn(mon_zombie_jackson, 1, {SEEX, SEEY}); }
    }

    // add some items
    bool plaza = (plaza_dir > -1);
    m->place_items(item_group_id(plaza ? "trash" : "road"), 5, point_omt_ms::zero(),
                   point_omt_ms(SEEX * 2 - 1, SEEX * 2 - 1), plaza, dat.when());

    // add a manhole if appropriate
    if (dat.terrain_type() == "road_nesw_manhole") {
        m->ter_set(point_omt_ms(rng(6, SEEX * 2 - 6), rng(6, SEEX * 2 - 6)), t_manhole_cover);
    }

    // finally, unrotate the map
    m->rotate(rot);
    if (num_dirs == 2 && !corner) {
        apply_roadside(dat, false, profile);
    } else if (num_dirs == 3 && !urban_junction) {
        apply_roadside(dat, true, profile);
    }
    connect_property_openings(dat, square_corner || urban_junction, profile);
}
///////////////////

void mapgen_subway(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    // start by filling the whole map with grass/dirt/etc
    dat.fill_groundcover();

    // which of the cardinal directions get subway?
    bool subway_nesw[4] = {};
    int num_dirs = terrain_type_to_nesw_array(dat.terrain_type(), subway_nesw);

    // N E S W
    for (int dir = 0; dir < 4; dir++) {
        if (dat.t_nesw[dir]->has_flag(oter_flags::subway_connection) && !subway_nesw[dir]) {
            num_dirs++;
            subway_nesw[dir] = true;
        }
    }

    // which way should our subway curve, based on neighbor subway?
    int curvedir_nesw[4] = {};
    // N E S W
    for (int dir = 0; dir < 4; dir++) {
        if (!subway_nesw[dir]) { continue; }

        if (dat.t_nesw[dir]->get_type_id().str() != "subway"
            && !dat.t_nesw[dir]->has_flag(oter_flags::subway_connection)) {
            continue;
        }
        // n_* contain details about the neighbor being considered
        bool n_subway_nesw[4] = {};
        // TODO: figure out how to call this function without creating a new oter_id object
        int n_num_dirs = terrain_type_to_nesw_array(dat.t_nesw[dir], n_subway_nesw);
        for (int dir = 0; dir < 4; dir++) {
            if (dat.t_nesw[dir]->has_flag(oter_flags::subway_connection) && !n_subway_nesw[dir]) {
                n_num_dirs++;
                n_subway_nesw[dir] = true;
            }
        }
        // if 2-way neighbor has a subway facing us
        if (n_num_dirs == 2 && n_subway_nesw[(dir + 2) % 4]) {
            // curve towards the direction the neighbor turns
            // our subway curves counterclockwise
            if (n_subway_nesw[(dir - 1 + 4) % 4]) { curvedir_nesw[dir]--; }
            // our subway curves clockwise
            if (n_subway_nesw[(dir + 1) % 4]) { curvedir_nesw[dir]++; }
        }
    }

    // calculate how far to rotate the map so we can work with just one orientation
    // also keep track of diagonal subway
    int rot = 0;
    bool diag = false;
    // TODO: reduce amount of logical/conditional constructs here
    switch (num_dirs) {
        case 4:
            // 4-way intersection
            break;
        case 3:
            // tee
            // E/S/W, rotate 180 degrees
            if (!subway_nesw[0]) {
                rot = 2;
                break;
            }
            // N/S/W, rotate 270 degrees
            if (!subway_nesw[1]) {
                rot = 3;
                break;
            }
            // N/E/S, rotate  90 degrees
            if (!subway_nesw[3]) {
                rot = 1;
                break;
            }
            // N/E/W, don't rotate
            break;
        case 2:
            // straight or diagonal
            // E/W, rotate  90 degrees
            if (subway_nesw[1] && subway_nesw[3]) {
                rot = 1;
                break;
            }
            // E/S, rotate  90 degrees
            if (subway_nesw[1] && subway_nesw[2]) {
                rot = 1;
                diag = true;
                break;
            }
            // S/W, rotate 180 degrees
            if (subway_nesw[2] && subway_nesw[3]) {
                rot = 2;
                diag = true;
                break;
            }
            // W/N, rotate 270 degrees
            if (subway_nesw[3] && subway_nesw[0]) {
                rot = 3;
                diag = true;
                break;
            }
            // N/E, don't rotate
            if (subway_nesw[0] && subway_nesw[1]) {
                diag = true;
                break;
            }
            break; // N/S, don't rotate
        case 1:
            // dead end
            // E, rotate  90 degrees
            if (subway_nesw[1]) {
                rot = 1;
                break;
            }
            // S, rotate 180 degrees
            if (subway_nesw[2]) {
                rot = 2;
                break;
            }
            // W, rotate 270 degrees
            if (subway_nesw[3]) {
                rot = 3;
                break;
            }
            // N, don't rotate
            break;
    }

    // rotate the arrays left by rot steps
    nesw_array_rotate<bool>(subway_nesw, 4, rot);
    nesw_array_rotate<int>(curvedir_nesw, 4, rot);

    // now we have only these shapes: '   |   '-   -'-   -|-

    switch (num_dirs) {
        case 4:
            // 4-way intersection
            mapf::formatted_set_simple(
                m, point_omt_ms::zero(),
                "...^X^^^X^....^X^^^X^...\n"
                "..^DX^^DX^....^XD^^XD^..\n"
                ".^D^X^D^X^....^X^D^X^D^.\n"
                "^D^^XD^^X^^^^^^X^^DX^^D^\n"
                "XXXXDXXXXXXXXXXXXXXDXXXX\n"
                "^^^DX^^^X^^^^^^X^^^XD^^^\n"
                "^^D^X^^^X^^^^^^X^^^X^D^^\n"
                "^D^^X^^^X^^^^^^X^^^X^^D^\n"
                "XXXXXXXXXXXXXXXXXXXXXXXX\n"
                "^^^^X^^^X^^^^^^X^^^X^^^^\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "^^^^X^^^X^^^^^^X^^^X^^^^\n"
                "XXXXXXXXXXXXXXXXXXXXXXXX\n"
                "^D^^X^^^X^^^^^^X^^^X^^D^\n"
                "^^D^X^^^X^^^^^^X^^^X^D^^\n"
                "^^^DX^^^X^^^^^^X^^^XD^^^\n"
                "XXXXDXXXXXXXXXXXXXXDXXXX\n"
                "^D^^XD^^X^^^^^^X^^DX^^D^\n"
                ".^D^X^D^X^....^X^D^X^D^.\n"
                "..^DX^^DX^....^XD^^XD^..\n"
                "...^X^^^X^....^X^^^X^...",
                mapf::ter_bind(". # ^ D X", t_rock_floor, t_rock, t_railroad_rubble,
                               t_railroad_track, t_railroad_track),
                mapf::furn_bind(". # ^ D X", f_null, f_null, f_null, f_null, f_null));
            break;
        case 3:
            // tee
            mapf::formatted_set_simple(
                m, point_omt_ms::zero(),
                "..^D^^^D^....^D^^^D^....\n"
                ".^D^^^D^....^D^^^D^.....\n"
                "^D^^^D^....^D^^^D^......\n"
                "D^^^D^^^^^^D^^^D^^^^^^^^\n"
                "XXXDXXXXXXDXXXDXXXXXXXXX\n"
                "^^D^^^^^^D^^^D^^^^^^^^^^\n"
                "^D^^^^^^D^^^D^^^^^^^^^^^\n"
                "D^^^^^^D^^^D^^^^^^^^^^^^\n"
                "XXXXXXDXXXDXXXXXXXXXXXXX\n"
                "^^^^^D^^^D^^^^^^^^^^^^^^\n"
                "...^D^^^D^..............\n"
                "..^D^^^D^...............\n"
                ".^D^^^D^................\n"
                "^D^^^D^.................\n"
                "D^^^D^^^^^|^^|^^|^^|^^|^\n"
                "XXXDXXXXXXxXXxXXxXXxXXxX\n"
                "^^D^^^^^^^|^^|^^|^^|^^|^\n"
                "^D^^^^^^^^|^^|^^|^^|^^|^\n"
                "D^^^^^^^^^|^^|^^|^^|^^|^\n"
                "XXXXXXXXXXxXXxXXxXXxXXxX\n"
                "^^^^^^^^^^|^^|^^|^^|^^|^\n"
                "........................\n"
                "........................\n"
                "........................",
                mapf::ter_bind(
                    ". # ^ | X x D", t_rock_floor, t_rock, t_railroad_rubble, t_railroad_tie,
                    t_railroad_track, t_railroad_track_on_tie, t_railroad_track),
                mapf::furn_bind(
                    ". # ^ | X x D", f_null, f_null, f_null, f_null, f_null, f_null, f_null));
            break;
        case 2:
            // straight or diagonal
            if (diag) { // diagonal subway get drawn differently from all other types
                mapf::formatted_set_simple(
                    m, point_omt_ms::zero(),
                    "...^D^^^D^....^D^^^D^...\n"
                    "....^D^^^D^....^D^^^D^..\n"
                    ".....^D^^^D^....^D^^^D^.\n"
                    "......^D^^^D^....^D^^^D^\n"
                    ".......^D^^^D^....^D^^^D\n"
                    "#.......^D^^^D^....^D^^^\n"
                    "##.......^D^^^D^....^D^^\n"
                    "###.......^D^^^D^....^D^\n"
                    "####.......^D^^^D^....^D\n"
                    "#####.......^D^^^D^....^\n"
                    "######.......^D^^^D^....\n"
                    "#######.......^D^^^D^...\n"
                    "########.......^D^^^D^..\n"
                    "#########.......^D^^^D^.\n"
                    "##########.......^D^^^D^\n"
                    "###########.......^D^^^D\n"
                    "############.......^D^^^\n"
                    "#############.......^D^^\n"
                    "##############.......^D^\n"
                    "###############.......^D\n"
                    "################.......^\n"
                    "#################.......\n"
                    "##################......\n"
                    "###################.....",
                    mapf::ter_bind(
                        ". # ^ D", t_rock_floor, t_rock, t_railroad_rubble, t_railroad_track),
                    mapf::furn_bind(". # ^ D", f_null, f_null, f_null, f_null));
            } else { // normal subway drawing
                mapf::formatted_set_simple(
                    m, point_omt_ms::zero(),
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...^X^^^X^....^X^^^X^...\n"
                    "...-x---x-....-x---x-...\n"
                    "...^X^^^X^....^X^^^X^...",
                    mapf::ter_bind(". # ^ - X x", t_rock_floor, t_rock, t_railroad_rubble,
                                   t_railroad_tie, t_railroad_track, t_railroad_track_on_tie),
                    mapf::furn_bind(". # ^ - X x", f_null, f_null, f_null, f_null, f_null, f_null));
            }
            break;
        case 1:
            // dead end
            mapf::formatted_set_simple(
                m, point_omt_ms::zero(),
                "...^X^^^X^....^D^^^D^...\n"
                "...-x---x-...^DX^^DX^...\n"
                "...^X^^^X^..^D^X^D^X^...\n"
                "...^X^^^X^.^D^^XD^^X^...\n"
                "...^X^^^X^^D^^^D^^^X^...\n"
                "...^X^^^X^D^^^DX^^^X^...\n"
                "...^X^^^XD^^^D^X^^^X^...\n"
                "...^X^^^D^^^D^-x---x-...\n"
                "...^X^^DX^^D^.^X^^^X^...\n"
                "...^X^D^X^D^..^X^^^X^...\n"
                "...^XD^^XD^...-x---x-...\n"
                "...^D^^^D^....^X^^^X^...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...-x---x-....-x---x-...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...-x---x-....-x---x-...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...^X^^^X^....^X^^^X^...\n"
                "...^S^^^S^....^S^^^S^...\n"
                "...^^^^^^^....^^^^^^^...\n"
                "#......................#\n"
                "##....................##\n"
                "########################",
                mapf::ter_bind(
                    ". # S ^ - D X x", t_rock_floor, t_rock, t_buffer_stop, t_railroad_rubble,
                    t_railroad_tie, t_railroad_track, t_railroad_track, t_railroad_track_on_tie),
                mapf::furn_bind(". # S ^ - D X x", f_null, f_null, f_null, f_null, f_null, f_null,
                                f_null, f_null));
            VehicleSpawn::apply(vspawn_id("default_subway_deadend"), *m, "subway");
            break;
    }

    // Add patches of cave moss
    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if (one_in(12) && m->ter(point_omt_ms(i, j)) == t_rock_floor) {
                m->ter_set(point_omt_ms(i, j), t_moss_underground);
                // Some of that moss has mushrooms too.
                if (one_in(15)) { m->furn_set(point_omt_ms(i, j), f_cave_mushrooms); }
            }
        }
    }

    // finally, unrotate the map
    m->rotate(rot);
}

void mapgen_sewer(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;

    bool sewer_nesw[4] = {};
    int num_dirs = terrain_type_to_nesw_array(dat.terrain_type(), sewer_nesw);

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            bool fill = true;
            if (j >= SEEY - 2 && j <= SEEY + 1) {
                if (i <= SEEX - 2) {
                    if (sewer_nesw[3]) { fill = false; }
                } else if (i >= SEEX + 1) {
                    if (sewer_nesw[1]) { fill = false; }
                } else {
                    // Central area, always empty
                    fill = false;
                }
            } else if (i >= SEEX - 2 && i <= SEEX + 1) {
                if (j <= SEEY - 2) {
                    if (sewer_nesw[0]) { fill = false; }
                } else {
                    if (sewer_nesw[2]) { fill = false; }
                }
            }

            m->ter_set(point_omt_ms(i, j), fill ? t_rock : t_sewage);
        }
    }
    m->place_items(item_group_id("sewer"), 4 + (num_dirs * 6), point_omt_ms::zero(),
                   point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1), true, dat.when());
}

void mapgen_highway(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if (i < 3 || i >= SEEX * 2 - 3) {
                m->ter_set(point_omt_ms(i, j), dat.groundcover());
            } else if (i == 3 || i == SEEX * 2 - 4) {
                m->ter_set(point_omt_ms(i, j), t_railing);
            } else {
                if ((i == SEEX - 1 || i == SEEX) && j % 4 != 0) {
                    m->ter_set(point_omt_ms(i, j), t_pavement_y);
                } else {
                    m->ter_set(point_omt_ms(i, j), t_pavement);
                }
            }
        }
    }

    // spawn regular road out of fuel vehicles
    VehicleSpawn::apply(vspawn_id("default_highway"), *m, "highway");

    if (dat.terrain_type() == "hiway_ew") { m->rotate(1); }
    m->place_items(item_group_id("road"), 8, point_omt_ms::zero(),
                   point_omt_ms(SEEX * 2 - 1, SEEX * 2 - 1), false, dat.when());
}

// mapgen_railroad
// TODO: Refactor and combine with other similiar functions (e.g. road).
void mapgen_railroad(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    // start by filling the whole map with grass/dirt/etc
    dat.fill_groundcover();
    // which of the cardinal directions get railroads?
    bool railroads_nesw[4] = {};
    int num_dirs = terrain_type_to_nesw_array(dat.terrain_type(), railroads_nesw);
    // which way should our railroads curve, based on neighbor railroads?
    int curvedir_nesw[4] = {};
    for (int dir = 0; dir < 4; dir++) { // N E S W
        if (!railroads_nesw[dir] || dat.t_nesw[dir]->get_type_id().str() != "railroad") {
            continue;
        }
        // n_* contain details about the neighbor being considered
        bool n_railroads_nesw[4] = {};
        // TODO: figure out how to call this function without creating a new oter_id object
        int n_num_dirs = terrain_type_to_nesw_array(dat.t_nesw[dir], n_railroads_nesw);
        // if 2-way neighbor has a railroad facing us
        if (n_num_dirs == 2 && n_railroads_nesw[(dir + 2) % 4]) {
            // curve towards the direction the neighbor turns
            if (n_railroads_nesw[(dir - 1 + 4) % 4]) {
                curvedir_nesw[dir]--; // our railroad curves counterclockwise
            }
            if (n_railroads_nesw[(dir + 1) % 4]) {
                curvedir_nesw[dir]++; // our railroad curves clockwise
            }
        }
    }
    // calculate how far to rotate the map so we can work with just one orientation
    // also keep track of diagonal railroads
    int rot = 0;
    bool diag = false;
    // TODO: reduce amount of logical/conditional constructs here
    switch (num_dirs) {
        case 4:
            // 4-way intersection
            break;
        case 3:
            // tee
            if (!railroads_nesw[0]) {
                rot = 2; // E/S/W, rotate 180 degrees
                break;
            }
            if (!railroads_nesw[1]) {
                rot = 3; // N/S/W, rotate 270 degrees
                break;
            }
            if (!railroads_nesw[3]) {
                rot = 1; // N/E/S, rotate  90 degrees
                break;
            }
            break; // N/E/W, don't rotate
        case 2:
            // straight or diagonal
            if (railroads_nesw[1] && railroads_nesw[3]) {
                rot = 1; // E/W, rotate  90 degrees
                break;
            }
            if (railroads_nesw[1] && railroads_nesw[2]) {
                rot = 1; // E/S, rotate  90 degrees
                diag = true;
                break;
            }
            if (railroads_nesw[2] && railroads_nesw[3]) {
                rot = 2; // S/W, rotate 180 degrees
                diag = true;
                break;
            }
            if (railroads_nesw[3] && railroads_nesw[0]) {
                rot = 3; // W/N, rotate 270 degrees
                diag = true;
                break;
            }
            // N/E, don't rotate
            if (railroads_nesw[0] && railroads_nesw[1]) {
                diag = true;
                break;
            }
            // N/S, don't rotate
            break;
        case 1:
            // dead end
            // E, rotate  90 degrees
            if (railroads_nesw[1]) {
                rot = 1;
                break;
            }
            // S, rotate 180 degrees
            if (railroads_nesw[2]) {
                rot = 2;
                break;
            }
            // W, rotate 270 degrees
            if (railroads_nesw[3]) {

                rot = 3;
                break;
            }
            // N, don't rotate
            break;
    }
    // rotate the arrays left by rot steps
    nesw_array_rotate<bool>(railroads_nesw, 4, rot);
    nesw_array_rotate<int>(curvedir_nesw, 4, rot);
    // now we have only these shapes: '   |   '-   -'-   -|-
    switch (num_dirs) {
        case 4:
            // 4-way intersection
            mapf::formatted_set_simple(
                m, point_omt_ms::zero(),
                ".DD^^DD^........^DD^^DD.\n"
                "DD^^DD^..........^DD^^DD\n"
                "D^^DD^............^DD^^D\n"
                "^^DD^..............^DD^^\n"
                "^DD^................^DD^\n"
                "DD^..................^DD\n"
                "D^....................^D\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "D^....................^D\n"
                "DD^..................^DD\n"
                "^DD^................^DD^\n"
                "^^DD^..............^DD^^\n"
                "D^^DD^............^DD^^D\n"
                "DD^^DD^..........^DD^^DD\n"
                ".DD^^DD^........^DD^^DD.",
                mapf::ter_bind(". ^ D", t_dirt, t_railroad_rubble, t_railroad_track),
                mapf::furn_bind(". ^ D", f_null, f_null, f_null));
            break;
        case 3:
            // tee
            mapf::formatted_set_simple(
                m, point_omt_ms::zero(),
                ".DD^^DD^........^DD^^DD.\n"
                "DD^^DD^..........^DD^^DD\n"
                "D^^DD^............^DD^^D\n"
                "^^DD^..............^DD^^\n"
                "^DD^................^DD^\n"
                "DD^..................^DD\n"
                "D^....................^D\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "^|^^|^^|^^|^^|^^|^^|^^|^\n"
                "XxXXxXXxXXxXXxXXxXXxXXxX\n"
                "^|^^|^^|^^|^^|^^|^^|^^|^\n"
                "^|^^|^^|^^|^^|^^|^^|^^|^\n"
                "^|^^|^^|^^|^^|^^|^^|^^|^\n"
                "XxXXxXXxXXxXXxXXxXXxXXxX\n"
                "^|^^|^^|^^|^^|^^|^^|^^|^\n"
                "........................",
                mapf::ter_bind(
                    ". ^ | X x / D", t_dirt, t_railroad_rubble, t_railroad_tie, t_railroad_track,
                    t_railroad_track_on_tie, t_railroad_tie, t_railroad_track),
                mapf::furn_bind(
                    ". ^ | X x / D", f_null, f_null, f_null, f_null, f_null, f_null, f_null));
            break;
        case 2:
            // straight or diagonal
            if (diag) {
                // diagonal railroads get drawn differently from all other types
                mapf::formatted_set_simple(
                    m, point_omt_ms::zero(),
                    ".^DD^^DD^.......^DD^^DD^\n"
                    "..^DD^^DD^.......^DD^^DD\n"
                    "...^DD^^DD^.......^DD^^D\n"
                    "....^DD^^DD^.......^DD^^\n"
                    ".....^DD^^DD^.......^DD^\n"
                    "......^DD^^DD^.......^DD\n"
                    ".......^DD^^DD^.......^D\n"
                    "........^DD^^DD^.......^\n"
                    ".........^DD^^DD^.......\n"
                    "..........^DD^^DD^......\n"
                    "...........^DD^^DD^.....\n"
                    "............^DD^^DD^....\n"
                    ".............^DD^^DD^...\n"
                    "..............^DD^^DD^..\n"
                    "...............^DD^^DD^.\n"
                    "................^DD^^DD^\n"
                    ".................^DD^^DD\n"
                    "..................^DD^^D\n"
                    "...................^DD^^\n"
                    "....................^DD^\n"
                    ".....................^DD\n"
                    "......................^D\n"
                    ".......................^\n"
                    "........................",
                    mapf::ter_bind(". ^ D", t_dirt, t_railroad_rubble, t_railroad_track),
                    mapf::furn_bind(". ^ D", f_null, f_null, f_null));
            } else { // normal railroads drawing
                mapf::formatted_set_simple(
                    m, point_omt_ms::zero(),
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".^X^^^X^........^X^^^X^.\n"
                    ".-x---x-........-x---x-.\n"
                    ".^X^^^X^........^X^^^X^.",
                    mapf::ter_bind(". ^ - X x", t_dirt, t_railroad_rubble, t_railroad_tie,
                                   t_railroad_track, t_railroad_track_on_tie),
                    mapf::furn_bind(". ^ - X x", f_null, f_null, f_null, f_null, f_null));
            }
            break;
        case 1:
            // dead end
            mapf::formatted_set_simple(
                m, point_omt_ms::zero(),
                ".^X^^^X^........^X^^^X^.\n"
                ".-x---x-........-x---x-.\n"
                ".^X^^^X^........^X^^^X^.\n"
                ".^X^^^X^........^X^^^X^.\n"
                ".-x---x-........-x---x-.\n"
                ".^X^^^X^........^X^^^X^.\n"
                ".^X^^^X^........^X^^^X^.\n"
                ".-x---x-........-x---x-.\n"
                ".^X^^^X^........^X^^^X^.\n"
                ".^X^^^X^........^X^^^X^.\n"
                ".-x---x-........-x---x-.\n"
                ".^X^^^X^........^X^^^X^.\n"
                ".^S^^^S^........^S^^^S^.\n"
                ".^^^^^^^........^^^^^^^.\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................\n"
                "........................",
                mapf::ter_bind(". ^ S - X x", t_dirt, t_railroad_rubble, t_buffer_stop,
                               t_railroad_tie, t_railroad_track, t_railroad_track_on_tie),
                mapf::furn_bind(". ^ S - X x", f_null, f_null, f_null, f_null, f_null, f_null));
            break;
    }
    // finally, unrotate the map
    m->rotate(rot);
}
///////////////////
void mapgen_railroad_bridge(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    mapf::formatted_set_simple(
        m, point_omt_ms::zero(),
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r^X^^^X^________^X^^^X^r\n"
        "r-x---x-________-x---x-r\n"
        "r^X^^^X^________^X^^^X^r",
        mapf::ter_bind(". _ r ^ - X x", t_dirt, t_concrete, t_railing, t_railroad_rubble,
                       t_railroad_tie, t_railroad_track, t_railroad_track_on_tie),
        mapf::furn_bind(". _ r ^ - X x", f_null, f_null, f_null, f_null, f_null, f_null, f_null));
    m->rotate(static_cast<int>(dat.terrain_type()->get_dir()));
}

void mapgen_river_center(mapgendata& dat) { fill_background(&dat.m, t_water_moving_dp); }

void mapgen_river_curved_not(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    fill_background(m, t_water_moving_dp);
    // this is not_ne, so deep on all sides except ne corner, which is shallow
    // shallow is 20,0, 23,4
    int north_edge = rng(16, 18);
    int east_edge = rng(4, 8);

    for (int x = north_edge; x < SEEX * 2; x++) {
        for (int y = 0; y < east_edge; y++) {
            int circle_edge = ((SEEX * 2 - x) * (SEEX * 2 - x)) + (y * y);
            if (circle_edge <= 8) {
                m->ter_set(point_omt_ms(x, y), grass_or_dirt());
            } else if (circle_edge == 9 && one_in(20)) {
                m->ter_set(point_omt_ms(x, y), clay_or_sand());
            } else if (circle_edge <= 36) {
                m->ter_set(point_omt_ms(x, y), t_water_moving_sh);
            }
        }
    }

    if (dat.terrain_type() == "river_c_not_se") { m->rotate(1); }
    if (dat.terrain_type() == "river_c_not_sw") { m->rotate(2); }
    if (dat.terrain_type() == "river_c_not_nw") { m->rotate(3); }
}

void mapgen_river_straight(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    fill_background(m, t_water_moving_dp);

    for (int x = 0; x < SEEX * 2; x++) {
        int ground_edge = rng(1, 3);
        int shallow_edge = rng(4, 6);
        line(m, grass_or_dirt(), point_omt_ms(x, 0), point_omt_ms(x, ground_edge));
        if (one_in(20)) { m->ter_set(point_omt_ms(x, ++ground_edge), clay_or_sand()); }
        line(m, t_water_moving_sh, point_omt_ms(x, ++ground_edge), point_omt_ms(x, shallow_edge));
    }

    if (dat.terrain_type() == "river_east") { m->rotate(1); }
    if (dat.terrain_type() == "river_south") { m->rotate(2); }
    if (dat.terrain_type() == "river_west") { m->rotate(3); }
}

void mapgen_river_curved(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    fill_background(m, t_water_moving_dp);
    // NE corner deep, other corners are shallow.  do 2 passes: one x, one y
    for (int x = 0; x < SEEX * 2; x++) {
        int ground_edge = rng(1, 3);
        int shallow_edge = rng(4, 6);
        line(m, grass_or_dirt(), point_omt_ms(x, 0), point_omt_ms(x, ground_edge));
        if (one_in(20)) { m->ter_set(point_omt_ms(x, ++ground_edge), clay_or_sand()); }
        line(m, t_water_moving_sh, point_omt_ms(x, ++ground_edge), point_omt_ms(x, shallow_edge));
    }
    for (int y = 0; y < SEEY * 2; y++) {
        int ground_edge = rng(19, 21);
        int shallow_edge = rng(16, 18);
        line(m, grass_or_dirt(), point_omt_ms(ground_edge, y), point_omt_ms(SEEX * 2 - 1, y));
        if (one_in(20)) { m->ter_set(point_omt_ms(--ground_edge, y), clay_or_sand()); }
        line(m, t_water_moving_sh, point_omt_ms(shallow_edge, y), point_omt_ms(--ground_edge, y));
    }

    if (dat.terrain_type() == "river_se") { m->rotate(1); }
    if (dat.terrain_type() == "river_sw") { m->rotate(2); }
    if (dat.terrain_type() == "river_nw") { m->rotate(3); }
}

void mapgen_river_shore(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    fill_background(m, t_water_moving_dp);

    bool ground_neswx[8] = {};
    // N E S W NE SE SW NW
    for (int dir = 0; dir < 8; dir++) {
        ground_neswx[dir] = !(
            dat.t_nesw[dir]->is_river() || dat.t_nesw[dir]->is_lake()
            || dat.t_nesw[dir]->is_lake_shore());
    }

    // Draw shores on sides
    for (int dir = 0; dir < 4; dir++) {
        if (ground_neswx[dir]) {
            m->rotate(4 - dir);
            for (int x = 0; x < SEEX * 2; x++) {
                int ground_edge = rng(1, 3);
                int shallow_edge = rng(4, 6);
                line(m, grass_or_dirt(), point_omt_ms(x, 0), point_omt_ms(x, ground_edge));
                if (one_in(20)) { m->ter_set(point_omt_ms(x, ++ground_edge), clay_or_sand()); }
                line(m, t_water_moving_sh, point_omt_ms(x, ++ground_edge),
                     point_omt_ms(x, shallow_edge));
            }
            m->rotate(dir);
        }
    }

    // Bite corner, unless there's a shore already
    for (int dir = 0; dir < 4; dir++) {
        if (ground_neswx[dir + 4] && !ground_neswx[dir] && !ground_neswx[(dir + 1) % 4]) {
            m->rotate(4 - dir);
            int north_edge = rng(16, 18);
            int east_edge = rng(4, 8);
            for (int x = north_edge; x < SEEX * 2; x++) {
                for (int y = 0; y < east_edge; y++) {
                    int circle_edge = ((SEEX * 2 - x) * (SEEX * 2 - x)) + (y * y);
                    if (circle_edge <= 8) {
                        m->ter_set(point_omt_ms(x, y), grass_or_dirt());
                    } else if (circle_edge == 9 && one_in(20)) {
                        m->ter_set(point_omt_ms(x, y), clay_or_sand());
                    } else if (circle_edge <= 36) {
                        m->ter_set(point_omt_ms(x, y), t_water_moving_sh);
                    }
                }
            }
            m->rotate(dir);
        }
    }
}

void mapgen_parking_lot(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if ((j == 5 || j == 9 || j == 13 || j == 17 || j == 21)
                && ((i > 1 && i < 8) || (i > 14 && i < SEEX * 2 - 2))) {
                m->ter_set(point_omt_ms(i, j), t_pavement_y);
            } else if ((j < 2 && i > 7 && i < 17)
                       || (j >= 2 && j < SEEY * 2 - 2 && i > 1 && i < SEEX * 2 - 2)) {
                m->ter_set(point_omt_ms(i, j), t_pavement);
            } else {
                m->ter_set(point_omt_ms(i, j), dat.groundcover());
            }
        }
    }

    VehicleSpawn::apply(vspawn_id("default_parkinglot"), *m, "parkinglot");

    m->place_items(item_group_id("road"), 8, point_omt_ms::zero(),
                   point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1), false, dat.when());
    const oter_t& terrain = *dat.terrain_type();
    if (terrain.is_rotatable()) {
        m->rotate(terrain.get_rotation());
        return;
    }

    // Keep the historical neighbor-dependent layout for old parking lot tiles.
    for (int i = 1; i < 4; i++) {
        const std::string& id = dat.t_nesw[i].id().str();
        if (id.size() > 5 && id.starts_with("road_")) { m->rotate(i); }
    }
}

void mapgen_cavern(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;

    // FIXME: don't look at me like that, this was messed up before I touched it :P - AD
    for (int i = 0; i < 4; i++) {
        dat.set_dir(
            i,
            (dat.t_nesw[i] == "cavern" || dat.t_nesw[i] == "subway_ns"
                     || dat.t_nesw[i] == "subway_ew"
                 ? 0
                 : 3));
    }
    dat.e_fac = SEEX * 2 - 1 - dat.e_fac;
    dat.s_fac = SEEY * 2 - 1 - dat.s_fac;

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if ((j < dat.n_fac || j > dat.s_fac || i < dat.w_fac || i > dat.e_fac)
                && (!one_in(3) || j == 0 || j == SEEY * 2 - 1 || i == 0 || i == SEEX * 2 - 1)) {
                m->ter_set(point_omt_ms(i, j), t_rock);
            } else {
                m->ter_set(point_omt_ms(i, j), t_rock_floor);
            }
        }
    }

    // Number of pillars
    int rn = rng(0, 2) * rng(0, 3) + rng(0, 1);
    for (int n = 0; n < rn; n++) {
        point_omt_ms p{rng(5, SEEX * 2 - 6), rng(5, SEEY * 2 - 6)};
        for (int i = p.x() - 1; i <= p.x() + 1; i++) {
            for (int j = p.y() - 1; j <= p.y() + 1; j++) { m->ter_set(point_omt_ms(i, j), t_rock); }
        }
    }

    if (connects_to(dat.north(), 2)) {
        for (int i = SEEX - 2; i <= SEEX + 3; i++) {
            for (int j = 0; j <= SEEY; j++) { m->ter_set(point_omt_ms(i, j), t_rock_floor); }
        }
    }
    if (connects_to(dat.east(), 3)) {
        for (int i = SEEX; i <= SEEX * 2 - 1; i++) {
            for (int j = SEEY - 2; j <= SEEY + 3; j++) {
                m->ter_set(point_omt_ms(i, j), t_rock_floor);
            }
        }
    }
    if (connects_to(dat.south(), 0)) {
        for (int i = SEEX - 2; i <= SEEX + 3; i++) {
            for (int j = SEEY; j <= SEEY * 2 - 1; j++) {
                m->ter_set(point_omt_ms(i, j), t_rock_floor);
            }
        }
    }
    if (connects_to(dat.west(), 1)) {
        for (int i = 0; i <= SEEX; i++) {
            for (int j = SEEY - 2; j <= SEEY + 3; j++) {
                m->ter_set(point_omt_ms(i, j), t_rock_floor);
            }
        }
    }
    m->place_items(item_group_id("cavern"), 60, point_omt_ms::zero(),
                   point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1), false, dat.when());
    if (one_in(6)) { // Miner remains
        point_omt_ms p2;
        do {
            p2.x() = rng(0, SEEX * 2 - 1);
            p2.y() = rng(0, SEEY * 2 - 1);
        } while (m->impassable(p2));
        if (!one_in(3)) { m->spawn_item(p2, itype_jackhammer); }
        if (one_in(3)) { m->spawn_item(p2, itype_mask_dust); }
        if (one_in(2)) { m->spawn_item(p2, itype_hat_hard); }
        while (!one_in(3)) {
            for (int i = 0; i < 3; ++i) {
                m->put_items_from_loc(item_group_id("cannedfood"), p2, dat.when());
            }
        }
    }
}

void mapgen_rock_partial(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    fill_background(m, t_rock);
    for (int i = 0; i < 4; i++) {
        if (dat.t_nesw[i] == "cavern" || dat.t_nesw[i] == "slimepit"
            || dat.t_nesw[i] == "slimepit_down") {
            dat.dir(i) = 6;
        } else {
            dat.dir(i) = 0;
        }
    }

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if (rng(0, dat.n_fac) > j || rng(0, dat.s_fac) > SEEY * 2 - 1 - j
                || rng(0, dat.w_fac) > i || rng(0, dat.e_fac) > SEEX * 2 - 1 - i) {
                m->ter_set(point_omt_ms(i, j), t_rock_floor);
            }
        }
    }
}

void mapgen_rock(mapgendata& dat) { fill_background(&dat.m, t_rock); }

void mapgen_open_air(mapgendata& dat) { fill_background(&dat.m, t_open_air); }

void mapgen_pd_border(mapgendata& dat) { fill_background(&dat.m, ter_id("t_pd_border")); }

void mapgen_rift(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;

    if (dat.north() != "rift" && dat.north() != "hellmouth") {
        if (connects_to(dat.north(), 2)) {
            dat.n_fac = rng(-6, -2);
        } else {
            dat.n_fac = rng(2, 6);
        }
    }
    if (dat.east() != "rift" && dat.east() != "hellmouth") {
        if (connects_to(dat.east(), 3)) {
            dat.e_fac = rng(-6, -2);
        } else {
            dat.e_fac = rng(2, 6);
        }
    }
    if (dat.south() != "rift" && dat.south() != "hellmouth") {
        if (connects_to(dat.south(), 0)) {
            dat.s_fac = rng(-6, -2);
        } else {
            dat.s_fac = rng(2, 6);
        }
    }
    if (dat.west() != "rift" && dat.west() != "hellmouth") {
        if (connects_to(dat.west(), 1)) {
            dat.w_fac = rng(-6, -2);
        } else {
            dat.w_fac = rng(2, 6);
        }
    }
    // Negative *_fac values indicate rock floor connection, otherwise solid rock
    // Of course, if we connect to a rift, *_fac = 0, and thus lava extends all the
    //  way.
    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if ((dat.n_fac < 0 && j < dat.n_fac * -1)
                || (dat.s_fac < 0 && j >= SEEY * 2 - dat.s_fac)
                || (dat.w_fac < 0 && i < dat.w_fac * -1)
                || (dat.e_fac < 0 && i >= SEEX * 2 - dat.e_fac)) {
                m->ter_set(point_omt_ms(i, j), t_rock_floor);
            } else if (j < dat.n_fac || j >= SEEY * 2 - dat.s_fac || i < dat.w_fac
                       || i >= SEEX * 2 - dat.e_fac) {
                m->ter_set(point_omt_ms(i, j), t_rock);
            } else {
                m->ter_set(point_omt_ms(i, j), t_lava);
            }
        }
    }
}

void mapgen_hellmouth(mapgendata& dat) {
    mapgen_constructor* const m = &dat.m;
    // what is this, doom?
    // .. seriously, though...
    for (int i = 0; i < 4; i++) {
        if (dat.t_nesw[i] != "rift" && dat.t_nesw[i] != "hellmouth") { dat.dir(i) = 6; }
    }

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if (j < dat.n_fac || j >= SEEY * 2 - dat.s_fac || i < dat.w_fac
                || i >= SEEX * 2 - dat.e_fac
                || (i >= 6 && i < SEEX * 2 - 6 && j >= 6 && j < SEEY * 2 - 6)) {
                m->ter_set(point_omt_ms(i, j), t_rock_floor);
            } else {
                m->ter_set(point_omt_ms(i, j), t_lava);
            }
            if (i >= SEEX - 1 && i <= SEEX && j >= SEEY - 1 && j <= SEEY) {
                m->ter_set(point_omt_ms(i, j), t_slope_down);
            }
        }
    }
    switch (rng(0, 4)) { // Randomly chosen "altar" design
        case 0:
            for (int i = 7; i <= 16; i += 3) {
                m->ter_set(point_omt_ms(i, 6), t_rock);
                m->ter_set(point_omt_ms(i, 17), t_rock);
                m->ter_set(point_omt_ms(6, i), t_rock);
                m->ter_set(point_omt_ms(17, i), t_rock);
                if (i > 7 && i < 16) {
                    m->ter_set(point_omt_ms(i, 10), t_rock);
                    m->ter_set(point_omt_ms(i, 13), t_rock);
                } else {
                    m->ter_set(point_omt_ms(i - 1, 6), t_rock);
                    m->ter_set(point_omt_ms(i - 1, 10), t_rock);
                    m->ter_set(point_omt_ms(i - 1, 13), t_rock);
                    m->ter_set(point_omt_ms(i - 1, 17), t_rock);
                }
            }
            break;
        case 1:
            for (int i = 6; i < 11; i++) {
                m->ter_set(point_omt_ms(i, i), t_lava);
                m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, i), t_lava);
                m->ter_set(point_omt_ms(i, SEEY * 2 - 1 - i), t_lava);
                m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, SEEY * 2 - 1 - i), t_lava);
                if (i < 10) {
                    m->ter_set(point_omt_ms(i + 1, i), t_lava);
                    m->ter_set(point_omt_ms(SEEX * 2 - i, i), t_lava);
                    m->ter_set(point_omt_ms(i + 1, SEEY * 2 - 1 - i), t_lava);
                    m->ter_set(point_omt_ms(SEEX * 2 - i, SEEY * 2 - 1 - i), t_lava);

                    m->ter_set(point_omt_ms(i, i + 1), t_lava);
                    m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, i + 1), t_lava);
                    m->ter_set(point_omt_ms(i, SEEY * 2 - i), t_lava);
                    m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, SEEY * 2 - i), t_lava);
                }
                if (i < 9) {
                    m->ter_set(point_omt_ms(i + 2, i), t_rock);
                    m->ter_set(point_omt_ms(SEEX * 2 - i + 1, i), t_rock);
                    m->ter_set(point_omt_ms(i + 2, SEEY * 2 - 1 - i), t_rock);
                    m->ter_set(point_omt_ms(SEEX * 2 - i + 1, SEEY * 2 - 1 - i), t_rock);

                    m->ter_set(point_omt_ms(i, i + 2), t_rock);
                    m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, i + 2), t_rock);
                    m->ter_set(point_omt_ms(i, SEEY * 2 - i + 1), t_rock);
                    m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, SEEY * 2 - i + 1), t_rock);
                }
            }
            break;
        case 2:
            for (int i = 7; i < 17; i++) {
                m->ter_set(point_omt_ms(i, 6), t_rock);
                m->ter_set(point_omt_ms(6, i), t_rock);
                m->ter_set(point_omt_ms(i, 17), t_rock);
                m->ter_set(point_omt_ms(17, i), t_rock);
                if (i != 7 && i != 16 && i != 11 && i != 12) {
                    m->ter_set(point_omt_ms(i, 8), t_rock);
                    m->ter_set(point_omt_ms(8, i), t_rock);
                    m->ter_set(point_omt_ms(i, 15), t_rock);
                    m->ter_set(point_omt_ms(15, i), t_rock);
                }
                if (i == 11 || i == 12) {
                    m->ter_set(point_omt_ms(i, 10), t_rock);
                    m->ter_set(point_omt_ms(10, i), t_rock);
                    m->ter_set(point_omt_ms(i, 13), t_rock);
                    m->ter_set(point_omt_ms(13, i), t_rock);
                }
            }
            break;
        case 3:
            for (int i = 6; i < 11; i++) {
                for (int j = 6; j < 11; j++) {
                    m->ter_set(point_omt_ms(i, j), t_lava);
                    m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, j), t_lava);
                    m->ter_set(point_omt_ms(i, SEEY * 2 - 1 - j), t_lava);
                    m->ter_set(point_omt_ms(SEEX * 2 - 1 - i, SEEY * 2 - 1 - j), t_lava);
                }
            }
            break;
    }
}

void mapgen_forest(mapgendata& dat) {
    const auto& biomes = get_mapgen_settings().forest_composition.biomes;
    mapgen_constructor* const m = &dat.m;
    // Adjacency factor is basically used to weight the frequency of a feature
    // being placed by the relative sparseness of the current terrain to its
    // neighbors. For example, a forest_thick surrounded by forest_thick on
    // all sides can be much more dense than a forest_water surrounded by
    // fields on all sides. It's a little magic-number-y but somewhat replicates
    // the behavior of the previous forest mapgen when fading forest terrains
    // into each other and non-forest terrains.

    const auto get_sparseness_adjacency_factor = [&biomes](const oter_id& ot) {
        const auto biome = biomes.find(ot);
        if (biome == biomes.end()) {
            // If there is no defined biome for this oter, use 0. It's possible
            // to specify biomes in the forest composition settings that are not
            // rendered by this forest map gen method, in order to control
            // how terrains are blended together (e.g. specify roads with an equal
            // sparsness adjacency factor to forests so that forests don't fade out
            // as they transition to roads.
            return 0;
        }
        return biome->second.sparseness_adjacency_factor;
    };

    const auto fill_adjacency_factor = [&dat, &get_sparseness_adjacency_factor](int self_factor) {
        dat.fill(self_factor);
        for (int i = 0; i < 4; i++) {
            dat.dir(i) += get_sparseness_adjacency_factor(dat.t_nesw[i]);
        }
    };

    const ter_furn_id no_ter_furn = ter_furn_id();

    const auto get_feature_for_neighbor =
        [&dat, &no_ter_furn](
            const std::map<oter_id, ter_furn_id>& biome_features, const om_direction::type dir) {
            const oter_id dir_ot = dat.neighbor_at(dir);
            const auto feature = biome_features.find(dir_ot);
            if (feature == biome_features.end()) {
                // If we have no biome for this neighbor, then we just return any empty feature.
                // As with the sparseness adjacency factor, it's possible to define non-forest
                // biomes in the shared settings so that they provide neighbor features
                // here for blending purposes (e.g. define dirt terrain for roads so that the
                // ground fades from forest ground cover to dirt as blends with roads.
                return no_ter_furn;
            }
            return feature->second;
        };

    // The max sparseness is calculated across all the possible biomes, not just the adjacent ones.
    const auto get_max_sparseness_adjacency_factor = [&biomes]() {
        if (biomes.empty()) { return 0; }
        std::vector<int> factors;
        factors.reserve(biomes.size());
        for (auto& b : biomes) { factors.push_back(b.second.sparseness_adjacency_factor); }
        return *std::ranges::max_element(factors);
    };

    // Get the sparesness factor for this terrain, and fill it.
    const int factor = get_sparseness_adjacency_factor(dat.terrain_type());
    fill_adjacency_factor(factor);

    const int max_factor = get_max_sparseness_adjacency_factor();

    // Our margins for blending divide the overmap terrain into nine sections.
    static constexpr int margin_x = SEEX * 2 / 3;
    static constexpr int margin_y = SEEY * 2 / 3;

    const auto get_blended_feature =
        [&no_ter_furn, &max_factor, &factor, &get_feature_for_neighbor, &biomes,
         &dat](const point_omt_ms& p) {
            // Pick one random feature from each biome according to the biome defs and save it into
            // a lookup. We'll blend these features together below based on the current and adjacent
            // terrains.
            std::map<oter_id, ter_furn_id> biome_features;
            for (auto& b : biomes) { biome_features[b.first] = b.second.pick(); }

            // Get a feature for ourself and each of the adjacent overmap terrains.
            const ter_furn_id east_feature =
                get_feature_for_neighbor(biome_features, om_direction::type::east);
            const ter_furn_id west_feature =
                get_feature_for_neighbor(biome_features, om_direction::type::west);
            const ter_furn_id north_feature =
                get_feature_for_neighbor(biome_features, om_direction::type::north);
            const ter_furn_id south_feature =
                get_feature_for_neighbor(biome_features, om_direction::type::south);
            const ter_furn_id self_feature = biome_features[dat.terrain_type()];

            // We'll use our margins and the four adjacent overmap terrains to pick a blended
            // feature based on the features we picked above and a linear weight as we
            // transition through the margins.
            //
            // (0,0)     NORTH
            //      ---------------
            //      | NW | W | NE |
            //      |----|---|----|
            // WEST | W  |   | E  |  EAST
            //      |----|---|----|
            //      | SW | S | SE |
            //      ---------------
            //           SOUTH      (SEEX * 2, SEEY * 2)

            const int west_weight = std::max(margin_x - p.x(), 0);
            const int east_weight = std::max(p.x() - (SEEX * 2 - margin_x) + 1, 0);
            const int north_weight = std::max(margin_y - p.y(), 0);
            const int south_weight = std::max(p.y() - (SEEY * 2 - margin_y) + 1, 0);

            // We'll build a weighted list of features to pull from at the end.
            weighted_int_list<const ter_furn_id> feature_pool;

            // W sections
            if (p.x() < margin_x) {
                // NW corner - blend N, W, and self
                if (p.y() < margin_y) {
                    feature_pool
                        .add(no_ter_furn, 3 * max_factor - (dat.n_fac + dat.w_fac + factor * 2));
                    feature_pool.add(self_feature, 1);
                    feature_pool.add(west_feature, west_weight);
                    feature_pool.add(north_feature, north_weight);
                }
                // SW corner - blend S, W, and self
                else if (p.y() > SEEY * 2 - margin_y) {
                    feature_pool
                        .add(no_ter_furn, 3 * max_factor - (dat.s_fac + dat.w_fac + factor * 2));
                    feature_pool.add(self_feature, factor);
                    feature_pool.add(west_feature, west_weight);
                    feature_pool.add(south_feature, south_weight);
                }
                // W edge - blend W and self
                else {
                    feature_pool.add(no_ter_furn, 2 * max_factor - (dat.w_fac + factor * 2));
                    feature_pool.add(self_feature, factor);
                    feature_pool.add(west_feature, west_weight);
                }
            }
            // E sections
            else if (p.x() > SEEX * 2 - margin_x) {
                // NE corner - blend N, E, and self
                if (p.y() < margin_y) {
                    feature_pool
                        .add(no_ter_furn, 3 * max_factor - (dat.n_fac + dat.e_fac + factor * 2));
                    feature_pool.add(self_feature, factor);
                    feature_pool.add(east_feature, east_weight);
                    feature_pool.add(north_feature, north_weight);
                }
                // SE corner - blend S, E, and self
                else if (p.y() > SEEY * 2 - margin_y) {
                    feature_pool
                        .add(no_ter_furn, 3 * max_factor - (dat.s_fac + dat.e_fac + factor * 2));
                    feature_pool.add(self_feature, factor);
                    feature_pool.add(east_feature, east_weight);
                    feature_pool.add(south_feature, south_weight);
                }
                // E edge - blend E and self
                else {
                    feature_pool.add(no_ter_furn, 2 * max_factor - (dat.e_fac + factor * 2));
                    feature_pool.add(self_feature, factor);
                    feature_pool.add(east_feature, east_weight);
                }
            }
            // Central sections
            else {
                // N edge - blend N and self
                if (p.y() < margin_y) {
                    feature_pool.add(no_ter_furn, 2 * max_factor - (dat.n_fac + factor * 2));
                    feature_pool.add(self_feature, factor);
                    feature_pool.add(north_feature, north_weight);
                }
                // S edge - blend S, and self
                else if (p.y() > SEEY * 2 - margin_y) {
                    feature_pool.add(no_ter_furn, 2 * max_factor - (dat.s_fac + factor * 2));
                    feature_pool.add(self_feature, factor);
                    feature_pool.add(south_feature, south_weight);
                }
                // center - no blending
                else {
                    feature_pool.add(no_ter_furn, max_factor - factor * 2);
                    feature_pool.add(self_feature, factor);
                }
            }

            // Pick a single feature from the pool we built above and return it.
            const ter_furn_id* feature = feature_pool.pick();
            if (feature == nullptr) {
                return no_ter_furn;
            } else {
                return *feature;
            }
        };

    // Get the current biome def for this terrain.
    const auto current_biome_def_it = biomes.find(dat.terrain_type());

    // If there is no biome def for this terrain, fill in with the default ground cover
    // and bail--nothing more to be done.
    if (current_biome_def_it == biomes.end()) {
        dat.fill_groundcover();
        return;
    }

    const forest_biome current_biome_def = current_biome_def_it->second;

    // If this biome does not define its own groundcover, then fill with the shared ground
    // cover. Otherwise, fill with the biome defs groundcover.
    if (current_biome_def.groundcover.empty()) {
        dat.fill_groundcover();
    } else {
        m->draw_fill_background(current_biome_def.groundcover);
    }

    // There is a chance of placing terrain dependent furniture, e.g. f_cattails on t_water_sh.
    const auto set_terrain_dependent_furniture =
        [&current_biome_def, &m](const ter_id& tid, point_omt_ms p) {
            const auto terrain_dependent_furniture_it =
                current_biome_def.terrain_dependent_furniture.find(tid);
            if (terrain_dependent_furniture_it
                == current_biome_def.terrain_dependent_furniture.end()) {
                // No terrain dependent furnitures for this terrain, so bail.
                return;
            }

            const forest_biome_terrain_dependent_furniture tdf =
                terrain_dependent_furniture_it->second;
            if (tdf.furniture.get_weight() <= 0) {
                // We've got furnitures, but their weight is 0 or less, so bail.
                return;
            }

            if (one_in(tdf.chance)) {
                // Pick a furniture and set it on the map right now.
                const auto fid = tdf.furniture.pick();
                m->furn_set(p, *fid);
            }
        };

    // Loop through each location in this overmap terrain and attempt to place a feature and
    // terrain dependent furniture.
    for (int x = 0; x < SEEX * 2; x++) {
        for (int y = 0; y < SEEY * 2; y++) {
            const point_omt_ms p(x, y);
            const ter_furn_id feature = get_blended_feature(p);
            ter_or_furn_set(m, p, feature);
            set_terrain_dependent_furniture(feature.ter, p);
        }
    }

    // Place items on this terrain as defined in the biome.
    for (int i = 0; i < current_biome_def.item_spawn_iterations; i++) {
        m->place_items(
            current_biome_def.item_group, current_biome_def.item_group_chance, point_omt_ms::zero(),
            point_omt_ms(SEEX * 2 - 1, SEEY * 2 - 1), true, dat.when());
    }
}

void mapgen_forest_trail_straight(mapgendata& dat) {
    const auto& trail = get_mapgen_settings().forest_trail;
    mapgen_constructor* const m = &dat.m;
    mapgendata forest_mapgen_dat(dat, oter_str_id("forest_thick").id());
    mapgen_forest(forest_mapgen_dat);

    const auto center_offset = [&trail]() {
        return rng(-trail.trail_center_variance, trail.trail_center_variance);
    };

    const auto width_offset = [&trail]() {
        return rng(trail.trail_width_offset_min, trail.trail_width_offset_max);
    };

    point_omt_ms center(SEEX + center_offset(), SEEY + center_offset());

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if (i > center.x() - width_offset() && i < center.x() + width_offset()) {
                m->furn_set(point_omt_ms(i, j), f_null);
                m->ter_set(point_omt_ms(i, j), *trail.trail_terrain.pick());
            }
        }
    }

    if (dat.terrain_type() == "forest_trail_ew" || dat.terrain_type() == "forest_trail_end_east"
        || dat.terrain_type() == "forest_trail_end_west") {
        m->rotate(1);
    }

    m->place_items(item_group_id("forest_trail"), 75, center + point_rel_ms(-2, -2),
                   center + point_rel_ms(2, 2), true, dat.when());
}

void mapgen_forest_trail_curved(mapgendata& dat) {
    const auto& trail = get_mapgen_settings().forest_trail;
    mapgen_constructor* const m = &dat.m;
    mapgendata forest_mapgen_dat(dat, oter_str_id("forest_thick").id());
    mapgen_forest(forest_mapgen_dat);

    const auto center_offset = [&trail]() {
        return rng(-trail.trail_center_variance, trail.trail_center_variance);
    };

    const auto width_offset = [&trail]() {
        return rng(trail.trail_width_offset_min, trail.trail_width_offset_max);
    };

    point_omt_ms center(SEEX + center_offset(), SEEY + center_offset());

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if ((i > center.x() - width_offset() && i < center.x() + width_offset()
                 && j < center.y() + width_offset())
                || (j > center.y() - width_offset() && j < center.y() + width_offset()
                    && i > center.x() - width_offset())) {
                m->furn_set(point_omt_ms(i, j), f_null);
                m->ter_set(point_omt_ms(i, j), *trail.trail_terrain.pick());
            }
        }
    }

    if (dat.terrain_type() == "forest_trail_es") { m->rotate(1); }
    if (dat.terrain_type() == "forest_trail_sw") { m->rotate(2); }
    if (dat.terrain_type() == "forest_trail_wn") { m->rotate(3); }

    m->place_items(item_group_id("forest_trail"), 75, center + point_rel_ms(-2, -2),
                   center + point_rel_ms(2, 2), true, dat.when());
}

void mapgen_forest_trail_tee(mapgendata& dat) {
    const auto& trail = get_mapgen_settings().forest_trail;
    mapgen_constructor* const m = &dat.m;
    mapgendata forest_mapgen_dat(dat, oter_str_id("forest_thick").id());
    mapgen_forest(forest_mapgen_dat);

    const auto center_offset = [&trail]() {
        return rng(-trail.trail_center_variance, trail.trail_center_variance);
    };

    const auto width_offset = [&trail]() {
        return rng(trail.trail_width_offset_min, trail.trail_width_offset_max);
    };

    point_omt_ms center(SEEX + center_offset(), SEEY + center_offset());

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if ((i > center.x() - width_offset() && i < center.x() + width_offset())
                || (j > center.y() - width_offset() && j < center.y() + width_offset()
                    && i > center.x() - width_offset())) {
                m->furn_set(point_omt_ms(i, j), f_null);
                m->ter_set(point_omt_ms(i, j), *trail.trail_terrain.pick());
            }
        }
    }

    if (dat.terrain_type() == "forest_trail_esw") { m->rotate(1); }
    if (dat.terrain_type() == "forest_trail_nsw") { m->rotate(2); }
    if (dat.terrain_type() == "forest_trail_new") { m->rotate(3); }

    m->place_items(item_group_id("forest_trail"), 75, center + point(-2, -2), center + point(2, 2),
                   true, dat.when());
}

void mapgen_forest_trail_four_way(mapgendata& dat) {
    const auto& trail = get_mapgen_settings().forest_trail;
    mapgen_constructor* const m = &dat.m;
    mapgendata forest_mapgen_dat(dat, oter_str_id("forest_thick").id());
    mapgen_forest(forest_mapgen_dat);

    const auto center_offset = [&trail]() {
        return rng(-trail.trail_center_variance, trail.trail_center_variance);
    };

    const auto width_offset = [&trail]() {
        return rng(trail.trail_width_offset_min, trail.trail_width_offset_max);
    };

    point_omt_ms center(SEEX + center_offset(), SEEY + center_offset());

    for (int i = 0; i < SEEX * 2; i++) {
        for (int j = 0; j < SEEY * 2; j++) {
            if ((i > center.x() - width_offset() && i < center.x() + width_offset())
                || (j > center.y() - width_offset() && j < center.y() + width_offset())) {
                m->furn_set(point_omt_ms(i, j), f_null);
                m->ter_set(point_omt_ms(i, j), *trail.trail_terrain.pick());
            }
        }
    }

    m->place_items(item_group_id("forest_trail"), 75, center + point(-2, -2), center + point(2, 2),
                   true, dat.when());
}

void mapgen_lake_shore(mapgendata& dat) {
    const auto& lake = get_mapgen_settings().overmap_lake;
    mapgen_constructor* const m = &dat.m;
    // Our lake shores may "extend" adjacent terrain, if the adjacent types are defined as being
    // extendable in our regional settings. What this effectively means is that if the lake shore is
    // adjacent to one of these, e.g. a forest, then rather than the lake shore simply having the
    // shared default groundcover for the land parts of the terrain, instead we run the mapgen
    // for this location as if it were the adjacent terrain, and then carve our water out of it as
    // per usual. I think it looks a lot nicer, e.g. in the case of a forest, to have the trees and
    // ground clutter of the forest abutting the water rather than simply some empty ground.

    // To accomplish this extension, we simply count up the adjacent terrains that are in the
    // defined extendable terrain setting, choose the most common one, and then run its mapgen.
    bool did_extend_adjacent_terrain = false;
    if (!lake.shore_extendable_overmap_terrain.empty()) {
        std::map<oter_id, int> adjacent_type_count;
        for (oter_id& adjacent : dat.t_nesw) {
            // Define the terrain we'll look for a match on.
            oter_id match = adjacent;

            // Check if this terrain has an alias to something we actually will extend, and if so,
            // use it.
            for (auto& alias : lake.shore_extendable_overmap_terrain_aliases) {
                if (is_ot_match(alias.overmap_terrain, adjacent, alias.match_type)) {
                    match = alias.alias;
                    break;
                }
            }

            if (std::ranges::find(lake.shore_extendable_overmap_terrain,

                                  match)
                != lake.shore_extendable_overmap_terrain.end()) {
                adjacent_type_count[match] += 1;
            }
        }

        if (!adjacent_type_count.empty()) {
            const auto most_common_adjacent = std::ranges::max_element(
                adjacent_type_count,
                [](const std::pair<oter_id, int>& p1, const std::pair<oter_id, int>& p2) {
                    return p1.second < p2.second;
                });

            mapgendata forest_mapgen_dat(dat, most_common_adjacent->first);
            mapgen_forest(forest_mapgen_dat);
            did_extend_adjacent_terrain =
                run_mapgen_func(most_common_adjacent->first.id().str(), forest_mapgen_dat);

            // One fun side effect of running another mapgen here is that it may have placed items
            // in locations that we're later going to turn into water. Let's just remove all items.
            if (did_extend_adjacent_terrain) {
                for (int x = 0; x < SEEX * 2; x++) {
                    for (int y = 0; y < SEEY * 2; y++) { m->i_clear(point_omt_ms(x, y)); }
                }
            }
        }
    }

    // If we didn't extend an adjacent terrain, then just fill this entire location with the default
    // default groundcover.
    if (!did_extend_adjacent_terrain) {
        if (dat.zlevel() >= 0) {
            dat.fill_groundcover();
        } else {
            fill_background(m, t_rock);
        }
    }

    const oter_id river_center("river_center");

    enum class n_type { lake, shore, river, solid };
    n_type neighbours[8];

    int lakes = 0;
    for (int i = 0; i < 8; i++) {
        const oter_id n = dat.t_nesw[i];

        if (n == river_center || n.obj().is_lake()) {
            neighbours[i] = n_type::lake;
            lakes++;
        } else if (n.obj().is_lake_shore()) {
            neighbours[i] = n_type::shore;
        } else if (n.obj().is_river()) {
            neighbours[i] = n_type::river;
        } else {
            neighbours[i] = n_type::solid;
        }
    }

    // If we don't have any adjacent lakes, then we don't need to worry about a shoreline,
    // and are done at this point.
    if (lakes == 0) { return; }

    // Each shore have up to 8 connection points where coast line can be attached. Let's say
    // we have river_north at the west, it will be attached to slot 2.  Another shore at the
    // north, with one mutual lake at NE, it will be attached to slot 1. One more shore at east
    // with two mutual lakes at SE and NE, that'll make it attach to both 6 and 7 slots. That's
    // what we need to get in the end:

    //  -1----0-
    // |....    |      Overmap:
    // 2........7        FSL
    // | .......|        R@S
    // 3  ......6        LLL
    // |        |
    //  -4----5-

    // So far we have four points(1, 2, 6 and 7) which need to be connected to matching pairs.
    // To do so first we need to know where the water is relating to our points.  If there's two
    // points on one side(1+2, 3+4, 5+6, 7+8) it means that's a shore with a ground is between
    // of those points. If we have only one point on side it means that water is directed toward
    // middle of side. So, to find a pair for a point we're determining direction, and then
    // checking other points either clockwise, or counter clockwise. At the end we'll have two
    // lines 1->7 and 2->6 which will for our shore lines after some jittering.


    const bool n_lake = neighbours[0] == n_type::lake;
    const bool e_lake = neighbours[1] == n_type::lake;
    const bool s_lake = neighbours[2] == n_type::lake;
    const bool w_lake = neighbours[3] == n_type::lake;
    const bool ne_lake = neighbours[4] == n_type::lake;
    const bool se_lake = neighbours[5] == n_type::lake;
    const bool sw_lake = neighbours[6] == n_type::lake;
    const bool nw_lake = neighbours[7] == n_type::lake;

    const bool n_shore = neighbours[0] == n_type::shore;
    const bool e_shore = neighbours[1] == n_type::shore;
    const bool s_shore = neighbours[2] == n_type::shore;
    const bool w_shore = neighbours[3] == n_type::shore;

    const bool n_river_bank = neighbours[0] == n_type::river;
    const bool e_river_bank = neighbours[1] == n_type::river;
    const bool s_river_bank = neighbours[2] == n_type::river;
    const bool w_river_bank = neighbours[3] == n_type::river;

    const bool n_water = neighbours[0] != n_type::solid;
    const bool e_water = neighbours[1] != n_type::solid;
    const bool s_water = neighbours[2] != n_type::solid;
    const bool w_water = neighbours[3] != n_type::solid;
    const bool ne_water = neighbours[4] != n_type::solid;
    const bool se_water = neighbours[5] != n_type::solid;
    const bool sw_water = neighbours[6] != n_type::solid;
    const bool nw_water = neighbours[7] != n_type::solid;

    // This is length we end up pushing things about by as a baseline.
    const int max_b = coords::map_squares_per(coords::scale::overmap_terrain) - 1;
    const int sector_length = max_b / 3;

    // Define the corners of the map. These won't change.
    // NOLINTNEXTLINE(cata-point-initialization, cata-use-named-point-constants)
    static constexpr point_omt_ms nw_corner(0, 0);
    static constexpr point_omt_ms ne_corner(max_b, 0);
    static constexpr point_omt_ms se_corner(max_b, max_b);
    static constexpr point_omt_ms sw_corner(0, max_b);

    static constexpr point_rel_ms river_beach_x(sector_length / 2, 0);
    static constexpr point_rel_ms river_beach_y(0, sector_length / 2);
    static constexpr point_rel_ms lake_beach_x(sector_length * 2, 0);
    static constexpr point_rel_ms lake_beach_y(0, sector_length * 2);

    std::vector<point_omt_ms> shore_points;
    std::map<int, point_omt_ms> slots;

    // We need to detect whether river bank is touching this map with its side, or corner, and
    // where. Checking our surrounding can give just enough information for that
    if (n_river_bank) {
        if (nw_water && (!ne_water || !e_water)) { slots[0] = ne_corner - river_beach_x; }
        if (ne_water && (!nw_water || !w_water)) { slots[1] = nw_corner + river_beach_x; }
    }

    if (w_river_bank) {
        if (sw_water && (!nw_water || !n_water)) { slots[2] = nw_corner + river_beach_y; }
        if (nw_water && (!sw_water || !s_water)) { slots[3] = sw_corner - river_beach_y; }
    }

    if (s_river_bank) {
        if (se_water && (!sw_water || !w_water)) { slots[4] = sw_corner + river_beach_x; }
        if (sw_water && (!se_water || !e_water)) { slots[5] = se_corner - river_beach_x; }
    }

    if (e_river_bank) {
        if (ne_water && (!se_water || !s_water)) { slots[6] = se_corner - river_beach_y; }
        if (se_water && (!ne_water || !n_water)) { slots[7] = ne_corner + river_beach_y; }
    }

    // Shores are weird beings, they can be found not only on coast, but also in open ground,
    // and in middle of lake. We need to connect to those ones which neighbouring same lake surface
    if (n_shore) {
        if (nw_lake || w_lake) { slots[0] = ne_corner - lake_beach_x; }
        if (ne_lake || e_lake) { slots[1] = nw_corner + lake_beach_x; }
    }

    if (w_shore) {
        if (sw_lake || s_lake) { slots[2] = nw_corner + lake_beach_y; }
        if (nw_lake || n_lake) { slots[3] = sw_corner - lake_beach_y; }
    }

    if (s_shore) {
        if (se_lake || e_lake) { slots[4] = sw_corner + lake_beach_x; }
        if (sw_lake || w_lake) { slots[5] = se_corner - lake_beach_x; }
    }

    if (e_shore) {
        if (ne_lake || n_lake) { slots[6] = se_corner - lake_beach_y; }
        if (se_lake || s_lake) { slots[7] = ne_corner + lake_beach_y; }
    }

    std::vector<std::vector<point_omt_ms>> line_segments;
    // Ok, now we know everything we need about adjacent terrain, time to link the points

    bool open[8] = {false};
    for (int i = 0; i < 8; i++) {
        open[i] = slots.contains(i);
        // Shores with two connections per side have overlapping offsets, we need to swap them
        if (i % 2 && open[i] && open[i - 1]) {
            const point_omt_ms& p = slots[i];
            slots[i] = slots[i - 1];
            slots[i - 1] = p;
        }
    }

    for (int i = 0; i < 8; i++) {
        if (!open[i]) { continue; }

        // Check the next slot, and inverse direction if any
        int next = i % 2 == 0 ? 1 : -1;
        int dir = slots.contains(i + next) ? -next : next;

        // Now make a full round loop from our current point
        int pair = i;
        for (int j = modulo(i + dir, 8); j != i; j = modulo(j + dir, 8)) {
            if (open[j]) {
                pair = j;
                break;
            }
        }

        if (pair == i) {
            // No pair. Let's attach coast line to the middle of closest non-water tile
            bool water[8] =
                {n_water, n_water, w_water, w_water, s_water, s_water, e_water, e_water};
            int fallback = i;
            for (int j = modulo(i + dir, 8); j != i; j = modulo(j + dir, 8)) {
                if (!water[j]) {
                    fallback = j;
                    break;
                }
            }
            if (fallback < 2) {
                line_segments.push_back({slots[i], {max_b / 2, 0}});
            } else if (fallback < 4) {
                line_segments.push_back({slots[i], {0, max_b / 2}});
            } else if (fallback < 6) {
                line_segments.push_back({slots[i], {max_b / 2, max_b}});
            } else if (fallback < 8) {
                line_segments.push_back({slots[i], {max_b, max_b / 2}});
            }
        } else if (pair == i + next) {
            // We returned to our neighbour on same side, let's connect them in the middle
            point_omt_ms mid = {max_b / 2, max_b / 2};
            line_segments.push_back({mid, slots[i]});
            line_segments.push_back({mid, slots[pair]});
        } else {
            // Make a shore line with given two points
            line_segments.push_back({slots[i], slots[pair]});
        }

        // Close both points, so we won't link anything to them again
        open[i] = false;
        open[pair] = false;
    }

    // We have no shores at all, make a small reef surrounded by water
    if (line_segments.empty()) {
        auto nw_inner = nw_corner + point_rel_ms(sector_length, sector_length);
        auto ne_inner = ne_corner + point_rel_ms(-sector_length, sector_length);
        auto se_inner = se_corner + point_rel_ms(-sector_length, -sector_length);
        auto sw_inner = sw_corner + point_rel_ms(sector_length, -sector_length);
        line_segments.insert(
            line_segments.end(),
            {{ne_inner, nw_inner},
             {nw_inner, sw_inner},
             {sw_inner, se_inner},
             {se_inner, ne_inner}});
    }

    static constexpr inclusive_rectangle<point_omt_ms> map_boundaries(nw_corner, se_corner);

    // This will draw our shallow water coastline from the "from" point to the "to" point.
    // It buffers the points a bit for a thicker line. It also clears any furniture that might
    // be in the location as a result of our extending adjacent mapgen.
    const auto draw_shallow_water = [&](point_omt_ms from, point_omt_ms to) {
        std::vector<point_omt_ms> points = line_to(from, to);
        for (auto& p : points) {
            for (point_omt_ms bp : closest_points_first(p, 1)) {
                if (!map_boundaries.contains(bp)) { continue; }
                // Use t_null for now instead of t_water_sh, because sometimes our extended terrain
                // has put down a t_water_sh, and we need to be able to flood-fill over that.
                m->ter_set(bp, t_null);
                m->furn_set(bp, f_null);
            }
        }
    };

    // We need to have same shoreline on different z levels, to match surface shore
    // with submerged shore, to do so we'll jitter shore lines using deterministic
    // random seeded with x\y coordinates
    // NOLINTNEXTLINE(cata-determinism)
    std::mt19937 prng(
        std::hash<point_abs_omt>()(dat.pos.xy())
        ^ (dat.m.previewing() ? dat.m.preview_seed() : g->get_seed()));

    // Given two points, return a point that is midway between the two points and then
    // jittered by a random amount in proportion to the length of the line segment.
    const auto jittered_midpoint = [&](const point_omt_ms& from, const point_omt_ms& to) {
        const int jitter = rl_dist(from, to) / 4;
        std::uniform_int_distribution<int> roll(-jitter, jitter);
        const point_omt_ms
            midpoint((from.x() + to.x()) / 2 + roll(prng), (from.y() + to.y()) / 2 + roll(prng));
        return midpoint;
    };

    ter_id edge_tile = dat.zlevel() >= 0 ? t_water_sh : t_rock;
    ter_id water_tile =
        dat.zlevel() >= 0 ? t_water_dp
        : dat.zlevel() == lake.lake_depth
            ? t_lake_bed
            : t_water_cube;

    // For each of our valid shoreline line segments, generate a slightly more interesting
    // set of line segments by splitting the line into four segments with jittered
    // midpoints, and then draw shallow water for four each of those.
    for (auto& ls : line_segments) {
        const auto mp1 = jittered_midpoint(ls[0], ls[1]);
        const auto mp2 = jittered_midpoint(ls[0], mp1);
        const auto mp3 = jittered_midpoint(mp1, ls[1]);

        draw_shallow_water(ls[0], mp2);
        draw_shallow_water(mp2, mp1);
        draw_shallow_water(mp1, mp3);
        draw_shallow_water(mp3, ls[1]);
    }

    // Now that we've done our ground mapgen and laid down a contiguous shoreline of shallow water,
    // we'll floodfill the sections adjacent to the lake with deep water. As before, we also clear
    // out any furniture that we placed by the extended mapgen.
    std::unordered_set<point_omt_ms> visited;

    const auto should_fill = [&](const point_omt_ms& p) {
        if (!map_boundaries.contains(p)) { return false; }
        return m->ter(p) != t_null;
    };

    const auto fill_deep_water = [&](const point_omt_ms& starting_point) {
        std::vector<point_omt_ms> water_points =
            ff::point_flood_fill_4_connected(starting_point, visited, should_fill);
        for (auto& wp : water_points) {
            m->ter_set(wp, water_tile);
            m->furn_set(wp, f_null);
            if (dat.zlevel() == lake.lake_depth) {
                if (one_in(4)) { m->ter_set(wp, t_lake_moss); }

                switch (rng(1, 20)) {
                    case 1:
                        m->furn_set(wp, f_lake_pondweed);
                        break;
                    case 2:
                        m->furn_set(wp, f_lake_detritus);
                        break;
                    case 3:
                        m->furn_set(wp, f_lake_liverwort);
                        break;
                    case 4:
                        if (x_in_y(2, 5)) {
                            m->furn_set(wp, f_lake_eelgrass);
                        } else {
                            m->furn_set(wp, f_lake_hornwort);
                        }
                        break;
                    default:
                        break;
                }
            }
        }
    };

    // We'll flood fill from the four corners, using the corner if any of the locations
    // adjacent to it were a lake.
    if (n_lake || nw_lake || w_lake) { fill_deep_water(nw_corner); }

    if (s_lake || sw_lake || w_lake) { fill_deep_water(sw_corner); }

    if (n_lake || ne_lake || e_lake) { fill_deep_water(ne_corner); }

    if (s_lake || se_lake || e_lake) { fill_deep_water(se_corner); }

    // We previously placed our shallow water but actually did a t_null instead to make sure that we
    // didn't pick up shallow water from our extended terrain. Now turn those nulls into t_water_sh.
    m->translate(t_null, edge_tile);
}

void mremove_trap(mapgen_constructor* m, const point_omt_ms& p) { m->remove_trap(p); }

void mtrap_set(mapgen_constructor* m, const point_omt_ms& p, trap_id type) { m->trap_set(p, type); }

void madd_field(mapgen_constructor* m, const point_omt_ms& p, field_type_id type, int intensity) {
    m->add_field(p, type, intensity, 0_turns);
}

void resolve_mapgen_assets(mapgen_constructor& m) {
    const auto& assets = get_mapgen_settings().assets;
    for (const point_omt_ms& p : m.points_on_zlevel()) {
        const ter_id tid_before = m.ter(p);
        const ter_id tid_after = assets.resolve(tid_before);
        if (tid_after != tid_before) { m.ter_set(p, tid_after); }
        const furn_id fid_before = m.furn(p);
        const furn_id fid_after = assets.resolve(fid_before);
        if (fid_after != fid_before) { m.furn_set(p, fid_after); }
    }
}
