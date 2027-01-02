#include "ui/inventory_browser.h"

#include "avatar.h"
#include "avatar_action.h"
#include "examine_item_menu.h"
#include "game_inventory.h"
#include "input.h"
#include "inventory.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_category.h"
#include "item_functions.h"
#include "item_search.h"
#include "map/map.h"
#include "output.h"
#include "rot.h"
#include "safe_reference.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "translations.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/catalogue_tree.h"
#include "ui/inventory_frame.h"
#include "ui/menu_style.h"
#include "ui_manager.h"
#include "units_utility.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>

namespace inventory_browser {
auto make_context() -> input_context {
    input_context context("INVENTORY");
    context.register_action("UP", to_translation("Previous row"));
    context.register_action("DOWN", to_translation("Next row"));
    context.register_action("LEFT", to_translation("Collapse category"));
    context.register_action("RIGHT", to_translation("Expand category"));
    context.register_action("HOME", to_translation("First row"));
    context.register_action("END", to_translation("Last row"));
    context.register_action("CONFIRM", to_translation("Show actions or toggle category"));
    for (const auto* action :
         {"NEXT_TAB", "PREV_TAB", "PAGE_UP", "PAGE_DOWN", "QUIT", "HELP_KEYBINDINGS",
          "INVENTORY_FILTER", "EXAMINE", "WIELD", "WEAR", "TOGGLE_FAVORITE"}) {
        context.register_action(action);
    }
    context.register_action("SORT", to_translation("Sort inventory"));
    context.register_action("LOOKUP_HOTKEY", to_translation("Focus by hotkey"));
    context.register_action("REASSIGN", to_translation("Assign hotkey"));
    context.register_action("TEXT_SCROLL_UP", to_translation("Scroll details up"));
    context.register_action("TEXT_SCROLL_DOWN", to_translation("Scroll details down"));
    context.register_action("ACTIVATE", to_translation("Activate"));
    context.register_action("RELOAD", to_translation("Reload"));
    context.register_action("MEND", to_translation("Repair & Modify"));
    context.register_action("DROP", to_translation("Drop"));
    context.register_action("unload_all", to_translation("Unload all"));
    context.register_action("ANY_INPUT");
    return context;
}

auto shortcut(input_context& context, char key) -> std::string {
    if (!key) { return {}; }
    const std::string letter(1, key);
    if (!context.get_available_single_char_hotkeys(letter).empty()) { return letter; }
    return context.get_desc("LOOKUP_HOTKEY", 1) + letter;
}

auto item_id(const item* it) -> std::string {
    // Only used within this open browser. Names and type IDs are not unique.
    return std::to_string(reinterpret_cast<std::uintptr_t>(it));
}

auto lookup_key(input_context& context, const std::string& action) -> int {
    const int key =
        action == "LOOKUP_HOTKEY"
            ? popup_getkey(_("Focus which hotkey?"))
            : context.get_raw_input().get_first_input();
    return inv_chars.valid(key) ? key : 0;
}

auto tabbed_frame::draw_tabs(const input_context& context, bool show_hint) const -> void {
    menu_style::draw_menu(frame, *layout, {});
    menu_style::draw_menu_tabs(frame, *layout, tabs);
    if (!show_hint) { return; }
    int used = layout->tabs.x;
    for (const auto& tab : tabs.tabs()) { used += utf8_width(tab.label) + 3; }
    constexpr int width = 24;
    if (used + width <= layout->width) {
        const auto hint =
            format_action_hints(context, {{"NEXT_TAB", to_translation("Switch view")}}, width);
        draw_action_hints(frame, point(layout->width - width, layout->tabs.y + 1), hint, 1);
    }
}

auto tabbed_frame::resize_frame(ui_adaptor& ui, int footer) -> void {
    const int width = std::min(TERMX, 2 * FULL_SCREEN_WIDTH);
    const point origin((TERMX - width) / 2, 0);

    const int list_share = tabs.active() != inventory_tab && width < 100 ? 63 : 65;
    layout = menu_style::calculate_menu_layout(
        {.width = width,
         .height = TERMY,
         .top = 0,
         .primary_tabs = true,
         .summary_rows = 1,
         .pane_headings = true,
         .footer_rows = footer,
         .panes = {{list_share, 26}, {100 - list_share, 18}}});
    frame = text_grid(origin, point(width, TERMY));
    if (layout) {
        page = layout->panes[0].content.height;
        const auto& area = layout->panes[1].interior;
        info = text_grid(origin + menu_style::origin(area), point(area.width, area.height));
    }
    ui.position_from_window(frame);
}

auto tabbed_frame::capacity(const Character& you, const std::string& suffix) const -> void {
    if (tabs.active() != inventory_tab) {
        const auto& area = layout->summary;
        const bool wide = area.width >= 105;
        const auto gauge =
            [&](int x, const std::string& label, double used, double max,
                const std::string& units) {
                const auto color = used > max ? c_yellow : c_light_green;
                mvwprintz(frame, point(x, area.y), c_light_gray, label);
                x += utf8_width(label) + 1;
                if (wide) {
                    const int filled =
                        max > 0 ? std::clamp(static_cast<int>(10 * used / max), 0, 10) : 0;
                    for (int i = 0; i < 10; ++i) {
                        mvwprintz(frame, point(x++, area.y), i < filled ? color : c_dark_gray, "━");
                    }
                    ++x;
                }
                trim_and_print(frame, point(x, area.y), 19, color,
                               string_format("%.2f/%.1f %s", used, max, units));
            };
        gauge(area.x, _("Weight"), convert_weight(you.weight_carried()),
              convert_weight(you.weight_capacity()), weight_units());
        gauge(area.x + (wide ? 40 : 26), _("Volume"),
              convert_volume(to_milliliter(you.volume_carried())),
              convert_volume(to_milliliter(you.volume_capacity())), volume_units_abbr());
        const int remaining = area.width - (wide ? 80 : 52);
        if (remaining > 0) {
            const int size = std::min(remaining, utf8_width(remove_color_tags(suffix)));
            trim_and_print(
                frame, point(area.x + area.width - size, area.y), size, c_light_gray, suffix);
        }
        return;
    }
    const auto summary = string_format(
        _("Weight %.1f/%.1f %s   Volume %s/%s %s   Filter %s"),
        convert_weight(you.weight_carried()), convert_weight(you.weight_capacity()), weight_units(),
        format_volume(you.volume_carried()), format_volume(you.volume_capacity()),
        volume_units_abbr(), suffix);
    trim_and_print(
        frame, menu_style::origin(layout->summary), layout->summary.width, c_light_gray, summary);
}

auto browser_frame::inspect(item& target, const std::string& lead) -> void {
    auto* it = &target;
    if (inspected != it) {
        scroll = 0;
        details.reset();
        inspected = it;
    }
    if (!details) {
        details.emplace(
            lead.empty() ? it->tname() : it->tname() + "\n" + lead,
            lead.empty() ? it->type_name() : std::string{},
            it->info(rot::temp::for_location(get_map(), *it)), std::vector<iteminfo>{}, scroll);
        details->without_getch = true;
        details->without_border = true;
        details->scrollbar_left = false;
        details->use_full_win = true;
    }
    draw_item_info(info, *details);
}

auto browser_frame::examine(const item& it) const -> void {
    auto data = item_info_data(it.tname(), it.type_name(), details->get_item_display(), {});
    data.handle_scrolling = true;
    draw_item_info([] { return text_grid(point_zero, point(TERMX, TERMY)); }, data);
}

auto browser_frame::scroll_details(const std::string& action) -> bool {
    if (action == "TEXT_SCROLL_UP") {
        --scroll;
        return true;
    }
    if (action == "TEXT_SCROLL_DOWN") {
        ++scroll;
        return true;
    }
    return false;
}
} // namespace inventory_browser

