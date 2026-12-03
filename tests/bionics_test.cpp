#include "avatar.h"
#include "bionics.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "character/bionic_surgery.h"
#include "character/gravitic_repulsor.h"
#include "damage.h"
#include "examine_item_menu.h"
#include "item.h"
#include "item_factory.h"
#include "item_group.h"
#include "itype.h"
#include "json.h"
#include "map/map.h"
#include "map_helpers.h"
#include "mod_manager.h"
#include "monster.h"
#include "npc.h"
#include "options_helpers.h"
#include "pimpl.h"
#include "player.h"
#include "player_helpers.h"
#include "skill.h"
#include "state_helpers.h"
#include "type_id.h"
#include "units.h"

#include <algorithm>
#include <array>
#include <climits>
#include <list>
#include <memory>
#include <set>
#include <sstream>
#include <string>

/// Check loaded loot groups, not spawned samples, so every obtainable module and restricted
/// location is covered.
TEST_CASE("bionic_surgery_loot_classifies_core_modules", "[data][bionics]") {
    const auto items_in = [](const char* group) {
        return item_group::every_possible_item_from(item_group_id(group));
    };
    const auto tiers = std::array{
        items_in("bionics_commercial"), items_in("bionics_advanced"),
        items_in("bionics_experimental"), items_in("bionics_post_cataclysm")};
    const auto& experimental = tiers[2];
    const auto& new_developments = tiers[3];
    const auto core = mod_management::get_default_core_content_pack();
    const auto internal = std::
        set{itype_id("bio_reactoroverride"), itype_id("bio_perpetual_test"),
            itype_id("debug_bio_fuel_cell")};
    auto classified = std::set<const itype*>{};
    for (const auto& tier : tiers) {
        REQUIRE_FALSE(tier.empty());
        for (const auto* type : tier) {
            CAPTURE(type->get_id().str());
            REQUIRE(type->bionic);
            CHECK(classified.insert(type).second);
            CHECK_FALSE(internal.contains(type->get_id()));
            CHECK(type->bionic->difficulty > 0);
            CHECK_FALSE(type->bionic->id->has_flag(flag_id("BIONIC_FAULTY")));
        }
    }
    for (const auto* type : item_controller->all()) {
        if (type->src.empty() || type->src.back().second != core || !type->bionic
            || internal.contains(type->get_id())
            || type->bionic->id->has_flag(flag_id("BIONIC_FAULTY"))) {
            continue;
        }
        CAPTURE(type->get_id().str());
        CHECK(classified.contains(type));
    }
    for (const auto* type : items_in("vault_good")) {
        if (type->bionic) { CHECK(tiers[0].contains(type)); }
    }
    for (const auto* group :
         {"hospital_medical_items", "hospital_lab", "bionics_clinic", "bionics_tech", "bionics_mil",
          "cyborg_harvest"}) {
        CAPTURE(group);
        for (const auto* type : items_in(group)) {
            CHECK_FALSE(experimental.contains(type));
            CHECK_FALSE(new_developments.contains(type));
        }
    }
    const auto vault_stock = items_in("bionics_classified");
    for (const auto* type : experimental) {
        CAPTURE(type->get_id().str());
        CHECK(vault_stock.contains(type));
    }
}

/// Load the real definitions to catch retired CBMs reappearing as items or installed bionics.
TEST_CASE("retired_cbms_are_not_defined", "[data][bionics]") {
    for (const auto* id :
         {"afs_bio_linguistic_coprocessor", "bio_emp", "bio_furnace", "bio_infrared",
          "bio_meteorologist", "bio_ods", "bio_scent_vision", "bio_watch"}) {
        CAPTURE(id);
        CHECK_FALSE(itype_id(id).is_valid());
        CHECK_FALSE(bionic_id(id).is_valid());
    }
    CHECK_FALSE(itype_id("AID_bio_watch").is_valid());
    CHECK_FALSE(itype_id("AID_bio_meteorologist").is_valid());
}

