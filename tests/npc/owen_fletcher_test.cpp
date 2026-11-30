#include "../catch/catch.hpp"
#include "avatar.h"
#include "cata_utility.h"
#include "dialogue.h"
#include "mission.h"
#include "npc.h"

#include <algorithm>
#include <string>
#include <utility>

/// Check that active and completed trials unlock replacements at Fletcher's counter,
/// without leaving a second route to buy them from the research lead.
TEST_CASE("owen_fletcher_replacement_stock_gates", "[data][dialogue][hub_01]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    auto speaker = npc();
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &speaker;

    const auto& sokolov = string_id<npc_template>("hub_researcher_sokolov").obj();
    const auto& fletcher = string_id<npc_template>("hub_owen_fletcher").obj();
    const auto stock = std::string("TALK_HUB_FLETCHER_STOCK");
    const auto count_routes_to_stock = [&](const std::string& topic) {
        conversation.gen_responses(talk_topic(topic));
        return std::ranges::count_if(conversation.responses, [&](const auto& response) {
            return response.success.next_topic.id == stock;
        });
    };
    CHECK(count_routes_to_stock(sokolov.guy->chatbin.first_topic) == 0);
    CHECK(count_routes_to_stock(fletcher.guy->chatbin.first_topic) == 1);
    CHECK(count_routes_to_stock(stock) == 0);

    const auto* trial = mission_type::get(mission_type_id("MISSION_HUB_ROBOTICS_TALON"));
    REQUIRE(trial != nullptr);
    auto active_trial = trial->create(character_id());
    player.on_mission_assignment(active_trial);
    CHECK(count_routes_to_stock(stock) == 2);

    player.on_mission_finished(active_trial);
    player.set_value("npctalk_var_dialogue_hub_robotics_talon", "complete");
    CHECK(count_routes_to_stock(stock) == 2);
}
