#include "../src/map/map.h"
#include "../src/vehicle/vehicle_part.h"
#include "../src/vehicle/vpart_position.h"
#include "action_time_scale.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "coordinates.h"
#include "damage.h"
#include "game.h"
#include "game/creature_iteration.h"
#include "game/creature_lookup.h"
#include "game_constants.h"
#include "item.h"
#include "json.h"
#include "line.h"
#include "map/field_type.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#include "map/submap_fields.h"
#include "map/utils/map_functions.h"
#include "map_helpers.h"
#include "monattack.h"
#include "monster.h"
#include "monster_action.h"
#include "monster_hallucination.h"
#include "options.h"
#include "options_helpers.h"
#include "overmap/overmapbuffer.h"
#include "player.h"
#include "state_helpers.h"
#include "test_statistics.h"
#include "type_id.h"
#include "units_angle.h"
#include "vehicle/vehicle.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <list>
#include <map>
#include <memory>
#include <ranges>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using move_statistics = statistics<int>;

namespace {

auto count_items_at(const tripoint_bub_ms& pos, const itype_id& type) -> int {
    return std::ranges::count_if(get_map().i_at(pos), [&type](const auto* it) {
        return it->typeId() == type;
    });
}

} // namespace

TEST_CASE(
    "extended monster death drops append to inherited drops",
    "[integration][monster][death_drops]") {
    clear_all_state();
    const auto global_spawn_rate = override_option("ITEM_SPAWNRATE", "1.0");
    const auto rock_spawn_rate = override_option("SPAWN_RATE_rocks", "1.0");
    const auto wood_spawn_rate = override_option("SPAWN_RATE_scrap_wood", "1.0");
    static_cast<void>(global_spawn_rate);
    static_cast<void>(rock_spawn_rate);
    static_cast<void>(wood_spawn_rate);
    move_player_out_of_the_way();

    auto& here = get_map();
    build_test_map(ter_id("t_floor"));

    const auto monster_pos = tripoint_bub_ms(60, 60, 0);
    here.i_clear(monster_pos);

    auto& test_monster = spawn_test_monster("mon_test_death_drops_append", monster_pos);
    test_monster.drop_items_on_death();

    CHECK(count_items_at(monster_pos, itype_id("rock")) == 1);
    CHECK(count_items_at(monster_pos, itype_id("stick")) == 1);
}

TEST_CASE(
    "empty top-level monster death drops replace inherited drops",
    "[integration][monster][death_drops]") {
    clear_all_state();
    move_player_out_of_the_way();

    auto& here = get_map();
    build_test_map(ter_id("t_floor"));

    const auto monster_pos = tripoint_bub_ms(60, 60, 0);
    here.i_clear(monster_pos);

    auto& test_monster = spawn_test_monster("mon_test_death_drops_clear", monster_pos);
    test_monster.drop_items_on_death();

    CHECK(here.i_at(monster_pos).empty());
}

TEST_CASE(
    "hallucination_monsters_do_not_open_real_doors", "[integration][monster][hallucination]") {
    clear_all_state();
    move_player_out_of_the_way();
    auto& here = get_map();
    build_test_map(ter_id("t_floor"));

    const auto monster_pos = tripoint_bub_ms(60, 60, 0);
    const auto door_pos = tripoint_bub_ms(61, 60, 0);
    REQUIRE(here.ter_set(door_pos, ter_id("t_door_c")));

    auto& hallucination = spawn_test_monster("mon_zombie_scientist", monster_pos);
    hallucination.hallucination = true;
    REQUIRE(hallucination.is_hallucination());
    hallucination.execute_action({.kind = monster_action_kind::open_door, .dest = door_pos});

    CHECK(here.ter(door_pos) == ter_id("t_door_c"));
}

TEST_CASE(
    "hallucination_electric_field_does_not_ignite_items", "[integration][monster][hallucination]") {
    clear_all_state();
    move_player_out_of_the_way();
    auto& here = get_map();
    build_test_map(ter_id("t_pavement"));

    const auto monster_pos = tripoint_bub_ms(60, 60, 0);
    const auto fuel_pos = tripoint_bub_ms(61, 60, 0);
    here.add_item_or_charges(fuel_pos, item::spawn("gasoline"));

    auto& hallucination = spawn_test_monster("mon_zombie_nullfield", monster_pos);
    hallucination.hallucination = true;
    REQUIRE(hallucination.is_hallucination());
    hallucination.process_turn();

    CHECK(here.get_field(fuel_pos, fd_fire) == nullptr);
}

TEST_CASE(
    "only stalled hallucinations qualify for lifecycle expiry fallback",
    "[integration][monster][hallucination]") {
    auto test_monster = monster(mtype_id("debug_mon"));
    test_monster.set_speed_base(0);
    test_monster.hallucination = true;
    test_monster.set_moves(0);

    REQUIRE(test_monster.get_speed() == 0);
    REQUIRE(test_monster.get_moves() == 0);

    SECTION("a stalled hallucination needs lifecycle expiry") {
        CHECK(monster_hallucination::needs_lifecycle_expiry(test_monster));
    }

    SECTION("real zero-speed monsters do not use hallucination expiry") {
        test_monster.hallucination = false;

        CHECK_FALSE(monster_hallucination::needs_lifecycle_expiry(test_monster));
    }

    SECTION("positive-speed hallucinations keep their action-path expiry") {
        test_monster.set_speed_base(100);

        REQUIRE(test_monster.get_speed() > 0);
        CHECK_FALSE(monster_hallucination::needs_lifecycle_expiry(test_monster));
    }

    SECTION("zero-speed hallucinations with banked moves keep their action-path expiry") {
        test_monster.set_moves(1);

        CHECK_FALSE(monster_hallucination::needs_lifecycle_expiry(test_monster));
    }

    SECTION("dead hallucinations do not need lifecycle expiry") {
        test_monster.set_hp(0);

        REQUIRE(test_monster.is_dead());
        CHECK_FALSE(monster_hallucination::needs_lifecycle_expiry(test_monster));
    }
}

TEST_CASE("MONSTER_SPEED scales monster move credit", "[integration][monster][speed]") {
    clear_all_state();

    const auto global_speed_percent = 50;
    const auto monster_speed_percent = 66;
    const auto global_speed_option =
        override_option("TIME_ACTION_SCALE", std::to_string(global_speed_percent));
    const auto monster_speed_option =
        override_option("MONSTER_SPEED", std::to_string(monster_speed_percent));

    auto& test_monster = spawn_test_monster("mon_zombie", tripoint_bub_ms::zero());
    const auto base_speed = test_monster.get_speed_base();
    const auto monster_tick_factor = action_time_scale::monster_tick_action_factor();
    REQUIRE(base_speed == test_monster.type->speed);
    CHECK(
        action_time_scale::monster_action_factor() == global_speed_percent * monster_speed_percent);
    CHECK(test_monster.get_moves()
          == base_speed * monster_tick_factor / action_time_scale::factor_denominator);

    const auto turn_count = 10;
    for (const auto turn : std::views::iota(0, turn_count)) {
        static_cast<void>(turn);
        test_monster.process_turn();
    }

    CHECK(test_monster.get_moves()
          == base_speed * monster_tick_factor * (turn_count + 1)
                 / action_time_scale::factor_denominator);
    CHECK(test_monster.get_speed_base() == base_speed);
    CHECK(test_monster.type->speed == base_speed);
}

