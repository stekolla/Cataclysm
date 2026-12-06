#include "avatar.h"
#include "catch/catch.hpp"
#include "character_id.h"
#include "dialogue.h"
#include "input.h"
#include "item.h"
#include "json.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "string_formatter.h"
#include "type_id.h"

#include <sstream>
#include <string>

/// Loads a local mission and checks that acceptance delivers its advice without extra questions.
TEST_CASE("dialogue_mission_acceptance_includes_advice", "[data][npc_talk]") {
    auto input = std::istringstream(R"({"type_id":"MISSION_TEST_TURN_IN_KILL"})");
    auto json = JsonIn(input);
    auto quest = mission();
    quest.deserialize(json);
    auto speaker = avatar();
    auto listener = npc();
    listener.chatbin.mission_selected = &quest;
    auto d = dialogue();
    d.alpha = &speaker;
    d.beta = &listener;
    const auto accepted = talk_topic("TALK_MISSION_ACCEPTED");

    CHECK(d.dynamic_line(accepted) == "Thank you.  Good luck.");
    d.gen_responses(accepted);
    REQUIRE(d.responses.size() == 2);
    CHECK(d.responses[0].success.next_topic.id == "TALK_NONE");
    CHECK(d.responses[1].success.next_topic.id == "TALK_DONE");
}

/// Checks that incompatible reply forms fail during parsing, before gameplay can discard effects.
TEST_CASE("dialogue_reply_rejects_ambiguous_json", "[unit][npc_talk]") {
    const auto field =
        GENERATE(R"("topic":"TALK_DONE")", R"("success":{})", R"("failure":{})", R"("trial":{})");
    auto input = std::istringstream(string_format(R"({"text":"Ask","reply":"Answer",%s})", field));
    auto json = JsonIn(input);
    CHECK_THROWS_WITH(talk_response(json.get_object()), Catch::Contains("reply cannot be combined"));

    auto repeat_input = std::istringstream(
        R"({"for_item":"FMCNote","response":{"text":"Ask","reply":"Answer"}})");
    auto repeat_json = JsonIn(repeat_input);
    CHECK_THROWS_WITH(json_talk_repeat_response(repeat_json.get_object()),
                      Catch::Contains("reply is not supported in repeat responses"));
}

/// Uses the same keyboard navigation decoding as the response screen, even with no options.
TEST_CASE("dialogue_escape_does_not_select_an_option", "[unit][npc_talk]") {
    const auto d = dialogue();
    REQUIRE(d.responses.empty());
    const auto leave = d.navigation_for_key(KEY_ESCAPE);
    REQUIRE(leave);
    CHECK(leave->action == dialogue_action::leave);
    CHECK_FALSE(leave->authored);
    CHECK_FALSE(d.navigation_for_key(KEY_BACKSPACE));
    CHECK_FALSE(d.navigation_for_key(KEY_ENTER));
    CHECK_FALSE(d.navigation_for_key('q'));
}

/// Exercises entry, selection and refresh through fixture topics with effects and gated choices.
TEST_CASE("dialogue_inline_reply_refresh_and_back", "[integration][npc_talk][dialogue]") {
    auto speaker = avatar();
    auto listener = npc();
    listener.name = "Listener";
    listener.personality.aggression = 0;
    auto d = dialogue();
    d.alpha = &speaker;
    d.beta = &listener;
    auto window = dialogue_window();
    const auto root = talk_topic("TALK_TEST_REPLY_ROOT");
    auto menu = talk_topic("TALK_TEST_REPLY_MENU");
    menu.item_type = itype_id("FMCNote");
    const auto nested = talk_topic("TALK_TEST_REPLY_NESTED");
    d.add_topic(root);
    d.initialize_navigation(0);
    d.prepare_responses(window, root, true);
    CHECK_FALSE(d.can_go_back());
    CHECK(speaker.get_value("npctalk_var_reply_entries") == "1");
    d.cur_item = itype_id("water");
    d.reason = "parent reason";
    d.transition_to(menu, d.parent_context());
    d.prepare_responses(window, menu, true);
    REQUIRE(d.can_go_back());
    REQUIRE(d.responses.size() == 3);
    const auto selected = d.responses[0].create_option_line(d, 'a');
    const auto before = window.messages().size();
    const auto result = d.select_response(window, menu, 0, selected.text);
    CHECK(result.action == dialogue_action::stay);
    CHECK(result.topic.item_type == menu.item_type);
    CHECK(result.authored);
    REQUIRE(window.messages().size() == before + 2);
    CHECK(window.messages()[before].type == dialogue_message_type::player);
    CHECK(window.messages()[before].speaker == "You");
    CHECK(window.messages()[before].text.find("Ask about the item") != std::string::npos);
    CHECK(window.messages().back().type == dialogue_message_type::npc);
    CHECK(window.messages().back().speaker == "Listener");
    CHECK(window.messages().back().text.find(item::nname(menu.item_type, 2)) != std::string::npos);
    CHECK(speaker.get_value("npctalk_var_reply_asked") == "yes");
    CHECK(speaker.get_value("npctalk_var_reply_count") == "1");

    d.prepare_responses(window, menu, false);
    REQUIRE(d.responses.size() == 4);
    CHECK_FALSE(d.has_discussed(d.responses[0]));
    CHECK(d.has_discussed(d.responses[1]));
    CHECK(d.responses[1].create_option_line(d, 'b').col == selected.col);
    CHECK(window.messages().size() == before + 2);
    CHECK(speaker.get_value("npctalk_var_reply_count") == "1");

    const auto repeated = d.select_response(window, menu, 1, selected.text);
    CHECK(repeated.action == dialogue_action::stay);
    CHECK(speaker.get_value("npctalk_var_reply_count") == "2");
    CHECK(window.messages().size() == before + 4);
    auto new_conversation = dialogue();
    new_conversation.add_topic(menu);
    new_conversation.cur_item = menu.item_type;
    CHECK_FALSE(new_conversation.has_discussed(d.responses[1]));

    d.transition_to(nested, d.parent_context());
    d.prepare_responses(window, nested, true);
    REQUIRE(d.responses.empty());
    CHECK(d.navigation_for_key(KEY_ESCAPE)->action == dialogue_action::leave);
    CHECK(d.navigation_for_key(KEY_BACKSPACE)->action == dialogue_action::back);
    const auto before_back = window.messages().size();
    REQUIRE(d.resume_parent());
    CHECK(d.topic_stack.back().item_type == menu.item_type);
    d.prepare_responses(window, d.topic_stack.back(), false);
    REQUIRE(d.responses.size() == 4);
    REQUIRE(d.resume_parent());
    REQUIRE(d.topic_stack.size() == 1);
    CHECK(d.topic_stack.back().id == root.id);
    CHECK(d.cur_item == itype_id("water"));
    CHECK(d.reason == "parent reason");
    d.prepare_responses(window, root, false);
    REQUIRE(d.responses.size() == 2);
    CHECK(window.messages().size() == before_back);
    CHECK(speaker.get_value("npctalk_var_reply_entries") == "1");

    d.transition_to(root, d.parent_context());
    REQUIRE(d.topic_stack.size() == 1);
    d.prepare_responses(window, root, true);
    CHECK(window.messages().size() == before_back + 1);
    CHECK(speaker.get_value("npctalk_var_reply_entries") == "2");
}

