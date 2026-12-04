#include "../../src/map/map.h"
#include "../../src/overmap/overmapbuffer.h"
#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../merchant_helpers.h"
#include "../options_helpers.h"
#include "../player_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "bionics.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character/bionic_surgery.h"
#include "dialogue.h"
#include "faction.h"
#include "item.h"
#include "item_group.h"
#include "itype.h"
#include "mapgen/mapgen_constructor.h"
#include "mission.h"
#include "npc.h"
#include "npc/merchant.h"
#include "npc_class.h"
#include "npctalk.h"

#include <algorithm>
#include <list>
#include <set>
#include <string>
#include <utility>
#include <vector>

/// Complete real mission IDs in either order and check that only the matching research and
/// merchant shelves unlock. No map or item rewards are needed to exercise these conditions.
TEST_CASE("helena_ward_cybernetics_gates", "[data][dialogue][hub_01]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    auto ward = npc();
    const auto& ward_template = string_id<npc_template>("hub_researcher_ward").obj();
    const auto& stein_template = string_id<npc_template>("hub_rebecca_stein").obj();
    const auto& shop = stein_template.guy->merchant_type().obj();
    CHECK_FALSE(ward_template.guy->is_shopkeeper());
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &ward;
    const auto offers = [&](const std::string& from, const std::string& to) {
        conversation.gen_responses(talk_topic(from));
        return std::ranges::any_of(conversation.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == to;
        });
    };
    auto jobs = std::list<mission>{};
    const auto complete = [&](const std::string& id) {
        const auto* type = mission_type::get(mission_type_id(id));
        REQUIRE(type != nullptr);
        auto& job = jobs.emplace_back(type->create(character_id()));
        player.on_mission_assignment(job);
        player.on_mission_finished(job);
    };
    const auto eligible_count = [&] {
        return std::ranges::count_if(shop.unlocks, [&](const auto& unlock) {
            return unlock.eligible(player);
        });
    };
    const auto stocks = [&](const itype_id& id) {
        return std::ranges::any_of(shop.unlocks, [&](const auto& unlock) {
            return unlock.eligible(player)
                && std::ranges::any_of(unlock.stock.regular, [&](const auto& entry) {
                       return entry.item == id
                           || (!entry.group.is_empty()
                               && item_group::every_possible_item_from(entry.group)
                                      .contains(&id.obj()));
                   });
        });
    };
    const auto root = std::string("TALK_HUB_WARD");
    const auto& merchant_root = stein_template.guy->chatbin.first_topic;
    const auto research = root + "_RESEARCH";
    const auto prefix = std::string("MISSION_HUB_CYBERNETICS_");

    CHECK_FALSE(offers(root, root + "_SURGERY"));
    CHECK_FALSE(offers(merchant_root, "TALK_HUB_STEIN_STOCK"));
    CHECK(offers(research, root + "_SURGERY_OFFER"));
    CHECK_FALSE(offers(research, root + "_ADVANCED_OFFER"));
    CHECK(eligible_count() == 0);
    complete(prefix + "SURGERY");
    CHECK(offers(root, root + "_SURGERY"));
    CHECK(offers(merchant_root, "TALK_HUB_STEIN_STOCK"));
    CHECK_FALSE(offers(merchant_root, root + "_SURGERY"));
    CHECK(offers(research, root + "_ADVANCED_OFFER"));
    CHECK(stocks(itype_id("bio_metabolics")));
    CHECK_FALSE(stocks(itype_id("bio_nanobots")));

    struct branch {
        std::string name;
        std::string xenoscience;
        itype_id module;
        bool experimental;
    };
    const auto hybrid = GENERATE(
        branch{"BLOB", "MISSION_HUB_COLLECTIVE_INTELLIGENCE", itype_id("bio_hub_adaptive_matrix"),
               false},
        branch{"MIGO", "MISSION_HUB_BEYOND_OUR_ENGINEERING", itype_id("bio_hub_neural_overdrive"),
               true},
        branch{"SHOGGOTH", "MISSION_HUB_INDEFINITE_REGENERATION",
               itype_id("bio_hub_regenerative_matrix"), true},
        branch{"LEECH", "MISSION_HUB_LIVING_CIRCUIT", itype_id("bio_hub_bioelectric_accumulator"),
               false},
        branch{"GRAVITY", "MISSION_ROBOFAC_INTERCOM_4", itype_id("bio_hub_gravitic_repulsor"),
               true});
    const auto xenoscience_first = GENERATE(false, true);
    const auto offer = root + "_" + hybrid.name + "_OFFER";
    if (xenoscience_first) { complete(hybrid.xenoscience); }
    CHECK_FALSE(offers(research, offer));
    complete(prefix + "ADVANCED");
    CHECK(stocks(itype_id("bio_nanobots")));
    CHECK_FALSE(stocks(itype_id("bio_time_freeze")));
    CHECK(offers(research, root + "_EXPERIMENTAL_OFFER"));
    if (hybrid.experimental) {
        CHECK_FALSE(offers(research, offer));
        complete(prefix + "EXPERIMENTAL");
        CHECK(stocks(itype_id("bio_time_freeze")));
    }

    if (!xenoscience_first) {
        CHECK_FALSE(offers(research, offer));
        complete(hybrid.xenoscience);
    }
    CHECK(offers(research, offer));
    CHECK_FALSE(stocks(hybrid.module));
    complete(prefix + hybrid.name);
    CHECK_FALSE(offers(research, offer));
    CHECK(stocks(hybrid.module));
    CHECK(eligible_count() == (hybrid.experimental ? 4 : 3));
}

