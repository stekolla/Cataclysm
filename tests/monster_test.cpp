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
#include "options_helpers.h"
#include "overmap/overmapbuffer.h"
#include "player.h"
#include "state_helpers.h"
#include "type_id.h"
#include "units_angle.h"
#include "vehicle/vehicle.h"

#include <algorithm>
#include <limits>
#include <ranges>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

TEST_CASE(
    "monster death drops can append to or clear inherited groups", "[data][monster][death_drops]") {
    const auto appended = mtype_id("mon_test_death_drops_append");
    CHECK(
        appended->death_drops
        == std::vector<item_group_id>{
            item_group_id("test_monster_death_drop_base"),
            item_group_id("test_monster_death_drop_append"),
        });
    CHECK(mtype_id("mon_test_death_drops_clear")->death_drops.empty());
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
    "[data][monster][hallucination]") {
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

TEST_CASE("MONSTER_SPEED scales monster move credit", "[data][monster][speed]") {
    const auto global_speed_percent = 51;
    const auto monster_speed_percent = 67;
    const auto global_speed_option =
        override_option("TIME_ACTION_SCALE", std::to_string(global_speed_percent));
    const auto monster_speed_option =
        override_option("MONSTER_SPEED", std::to_string(monster_speed_percent));

    auto test_monster = monster(mtype_id("debug_mon"));
    const auto base_speed = test_monster.get_speed_base();
    const auto monster_tick_factor = action_time_scale::monster_tick_action_factor();
    REQUIRE(base_speed == test_monster.type->speed);
    CHECK(
        action_time_scale::monster_action_factor() == global_speed_percent * monster_speed_percent);
    CHECK(test_monster.get_moves()
          == base_speed * monster_tick_factor / action_time_scale::factor_denominator);

    // The individual credits round down, but together their remainders add a move.
    const auto turn_count = 5;
    for (int i = 0; i < turn_count; ++i) { test_monster.process_turn(); }

    CHECK(test_monster.get_moves()
          == base_speed * monster_tick_factor * (turn_count + 1)
                 / action_time_scale::factor_denominator);
    CHECK(test_monster.get_speed_base() == base_speed);
}

TEST_CASE("monster ammo slots accept configured alternate ammo items", "[data][monster][ammo]") {
    auto test_monster = monster(mtype_id("mon_test_ammo_variants"));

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
    "[data][monster][ammo]") {
    auto test_monster = monster(mtype_id("mon_test_gun_ammo_compat"));
    const auto slot_items = test_monster.ammo_slot_items(itype_id("9mmfmj"));

    CHECK(std::ranges::contains(slot_items, itype_id("9mmfmj")));
    CHECK(std::ranges::contains(slot_items, itype_id("9mm")));
    CHECK(slot_items.size() > 1);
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

TEST_CASE("weapon pull success decreases with distance", "[unit][monster]") {
    const auto near = mattack::pull_metal_weapon_success_chance(100, 1);
    const auto far = mattack::pull_metal_weapon_success_chance(100, 4);
    CHECK(near == 100);
    CHECK(far > 0);
    CHECK(far < near);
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
TEST_CASE("zombie_evolution_head_start_on_first_load", "[data][monster][evolution]") {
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
    restore_on_out_of_scope restore_new_game(g->new_game);
    g->new_game = false;
    const auto zombie_type = mtype_id("mon_zombie");
    const auto raising = efftype_id("raising");
    const auto kill_zombie = [](monster& victim) {
        victim.set_hp(0);
        victim.die(nullptr);
        g->cleanup_dead();
    };
    kill_zombie(spawn_test_monster(zombie_type.str(), corpse_pos));
    const auto corpse_at = [&]() -> item* {
        for (auto* it : here.i_at(corpse_pos)) {
            if (it->is_corpse()) { return it; }
        }
        return nullptr;
    };
    const auto* corpse = corpse_at();
    REQUIRE(corpse);
    REQUIRE(corpse->can_be_resurrected());
    REQUIRE(corpse->damage_level(4) == 0);
    const int first_charge = divide_round_up(zombie_type->hp, 60);
    const int second_charge = divide_round_up(2 * zombie_type->hp, 60);
    REQUIRE(first_charge < second_charge);
    reloaded->add_effect(raising, 1_minutes, bodypart_str_id::NULL_ID(), first_charge);
    REQUIRE(mattack::resurrect(reloaded));
    auto* raised = critter_at<monster>(corpse_pos);
    REQUIRE(raised);
    CHECK(raised->type->id == zombie_type);
    CHECK(raised->resurrection_count == 1);
    CHECK(raised->no_extra_death_drops);
    CHECK_FALSE(corpse_at());

    std::ostringstream serialized_monster;
    JsonOut monster_out(serialized_monster);
    raised->serialize(monster_out);
    std::istringstream monster_stream(serialized_monster.str());
    JsonIn monster_in(monster_stream);
    monster loaded_zombie;
    loaded_zombie.deserialize(monster_in);
    CHECK(loaded_zombie.resurrection_count == 1);

    here.i_clear(corpse_pos);
    kill_zombie(*raised);
    const auto* second_corpse = corpse_at();
    REQUIRE(second_corpse);
    CHECK(here.i_at(corpse_pos).size() == 1);
    std::ostringstream serialized_corpse;
    JsonOut corpse_out(serialized_corpse);
    second_corpse->serialize(corpse_out);
    std::istringstream corpse_stream(serialized_corpse.str());
    JsonIn corpse_in(corpse_stream);
    auto loaded_corpse = item::make_corpse(zombie_type, calendar::turn);
    loaded_corpse->deserialize(corpse_in);
    here.i_clear(corpse_pos);
    REQUIRE_FALSE(here.add_item_or_charges(corpse_pos, std::move(loaded_corpse)));

    auto& necromancer = spawn_test_monster("mon_zombie_necro", origin + tripoint_south);
    const auto try_raise = [&](int charge) {
        necromancer.remove_effect(raising);
        necromancer.add_effect(raising, 1_minutes, bodypart_str_id::NULL_ID(), charge);
        return mattack::resurrect(&necromancer);
    };
    CHECK_FALSE(try_raise(second_charge - 1));
    REQUIRE(corpse_at());
    CHECK_FALSE(critter_at<monster>(corpse_pos));
    REQUIRE(try_raise(second_charge));
    const auto* raised_again = critter_at<monster>(corpse_pos);
    REQUIRE(raised_again);
    CHECK(raised_again->resurrection_count == 2);
    CHECK_FALSE(corpse_at());
}

// Resurrection checks both the live creature tracker and map item stacks.
TEST_CASE("necromancer_charge_follows_viable_corpses", "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    restore_on_out_of_scope restore_new_game(g->new_game);
    g->new_game = false;
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();

    const auto origin = tripoint_bub_ms(60, 60, 0);
    const auto first = origin + tripoint_east;
    const auto second = origin + tripoint_south;
    auto& caster = spawn_test_monster("mon_zombie_necro", origin);
    auto& here = get_map();
    const auto zombie = mtype_id("mon_zombie");
    const auto raising = efftype_id("raising");
    REQUIRE_FALSE(here.add_item_or_charges(first, item::make_corpse(zombie, calendar::turn)));
    caster.set_moves(0);
    REQUIRE_FALSE(mattack::resurrect(&caster));
    REQUIRE(caster.has_effect(raising));
    caster.remove_effect(raising);
    caster.add_effect(raising, 1_minutes, bodypart_str_id::NULL_ID(), 100);
    here.i_at(first).only_item().set_flag(flag_id("PULPED"));
    SECTION("charge can be spent on another corpse") {
        REQUIRE_FALSE(here.add_item_or_charges(second, item::make_corpse(zombie, calendar::turn)));
        REQUIRE(mattack::resurrect(&caster));
        CHECK(critter_at<monster>(second));
        CHECK_FALSE(critter_at<monster>(first));
        CHECK_FALSE(caster.has_effect(raising));
    }
    SECTION("destroyed or butchered targets cannot consume charge") {
        auto burned = item::make_corpse(zombie, calendar::turn);
        burned->burnt = zombie->hp;
        REQUIRE_FALSE(burned->can_be_resurrected());
        REQUIRE_FALSE(here.add_item_or_charges(second, std::move(burned)));
        auto butchered = item::make_corpse(zombie, calendar::turn);
        butchered->set_flag(flag_id("FIELD_DRESS"));
        REQUIRE_FALSE(butchered->can_be_resurrected());
        REQUIRE_FALSE(here.add_item_or_charges(second, std::move(butchered)));
        CHECK_FALSE(mattack::resurrect(&caster));
        CHECK_FALSE(caster.has_effect(raising));
        CHECK_FALSE(critter_at<monster>(second));
    }
    SECTION("excluded and unaffordable corpses do not retain charge") {
        auto unaffordable = item::make_corpse(zombie, calendar::turn);
        unaffordable->set_var("resurrection_count", std::numeric_limits<int>::max());
        REQUIRE_FALSE(here.add_item_or_charges(second, std::move(unaffordable)));
        const auto casters = {mtype_id("mon_zombie_necro"), mtype_id("mon_skeleton_necro")};
        for (const auto& type : casters) {
            auto corpse = item::make_corpse(type, calendar::turn);
            CHECK_FALSE(corpse->can_be_resurrected());
            REQUIRE_FALSE(here.add_item_or_charges(second, std::move(corpse)));
        }
        CHECK_FALSE(mattack::resurrect(&caster));
        CHECK_FALSE(caster.has_effect(raising));
        CHECK_FALSE(critter_at<monster>(second));
        CHECK(here.i_at(second).size() == 3);
    }
}

// Item processing needs the live map and must leave the creature tracker untouched.
TEST_CASE(
    "corpse_processing_changes_type_without_spawning_monsters",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    restore_on_out_of_scope restore_turn(calendar::turn);
    restore_on_out_of_scope restore_new_game(g->new_game);
    const auto tick = action_time_scale::scoped_calendar_turns_this_tick(1);
    calendar::turn = calendar::start_of_cataclysm + 2_days;
    g->new_game = false;
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();

    const auto pos = tripoint_bub_ms(60, 60, 0);
    const auto birthday = calendar::start_of_cataclysm;
    const auto zombie = mtype_id("mon_zombie");
    for (const auto& type : {zombie, mtype_id("mon_broken_cyborg")}) {
        auto corpse = item::make_corpse(type, birthday);
        corpse = item::process(std::move(corpse), nullptr, pos, false, 1);
        REQUIRE(corpse);
        CHECK(corpse->get_mtype()->id == type);
        CHECK_FALSE(critter_at<monster>(pos));
    }

    auto feral = item::make_corpse(mtype_id("mon_feral_human_pipe"), birthday);
    CHECK_FALSE(feral->can_be_resurrected());
    feral->set_relative_rot(1.1);
    feral = item::process(std::move(feral), nullptr, pos, false, 1);
    REQUIRE(feral);
    CHECK(feral->get_mtype()->id == zombie);
    CHECK(feral->can_be_resurrected());
    CHECK_FALSE(critter_at<monster>(pos));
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

/// Compare scaled gameplay ticks with offline catch-up.
TEST_CASE("zombie_frenzy_accelerates_only_offensive_cooldowns", "[data][zombie_encounter]") {
    monster brute(mtype_id("mon_zombie_brute_frenzy"));
    brute.set_special("smash", 30);
    brute.set_special("ZOMBIE_FRENZY", 30);
    brute.add_effect(efftype_id("zombie_frenzy"), 12_seconds);
    auto catching_up = brute;
    const auto tick = action_time_scale::scoped_calendar_turns_this_tick(3);
    for (int i = 1; i <= 2; ++i) {
        brute.process_turn();
        catching_up.batch_turns(3);
        const auto offensive = brute.get_special_attack_cooldown("smash");
        const auto support = brute.get_special_attack_cooldown("ZOMBIE_FRENZY");
        CHECK(support == 30 - 3 * i);
        CHECK(offensive < support);
        CHECK(offensive == catching_up.get_special_attack_cooldown("smash"));
        CHECK(support == catching_up.get_special_attack_cooldown("ZOMBIE_FRENZY"));
    }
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

/// Only real placements spend the offspring budget.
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
    REQUIRE(mattack::zombie_release_brood(&brood));
    int offspring = 0;
    for (const monster& other : creature_iteration::all_monsters()) {
        if (other.type->id != mtype_id("mon_spawn_raptor")) { continue; }
        ++offspring;
        CHECK(rl_dist(other.bub_pos(), origin) <= 3);
        CHECK(other.attitude_to(brood) == Attitude::A_FRIENDLY);
        CHECK(other.attitude_to(player) == Attitude::A_HOSTILE);
    }
    CHECK(offspring > 0);
    CHECK(brood.reinforcements_spawned == offspring);

    brood.reinforcements_spawned = std::numeric_limits<int>::max();
    CHECK_FALSE(mattack::zombie_release_brood(&brood));
}

/// Preserve spent reinforcements and support effects through save and polymorph.
TEST_CASE(
    "zombie_reinforcement_budget_survives_serialization_and_evolution",
    "[data][monster][zombie_encounter]") {
    auto screecher = monster(mtype_id("mon_zombie_screecher"));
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
    for (const auto* zombie : wounded) { CHECK(zombie->get_hp() > 1); }
    CHECK(lightly_hurt.get_hp() == lightly_hurt.get_hp_max() - 1);
    CHECK(assembler.get_hp() == 1);
    for (auto* zombie : wounded) { zombie->set_hp(zombie->get_hp_max()); }

    REQUIRE(mattack::zombie_heal_allies(&assembler));
    CHECK(lightly_hurt.get_hp() == lightly_hurt.get_hp_max());
    CHECK_FALSE(mattack::zombie_heal_allies(&assembler));
}

/// A fragmenting brute releases its offspring once and creates an ineligible corpse.
TEST_CASE(
    "fragmenting_brute_death_releases_offspring_once", "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    move_player_out_of_the_way();
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& brute = spawn_test_monster("mon_zombie_brute_fragmenting", origin);
    brute.set_hp(0);
    brute.die(nullptr);
    const auto offspring = [&] {
        return std::ranges::count_if(creature_iteration::all_monsters(), [&](const monster& mon) {
            return &mon != &brute;
        });
    };
    const auto initial_offspring = offspring();
    REQUIRE(initial_offspring > 0);
    brute.die(nullptr);
    CHECK(offspring() == initial_offspring);
    bool found_corpse = false;
    for (const auto* item : get_map().i_at(origin)) {
        if (item->is_corpse()) {
            CHECK_FALSE(item->can_be_resurrected());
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
    CHECK(here.combined_movecost(origin, affected) > cost_before);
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
    CHECK(screecher.reinforcements_spawned > 0);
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
    const auto [hit, immune] = GENERATE(
        table<bool, bool>({{true, false}, {true, true}, {false, false}}));
    melee_target defender(hit, immune);
    defender.spawn(origin + tripoint_east);
    zombie.melee_attack(defender, 10.0f);
    CHECK((defender.electric_damage > 0) == (hit && !immune));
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
    zombie.on_unload();
    zombie.on_load();
    CHECK(zombie.get_upgrade_time() == scheduled_day);
    CHECK(zombie.type->id == mtype_id("mon_test_evolution_start"));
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

/// An engaged zombie can trigger allied support even while the caster cannot see its target.
TEST_CASE(
    "zombie_support_pulses_reach_allies_without_caster_target_visibility",
    "[integration][monster][zombie_encounter]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    build_test_map(ter_id("t_floor"));
    const auto origin = tripoint_bub_ms(60, 60, 0);
    auto& player = get_avatar();
    player.setpos(origin + tripoint_east * 2);
    auto& caster = spawn_test_monster("mon_skeleton_guardian", origin);
    auto& engaged = spawn_test_monster("mon_zombie", origin + tripoint_rel_ms(1, 1, 0));
    auto& blocked = spawn_test_monster("mon_zombie", origin + tripoint_west * 2);
    auto& here = get_map();
    here.ter_set(origin + tripoint_east, ter_id("t_wall"));
    here.ter_set(origin + tripoint_west, ter_id("t_wall"));
    here.build_map_cache(0, true);
    CHECK_FALSE(caster.sees(player));
    CHECK_FALSE(mattack::zombie_skeletal_ward(&caster));

    engaged.set_dest(player.bub_pos());
    REQUIRE(engaged.attack_target() == &player);
    REQUIRE(mattack::zombie_skeletal_ward(&caster));
    const auto effect = efftype_id("zombie_skeletal_ward");
    CHECK(engaged.has_effect(effect));
    CHECK_FALSE(blocked.has_effect(effect));
    CHECK_FALSE(caster.has_effect(effect));
}
