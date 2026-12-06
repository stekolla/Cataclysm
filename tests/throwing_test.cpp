#include "../src/map/map.h"
#include "avatar.h"
#include "ballistics.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "character/progression_limits.h"
#include "coordinates.h"
#include "creature_throw.h"
#include "damage.h"
#include "game.h"
#include "game_constants.h"
#include "inventory.h"
#include "item.h"
#include "line.h"
#include "map_helpers.h"
#include "material.h"
#include "monster.h"
#include "npc.h"
#include "player.h"
#include "player_helpers.h"
#include "projectile.h"
#include "ranged.h"
#include "rng.h"
#include "state_helpers.h"
#include "trap.h"
#include "type_id.h"
#include "units_mass.h"
#include "vehicle/vehicle_throw.h"

#include <algorithm>
#include <list>
#include <memory>
#include <vector>

TEST_CASE("throwing distance test", "[data][throwing][balance]") {
    auto thrower = npc{};
    thrower.str_max = 10;
    thrower.set_str_bonus(0);
    thrower.set_skill_level(skill_id("throw"), 4);
    item& grenade = *item::spawn_temporary("grenade");
    CHECK(thrower.throw_range(grenade) >= 30);
    CHECK(thrower.throw_range(grenade) <= 35);
}

TEST_CASE("throwing heavier items scales with strength", "[data][throwing][balance]") {
    auto thrower = npc{};
    thrower.set_skill_level(skill_id("throw"), 4);
    item& bronze_anvil = *item::spawn_temporary("anvil_bronze");

    thrower.str_max = 8;
    thrower.set_str_bonus(0);
    const auto weak_range = thrower.throw_range(bronze_anvil);
    thrower.str_max = 14;
    thrower.set_str_bonus(0);
    CHECK(weak_range < thrower.throw_range(bronze_anvil));
}

TEST_CASE("grabbed creature throw stamina cost is bounded", "[unit][throwing][balance]") {
    CHECK(creature_throw::grabbed_stamina_cost(1.0f) == creature_throw::min_stamina_cost);
    CHECK(creature_throw::grabbed_stamina_cost(1000.0f) == creature_throw::max_stamina_cost);
}

TEST_CASE(
    "grabbed creature throw velocity follows selected distance", "[unit][throwing][balance]") {
    CHECK(creature_throw::grabbed_throw_velocity(1) == 10.0f);
    CHECK(creature_throw::grabbed_throw_velocity(3) == 30.0f);
    CHECK(creature_throw::grabbed_throw_velocity(15) == 150.0f);
}

TEST_CASE("grabbed creature throw eligibility follows size class", "[unit][throwing][balance]") {
    const auto medium_player_size = creature_size::medium;

    CHECK(creature_throw::can_throw_grabbed_creature_size(
        medium_player_size, 8, creature_size::small));
    CHECK_FALSE(creature_throw::can_throw_grabbed_creature_size(
        medium_player_size, 8, creature_size::medium));
    CHECK(creature_throw::can_throw_grabbed_creature_size(
        medium_player_size, creature_throw::equal_size_throw_min_str, creature_size::medium));
    CHECK_FALSE(creature_throw::can_throw_grabbed_creature_size(
        medium_player_size, 15, creature_size::large));
    CHECK(creature_throw::can_throw_grabbed_creature_size(
        medium_player_size, creature_throw::larger_size_throw_min_str, creature_size::large));
    CHECK_FALSE(creature_throw::can_throw_grabbed_creature_size(
        medium_player_size, 19, creature_size::huge));
    CHECK(creature_throw::can_throw_grabbed_creature_size(
        medium_player_size, creature_throw::much_larger_size_throw_min_str, creature_size::huge));

    const auto small_player_size = creature_size::small;
    CHECK_FALSE(
        creature_throw::can_throw_grabbed_creature_size(small_player_size, 20, creature_size::huge));
}

TEST_CASE("vehicle throw strength thresholds follow mass", "[unit][throwing][balance]") {
    CHECK(vehicle_throw::strength_requirement(20_kilogram) == 1);
    CHECK(vehicle_throw::strength_requirement(1000_kilogram) == 10);
    CHECK(vehicle_throw::strength_requirement(3000_kilogram) == 30);
}

