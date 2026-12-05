#include "ui/settings_list.h"

#include "cached_options.h"
#include "catacharset.h"
#include "cursesdef.h"
#include "debug.h"
#include "input.h"
#include "output.h"
#include "point.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "ui/menu_style.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <iterator>
#include <system_error>
#include <utility>

namespace {

auto is_static(const settings_list::control& value) -> bool {
    return std::holds_alternative<settings_list::read_only>(value)
        || std::holds_alternative<settings_list::heading>(value)
        || std::holds_alternative<settings_list::separator>(value);
}

auto is_adjustable(const settings_list::control& value) -> bool {
    return std::holds_alternative<settings_list::boolean>(value)
        || std::holds_alternative<settings_list::enumeration>(value)
        || std::holds_alternative<settings_list::stepper>(value)
        || std::holds_alternative<settings_list::numeric>(value)
        || std::holds_alternative<settings_list::numeric_editor>(value);
}

auto is_enabled(const settings_list::row& entry) -> bool {
    return !entry.enabled || entry.enabled();
}

auto display_value(const settings_list::control& value) -> std::string {
    if (const auto* setting = std::get_if<settings_list::boolean>(&value)) {
        return setting->display ? setting->display() : setting->get() ? _("On") : _("Off");
    }
    if (const auto* setting = std::get_if<settings_list::enumeration>(&value)) {
        return setting->get();
    }
    if (const auto* setting = std::get_if<settings_list::stepper>(&value)) {
        return setting->get();
    }
    if (const auto* setting = std::get_if<settings_list::numeric>(&value)) {
        return std::to_string(setting->get());
    }
    if (const auto* setting = std::get_if<settings_list::numeric_editor>(&value)) {
        return setting->display();
    }
    if (const auto* setting = std::get_if<settings_list::text>(&value)) { return setting->get(); }
    if (const auto* setting = std::get_if<settings_list::read_only>(&value)) {
        return setting->get();
    }
    return {};
}

auto bounded_text(const std::string& value, int width) -> std::string {
    if (width <= 0) { return {}; }
    if (utf8_width(value) <= width) { return value; }
    return width > 3 ? utf8_truncate(value, width - 3) + "..." : utf8_truncate(value, width);
}

} // namespace

settings_list::settings_list(std::string title, std::string category)
    : settings_list(std::move(title), std::move(category), layout{}) {}

settings_list::settings_list(std::string title, std::string category, layout preferences)
    : title_(std::move(title)),
      category_(std::move(category)),
      layout_(preferences) {}

auto settings_list::add_row(row entry) -> int { return add_row(0, std::move(entry)); }

auto settings_list::add_page(std::string label) -> int {
    const auto id = static_cast<int>(tabs_.tabs().size());
    if (id > 0) { pages_.emplace_back(); }
    tabs_.add({id, std::move(label)});
    return id;
}

auto settings_list::add_row(int page_id, row entry) -> int {
    if (page_id < 0 || page_id >= static_cast<int>(pages_.size())) {
        debugmsg("Invalid settings list page for %s", entry.label);
        return -1;
    }
    auto& page_rows = pages_[page_id].rows;
    const auto id = static_cast<int>(rows_.size());
    if (entry.parent
        && (!std::ranges::binary_search(page_rows, *entry.parent)
            || std::holds_alternative<category>(entry.value)
            || !std::holds_alternative<category>(rows_[*entry.parent].value))) {
        debugmsg("Invalid settings list category for %s", entry.label);
        return -1;
    }
    rows_.push_back(std::move(entry));
    page_rows.push_back(id);
    return id;
}

void settings_list::add_shortcut(action_hint hint, command invoke) {
    shortcuts_.push_back({std::move(hint), std::move(invoke)});
}

void settings_list::bind_row(action_hint hint, int row_id) {
    shortcuts_.push_back({std::move(hint), row_id});
}

void settings_list::select(int row_id) {
    active_page().selected = row_id;
    refresh();
}

void settings_list::accept() { outcome_ = outcome::accepted; }

