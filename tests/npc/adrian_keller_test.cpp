#include "../../src/map/map.h"
#include "../../src/overmap/overmapbuffer.h"
#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../merchant_helpers.h"
#include "../options_helpers.h"
#include "../player_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "dialogue.h"
#include "faction.h"
#include "game/creature_iteration.h"
#include "item.h"
#include "item_group.h"
#include "mapgen/mapgen_constructor.h"
#include "mission.h"
#include "monster.h"
#include "npc.h"
#include "npc/merchant.h"
#include "npc_class.h"
#include "npctalk.h"

#include <algorithm>
#include <list>
#include <string>
#include <utility>
#include <vector>

/// Exercise Keller's authoring and the merchant's mission-state gates together. Each branch
/// accepts either prerequisite order, but replacements are offered only once a trial starts.
TEST_CASE("adrian_keller_research_and_stock_gates", "[data][dialogue][hub_01]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    auto keller = npc();
    const auto& keller_template = string_id<npc_template>("hub_researcher_keller").obj();
    const auto& torres_template = string_id<npc_template>("hub_isabel_torres").obj();
    const auto& shop = torres_template.guy->merchant_type().obj();
    CHECK_FALSE(keller_template.guy->is_shopkeeper());
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &keller;
    const auto prefix = std::string("MISSION_HUB_ENERGY_");
    const auto menu = std::string("TALK_HUB_KELLER_RESEARCH");
    const auto offers = [&](const std::string& branch) {
        conversation.gen_responses(talk_topic(menu));
        return std::ranges::any_of(conversation.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == "TALK_HUB_KELLER_" + branch;
        });
    };
    auto jobs = std::list<mission>{};
    const auto assign = [&](const std::string& id) -> mission& {
        const auto* type = mission_type::get(mission_type_id(id));
        REQUIRE(type != nullptr);
        auto& job = jobs.emplace_back(type->create(character_id()));
        player.on_mission_assignment(job);
        return job;
    };
    const auto complete = [&](const std::string& id) { player.on_mission_finished(assign(id)); };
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

    CHECK(offers("BEAM"));
    CHECK_FALSE(offers("HEAT"));
    CHECK_FALSE(offers("PLASMA"));
    CHECK_FALSE(offers("DISCHARGE"));
    CHECK(eligible_count() == 0);
    complete(prefix + "BEAM");
    CHECK_FALSE(offers("BEAM"));
    CHECK(offers("HEAT"));
    CHECK(offers("PLASMA"));
    CHECK(offers("DISCHARGE"));
    CHECK(stocks(itype_id("laser_rifle")));
    CHECK_FALSE(stocks(itype_id("plasma")));

    struct branch {
        std::string conventional;
        std::string xenoscience;
        std::string hybrid;
        itype_id equipment;
        itype_id prototype;
    };
    const auto route = GENERATE(
        branch{.conventional = "DISCHARGE",
               .xenoscience = "MISSION_HUB_LIVING_CIRCUIT",
               .hybrid = "ARC",
               .equipment = itype_id("emp_gun"),
               .prototype = itype_id("hub_arc_rifle")},
        branch{.conventional = "PLASMA",
               .xenoscience = "MISSION_HUB_BEYOND_OUR_ENGINEERING",
               .hybrid = "PULSE",
               .equipment = itype_id("plasma"),
               .prototype = itype_id("hub_concussive_pulse_rifle")},
        branch{.conventional = "HEAT",
               .xenoscience = "MISSION_ROBOFAC_INTERCOM_4",
               .hybrid = "GRAVITY",
               .equipment = itype_id("hub_precision_laser"),
               .prototype = itype_id("hub_gravitic_rifle")});
    const auto xenoscience_first = GENERATE(false, true);
    CHECK_FALSE(offers(route.hybrid));
    CHECK_FALSE(stocks(route.equipment));
    if (xenoscience_first) { complete(route.xenoscience); }
    CHECK_FALSE(offers(route.hybrid));
    auto& conventional = assign(prefix + route.conventional);
    CHECK_FALSE(stocks(route.equipment));
    player.on_mission_finished(conventional);
    CHECK(stocks(route.equipment));
    if (!xenoscience_first) {
        CHECK_FALSE(offers(route.hybrid));
        complete(route.xenoscience);
    }

    CHECK(offers(route.hybrid));
    CHECK_FALSE(stocks(route.prototype));
    auto& active = assign(prefix + route.hybrid);
    CHECK_FALSE(offers(route.hybrid));
    CHECK(stocks(route.prototype));
    CHECK(eligible_count() == 3);
    player.on_mission_finished(active);
    CHECK_FALSE(offers(route.hybrid));
    CHECK(stocks(route.prototype));
    CHECK(eligible_count() == 3);
}

