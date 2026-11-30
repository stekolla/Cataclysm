#include "../../src/map/map.h"
#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../player_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "dialogue.h"
#include "faction.h"
#include "item.h"
#include "mission.h"
#include "npc.h"

#include <algorithm>
#include <string>
#include <utility>

/// Checks Cohen's production access gate and parallel investigations without starting map-dependent
/// missions.
TEST_CASE("miriam_cohen_research_offers", "[data][dialogue][hub_01]") {
    const auto* living_contamination = mission_type::get(
        mission_type_id("MISSION_HUB_LIVING_CONTAMINATION"));
    REQUIRE(living_contamination != nullptr);
    auto active_blob_job = living_contamination->create(character_id());
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    auto cohen = npc();
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &cohen;
    const auto offers = [&](const std::string& from, const std::string& to) {
        conversation.gen_responses(talk_topic(from));
        return std::ranges::any_of(conversation.responses, [&](const auto& response) {
            return response.success.next_topic.id == to;
        });
    };

    const auto* light_retrieval = mission_type::get(mission_type_id("MISSION_ROBOFAC_INTERCOM_3"));
    REQUIRE(light_retrieval != nullptr);
    CHECK(light_retrieval->follow_up.is_null());
    CHECK_FALSE(offers("TALK_HUB_COHEN", "TALK_HUB_COHEN_RESEARCH"));
    player.set_value("npctalk_var_dialogue_intercom_completed_robofac_intercom_1", "yes");
    CHECK(offers("TALK_ROBOFAC_INTERCOM", "TALK_MISSION_LIST"));
    player.set_value("npctalk_var_dialogue_intercom_completed_robofac_intercom_3", "yes");
    CHECK_FALSE(offers("TALK_ROBOFAC_INTERCOM", "TALK_MISSION_LIST"));
    CHECK(offers("TALK_HUB_COHEN", "TALK_HUB_COHEN_RESEARCH"));

    CHECK(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BLOB_ACCEPTED"));
    CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_ACCEPTED"));
    CHECK(offers("TALK_HUB_COHEN_LEECH", "TALK_HUB_COHEN_LEECH_ACCEPTED"));
    CHECK(offers("TALK_HUB_COHEN_MIGO", "TALK_HUB_COHEN_MIGO_ACCEPTED"));
    CHECK(offers("TALK_HUB_COHEN_SHOGGOTH", "TALK_HUB_COHEN_SHOGGOTH_ACCEPTED"));
    CHECK(offers("TALK_HUB_COHEN_PHYSICS", "TALK_HUB_COHEN_PHYSICS_ACCEPTED"));

    SECTION("An active mission is not reoffered or treated as complete") {
        player.on_mission_assignment(active_blob_job);
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BLOB_ACCEPTED"));
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_ACCEPTED"));
        CHECK(offers("TALK_HUB_COHEN_LEECH", "TALK_HUB_COHEN_LEECH_ACCEPTED"));
    }

    SECTION("Reporting work remains available with more than one assignment") {
        const auto* living_capacitors = mission_type::get(
            mission_type_id("MISSION_HUB_LIVING_CAPACITORS"));
        REQUIRE(living_capacitors != nullptr);
        auto active_leech_job = living_capacitors->create(character_id());
        conversation.missions_assigned = {&active_blob_job, &active_leech_job};
        CHECK(offers("TALK_HUB_COHEN", "TALK_MISSION_LIST_ASSIGNED"));
        CHECK(offers("TALK_HUB_COHEN_RESEARCH", "TALK_MISSION_LIST_ASSIGNED"));
    }

    SECTION("Only completion unlocks the next step, and completion closes its offer") {
        player.set_value("npctalk_var_dialogue_hub_xenoscience_living_contamination", "complete");
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BLOB_ACCEPTED"));
        CHECK(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_ACCEPTED"));
        player
            .set_value("npctalk_var_dialogue_hub_xenoscience_collective_intelligence", "complete");
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_ACCEPTED"));
        CHECK(offers("TALK_HUB_COHEN_LEECH", "TALK_HUB_COHEN_LEECH_ACCEPTED"));
    }

    SECTION("A legacy Bury the Light completion is not offered again") {
        const auto* bury_the_light = mission_type::get(
            mission_type_id("MISSION_ROBOFAC_INTERCOM_4"));
        REQUIRE(bury_the_light != nullptr);
        auto completed_intercom_job = bury_the_light->create(character_id());
        player.on_mission_assignment(completed_intercom_job);
        CHECK_FALSE(offers("TALK_HUB_COHEN_PHYSICS", "TALK_HUB_COHEN_PHYSICS_ACCEPTED"));
        player.on_mission_finished(completed_intercom_job);
        CHECK_FALSE(offers("TALK_HUB_COHEN_PHYSICS", "TALK_HUB_COHEN_PHYSICS_ACCEPTED"));
    }
}

/// Turns in slime gathered before taking Cohen's job and checks the item count, payment,
/// and progression through the production dialogue and mission systems.
TEST_CASE("miriam_cohen_living_contamination_turn_in", "[integration][mission][hub_01]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    const auto cohen_id = get_map().place_npc(
        player.bub_pos() + point_rel_ms(5, 0), string_id<npc_template>("hub_director_cohen"), true);
    auto* cohen = load_npc_for_test(cohen_id);
    REQUIRE(cohen != nullptr);
    auto* hub_faction = cohen->get_faction();
    REQUIRE(hub_faction != nullptr);
    const auto restore_likes = restore_on_out_of_scope(hub_faction->likes_u);
    const auto restore_respect = restore_on_out_of_scope(hub_faction->respects_u);
    const auto restore_power = restore_on_out_of_scope(hub_faction->power);

    const auto slime = itype_id("slime_scrap");
    const auto coins = itype_id("RobofacCoin");
    for (auto i = 0; i < 9; ++i) { player.i_add(item::spawn(slime)); }
    player.invalidate_crafting_inventory();
    player.set_value("npctalk_var_dialogue_intercom_completed_robofac_intercom_3", "yes");
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = cohen;
    const auto blob = talk_topic("TALK_HUB_COHEN_BLOB");
    const auto find_response = [&](const std::string& topic) {
        return std::ranges::find_if(conversation.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == topic;
        });
    };
    conversation.gen_responses(blob);
    const auto accept = find_response("TALK_HUB_COHEN_BLOB_ACCEPTED");
    REQUIRE(accept != conversation.responses.end());
    accept->success.apply(conversation);
    const auto active = player.get_active_missions();
    REQUIRE(active.size() == 1);
    auto* job = active.front();
    CHECK_FALSE(job->is_complete(cohen_id));
    player.i_add(item::spawn(slime));
    player.invalidate_crafting_inventory();
    REQUIRE(job->is_complete(cohen_id));

    cohen->chatbin.mission_selected = job;
    const auto before = player.charges_of(coins);
    conversation.gen_responses(talk_topic("TALK_MISSION_INQUIRE"));
    const auto report = find_response("TALK_MISSION_SUCCESS");
    REQUIRE(report != conversation.responses.end());
    CHECK(report->success.apply(conversation).id == "TALK_MISSION_SUCCESS");
    CHECK(player.charges_of(coins) == before + 1);
    CHECK(player.amount_of(slime) == 0);
    CHECK(player.get_active_missions().empty());
    conversation.gen_responses(talk_topic("TALK_MISSION_SUCCESS"));
    const auto acknowledge = find_response("TALK_NONE");
    REQUIRE(acknowledge != conversation.responses.end());
    acknowledge->success.apply(conversation);
    CHECK(cohen->chatbin.missions_assigned.empty());
    conversation.gen_responses(blob);
    CHECK(find_response("TALK_HUB_COHEN_BLOB_ACCEPTED") == conversation.responses.end());
    CHECK(find_response("TALK_HUB_COHEN_BRAIN_BLOB_ACCEPTED") != conversation.responses.end());
}