TEST_CASE("vehicle throw effective strength drops below large size", "[unit][throwing][balance]") {
    CHECK(vehicle_throw::strength_penalty(creature_size::huge) == 0);
    CHECK(vehicle_throw::strength_penalty(creature_size::large) == 0);
    CHECK(vehicle_throw::strength_penalty(creature_size::medium) == 5);
    CHECK(vehicle_throw::strength_penalty(creature_size::small) == 10);
    CHECK(vehicle_throw::strength_penalty(creature_size::tiny) == 15);

    CHECK(vehicle_throw::effective_throw_strength(creature_size::large, 12) == 12);
    CHECK(vehicle_throw::effective_throw_strength(creature_size::medium, 12) == 7);
    CHECK(vehicle_throw::effective_throw_strength(creature_size::small, 12) == 2);
    CHECK(vehicle_throw::effective_throw_strength(creature_size::tiny, 12) == 0);
}

TEST_CASE(
    "vehicle throw range grows slowly past the weight threshold", "[unit][throwing][balance]") {
    CHECK(vehicle_throw::throw_range(0, 1) == 0);
    CHECK(vehicle_throw::throw_range(1, 1) == 1);
    CHECK(vehicle_throw::throw_range(5, 1) == 3);
    CHECK(vehicle_throw::throw_range(6, 1) == 3);
    CHECK(vehicle_throw::throw_range(20, 10) == 6);
    CHECK(vehicle_throw::throw_range(22, 10) == 7);
    CHECK(vehicle_throw::throw_range(30, 30) == 1);
    CHECK(vehicle_throw::throw_range(35, 30) == 3);
    CHECK(vehicle_throw::throw_range(38, 30) == 5);
    CHECK(vehicle_throw::throw_range(50, 30) == 11);
    CHECK(vehicle_throw::throw_range(99, 1) == vehicle_throw::max_throw_range);
}

TEST_CASE("vehicle shove velocity stays bounded", "[unit][throwing][balance]") {
    CHECK(vehicle_throw::shove_velocity(0, 1) == vehicle_throw::base_shove_velocity);
    CHECK(vehicle_throw::shove_velocity(1, 1) == vehicle_throw::base_shove_velocity);
    CHECK(
        vehicle_throw::shove_velocity(2, 1)
        == vehicle_throw::base_shove_velocity + vehicle_throw::shove_velocity_per_excess_strength);
    CHECK(vehicle_throw::shove_velocity(10, 1) == vehicle_throw::max_shove_velocity);
    CHECK(vehicle_throw::shove_velocity(99, 1) == vehicle_throw::max_shove_velocity);
}

TEST_CASE("lighter flung creatures are worse at breaking obstacles", "[unit][throwing][balance]") {
    constexpr auto velocity = 30.0f;

    const auto squirrel_damage =
        creature_throw::flung_creature_bash_damage(creature_size::tiny, 1000, velocity);
    const auto zombie_damage =
        creature_throw::flung_creature_bash_damage(creature_size::medium, 80000, velocity);

    CHECK(squirrel_damage < zombie_damage);
    CHECK(squirrel_damage == 3);
    CHECK(zombie_damage == 39);
}

TEST_CASE(
    "flung creatures only trigger landing traps if they cannot fly",
    "[integration][throwing][trap]") {
    clear_all_state();
    // Use a fixed player position so the test is independent of whatever
    // position prior tests in the same process left the avatar at.
    ::get_avatar().setpos(tripoint_bub_ms{10, 10, 0});
    // Moving the avatar can load submaps outside the previously cleared area.
    clear_map();
    // Deterministic seed: fling_creature consumes RNG, and the test outcome
    // depends on the RNG state inherited from prior tests in the same process.
    rng_set_engine_seed(1U);

    auto& here = ::get_player_map();
    const auto start = tripoint_bub_ms{40, 30, 0};
    const auto landing = tripoint_bub_ms{41, 30, 0};
    const auto beartrap = trap_str_id("tr_beartrap");
    const auto effect_beartrap = efftype_id("beartrap");

    here.ter_set(start, ter_id("t_floor"));
    here.ter_set(landing, ter_id("t_floor"));
    here.trap_set(landing, beartrap);
    REQUIRE_FALSE(here.tr_at(landing).is_null());

    SECTION("non-flying creatures land on traps") {
        auto& zombie = spawn_test_monster("mon_zombie", start);

        g->fling_creature(&zombie, coord_to_angle(start, landing), 10.0f);

        CHECK(zombie.bub_pos() == landing);
        // Beartraps have remove_on_trigger: true, so a triggered trap is gone.
        CHECK(here.tr_at(landing).is_null());
        CHECK(zombie.has_effect(effect_beartrap));
    }

    SECTION("flying creatures recover before landing") {
        auto& bat = spawn_test_monster("mon_bat", start);
        REQUIRE(bat.flies());

        g->fling_creature(&bat, coord_to_angle(start, landing), 10.0f);

        CHECK(bat.bub_pos() == landing);
        // Flying creatures recover and don't trigger the trap.
        CHECK_FALSE(here.tr_at(landing).is_null());
        CHECK_FALSE(bat.has_effect(effect_beartrap));
    }
}