static void clear_bionics(player& p) {
    p.my_bionics->clear();
    p.set_power_level(0_kJ);
    p.set_max_power_level(0_kJ);
}

/// Check the Memory Coprocessor's learning bonus across activation and power loss, and
/// exercise ordinary and focus-exempt practice without changing focus expenditure.
TEST_CASE("memory_coprocessor_boosts_only_effective_focus", "[integration][skill_retention]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto training_speed = override_option("SKILL_TRAINING_SPEED", "1.0");
    const auto intelligence_bonus = override_option("INT_BASED_LEARNING_FOCUS_ADJUSTMENT", "0");
    auto& survivor = get_avatar();
    const auto memory = bionic_id("bio_memory");
    survivor.add_bionic(memory);
    auto& state = survivor.get_bionic_state(memory);
    survivor.set_max_power_level(1_kJ);
    survivor.set_power_level(1_kJ);
    survivor.focus_pool = 100;

    REQUIRE(survivor.adjust_for_focus(100) == 100);
    const auto normal_read_speed = survivor.read_speed();
    REQUIRE(survivor.activate_bionic(state));
    CHECK(survivor.get_power_level() == 1_kJ - 2_J);
    CHECK(survivor.adjust_for_focus(100) == 115);
    CHECK(survivor.focus_pool == 100);
    CHECK(survivor.read_speed() < normal_read_speed);

    const auto electronics = skill_id("electronics");
    survivor.set_skill_level(electronics, 1);
    survivor.practice(electronics, 100, 1);
    CHECK(survivor.get_skill_level_object(electronics).exercise(true) == 115);
    CHECK(survivor.focus_pool == 99);
    survivor.focus_pool = 100;
    for (const auto* id : {"swimming", "driving"}) {
        const auto skill = skill_id(id);
        survivor.set_skill_level(skill, 1);
        survivor.practice(skill, 100, 1);
        CHECK(survivor.get_skill_level_object(skill).exercise(true) == 100);
        CHECK(survivor.focus_pool == 100);
    }

    survivor.process_bionic(state);
    survivor.process_bionic(state);
    CHECK(survivor.get_power_level() == 1_kJ - 4_J);
    survivor.set_power_level(0_J);
    CHECK(survivor.adjust_for_focus(100) == 100);
    survivor.process_bionic(state);
    CHECK_FALSE(survivor.has_active_bionic(memory));
    CHECK(survivor.adjust_for_focus(100) == 100);
    CHECK(survivor.read_speed() == normal_read_speed);
}