namespace {
enum class order { category, name, weight, volume };
struct totals {
    units::mass weight = 0_gram;
    units::volume volume = 0_ml;
};
struct stack_row {
    inventory_entry entry;
    totals size;
    std::string label;
    std::string id;
};
struct search_origin {
    safe_reference<item> target;
    std::string focus;
    int offset = 0;
};

using inventory_browser::item_id;
class browser: private inventory_browser::tabbed_frame {
    avatar& you;
    input_context context = inventory_browser::make_context();
    const std::array<std::string, 4> orders{_("Category"), _("Name"), _("Heaviest"), _("Largest")};
    order sort = order::category;
    std::string filter;
    std::set<std::string> collapsed;
    std::optional<search_origin> before_search;
    bool can_unload = false;
    catalogue::tree tree;
    std::vector<stack_row> rows;
    std::map<std::string, totals> groups;
    int offset = 0;
    auto selected() const -> item* {
        const auto* node = tree.focused();
        return node && !node->group ? rows[node->entry].entry.any_item() : nullptr;
    }

    auto refresh(const std::string& focus) -> void {
        tree.refresh(
            focus,
            [&](const auto& group) { return !filter.empty() || !collapsed.contains(group.id); },
            [&](int index) { return rows[index].id; });
    }

    auto rebuild(std::string focus, item* reveal = nullptr) -> void {
        rows.clear();
        groups.clear();
        tree.clear();
        details.reset();
        can_unload = std::ranges::any_of(you.all_items(), [](const item* it) {
            return item_funcs::can_be_unloaded(*it);
        });
        auto entries = inventory_browser::carried_entries(you);
        if (!filter.empty() || reveal) {
            const auto equipped = [&](item& it, const char* category) {
                if (!filter.empty() || reveal == &it) {
                    entries
                        .emplace_back(std::vector<item*>{&it}, &item_category_id(category).obj());
                }
            };
            for (auto* held : you.wielded_items()) { equipped(*held, "WEAPON_HELD"); }
            for (auto* worn : you.worn) { equipped(*worn, "ITEMS_WORN"); }
        }
        const auto matches = filter_from_string<
            inventory_entry>(filter, [](const std::string& term) {
            return default_preset.get_filter(term);
        });
        for (auto& entry : entries) {
            if (!matches(entry)) { continue; }
            if (sort == order::category) {
                entry.update_cache();
            } else {
                // Durability bars and markup should not determine alphabetical order.
                entry.cached_name = to_lower_case(
                    remove_color_tags(entry.any_item()->tname(1, false)));
            }
            totals size;
            for (auto* it : entry.locations) {
                size.weight += it->weight();
                size.volume += it->volume();
            }
            const auto* it = entry.any_item();
            const auto id = item_id(it);
            if (reveal && std::ranges::contains(entry.locations, reveal)) {
                focus = id;
                if (filter.empty() && sort == order::category) {
                    collapsed.erase(entry.get_category_ptr()->id.str());
                }
            }
            std::string label = default_preset.get_cell_text(entry, 0);
            if (you.is_wielding(*it)) {
                label = string_format(_("Wielded · %s"), label);
            } else if (you.is_worn(*it)) {
                label = string_format(_("Worn · %s"), label);
            }
            rows.push_back({std::move(entry), size, std::move(label), id});
        }
        std::ranges::stable_sort(rows, [&](const stack_row& a, const stack_row& b) {
            if (sort == order::category) {
                const auto& left = *a.entry.get_category_ptr();
                const auto& right = *b.entry.get_category_ptr();
                return left != right ? left < right : default_preset.sort_compare(a.entry, b.entry);
            }
            if (sort == order::weight && a.size.weight != b.size.weight) {
                return a.size.weight > b.size.weight;
            }
            if (sort == order::volume && a.size.volume != b.size.volume) {
                return a.size.volume > b.size.volume;
            }
            return localized_compare(a.entry.cached_name, b.entry.cached_name);
        });
        for (int index = 0; index < static_cast<int>(rows.size()); ++index) {
            const auto& row = rows[index];
            int parent = -1;
            if (sort == order::category) {
                const auto& category = *row.entry.get_category_ptr();
                auto& sum = groups[category.id.str()];
                sum.weight += row.size.weight;
                sum.volume += row.size.volume;
                parent = tree.add_group(category.id.str(), category.name());
            }
            tree.add_entry(row.id, index, parent);
        }
        if (focus.empty() && !rows.empty()) { focus = rows.front().id; }
        refresh(focus);
    }

