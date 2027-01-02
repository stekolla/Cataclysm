#pragma once
#include "safe_reference.h"
#include "ui/menu_style.h"
#include "ui/tab_navigation.h"

#include <optional>

class avatar;
class Character;
class input_context;
class item;
class ui_adaptor;

namespace inventory_browser {
auto lookup_key(input_context& context, const std::string& action) -> int;
auto item_id(const item* it) -> std::string;

enum view { inventory_tab, equipment_tab, protection_tab };

struct equipment_position {
    safe_reference<item> focus;
    std::string region;
    bool filtered = false;
    int offset = 0;
    int region_offset = 0;
};

auto open(avatar& you, view initial) -> void;
auto show_equipment(Character& who, tab_navigation& tabs, equipment_position& position) -> bool;

struct browser_frame {
    int scroll = 0;
    int page = 1;
    item* inspected = nullptr;
    std::optional<item_info_data> details;
    text_grid frame;
    text_grid info;
    std::optional<menu_style::menu_layout> layout;

    auto inspect(item& it, const std::string& lead = {}) -> void;
    auto examine(const item& it) const -> void;
    auto scroll_details(const std::string& action) -> bool;
};

struct tabbed_frame: browser_frame {
    explicit tabbed_frame(tab_navigation& navigation): tabs(navigation) {}
    tab_navigation& tabs;
    auto draw_tabs(const input_context& context, bool show_hint = true) const -> void;
    auto resize_frame(ui_adaptor& ui, int footer) -> void;
    auto capacity(const Character& who, const std::string& suffix) const -> void;
};
} // namespace inventory_browser