/// Run the powered implants against real damage and turn processing, so first-hit protection
/// and the loss of action credit on an unpaid turn cannot regress.
TEST_CASE("hub_powered_cybernetics", "[integration][bionics][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& patient = get_avatar();
    patient.set_max_power_level(120_kJ);
    patient.set_power_level(120_kJ);

    SECTION("The matrix protects uncovered body parts and drains without being hit") {
        const auto armor = bionic_id("bio_hub_adaptive_matrix");
        patient.add_bionic(armor);
        auto& state = patient.get_bionic_state(armor);
        REQUIRE(patient.activate_bionic(state));
        for (const auto& part :
             {bodypart_id("eyes"), bodypart_id("hand_l"), bodypart_id("leg_r")}) {
            for (const auto kind : {DT_BASH, DT_CUT, DT_STAB, DT_BULLET}) {
                auto attack = damage_instance(kind, 50);
                patient.absorb_hit(part, attack);
                CHECK(attack.total_damage() <= 26);
            }
        }
        auto heat = damage_instance(DT_HEAT, 10);
        patient.absorb_hit(bodypart_id("eyes"), heat);
        CHECK(heat.total_damage() == 10);
        patient.process_bionic(state);
        const auto reserve = patient.get_power_level();
        patient.process_bionic(state);
        CHECK(patient.get_power_level() == reserve - 12_kJ);
        patient.set_power_level(0_kJ);
        patient.process_bionic(state);
        CHECK_FALSE(patient.has_active_bionic(armor));
        auto attack = damage_instance(DT_BULLET, 50);
        patient.absorb_hit(bodypart_id("eyes"), attack);
        CHECK(attack.total_damage() == 50);
    }

    SECTION("Overdrive contributes to the actual move budget only while powered") {
        const auto overdrive = bionic_id("bio_hub_neural_overdrive");
        patient.add_bionic(overdrive);
        patient.add_bionic(bionic_id("bio_speed"));
        const auto moves_per_turn = [&] {
            patient.set_moves(0);
            patient.process_turn();
            return patient.get_moves();
        };
        const auto normal = moves_per_turn();
        REQUIRE(normal > 0);
        patient.set_power_level(36_kJ);
        REQUIRE(patient.activate_bionic(patient.get_bionic_state(overdrive)));
        CHECK(moves_per_turn() >= normal * 1.5);
        CHECK(moves_per_turn() >= normal * 1.5);
        CHECK(patient.get_power_level() == 0_kJ);
        auto& state = patient.get_bionic_state(overdrive);
        state.incapacitated_time = 5_turns;
        CHECK(moves_per_turn() == normal);
        CHECK_FALSE(state.powered);
    }

    SECTION("Emergency repair spends resources only on injured, unbroken parts") {
        const auto repair = bionic_id("bio_hub_regenerative_matrix");
        const auto torso = bodypart_id("torso");
        const auto arm = bodypart_id("arm_l");
        patient.add_bionic(repair);
        auto& state = patient.get_bionic_state(repair);
        const auto max_hp = patient.get_part_hp_max(torso);
        patient.set_part_hp_cur(torso, max_hp - 6);
        patient.set_part_hp_cur(arm, 0);
        patient.set_stored_kcal(24);
        REQUIRE(patient.activate_bionic(state));
        patient.process_bionic(state);
        CHECK(patient.get_part_hp_cur(torso) == max_hp - 2);
        CHECK(patient.get_part_hp_cur(arm) == 0);
        CHECK(patient.get_stored_kcal() == 12);
        CHECK(patient.get_power_level() == 112_kJ);
        patient.process_bionic(state);
        CHECK(patient.get_part_hp_cur(torso) == max_hp);
        CHECK(patient.get_part_hp_cur(arm) == 0);
        CHECK(patient.get_power_level() == 104_kJ);
        CHECK_FALSE(patient.has_active_bionic(repair));
    }
}

/// Use mixed hits and real attackers to check shock immunity, attribution, and the capacity clamp.
TEST_CASE("hub_bioelectric_accumulator", "[integration][bionics][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& patient = get_avatar();
    const auto module = bionic_id("bio_hub_bioelectric_accumulator");
    const auto before = patient.get_max_power_level();
    patient.add_bionic(module);
    CHECK(patient.get_max_power_level() == before + 600_kJ);
    patient.set_power_level(0_kJ);

    const auto torso = bodypart_id("torso");
    auto& attacker = spawn_test_monster("mon_zombie", patient.bub_pos() + point_rel_ms(2, 0));
    auto attack = damage_instance(DT_ELECTRIC, 6);
    attack.add_damage(DT_BASH, 2);
    const auto hit = [&](Creature* source) { return patient.deal_damage(source, torso, attack); };
    const auto result = hit(&attacker);
    CHECK(result.type_damage(DT_ELECTRIC) == 0);
    CHECK(result.type_damage(DT_BASH) == 2);
    CHECK_FALSE(patient.has_effect(efftype_id("zapped")));
    CHECK(patient.get_power_level() == 12_kJ);
    hit(nullptr);
    hit(&patient);
    CHECK(patient.get_power_level() == 12_kJ);
    patient.set_power_level(patient.get_max_power_level() - 3_kJ);
    CHECK(hit(&attacker).type_damage(DT_ELECTRIC) == 0);
    CHECK(patient.get_power_level() == patient.get_max_power_level());
    CHECK(hit(&attacker).type_damage(DT_ELECTRIC) == 0);
    CHECK_FALSE(patient.has_effect(efftype_id("zapped")));
}

