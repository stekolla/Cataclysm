#include "../src/map/map.h"
#include "../src/overmap/overmap.h"
#include "../src/overmap/overmapbuffer.h"
#include "catch/catch.hpp"
#include "coordinates.h"
#include "enums.h"
#include "map/mapbuffer_registry.h"
#include "mapgen/map_extras.h"
#include "mapgen/mapgen_constructor.h"
#include "overmap/omdata.h"
#include "point.h"
#include "state_helpers.h"
#include "string_id.h"
#include "type_id.h"

TEST_CASE("mx_minefield theoretical spawn", "[integration][map_extra][overmap][!mayfail]") {
    clear_all_state();
    overmap& om = ACTIVE_OVERMAP_BUFFER.get(point_abs_om());

    const oter_id road("road_ns");
    const oter_id bridge("bridge_under_north");
    const oter_id bridgehead("bridgehead_ground_north");

    // The mx_minefield map extra expects to have a particular configuration with
    // three OMTs--a road, then a bridge, then a bridge once again.
    // It does this for four rotations, with the road on the north, south, east,
    // and west of the target point.
    const auto setup_terrain_and_generate =
        [&](const tripoint_om_omt& center, om_direction::type bridge_direction) {
            om.ter_set(center, bridgehead);
            om.ter_set(center + om_direction::displace(bridge_direction, 1), bridge);
            om.ter_set(center + om_direction::displace(om_direction::opposite(bridge_direction), 1),
                       road);

            mapgen_constructor tm(
                MAPBUFFER_REGISTRY.get(mapbuffer_registry::primary_dimension_id()));
            tm.load(project_combine(om.pos(), center));

            const string_id<map_extra> mx_minefield("mx_minefield");
            const map_extra_pointer mx_func = MapExtras::get_function(mx_minefield.str());

            return mx_func(tm, tm.get_abs_omt());
        };

    // Pick a point in the middle of the overmap so we don't go out of bounds when setting up
    // our terrains.
    const tripoint_om_omt target(90, 90, 0);

    // Check that for each direction (north, south, east, west) the map extra generates
    // successfully.
    for (om_direction::type dir : om_direction::all) {
        CHECK(setup_terrain_and_generate(target, dir));
    }
}
