#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "map/mapbuffer.h"
#include "map/mapdata.h"
#include "mapgen/mapgen.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_trace.h"
#include "options_helpers.h"
#include "trap.h"
#include "type_id.h"

TEST_CASE("OMT_population_scales_individuals_without_packs", "[data][mapgen]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    calendar::turn = calendar::start_of_cataclysm + 1_hours;
    const override_option infected_density("SPAWN_DENSITY", "2.0");
    const override_option animal_density("SPAWN_ANIMAL_DENSITY", "0.5");
    mapbuffer buffer;
    mapgen_constructor scratch(buffer);
    const tripoint_abs_omt origin{};
    scratch.reset_scratch_omt(origin, ter_id("t_dirt"), f_null, tr_null);
    mapgen_trace::capture trace{
        .categories = static_cast<unsigned>(mapgen_trace::category::encounters),
        .relative = std::nullopt,
        .position = std::nullopt,
        .segments = {}};
    const mapgen_trace::segment_scope segment(&trace, origin);
    const auto& events = trace.segments.front().events;
    const point_omt_ms square{5, 5};
    const mongroup_id infected("GROUP_TEST_OMT_POPULATION");
    const mongroup_id wildlife("GROUP_TEST_OMT_WILDLIFE");

    scratch.place_population(infected, 2, 2, 0, square, square);
    CHECK(events.empty());
    scratch.place_population(infected, 2, 2, 100, square, square);
    REQUIRE(events.size() == 4);
    scratch.place_population(wildlife, 2, 2, 100, square, square);
    REQUIRE(events.size() == 5);
    for (const auto& event : events) {
        CHECK(event.count == 1);
        CHECK(event.value == "debug_mon");
        CHECK(event.position == square);
    }
}

TEST_CASE("connects_to", "[mapgen][connects][data]") {
    // connects_to returns true if a given oter connects to a given cardinal
    // compass direction, identified by an integer, clockwise from 0:North

    int north = 0;
    int east = 1;
    int south = 2;
    int west = 3;

    // oter suffixes must be one of the following (order matters):
    // ne, ns, es, nes, wn, ew, new, sw, nsw, esw, nesw

    SECTION("two-way connections") {
        // North/South
        CHECK(connects_to(oter_id("sewer_ns"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_ns"), east));
        CHECK(connects_to(oter_id("sewer_ns"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_ns"), west));

        // East/West
        CHECK_FALSE(connects_to(oter_id("sewer_ew"), north));
        CHECK(connects_to(oter_id("sewer_ew"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_ew"), south));
        CHECK(connects_to(oter_id("sewer_ew"), west));

        // North/East
        CHECK(connects_to(oter_id("sewer_ne"), north));
        CHECK(connects_to(oter_id("sewer_ne"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_ne"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_ne"), west));

        // East/South
        CHECK_FALSE(connects_to(oter_id("sewer_es"), north));
        CHECK(connects_to(oter_id("sewer_es"), east));
        CHECK(connects_to(oter_id("sewer_es"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_es"), west));

        // South/West
        CHECK_FALSE(connects_to(oter_id("sewer_sw"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_sw"), east));
        CHECK(connects_to(oter_id("sewer_sw"), south));
        CHECK(connects_to(oter_id("sewer_sw"), west));

        // West/North
        CHECK(connects_to(oter_id("sewer_wn"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_wn"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_wn"), south));
        CHECK(connects_to(oter_id("sewer_wn"), west));
    }

    SECTION("three-way connections") {
        // North/East/South
        CHECK(connects_to(oter_id("sewer_nes"), north));
        CHECK(connects_to(oter_id("sewer_nes"), east));
        CHECK(connects_to(oter_id("sewer_nes"), south));
        CHECK_FALSE(connects_to(oter_id("sewer_nes"), west));

        // East/South/West
        CHECK_FALSE(connects_to(oter_id("sewer_esw"), north));
        CHECK(connects_to(oter_id("sewer_esw"), east));
        CHECK(connects_to(oter_id("sewer_esw"), south));
        CHECK(connects_to(oter_id("sewer_esw"), west));

        // South/West/North
        CHECK(connects_to(oter_id("sewer_nsw"), north));
        CHECK_FALSE(connects_to(oter_id("sewer_nsw"), east));
        CHECK(connects_to(oter_id("sewer_nsw"), south));
        CHECK(connects_to(oter_id("sewer_nsw"), west));

        // West/North/East
        CHECK(connects_to(oter_id("sewer_new"), north));
        CHECK(connects_to(oter_id("sewer_new"), east));
        CHECK_FALSE(connects_to(oter_id("sewer_new"), south));
        CHECK(connects_to(oter_id("sewer_new"), west));
    }

    SECTION("four-way connections") {
        // North/East/South/West
        CHECK(connects_to(oter_id("sewer_nesw"), north));
        CHECK(connects_to(oter_id("sewer_nesw"), east));
        CHECK(connects_to(oter_id("sewer_nesw"), south));
        CHECK(connects_to(oter_id("sewer_nesw"), west));
    }
}
