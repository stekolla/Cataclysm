#include "ui/detail_list.h"

#include "catacharset.h"
#include "debug.h"
#include "input.h"
#include "output.h"
#include "point.h"
#include "ui/action_hints.h"
#include "ui/menu_style.h"
#include "ui/text_grid.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"

#include <algorithm>
#include <utility>

namespace {
constexpr auto text_up = "TEXT_SCROLL_UP";
constexpr auto text_down = "TEXT_SCROLL_DOWN";
} // namespace

detail_list::detail_list(
    std::string title, std::string context, std::vector<page> pages, layout preferences)
    : title_(std::move(title)),
      context_(std::move(context)),
      tabs_([&] {
          std::vector<tab_navigation::tab> tabs;
          for (const auto& page : pages) { tabs.push_back(page.tab); }
          return tabs;
      }()),
      pages_(std::move(pages)),
      selections_(pages_.size()),
      rows_(pages_.size()),
      filtered_(pages_.size()),
      layout_(preferences) {
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        rows_[i] = flatten(std::move(pages_[i].sections), pages_[i].entries);
        if (!pages_[i].entries.empty()) { selections_[i] = pages_[i].entries.front().id; }
    }
    refresh_details(true);
}

void detail_list::add_action(action command) { actions_.push_back(std::move(command)); }

void detail_list::set_summary(std::string summary) { summary_ = std::move(summary); }

auto detail_list::summary_lines(int width, int max_rows) const -> std::vector<std::string> {
    if (summary_.empty() || max_rows <= 0) { return {}; }
    auto lines = foldstring(summary_, std::max(1, width));
    if (static_cast<int>(lines.size()) > max_rows) { lines.resize(max_rows); }
    return lines;
}

auto detail_list::selected_index() const -> int {
    const auto id = selected_id();
    if (!id) { return -1; }
    const auto& entries = pages_[tabs_.index()].entries;
    const auto found = std::ranges::find(entries, *id, &entry::id);
    return found != entries.end() ? found - entries.begin() : -1;
}

auto detail_list::selected_entry() const -> const entry* {
    const int index = selected_index();
    return index < 0 ? nullptr : &pages_[tabs_.index()].entries[index];
}

auto detail_list::has_entries() const -> bool {
    return !pages_.empty() && !pages_[tabs_.index()].entries.empty();
}

auto detail_list::selected_id() const -> std::optional<int> {
    return pages_.empty() ? std::nullopt : selections_[tabs_.index()];
}

auto detail_list::select_entry(int id, std::optional<int> tab) -> bool {
    if (pages_.empty()) { return false; }
    const auto previous = tabs_.index();
    auto index = previous;
    if (tab) {
        const auto target = std::ranges::find(tabs_.tabs(), *tab, &tab_navigation::tab::id);
        if (target == tabs_.tabs().end()) { return false; }
        index = target - tabs_.tabs().begin();
    }
    if (std::ranges::find(pages_[index].entries, id, &entry::id) == pages_[index].entries.end()) {
        return false;
    }
    if (index != previous) {
        tabs_.select(*tab);
        list_offset_ = 0;
    }
    if (index != previous || selected_id() != id) {
        selections_[index] = id;
        show_selection();
        refresh_details(true);
    }
    return true;
}

auto detail_list::set_entries(int tab, std::vector<entry> entries) -> bool {
    auto rows = flatten({}, entries);
    return replace_entries(tab, std::move(entries), std::move(rows), false);
}

auto detail_list::set_sections(int tab, std::vector<section> sections, bool filtered) -> bool {
    std::vector<entry> entries;
    auto rows = flatten(std::move(sections), entries);
    return replace_entries(tab, std::move(entries), std::move(rows), filtered);
}

auto detail_list::flatten(std::vector<section> sections, std::vector<entry>& entries)
    -> std::vector<list_row> {
    std::vector<list_row> rows;
    for (int i = 0; i < static_cast<int>(entries.size()); ++i) { rows.push_back({i, {}}); }
    for (auto& section : sections) {
        if (section.entries.empty()) { continue; }
        if (!section.label.empty()) {
            if (!rows.empty()) { rows.push_back({-1, {}}); }
            rows.push_back({-1, std::move(section.label)});
        }
        for (auto& entry : section.entries) {
            rows.push_back({static_cast<int>(entries.size()), {}});
            entries.push_back(std::move(entry));
        }
    }
    return rows;
}