void settings_list::set_page_size(int size) {
    page_size_ = std::max(1, size);
    refresh();
}

auto settings_list::active_page() const -> const page_state& { return pages_[tabs_.index()]; }

auto settings_list::active_page() -> page_state& { return pages_[tabs_.index()]; }

auto settings_list::selection() const -> int { return active_page().selected; }

auto settings_list::focused_description() const -> std::string {
    const int focused = selection();
    return focused >= 0 && rows_[focused].description ? rows_[focused].description() : std::string{};
}

auto settings_list::scroll_offset() const -> int { return active_page().offset; }

auto settings_list::selectable(int row_id) const -> bool {
    const auto& entry = rows_[row_id];
    return !is_static(entry.value) && (entry.inspect_when_disabled || is_enabled(entry));
}

auto settings_list::shortcut_available(const shortcut& binding) const -> bool {
    const auto* row_id = std::get_if<int>(&binding.target);
    return !row_id
        || (std::ranges::binary_search(visible_, *row_id) && selectable(*row_id)
            && is_enabled(rows_[*row_id]));
}

void settings_list::refresh() {
    auto& [page_rows, selected, offset] = active_page();
    visible_.clear();
    for (const auto id : page_rows) {
        const auto& entry = rows_[id];
        if (entry.parent
            && (!std::ranges::binary_search(visible_, *entry.parent)
                || !std::get<category>(rows_[*entry.parent].value).expanded)) {
            continue;
        }
        if (!entry.visible || entry.visible()) { visible_.push_back(id); }
    }

    const auto start = std::ranges::lower_bound(visible_, selected);
    const auto eligible = [this](int row_id) { return selectable(row_id); };
    auto next = std::find_if(start, visible_.end(), eligible);
    if (next == visible_.end()) {
        const auto previous =
            std::find_if(std::make_reverse_iterator(start), visible_.rend(), eligible);
        if (previous != visible_.rend()) { next = std::prev(previous.base()); }
    }
    selected = next == visible_.end() ? -1 : *next;

    offset = std::clamp(offset, 0, std::max(0, static_cast<int>(visible_.size()) - page_size_));
    if (selected >= 0) {
        const auto position = static_cast<int>(next - visible_.begin());
        offset = std::clamp(offset, position - page_size_ + 1, position);
    }
}

void settings_list::navigate(const std::string& id) {
    auto& selected = active_page().selected;
    if (selected < 0) { return; }
    const auto count = static_cast<int>(visible_.size());
    const auto current = static_cast<int>(
        std::ranges::lower_bound(visible_, selected) - visible_.begin());
    const auto direction = id == "UP" || id == "PAGE_UP" || id == "END" ? -1 : 1;
    const auto single = id == "UP" || id == "DOWN";
    const auto target =
        id == "HOME" ? 0
        : id == "END"
            ? count - 1
            : current + direction * (single ? 1 : std::max(1, page_size_ - 1));
    if (single) {
        for (auto i = 0; i < count; ++i) {
            const auto position = (target + i * direction + count) % count;
            if (selectable(visible_[position])) {
                selected = visible_[position];
                return;
            }
        }
    } else {
        const auto position = std::clamp(target, 0, count - 1);
        for (auto i = position; i >= 0 && i < count; i += direction) {
            if (selectable(visible_[i])) {
                selected = visible_[i];
                return;
            }
        }
        for (auto i = position - direction; (i - current) * direction > 0; i -= direction) {
            if (selectable(visible_[i])) {
                selected = visible_[i];
                return;
            }
        }
    }
}