    auto search() -> void {
        string_input_popup popup;
        popup.title(_("Filter inventory")).identifier("inventory").max_length(256).text(filter);
        const auto query = popup.query_string();
        if (!popup.confirmed() || query == filter) { return; }
        if (filter.empty()) {
            before_search = search_origin{
                selected() ? safe_reference<item>(*selected()) : safe_reference<item>{},
                tree.focus_id(), offset};
        }
        filter = query;
        if (filter.empty()) {
            offset = before_search->offset;
            rebuild(before_search->focus,
                    before_search->target ? before_search->target.get() : nullptr);
            before_search.reset();
        } else {
            offset = 0;
            rebuild({});
        }
    }

    auto reveal_hotkey(item* target) -> void {
        if (target) {
            if (!filter.empty() && !std::ranges::any_of(rows, [&](const auto& row) {
                    return std::ranges::contains(row.entry.locations, target);
                })) {
                filter.clear();
                before_search.reset();
            }
            rebuild({}, target);
        }
    }

    auto choose_order() -> void {
        uilist menu;
        menu.text = _("Inventory order");
        for (int i = 0; i < static_cast<int>(orders.size()); ++i) {
            menu.addentry(i, true, 0, orders[i]);
        }
        menu.selected = static_cast<int>(sort);
        menu.query();
        if (menu.ret < 0) { return; }
        sort = static_cast<order>(menu.ret);
        rebuild(tree.focus_id(), selected());
    }