TEST_CASE("npc_inspection_limits_attribute_estimates", "[data][npc_talk]") {
    auto observer = avatar();
    auto subject = npc();
    observer.setID(character_id(1));
    subject.setID(character_id(2));
    subject.str_max = 9;
    subject.dex_max = 11;
    subject.int_max = 13;
    subject.per_max = 15;
    subject.set_fatigue(0);
    observer.per_cur = 3;
    observer.int_cur = 1;
    CHECK(npc_inspection::assess(observer, subject).attributes
          == "Strength: Unknown\nDexterity: Unknown\nIntelligence: Unknown\nPerception: Unknown");

    observer.per_cur = 10;
    observer.int_cur = 9;
    auto assessment = npc_inspection::assess(observer, subject);
    CHECK(assessment.attributes
          == "Strength: 8 - 10\nDexterity: Unknown\nIntelligence: Unknown\nPerception: Unknown");
    CHECK(assessment.condition.empty());

    observer.int_cur = 10;
    assessment = npc_inspection::assess(observer, subject);
    CHECK(assessment.attributes
          == "Strength: 8 - 10\nDexterity: 8 - 12\nIntelligence: Unknown\nPerception: Unknown");
    CHECK(assessment.condition.empty());

    observer.per_cur = 16;
    observer.int_cur = 12;
    CHECK(npc_inspection::assess(observer, subject).attributes
          == "Strength: 9 - 10\nDexterity: 10 - 12\nIntelligence: 12 - 15\nPerception: 12 - 16");
}

/// Checks Back eligibility across startup, unmarked, and mission frames.
TEST_CASE("dialogue_back_does_not_expose_startup_frames", "[integration][npc_talk][dialogue]") {
    auto speaker = avatar();
    auto listener = npc();
    auto d = dialogue();
    d.alpha = &speaker;
    d.beta = &listener;
    const auto root = talk_topic("TALK_TEST_REPLY_ROOT");
    const auto menu = talk_topic("TALK_TEST_REPLY_MENU");
    d.add_topic(root);
    d.add_topic(menu);
    d.initialize_navigation(0);
    CHECK_FALSE(d.can_go_back());
    CHECK_FALSE(d.parent_context());
    d.transition_to(talk_topic("TALK_NONE"));
    REQUIRE(d.topic_stack.size() == 1);
    const auto parent = d.parent_context();
    REQUIRE(parent);
    d.transition_to(talk_topic("TALK_TEST_START"), parent);
    CHECK_FALSE(d.can_go_back());
    d.transition_to(talk_topic("TALK_MISSION_DESCRIBE"), d.parent_context());
    CHECK_FALSE(d.parent_context());
    d.transition_to(talk_topic("TALK_MISSION_OFFER"));
    CHECK_FALSE(d.can_go_back());
    d.transition_to(talk_topic("TALK_NONE"));
    REQUIRE(d.topic_stack.size() == 2);
    CHECK(d.topic_stack.back().id == "TALK_TEST_START");
    d.transition_to(talk_topic("TALK_DONE"));
    CHECK(d.done);
}

/// A hostile reply applies its opinion once and skips evaluation of the NPC line.
TEST_CASE("dialogue_reply_honors_hostile_termination", "[integration][npc_talk][dialogue]") {
    auto speaker = avatar();
    auto listener = npc();
    listener.personality.aggression = 0;
    auto d = dialogue();
    d.alpha = &speaker;
    d.beta = &listener;
    const auto menu = talk_topic("TALK_TEST_REPLY_MENU");
    d.add_topic(menu);
    auto window = dialogue_window();
    d.prepare_responses(window, menu, true);
    REQUIRE(d.responses.size() == 3);
    const auto hostile = d.responses[2].create_option_line(d, 'c');
    CHECK(hostile.col == c_white);
    const auto before = window.messages().size();
    const auto result = d.select_response(window, menu, 2, hostile.text);
    CHECK(result.action == dialogue_action::forced_end);
    CHECK(result.topic.id == "TALK_DONE");
    CHECK(result.authored);
    CHECK(listener.op_of_u.anger == 100);
    CHECK(window.messages().size() == before + 1);
}