TEST_CASE(
    "monster ammo slots accept configured alternate ammo items", "[integration][monster][ammo]") {
    clear_all_state();
    move_player_out_of_the_way();

    auto& test_monster = spawn_test_monster("mon_test_ammo_variants", tripoint_bub_ms(60, 60, 0));

    CHECK(test_monster.ammo_slot_items(itype_id("9mmfmj"))
          == std::vector<itype_id>({itype_id("9mmfmj"), itype_id("9mm")}));
    CHECK(test_monster.ammo_capacity_for_slot(itype_id("9mmfmj")) == 10);
    CHECK(test_monster.ammo_count_for_slot(itype_id("9mmfmj")) == 10);

    test_monster.ammo[itype_id("9mmfmj")] = 1;
    test_monster.ammo[itype_id("9mm")] = 4;

    CHECK(test_monster.ammo_count_for_slot(itype_id("9mmfmj")) == 5);
    CHECK(test_monster.loaded_ammo_for_slot(itype_id("9mmfmj")) == itype_id("9mm"));
}

TEST_CASE(
    "monster ammo slots derive compatible ammo from the gun when no override is set",
    "[integration][monster][ammo]") {
    clear_all_state();
    move_player_out_of_the_way();

    auto& test_monster = spawn_test_monster("mon_test_gun_ammo_compat", tripoint_bub_ms(60, 60, 0));
    const auto slot_items = test_monster.ammo_slot_items(itype_id("9mmfmj"));

    CHECK(std::ranges::contains(slot_items, itype_id("9mmfmj")));
    CHECK(std::ranges::contains(slot_items, itype_id("9mm")));
    CHECK(slot_items.size() > 1);
}

static auto moves_to_destination(
    const std::string& monster_type, const tripoint_bub_ms& start, const tripoint_bub_ms& end)
    -> int {
    clear_creatures();
    REQUIRE(g->num_creatures() == 1); // the player
    monster& test_monster = spawn_test_monster(monster_type, start);
    // Get it riled up and give it a goal.
    test_monster.anger = 100;
    test_monster.set_dest(end);
    test_monster.set_moves(0);
    const int monster_speed = test_monster.get_speed();
    int moves_spent = 0;
    for (int turn = 0; turn < 1000; ++turn) {
        test_monster.mod_moves(monster_speed);
        while (test_monster.moves >= 0) {
            test_monster.anger = 100;
            const int moves_before = test_monster.moves;
            test_monster.move();
            moves_spent += moves_before - test_monster.moves;
            if (test_monster.bub_pos() == test_monster.move_target()) {
                g->remove_zombie(test_monster);
                return moves_spent;
            }
        }
    }
    g->remove_zombie(test_monster);
    // Return an unreasonably high number.
    return 100000;
}

struct track {
    char participant;
    int moves;
    int distance;
    tripoint_bub_ms location;
};

static auto operator<<(std::ostream& os, track const& value) -> std::ostream& {
    os << value.participant << " l:" << value.location << " d:" << value.distance
       << " m:" << value.moves;
    return os;
}

static auto operator<<(std::ostream& os, const std::vector<track>& vec) -> std::ostream& {
    for (auto& track_instance : vec) { os << track_instance << " "; }
    return os;
}

/**
 * Simulate a player running from the monster, checking if it can catch up.
 **/
static auto can_catch_player(
    const std::string& monster_type, const tripoint_rel_ms& direction_of_flight) -> int {
    clear_map();
    REQUIRE(g->num_creatures() == 1); // the player
    player& test_player = get_avatar();
    // Strip off any potentially encumbering clothing.
    std::vector<detached_ptr<item>> temp;
    while (test_player.takeoff(test_player.i_at(-2), &temp));

    const auto middle = get_map().getmapsize() / 2;
    const auto center_submap = tripoint_bub_sm(middle, middle, 0);
    const auto center = project_combine(center_submap, point_sm_ms(SEEX / 2 - 1, SEEY / 2 - 1));
    test_player.setpos(center);
    test_player.set_moves(0);
    // Give the player a head start.
    const auto monster_start = test_player.bub_pos() + (direction_of_flight * -10);
    monster& test_monster = spawn_test_monster(monster_type, monster_start);
    // Get it riled up and give it a goal.
    test_monster.anger = 100;
    test_monster.set_dest(test_player.bub_pos());
    test_monster.set_moves(0);
    const int monster_speed = test_monster.get_speed();
    const int target_speed = 100;

    std::vector<track> tracker;
    for (int turn = 0; turn < 1000; ++turn) {
        test_player.mod_moves(target_speed);
        while (test_player.moves >= 0) {
            const auto next = test_player.bub_pos() + direction_of_flight;
            if (project_to<coords::sm>(next) != center_submap) {
                auto offset = center - next;
                test_player.setpos(center);
                test_monster.setpos(test_monster.bub_pos() + offset);
                // Verify that only the player and one monster are present.
                REQUIRE(g->num_creatures() == 2);
            } else {
                test_player.setpos(next);
            }
            const int move_cost = get_map().combined_movecost(
                test_player.bub_pos(), test_player.bub_pos() + direction_of_flight, nullptr, 0);
            tracker.push_back(
                {'p', move_cost, rl_dist(test_monster.bub_pos(), test_player.bub_pos()),
                 test_player.bub_pos()});
            test_player.mod_moves(-move_cost);
        }
        get_map().clear_traps();
        test_monster.set_dest(test_player.bub_pos());
        test_monster.mod_moves(monster_speed);
        while (test_monster.moves >= 0) {
            const int moves_before = test_monster.moves;
            test_monster.move();
            tracker.push_back(
                {'m', moves_before - test_monster.moves,
                 rl_dist(test_monster.bub_pos(), test_player.bub_pos()), test_monster.bub_pos()});
            if (rl_dist(test_monster.bub_pos(), test_player.bub_pos()) == 1) {
                INFO(tracker);
                clear_map();
                return turn;
            } else if (rl_dist(test_monster.bub_pos(), test_player.bub_pos()) > 20) {
                INFO(tracker);
                clear_map();
                return -turn;
            }
        }
    }
    WARN(tracker);
    return -1000;
}

