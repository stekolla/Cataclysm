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

    CHECK(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BLOB_OFFER"));
    CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_OFFER"));
    CHECK(offers("TALK_HUB_COHEN_LEECH", "TALK_HUB_COHEN_LEECH_OFFER"));
    CHECK(offers("TALK_HUB_COHEN_MIGO", "TALK_HUB_COHEN_MIGO_OFFER"));
    CHECK(offers("TALK_HUB_COHEN_SHOGGOTH", "TALK_HUB_COHEN_SHOGGOTH_OFFER"));
    CHECK(offers("TALK_HUB_COHEN_PHYSICS", "TALK_HUB_COHEN_PHYSICS_OFFER"));

    SECTION("An active mission is not reoffered or treated as complete") {
        player.on_mission_assignment(active_blob_job);
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BLOB_OFFER"));
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_OFFER"));
        CHECK(offers("TALK_HUB_COHEN_LEECH", "TALK_HUB_COHEN_LEECH_OFFER"));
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
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BLOB_OFFER"));
        CHECK(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_OFFER"));
        player
            .set_value("npctalk_var_dialogue_hub_xenoscience_collective_intelligence", "complete");
        CHECK_FALSE(offers("TALK_HUB_COHEN_BLOB", "TALK_HUB_COHEN_BRAIN_BLOB_OFFER"));
        CHECK(offers("TALK_HUB_COHEN_LEECH", "TALK_HUB_COHEN_LEECH_OFFER"));
    }

    SECTION("A legacy Bury the Light completion is not offered again") {
        const auto* bury_the_light = mission_type::get(
            mission_type_id("MISSION_ROBOFAC_INTERCOM_4"));
        REQUIRE(bury_the_light != nullptr);
        auto completed_intercom_job = bury_the_light->create(character_id());
        player.on_mission_assignment(completed_intercom_job);
        CHECK_FALSE(offers("TALK_HUB_COHEN_PHYSICS", "TALK_HUB_COHEN_PHYSICS_OFFER"));
        player.on_mission_finished(completed_intercom_job);
        CHECK_FALSE(offers("TALK_HUB_COHEN_PHYSICS", "TALK_HUB_COHEN_PHYSICS_OFFER"));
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
    auto window = dialogue_window();
    const auto blob = talk_topic("TALK_HUB_COHEN_BLOB");
    const auto find_response = [&](const std::string& topic) {
        return std::ranges::find_if(conversation.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == topic;
        });
    };
    const auto offer = talk_topic("TALK_HUB_COHEN_BLOB_OFFER");
    conversation.add_topic(blob);
    conversation.initialize_navigation(0);
    conversation.prepare_responses(window, blob, true);
    const auto ask_for_work = find_response(offer.id);
    REQUIRE(ask_for_work != conversation.responses.end());
    conversation
        .transition_to(ask_for_work->success.apply(conversation), conversation.parent_context());
    REQUIRE(conversation.topic_stack.back().id == offer.id);
    CHECK(player.get_active_missions().empty());
    conversation.prepare_responses(window, offer, true);
    const auto decline = find_response("TALK_NONE");
    REQUIRE(decline != conversation.responses.end());
    conversation.transition_to(decline->success.apply(conversation), conversation.parent_context());
    REQUIRE(conversation.topic_stack.back().id == blob.id);
    CHECK(player.get_active_missions().empty());
    conversation.transition_to(offer, conversation.parent_context());
    conversation.prepare_responses(window, offer, true);
    const auto find_acceptance = [&] {
        return std::ranges::find_if(conversation.responses, [](const auto& response) {
            return response.reply && response.truetext.translated() == "I can bring you ten globs.";
        });
    };
    const auto accept = find_acceptance();
    REQUIRE(accept != conversation.responses.end());
    const auto accepted = conversation.select_response(
        window, offer, std::distance(conversation.responses.begin(), accept),
        accept->truetext.translated());
    CHECK(accepted.action == dialogue_action::stay);
    CHECK(window.messages().back().find("Keep them separate from food.") != std::string::npos);
    conversation.prepare_responses(window, offer, false);
    CHECK(find_acceptance() == conversation.responses.end());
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
    CHECK(find_response("TALK_HUB_COHEN_BLOB_OFFER") == conversation.responses.end());
    CHECK(find_response("TALK_HUB_COHEN_BRAIN_BLOB_OFFER") != conversation.responses.end());
}

/// Revisit Voss's findings before and after the tissue recovery to check that optional answers
/// stay in their menu, can be repeated, and never expose the later recoveries early.
TEST_CASE("hub_voss_findings_follow_recoveries", "[data][dialogue][hub_01]") {
    auto player = avatar();
    auto voss = npc();
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &voss;
    auto window = dialogue_window();
    const auto root = talk_topic("TALK_HUB_VOSS");
    const auto findings = talk_topic("TALK_HUB_VOSS_FINDINGS");
    conversation.add_topic(root);
    conversation.initialize_navigation(0);
    conversation.prepare_responses(window, root, true);
    conversation.transition_to(findings, conversation.parent_context());
    conversation.prepare_responses(window, findings, true);
    CHECK(std::ranges::none_of(conversation.responses, [](const auto& response) {
        return response.reply != nullptr;
    }));

    player.set_value("npctalk_var_dialogue_hub_xenoscience_anatomy_of_the_other", "complete");
    for (auto repeat = 0; repeat < 2; ++repeat) {
        conversation.prepare_responses(window, findings, false);
        const auto replies =
            std::ranges::count_if(conversation.responses, [](const auto& response) {
                return response.reply != nullptr;
            });
        REQUIRE(replies == 1);
        const auto found = std::ranges::find_if(conversation.responses, [](const auto& response) {
            return response.truetext.translated() == "What did you find in the tissue sample?";
        });
        REQUIRE(found != conversation.responses.end());
        const auto answer = conversation.select_response(
            window, findings, std::distance(conversation.responses.begin(), found),
            found->truetext.translated());
        CHECK(answer.action == dialogue_action::stay);
        CHECK(window.messages().back().find("bundles of branching fibers") != std::string::npos);
    }

    const auto back = std::ranges::find_if(conversation.responses, [](const auto& response) {
        return response.success.next_topic.id == "TALK_NONE";
    });
    REQUIRE(back != conversation.responses.end());
    conversation.transition_to(back->success.next_topic, conversation.parent_context());
    REQUIRE(conversation.topic_stack.back().id == root.id);
}
