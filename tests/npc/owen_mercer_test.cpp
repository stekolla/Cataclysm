#include "../catch/catch.hpp"
#include "avatar.h"
#include "cata_utility.h"
#include "dialogue.h"
#include "game.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

/// Uses Owen's production topics to check the introduction, inline replies, and return navigation.
TEST_CASE("owen_inline_replies_preserve_discovery", "[npc_talk][refugee_center][dialogue]") {
    auto speaker = avatar();
    auto listener = npc();
    listener.name = "Owen";
    listener.personality.aggression = 0;
    auto d = dialogue();
    d.alpha = &speaker;
    d.beta = &listener;
    auto window = dialogue_window();
    const auto root = talk_topic("TALK_EVAC_MERCHANT");

    const auto select = [&](const std::string& text) {
        const auto found = std::ranges::find_if(d.responses, [&](const auto& response) {
            return response.truetext.translated() == text;
        });
        REQUIRE(found != d.responses.end());
        return d.select_response(
            window, d.topic_stack.back(), std::distance(d.responses.begin(), found), text);
    };
    const auto ask = [&](const std::string& text) {
        const auto count = window.messages().size();
        const auto result = select(text);
        CHECK(result.action == dialogue_action::stay);
        REQUIRE(window.messages().size() == count + 2);
        return window.messages().back();
    };

    d.add_topic(root);
    d.initialize_navigation(0);

    SECTION("Only the introductory response is available until the player selects it") {
        d.prepare_responses(window, root, true);
        CHECK(window.messages().back().find("I'm Owen Mercer.") != std::string::npos);
        REQUIRE(d.responses.size() == 1);
        d.prepare_responses(window, root, false);
        REQUIRE(d.responses.size() == 1);
        CHECK(ask("I heard this was a refugee center.").find("we're full") != std::string::npos);
        d.prepare_responses(window, root, false);
        CHECK(select("Can I ask you about the Refugee Center?").topic.id
              == "TALK_EVAC_MERCHANT_CENTER");
        d.prepare_responses(window, root, true);
        CHECK(window.messages().back().find("What can I do for you?") != std::string::npos);
    }

    speaker.set_value("npctalk_var_met_owen_mercer", "yes");
    d.prepare_responses(window, root, true);

    SECTION("The center story can be repeated without leaving its menu") {
        const auto center = select("Can I ask you about the Refugee Center?").topic;
        REQUIRE(center.id == "TALK_EVAC_MERCHANT_CENTER");
        d.transition_to(center, d.parent_context());
        d.prepare_responses(window, center, true);
        REQUIRE(d.can_go_back());
        const auto story = ask("What's your story?");
        CHECK(story.find("I ran a little shop.") != std::string::npos);
        d.prepare_responses(window, center, false);
        CHECK(ask("What's your story?") == story);
        d.transition_to(select("I'd like to ask about something else.").topic, d.parent_context());
        REQUIRE(d.topic_stack.back().id == root.id);
    }

    SECTION("Stock replies reflect the current trade agreement") {
        const auto stock = select("Can I ask about your stock?").topic;
        REQUIRE(stock.id == "TALK_EVAC_MERCHANT_STOCK");
        d.transition_to(stock, d.parent_context());
        d.prepare_responses(window, stock, true);
        REQUIRE(d.can_go_back());
        CHECK(ask("What kind of salvage are you buying?").find("tools, building supplies")
              != std::string::npos);
        speaker.set_value("npctalk_var_tacoma_surplus_agreement", "yes");
        CHECK(ask("What kind of salvage are you buying?").find("Tacoma's flour")
              != std::string::npos);
        const auto restock = ask("When will you have new stuff in stock?");
        CHECK(restock.find("<interval>") == std::string::npos);
        d.transition_to(select("I'd like to ask about something else.").topic, d.parent_context());
        REQUIRE(d.topic_stack.back().id == root.id);
    }

    SECTION("Outside-world replies stay in the same menu") {
        const auto world = select("Heard anything about the outside world?").topic;
        REQUIRE(world.id == "TALK_EVAC_MERCHANT_WORLD");
        d.transition_to(world, d.parent_context());
        d.prepare_responses(window, world, true);
        REQUIRE(d.can_go_back());
        CHECK(ask("Hordes?").find("Syracuse") != std::string::npos);
        CHECK(ask("Heard of anything better than the odd gun cache?").find("government facility")
              != std::string::npos);
    }

    SECTION(
        "Declining the Hub delivery returns to the outside-world menu without closing the offer") {
        const auto world = select("Heard anything about the outside world?").topic;
        REQUIRE(world.id == "TALK_EVAC_MERCHANT_WORLD");
        d.transition_to(world, d.parent_context());
        d.prepare_responses(window, world, true);
        const auto hub = talk_topic("TALK_EVAC_MERCHANT_HUB01");
        d.transition_to(select("Any other settlements nearby?").topic, d.parent_context());
        REQUIRE(d.topic_stack.back().id == hub.id);
        d.prepare_responses(window, hub, true);
        REQUIRE(d.can_go_back());
        d.transition_to(select("I think I'll leave that one alone.").topic, d.parent_context());
        REQUIRE(d.topic_stack.back().id == world.id);
        d.prepare_responses(window, world, true);
        CHECK(select("Any other settlements nearby?").topic.id == hub.id);
    }
}