auto settings_list::activate(row& entry, int direction, const editor& edit)
    -> std::optional<std::string> {
    if (!is_enabled(entry)) { return std::nullopt; }
    const auto confirm = direction == 0;
    if (auto* group = std::get_if<category>(&entry.value)) {
        group->expanded = confirm ? !group->expanded : direction > 0;
    } else if (const auto* setting = std::get_if<boolean>(&entry.value)) {
        setting->set(!setting->get());
    } else if (const auto* setting = std::get_if<enumeration>(&entry.value)) {
        if (confirm && setting->pick) {
            setting->pick();
        } else {
            setting->adjust(confirm ? 1 : direction);
        }
    } else if (const auto* setting = std::get_if<stepper>(&entry.value)) {
        if (!confirm) { setting->adjust(direction); }
    } else if (const auto* setting = std::get_if<numeric>(&entry.value)) {
        auto value = static_cast<std::int64_t>(setting->get());
        if (confirm) {
            const auto input = edit({entry.label, std::to_string(value), 11, true});
            if (!input) { return std::nullopt; }
            const auto end = input->data() + input->size();
            const auto parsed = std::from_chars(input->data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end) {
                return _("Enter a valid whole number.");
            }
        } else {
            value += static_cast<std::int64_t>(direction) * setting->step;
        }
        const auto bounded = static_cast<int>(
            std::clamp<std::int64_t>(value, setting->minimum, setting->maximum));
        if (bounded != setting->get()) { setting->set(bounded); }
    } else if (const auto* setting = std::get_if<numeric_editor>(&entry.value)) {
        if (!confirm) {
            setting->adjust(direction);
        } else if (const auto input = edit({entry.label, setting->edit_value(), 32, false})) {
            return setting->submit(*input);
        }
    } else if (confirm) {
        if (const auto* setting = std::get_if<text>(&entry.value)) {
            if (const auto input = edit(
                    {entry.label, setting->get(), setting->max_length, false})) {
                setting->set(*input);
            }
        } else if (const auto* entry_action = std::get_if<action>(&entry.value)) {
            entry_action->invoke();
        }
    }
    return std::nullopt;
}

auto settings_list::handle_action(const std::string& id, const editor& edit)
    -> std::optional<std::string> {
    refresh();
    auto error = std::optional<std::string>{};
    if (id == "QUIT") {
        outcome_ = outcome::canceled;
    } else if (tabs_.tabs().size() > 1 && (id == "NEXT_TAB" || id == "PREV_TAB")) {
        tabs_.cycle(id == "NEXT_TAB");
    } else if (id == "UP" || id == "DOWN" || id == "PAGE_UP" || id == "PAGE_DOWN" || id == "HOME"
               || id == "END") {
        navigate(id);
    } else if (id == "LEFT" || id == "RIGHT" || id == "CONFIRM") {
        if (selection() >= 0) {
            error = activate(rows_[selection()], id == "LEFT" ? -1 : id == "RIGHT" ? 1 : 0, edit);
        }
    } else {
        const auto binding = std::ranges::find_if(shortcuts_, [&](const shortcut& entry) {
            return entry.hint.action == id && shortcut_available(entry);
        });
        if (binding != shortcuts_.end()) {
            if (const auto* row_id = std::get_if<int>(&binding->target)) {
                active_page().selected = *row_id;
                error = activate(rows_[*row_id], 0, edit);
            } else {
                std::get<command>(binding->target)();
            }
        }
    }
    refresh();
    return error;
}

auto settings_list::run(const command& on_page_change) -> bool {
    return run_menu(on_page_change, nullptr);
}

auto settings_list::run_in_page(const page_host& host) -> bool { return run_menu({}, &host); }

