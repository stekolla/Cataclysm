#include "avatar.h"
#include "ballistics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "combat_constants.h"
#include "coordinates.h"
#include "creature.h"
#include "dispersion.h"
#include "effect.h"
#include "explosion_queue.h"
#include "fstream_utils.h"
#include "game_constants.h"
#include "gun_mode.h"
#include "inventory.h"
#include "item.h"
#include "json.h"
#include "map/map.h"
#include "map_helpers.h"
#include "monster.h"
#include "npc.h"
#include "player.h"
#include "player_helpers.h"
#include "projectile.h"
#include "ranged.h"
#include "recipe.h"
#include "rng.h"
#include "state_helpers.h"
#include "test_statistics.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <list>
#include <memory>
#include <ostream>
#include <string>
#include <vector>

using firing_statistics = statistics<bool>;

class Threshold {
public:
    Threshold(const double accuracy, const double chance): _accuracy(accuracy), _chance(chance) {};
    auto accuracy() const -> double { return _accuracy; }
    auto chance() const -> double { return _chance; }

private:
    double _accuracy;
    double _chance;
};

template <class T> auto operator<<(std::ostream& os, const std::vector<T>& v) -> std::ostream& {
    os << "[";
    for (typename std::vector<T>::const_iterator ii = v.begin(); ii != v.end(); ++ii) {
        os << " " << *ii;
    }
    os << " ]";
    return os;
}

auto operator<<(std::ostream& stream, const dispersion_sources& sources) -> std::ostream& {
    if (!sources.normal_sources.empty()) { stream << "Normal: " << sources.normal_sources << '\n'; }
    if (!sources.linear_sources.empty()) { stream << "Linear: " << sources.linear_sources << '\n'; }
    if (!sources.multipliers.empty()) { stream << "Mult: " << sources.multipliers << '\n'; }
    return stream;
}

static void equip_shooter(npc& shooter, const std::vector<std::string>& apparel) {
    CHECK(!shooter.in_vehicle);
    shooter.worn.clear();
    shooter.inv_clear();
    for (const std::string& article : apparel) { shooter.wear_item(item::spawn(article)); }
}

std::array<double, 3> accuracy_levels = {{accuracy_grazing, accuracy_standard, accuracy_critical}};

static auto firing_test(
    const dispersion_sources& dispersion, const int range, const Threshold& threshold)
    -> firing_statistics {
    firing_statistics firing_stats(Z99_99);
    bool threshold_within_confidence_interval = false;
    do {
        // On each trip through the loop, grab a sample attack roll and add its results to
        // the stat object.  Keep sampling until our calculated confidence interval doesn't overlap
        // any thresholds we care about.  This is a mechanism to limit the number of samples
        // we have to accumulate before we declare that the true average is
        // either above or below the threshold.
        const projectile_attack_aim aim = projectile_attack_roll(dispersion, range, 0.5);
        threshold_within_confidence_interval = false;
        firing_stats.add(aim.missed_by < threshold.accuracy());
        if (firing_stats.n() < 50) { threshold_within_confidence_interval = true; }
        const double error = firing_stats.margin_of_error();
        const double avg = firing_stats.avg();
        if (avg + error > threshold.chance() && avg - error < threshold.chance()) {
            threshold_within_confidence_interval = true;
        }
    } while (threshold_within_confidence_interval && firing_stats.n() < 50000);
    return firing_stats;
}

static auto firing_test(
    const dispersion_sources& dispersion, const int range, const std::vector<Threshold>& thresholds)
    -> std::vector<firing_statistics> {
    std::vector<firing_statistics> firing_stats;
    for (const Threshold pear : thresholds) {
        firing_stats.push_back(firing_test(dispersion, range, pear));
    }
    return firing_stats;
}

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

