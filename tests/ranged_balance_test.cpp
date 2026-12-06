#include "avatar.h"
#include "ballistics.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "combat_constants.h"
#include "coordinates.h"
#include "creature.h"
#include "dispersion.h"
#include "explosion_queue.h"
#include "gun_mode.h"
#include "item.h"
#include "map/map.h"
#include "map_helpers.h"
#include "monster.h"
#include "npc.h"
#include "player_helpers.h"
#include "projectile.h"
#include "ranged.h"
#include "rng.h"
#include "state_helpers.h"
#include "type_id.h"
#include "units.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

static auto get_dispersion(npc& shooter, const int aim_time) -> dispersion_sources {
    item& gun = shooter.primary_weapon();
    dispersion_sources dispersion = ranged::get_weapon_dispersion(shooter, gun);

    shooter.moves = aim_time;
    shooter.recoil = MAX_RECOIL;
    // Aim as well as possible within the provided time.
    shooter.aim();
    if (aim_time > 0) { REQUIRE(shooter.recoil < MAX_RECOIL); }
    dispersion.add_range(shooter.recoil);

    return dispersion;
}

static constexpr tripoint_bub_ms shooter_pos(60, 60, 0);

TEST_CASE("electrolaser_converts_weapon_damage_and_effects", "[data][ranged][energy]") {
    auto laser = item::spawn("laser_rifle");
    auto conversion = item::spawn("electrolaser_conversion");
    REQUIRE(laser->gun_damage().type_damage(DT_HEAT) > 0);
    REQUIRE(laser->is_gunmod_compatible(*conversion).success());
    laser->put_in(std::move(conversion));
    CHECK(laser->gun_damage().type_damage(DT_HEAT) == 0);
    CHECK(laser->gun_damage().type_damage(DT_ELECTRIC) > 0);
    const auto effects = laser->ammo_effects();
    CHECK(effects.contains(ammo_effect_str_id("ELECTRIC_STUN")));
    CHECK_FALSE(effects.contains(ammo_effect_str_id("LASER")));
}

/// Deliver the same converted shot to susceptible and electrically immune zombies; only the
/// susceptible target should be stunned.
TEST_CASE(
    "electrolaser_stuns_only_when_electrical_damage_gets_through",
    "[integration][ranged][energy]") {
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    clear_all_state();
    rng_set_engine_seed(1);
    auto shooter = standard_npc("Shooter", shooter_pos, {}, 5, 8, 8, 8, 8);
    auto laser = item::spawn("laser_rifle");
    laser->put_in(item::spawn("electrolaser_conversion"));
    const auto immune = GENERATE(false, true);
    const auto target_pos = shooter_pos + tripoint_rel_ms(4, 0, 0);
    auto target = monster(mtype_id(immune ? "mon_zombie_electric" : "mon_zombie"), target_pos);
    auto attack = dealt_projectile_attack{
        .proj = projectile{},
        .hit_critter = nullptr,
        .dealt_dam = dealt_damage_instance{},
        .end_point = target_pos,
        .missed_by = 0.4,
        .trajectory = {},
        .suppress_damage_message = true,
    };
    attack.proj.speed = 1000;
    attack.proj.impact = laser->gun_damage();
    for (const auto& effect : laser->ammo_effects()) { attack.proj.add_effect(effect); }
    target.deal_projectile_attack(&shooter, &*laser, attack);
    CHECK((attack.dealt_dam.type_damage(DT_ELECTRIC) > 0) == !immune);
    CHECK(target.has_effect(efftype_id("stunned")) == !immune);
}

/// Blast ammo effects damage creatures adjacent to the impact.
TEST_CASE("plasma_impact_damages_adjacent_targets", "[integration][ranged][energy]") {
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    rng_set_engine_seed(1);
    auto shooter = standard_npc("Shooter", shooter_pos, {}, 5, 8, 8, 8, 8);
    const auto impact = shooter_pos + tripoint_rel_ms(6, 0, 0);
    auto gun = item::spawn("plasma_gun");
    gun->ammo_set(itype_id("plasma"));
    auto& neighbor =
        spawn_test_monster("mon_test_explosion_target", impact + tripoint_rel_ms(0, 1, 0));
    const auto hp = neighbor.get_hp();
    apply_ammo_effects(impact, gun->ammo_effects(), &shooter);
    explosion_handler::get_explosion_queue().execute();
    CHECK(neighbor.get_hp() < hp);
}