    auto hints(int width, bool all = false) -> std::vector<std::string> {
        std::vector<action_hint> keys;
        const auto* it = selected();
        if (it || all) {
            keys.push_back({"CONFIRM", to_translation("Actions")});
            keys.push_back({"EXAMINE", to_translation("Inspect")});
            keys.push_back(
                {"WIELD",
                 it && you.is_wielding(*it) ? to_translation("Unwield") : to_translation("Wield")});
            if (all || examine_item_menu::applicable(you, *it, "WEAR")) {
                keys.push_back({"WEAR", to_translation("Wear")});
            }
            if (all || examine_item_menu::applicable(you, *it, "RELOAD")) {
                keys.push_back({"RELOAD", to_translation("Reload")});
            }
            if (all || examine_item_menu::applicable(you, *it, "ACTIVATE")) {
                keys.push_back({"ACTIVATE", to_translation("Use")});
            }
            if (all || examine_item_menu::applicable(you, *it, "MEND")) {
                keys.push_back({"MEND", to_translation("Repair & Modify")});
            }
            keys.push_back({"DROP", to_translation("Drop")});
            keys.push_back({"TOGGLE_FAVORITE", to_translation("Favorite")});
            keys.push_back({"REASSIGN", to_translation("Assign")});
            keys.push_back({"TEXT_SCROLL_UP", to_translation("Info ↑")});
            keys.push_back({"TEXT_SCROLL_DOWN", to_translation("Info ↓")});
        } else if (tree.focused() && filter.empty()) {
            keys.push_back(
                {"CONFIRM",
                 tree.focused()->expanded ? to_translation("Collapse") : to_translation("Expand")});
        }
        if (can_unload) { keys.push_back({"unload_all", to_translation("Unload all")}); }
        keys.push_back({"INVENTORY_FILTER", to_translation("Filter")});
        keys.push_back({"SORT", to_translation("Sort")});
        keys.push_back({"LOOKUP_HOTKEY", to_translation("Find")});
        keys.push_back({"HELP_KEYBINDINGS", to_translation("Help")});
        if (width >= 90 || (!it && !all)) { keys.push_back({"QUIT", to_translation("Back")}); }
        return format_action_hints(context, keys, width);
    }

    auto resize(ui_adaptor& ui) -> void {
        resize_frame(
            ui, hints(menu_style::menu_text_width(std::min(TERMX, 2 * FULL_SCREEN_WIDTH)), true)
                    .size());
    }