auto detail_list::replace_entries(
    int tab, std::vector<entry> entries, std::vector<list_row> rows, bool filtered) -> bool {
    const auto found = std::ranges::find_if(pages_, [&](const page& p) { return p.tab.id == tab; });
    if (found == pages_.end()) {
        debugmsg("Unknown detail list tab ID: %d", tab);
        return false;
    }
    const auto index = found - pages_.begin();
    auto& selected = selections_[index];
    auto& previous = found->entries;
    const auto match = selected ? std::ranges::find(entries, *selected, &entry::id) : entries.end();
    const bool retained = match != entries.end();
    if (!retained) {
        if (entries.empty()) {
            selected.reset();
        } else {
            const auto old =
                selected ? std::ranges::find(previous, *selected, &entry::id) : previous.begin();
            const auto replacement =
                std::min<std::size_t>(old - previous.begin(), entries.size() - 1);
            selected = entries[replacement].id;
        }
    }
    previous = std::move(entries);
    rows_[index] = std::move(rows);
    filtered_[index] = filtered;
    if (tabs_.active() == tab) {
        show_selection();
        refresh_details(!retained);
    }
    return true;
}

void detail_list::show_selection() {
    if (pages_.empty()) { return; }
    const auto& rows = rows_[tabs_.index()];
    const int count = rows.size();
    const int index = selected_index();
    const int selected =
        index < 0 ? -1 : std::ranges::find(rows, index, &list_row::entry_index) - rows.begin();
    list_offset_ = std::clamp(list_offset_, 0, text_viewport::max_offset(count, list_rows_));
    if (selected < 0) { return; }
    if (selected < list_offset_) { list_offset_ = selected; }
    while (list_offset_ > 0 && selected - list_offset_ + 1 < list_rows_
           && rows[list_offset_ - 1].entry_index < 0) {
        --list_offset_;
    }
    if (selected >= list_offset_ + list_rows_) { list_offset_ = selected - list_rows_ + 1; }
}

void detail_list::refresh_details(bool reset_scroll) {
    const auto* entry = selected_entry();
    if (pages_.empty()) {
        detail_text_.clear();
    } else {
        const auto& page = pages_[tabs_.index()];
        if (!entry) {
            detail_text_ = filtered_[tabs_.index()] ? _("No entries match.") : page.empty_text;
        } else {
            detail_text_ = page.describe ? page.describe(entry->id) : entry->details;
        }
    }
    reflow_details(reset_scroll);
}

void detail_list::reflow_details(bool reset_scroll) {
    detail_lines_ =
        detail_text_.empty() ? std::vector<std::string>{} : foldstring(detail_text_, detail_width_);
    if (reset_scroll) { detail_offset_ = 0; }
    text_viewport::scroll(detail_offset_, 0, detail_lines_.size(), detail_rows_);
}

void detail_list::set_viewport(int list_rows, int detail_rows, int detail_width) {
    if (list_rows_ == 1 && list_rows > 1) { list_offset_ = 0; }
    list_rows_ = std::max(1, list_rows);
    detail_rows_ = std::max(1, detail_rows);
    detail_width_ = std::max(1, detail_width);
    show_selection();
    reflow_details(false);
}

auto detail_list::shortcut_entry(int key) const -> const entry* {
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        if (layout_.local_shortcuts && i != tabs_.index()) { continue; }
        const auto& entries = pages_[i].entries;
        const auto found = std::ranges::find(entries, key, &entry::shortcut);
        if (found != entries.end()) { return &*found; }
    }
    return nullptr;
}

auto detail_list::has_action(const std::string& id) const -> bool {
    return std::ranges::any_of(actions_, [&](const action& command) { return command.id == id; });
}