/// Fire a weapon that needs both power and physical ammo.
TEST_CASE("energy_weapons_consume_the_previewed_power_and_fuel", "[integration][ranged][energy]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    rng_set_engine_seed(1);
    auto& shooter = get_avatar();
    shooter.setpos(map_local_to_abs(get_map(), shooter_pos));
    auto gun = item::spawn("plasma_gun");
    gun->put_in(item::spawn("hub_plasma_regulator"));
    gun->ammo_set(itype_id("plasma"), 6);
    const auto fuel = gun->ammo_remaining();
    const auto fuel_per_shot = gun->ammo_required();
    const auto power = gun->get_gun_ups_drain();
    const auto target = shooter_pos + tripoint_rel_ms(12, 0, 0);
    REQUIRE(power > 0);
    REQUIRE(fuel >= fuel_per_shot);
    REQUIRE(fuel_per_shot > 0);
    auto messages = std::vector<std::string>{};
    CHECK_FALSE(
        ranged::gunmode_checks_weapon(shooter, get_map(), messages, gun->gun_current_mode()));

    auto ups = item::spawn("UPS_off");
    auto battery = item::spawn("heavy_disposable_cell");
    const auto charge = battery->ammo_remaining();
    REQUIRE(charge >= power);
    REQUIRE(ups->magazine_compatible().contains(battery->typeId()));
    ups->put_in(std::move(battery));
    auto& power_supply = shooter.i_add(std::move(ups));
    CHECK(ranged::gunmode_checks_weapon(shooter, get_map(), messages, gun->gun_current_mode()));
    REQUIRE(ranged::fire_gun(shooter, target, 1, *gun, nullptr) == 1);
    CHECK(power_supply.ammo_remaining() == charge - power);
    CHECK(gun->ammo_remaining() == fuel - fuel_per_shot);
}

namespace {

auto hub_test_shot(const item& gun) -> projectile {
    auto shot = projectile();
    shot.speed = gun.gun_speed();
    shot.range = gun.gun_range();
    shot.impact = gun.gun_damage();
    for (const auto& effect : gun.ammo_effects()) { shot.add_effect(effect); }
    return shot;
}

} // namespace

/// Resolve a real Arc Rifle projectile against nearby creatures, including excluded targets.
TEST_CASE(
    "hub_arc_only_jumps_to_clear_susceptible_hostiles", "[integration][ranged][energy][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    rng_set_engine_seed(1);
    auto& shooter = get_avatar();
    shooter.setpos(map_local_to_abs(get_map(), shooter_pos));
    const auto gun = item::spawn("hub_arc_rifle");
    const auto at = [&](int x, int y) { return shooter_pos + tripoint_rel_ms(x, y, 0); };
    const auto hostile = [&](const char* id, int x, int y) -> monster& {
        auto& target = spawn_test_monster(id, at(x, y));
        target.anger = 100;
        return target;
    };
    auto& first = hostile("mon_zombie_tough", 4, 0);
    const auto shot = hub_test_shot(*gun);

    SECTION("secondary jumps skip allies, neutral creatures and electrical immunity") {
        auto& second = hostile("mon_zombie_tough", 6, 0);
        auto& ally = spawn_test_monster("mon_hub_talon", at(4, 1));
        ally.friendly = -1;
        const auto& neutral = spawn_test_monster("mon_test_explosion_target", at(4, -1));
        const auto& immune = hostile("mon_zombie_electric", 5, 1);
        CHECK(shooter.attitude_to(neutral) == Attitude::A_NEUTRAL);
        REQUIRE(immune.is_immune_damage(DT_ELECTRIC));
        REQUIRE(
            projectile_attack(shot, shooter_pos, first.bub_pos(), dispersion_sources{}, &shooter)
                .hit_critter
            == &first);
        for (const auto* struck : {&first, &second}) {
            CHECK(struck->get_hp() < struck->get_hp_max());
            CHECK(struck->has_effect(efftype_id("stunned")));
        }
        for (const auto* untouched : std::array<const monster*, 3>{&ally, &neutral, &immune}) {
            CHECK(untouched->get_hp() == untouched->get_hp_max());
        }
    }

    SECTION("an intervening obstacle prevents propagation") {
        const auto& behind = hostile("mon_zombie_tough", 4, 2);
        get_map().ter_set(at(4, 1), ter_id("t_wall"));
        REQUIRE(
            projectile_attack(shot, shooter_pos, first.bub_pos(), dispersion_sources{}, &shooter)
                .hit_critter
            == &first);
        CHECK(behind.get_hp() == behind.get_hp_max());
    }
}

