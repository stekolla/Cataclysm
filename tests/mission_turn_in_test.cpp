#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "dialogue_test_helpers.h"
#include "faction.h"
#include "item.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "state_helpers.h"
#include "type_id.h"

#include <algorithm>
#include <string>
#include <utility>

/// Exercise shared turn-in choices, including authored wording and deferral with a required item.
TEST_CASE(
    "mission_turn_in_requires_objective_and_uses_only_explicit_rewards",
    "[integration][npc_talk][mission]") {
    const auto suffix = GENERATE("KILL", "ASSASSINATE", "TRAVEL", "ITEM");
    const auto fail_mission = GENERATE(false, true);
    CAPTURE(suffix, fail_mission);
    auto& u = get_avatar();
    auto previous_avatar = avatar();
    std::swap(u, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(u, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    u.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    auto giver = npc();
    auto* giver_faction = giver.get_faction();
    REQUIRE(giver_faction != nullptr);
    const auto restore_likes = restore_on_out_of_scope(giver_faction->likes_u);
    const auto restore_respect = restore_on_out_of_scope(giver_faction->respects_u);
    const auto restore_power = restore_on_out_of_scope(giver_faction->power);
    giver.setID(dialogue_test_helpers::allocate_character_id(), true);
    auto d = dialogue();
    d.alpha = &u;
    d.beta = &giver;
    auto* job = mission::
        reserve_new(mission_type_id(std::string("MISSION_TEST_TURN_IN_") + suffix), giver.getID());
    giver.add_new_mission(job);
    d.add_topic("TALK_MISSION_LIST");
    REQUIRE(d.topic_stack.back().id == "TALK_MISSION_OFFER");
    d.gen_responses(d.topic_stack.back());
    const auto accept = std::ranges::find_if(d.responses, [](const auto& response) {
        return response.success.next_topic.id == "TALK_MISSION_ACCEPTED";
    });
    REQUIRE(accept != d.responses.end());
    CHECK(accept->success.apply(d).id == "TALK_MISSION_ACCEPTED");
    REQUIRE(job->in_progress());
    if (job->get_type().goal == MGOAL_GO_TO) {
        job->set_target(u.abs_omt_pos() + tripoint_rel_omt(3, 0, 0));
    }
    const auto merch = itype_id("FMCNote");
    REQUIRE(u.charges_of(merch) == 1);
    REQUIRE(job->get_likely_rewards().size() == 1);
    CHECK(job->get_likely_rewards().front().first == 2);

    auto* new_offer = mission::reserve_new(job->get_type().id, giver.getID());
    giver.add_new_mission(new_offer);
    d.add_topic("TALK_MISSION_LIST");
    CHECK(d.topic_stack.back().id == "TALK_MISSION_OFFER");
    CHECK(giver.chatbin.mission_selected == new_offer);
    CHECK_FALSE(new_offer->is_assigned());
    const auto parent = talk_topic("TALK_TEST_REPLY_ROOT");
    d.add_topic(parent);
    d.add_topic("TALK_MISSION_INQUIRE");
    CHECK(giver.chatbin.mission_selected == job);

    const auto query = talk_topic("TALK_MISSION_INQUIRE");
    const auto required_item = itype_id("wrench");
    const auto defer = [&] {
        const auto response = std::ranges::find_if(d.responses, [](const auto& entry) {
            return entry.truetext.translated() == "No, not yet.";
        });
        REQUIRE(response != d.responses.end());
        const auto opinion = giver.op_of_u;
        const auto likes = giver_faction->likes_u;
        const auto respect = giver_faction->respects_u;
        const auto power = giver_faction->power;
        const auto items = u.amount_of(required_item);
        const auto next = response->success.apply(d);
        REQUIRE(next.id == "TALK_NONE");
        d.transition_to(next);
        CHECK(d.topic_stack.back().id == parent.id);
        CHECK(job->in_progress());
        CHECK(giver.chatbin.mission_selected == job);
        CHECK(u.amount_of(required_item) == items);
        CHECK(u.charges_of(merch) == 1);
        CHECK(giver.op_of_u.trust == opinion.trust);
        CHECK(giver.op_of_u.value == opinion.value);
        CHECK(giver.op_of_u.fear == opinion.fear);
        CHECK(giver.op_of_u.anger == opinion.anger);
        CHECK(giver.op_of_u.owed == opinion.owed);
        CHECK(giver_faction->likes_u == likes);
        CHECK(giver_faction->respects_u == respect);
        CHECK(giver_faction->power == power);
        d.add_topic(query);
        d.gen_responses(query);
    };
    d.gen_responses(query);
    REQUIRE(d.responses.size() == 1);
    defer();
    talk_function::mission_success(giver);
    CHECK(job->in_progress());

    if (job->get_type().goal == MGOAL_GO_TO) {
        job->set_target(u.abs_omt_pos());
    } else if (job->get_type().goal == MGOAL_FIND_ITEM) {
        u.i_add(item::spawn(required_item));
        u.invalidate_crafting_inventory();
    } else {
        job->step_complete(1);
    }
    if (fail_mission) { job->fail(); }
    d.gen_responses(query);
    if (fail_mission) {
        REQUIRE(d.responses.size() == 1);
        CHECK(d.responses.front().success.apply(d).id == "TALK_MISSION_FAILURE");
        d.gen_responses(talk_topic("TALK_MISSION_FAILURE"));
        REQUIRE(d.responses.size() == 1);
        CHECK(d.responses.front().success.apply(d).id == "TALK_NONE");
        CHECK(u.get_failed_missions().size() == 1);
        CHECK(u.charges_of(merch) == 1);
    } else {
        REQUIRE(d.responses.size() == 2);
        defer();
        const auto report = std::ranges::find_if(d.responses, [](const auto& response) {
            return response.success.next_topic.id == "TALK_MISSION_SUCCESS";
        });
        REQUIRE(report != d.responses.end());
        if (job->get_type().goal == MGOAL_FIND_ITEM) {
            CHECK(report->truetext.translated() == "I found the wrench you needed.");
        } else if (job->get_type().goal == MGOAL_KILL_MONSTER) {
            CHECK(report->truetext.translated() == "I killed it.");
        }
        CHECK(report->success.apply(d).id == "TALK_MISSION_SUCCESS");
        talk_function::mission_success(giver);
        CHECK(u.get_completed_missions().size() == 1);
        CHECK(u.charges_of(merch) == 3);
        CHECK(u.amount_of(required_item) == 0);
        d.gen_responses(talk_topic("TALK_MISSION_SUCCESS"));
        REQUIRE(d.responses.size() == 1);
        CHECK(d.responses.front().success.apply(d).id == "TALK_NONE");
    }
    CHECK(u.get_active_missions().empty());
    CHECK(giver.chatbin.missions_assigned.empty());
    CHECK(giver.op_of_u.owed == 0);
}