auto detail_list::invoke_action(const std::string& input, std::optional<int> id)
    -> std::optional<result> {
    const auto command = std::ranges::find(actions_, input, &action::id);
    if (command != actions_.end() && (!command->available || command->available(id))
        && command->invoke(id)) {
        return result{input, id};
    }
    return std::nullopt;
}

auto detail_list::dispatch(const std::string& input, std::optional<int> key)
    -> std::optional<result> {
    if (key && input != "HELP_KEYBINDINGS") {
        if (const auto* entry = shortcut_entry(*key)) {
            const int id = entry->id;
            if (layout_.local_shortcuts) { select_entry(id); }
            return invoke_action("CONFIRM", id);
        }
    }
    if (input == "QUIT") { return result{input, std::nullopt}; }
    if (pages_.size() > 1
        && (((input == "NEXT_TAB" || input == "PREV_TAB") && !has_action(input))
            || (layout_.directional_tabs && (input == "LEFT" || input == "RIGHT")))) {
        const auto before = tabs_.index();
        tabs_.cycle(input == "NEXT_TAB" || input == "RIGHT");
        if (before != tabs_.index()) {
            list_offset_ = 0;
            show_selection();
            refresh_details(true);
        }
    } else if (input == text_up || input == text_down) {
        text_viewport::
            scroll(detail_offset_, input == text_up ? -1 : 1, detail_lines_.size(), detail_rows_);
    } else if (input == "UP" || input == "DOWN" || input == "PAGE_UP" || input == "PAGE_DOWN"
               || input == "HOME" || input == "END") {
        if (pages_.empty()) { return std::nullopt; }
        const auto& entries = pages_[tabs_.index()].entries;
        const int count = entries.size();
        if (count == 0) { return std::nullopt; }
        const int before = selected_index();
        int selected = before;
        if (input == "HOME") {
            selected = 0;
        } else if (input == "END") {
            selected = count - 1;
        } else if (input == "UP" || input == "DOWN") {
            selected = (selected + count + (input == "UP" ? -1 : 1)) % count;
        } else {
            const int step = std::max(1, list_rows_ - 1);
            const auto& rows = rows_[tabs_.index()];
            const int current =
                std::ranges::find(rows, before, &list_row::entry_index) - rows.begin();
            const int direction = input == "PAGE_UP" ? -1 : 1;
            int target =
                std::clamp(current + direction * step, 0, static_cast<int>(rows.size()) - 1);
            while (target >= 0 && target < static_cast<int>(rows.size())
                   && rows[target].entry_index < 0) {
                target += direction;
            }
            selected =
                target < 0 ? 0
                : target == static_cast<int>(rows.size())
                    ? count - 1
                    : rows[target].entry_index;
        }
        if (before != selected) {
            selections_[tabs_.index()] = entries[selected].id;
            show_selection();
            refresh_details(true);
        }
    } else {
        return invoke_action(input, selected_id());
    }
    return std::nullopt;
}

auto detail_list::run() -> result { return run_menu(nullptr); }

auto detail_list::run_in_page(const page_host& host) -> result { return run_menu(&host); }