/// Start Keller's real assignments, retrieve the placed equipment or clear the tagged spawns,
/// then turn in the job twice. Prototype trials issue a UPS at acceptance if needed,
/// and an absent prototype must not block completion or be reissued.
TEST_CASE("adrian_keller_mission_objectives_and_rewards", "[integration][mission][hub_01]") {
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
    auto& keller = spawn_npc(player.bub_pos() + point_rel_ms(5, 0), "hub_researcher_keller");
    auto& torres = spawn_npc(player.bub_pos() + point_rel_ms(6, 0), "hub_isabel_torres");
    auto* faction = keller.get_faction();
    REQUIRE(faction != nullptr);
    const auto restore_likes = restore_on_out_of_scope(faction->likes_u);
    const auto restore_respect = restore_on_out_of_scope(faction->respects_u);
    const auto restore_power = restore_on_out_of_scope(faction->power);

    struct assignment {
        std::string branch;
        std::string terrain;
        int z = 0;
        point_omt_ms offset = {};
        itype_id gear;
        int coins = 0;
        int targets = 0;
        std::string conventional = {};
        std::string xenoscience = {};
    };
    const auto job = GENERATE(
        assignment{
            .branch = "BEAM",
            .terrain = "warehouse_north",
            .offset = {9, 12},
            .gear = itype_id("hub_energy_photonics_assembly"),
            .coins = 2},
        assignment{
            .branch = "HEAT",
            .terrain = "bunker_basement_north",
            .z = -1,
            .offset = {13, 20},
            .gear = itype_id("hub_energy_thermal_assembly"),
            .coins = 4},
        assignment{
            .branch = "PLASMA",
            .terrain = "lab_surface_brick_basementE1_north",
            .z = -1,
            .offset = {6, 13},
            .gear = itype_id("hub_energy_plasma_equipment"),
            .coins = 4},
        assignment{
            .branch = "DISCHARGE",
            .terrain = "microlab_sub_station_north",
            .z = -2,
            .offset = {9, 11},
            .gear = itype_id("hub_energy_pulse_generator"),
            .coins = 4},
        assignment{
            .branch = "ARC",
            .terrain = "warehouse_north",
            .gear = itype_id("hub_arc_rifle"),
            .targets = 4,
            .conventional = "DISCHARGE",
            .xenoscience = "MISSION_HUB_LIVING_CIRCUIT"},
        assignment{
            .branch = "PULSE",
            .terrain = "junkyard_2a_north",
            .gear = itype_id("hub_concussive_pulse_rifle"),
            .targets = 5,
            .conventional = "PLASMA",
            .xenoscience = "MISSION_HUB_BEYOND_OUR_ENGINEERING"},
        assignment{
            .branch = "GRAVITY",
            .terrain = "bunker_north",
            .gear = itype_id("hub_gravitic_rifle"),
            .targets = 2,
            .conventional = "HEAT",
            .xenoscience = "MISSION_ROBOFAC_INTERCOM_4"});
    CAPTURE(job.branch);
    const auto complete = [&](const std::string& id) {
        const auto* type = mission_type::get(mission_type_id(id));
        REQUIRE(type != nullptr);
        auto& completed = prerequisites.emplace_back(type->create(character_id()));
        player.on_mission_assignment(completed);
        player.on_mission_finished(completed);
    };
    if (job.branch != "BEAM") { complete("MISSION_HUB_ENERGY_BEAM"); }
    if (job.targets != 0) {
        complete("MISSION_HUB_ENERGY_" + job.conventional);
        complete(job.xenoscience);
    }

    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    auto site_pos = player.abs_omt_pos() + point_rel_omt(1, 0);
    site_pos.z() = job.z;
    const auto terrain = oter_id(job.terrain);
    REQUIRE(terrain.is_valid());
    const auto previous = overmap.ter(site_pos);
    auto visibility = std::vector<std::pair<tripoint_abs_omt, bool>>{};
    for (auto y = -1; y <= 1; ++y) {
        for (auto x = -1; x <= 1; ++x) {
            const auto tile = site_pos + point_rel_omt(x, y);
            visibility.emplace_back(tile, overmap.seen(tile));
        }
    }
    const auto restore_terrain = on_out_of_scope([&] {
        overmap.ter_set(site_pos, previous);
        for (const auto& [tile, seen] : visibility) { overmap.set_seen(tile, seen); }
    });
    overmap.ter_set(site_pos, terrain);
    auto site = mapgen_constructor(get_map().get_mapbuffer());
    if (job.targets == 0) { REQUIRE(site.load(site_pos)); }
    const auto old_terrain = job.targets == 0 ? site.ter(job.offset) : ter_id();
    const auto restore_tile = on_out_of_scope([&] {
        if (job.targets == 0) { site.ter_set(job.offset, old_terrain); }
    });
    if (job.targets == 0) { site.ter_set(job.offset, ter_id("t_floor")); }
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &keller;
    conversation.gen_responses(talk_topic("TALK_HUB_KELLER_RESEARCH"));
    const auto offer = talk_topic("TALK_HUB_KELLER_" + job.branch);
    const auto preview = std::ranges::find_if(conversation.responses, [&](const auto& response) {
        return response.success.next_topic.id == offer.id;
    });
    REQUIRE(preview != conversation.responses.end());
    preview->success.apply(conversation);
    REQUIRE(keller.chatbin.missions_assigned.empty());
    const auto has_inline_action = [](const auto& response) {
        return response.reply && !response.success.effects.empty();
    };
    const auto ups = itype_id("UPS_off");
    if (job.targets != 0) {
        CHECK_FALSE(player.has_amount(ups, 1));
        player.i_add(item::spawn(ups), false);
        conversation.gen_responses(offer);
        REQUIRE(std::ranges::count_if(conversation.responses, has_inline_action) == 1);
        const auto accept_with_ups =
            std::ranges::find_if(conversation.responses, has_inline_action);
        CHECK(accept_with_ups->success.effects.size() == 1);
        player.use_amount(ups, 1);
    }

    conversation.gen_responses(offer);
    REQUIRE(std::ranges::count_if(conversation.responses, has_inline_action) == 1);
    const auto accept = std::ranges::find_if(conversation.responses, has_inline_action);
    REQUIRE(accept != conversation.responses.end());
    accept->success.apply(conversation);
    REQUIRE(keller.chatbin.missions_assigned.size() == 1);
    conversation.gen_responses(offer);
    CHECK_FALSE(std::ranges::any_of(conversation.responses, has_inline_action));
    auto* active = keller.chatbin.missions_assigned.front();
    REQUIRE(active->get_target() == site_pos);
    REQUIRE_FALSE(active->is_complete(keller.getID()));
    REQUIRE(overmap.seen(site_pos));

    if (job.targets == 0) {
        auto stack = site.i_at(job.offset);
        const auto objective = std::ranges::find_if(stack, [&](const auto* found) {
            return found->typeId() == job.gear;
        });
        REQUIRE(objective != stack.end());
        player.i_add(stack.remove(*objective), false);
        player.invalidate_crafting_inventory();
    } else {
        CHECK(player.amount_of(ups) == 1);
        CHECK(player.amount_of(job.gear) == 1);
        CHECK(player.amount_of(itype_id("heavy_disposable_cell")) == 1);
        player.use_amount(job.gear, 1);
        REQUIRE_FALSE(player.has_amount(job.gear, 1));
        calendar::turn += 4_days;
        torres.shop_restock();
        CHECK(commercial_count(torres, job.gear) == 1);

        get_map().spawn_monsters(true);
        auto targets = std::vector<monster*>{};
        for (auto& target : creature_iteration::all_monsters()) {
            if (target.mission_id == active->get_id()) { targets.push_back(&target); }
        }
        REQUIRE(static_cast<int>(targets.size()) == job.targets);
        auto companion = monster(mtype_id("mon_hub_talon"));
        companion.friendly = -1;
        for (auto* target : targets) {
            CHECK_FALSE(active->is_complete(keller.getID()));
            target->die(&companion);
        }
    }
    REQUIRE(active->is_complete(keller.getID()));
    const auto coins = itype_id("RobofacCoin");
    const auto previous_coins = player.charges_of(coins);
    keller.chatbin.mission_selected = active;
    talk_function::mission_success(keller);
    talk_function::mission_success(keller);
    talk_function::clear_mission(keller);
    CHECK(player.charges_of(coins) == previous_coins + job.coins);
    CHECK_FALSE(player.has_amount(job.gear, 1));

    if (job.branch == "PLASMA") {
        calendar::turn += 4_days;
        torres.shop_restock();
        CHECK(commercial_count(torres, itype_id("plasma")) >= 24);
    }
}