// Verify that the named monster has the expected effective speed, not reduced
// due to wasted motion from shambling.
static void check_shamble_speed(
    const std::string& monster_type, const tripoint_bub_ms& destination) {
    // Scale the scaling factor based on the ratio of diagonal to cardinal steps.
    const float slope = get_normalized_angle(point_zero, destination.raw().xy());
    const float diagonal_multiplier = 1.0 + (get_option<bool>("CIRCLEDIST") ? (slope * 0.41) : 0.0);
    INFO(monster_type << " " << destination);
    // Wandering makes things nondeterministic, so look at the distribution rather than a target
    // number.
    move_statistics move_stats;
    for (int i = 0; i < 10; ++i) {
        move_stats.add(moves_to_destination(monster_type, tripoint_bub_ms::zero(), destination));
        if ((move_stats.avg() / (10000.0 * diagonal_multiplier)) == Approx(1.0).epsilon(0.02)) {
            break;
        }
    }
    CAPTURE(slope);
    CAPTURE(move_stats.avg());
    INFO(diagonal_multiplier);
    CHECK((move_stats.avg() / (10000.0 * diagonal_multiplier)) == Approx(1.0).epsilon(0.02));
}

static void test_moves_to_squares(const std::string& monster_type, const bool write_data = false) {
    std::map<int, move_statistics> turns_at_distance;
    std::map<int, move_statistics> turns_at_slope;
    std::map<int, move_statistics> turns_at_angle;
    // For the regression test we want just enough samples, for data we want a lot more.
    const int required_samples = write_data ? 100 : 20;
    const int sampling_resolution = write_data ? 1 : 20;
    bool not_enough_samples = true;
    while (not_enough_samples) {
        not_enough_samples = false;
        for (int x = 0; x <= 100; x += sampling_resolution) {
            for (int y = 0; y <= 100; y += sampling_resolution) {
                const int distance = square_dist({50, 50, 0}, {x, y, 0});
                if (distance <= 5) {
                    // Very short ranged tests are squirrely.
                    continue;
                }
                const int rise = 50 - y;
                const int run = 50 - x;
                const float angle = atan2(run, rise);
                // Bail out if we already have enough samples for this angle.
                if (turns_at_angle[angle * 100].n() >= required_samples) { continue; }
                // Scale the scaling factor based on the ratio of diagonal to cardinal steps.
                const float slope = get_normalized_angle({50, 50}, {x, y});
                const float diagonal_multiplier =
                    1.0 + (get_option<bool>("CIRCLEDIST") ? (slope * 0.41) : 0.0);
                turns_at_angle[angle * 100].new_type();
                turns_at_slope[slope].new_type();
                for (int i = 0; i < 5; ++i) {
                    const int moves = moves_to_destination(monster_type, {50, 50, 0}, {x, y, 0});
                    const int adjusted_moves = moves / (diagonal_multiplier * distance);
                    turns_at_distance[distance].add(adjusted_moves);
                    turns_at_angle[angle * 100].add(adjusted_moves);
                    turns_at_slope[slope].add(adjusted_moves);
                }
                if (turns_at_angle[angle * 100].n() < required_samples) {
                    not_enough_samples = true;
                }
            }
        }
    }
    for (const auto& stat_pair : turns_at_distance) {
        INFO("Monster:" << monster_type << " Dist: " << stat_pair.first
                        << " moves: " << stat_pair.second.avg());
        CHECK(stat_pair.second.avg() == Approx(100.0).epsilon(0.1));
    }
    for (const auto& stat_pair : turns_at_slope) {
        INFO("Monster:" << monster_type << " Slope: " << stat_pair.first << " moves: "
                        << stat_pair.second.avg() << " types: " << stat_pair.second.types());
        CHECK(stat_pair.second.avg() == Approx(100.0).epsilon(0.1));
    }
    for (auto& stat_pair : turns_at_angle) {
        std::stringstream sample_string;
        for (auto sample : stat_pair.second.get_samples()) { sample_string << sample << ", "; }
        INFO("Monster:" << monster_type << " Angle: " << stat_pair.first << " moves: "
                        << stat_pair.second.avg() << " types: " << stat_pair.second.types()
                        << " samples: " << sample_string.str());
        CHECK(stat_pair.second.avg() == Approx(100.0).epsilon(0.1));
    }

    if (write_data) {
        std::ofstream data;
        data.open(
            "slope_test_data_" + std::string((trigdist ? "trig_" : "square_")) + monster_type);
        for (const auto& stat_pair : turns_at_angle) {
            data << stat_pair.first << " " << stat_pair.second.avg() << "\n";
        }
        data.close();
    }
}

static void monster_check() {
    const float diagonal_multiplier = (get_option<bool>("CIRCLEDIST") ? 1.41 : 1.0);
    // Have a monster walk some distance in a direction and measure how long it takes.
    float vert_move = moves_to_destination("mon_pig", tripoint_bub_ms::zero(), {100, 0, 0});
    CHECK((vert_move / 10000.0) == Approx(1.0));
    int horiz_move = moves_to_destination("mon_pig", tripoint_bub_ms::zero(), {0, 100, 0});
    CHECK((horiz_move / 10000.0) == Approx(1.0));
    int diag_move = moves_to_destination("mon_pig", tripoint_bub_ms::zero(), {100, 100, 0});
    CHECK((diag_move / (10000.0 * diagonal_multiplier)) == Approx(1.0).epsilon(0.05));

    check_shamble_speed("mon_pig", {100, 0, 0});
    check_shamble_speed("mon_pig", {0, 100, 0});
    check_shamble_speed("mon_pig", {100, 100, 0});
    check_shamble_speed("mon_zombie", {100, 0, 0});
    check_shamble_speed("mon_zombie", {0, 100, 0});
    check_shamble_speed("mon_zombie", {100, 100, 0});
    check_shamble_speed("mon_zombie_dog", {100, 0, 0});
    check_shamble_speed("mon_zombie_dog", {0, 100, 0});
    check_shamble_speed("mon_zombie_dog", {100, 100, 0});
    check_shamble_speed("mon_zombear", {100, 0, 0});
    check_shamble_speed("mon_zombear", {0, 100, 0});
    check_shamble_speed("mon_zombear", {100, 100, 0});
    check_shamble_speed("mon_jabberwock", {100, 0, 0});
    check_shamble_speed("mon_jabberwock", {0, 100, 0});
    check_shamble_speed("mon_jabberwock", {100, 100, 0});

    // Check moves to all squares relative to monster start within 50 squares.
    test_moves_to_squares("mon_zombie_dog");
    test_moves_to_squares("mon_pig");

    // Verify that a walking player can escape from a zombie, but is caught by a zombie dog.
    INFO("Trigdist is " << (get_option<bool>("CIRCLEDIST") ? "on" : "off"));
    CHECK(can_catch_player("mon_zombie", tripoint_rel_ms::east()) < 0);
    CHECK(can_catch_player("mon_zombie", tripoint_rel_ms::south_east()) < 0);
    CHECK(can_catch_player("mon_zombie_dog", tripoint_rel_ms::east()) > 0);
    CHECK(can_catch_player("mon_zombie_dog", tripoint_rel_ms::south_east()) > 0);
}