auto detail_list::run_menu(const page_host* host) -> result {
    if (test_mode) {
        debugmsg("Tried to open detail list in test mode");
        return {"ERROR", std::nullopt};
    }
    const bool tabbed = pages_.size() > 1;
    const int tab_rows = tabbed ? menu_style::primary_tab_rows : 0;
    input_context context(context_);
    context.register_updown();
    for (const auto* id :
         {"PAGE_UP", "PAGE_DOWN", "HOME", "END", text_up, text_down, "QUIT", "HELP_KEYBINDINGS"}) {
        context.register_action(id);
    }
    if (tabbed) {
        if (!has_action("PREV_TAB")) { context.register_action("PREV_TAB"); }
        if (!has_action("NEXT_TAB")) { context.register_action("NEXT_TAB"); }
        if (layout_.directional_tabs) { context.register_leftright(); }
    }
    for (const auto& command : actions_) { context.register_action(command.id, command.label); }
    context.register_action("ANY_INPUT");
#if defined(__ANDROID__)
    const auto update_manual_keys = [&] {
        context.get_registered_manual_keys().clear();
        for (std::size_t i = 0; i < pages_.size(); ++i) {
            if (layout_.local_shortcuts && i != tabs_.index()) { continue; }
            for (const auto& entry : pages_[i].entries) {
                if (entry.shortcut) {
                    context.register_manual_key(*entry.shortcut, entry.detail_title);
                }
            }
        }
    };
#endif
    const auto usable_binding = [&](const input_event& event) {
        return event.sequence.size() != 1 || !event.modifiers.empty()
            || !shortcut_entry(event.get_first_input());
    };

    const auto hints = [&](bool reserve) {
        std::vector<action_hint> hints = {
            {"QUIT", host ? to_translation("Leave") : to_translation("Back")}};
        for (const auto& command : actions_) {
            if (reserve || !command.available || command.available(selected_id())) {
                hints.push_back({command.id, command.label});
            }
        }
        if (tabbed) {
            if (!has_action("PREV_TAB")) {
                hints.push_back({"PREV_TAB", to_translation("Previous tab")});
            }
            if (!has_action("NEXT_TAB")) {
                hints.push_back({"NEXT_TAB", to_translation("Next tab")});
            }
            if (host && layout_.directional_tabs) {
                hints.push_back({"LEFT", to_translation("Previous screen")});
                hints.push_back({"RIGHT", to_translation("Next screen")});
            }
        }
        if (reserve || static_cast<int>(detail_lines_.size()) > detail_rows_) {
            hints.push_back({text_up, to_translation("Details up")});
            hints.push_back({text_down, to_translation("Details down")});
        }
        if (reserve
            || (!pages_.empty() && static_cast<int>(rows_[tabs_.index()].size()) > list_rows_)) {
            hints.push_back({"PAGE_UP", to_translation("List page up")});
            hints.push_back({"PAGE_DOWN", to_translation("List page down")});
        }
        if (host) { hints.push_back({"HELP_KEYBINDINGS", to_translation("Help")}); }
        return hints;
    };
    text_grid window;
    ui_adaptor ui;
    std::optional<menu_style::menu_layout> presentation;
    std::vector<std::string> header;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        const int width = host ? TERMX : std::min(TERMX, std::max(40, layout_.max_width));
        const int height = host ? TERMY : std::min(TERMY, std::max(12, layout_.max_height));
        const int top = host ? host->header_rows : 1;
        const int text_width = menu_style::menu_text_width(width);
        header = summary_lines(text_width, std::max(0, height - top - tab_rows - 6));
        const bool grouped = std::ranges::any_of(rows_, [](const auto& rows) {
            return std::ranges::any_of(rows, [](const list_row& row) {
                return row.entry_index < 0;
            });
        });
        const int percent = std::clamp(
            layout_.list_percent ? layout_.list_percent
            : grouped            ? 40
                                 : 34,
            25, 60);
        const int hint_rows = std::min<int>(
            format_action_hints(
                context, hints(true), text_width,
                layout_.local_shortcuts ? std::function<bool(const input_event&)>{} : usable_binding)
                .size(),
            std::max(0, (height - top - tab_rows - static_cast<int>(header.size())) / 3));
        window = text_grid(point((TERMX - width) / 2, (TERMY - height) / 2), point(width, height));
        menu_style::menu_layout_spec spec{
            .width = width,
            .height = height,
            .top = top,
            .primary_tabs = tabbed,
            .summary_rows = static_cast<int>(header.size()),
            .footer_rows = hint_rows,
            .min_content_rows = 2,
            .pane_width = width - (host ? host->right_panel_width : 0),
        };
        const bool populated = has_entries();
        if (populated) {
            spec.panes = {{percent, host && width >= 64 ? 27 : 8}, {100 - percent, 17}};
        }
        presentation = menu_style::calculate_menu_layout(spec);
        if (!presentation && populated) {
            spec.panes[0].min_width = 8;
            presentation = menu_style::calculate_menu_layout(spec);
        }
        if (presentation) {
            const auto& details = presentation->panes.back().content;
            set_viewport(details.height, details.height - populated, details.width);
        }
        if (host && host->on_resize) { host->on_resize(); }
        adaptor.position_from_window(window);
    });
    ui.mark_resize();
    ui.on_redraw([&](const ui_adaptor&) {
        if (!presentation) { return menu_style::draw_unavailable(window); }
        window.clear();
        if (host) {
            host->draw_frame(window);
            menu_style::draw_structure(window, *presentation);
        } else {
            menu_style::draw_menu(window, *presentation, title_);
        }
        if (tabbed) { menu_style::draw_menu_tabs(window, *presentation, tabs_); }
        const auto& list_pane = presentation->panes[0];
        const auto& list = list_pane.content;
        const auto& details = presentation->panes.back();
        const auto& summary = presentation->summary;
        int header_y = summary.y;
        for (const auto& line : header) {
            trim_and_print(
                window, point(summary.x, header_y++), summary.width, menu_style::text(), line);
        }
        const bool populated = presentation->panes.size() > 1;
        if (populated) {
            const auto& entries = pages_[tabs_.index()].entries;
            const auto& rows = rows_[tabs_.index()];
            const int count = rows.size();
            const bool grouped = std::ranges::any_of(rows, [](const list_row& row) {
                return row.entry_index < 0;
            });
            for (int row = 0; row < list_rows_ && row + list_offset_ < count; ++row) {
                const auto& rendered = rows[row + list_offset_];
                if (rendered.entry_index < 0) {
                    menu_style::draw_section(
                        window, point(list.x, list.y + row), list.width, rendered.heading);
                    continue;
                }
                const auto& entry = entries[rendered.entry_index];
                const bool selected = entry.id == selected_id();
                nc_color color = entry.muted ? menu_style::disabled() : entry.color;
                if (selected) {
                    menu_style::draw_selection(window, point(list.x, list.y + row), list.width);
                    color = entry.muted ? h_light_gray : menu_style::selected();
                }
                std::string prefix = selected ? "> " : "  ";
                if (grouped) { prefix += " "; }
                if (layout_.indicators == selection_mode::single) {
                    prefix += entry.committed ? "(*) " : "( ) ";
                } else if (layout_.indicators == selection_mode::multiple) {
                    prefix += entry.committed ? "[x] " : "[ ] ";
                }
                trim_and_print(window, point(list.x, list.y + row), list.width, color,
                               prefix + (entry.muted ? "- " : "") + entry.label);
            }
            text_viewport::draw_overflow(window, list_pane.scrollbar, count, list_offset_);
        }
        if (const auto* entry = selected_entry()) {
            trim_and_print(window, menu_style::origin(details.content), detail_width_, entry->color,
                           entry->detail_title);
        }
        text_viewport::
            draw(window, details, detail_lines_, detail_offset_, menu_style::description(),
                 populated ? 1 : 0);
        const auto& footer = presentation->footer;
        draw_action_hints(
            window, menu_style::origin(footer),
            format_action_hints(context, hints(false), footer.width, usable_binding),
            footer.height);
        window.present();
        if (host && host->draw_overlay) { host->draw_overlay(); }
    });
    while (true) {
#if defined(__ANDROID__)
        update_manual_keys();
#endif
        ui_manager::redraw();
        const auto input = context.handle_input();
        if (input == "QUIT" && host && !host->confirm_exit()) {
            ui.invalidate_ui();
            continue;
        }
        if (input == "HELP_KEYBINDINGS") { ui.mark_resize(); }
        if (!presentation && input != "QUIT") { continue; }
        const auto event = context.get_raw_input();
        const auto key =
            event.type == input_event_t::keyboard && event.sequence.size() == 1
                    && event.modifiers.empty()
                ? std::optional{event.get_first_input()}
                : std::nullopt;
        const auto previous_summary = summary_;
        const bool was_populated = has_entries();
        if (auto result = dispatch(input, key)) { return *result; }
        if (summary_ != previous_summary || was_populated != has_entries()) { ui.mark_resize(); }
        ui.invalidate_ui();
    }
}
