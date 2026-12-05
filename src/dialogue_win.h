#pragma once

#include "color.h"
#include "cursesdef.h"
#include "ui/pane_layout.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

struct talk_data {
    char letter;
    nc_color col;
    std::string text;
};

enum class dialogue_message_type { npc, player, narrative };

struct dialogue_message {
    dialogue_message_type type;
    std::string speaker;
    std::string text;
};

class Character;
class ui_adaptor;
class input_context;

class dialogue_window {
public:
    void resize_dialogue(ui_adaptor& ui);
    size_t scroll_responses(int direction, size_t selection);
    void scroll_history(int direction);
    void display_responses(
        const std::vector<talk_data>& responses, size_t selected, bool back_available,
        const input_context& context, const std::string& title, const Character* preview);
    void reset_response_scroll();
    const std::vector<dialogue_message>& messages() const { return history; }
    void add_to_history(dialogue_message message);

private:
    struct response_rows {
        int first;
        int end;
    };

    catacurses::window window;
    std::vector<dialogue_message> history;
    std::vector<std::string> history_lines;
    std::vector<response_rows> response_spans;
    int history_width = 0;
    int history_offset = 0; // Distance from the newest line.
    int history_rows = 0;
    int response_offset = 0;
    int response_count = 0;
    int response_height = 0;
    std::optional<size_t> last_selection;
};