// Write out a map of slope at which monster is moving to time required to reach their destination.
TEST_CASE("write_slope_to_speed_map_trig", "[integration][.][!mayfail]") {
    clear_all_state();
    move_player_out_of_the_way();
    override_option opt("CIRCLEDIST", "true");
    trigdist = true;
    test_moves_to_squares("mon_zombie_dog", true);
    test_moves_to_squares("mon_pig", true);
}

TEST_CASE("write_slope_to_speed_map_square", "[integration][.][!mayfail]") {
    clear_all_state();
    move_player_out_of_the_way();
    override_option opt("CIRCLEDIST", "false");
    trigdist = false;
    test_moves_to_squares("mon_zombie_dog", true);
    test_moves_to_squares("mon_pig", true);
}

// Characterization test for monster movement speed.
// It's not necessarally the one true speed for monsters, we just want notice if it changes.
TEST_CASE("monster_speed_square", "[integration][speed][.][!mayfail]") {
    clear_all_state();
    move_player_out_of_the_way();
    override_option opt("CIRCLEDIST", "false");
    trigdist = false;
    monster_check();
}

// TODO: Figure out why this sometimes fails, seems to be RNG-dependent
TEST_CASE("monster_speed_trig", "[integration][speed][.][!mayfail]") {
    clear_all_state();
    move_player_out_of_the_way();
    override_option opt("CIRCLEDIST", "true");
    trigdist = true;
    monster_check();
}

TEST_CASE("monster_move_through_vehicle_holes", "[integration][.][monster]") {
    clear_all_state();
    move_player_out_of_the_way();
    tripoint_bub_ms origin(60, 60, 0);

    get_map().add_vehicle(vproto_id("apc"), origin, -45_degrees, 0, 0);

    tripoint_bub_ms mon_origin = origin + tripoint_rel_ms(-2, 1, 0);
    monster& zombie = spawn_test_monster("mon_zombie", mon_origin);
    zombie.move_to(mon_origin + tripoint_north_west, false, false, 0.0f);

    const monster* m = ::critter_at<monster>(mon_origin);
    CHECK(m != nullptr);

    const monster* m2 = ::critter_at<monster>(mon_origin + tripoint_north_west);
    CHECK(m2 == nullptr);
}

TEST_CASE("monster_vertical_melee_respects_floors", "[integration][monster][z-level]") {
    clear_all_state();
    clear_map();

    avatar& you = get_avatar();
    auto& here = get_map();
    const auto avatar_pos = tripoint_bub_ms{60, 60, 2};
    const auto zombie_pos = tripoint_bub_ms{60, 60, 1};
    you.setpos(avatar_pos);

    monster& grabber = spawn_test_monster("mon_zombie_grabber", zombie_pos);

    SECTION("open air does not block vertical melee") {
        CHECK_FALSE(here.floor_between(zombie_pos, avatar_pos));
        CHECK(grabber.attack_at(you.bub_pos()));
    }

    SECTION("terrain floors block vertical melee") {
        here.ter_set(avatar_pos, ter_id("t_floor"));

        CHECK(here.floor_between(zombie_pos, avatar_pos));
        CHECK_FALSE(grabber.attack_at(you.bub_pos()));
    }

    SECTION("vehicle floors block vertical melee") {
        const vpart_id vpart_frame_vertical("frame_vertical");
        const vpart_id vpart_seat("seat");
        auto* veh = here.add_vehicle(vproto_id("none"), avatar_pos, 0_degrees, 0, 0);

        REQUIRE(veh != nullptr);
        veh->install_part(tripoint_mnt_veh::zero(), vpart_frame_vertical);
        veh->install_part(tripoint_mnt_veh::zero(), vpart_seat);
        here.add_vehicle_to_cache(veh);

        CHECK_FALSE(grabber.attack_at(you.bub_pos()));
    }

    SECTION("grabber below player on blimp cannot attack through the floor") {
        auto* blimp = here.add_vehicle(vproto_id("blimp"), avatar_pos, 0_degrees, 0, 0);

        REQUIRE(blimp != nullptr);
        const auto cockpit_part =
            blimp->part_with_feature(tripoint_mnt_veh::zero(), "BOARDABLE", true);
        REQUIRE(cockpit_part != -1);

        const auto blimp_tile = blimp->bub_part_location(cockpit_part);
        you.setpos(blimp_tile);
        grabber.setpos(blimp_tile + tripoint_below);

        CHECK(here.veh_at(you.bub_pos()).part_with_feature("BOARDABLE", true).has_value());
        CHECK_FALSE(grabber.attack_at(you.bub_pos()));
    }
}

TEST_CASE("physical_clear_path_respects_vehicle_floors", "[integration][map][z-level]") {
    clear_all_state();
    clear_map();

    auto& here = get_map();
    const auto lower_pos = tripoint_bub_ms{60, 60, 1};
    const auto upper_pos = tripoint_bub_ms{60, 60, 2};

    SECTION("open air does not block physical paths") {
        CHECK(map_funcs::physical_clear_path({
            .m = here,
            .from = lower_pos,
            .to = upper_pos,
            .require_clear_path = false,
        }));
    }

    SECTION("terrain floors block physical paths") {
        here.ter_set(upper_pos, ter_id("t_floor"));

        CHECK_FALSE(map_funcs::physical_clear_path({
            .m = here,
            .from = lower_pos,
            .to = upper_pos,
            .require_clear_path = false,
        }));
    }

    SECTION("vehicle floors block physical paths") {
        auto* veh = here.add_vehicle(vproto_id("none"), upper_pos, 0_degrees, 0, 0);

        REQUIRE(veh != nullptr);
        veh->install_part(tripoint_mnt_veh::zero(), vpart_id("frame_vertical"));
        veh->install_part(tripoint_mnt_veh::zero(), vpart_id("seat"));
        here.add_vehicle_to_cache(veh);

        CHECK_FALSE(map_funcs::physical_clear_path({
            .m = here,
            .from = lower_pos,
            .to = upper_pos,
            .require_clear_path = false,
        }));
    }

    SECTION("vehicle obstacles block physical paths") {
        const auto obstacle_pos = tripoint_bub_ms{61, 60, 2};
        auto* veh = here.add_vehicle(vproto_id("none"), obstacle_pos, 0_degrees, 0, 0);

        REQUIRE(veh != nullptr);
        veh->install_part(tripoint_mnt_veh::zero(), vpart_id("frame_vertical"));
        veh->install_part(tripoint_mnt_veh::zero(), vpart_id("windshield"));
        here.add_vehicle_to_cache(veh);

        CHECK(here.veh_at(obstacle_pos).obstacle_at_part().has_value());
        CHECK_FALSE(map_funcs::physical_clear_path({
            .m = here,
            .from = obstacle_pos + tripoint_west,
            .to = obstacle_pos + tripoint_east,
            .require_clear_path = false,
        }));
    }

    SECTION("lower-z paths cannot enter helicopter cabins through open air") {
        const auto helicopter_pos = tripoint_bub_ms{60, 60, 2};
        auto* const helicopter =
            here.add_vehicle(vproto_id("2seater2"), helicopter_pos, 0_degrees, 0, 0);

        REQUIRE(helicopter != nullptr);
        const auto seat_part =
            helicopter->part_with_feature(tripoint_mnt_veh::zero(), "SEAT", true);
        REQUIRE(seat_part != -1);
        const auto seat_pos = helicopter->bub_part_location(seat_part);

        CHECK(here.veh_at(seat_pos)->is_inside());
        CHECK_FALSE(map_funcs::physical_clear_path({
            .m = here,
            .from = seat_pos + tripoint_below + tripoint_east * 4,
            .to = seat_pos,
            .require_clear_path = false,
        }));
    }
}

