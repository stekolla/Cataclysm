#if defined(__EMSCRIPTEN__)

#    include "avatar.h"
#    include "cached_options.h"
#    include "cata_utility.h"
#    include "catch/catch.hpp"
#    include "dialogue.h"
#    include "dialogue_win.h"
#    include "input.h"
#    include "npc.h"
#    include "options.h"
#    include "output.h"
#    include "state_helpers.h"
#    include "ui_manager.h"

#    include <SDL3/SDL.h>
#    include <string>
#    include <vector>

/// Runs the real response window with SDL keyboard events and a local dialogue fixture.
TEST_CASE("dialogue_window_handles_keyboard_input", "[npc_talk][wasm]") {
    auto restore_test_mode = restore_on_out_of_scope(test_mode);
    auto restore_screen_width = restore_on_out_of_scope(TERMX);
    auto restore_screen_height = restore_on_out_of_scope(TERMY);
    auto restore_screen = restore_on_out_of_scope(catacurses::stdscr);
    const auto restore_timeout = on_out_of_scope([timeout = inp_mngr.get_timeout()] {
        inp_mngr.set_timeout(timeout);
    });
    const auto close_screen = on_out_of_scope([] { catacurses::endwin(); });
    {
        // Interface startup reloads options. Keep the test world's loaded options.
        const auto restore_options = restore_on_out_of_scope(get_options());
        catacurses::init_interface();
    }
    TERMX = get_terminal_width();
    TERMY = get_terminal_height();
    test_mode = false;

    auto speaker = avatar();
    auto listener = npc();
    auto d = dialogue();
    d.alpha = &speaker;
    d.beta = &listener;
    auto window = dialogue_window();
    const auto root = talk_topic("TALK_TEST_REPLY_ROOT");
    const auto menu = talk_topic("TALK_TEST_REPLY_MENU");
    d.add_topic(root);
    d.initialize_navigation(0);
    d.prepare_responses(window, root, true);

    const auto press = [&](SDL_Keycode key) {
        SDL_Event event = {};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.key = key;
        REQUIRE(SDL_PushEvent(&event));
        return d.opt(window, "Listener");
    };

    auto history_size = window.messages().size();
    const auto leave = press(SDLK_ESCAPE);
    REQUIRE(leave.action == dialogue_action::leave);
    CHECK_FALSE(leave.authored);
    CHECK(window.messages().size() == history_size);

    d.transition_to(menu, d.parent_context());
    d.prepare_responses(window, menu, true);
    REQUIRE(d.can_go_back());
    history_size = window.messages().size();
    const auto back = press(SDLK_BACKSPACE);
    REQUIRE(back.action == dialogue_action::back);
    CHECK_FALSE(back.authored);
    REQUIRE(d.resume_parent());
    d.prepare_responses(window, d.topic_stack.back(), false);
    CHECK(window.messages().size() == history_size);

    // Give q a real response to catch conflicts with inherited quit bindings.
    d.responses.resize(17, d.responses.front());
    auto& letter_response = d.responses.back();
    letter_response.truetext = no_translation("Selected by letter.");
    letter_response.success.next_topic = talk_topic("TALK_DONE");
    SDL_Event letter = {};
    letter.type = SDL_EVENT_TEXT_INPUT;
    letter.text.text = "q";
    REQUIRE(SDL_PushEvent(&letter));
    const auto selected = d.opt(window, "Listener");
    CHECK(selected.action == dialogue_action::transition);
    CHECK(selected.authored);
    CHECK(selected.topic.id == "TALK_DONE");
    REQUIRE(window.messages().size() == history_size + 1);
    CHECK_THAT(window.messages().back(), Catch::Contains("Selected by letter."));

    const auto restore_full_width = restore_on_out_of_scope(FULL_SCREEN_WIDTH);
    const auto restore_full_height = restore_on_out_of_scope(FULL_SCREEN_HEIGHT);
    FULL_SCREEN_WIDTH = TERMX = 80;
    FULL_SCREEN_HEIGHT = TERMY = 24;
    auto long_text = std::string("Start of the response.");
    for (auto line = 0; line < TERMY; ++line) { long_text += "\nA line of response text."; }
    const auto responses = std::vector<talk_data>{
        {'a', c_white, long_text},
        {'b', c_white, long_text},
    };
    auto ui = ui_adaptor();
    window.resize_dialogue(ui);
    const auto context = input_context("DIALOGUE_CHOOSE_RESPONSE");
    const auto draw = [&](size_t selected) {
        window.print_header("Listener");
        window.display_responses(responses, selected, false, context);
    };

    draw(0);
    const auto continuation = window.page_responses(true);
    REQUIRE(continuation.has_value());
    CHECK(*continuation == 0);
    draw(*continuation);
    const auto next_response = window.page_responses(true);
    REQUIRE(next_response.has_value());
    REQUIRE(*next_response == 1);
    draw(*next_response);
    const auto previous_response = window.page_responses(false);
    REQUIRE(previous_response.has_value());
    CHECK(*previous_response == 0);
}
#endif
