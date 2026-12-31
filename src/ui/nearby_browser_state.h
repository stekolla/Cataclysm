#pragma once

#include "ui/nearby_browser.h"

#include <string>
#include <vector>

class Creature;
class map_item_stack;

namespace catacurses {
class window;
} // namespace catacurses
using text_grid = catacurses::window;

class nearby_browser_state {
public:
    bool allow_monster_look_fire = false;
    auto show(game& session) -> void;

private:
    enum class menu_result : int {
        CHANGE_TAB,
        QUIT,
        FIRE,
    };

    auto list_items(game& session, const std::vector<map_item_stack>& item_list) -> menu_result;
    auto list_monsters(game& session, const std::vector<Creature*>& monster_list) -> menu_result;
    auto draw_item_list_border(const catacurses::window& window, bool bRadiusSort) const -> void;

    std::string item_filter;
    std::string list_item_upvote;
    std::string list_item_downvote;
};