TEST_CASE(
    "zombie_technician_pull_through_helicopter_windshield_is_blocked",
    "[integration][monster][vehicle]") {
    clear_all_state();
    clear_map();

    avatar& you = get_avatar();
    auto& here = get_map();
    const auto helicopter_pos = tripoint_bub_ms{60, 60, 2};
    const auto pipe_id = itype_id("pipe");
    auto* const helicopter =
        here.add_vehicle(vproto_id("2seater2"), helicopter_pos, 0_degrees, 0, 0);

    REQUIRE(helicopter != nullptr);
    const auto seat_part = helicopter->part_with_feature(tripoint_mnt_veh::zero(), "SEAT", true);
    REQUIRE(seat_part != -1);
    const auto seat_pos = helicopter->bub_part_location(seat_part);
    const auto windshield_pos = seat_pos + tripoint_east;
    const auto technician_pos = windshield_pos + tripoint_east;

    REQUIRE(here.veh_at(windshield_pos).obstacle_at_part().has_value());
    you.setpos(seat_pos);
    you.str_cur = 4;
    you.remove_primary_weapon();
    you.wield(item::spawn(pipe_id));
    REQUIRE(you.primary_weapon().typeId() == pipe_id);

    monster& technician = spawn_test_monster("mon_zombie_technician", technician_pos);
    technician.set_goal(you.bub_pos());
    REQUIRE(technician.sees(you));

    CHECK_FALSE(mattack::pull_metal_weapon(&technician));
    CHECK(you.primary_weapon().typeId() == pipe_id);
}

TEST_CASE("zombie_technician_pull_weakens_with_distance", "[integration][monster][balance]") {
    CHECK(mattack::pull_metal_weapon_success_chance(100, 0) == 100);
    CHECK(mattack::pull_metal_weapon_success_chance(100, 1) == 100);
    CHECK(mattack::pull_metal_weapon_success_chance(100, 2) == 100);
    CHECK(mattack::pull_metal_weapon_success_chance(100, 4) == 25);
    CHECK(mattack::pull_metal_weapon_success_chance(100, 12) == 2);
    CHECK(mattack::pull_metal_weapon_success_chance(0, 1) == 0);
}

TEST_CASE("zombie_technician_pull_uses_physical_clear_path", "[integration][monster][z-level]") {
    clear_all_state();
    clear_map();

    avatar& you = get_avatar();
    auto& here = get_map();
    const auto target_pos = tripoint_bub_ms{60, 60, 2};
    const auto technician_pos = target_pos + tripoint_below;
    const auto flaregun_id = itype_id("flaregun");

    you.setpos(target_pos);
    you.str_cur = 4;
    you.remove_primary_weapon();
    you.wield(item::spawn(flaregun_id));
    REQUIRE(you.primary_weapon().typeId() == flaregun_id);

    monster& technician = spawn_test_monster("mon_zombie_technician", technician_pos);
    technician.set_goal(you.bub_pos());

    SECTION("open air allows metal pulls") {
        CHECK(mattack::pull_metal_weapon(&technician));
        CHECK(you.primary_weapon().is_null());
    }

    SECTION("vehicle floors block metal pulls") {
        auto* veh = here.add_vehicle(vproto_id("none"), target_pos, 0_degrees, 0, 0);

        REQUIRE(veh != nullptr);
        veh->install_part(tripoint_mnt_veh::zero(), vpart_id("frame_vertical"));
        veh->install_part(tripoint_mnt_veh::zero(), vpart_id("seat"));
        here.add_vehicle_to_cache(veh);

        CHECK_FALSE(mattack::pull_metal_weapon(&technician));
        CHECK(you.primary_weapon().typeId() == flaregun_id);
    }
}

/// New zombies can evolve on day one, and subsequent loads keep their original schedule.
TEST_CASE("zombie_evolution_head_start_on_first_load", "[integration][monster][evolution]") {
    const auto evolution_factor = override_option("MONSTER_UPGRADE_FACTOR", "0.5");
    const auto always_evolve = override_option("ALWAYS_EVOLVE", "true");
    const auto evolution_attempts = override_option("EVOLVE_MAX_ITERS", "1");
    restore_on_out_of_scope restore_turn(calendar::turn);
    const auto first_day =
        calendar::start_of_cataclysm - time_past_midnight(calendar::start_of_cataclysm);
    calendar::turn = first_day;

    const mtype_id initial("mon_test_evolution_start");
    const mtype_id evolved("mon_test_evolution_middle");
    monster normal(initial);
    normal.on_load();
    CHECK(normal.type->id == initial);

    monster advanced(initial);
    advanced.on_load(1);
    REQUIRE(advanced.type->id == evolved);
    advanced.on_unload();

    calendar::turn += 6_hours;
    advanced.on_load();
    CHECK(advanced.type->id == evolved);

    advanced.on_unload();
    calendar::turn = first_day + 1_days;
    advanced.on_load();
    CHECK(advanced.type->id == mtype_id("debug_mon"));
}