TEST_CASE(
    "flung creatures take damage when they slam into a wall", "[integration][throwing][impact]") {
    clear_all_state();
    ::get_avatar().setpos(tripoint_bub_ms{10, 10, 0});
    // Moving the avatar can load submaps outside the previously cleared area.
    clear_map();

    auto& here = ::get_player_map();
    const auto source = tripoint_bub_ms{40, 30, 0};
    const auto target = tripoint_bub_ms{41, 30, 0};
    const auto landing = tripoint_bub_ms{42, 30, 0};
    const auto wall = tripoint_bub_ms{43, 30, 0};

    here.ter_set(source, ter_id("t_floor"));
    here.ter_set(target, ter_id("t_floor"));
    here.ter_set(landing, ter_id("t_floor"));
    here.ter_set(wall, ter_id("t_test_indestructible_wall"));
    REQUIRE(here.impassable(wall));
    REQUIRE_FALSE(here.is_bashable(wall));

    auto& zombie = spawn_test_monster("mon_zombie", target);
    const auto hp_before = zombie.get_hp();

    g->fling_creature(&zombie, coord_to_angle(source, target), 30.0f);

    CHECK(zombie.bub_pos() == landing);
    CHECK(zombie.get_hp() < hp_before);
}

TEST_CASE("flung creatures stop at the reality bubble edge", "[integration][throwing][bubble]") {
    clear_all_state();
    clear_map();

    auto& here = get_map();
    const auto bubble_mapsize = 2 * g_reality_bubble_size + 3;
    const auto bubble_edge_x = SEEX * bubble_mapsize - 1;
    const auto bubble_mid_y = SEEY * bubble_mapsize / 2;
    const auto start = tripoint_bub_ms{bubble_edge_x - 1, bubble_mid_y, 0};
    const auto edge = tripoint_bub_ms{bubble_edge_x, bubble_mid_y, 0};

    here.ter_set(start, ter_id("t_floor"));
    here.ter_set(edge, ter_id("t_floor"));
    REQUIRE(is_in_reality_bubble_bounds(edge));

    auto& zombie = spawn_test_monster("mon_zombie", start);

    g->fling_creature(&zombie, coord_to_angle(start, start + tripoint_east), 30.0f);

    CHECK(zombie.bub_pos() == edge);
}

/// Check that skill improves aim and that a thrown item lands and damages a real map target.
TEST_CASE("basic_throwing_sanity_tests", "[integration][throwing]") {
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& thrower = get_avatar();
    const auto start = tripoint_bub_ms(g_half_mapsize_x, g_half_mapsize_y, 0);
    thrower.setpos(start);
    thrower.set_moves(1000);
    thrower.set_stamina(thrower.get_stamina_max());
    auto& target = spawn_test_monster("debug_mon", start + tripoint_rel_ms::east());
    auto thrown = item::spawn("rock");
    const auto throwing = skill_id("throw");
    thrower.set_skill_level(throwing, 0);
    const auto untrained = ranged::throwing_dispersion(thrower, *thrown, &target, false);
    thrower.set_skill_level(throwing, MAX_SKILL);
    CHECK(ranged::throwing_dispersion(thrower, *thrown, &target, false) < untrained);

    rng_set_engine_seed(1);
    const auto starting_hp = target.get_hp();
    const auto attack =
        ranged::throw_item(thrower, target.bub_pos(), std::move(thrown), std::nullopt);
    CHECK(attack.hit_critter == &target);
    CHECK(target.get_hp() < starting_hp);
}

TEST_CASE("time_to_throw_independent_of_number_of_projectiles", "[data][throwing][balance]") {
    auto p = avatar{};
    p.set_body();
    p.set_stamina(p.get_stamina_max());

    detached_ptr<item> det = item::spawn("throwing_stick", calendar::turn, 10);
    item& thrown = *det;
    REQUIRE(thrown.charges > 1);
    REQUIRE(thrown.count_by_charges());
    p.wield(std::move(det));
    int initial_moves = -1;
    while (thrown.charges > 0) {
        const int cost = ranged::throw_cost(p, thrown);
        if (initial_moves < 0) {
            initial_moves = cost;
        } else {
            CHECK(initial_moves == cost);
        }
        thrown.charges--;
    }
}