/// Fit all five implants with slot limits enabled, then reload an active build and remove
/// implants to check that only effects from the remaining implants survive.
TEST_CASE("hub_cybernetics_save_and_removal", "[integration][bionics][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    const auto slots = override_option("CBM_SLOTS_ENABLED", "true");
    auto& patient = get_avatar();
    const auto armor = bionic_id("bio_hub_adaptive_matrix");
    const auto overdrive = bionic_id("bio_hub_neural_overdrive");
    const auto repair = bionic_id("bio_hub_regenerative_matrix");
    const auto accumulator = bionic_id("bio_hub_bioelectric_accumulator");
    const auto repulsor = bionic_id("bio_hub_gravitic_repulsor");
    const auto modules = {armor, overdrive, repair, accumulator, repulsor};
    for (const auto& module : modules) {
        CAPTURE(module);
        REQUIRE(patient.bionic_installation_issues(module).empty());
        patient.add_bionic(module);
    }

    patient.set_power_level(patient.get_max_power_level());
    for (const auto& module : {armor, overdrive, repair}) {
        REQUIRE(patient.activate_bionic(patient.get_bionic_state(module)));
    }
    auto out = std::ostringstream();
    auto writer = JsonOut(out);
    patient.serialize(writer);
    auto in = std::istringstream(out.str());
    auto reader = JsonIn(in);
    auto loaded = avatar();
    loaded.deserialize(reader);
    loaded.reset();

    for (const auto& module : modules) { CHECK(loaded.has_bionic(module)); }
    for (const auto& module : {armor, overdrive, repair}) {
        CHECK(loaded.has_active_bionic(module));
    }
    CHECK(loaded.get_max_power_level() == patient.get_max_power_level());
    CHECK(loaded.get_power_level() == patient.get_power_level());
    CHECK(loaded.is_immune_damage(DT_ELECTRIC));
    const auto damage_after_armor = [&] {
        auto attack = damage_instance(DT_BULLET, 50);
        loaded.absorb_hit(bodypart_id("eyes"), attack);
        return attack.total_damage();
    };
    CHECK(damage_after_armor() == 12);
    loaded.remove_bionic(armor);
    CHECK(damage_after_armor() == 50);
    CHECK(loaded.has_active_bionic(overdrive));
    loaded.remove_bionic(accumulator);
    CHECK_FALSE(loaded.is_immune_damage(DT_ELECTRIC));
    CHECK(loaded.get_max_power_level() == patient.get_max_power_level() - 600_kJ);
}