/// Exercise the production placement, unload catch-up and corpse-raising paths for skeletal liches.
TEST_CASE(
    "skeletal_lich_survives_reload_and_raises_zombies",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    restore_on_out_of_scope restore_turn(calendar::turn);
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();

    const auto origin = tripoint_bub_ms(60, 60, 0);
    const auto corpse_pos = origin + tripoint_east * 12;
    auto& lich = spawn_test_monster("mon_skeleton_necro", origin);
    lich.process_turn();
    CHECK_FALSE(lich.is_dead());
    calendar::turn += 3_hours;
    lich.set_special("RESURRECT", 120);
    const auto submap = project_to<coords::sm>(lich.abs_pos());
    auto& world = get_overmapbuffer(lich.get_dimension());
    g->despawn_monster(lich);
    CHECK_FALSE(critter_at<monster>(origin));
    calendar::turn += 1_minutes;
    world.spawn_monster(submap);
    auto* reloaded = critter_at<monster>(origin);
    REQUIRE(reloaded);
    REQUIRE_FALSE(reloaded->is_dead());
    REQUIRE(reloaded->type->id == mtype_id("mon_skeleton_necro"));
    CHECK(reloaded->get_special_attack_cooldown("RESURRECT") == 60);

    auto& here = get_map();
    auto corpse = item::make_corpse(mtype_id("mon_zombie"), calendar::turn);
    REQUIRE(corpse->can_revive());
    corpse->activate();
    restore_on_out_of_scope restore_new_game(g->new_game);
    g->new_game = false;
    here.add_item_or_charges(corpse_pos, std::move(corpse));
    reloaded->add_effect(efftype_id("raising"), 1_minutes, bodypart_str_id::NULL_ID(), 10);
    REQUIRE(mattack::resurrect(reloaded));
    REQUIRE(critter_at<monster>(corpse_pos));
    CHECK(critter_at<monster>(corpse_pos)->type->id == mtype_id("mon_zombie"));
}

/// Verify that mixed damage gets the ward only after ordinary absorption of physical hits.
TEST_CASE("skeletal_ward_reduces_post_armor_physical_damage", "[data][zombie_encounter]") {
    monster zombie(mtype_id("mon_zombie"));
    auto baseline = damage_instance(DT_BASH, 40);
    baseline.add_damage(DT_HEAT, 40);
    auto warded = baseline;
    zombie.absorb_hit(bodypart_id("torso"), baseline);
    const auto ward = efftype_id("zombie_skeletal_ward");
    zombie.add_effect(ward, 8_seconds);
    zombie.add_effect(ward, 8_seconds);
    zombie.absorb_hit(bodypart_id("torso"), warded);
    CHECK(warded.type_damage(DT_BASH) == Approx(baseline.type_damage(DT_BASH) * 0.75));
    CHECK(warded.type_damage(DT_HEAT) == baseline.type_damage(DT_HEAT));
}

/// Compare offensive and support cooldowns under a tick that spans several calendar turns.
TEST_CASE("zombie_frenzy_accelerates_only_offensive_cooldowns", "[data][zombie_encounter]") {
    monster brute(mtype_id("mon_zombie_brute_frenzy"));
    brute.set_special("smash", 30);
    brute.set_special("ZOMBIE_FRENZY", 30);
    brute.add_effect(efftype_id("zombie_frenzy"), 12_seconds);
    brute.batch_turns(3);
    CHECK(brute.get_special_attack_cooldown("smash") == 26);
    brute.batch_turns(3);
    CHECK(brute.get_special_attack_cooldown("smash") == 21);
    CHECK(brute.get_special_attack_cooldown("ZOMBIE_FRENZY") == 24);
}

/// Join only eligible zombies to a detected attack and override an unrelated sound destination.
TEST_CASE(
    "zombie_shriek_recruits_idle_hostile_allies", "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& player = get_avatar();
    player.setpos(origin + tripoint_east);
    auto& shrieker = spawn_test_monster("mon_zombie_shrieker", origin);
    auto& nearby = spawn_test_monster("mon_zombie", origin + tripoint_west * 10);
    auto& distant = spawn_test_monster("mon_zombie", origin + tripoint_west * 21);
    auto& pet = spawn_test_monster("mon_zombie", origin + tripoint_north);
    auto& outsider = spawn_test_monster("mon_cow", origin + tripoint_south);
    pet.make_pet();
    nearby.wander_to(origin + tripoint_west * 15, 10);
    REQUIRE_FALSE(mattack::shriek(&shrieker));
    shrieker.set_dest(player.bub_pos());
    REQUIRE(mattack::shriek(&shrieker));
    CHECK(nearby.move_target() == player.bub_pos());
    CHECK(distant.is_wandering());
    CHECK(pet.is_wandering());
    CHECK(outsider.is_wandering());
    CHECK_FALSE(nearby.has_effect(efftype_id("command_buff")));
}

/// Exhaust an offspring budget without relying on the random choice of a specific spawn tile.
TEST_CASE(
    "brood_zombie_reinforcement_budget_counts_real_placements",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& player = get_avatar();
    player.setpos(origin + tripoint_east);
    auto& brood = spawn_test_monster("mon_zombie_brood", origin);
    brood.set_dest(player.bub_pos());
    auto& here = get_map();
    for (const auto& pos : here.points_in_radius(origin, 3, 0)) {
        if (pos != origin && pos != player.bub_pos()) { here.ter_set(pos, ter_id("t_wall")); }
    }
    REQUIRE_FALSE(mattack::zombie_release_brood(&brood));
    CHECK(brood.reinforcements_spawned == 0);

    build_test_map(ter_id("t_floor"));
    for (int count = 2; count <= 8; count += 2) {
        REQUIRE(mattack::zombie_release_brood(&brood));
        CHECK(brood.reinforcements_spawned == count);
    }
    CHECK_FALSE(mattack::zombie_release_brood(&brood));
    int offspring = 0;
    for (const monster& other : creature_iteration::all_monsters()) {
        if (other.type->id != mtype_id("mon_spawn_raptor")) { continue; }
        ++offspring;
        CHECK(rl_dist(other.bub_pos(), origin) <= 3);
        CHECK(other.attitude_to(brood) == Attitude::A_FRIENDLY);
        CHECK(other.attitude_to(player) == Attitude::A_HOSTILE);
    }
    CHECK(offspring == 8);

    restore_on_out_of_scope restore_turn(calendar::turn);
    const auto submap = project_to<coords::sm>(brood.abs_pos());
    auto& world = get_overmapbuffer(brood.get_dimension());
    g->despawn_monster(brood);
    calendar::turn += 30_seconds;
    world.spawn_monster(submap);
    auto* reloaded = critter_at<monster>(origin);
    REQUIRE(reloaded);
    REQUIRE(reloaded->type->id == mtype_id("mon_zombie_brood"));
    CHECK(reloaded->reinforcements_spawned == 8);
    reloaded->set_dest(player.bub_pos());
    CHECK_FALSE(mattack::zombie_release_brood(reloaded));
}