static void test_shooting_scenario(
    npc& shooter, const int min_quickdraw_range, const int min_good_range,
    const int max_good_range) {
    {
        const dispersion_sources dispersion = get_dispersion(shooter, 0);
        std::vector<firing_statistics> minimum_stats = firing_test(
            dispersion, min_quickdraw_range,
            {Threshold(accuracy_grazing, 0.2), Threshold(accuracy_standard, 0.1)});
        INFO(dispersion);
        INFO("Range: " << min_quickdraw_range);
        INFO("Max aim speed: " << ranged::
                 aim_per_move(shooter, shooter.primary_weapon(), MAX_RECOIL));
        INFO("Min aim speed: " << ranged::
                 aim_per_move(shooter, shooter.primary_weapon(), shooter.recoil));
        CAPTURE(minimum_stats[0].n());
        CAPTURE(minimum_stats[0].margin_of_error());
        CAPTURE(minimum_stats[1].n());
        CAPTURE(minimum_stats[1].margin_of_error());
        CHECK(minimum_stats[0].avg() < 0.2);
        CHECK(minimum_stats[1].avg() < 0.1);
    }
    {
        const dispersion_sources dispersion = get_dispersion(shooter, 300);
        firing_statistics good_stats =
            firing_test(dispersion, min_good_range, Threshold(accuracy_goodhit, 0.5));
        INFO(dispersion);
        INFO("Range: " << min_good_range);
        INFO("Max aim speed: " << ranged::
                 aim_per_move(shooter, shooter.primary_weapon(), MAX_RECOIL));
        INFO("Min aim speed: " << ranged::
                 aim_per_move(shooter, shooter.primary_weapon(), shooter.recoil));
        CAPTURE(good_stats.n());
        CAPTURE(good_stats.margin_of_error());
        CHECK(good_stats.avg() > 0.5);
    }
    {
        const dispersion_sources dispersion = get_dispersion(shooter, 500);
        firing_statistics good_stats =
            firing_test(dispersion, max_good_range, Threshold(accuracy_goodhit, 0.1));
        INFO(dispersion);
        INFO("Range: " << max_good_range);
        INFO("Max aim speed: " << ranged::
                 aim_per_move(shooter, shooter.primary_weapon(), MAX_RECOIL));
        INFO("Min aim speed: " << ranged::
                 aim_per_move(shooter, shooter.primary_weapon(), shooter.recoil));
        CAPTURE(good_stats.n());
        CAPTURE(good_stats.margin_of_error());
        CHECK(good_stats.avg() < 0.16);
    }
}

static void test_fast_shooting(npc& shooter, const int moves, float hit_rate) {
    const int fast_shooting_range = 3;
    const float hit_rate_cap = hit_rate + 0.3;
    const dispersion_sources dispersion = get_dispersion(shooter, moves);
    firing_statistics fast_stats =
        firing_test(dispersion, fast_shooting_range, Threshold(accuracy_standard, hit_rate));
    firing_statistics fast_stats_upper =
        firing_test(dispersion, fast_shooting_range, Threshold(accuracy_standard, hit_rate_cap));
    INFO(dispersion);
    INFO("Range: " << fast_shooting_range);
    INFO("Max aim speed: " << ranged::aim_per_move(shooter, shooter.primary_weapon(), MAX_RECOIL));
    INFO("Min aim speed: " << ranged::
             aim_per_move(shooter, shooter.primary_weapon(), shooter.recoil));
    CAPTURE(shooter.primary_weapon().gun_skill().str());
    CAPTURE(shooter.get_skill_level(shooter.primary_weapon().gun_skill()));
    CAPTURE(shooter.get_dex());
    CAPTURE(to_milliliter(shooter.primary_weapon().volume()));
    CAPTURE(fast_stats.n());
    CAPTURE(fast_stats.margin_of_error());
    CHECK(fast_stats.avg() > hit_rate);
    CAPTURE(fast_stats_upper.n());
    CAPTURE(fast_stats_upper.margin_of_error());
    CHECK(fast_stats_upper.avg() < hit_rate_cap);
}

static void assert_encumbrance(npc& shooter, int encumbrance) {
    for (const body_part bp : all_body_parts) {
        INFO("Body Part: " << body_part_name(bp));
        REQUIRE(shooter.encumb(convert_bp(bp))
                == std::max(encumbrance - shooter.get_skill_level(skill_id("swimming")), 0));
    }
}

static constexpr tripoint_bub_ms shooter_pos(60, 60, 0);