    auto draw_rows(ui_adaptor& ui) -> void {
        const auto& pane = layout->panes[0];
        const auto& area = pane.content;
        const bool volume = area.width >= 55;
        const int name_width = area.width - (volume ? 16 : 8);
        const auto columns =
            [&](int y, const std::string& weight, const std::string& bulk, nc_color color) {
                trim_and_print(
                    frame, point(area.x + name_width, y), 8, color, string_format("%8s", weight));
                if (volume) {
                    trim_and_print(frame, point(area.x + name_width + 8, y), 8, color,
                                   string_format("%8s", bulk));
                }
            };
        const auto heading = menu_style::heading_color();
        menu_style::
            fill_row(frame, point(pane.interior.x, pane.heading.y), pane.interior.width, heading);
        trim_and_print(
            frame, point(area.x, pane.heading.y), name_width, heading,
            string_format(vgettext(" %d stack · %s ", " %d stacks · %s ", tree.count()),
                          tree.count(), orders[static_cast<int>(sort)]));
        columns(pane.heading.y, weight_units(), volume_units_abbr(), heading);
        tree.scroll_to_focus(offset, page);
        if (!tree.rows()) {
            trim_and_print(frame, menu_style::origin(area), area.width, c_light_gray,
                           filter.empty() ? _("No carried items.") : _("No matching items."));
        }
        for (int i = offset; i < std::min(offset + page, tree.rows()); ++i) {
            const auto& node = tree.at(i);
            const point pos(area.x, area.y + i - offset);
            const bool focused = i == tree.selected();
            if (focused) {
                ui.set_cursor(frame, pos);
                menu_style::draw_selection(frame, pos, area.width);
            } else if (node.group) {
                menu_style::fill_row(frame, pos, area.width, menu_style::section_color());
            }
            auto color = menu_style::section_color();
            std::string label;
            if (node.group) {
                label = node.prefix() + string_format("%s (%d)", node.label, node.count);
            } else {
                const auto& row = rows[node.entry];
                const auto* it = row.entry.any_item();
                color = default_preset.get_color(row.entry);
                const auto key = inventory_browser::shortcut(context, it->invlet);
                label = string_format("%2s %s", key, row.label);
                // The standard caption includes the favorite marker and charges at the end.
                // Keep those visible when the middle of a long name has to be elided.
                if (utf8_width(remove_color_tags(label)) > name_width) {
                    std::string suffix;
                    if (it->is_favorite) { suffix = _(" *"); }
                    if (it->count_by_charges()) {
                        suffix += string_format(" (%d)", it->charges);
                    } else if (it->ammo_capacity() > 0) {
                        suffix +=
                            string_format(" (%d/%d)", it->ammo_remaining(), it->ammo_capacity());
                    }
                    label = trim_by_length(label, std::max(1, name_width - utf8_width(suffix)))
                          + suffix;
                }
            }
            const auto& sum = node.group ? groups.at(node.id) : rows[node.entry].size;
            trim_and_print(frame, pos, name_width, focused ? menu_style::selected() : color,
                           focused ? remove_color_tags(label) : label);
            columns(
                pos.y, string_format("%.2f", convert_weight(sum.weight)), format_volume(sum.volume),
                focused ? menu_style::selected()
                : node.group
                    ? menu_style::section_color()
                    : c_light_gray);
        }
        if (tree.rows() > page) {
            scrollbar()
                .offset_x(pane.scrollbar.x)
                .offset_y(area.y)
                .content_size(tree.rows())
                .viewport_pos(offset)
                .viewport_size(page)
                .apply(frame);
        }
    }

    auto draw(ui_adaptor& ui) -> void {
        if (!layout) { return menu_style::draw_unavailable(frame); }
        frame.clear();
        draw_tabs(context);
        capacity(you, filter.empty() ? _("off") : filter);
        draw_rows(ui);
        menu_style::draw_heading(frame, layout->panes[1], _("Details"));
        draw_action_hints(frame, menu_style::origin(layout->footer), hints(layout->footer.width),
                          layout->footer.height);
        frame.present();
        auto* it = selected();
        if (!it) {
            inspected = nullptr;
            details.reset();
            scroll = 0;
            info.clear();
            if (tree.focused()) {
                trim_and_print(info, point(1, 0), info.width() - 2, c_white, tree.focused()->label);
            }
            info.present();
            return;
        }
        inspect(*it);
    }