/// Push an actual creature across empty and obstructed tiles to verify the repulsor's control
/// range, size resistance, and collision handling without a targeting screen.
TEST_CASE("hub_gravitic_repulsor", "[integration][bionics][hub_01]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& patient = get_avatar();
    const auto origin = patient.bub_pos();
    const auto module = bionic_id("bio_hub_gravitic_repulsor");
    patient.add_bionic(module);
    patient.set_max_power_level(120_kJ);
    patient.set_power_level(120_kJ);
    CHECK_FALSE(patient.activate_bionic(patient.get_bionic_state(module)));
    CHECK(patient.get_power_level() == 120_kJ);

    const auto start = origin + point_rel_ms(2, 0);
    const auto neighbor_pos = start + point_rel_ms(0, 1);
    auto& neighbor = spawn_test_monster("mon_zombie", neighbor_pos);

    SECTION("An unobstructed medium creature is pushed five tiles without damage") {
        auto& target = spawn_test_monster("mon_zombie", start);
        const auto hp = target.get_hp();
        gravitic_repulsor::repel_from(target, origin);
        CHECK(target.bub_pos() == start + point_rel_ms(5, 0));
        CHECK(target.get_hp() == hp);
    }

    SECTION("A larger creature moves less far") {
        auto& target = spawn_test_monster("mon_zombie_hulk", start);
        REQUIRE(target.get_size() > creature_size::medium);
        gravitic_repulsor::repel_from(target, origin);
        CHECK(target.bub_pos().x() > start.x());
        CHECK(target.bub_pos().x() < start.x() + 5);
    }

    SECTION("A wall interrupts the push instead of teleporting the target") {
        get_map().ter_set(start + point_rel_ms(3, 0), ter_id("t_wall"));
        auto& target = spawn_test_monster("mon_zombie", start);
        gravitic_repulsor::repel_from(target, origin);
        CHECK(target.bub_pos() == start + point_rel_ms(2, 0));
    }
    CHECK(neighbor.bub_pos() == neighbor_pos);
}

static void test_consumable_charges(
    player& p, std::string& itemname, bool when_none, bool when_max) {
    item& it = *item::spawn_temporary(itemname, calendar::start_of_cataclysm, 0);

    INFO("\'" + it.tname() + "\' is count-by-charges");
    CHECK(it.count_by_charges());

    it.charges = 0;
    INFO("consume \'" + it.tname() + "\' with " + std::to_string(it.charges) + " charges");
    REQUIRE(p.can_consume(it) == when_none);

    it.charges = INT_MAX;
    INFO("consume \'" + it.tname() + "\' with " + std::to_string(it.charges) + " charges");
    REQUIRE(p.can_consume(it) == when_max);
}

static void test_consumable_ammo(
    player& p, std::string& itemname, bool when_empty, bool when_full) {
    detached_ptr<item> it = item::spawn(itemname, calendar::start_of_cataclysm, 0);

    it->ammo_unset();
    INFO("consume \'" + it->tname() + "\' with " + std::to_string(it->ammo_remaining())
         + " charges");
    REQUIRE(p.can_consume(*it) == when_empty);

    it->ammo_set(it->ammo_default(), -1); // -1 -> full
    INFO("consume \'" + it->tname() + "\' with " + std::to_string(it->ammo_remaining())
         + " charges");
    REQUIRE(p.can_consume(*it) == when_full);
}

TEST_CASE("bionics", "[bionics] [item]") {
    clear_all_state();
    avatar& dummy = get_avatar();
    // one section failing shouldn't affect the rest
    clear_bionics(dummy);

    // Could be a SECTION, but prerequisite for many tests.
    INFO("no power capacity at first");
    CHECK(!dummy.has_max_power());

    dummy.add_bionic(bionic_id("bio_power_storage"));

    INFO("adding Power Storage CBM only increases capacity");
    CHECK(!dummy.has_power());
    REQUIRE(dummy.has_max_power());

    SECTION("bio_batteries") {
        give_and_activate_bionic(dummy, bionic_id("bio_batteries"));

        static const std::list<std::string> always = {
            "battery" // old-school
        };
        for (auto it : always) { test_consumable_charges(dummy, it, true, true); }
        CHECK(examine_item_menu::rate_action_eat(
                  dummy, *item::spawn_temporary("battery", calendar::start_of_cataclysm, 100))
              == examine_item_menu::hint_rating::good);
        auto cell = item::spawn("light_battery_cell");
        cell->ammo_set(cell->ammo_default(), -1);
        CHECK(examine_item_menu::rate_action_eat(dummy, *cell)
              == examine_item_menu::hint_rating::good);
        dummy.set_value(
            "battery", std::to_string(dummy.get_total_fuel_capacity(itype_id("battery"))));
        CHECK(examine_item_menu::rate_action_eat(
                  dummy, *item::spawn_temporary("battery", calendar::start_of_cataclysm, 100))
              == examine_item_menu::hint_rating::cant);

        static const std::list<std::string> never = {
            "flashlight",  // !is_magazine()
            "laser_rifle", // NO_UNLOAD, uses ups_charges
            "UPS_off",     // NO_UNLOAD, !is_magazine()
            "battery_car"  // NO_UNLOAD, is_magazine()
        };
        for (auto it : never) { test_consumable_ammo(dummy, it, false, false); }
    }

    // TODO: bio_cable
    // TODO: (pick from stuff with power_source)
}

