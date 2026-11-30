#include "ballistics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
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
        loadout{.weapon = "plasma_rifle", .ammo = "plasma"},
        loadout{.weapon = "plasma_gun", .ammo = "plasma"},
        loadout{.weapon = "emp_gun"},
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
    std::cout << "\nweapon ammo range UPS/shot ammo/shot burst hit% (6/15/28 tiles, skill 5 then 10)\n";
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
            for (const auto range : {6, 15, 28}) {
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