    auto browse(ui_adaptor& ui) -> std::string {
        ui.on_screen_resize([&](ui_adaptor& adaptor) { resize(adaptor); });
        ui.on_redraw([&](ui_adaptor& adaptor) { draw(adaptor); });
        ui.mark_resize();
        while (true) {
            ui.invalidate_ui();
            ui_manager::redraw();
            const auto action = context.handle_input();
            if (action == "NEXT_TAB" || action == "PREV_TAB" || action == "QUIT"
                || action == "unload_all") {
                return action;
            }
            if (action == "HELP_KEYBINDINGS") {
                ui.mark_resize();
                continue;
            }
            if (!layout) { continue; }
            if (action == "ANY_INPUT" || action == "LOOKUP_HOTKEY") {
                reveal_hotkey(you.invlet_to_item(inventory_browser::lookup_key(context, action)));
                continue;
            }
            if (action == "INVENTORY_FILTER") {
                search();
                continue;
            }
            if (action == "SORT") {
                choose_order();
                continue;
            }
            if (scroll_details(action)) { continue; }
            const auto toggle = [&](const catalogue::tree::node& node) {
                if (!filter.empty()) { return; }
                if (!collapsed.erase(node.id)) { collapsed.insert(node.id); }
                refresh(node.id);
            };
            if (action == "LEFT" && selected() && sort == order::category && filter.empty()) {
                tree.navigate(action, page, toggle);
                toggle(*tree.focused());
                continue;
            }
            if (tree.navigate(action, page, toggle)) { continue; }
            if (selected() && examine_item_menu::applicable(you, *selected(), action)) {
                return action;
            }
        }
    }

public:
    browser(avatar& who, tab_navigation& navigation): tabbed_frame(navigation), you(who) {}
    auto run() -> bool {
        you.inv_restack();
        rebuild(tree.focus_id());
        while (true) {
            ui_adaptor ui;
            const auto action = browse(ui);
            if (action == "QUIT") { return false; }
            if (action == "NEXT_TAB" || action == "PREV_TAB") {
                tabs.cycle(action == "NEXT_TAB");
                return true;
            }
            // Remove callbacks before a handler can consume, merge or move a row.
            // The action picker resets the browser only once the player commits.
            if (action != "CONFIRM" && action != "REASSIGN" && action != "EXAMINE") { ui.reset(); }
            auto* it = selected();
            auto target = it ? safe_reference<item>(*it) : safe_reference<item>{};
            bool committed = true;
            const auto focus = tree.focus_id();
            const auto moves = you.moves;
            if (action == "unload_all") {
                avatar_action::unload_all(you);
            } else if (it && you.has_item(*it)) {
                if (action == "EXAMINE") {
                    examine(*it);
                    continue;
                }
                if (action == "CONFIRM") {
                    committed = examine_item_menu::choose_action(*it, ui);
                } else {
                    committed = examine_item_menu::dispatch(*it, action);
                }
            }
            if (you.activity || (committed && you.moves != moves)) { return false; }
            ui.reset();
            you.inv_restack();
            rebuild(focus, target ? target.get() : nullptr);
        }
    }
};
} // namespace

auto inventory_browser::open(avatar& you, view initial) -> void {
    tab_navigation tabs(
        {{inventory_tab, _("Inventory")},
         {equipment_tab, _("Equipment")},
         {protection_tab, _("Protection")}});
    tabs.select(initial);
    browser carried(you, tabs);
    equipment_position equipment;
    while (true) {
        const bool switched =
            tabs.active() == inventory_tab ? carried.run() : show_equipment(you, tabs, equipment);
        if (!switched) { return; }
    }
}

auto game_menus::inv::common(avatar& you) -> void {
    inventory_browser::open(you, inventory_browser::inventory_tab);
}