static const bionic_id bio_reactor("bio_reactor");
static const bionic_id bio_advreactor("bio_advreactor");
static const auto bio_reactoroverride = bionic_id("bio_reactoroverride");
static const itype_id itype_plut_cell("plut_cell");
static const auto malformed_fuel_stock = std::string("not-a-number");

/// Helper: set up a character with power storage and a reactor bionic loaded with fuel.
/// Returns a reference to the installed bionic.
static auto setup_reactor(player& p, const bionic_id& reactor_id, int fuel_stock) -> bionic& {
    clear_bionics(p);
    p.add_bionic(bionic_id("bio_power_storage"));
    p.set_max_power_level(100_kJ);
    p.set_power_level(0_kJ);
    p.add_bionic(reactor_id);
    // Always reset fuel state to avoid leaking values between test sections.
    if (fuel_stock > 0) {
        p.set_value(itype_plut_cell.str(), std::to_string(fuel_stock));
    } else {
        p.remove_value(itype_plut_cell.str());
    }
    return p.get_bionic_state(reactor_id);
}

TEST_CASE("microreactor_fuel_consumption", "[bionics] [reactor]") {
    clear_all_state();
    auto& dummy = get_avatar();

    SECTION("bio_reactor consumes plutonium when active") {
        auto initial_fuel = 100;
        auto& bio = setup_reactor(dummy, bio_reactor, initial_fuel);

        // Activate with plut_cell fuel available
        REQUIRE(dummy.activate_bionic(bio));
        REQUIRE(bio.powered);

        // Drain the charge_timer so burn_fuel fires next process
        bio.charge_timer = 0;
        dummy.process_bionic(bio);

        auto remaining = std::stoi(dummy.get_value(itype_plut_cell.str()));
        CHECK(remaining < initial_fuel);
    }

    SECTION("bio_advreactor consumes plutonium when active") {
        auto initial_fuel = 100;
        auto& bio = setup_reactor(dummy, bio_advreactor, initial_fuel);

        REQUIRE(dummy.activate_bionic(bio));
        REQUIRE(bio.powered);

        bio.charge_timer = 0;
        dummy.process_bionic(bio);

        auto remaining = std::stoi(dummy.get_value(itype_plut_cell.str()));
        CHECK(remaining < initial_fuel);
    }

    SECTION("bio_reactor cannot activate without plutonium") {
        auto& bio = setup_reactor(dummy, bio_reactor, 0);

        CHECK_FALSE(dummy.activate_bionic(bio));
        CHECK_FALSE(bio.powered);
    }

    SECTION("bio_reactor generates passive power when inactive") {
        auto& bio = setup_reactor(dummy, bio_reactor, 0);

        REQUIRE_FALSE(bio.powered);

        auto power_before = dummy.get_power_level();
        dummy.process_bionic(bio);
        auto power_after = dummy.get_power_level();

        CHECK(power_after > power_before);
    }

    SECTION("bio_reactor active power exceeds passive power") {
        // When active with fuel, a reactor should generate significantly more power
        // than the passive generation from the perpetual atomic battery fuel.
        auto& bio = setup_reactor(dummy, bio_reactor, 1000);

        // Measure passive power (bionic off)
        REQUIRE_FALSE(bio.powered);
        auto power_before_passive = dummy.get_power_level();
        dummy.process_bionic(bio);
        auto passive_gain = dummy.get_power_level() - power_before_passive;
        REQUIRE(passive_gain > 0_kJ);

        // Now activate and measure active power
        dummy.set_power_level(0_kJ);
        REQUIRE(dummy.activate_bionic(bio));
        bio.charge_timer = 0;
        auto power_before_active = dummy.get_power_level();
        dummy.process_bionic(bio);
        auto active_gain = dummy.get_power_level() - power_before_active;

        CHECK(active_gain > passive_gain);
    }

    SECTION("bio_reactoroverride without plutonium powers down instead of throwing") {
        setup_reactor(dummy, bio_reactor, 0);
        REQUIRE(dummy.has_bionic(bio_reactoroverride));
        auto& safety_override = dummy.get_bionic_state(bio_reactoroverride);

        dummy.set_power_level(safety_override.info().power_activate);
        REQUIRE(dummy.activate_bionic(safety_override));
        REQUIRE(safety_override.powered);

        CHECK_NOTHROW(dummy.process_turn());
        CHECK_NOTHROW(dummy.process_items());
        CHECK_FALSE(safety_override.powered);
    }

    SECTION("bio_reactoroverride produces extra power and radiation while reactor runs") {
        auto& reactor = setup_reactor(dummy, bio_reactor, 1000);
        REQUIRE(dummy.has_bionic(bio_reactoroverride));
        auto& safety_override = dummy.get_bionic_state(bio_reactoroverride);

        REQUIRE(dummy.activate_bionic(reactor));
        dummy.set_power_level(safety_override.info().power_activate);
        REQUIRE(dummy.activate_bionic(safety_override));
        REQUIRE(safety_override.powered);

        const auto power_before = dummy.get_power_level();
        const auto rad_before = dummy.get_rad();
        dummy.process_turn();
        dummy.process_items();

        CHECK(safety_override.powered);
        CHECK(dummy.get_power_level() > power_before);
        CHECK(dummy.get_rad() > rad_before);
    }

    SECTION("bio_reactor with malformed plutonium powers down instead of throwing") {
        auto& reactor = setup_reactor(dummy, bio_reactor, 0);
        dummy.set_value(itype_plut_cell.str(), malformed_fuel_stock);

        REQUIRE(dummy.activate_bionic(reactor));
        REQUIRE(reactor.powered);
        reactor.charge_timer = 0;

        CHECK_NOTHROW(dummy.process_turn());
        CHECK_NOTHROW(dummy.process_items());
        CHECK_FALSE(reactor.powered);
    }

    SECTION("bio_reactoroverride with malformed plutonium powers down instead of throwing") {
        setup_reactor(dummy, bio_reactor, 0);
        dummy.set_value(itype_plut_cell.str(), malformed_fuel_stock);
        auto& safety_override = dummy.get_bionic_state(bio_reactoroverride);

        dummy.set_power_level(safety_override.info().power_activate);
        REQUIRE(dummy.activate_bionic(safety_override));
        REQUIRE(safety_override.powered);

        CHECK_NOTHROW(dummy.process_turn());
        CHECK_NOTHROW(dummy.process_items());
        CHECK_FALSE(safety_override.powered);
    }

    SECTION("bionic fuel storage helpers treat malformed fuel as empty") {
        setup_reactor(dummy, bio_reactor, 0);
        dummy.set_value(itype_plut_cell.str(), malformed_fuel_stock);

        CHECK_NOTHROW(dummy.get_fuel_type_available(itype_plut_cell));
        CHECK(dummy.get_fuel_type_available(itype_plut_cell) == 0);
        CHECK_NOTHROW(dummy.get_fuel_capacity(itype_plut_cell));
        CHECK_NOTHROW(dummy.update_fuel_storage(itype_plut_cell));
    }
}