/// Shoot at a tile with and without a creature in the line of fire. The impact blast must
/// harm a friendly near the impact, not teleport to the aimed tile when the shot is intercepted.
TEST_CASE(
    "hub_concussive_pulse_blast_follows_projectile_impact",
    "[integration][ranged][energy][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    auto shooter = standard_npc("Shooter", shooter_pos, {}, 5, 8, 8, 8, 8);
    const auto gun = item::spawn("hub_concussive_pulse_rifle");
    const auto intercept = GENERATE(false, true);
    const auto aimed = shooter_pos + tripoint_rel_ms(18, 0, 0);
    const auto impact = intercept ? shooter_pos + tripoint_rel_ms(7, 0, 0) : aimed;
    if (intercept) { spawn_test_monster("mon_zombie_hulk", impact); }
    auto& ally =
        spawn_test_monster("mon_test_explosion_sturdy_target", impact + point_rel_ms(0, 2));
    ally.friendly = -1;
    const auto& outside = spawn_test_monster(
        "mon_test_explosion_sturdy_target", aimed + point_rel_ms(0, intercept ? 2 : 6));
    rng_set_engine_seed(2);
    const auto result =
        projectile_attack(hub_test_shot(*gun), shooter_pos, aimed, dispersion_sources{}, &shooter);
    CHECK(result.end_point == impact);
    CHECK(ally.get_hp() < ally.get_hp_max());
    CHECK(outside.get_hp() == outside.get_hp_max());
}

/// Hit a large melee target far beyond the CBM's reach. Terrain and other creatures must
/// stop displacement while taking the ordinary collision path.
TEST_CASE(
    "hub_gravitic_projectile_pushes_large_targets_until_blocked",
    "[integration][ranged][energy][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    rng_set_engine_seed(1);
    auto shooter = standard_npc("Shooter", shooter_pos, {}, 5, 8, 8, 8, 8);
    const auto gun = item::spawn("hub_gravitic_rifle");
    const auto start = shooter_pos + tripoint_rel_ms(14, 0, 0);
    auto& target = spawn_test_monster("mon_zombie_hulk", start);
    auto expected = start + point_rel_ms(1, 0);
    auto* obstruction = static_cast<monster*>(nullptr);
    SECTION("open ground") { expected = start; }
    SECTION("wall") { get_map().ter_set(expected + point_rel_ms(1, 0), ter_id("t_wall")); }
    SECTION("another creature") {
        obstruction = &spawn_test_monster("mon_zombie_hulk", expected + point_rel_ms(1, 0));
    }
    const auto result =
        projectile_attack(hub_test_shot(*gun), shooter_pos, start, dispersion_sources{}, &shooter);
    REQUIRE(result.hit_critter == &target);
    if (expected == start) {
        CHECK(target.bub_pos().x() > start.x());
    } else {
        CHECK(target.bub_pos() == expected);
    }
    if (obstruction) { CHECK(obstruction->bub_pos() == expected + point_rel_ms(1, 0)); }
}

