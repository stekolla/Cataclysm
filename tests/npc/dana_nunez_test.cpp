#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "game.h"
#include "item.h"
#include "item_category.h"
#include "mission.h"
#include "npc.h"
#include "type_id.h"

#include <algorithm>
#include <utility>

/// Generate Dana's real dialogue options to check prices, stock timers, and Tacoma handoffs.
TEST_CASE("dana_refugee_bread_and_tacoma_dialogue", "[npc_talk][refugee_center]") {
    auto& u = get_avatar();
    auto previous_avatar = avatar();
    std::swap(u, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(u, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto d = dialogue();
    auto& dana = dialogue_test_helpers::prep_test(d);
    const auto offers = [&](const auto& topic, const auto& destination) {
        d.gen_responses(talk_topic(topic));
        return std::ranges::count_if(d.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == destination;
        });
    };

    const auto greeting = "TALK_REFUGEE_Dana_1";
    const auto bakery = "TALK_REFUGEE_Dana_Background_baking";
    const auto sold = "TALK_REFUGEE_Dana_Background_baking2";
    const auto pablo_situation = "TALK_REFUGEE_Pablo_Situation";
    const auto pablo_camp = "TALK_REFUGEE_Pablo_Recruit";
    const auto dana_camp = "TALK_REFUGEE_Dana_Recruit";
    CHECK(offers(greeting, dana_camp) == 0);
    REQUIRE(offers(pablo_situation, pablo_camp) == 1);
    const auto invite = std::ranges::find_if(d.responses, [&](const auto& reply) {
        return reply.success.next_topic.id == pablo_camp;
    });
    REQUIRE(invite != d.responses.end());
    CHECK(invite->success.apply(d).id == pablo_camp);
    CHECK(offers(pablo_situation, pablo_camp) == 0);
    CHECK(offers(greeting, dana_camp) == 1);
    CHECK(offers("TALK_REFUGEE_Dana_1_firstmeet", dana_camp) == 1);
    CHECK(offers(dana_camp, "TALK_NONE") == 1);
    CHECK(offers(greeting, "TALK_REFUGEE_Dana_Background") == 1);
    CHECK(offers(greeting, "TALK_REFUGEE_Dana_Tacoma") == 0);
    const auto ranch = "npctalk_var_recruit_general_Nunez_Tacoma";
    u.set_value("npctalk_var_knowledge_flag_tacoma_started", "yes");
    REQUIRE(offers(greeting, "TALK_REFUGEE_Dana_Tacoma") == 1);
    d.apply_speaker_effects(talk_topic("TALK_REFUGEE_Dana_Tacoma"));
    CHECK(u.get_value(ranch) == "phase_1");
    REQUIRE(offers("TALK_RANCH_FOREMAN", "TALK_RANCH_FOREMAN_Nunez") == 1);
    d.apply_speaker_effects(talk_topic("TALK_RANCH_FOREMAN_Nunez"));
    CHECK(u.get_value(ranch) == "phase_2");
    d.apply_speaker_effects(talk_topic("TALK_REFUGEE_Dana_Tacoma"));
    CHECK(u.get_value(ranch) == "phase_2");
    const auto select = [&](const auto& topic, const auto& next) {
        REQUIRE(offers(topic, next) == 1);
        const auto reply = std::ranges::find_if(d.responses, [&](const auto& candidate) {
            return candidate.success.next_topic.id == next;
        });
        CHECK(reply->success.apply(d).id == next);
    };
    select(greeting, "TALK_REFUGEE_Dana_Tacoma2");
    CHECK(u.get_value(ranch) == "phase_3");
    const auto pablo = "TALK_REFUGEE_Pablo_1_firstmeet";
    select(pablo, "TALK_REFUGEE_Pablo_Tacoma2");
    CHECK(u.get_value(ranch) == "phase_4");
    CHECK(offers(pablo, "TALK_REFUGEE_Pablo_Tacoma2") == 0);
    CHECK(offers(greeting, "TALK_REFUGEE_Dana_Tacoma") == 0);
    CHECK(offers(greeting, "TALK_REFUGEE_Dana_Tacoma2") == 0);

    const auto flour = itype_id("flour");
    const auto regular = itype_id("sourdough_bread");
    const auto improved = itype_id("Dana_sourdough_bread");
    const auto revival = efftype_id("dana_sourdough_revival");
    const auto stock = efftype_id("dana_baking_sold");
    const auto discount = efftype_id("dana_barter_success");
    u.i_add(item::spawn(flour, calendar::turn, 6));
    CHECK(offers(bakery, sold) == 0);
    const auto buy = [&](const auto& bread) {
        const auto reply = std::ranges::find_if(d.responses, [&](const auto& candidate) {
            return candidate.success.next_topic.id == sold;
        });
        REQUIRE(reply != d.responses.end());
        CHECK(reply->success.apply(d).id == sold);
        CHECK(u.charges_of(flour) == 0);
        CHECK(u.has_amount(bread, 1));
        d.apply_speaker_effects(talk_topic(sold));
    };
    const auto discounted = "TALK_REFUGEE_Dana_Background_baking2_yesbarter";
    d.apply_speaker_effects(talk_topic(discounted));
    CHECK(dana.get_effect(discount).get_duration() == 24_hours);
    REQUIRE(offers(discounted, sold) == 1);
    buy(regular);
    CHECK(offers(bakery, sold) == 0);
    CHECK(dana.get_effect(stock).get_duration() == 18_hours);
    dana.remove_effect(stock);
    dana.remove_effect(discount);

    u.set_value("npctalk_var_mission_flag_Dana_Sourdough", "yes");
    u.i_add(item::spawn(flour, calendar::turn, 8));
    dana.add_effect(revival, 14_days);
    CHECK(offers(bakery, sold) == 0);
    dana.remove_effect(revival);
    REQUIRE(offers(bakery, sold) == 1);
    buy(improved);
}