TEST_CASE("microreactor_installation_paths", "[bionics][reactor]") {
    clear_all_state();
    auto& dummy = get_avatar();

    SECTION("bio_reactor does not require upgraded_bionic for direct install") {
        clear_bionics(dummy);

        // Create a bio_reactor CBM item
        auto cbm = item::spawn_temporary("bio_reactor", calendar::turn_zero);
        const auto& bid = cbm->type->bionic->id.obj();

        // Verify bio_reactor does NOT have upgraded_bionic set
        // (this allows direct installation without requiring bio_atomic_battery)
        CHECK_FALSE(bid.upgraded_bionic);
    }

    SECTION("bio_reactor can be installed directly") {
        clear_bionics(dummy);
        REQUIRE_FALSE(dummy.has_bionic(bionic_id("bio_atomic_battery")));

        // Directly install microreactor using add_bionic
        dummy.add_bionic(bio_reactor);
        CHECK(dummy.has_bionic(bio_reactor));
    }
}

TEST_CASE("bionic_uninstall_removes_its_power_capacity_once", "[bionics]") {
    clear_all_state();
    player& dummy = get_avatar();
    clear_bionics(dummy);
    const auto small_storage = bionic_id("bio_power_storage");
    dummy.add_bionic(small_storage);
    dummy.add_bionic(bionic_id("bio_power_storage_mkII"));
    REQUIRE(dummy.get_max_power_level() == 350_kJ);

    dummy.perform_uninstall(
        small_storage, 100,
        {.operation = {.difficulty = 1, .removal = true},
         .skill = 10,
         .chance = 100,
         .protection = 0,
         .debug = false});

    CHECK(dummy.get_max_power_level() == 250_kJ);
}