/// Preserve spent reinforcements and support effects through save and polymorph.
TEST_CASE(
    "zombie_reinforcement_budget_survives_serialization_and_evolution",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();
    auto& screecher = spawn_test_monster("mon_zombie_screecher", tripoint_bub_ms(60, 60, 0));
    const auto frenzy = efftype_id("zombie_frenzy");
    screecher.reinforcements_spawned = 12;
    screecher.add_effect(frenzy, 12_seconds);
    screecher.on_unload();

    std::ostringstream serialized;
    JsonOut out(serialized);
    screecher.serialize(out);
    std::istringstream stream(serialized.str());
    JsonIn in(stream);
    monster loaded;
    loaded.deserialize(in);
    CHECK(loaded.reinforcements_spawned == 12);
    CHECK(loaded.get_effect_dur(frenzy) == 12_seconds);
    loaded.poly(mtype_id("mon_banshee"));
    CHECK(loaded.reinforcements_spawned == 12);
}

/// Healing targets the eight most injured allies and leaves the assembler's health alone.
TEST_CASE(
    "cadaver_assembler_heals_the_most_injured_zombies",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& assembler = spawn_test_monster("mon_zombie_conjoiner", origin);
    assembler.set_hp(1);
    REQUIRE_FALSE(mattack::zombie_heal_allies(&assembler));
    auto& lightly_hurt = spawn_test_monster("mon_zombie", origin + tripoint_south);
    lightly_hurt.set_hp(lightly_hurt.get_hp_max() - 1);

    auto wounded = std::vector<monster*>{};
    for (int i = -4; i < 4; ++i) {
        auto& zombie = spawn_test_monster("mon_zombie", origin + tripoint_rel_ms(i, -2, 0));
        zombie.set_hp(1);
        wounded.push_back(&zombie);
    }
    REQUIRE(mattack::zombie_heal_allies(&assembler));
    for (const auto* zombie : wounded) { CHECK(zombie->get_hp() == 6); }
    CHECK(lightly_hurt.get_hp() == lightly_hurt.get_hp_max() - 1);
    CHECK(assembler.get_hp() == 1);
    for (auto* zombie : wounded) { zombie->set_hp(zombie->get_hp_max()); }

    REQUIRE(mattack::zombie_heal_allies(&assembler));
    CHECK(lightly_hurt.get_hp() == lightly_hurt.get_hp_max());
    CHECK_FALSE(mattack::zombie_heal_allies(&assembler));
}

/// A fragmenting brute releases its offspring once and creates an ineligible corpse.
TEST_CASE(
    "fragmenting_brute_death_releases_three_offspring_once",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& brute = spawn_test_monster("mon_zombie_brute_fragmenting", origin);
    brute.set_hp(0);
    brute.die(nullptr);
    brute.die(nullptr);
    int crawlers = 0;
    int impalers = 0;
    for (const monster& other : creature_iteration::all_monsters()) {
        if (other.type->id == mtype_id("mon_zombie_gasbag_crawler")) { ++crawlers; }
        if (other.type->id == mtype_id("mon_zombie_gasbag_impaler")) { ++impalers; }
    }
    CHECK(crawlers == 2);
    CHECK(impalers == 1);
    bool found_corpse = false;
    for (const auto* item : get_map().i_at(origin)) {
        if (item->is_corpse()) {
            CHECK_FALSE(item->can_revive());
            found_corpse = true;
        }
    }
    CHECK(found_corpse);
}

/// Compare movement on affected ground, beyond a wall, and after deterministic field expiry.
TEST_CASE(
    "hulk_ground_slam_is_temporary_and_respects_walls",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    const auto origin = tripoint_bub_ms(60, 60, 0);
    const auto affected = origin + tripoint_east;
    const auto behind_wall = origin + tripoint_west * 2;
    const auto field = field_type_id("fd_unstable_ground");
    auto& player = get_avatar();
    player.setpos(origin + tripoint_east * 2);
    auto& hulk = spawn_test_monster("mon_zombie_hulk", origin);
    hulk.set_dest(player.bub_pos());
    auto& here = get_map();
    here.ter_set(origin + tripoint_west, ter_id("t_wall"));
    const auto terrain_before = here.ter(affected);
    const auto cost_before = here.combined_movecost(origin, affected);
    const auto hulk_cost = hulk.calc_movecost(origin, affected);
    REQUIRE(mattack::zombie_ground_slam(&hulk));
    CHECK(here.get_field_intensity(affected, field) == 1);
    CHECK(here.get_field_intensity(behind_wall, field) == 0);
    CHECK(here.ter(affected) == terrain_before);
    CHECK(here.combined_movecost(origin, affected) == cost_before * 3 / 2);
    CHECK(hulk.calc_movecost(origin, affected) == hulk_cost);
    REQUIRE(mattack::zombie_ground_slam(&hulk));
    CHECK(here.get_field_intensity(affected, field) == 1);

    auto* submap = here.get_submap_at(affected);
    REQUIRE(submap);
    const auto abs = project_to<coords::sm>(map_local_to_abs(here, affected));
    {
        const auto tick = action_time_scale::scoped_calendar_turns_this_tick(14);
        process_fields_in_submap(player.get_dimension(), *submap, abs, MAPBUFFER);
    }
    CHECK(here.get_field_intensity(affected, field) == 1);
    {
        const auto tick = action_time_scale::scoped_calendar_turns_this_tick(1);
        process_fields_in_submap(player.get_dimension(), *submap, abs, MAPBUFFER);
    }
    CHECK(here.get_field_intensity(affected, field) == 0);
    CHECK(here.combined_movecost(origin, affected) == cost_before);
}

/// Check the sonic wave needs a detected target and arrives at a traversable distance.
TEST_CASE(
    "screecher_reinforcements_require_detection_and_arrive_at_range",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& player = get_avatar();
    player.setpos(origin + tripoint_east * 2);
    auto& screecher = spawn_test_monster("mon_zombie_screecher", origin);
    auto& here = get_map();
    here.ter_set(origin + tripoint_east, ter_id("t_wall"));
    here.build_map_cache(0, true);
    screecher.set_dest(player.bub_pos());
    REQUIRE_FALSE(mattack::zombie_call_reinforcements(&screecher));
    CHECK(screecher.reinforcements_spawned == 0);
    here.ter_set(origin + tripoint_east, ter_id("t_floor"));
    here.build_map_cache(0, true);

    REQUIRE(mattack::zombie_call_reinforcements(&screecher));
    CHECK(screecher.reinforcements_spawned >= 2);
    CHECK(screecher.reinforcements_spawned <= 4);
    int found = 0;
    for (const monster& ally : creature_iteration::all_monsters()) {
        if (&ally == &screecher) { continue; }
        ++found;
        const auto distance = rl_dist(origin, ally.bub_pos());
        CHECK(distance >= 12);
        CHECK(distance <= 24);
        CHECK(here.passable(ally.bub_pos()));
        if (player.sees(ally.bub_pos())) { CHECK(rl_dist(player.bub_pos(), ally.bub_pos()) >= 18); }
    }
    CHECK(found == screecher.reinforcements_spawned);
}

