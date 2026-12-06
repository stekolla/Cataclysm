#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "map/map.h"
#include "map_helpers.h"
#include "player_helpers.h"
#include "state_helpers.h"
#include "type_id.h"
#include "vehicle/vehicle.h"
#include "vehicle/vpart_position.h"

TEST_CASE(
    "water drag remains positive with excess floating parts", "[integration][vehicle][engine]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto pos = tripoint_bub_ms(30, 30, 0);
    auto* const veh_ptr = get_map().add_vehicle(vproto_id("none"), pos, 0_degrees, 0, 0);
    REQUIRE(veh_ptr != nullptr);

    REQUIRE(
        veh_ptr->install_part(tripoint_mnt_veh(0, 0, 0), vpart_id("frame_vertical"), true) >= 0);
    REQUIRE(veh_ptr->install_part(tripoint_mnt_veh(0, 0, 0), vpart_id("boat_board"), true) >= 0);
    REQUIRE(
        veh_ptr->install_part(tripoint_mnt_veh(1, 0, 0), vpart_id("sea_scooter_hull"), true) >= 0);
    REQUIRE(
        veh_ptr->install_part(tripoint_mnt_veh(2, 0, 0), vpart_id("sea_scooter_hull"), true) >= 0);

    CHECK(veh_ptr->coeff_water_drag() > 0.0);
    CHECK(veh_ptr->water_hull_height() == Approx(0.8));
}

TEST_CASE("vehicle_drag", "[integration][vehicle][engine]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_pavement"));
    auto& here = get_map();
    const auto pos = tripoint_bub_ms(30, 30, 0);

    auto* const car = here.add_vehicle(vproto_id("car_test"), pos, -90_degrees, 0, 0);
    REQUIRE(car != nullptr);
    here.build_map_cache(0, true);
    CHECK(car->coeff_air_drag() > 0.0);
    CHECK(car->coeff_rolling_drag() > 0.0);
    const auto safe_speed = car->safe_ground_velocity(false, true);
    CHECK(safe_speed > 0);
    CHECK(car->max_ground_velocity(false, true) > safe_speed);
    here.destroy_vehicle(car);

    auto* const trailer = here.add_vehicle(vproto_id("truck_trailer_test"), pos, -90_degrees, 0, 0);
    REQUIRE(trailer != nullptr);
    CHECK(trailer->coeff_rolling_drag() > 0.0);
    CHECK(trailer->max_ground_velocity(false, true) == 0);
}