/// Force one severe complication, then verify removal clears the fault without undoing the intended
/// implant.
TEST_CASE("bionic_surgery_severe_failure_allows_recovery", "[bionics]") {
    clear_all_state();
    const auto cleanup = on_out_of_scope(clear_all_state);
    auto& patient = get_avatar();
    const auto intended = bionic_id("bio_blood_anal");
    const auto surgery = bionic_surgery::assessment{
        .operation = {.difficulty = bionic_surgery::removal_difficulty(intended)},
        .skill = 5,
        .chance = 25,
        .protection = 1,
        .debug = false};
    patient.perform_install(intended, -75, surgery);
    REQUIRE(patient.has_bionic(intended));

    const auto installed = patient.get_bionics();
    const auto fault = std::ranges::find_if(installed, [](const auto& id) {
        return id->has_flag(flag_id("BIONIC_FAULTY"));
    });
    REQUIRE(fault != installed.end());
    CHECK(bionic_surgery::removal_blocker(patient, *fault).empty());
    patient.perform_uninstall(
        *fault, 1,
        {.operation = {.difficulty = bionic_surgery::removal_difficulty(*fault), .removal = true},
         .skill = 25,
         .chance = 100,
         .protection = 2,
         .debug = false});
    CHECK_FALSE(patient.has_bionic(*fault));
    CHECK(patient.has_bionic(intended));
    auto recovered = get_map().i_at(patient.bub_pos());
    REQUIRE(recovered.size() == 1);
    CHECK(recovered.only_item().typeId() == itype_id("burnt_out_bionic"));
}

TEST_CASE("npc_with_negative_bionic_power_loads_with_zero_power", "[bionics][npc]") {
    clear_all_state();
    npc saved;
    saved.set_max_power_level(-2_kJ);
    saved.set_power_level(-2_kJ);
    std::ostringstream out;
    JsonOut jsout(out);
    saved.serialize(jsout);

    std::istringstream in(out.str());
    JsonIn jsin(in);
    npc loaded;
    REQUIRE_NOTHROW(loaded.deserialize(jsin));
    CHECK(loaded.get_power_level() == 0_J);
    CHECK(loaded.get_max_power_level() == 0_J);
}