auto settings_list::run_menu(const command& on_page_change, const page_host* host) -> bool {
    if (test_mode) {
        debugmsg("Tried to open the settings list in test mode");
        return false;
    }

    auto context = input_context(category_);
    context.register_cardinal();
    for (const auto* id :
         {"HOME", "END", "PAGE_UP", "PAGE_DOWN", "CONFIRM", "QUIT", "HELP_KEYBINDINGS"}) {
        context.register_action(id);
    }
    const auto tabbed = tabs_.tabs().size() > 1;
    if (tabbed) {
        context.register_action("NEXT_TAB");
        context.register_action("PREV_TAB");
    }
    for (const auto& binding : shortcuts_) {
        context.register_action(binding.hint.action, binding.hint.label);
    }

    const auto has_descriptions = std::ranges::any_of(rows_, [](const row& entry) {
        return static_cast<bool>(entry.description);
    });
    const auto description_action = [&](const char* legacy, const char* standard) {
        bool local = false;
        inp_mngr.get_input_for_action(legacy, category_, &local);
        return local ? legacy : standard;
    };
    const auto* description_up = description_action("SCROLL_UP", "SETTINGS_DESCRIPTION_UP");
    const auto* description_down = description_action("SCROLL_DOWN", "SETTINGS_DESCRIPTION_DOWN");
    if (has_descriptions) {
        context.register_action(description_up, to_translation("Scroll description up"));
        context.register_action(description_down, to_translation("Scroll description down"));
    }
    const auto max_page_rows =
        std::ranges::max_element(pages_, {}, [](const page_state& page) {
            return page.rows.size();
        })->rows.size();
    const auto hints =
        [&](const row* entry, bool overflow, bool measure, bool expanded, bool list_overflow) {
            auto result = std::vector<action_hint>{
                {"QUIT", host ? to_translation("Leave") : to_translation("Back")}};
            if (tabbed) {
                result.push_back({"NEXT_TAB", to_translation("Next tab")});
                result.push_back({"PREV_TAB", to_translation("Previous tab")});
            }
            if (entry && (measure || is_enabled(*entry))) {
                const auto group = std::holds_alternative<category>(entry->value);
                const auto steps = std::holds_alternative<stepper>(entry->value);
                const auto* options = std::get_if<enumeration>(&entry->value);
                const auto edits =
                    (options && options->pick) || std::holds_alternative<numeric>(entry->value)
                    || std::holds_alternative<numeric_editor>(entry->value)
                    || std::holds_alternative<text>(entry->value);
                if (!steps) {
                    result.push_back(
                        {"CONFIRM",
                         group ? (expanded ? to_translation("Collapse") : to_translation("Expand"))
                         : edits ? to_translation("Edit")
                                 : to_translation("Select")});
                }
                if (is_adjustable(entry->value)) {
                    result.push_back(
                        {"LEFT", steps ? to_translation("Decrease") : to_translation("Previous")});
                    result.push_back(
                        {"RIGHT", steps ? to_translation("Increase") : to_translation("Next")});
                }
            }
            if (overflow) {
                result.push_back({description_up, to_translation("Description up")});
                result.push_back({description_down, to_translation("Description down")});
            }
            if ((tabbed || host || layout_.detail_pane) && list_overflow) {
                result.push_back({"PAGE_UP", to_translation("List page up")});
                result.push_back({"PAGE_DOWN", to_translation("List page down")});
            }
            for (const auto& binding : shortcuts_) {
                if (measure || shortcut_available(binding)) { result.push_back(binding.hint); }
            }
            if (host) { result.push_back({"HELP_KEYBINDINGS", to_translation("Help")}); }
            return result;
        };

    auto window = catacurses::window{};
    auto tab_window = catacurses::window{};
    const auto list_top = host ? host->header_rows : tabbed ? 4 : 1;
    auto width = 0;
    auto content_width = 0;
    auto label_width = 0;
    menu_style::pane_layout details_pane;
    auto desc_height = 0;
    auto desc_offset = 0;
    auto desc_max_offset = 0;
    auto hint_height = 0;
    auto ui = ui_adaptor{};
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        width = host ? TERMX : std::min(std::max(40, layout_.max_width), TERMX - 2);
        const auto inner_width = width - 4;
        content_width = width - (host ? host->right_panel_width : 0);
        if (host && host->max_controls_width > 0) {
            content_width = std::min(content_width, host->max_controls_width);
        }
        if (layout_.detail_pane) {
            const int controls = std::
                max(content_width * std::clamp(layout_.controls_percent, 35, 65) / 100,
                    std::min(layout_.min_controls_width, content_width - 26));
            details_pane = {controls, content_width - 1};
            content_width = controls;
        }
        const auto label_limit =
            (content_width - 4) * std::clamp(layout_.label_percent, 25, 75) / 100;
        label_width = std::min(16, label_limit);
        auto hint_count = static_cast<int>(
            format_action_hints(
                context, hints(nullptr, has_descriptions, true, false, true), inner_width)
                .size());
        for (const auto& entry : rows_) {
            const auto group = std::holds_alternative<category>(entry.value);
            if (!group && !std::holds_alternative<action>(entry.value)
                && !std::holds_alternative<heading>(entry.value)) {
                const auto indent = entry.parent || layout_.detail_pane ? 2 : 0;
                label_width =
                    std::max(label_width, std::min(utf8_width(entry.label) + indent, label_limit));
            }
            if (!is_static(entry.value)) {
                for (auto expanded : {false, true}) {
                    if (expanded && !group) { continue; }
                    hint_count = std::max(
                        hint_count,
                        static_cast<int>(
                            format_action_hints(
                                context, hints(&entry, has_descriptions, true, expanded, true),
                                inner_width)
                                .size()));
                }
            }
        }
        hint_height = std::min({hint_count, 4, std::max(0, TERMY - list_top - 3)});
        const auto hint_region = hint_height > 0 ? hint_height + 1 : 0;
        desc_height =
            has_descriptions && !layout_.detail_pane
                ? std::min(std::clamp(layout_.description_rows, 1, 8),
                           std::max(0, (TERMY - hint_region - list_top - 2) / 2))
                : 0;
        const auto desc_region = desc_height > 0 ? desc_height + 1 : 0;
        const int available_rows = TERMY - hint_region - desc_region - list_top - 1;
        const int default_rows =
            host ? available_rows
            : layout_.detail_pane
                ? 20
                : static_cast<int>(max_page_rows);
        const int row_limit = layout_.max_rows > 0 ? layout_.max_rows : default_rows;
        set_page_size(std::min(row_limit, available_rows));
        const auto height = host ? TERMY : page_size_ + hint_region + desc_region + list_top + 1;
        const auto origin = point((TERMX - width) / 2, (TERMY - height) / 2);
        window = catacurses::newwin(height, width, origin);
        if (tabbed) { tab_window = catacurses::newwin(list_top - 1, width, origin + point(0, 1)); }
        if (host && host->on_resize) { host->on_resize(); }
        adaptor.position_from_window(window);
    });
    ui.on_redraw([&](const ui_adaptor&) {
        const auto inner_width = content_width - 4;
        const auto value_x = label_width + 4;
        const menu_style::pane_layout controls_pane{0, content_width};
        const auto value_width =
            layout_.detail_pane
                ? controls_pane.content_x() + controls_pane.content_width() - value_x
                : content_width - value_x - 2;
        werase(window);
        if (host) {
            host->draw_frame(window);
        } else {
            menu_style::draw_frame(window, title_, BORDER_COLOR, menu_style::text());
        }

        const auto offset = scroll_offset();
        const auto list_overflow = page_size_ < static_cast<int>(visible_.size());
        if (tabbed && visible_.empty()) {
            const auto start = layout_.detail_pane ? controls_pane.content_x() : 3;
            const auto available =
                layout_.detail_pane ? controls_pane.content_width() : inner_width - 1;
            trim_and_print(window, point(start, list_top), available, menu_style::description(),
                           _("No settings on this page."));
        }
        for (auto i = 0; i < page_size_ && offset + i < static_cast<int>(visible_.size()); ++i) {
            const auto row_id = visible_[offset + i];
            const auto& entry = rows_[row_id];
            if (std::holds_alternative<separator>(entry.value)) { continue; }
            const auto y = i + list_top;
            const auto selected = row_id == selection();
            const auto enabled = is_enabled(entry);
            const auto is_heading = std::holds_alternative<heading>(entry.value);
            const auto* group = std::get_if<category>(&entry.value);
            const auto has_value =
                !is_heading && !group && !std::holds_alternative<action>(entry.value);
            const auto foreground =
                is_heading ? c_light_gray
                : enabled  ? menu_style::text()
                           : menu_style::disabled();
            const auto color =
                selected && enabled ? menu_style::selected()
                : selected          ? hilite(c_light_gray)
                                    : foreground;
            if (selected) {
                const auto start = layout_.detail_pane ? controls_pane.content_x() : 1;
                const auto fill =
                    layout_.detail_pane ? controls_pane.content_width() - 1 : inner_width + 1;
                mvwprintz(window, point(start, y), menu_style::selected(),
                          ">" + std::string(fill, ' '));
            }
            const auto indent = entry.parent || (layout_.detail_pane && !is_heading) ? 2 : 0;
            const auto label = group ? (group->expanded ? "- " : "+ ") + entry.label : entry.label;
            const auto label_x = layout_.detail_pane ? controls_pane.content_x() + 1 : 3;
            const auto row_width =
                layout_.detail_pane ? controls_pane.content_width() - 1 : inner_width - 1;
            mvwprintz(window, point(label_x + indent, y), color,
                      bounded_text(label, (has_value ? label_width : row_width) - indent));
            if (has_value) {
                const auto value = display_value(entry.value);
                const auto value_color = selected ? color : enabled ? c_light_gray : c_dark_gray;
                const auto* toggle = std::get_if<boolean>(&entry.value);
                const auto* options = std::get_if<enumeration>(&entry.value);
                const auto annotation =
                    options && options->annotation ? options->annotation() : std::string{};
                const int annotation_width =
                    annotation.empty() ? 0 : std::max(2, utf8_width(annotation)) + 1;
                const int control_width =
                    annotation.empty() ? value_width : std::min(29, value_width);
                const int available = control_width - annotation_width;
                const auto formatted =
                    enabled && is_adjustable(entry.value) && available > 4
                            && !(layout_.detail_pane && toggle && toggle->display)
                        ? "< " + bounded_text(value, available - 4) + " >"
                        : bounded_text(value, available);
                mvwprintz(window, point(value_x, y), value_color, formatted);
                if (annotation_width && available > 0) {
                    mvwprintz(window, point(value_x + control_width - utf8_width(annotation), y),
                              value_color, annotation);
                }
            }
        }
        if (page_size_ >= 3 && list_overflow) {
            scrollbar()
                .offset_x(controls_pane.scrollbar_x())
                .offset_y(list_top)
                .content_size(visible_.size())
                .viewport_pos(offset)
                .viewport_size(page_size_)
                .apply(window);
        }

        auto y = page_size_ + list_top;
        const auto* entry = selection() >= 0 ? &rows_[selection()] : nullptr;
        if (layout_.detail_pane) {
            for (int row = 0; row < page_size_; ++row) {
                mvwputch(window, point(content_width, list_top + row), BORDER_COLOR, LINE_XOXO);
            }
            const point title(details_pane.content_x(), list_top);
            const auto detail_width = details_pane.content_width();
            if (entry) {
                trim_and_print(window, title, detail_width, menu_style::text(), entry->label);
            }
            const auto lines =
                entry && entry->description
                    ? foldstring(focused_description(), detail_width)
                    : std::vector<std::string>{};
            const int body_rows = std::max(0, page_size_ - 1);
            desc_max_offset = text_viewport::max_offset(lines.size(), body_rows);
            desc_offset = std::clamp(desc_offset, 0, desc_max_offset);
            text_viewport::
                draw(window, details_pane, list_top + 1, body_rows, lines, desc_offset,
                     menu_style::description());
        }
        if (desc_height > 0) {
            menu_style::draw_divider(window, y++, BORDER_COLOR);
            const auto lines =
                entry && entry->description
                    ? foldstring(focused_description(), inner_width)
                    : std::vector<std::string>{};
            desc_max_offset = std::max(0, static_cast<int>(lines.size()) - desc_height);
            desc_offset = std::clamp(desc_offset, 0, desc_max_offset);
            for (auto i = 0; i < desc_height && i + desc_offset < static_cast<int>(lines.size());
                 ++i) {
                trim_and_print(window, point(2, y + i), inner_width, menu_style::description(),
                               lines[i + desc_offset]);
            }
            if (desc_max_offset > 0) {
                if (desc_height >= 3) {
                    scrollbar()
                        .offset_x(layout_.detail_pane ? 0 : content_width - 1)
                        .offset_y(y)
                        .content_size(lines.size())
                        .viewport_pos(desc_offset)
                        .viewport_size(desc_height)
                        .scroll_to_last(false)
                        .apply(window);
                } else {
                    mvwputch(window, point(content_width - 1, y), c_light_gray,
                             desc_offset < desc_max_offset ? 'v' : '^');
                }
            }
            y += desc_height;
        }
        if (hint_height > 0) {
            if (host) { y = getmaxy(window) - hint_height - 2; }
            menu_style::draw_divider(window, y++, BORDER_COLOR);
            const auto* group = entry ? std::get_if<category>(&entry->value) : nullptr;
            draw_action_hints(
                window, point(2, y),
                format_action_hints(
                    context,
                    hints(entry, desc_max_offset > 0, false, group && group->expanded,
                          list_overflow),
                    width - 4),
                hint_height);
        }
        wnoutrefresh(window);
        if (host && host->draw_overlay) { host->draw_overlay(); }
        if (tabbed) {
            werase(tab_window);
            const auto count = static_cast<int>(tabs_.tabs().size());
            const auto active = static_cast<int>(tabs_.index());
            const auto shown = std::min(count, std::max(1, (width - 3) / 4));
            const auto start = std::clamp(active - shown / 2, 0, count - shown);
            auto labels = std::vector<std::string>{};
            auto full_width = 0;
            for (auto index = start; index < start + shown; ++index) {
                const auto& label = tabs_.tabs()[index].label;
                full_width += utf8_width(label) + 3;
                labels.push_back(label);
            }
            if (full_width > width - 3) {
                const auto label_limit = (width - 3) / shown - 3;
                for (auto& label : labels) { label = bounded_text(label, label_limit); }
            }
            draw_tabs(tab_window, labels, active - start, width - 1);
            for (auto y = 0; y < list_top - 1; ++y) {
                mvwputch(tab_window, point(0, y), BORDER_COLOR,
                         y == list_top - 2 ? LINE_XXXO : LINE_XOXO);
                mvwputch(tab_window, point(width - 1, y), BORDER_COLOR,
                         y == list_top - 2 ? LINE_XOXX : LINE_XOXO);
            }
            wnoutrefresh(tab_window);
        }
    });
    ui.mark_resize();

    const auto edit = [](const edit_request& request) -> std::optional<std::string> {
        auto editor = string_input_popup{};
        editor.title(request.title)
            .text(request.value)
            .width(request.numeric ? request.max_length : 48)
            .max_length(request.max_length)
            .only_digits(request.numeric);
        const auto& result = editor.query_string();
        return editor.confirmed() ? std::optional<std::string>(result) : std::nullopt;
    };

    outcome_ = outcome::waiting;
    while (outcome_ == outcome::waiting) {
        ui_manager::redraw();
        const auto id = context.handle_input();
        if (id == "QUIT" && host && !host->confirm_exit()) {
            ui.invalidate_ui();
            continue;
        }
        const auto previous = selection();
        const auto previous_tab = tabs_.active();
        if (const auto error = handle_action(id, edit)) { popup("%s", *error); }
        if (tabs_.active() != previous_tab) {
            if (on_page_change) { on_page_change(); }
            desc_offset = 0;
        } else if (selection() != previous) {
            desc_offset = 0;
        } else if (id == description_up || id == description_down) {
            desc_offset =
                std::clamp(desc_offset + (id == description_up ? -1 : 1), 0, desc_max_offset);
        }
        if (id == "HELP_KEYBINDINGS") { ui.mark_resize(); }
        ui.invalidate_ui();
    }
    return outcome_ == outcome::accepted;
}