/// Exercise the real ordinary melee and damage paths with a controlled hit or miss.
TEST_CASE(
    "zombie_conduit_damage_obeys_melee_hit_and_electrical_immunity",
    "[integration][monster][zombie_encounter]") {
    class melee_target: public monster {
    public:
        melee_target(bool hit, bool immune)
            : monster(mtype_id("mon_zombie_hulk")),
              hit(hit),
              immune(immune) {}

        auto deal_melee_attack(Creature*, int) -> int override { return hit ? 10 : -1; }
        auto is_immune_damage(damage_type type) const -> bool override {
            if (type == DT_ELECTRIC) { return immune; }
            return monster::is_immune_damage(type);
        }
        auto deal_melee_hit(
            Creature* source, int, bool, const damage_instance& dam, dealt_damage_instance& dealt)
            -> void override {
            dealt = deal_damage(source, bodypart_id("torso"), dam);
            dealt.bp_hit = bodypart_str_id("torso");
            electric_damage = dealt.type_damage(DT_ELECTRIC);
        }

        int electric_damage = 0;

    private:
        bool hit;
        bool immune;
    };

    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& zombie = spawn_test_monster("mon_zombie", origin);
    const auto effect = efftype_id("zombie_conductive_empowerment");
    zombie.add_effect(effect, 12_seconds);
    zombie.add_effect(effect, 12_seconds);
    const bool hit = GENERATE(true, false);
    const bool immune = GENERATE(true, false);
    melee_target defender(hit, immune);
    defender.spawn(origin + tripoint_east);
    zombie.melee_attack(defender, 10.0f);
    CHECK(defender.electric_damage == (hit && !immune ? 6 : 0));
}

/// Confirm a persisted schedule advances with time away and remains stable for repeated visits.
TEST_CASE(
    "discovered_zombie_evolution_survives_serialization", "[integration][monster][evolution]") {
    const auto evolution_factor = override_option("MONSTER_UPGRADE_FACTOR", "0.5");
    const auto always_evolve = override_option("ALWAYS_EVOLVE", "true");
    const auto evolution_attempts = override_option("EVOLVE_MAX_ITERS", "1");
    restore_on_out_of_scope restore_turn(calendar::turn);
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    calendar::turn = calendar::start_of_cataclysm + 1_seconds;
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();
    auto& zombie = spawn_test_monster("mon_test_evolution_start", tripoint_bub_ms(60, 60, 0));
    zombie.on_load();
    const int scheduled_day = zombie.get_upgrade_time();
    REQUIRE(scheduled_day >= 0);
    for (int i = 0; i < 3; ++i) {
        zombie.on_unload();
        zombie.on_load();
        CHECK(zombie.get_upgrade_time() == scheduled_day);
        CHECK(zombie.type->id == mtype_id("mon_test_evolution_start"));
    }
    zombie.on_unload();
    std::ostringstream serialized;
    JsonOut out(serialized);
    zombie.serialize(out);
    std::istringstream stream(serialized.str());
    JsonIn in(stream);
    monster loaded;
    loaded.deserialize(in);
    REQUIRE(loaded.get_upgrade_time() == scheduled_day);
    calendar::turn += 1_days;
    loaded.on_load();
    CHECK(loaded.type->id == mtype_id("mon_test_evolution_middle"));

    const auto pos = zombie.bub_pos();
    const auto submap = project_to<coords::sm>(zombie.abs_pos());
    const auto dimension = zombie.get_dimension();
    zombie.set_hp(0);
    zombie.die(nullptr);
    g->on_submap_unloaded(submap, dimension);
    get_overmapbuffer(dimension).spawn_monster(submap);
    CHECK_FALSE(critter_at<monster>(pos));
}

/// A scaled gameplay tick applies the same partial Frenzy recovery as calendar catch-up.
TEST_CASE(
    "zombie_frenzy_recovers_cooldowns_on_scaled_gameplay_ticks",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();
    auto& brute = spawn_test_monster("mon_zombie_brute_frenzy", tripoint_bub_ms(60, 60, 0));
    brute.set_special("smash", 30);
    brute.set_special("ZOMBIE_FRENZY", 30);
    brute.add_effect(efftype_id("zombie_frenzy"), 12_seconds);
    const auto tick = action_time_scale::scoped_calendar_turns_this_tick(3);
    brute.process_turn();
    CHECK(brute.get_special_attack_cooldown("smash") == 26);
    brute.process_turn();
    CHECK(brute.get_special_attack_cooldown("smash") == 21);
    CHECK(brute.get_special_attack_cooldown("ZOMBIE_FRENZY") == 24);
}

/// An engaged zombie can trigger allied support even while the caster cannot see its target.
TEST_CASE(
    "zombie_support_pulses_reach_allies_without_caster_target_visibility",
    "[integration][monster][zombie_encounter]") {
    using pulse = std::tuple<const char*, bool (*)(monster*), const char*, time_duration>;
    const auto [id, cast, buff, duration] = GENERATE(
        pulse("mon_skeleton_guardian", mattack::zombie_skeletal_ward, "zombie_skeletal_ward",
              8_seconds),
        pulse("mon_zombie_brute_frenzy", mattack::zombie_frenzy, "zombie_frenzy", 12_seconds),
        pulse("mon_zombie_conduit", mattack::zombie_conductive_empowerment,
              "zombie_conductive_empowerment", 12_seconds));

    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& player = get_avatar();
    player.setpos(origin + tripoint_east * 2);
    auto& caster = spawn_test_monster(id, origin);
    auto& engaged = spawn_test_monster("mon_zombie", origin + tripoint_rel_ms(1, 1, 0));
    auto& blocked = spawn_test_monster("mon_zombie", origin + tripoint_west * 2);
    auto& here = get_map();
    here.ter_set(origin + tripoint_east, ter_id("t_wall"));
    here.ter_set(origin + tripoint_west, ter_id("t_wall"));
    here.build_map_cache(0, true);
    CHECK_FALSE(caster.sees(player));
    CHECK_FALSE(cast(&caster));

    engaged.set_dest(player.bub_pos());
    REQUIRE(engaged.attack_target() == &player);
    REQUIRE(cast(&caster));
    const auto effect = efftype_id(buff);
    CHECK(engaged.get_effect_dur(effect) == duration);
    CHECK_FALSE(blocked.has_effect(effect));
    CHECK_FALSE(caster.has_effect(effect));
}
