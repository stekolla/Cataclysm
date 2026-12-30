#pragma once
#include "ui/menu_style.h"

#include <optional>

class Character;
class input_context;
class item;
class ui_adaptor;

namespace inventory_browser {
auto lookup_key(input_context& context, const std::string& action) -> int;
auto item_id(const item* it) -> std::string;

struct browser_frame {
    int scroll = 0;
    int page = 1;
    item* inspected = nullptr;
    std::optional<item_info_data> details;
    catacurses::window frame;
    catacurses::window info;
    std::optional<menu_style::menu_layout> layout;

    auto resize_frame(ui_adaptor& ui, int footer, bool tabs) -> void;
    auto capacity(const Character& who, const std::string& suffix) const -> void;
    auto inspect(item& it, const std::string& lead = {}) -> void;
    auto examine(const item& it) const -> void;
    auto scroll_details(const std::string& action) -> bool;
};
} // namespace inventory_browser