/// Verify that the installed conversion changes the actual shot, even with a heat-boosting emitter.
TEST_CASE("electrolaser_converts_weapon_damage_and_effects", "[data][ranged][energy]") {
    auto laser = item::spawn("laser_rifle");
    const auto conversion = item::spawn("electrolaser_conversion");
    const auto capacitor = item::spawn("high_density_capacitor");
    const auto normal_damage = laser->gun_damage().total_damage();
    const auto normal_range = laser->gun_range();
    const auto normal_drain = laser->get_gun_ups_drain();
    REQUIRE(laser->is_gunmod_compatible(*conversion).success());
    laser->put_in(item::spawn("electrolaser_conversion"));
    CHECK(laser->gun_damage().type_damage(DT_HEAT) == 0);
    CHECK(laser->gun_damage().type_damage(DT_ELECTRIC) == Approx(normal_damage * 0.7));
    CHECK(laser->gun_damage().get_armor_pen(DT_ELECTRIC) > 0);
    CHECK(laser->gun_range() < normal_range);
    CHECK(laser->get_gun_ups_drain() > normal_drain);
    const auto effects = laser->ammo_effects();
    CHECK(effects.contains(ammo_effect_str_id("ELECTRIC_STUN")));
    CHECK_FALSE(effects.contains(ammo_effect_str_id("INCENDIARY")));
    CHECK_FALSE(effects.contains(ammo_effect_str_id("LASER")));

    REQUIRE(laser->is_gunmod_compatible(*capacitor).success());
    laser->put_in(item::spawn("high_density_capacitor"));
    CHECK(laser->gun_damage().type_damage(DT_HEAT) == 0);
    CHECK(laser->gun_damage().type_damage(DT_ELECTRIC) == Approx((normal_damage + 10) * 0.7));

    for (const auto* id : {"plasma_gun", "plasma_rifle", "emp_gun", "rebar_railgun"}) {
        CAPTURE(id);
        const auto other = item::spawn(id);
        CHECK_FALSE(other->is_gunmod_compatible(*conversion).success());
        CHECK_FALSE(other->is_gunmod_compatible(*capacitor).success());
    }
}

/// Confirm the new recipe yields multiple usable cannon shots instead of gaseous fuel.
TEST_CASE("solid_hydrogen_recipe_loads_the_plasma_cannon", "[data][ranged][energy]") {
    const auto plasma = recipe_id("plasma");
    REQUIRE(plasma.is_valid());
    auto components = std::vector<detached_ptr<item>>{};
    components.push_back(item::spawn("chemistry_set"));
    components.push_back(item::spawn("hand_pump"));
    auto power = item::spawn("electrolysis_kit");
    power->put_in(item::spawn("battery_car"));
    power->ammo_set(itype_id("battery"), 800);
    components.push_back(std::move(power));
    for (auto tank = 0; tank < 3; ++tank) {
        auto gas = item::spawn("metal_tank_little");
        gas->put_in(item::spawn("c_hydrogen_gas", calendar::turn, 16));
        components.push_back(std::move(gas));
    }
    for (auto shell = 0; shell < 12; ++shell) {
        components.push_back(item::spawn("canister_empty"));
    }
    auto supplies = inventory{};
    for (const auto& component : components) { supplies.add_item(*component, false, false); }
    CHECK(plasma->deduped_requirements()
              .can_make_with_inventory(supplies, plasma->get_component_filter()));

    auto result = plasma->create_result();
    REQUIRE(result->typeId() == itype_id("plasma"));
    auto cannon = item::spawn("plasma_gun");
    cannon->ammo_set(result->typeId(), result->charges);
    REQUIRE(cannon->ammo_remaining() >= 3 * cannon->ammo_required());
    CHECK(cannon->gun_range() < item::spawn("laser_rifle")->gun_range());
    CHECK(cannon->gun_damage().total_damage() == Approx(165));
}