/// Checks Owen's production discovery gates without starting map-dependent missions.
TEST_CASE("owen_mercer_dialogue", "[data][dialogue]") {
    const auto* hub_job = mission_type::get(
        mission_type_id("MISSION_FREE_MERCHANTS_HUB_DELIVERY_1"));
    REQUIRE(hub_job != nullptr);
    auto active_hub_job = hub_job->create(character_id());
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    auto owen = npc();
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &owen;

    const auto offers = [&](const std::string& from, const std::string& to) {
        conversation.gen_responses(talk_topic(from));
        return std::ranges::count_if(conversation.responses, [&](const talk_response& response) {
            return !response.reply && response.success.next_topic.id == to;
        });
    };
    const std::string root = "TALK_EVAC_MERCHANT";
    const std::string center = "TALK_EVAC_MERCHANT_CENTER";
    const std::string stock = "TALK_EVAC_MERCHANT_STOCK";
    const std::string world = "TALK_EVAC_MERCHANT_WORLD";
    const std::string hub = "TALK_EVAC_MERCHANT_HUB01";
    const std::string chemist = "TALK_EVAC_MERCHANT_CABIN_CHEMIST";
    const std::string ranch = "TALK_EVAC_MERCHANT_RANCH";

    const auto reply_contains =
        [&](const std::string& from, const std::string& text, const std::string& expected) {
            conversation.gen_responses(talk_topic(from));
            const auto matches = [&](const auto& response) {
                return response.truetext.translated() == text;
            };
            REQUIRE(std::ranges::count_if(conversation.responses, matches) == 1);
            const auto response = std::ranges::find_if(conversation.responses, matches);
            REQUIRE(response->reply);
            CHECK((*response->reply)(conversation).find(expected) != std::string::npos);
        };
    const auto settlements = "Any other settlements nearby?";
    const auto accept = "I could make the delivery for you.";
    CHECK(offers(root, world) == 0);
    player.set_value("npctalk_var_met_owen_mercer", "yes");
    CHECK(offers(root, world) == 1);
    CHECK(offers(root, hub) == 0);
    CHECK(offers(world, hub) == 1);
    CHECK(offers(hub, "TALK_NONE") == 2);
    const auto accepts_delivery = [&](const auto& response) {
        return response.truetext.translated() == accept && !response.reply
            && response.success.next_topic.id == "TALK_NONE";
    };
    CHECK(std::ranges::count_if(conversation.responses, accepts_delivery) == 1);
    CHECK(offers(root, chemist) == 0);
    CHECK(offers(world, chemist) == 1);
    CHECK(offers(center, ranch) == 0);
    CHECK(offers(root, "TALK_NONE") == 0);
    for (const auto& menu : {center, stock, world, std::string("TALK_EVAC_MERCHANT_BEGGARS1")}) {
        CHECK(offers(menu, "TALK_NONE") == 1);
    }

    SECTION("An accepted delivery cannot be offered or accepted again") {
        player.on_mission_assignment(active_hub_job);
        CHECK(offers(world, hub) == 0);
        CHECK(offers(hub, "TALK_NONE") == 1);
        reply_contains(world, settlements, "You've got the records");
    }
    SECTION("A completed delivery also closes the offer") {
        player.set_value(
            "npctalk_var_dialogue_intercom_completed_free_merchants_hub_delivery_1", "yes");
        CHECK(offers(world, hub) == 0);
        reply_contains(world, settlements, "You've delivered the records now.");
    }
    SECTION("Discovery changes the returning menu") {
        player.set_value("npctalk_var_knowledge_flag_tacoma_started", "yes");
        player.set_value("npctalk_var_cabin_chemist_lead", "yes");
        CHECK(offers(center, ranch) == 1);
        CHECK(offers(world, chemist) == 0);
    }
}