/// Accept recovery jobs through Ward's dialogue, retrieve each placed object, and turn it in
/// twice to check that the normal mission path grants the reward once and unlocks actual stock.
TEST_CASE("helena_ward_recovery_and_rewards", "[integration][mission][hub_01]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    const auto restore_mapgen = restore_on_out_of_scope(disable_mapgen);
    const auto restock_delay = override_option("RESTOCK_DELAY_MULT", "1.0");
    auto prerequisites = std::list<mission>{};
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    auto& ward = spawn_npc(player.bub_pos() + point_rel_ms(5, 0), "hub_researcher_ward");
    auto& stein = spawn_npc(player.bub_pos() + point_rel_ms(6, 0), "hub_rebecca_stein");
    auto* faction = ward.get_faction();
    REQUIRE(faction != nullptr);
    const auto restore_likes = restore_on_out_of_scope(faction->likes_u);
    const auto restore_respect = restore_on_out_of_scope(faction->respects_u);
    const auto restore_power = restore_on_out_of_scope(faction->power);
    CHECK(bionic_surgery::training_for(ward).specialist);
    const auto surgery = bionic_surgery::assess(ward, {.difficulty = 9});
    CHECK(surgery.chance >= 85);
    CHECK(surgery.chance < 100);

    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &ward;
    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    struct recovery_job {
        std::string branch;
        std::string terrain;
        int z;
        point_omt_ms offset;
        itype_id objective;
        itype_id reward;
        int coins = 0;
        std::string xenoscience = {};
    };
    const auto jobs = std::vector<recovery_job>{
        {.branch = "SURGERY",
         .terrain = "hospital_5_north",
         .z = 0,
         .offset = {11, 12},
         .objective = itype_id("hub_cbm_calibration_case"),
         .reward = itype_id("RobofacCoin"),
         .coins = 2},
        {.branch = "ADVANCED",
         .terrain = "bunker_basement_north",
         .z = -1,
         .offset = {12, 20},
         .objective = itype_id("hub_cbm_military_specs"),
         .reward = itype_id("RobofacCoin"),
         .coins = 4},
        {.branch = "EXPERIMENTAL",
         .terrain = "lab_surface_brick_basementE1_north",
         .z = -1,
         .offset = {5, 13},
         .objective = itype_id("hub_cbm_experimental_archive"),
         .reward = itype_id("RobofacCoin"),
         .coins = 6},
        {.branch = "BLOB",
         .terrain = "lab_2x2_MUT_tier_1_NE_north",
         .z = -5,
         .offset = {2, 12},
         .objective = itype_id("hub_cbm_polymer_unit"),
         .reward = itype_id("bio_hub_adaptive_matrix"),
         .xenoscience = "MISSION_HUB_COLLECTIVE_INTELLIGENCE"},
        {.branch = "MIGO",
         .terrain = "lab_health_z-3_B_north",
         .z = -3,
         .offset = {21, 11},
         .objective = itype_id("hub_cbm_neural_interface"),
         .reward = itype_id("bio_hub_neural_overdrive"),
         .xenoscience = "MISSION_HUB_BEYOND_OUR_ENGINEERING"},
        {.branch = "SHOGGOTH",
         .terrain = "lab_2x2_MUT_tier_2_NE_north",
         .z = -6,
         .offset = {8, 7},
         .objective = itype_id("hub_cbm_tissue_stabilizer"),
         .reward = itype_id("bio_hub_regenerative_matrix"),
         .xenoscience = "MISSION_HUB_INDEFINITE_REGENERATION"},
        {.branch = "LEECH",
         .terrain = "microlab_generic_surface_connector",
         .z = -2,
         .offset = {7, 5},
         .objective = itype_id("hub_cbm_conversion_assembly"),
         .reward = itype_id("bio_hub_bioelectric_accumulator"),
         .xenoscience = "MISSION_HUB_LIVING_CIRCUIT"},
        {.branch = "GRAVITY",
         .terrain = "microlab_portal_elevator_physics_glass_north",
         .z = -6,
         .offset = {10, 1},
         .objective = itype_id("hub_cbm_containment_assembly"),
         .reward = itype_id("bio_hub_gravitic_repulsor"),
         .xenoscience = "MISSION_ROBOFAC_INTERCOM_4"},
    };
    for (const auto& entry : jobs) {
        CAPTURE(entry.branch);
        if (!entry.xenoscience.empty()) {
            const auto* type = mission_type::get(mission_type_id(entry.xenoscience));
            REQUIRE(type != nullptr);
            auto& completed = prerequisites.emplace_back(type->create(character_id()));
            player.on_mission_assignment(completed);
            player.on_mission_finished(completed);
        }
        auto target = player.abs_omt_pos() + point_rel_omt(1, 0);
        target.z() = entry.z;
        const auto terrain = oter_id(entry.terrain);
        REQUIRE(terrain.is_valid());
        const auto previous = overmap.ter(target);
        auto visibility = std::vector<std::pair<tripoint_abs_omt, bool>>{};
        for (auto y = -1; y <= 1; ++y) {
            for (auto x = -1; x <= 1; ++x) {
                const auto tile = target + point_rel_omt(x, y);
                visibility.emplace_back(tile, overmap.seen(tile));
            }
        }
        const auto restore_terrain = on_out_of_scope([&] {
            overmap.ter_set(target, previous);
            for (const auto& [tile, seen] : visibility) { overmap.set_seen(tile, seen); }
        });
        overmap.ter_set(target, terrain);
        auto site = mapgen_constructor(get_map().get_mapbuffer());
        REQUIRE(site.load(target));
        const auto old_terrain = site.ter(entry.offset);
        const auto old_furniture = site.furn(entry.offset);
        const auto restore_tile = on_out_of_scope([&] {
            site.ter_set(entry.offset, old_terrain);
            site.furn_set(entry.offset, old_furniture);
        });
        site.ter_set(entry.offset, ter_id("t_floor"));
        site.furn_set(entry.offset, furn_id("f_null"));
        const auto offer = talk_topic("TALK_HUB_WARD_" + entry.branch + "_OFFER");
        conversation.gen_responses(offer);
        const auto accept = std::ranges::find_if(conversation.responses, [](const auto& response) {
            return response.reply && !response.success.effects.empty();
        });
        REQUIRE(accept != conversation.responses.end());
        accept->success.apply(conversation);
        REQUIRE(ward.chatbin.missions_assigned.size() == 1);
        auto* job = ward.chatbin.missions_assigned.front();
        REQUIRE(job->get_target() == target);
        CHECK(overmap.seen(target));
        CHECK_FALSE(job->is_complete(ward.getID()));
        auto stack = site.i_at(entry.offset);
        const auto found = std::ranges::find_if(stack, [&](const auto* it) {
            return it->typeId() == entry.objective;
        });
        REQUIRE(found != stack.end());
        player.i_add(stack.remove(*found), false);
        player.invalidate_crafting_inventory();
        REQUIRE(job->is_complete(ward.getID()));

        const auto previous_coins = player.charges_of(itype_id("RobofacCoin"));
        ward.chatbin.mission_selected = job;
        talk_function::mission_success(ward);
        talk_function::mission_success(ward);
        talk_function::clear_mission(ward);
        CHECK_FALSE(player.has_amount(entry.objective, 1));
        CHECK(player.charges_of(itype_id("RobofacCoin")) == previous_coins + entry.coins);
        if (entry.coins == 0) {
            CHECK(player.amount_of(entry.reward) == 1);
            CHECK_FALSE(player.has_bionic(entry.reward->bionic->id));
            calendar::turn += 4_days;
            stein.shop_restock();
            CHECK(commercial_count(stein, entry.reward) == 1);
        }
    }
}