/// Deliver the same converted shot to susceptible and electrically immune zombies; only the
/// susceptible target should be stunned.
TEST_CASE("electrolaser_stuns_only_when_electrical_damage_gets_through", "[ranged][energy]") {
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

/// Resolve the loaded weapons' impact effects next to a bystander to verify plasma retains
/// collateral blast damage while the precision laser does not.
TEST_CASE("plasma_impact_damages_adjacent_targets", "[ranged][energy]") {
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    clear_all_state();
    rng_set_engine_seed(1);
    auto shooter = standard_npc("Shooter", shooter_pos, {}, 5, 8, 8, 8, 8);
    const auto impact = shooter_pos + tripoint_rel_ms(6, 0, 0);
    const auto* weapon = GENERATE("plasma_rifle", "plasma_gun", "laser_rifle");
    CAPTURE(weapon);
    auto gun = item::spawn(weapon);
    if (gun->ammo_required() > 0) { gun->ammo_set(itype_id("plasma")); }
    auto& neighbor =
        spawn_test_monster("mon_test_explosion_target", impact + tripoint_rel_ms(0, 1, 0));
    const auto hp = neighbor.get_hp();
    apply_ammo_effects(impact, gun->ammo_effects(), &shooter);
    explosion_handler::get_explosion_queue().execute();
    CHECK((neighbor.get_hp() < hp) == (gun->typeId() != itype_id("laser_rifle")));
    clear_map();
}

/// Load the actual mod definitions and verify that fitting them changes only supported weapons.
TEST_CASE("hub_energy_mod_compatibility_and_preview", "[data][ranged][energy][hub_01]") {
    auto rapid = item::spawn("hub_rapid_laser");
    const auto precision = item::spawn("hub_precision_laser");
    auto cooler = item::spawn("hub_advanced_cooling");
    REQUIRE(rapid->is_gunmod_compatible(*cooler).success());
    CHECK_FALSE(precision->is_gunmod_compatible(*cooler).success());
    const auto rapid_drain = rapid->get_gun_ups_drain();
    const auto burst = rapid->gun_get_mode(gun_mode_id("AUTO")).qty;
    rapid->put_in(std::move(cooler));
    CHECK(rapid->gun_get_mode(gun_mode_id("AUTO")).qty > burst);
    CHECK(rapid->get_gun_ups_drain() > rapid_drain);

    auto cannon = item::spawn("plasma_gun");
    auto plasma_rifle = item::spawn("plasma_rifle");
    auto regulator = item::spawn("hub_plasma_regulator");
    REQUIRE(cannon->is_gunmod_compatible(*regulator).success());
    CHECK_FALSE(plasma_rifle->is_gunmod_compatible(*regulator).success());
    cannon->put_in(std::move(regulator));
    CHECK(cannon->ammo_required() == 2);
    CHECK_FALSE(cannon->is_gunmod_compatible(*item::spawn("hub_plasma_regulator")).success());

    for (auto* gun : {&*plasma_rifle, &*cannon}) {
        gun->ammo_set(itype_id("plasma"), 10);
        auto containment = item::spawn("hub_plasma_containment");
        REQUIRE(gun->is_gunmod_compatible(*containment).success());
        const auto range = gun->gun_range();
        const auto drain = gun->get_gun_ups_drain();
        gun->put_in(std::move(containment));
        CHECK(gun->gun_range() >= range + 6);
        CHECK(gun->get_gun_ups_drain() > drain);
    }

    auto projector = item::spawn("emp_gun");
    auto modulator = item::spawn("hub_pulse_modulator");
    REQUIRE(projector->is_gunmod_compatible(*modulator).success());
    CHECK_FALSE(rapid->is_gunmod_compatible(*modulator).success());
    projector->put_in(std::move(modulator));
    CHECK(projector->ammo_effects().contains(ammo_effect_str_id("EMP")));
    CHECK(projector->ammo_effects().contains(ammo_effect_str_id("ELECTRIC_STUN_STRONG")));
}

/// Fire the regulated cannon and each UPS-only rifle with Keller's battery setup to verify
/// that firing consumes its advertised power and hydrogen and cannot produce free shots.
TEST_CASE("hub_energy_weapons_consume_the_previewed_power_and_fuel", "[ranged][energy][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    rng_set_engine_seed(1);
    auto& shooter = get_avatar();
    shooter.setpos(map_local_to_abs(get_map(), shooter_pos));
    const auto id =
        GENERATE("plasma_gun", "emp_gun", "hub_precision_laser", "hub_rapid_laser", "hub_arc_rifle",
                 "hub_concussive_pulse_rifle", "hub_gravitic_rifle");
    CAPTURE(id);
    auto gun = item::spawn(id);
    const auto fueled = gun->typeId() == itype_id("plasma_gun");
    if (fueled) {
        gun->put_in(item::spawn("hub_plasma_regulator"));
        gun->put_in(item::spawn("hub_plasma_containment"));
        gun->ammo_set(itype_id("plasma"), 6);
    }
    if (gun->typeId() == itype_id("emp_gun")) { gun->put_in(item::spawn("hub_pulse_modulator")); }
    auto shots = 1;
    if (gun->typeId() == itype_id("hub_rapid_laser")) {
        gun->put_in(item::spawn("hub_advanced_cooling"));
        shots = gun->gun_get_mode(gun_mode_id("AUTO")).qty;
    }
    const auto fuel = gun->ammo_remaining();
    const auto power = gun->get_gun_ups_drain();
    const auto target = shooter_pos + tripoint_rel_ms(12, 0, 0);
    REQUIRE(power > 0);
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
    REQUIRE(ranged::fire_gun(shooter, target, shots, *gun, nullptr) == shots);
    CHECK(power_supply.ammo_remaining() == charge - power * shots);
    CHECK(gun->ammo_remaining() == fuel - (fueled ? 2 : 0));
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

/// Resolve a real Arc Rifle projectile against nearby creatures, including excluded targets
/// and a longer hostile chain than the rifle can follow.
TEST_CASE(
    "hub_arc_is_bounded_and_only_jumps_to_clear_susceptible_hostiles", "[ranged][energy][hub_01]") {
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
    CHECK_FALSE(shot.has_effect(ammo_effect_str_id("EMP")));

    SECTION("secondary jumps skip allies, neutral creatures and electrical immunity") {
        auto& second = hostile("mon_zombie_tough", 6, 0);
        auto& third = hostile("mon_zombie_tough", 8, 0);
        const auto& fourth = hostile("mon_zombie_tough", 10, 0);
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
        for (const auto* struck : {&first, &second, &third}) {
            CHECK(struck->get_hp() < struck->get_hp_max());
            CHECK(struck->has_effect(efftype_id("stunned")));
        }
        for (const auto* untouched :
             std::array<const monster*, 4>{&fourth, &ally, &neutral, &immune}) {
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
TEST_CASE("hub_concussive_pulse_blast_follows_projectile_impact", "[ranged][energy][hub_01]") {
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
    "hub_gravitic_projectile_pushes_large_targets_until_blocked", "[ranged][energy][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    rng_set_engine_seed(1);
    auto shooter = standard_npc("Shooter", shooter_pos, {}, 5, 8, 8, 8, 8);
    const auto gun = item::spawn("hub_gravitic_rifle");
    const auto start = shooter_pos + tripoint_rel_ms(14, 0, 0);
    auto& target = spawn_test_monster("mon_zombie_hulk", start);
    auto expected = start + point_rel_ms(6, 0);
    auto* obstruction = static_cast<monster*>(nullptr);
    SECTION("open ground") {}
    SECTION("wall") {
        expected = start + point_rel_ms(1, 0);
        get_map().ter_set(expected + point_rel_ms(1, 0), ter_id("t_wall"));
    }
    SECTION("another creature") {
        expected = start + point_rel_ms(1, 0);
        obstruction = &spawn_test_monster("mon_zombie_hulk", expected + point_rel_ms(1, 0));
    }
    const auto result =
        projectile_attack(hub_test_shot(*gun), shooter_pos, start, dispersion_sources{}, &shooter);
    REQUIRE(result.hit_critter == &target);
    CHECK(target.bub_pos() == expected);
    if (obstruction) { CHECK(obstruction->bub_pos() == expected + point_rel_ms(1, 0)); }
}

/// Report repeatable accuracy and direct-hit logistics using loaded weapons and real armor.
/// Run explicitly on each data revision; this measures balance rather than enforcing fixed numbers.
TEST_CASE("energy_weapon_balance_benchmark", "[.][ranged][energy]") {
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

TEST_CASE("unskilled_shooter_accuracy", "[ranged][balance][slow]") {
    clear_all_state();
    standard_npc shooter("Shooter", shooter_pos, {}, 0, 8, 8, 8, 7);
    equip_shooter(
        shooter,
        {"bastsandals", "armguard_chitin", "armor_chitin", "beekeeping_gloves", "fencing_mask"});
    assert_encumbrance(shooter, 10);

    SECTION("an unskilled shooter with an inaccurate pistol") {
        arm_character(shooter, "glock_19");
        test_shooting_scenario(shooter, 4, 3, 15);
        test_fast_shooting(shooter, 40, 0.1);
    }
    SECTION("an unskilled shooter with an inaccurate rifle") {
        arm_character(shooter, "m1918");
        test_shooting_scenario(shooter, 5, 5, 25);
        test_fast_shooting(shooter, 50, 0.15);
    }
}

TEST_CASE("competent_shooter_accuracy", "[ranged] [balance]") {
    clear_all_state();
    standard_npc shooter("Shooter", shooter_pos, {}, 5, 10, 10, 10, 10);
    equip_shooter(shooter, {"cloak_wool", "footrags_wool", "footrags_leather", "gloves_wraps_wool",
                            "gloves_wraps_leather", "glasses_safety", "balclava"});
    assert_encumbrance(shooter, 5);

    SECTION("a skilled shooter with an accurate pistol") {
        arm_character(shooter, "sw_619", {"red_dot_sight"});
        test_shooting_scenario(shooter, 10, 15, 33);
        test_fast_shooting(shooter, 30, 0.5);
    }
    SECTION("a skilled shooter with an accurate rifle") {
        arm_character(shooter, "ar15", {"tele_sight"});
        test_shooting_scenario(shooter, 10, 22, 48);
        test_fast_shooting(shooter, 50, 0.3);
    }
}

TEST_CASE("expert_shooter_accuracy", "[ranged] [balance]") {
    clear_all_state();
    standard_npc shooter("Shooter", shooter_pos, {}, 10, 20, 20, 20, 20);
    equip_shooter(shooter, {});
    assert_encumbrance(shooter, 0);

    SECTION("an expert shooter with an excellent pistol") {
        arm_character(shooter, "sw629", {"pistol_scope"});
        test_shooting_scenario(shooter, 18, 20, 140);
        test_fast_shooting(shooter, 20, 0.71);
    }
    SECTION("an expert shooter with an excellent rifle") {
        arm_character(shooter, "browning_blr", {"rifle_scope"});
        test_shooting_scenario(shooter, 25, 60, 900);
        test_fast_shooting(shooter, 35, 0.71);
    }
}

static void range_test(const Threshold& test_threshold, bool write_data = false) {
    std::vector<int> data;
    // Start at an absurdly high dispersion and count down.
    int prev_dispersion = 6000;
    for (int r = 1; r <= 60; ++r) {
        int found_dispersion = -1;
        // We carry forward prev_dispersion because we never expet the next tier of range to hit the
        // target accuracy level with a lower dispersion.
        for (int d = prev_dispersion; d >= 0; --d) {
            firing_statistics stats = firing_test(dispersion_sources(d), r, test_threshold);
            // Switch this from INFO to WARN to debug the scanning process itself.
            INFO("Samples: " << stats.n() << " Range: " << r << " Dispersion: " << d
                             << " avg hit rate: " << stats.avg());
            if (stats.avg() > test_threshold.chance()) {
                found_dispersion = d;
                prev_dispersion = d;
                break;
            }
            // The intent here is to skip over dispersion values proportionally to how far from
            // converging we are. As long as we check several adjacent dispersion values before a
            // hit, we're good.
            d -= int((1 - (stats.avg() / test_threshold.chance())) * 15) * 5;
        }
        if (found_dispersion == -1) {
            WARN("No matching dispersion found");
        } else {
            WARN("Range: " << r << " Dispersion: " << found_dispersion);
            data.push_back(found_dispersion);
        }
    }
    if (write_data) {
        const bool similar_to_previous_test_results = std::equal(
            data.begin(), data.end(), Creature::dispersion_for_even_chance_of_good_hit.begin(),
            Creature::dispersion_for_even_chance_of_good_hit.end(),
            [](const int a, const int b) -> bool {
                return a > 0 && b > 0 && std::abs(static_cast<float>(a - b) / b) < 0.15;
            });

        if (!similar_to_previous_test_results) {
            write_to_file(
                "./data/json/hit_range.json",
                [&](std::ostream& fsa) {
                    JsonOut j_out(fsa);
                    j_out.start_array();
                    j_out.start_object();
                    j_out.member("type", "hit_range");
                    j_out.member("even_good", data);
                    j_out.end_object();
                    j_out.end_array();
                },
                _("hit_range file"));
        } else {
            WARN("Didn't write.  Data too similar to previous test results.");
        }
        REQUIRE(similar_to_previous_test_results);
    }
}

// I added this to find inflection points where accuracy at a particular range crosses a threshold.
// I don't see any assertions we can make about these thresholds offhand.
TEST_CASE("synthetic_range_test", "[.]") {
    clear_all_state();
    SECTION("quickdraw thresholds") { range_test(Threshold(accuracy_grazing, 0.1)); }
    SECTION("max range thresholds") { range_test(Threshold(accuracy_goodhit, 0.1)); }
    SECTION("good hit thresholds") { range_test(Threshold(accuracy_goodhit, 0.5), true); }
}