/// Report repeatable accuracy and direct-hit logistics using loaded weapons and real armor.
/// Run explicitly on each data revision; this measures balance rather than enforcing fixed numbers.
TEST_CASE("energy_weapon_balance_benchmark", "[integration][.][ranged][energy]") {
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    clear_all_state();
    struct loadout {
        const char* weapon;
        const char* ammo = nullptr;
    };
    constexpr auto loadouts = std::array{
        loadout{.weapon = "m4a1", .ammo = "223"},
        loadout{.weapon = "m4a1", .ammo = "556"},
        loadout{.weapon = "m107a1", .ammo = "50bmg"},
        loadout{.weapon = "v29"},
        loadout{.weapon = "laser_rifle"},
        loadout{.weapon = "laser_cannon"},
        loadout{.weapon = "recon_mech_laser_rebuilt"},
        loadout{.weapon = "plasma_rifle", .ammo = "plasma"},
        loadout{.weapon = "plasma_gun", .ammo = "plasma"},
        loadout{.weapon = "emp_gun"},
        loadout{.weapon = "hub_precision_laser"},
        loadout{.weapon = "hub_rapid_laser"},
        loadout{.weapon = "hub_arc_rifle"},
        loadout{.weapon = "hub_concussive_pulse_rifle"},
        loadout{.weapon = "hub_gravitic_rifle"},
    };
    constexpr auto targets = std::array{
        "mon_zombie",
        "mon_zombie_survivor",
        "mon_zombie_survivor_elite",
        "mon_zombie_soldier",
        "mon_zombie_soldier_blackops_1",
        "mon_zombie_kevlar_0",
        "mon_zombie_kevlar_1",
        "mon_zombie_kevlar_2",
        "mon_zombie_armored",
        "mon_zombie_electric",
        "mon_turret_medium",
        "mon_secubot",
        "mon_zombie_scorched",
    };
    std::cout
        << "\nweapon ammo range UPS/shot ammo/shot burst hit% (6/15/28/50 tiles, skill 5 then 10)\n";
    for (const auto& loadout : loadouts) {
        auto shooter = standard_npc("Shooter", shooter_pos, {}, 5, 8, 8, 8, 8);
        auto weapon = item::spawn(loadout.weapon);
        if (loadout.ammo) {
            weapon->ammo_set(itype_id(loadout.ammo));
            REQUIRE(weapon->ammo_remaining() > 0);
        }
        shooter.wield(std::move(weapon));
        const auto& gun = shooter.primary_weapon();
        const auto burst = gun.gun_get_mode(gun_mode_id("AUTO"));
        std::cout << loadout.weapon << ' ' << (loadout.ammo ? loadout.ammo : "-") << ' '
                  << gun.gun_range() << ' ' << gun.get_gun_ups_drain() << ' ' << gun.ammo_required()
                  << ' ' << (burst ? burst.qty : 1);
        for (const auto skill : {5, 10}) {
            shooter.set_skill_level(skill_id("gun"), skill);
            shooter.set_skill_level(gun.gun_skill(), skill);
            const auto dispersion = get_dispersion(shooter, 300);
            for (const auto range : {6, 15, 28, 50}) {
                if (range > gun.gun_range()) {
                    std::cout << " -";
                    continue;
                }
                rng_set_engine_seed(1);
                auto hits = 0;
                for (auto shot = 0; shot < 2000; ++shot) {
                    if (projectile_attack_roll(dispersion, range, 0.5).missed_by
                        < accuracy_grazing) {
                        ++hits;
                    }
                }
                std::cout << ' ' << hits / 20;
            }
        }
        std::cout << " | direct damage/hits to defeat:";
        for (const auto* id : targets) {
            auto target = monster(mtype_id(id));
            auto impact = gun.gun_damage();
            target.absorb_hit(bodypart_id("torso"), impact);
            auto damage = 0;
            for (const auto& unit : impact) {
                if (!target.is_immune_damage(unit.type)) {
                    damage += std::max(0, static_cast<int>(unit.amount * unit.damage_multiplier));
                }
            }
            std::cout << ' ' << damage << '/'
                      << (damage ? std::to_string((target.get_hp() + damage - 1) / damage) : "-");
        }
        std::cout << '\n';
    }

    std::cout << "\nMeasured laser performance with up to 300 aim moves per trigger "
                 "and one fully charged trial battery:\n"
                 "weapon skill target tiles UPS_spent trigger_pulls moves killed\n";
    for (const auto* id : {"laser_rifle", "hub_precision_laser", "hub_rapid_laser"}) {
        for (const auto skill : {5, 10}) {
            for (const auto* target_id : {"mon_zombie", "mon_zombie_hulk", "mon_zombie_kevlar_1"}) {
                for (const auto distance : {6, 15, 28, 50}) {
                    clear_map();
                    rng_set_engine_seed(1);
                    auto shooter = standard_npc("Shooter", shooter_pos, {}, skill, 8, 8, 8, 8);
                    shooter.wield(item::spawn(id));
                    auto& gun = shooter.primary_weapon();
                    if (distance > gun.gun_range()) { continue; }
                    auto ups = item::spawn("UPS_off");
                    ups->put_in(item::spawn("heavy_disposable_cell"));
                    auto& supply = shooter.i_add(std::move(ups));
                    const auto charge = supply.ammo_remaining();
                    const auto mode = gun.gun_get_mode(gun_mode_id("AUTO"));
                    const auto target_pos = shooter_pos + tripoint_rel_ms(distance, 0, 0);
                    auto& target = spawn_test_monster(target_id, target_pos);
                    auto pulls = 0;
                    auto moves = 0;
                    while (!target.is_dead_state()
                           && supply.ammo_remaining() >= gun.get_gun_ups_drain()) {
                        shooter.moves = 300;
                        shooter.aim();
                        const auto fired = ranged::
                            fire_gun(shooter, target_pos, mode ? mode.qty : 1, gun, nullptr);
                        if (fired == 0) { break; }
                        ++pulls;
                        moves += 300 - shooter.moves;
                    }
                    std::cout << id << ' ' << skill << ' ' << target_id << ' ' << distance << ' '
                              << charge - supply.ammo_remaining() << ' ' << pulls << ' ' << moves
                              << ' ' << target.is_dead_state() << '\n';
                }
            }
        }
    }
    clear_map();
}

TEST_CASE("ranged dispersion decreases with aiming time and skill", "[data][ranged]") {
    auto shooter = npc{};
    shooter.set_body();
    auto gun = item::spawn("ar15");
    gun->ammo_set(gun->ammo_default(), -1);
    REQUIRE_FALSE(shooter.wield(std::move(gun)));
    REQUIRE(shooter.primary_weapon().is_gun());
    const auto unaimed = get_dispersion(shooter, 0).max();
    const auto aimed = get_dispersion(shooter, 300).max();
    CHECK(aimed < unaimed);

    shooter.set_skill_level(shooter.primary_weapon().gun_skill(), 5);
    CHECK(get_dispersion(shooter, 300).max() < aimed);
}
