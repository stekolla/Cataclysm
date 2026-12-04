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
        || std::holds_alternative<settings_list::numeric>(value);
}

auto display_value(const settings_list::control& value) -> std::string {
    if (const auto* setting = std::get_if<settings_list::boolean>(&value)) {
        return setting->get() ? _("On") : _("Off");
    }
    if (const auto* setting = std::get_if<settings_list::enumeration>(&value)) {
        return setting->get();
    }
    if (const auto* setting = std::get_if<settings_list::numeric>(&value)) {
        return std::to_string(setting->get());
    }
    if (const auto* setting = std::get_if<settings_list::text>(&value)) { return setting->get(); }
    if (const auto* setting = std::get_if<settings_list::read_only>(&value)) {
        return setting->get();
    }
    return {};
}

void draw_divider(const catacurses::window& window, int width, int y) {
    mvwputch(window, point(0, y), BORDER_COLOR, LINE_XXXO);
    for (auto x = 1; x < width - 1; ++x) { mvwputch(window, point(x, y), BORDER_COLOR, LINE_OXOX); }
    mvwputch(window, point(width - 1, y), BORDER_COLOR, LINE_XOXX);
}

auto bounded_text(const std::string& value, int width) -> std::string {
    if (width <= 0) { return {}; }
    if (utf8_width(value) <= width) { return value; }
    return width > 3 ? utf8_truncate(value, width - 3) + "..." : utf8_truncate(value, width);
}

} // namespace

settings_list::settings_list(std::string title, std::string category)
    : title_(std::move(title)),
      category_(std::move(category)) {}

auto settings_list::add_row(row entry) -> int {
    const auto id = static_cast<int>(rows_.size());
    rows_.push_back(std::move(entry));
    return id;
}

void settings_list::add_shortcut(action_hint hint, command invoke) {
    shortcuts_.push_back({std::move(hint), std::move(invoke)});
}

void settings_list::bind_row(action_hint hint, int row_id) {
    shortcuts_.push_back({std::move(hint), row_id});
}

void settings_list::select(int row_id) {
    selected_ = row_id;
    refresh();
}

void settings_list::accept() { outcome_ = outcome::accepted; }

void settings_list::set_page_size(int size) {
    page_size_ = std::max(1, size);
    refresh();
}

auto settings_list::selection() const -> int { return selected_; }

auto settings_list::scroll_offset() const -> int { return offset_; }

auto settings_list::selectable(int row_id) const -> bool {
    const auto& entry = rows_[row_id];
    return !is_static(entry.value) && (!entry.enabled || entry.enabled());
}

auto settings_list::shortcut_available(const shortcut& binding) const -> bool {
    const auto* row_id = std::get_if<int>(&binding.target);
    return !row_id || (std::ranges::binary_search(visible_, *row_id) && selectable(*row_id));
}

void settings_list::refresh() {
    visible_.clear();
    for (auto id = 0; id < static_cast<int>(rows_.size()); ++id) {
        const auto& entry = rows_[id];
        if (!entry.visible || entry.visible()) { visible_.push_back(id); }
    }

    const auto start = std::ranges::lower_bound(visible_, selected_);
    const auto eligible = [this](int row_id) { return selectable(row_id); };
    auto next = std::find_if(start, visible_.end(), eligible);
    if (next == visible_.end()) {
        const auto previous =
            std::find_if(std::make_reverse_iterator(start), visible_.rend(), eligible);
        if (previous != visible_.rend()) { next = std::prev(previous.base()); }
    }
    selected_ = next == visible_.end() ? -1 : *next;

    offset_ = std::clamp(offset_, 0, std::max(0, static_cast<int>(visible_.size()) - page_size_));
    if (selected_ >= 0) {
        const auto position = static_cast<int>(next - visible_.begin());
        offset_ = std::clamp(offset_, position - page_size_ + 1, position);
    }
}

void settings_list::navigate(const std::string& id) {
    if (selected_ < 0) { return; }
    const auto count = static_cast<int>(visible_.size());
    const auto current = static_cast<int>(
        std::ranges::lower_bound(visible_, selected_) - visible_.begin());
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
                selected_ = visible_[position];
                return;
            }
        }
    } else {
        const auto position = std::clamp(target, 0, count - 1);
        for (auto i = position; i >= 0 && i < count; i += direction) {
            if (selectable(visible_[i])) {
                selected_ = visible_[i];
                return;
            }
        }
        for (auto i = position - direction; (i - current) * direction > 0; i -= direction) {
            if (selectable(visible_[i])) {
                selected_ = visible_[i];
                return;
            }
        }
    }
}

auto settings_list::activate(const row& entry, int direction, const editor& edit)
    -> std::optional<std::string> {
    const auto confirm = direction == 0;
    if (const auto* setting = std::get_if<boolean>(&entry.value)) {
        setting->set(!setting->get());
    } else if (const auto* setting = std::get_if<enumeration>(&entry.value)) {
        setting->adjust(confirm ? 1 : direction);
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
    } else if (id == "UP" || id == "DOWN" || id == "PAGE_UP" || id == "PAGE_DOWN" || id == "HOME"
               || id == "END") {
        navigate(id);
    } else if (id == "LEFT" || id == "RIGHT" || id == "CONFIRM") {
        if (selected_ >= 0) {
            error = activate(rows_[selected_], id == "LEFT" ? -1 : id == "RIGHT" ? 1 : 0, edit);
        }
    } else {
        const auto binding = std::ranges::find_if(shortcuts_, [&](const shortcut& entry) {
            return entry.hint.action == id;
        });
        if (binding != shortcuts_.end() && shortcut_available(*binding)) {
            if (const auto* row_id = std::get_if<int>(&binding->target)) {
                selected_ = *row_id;
                error = activate(rows_[selected_], 0, edit);
            } else {
                std::get<command>(binding->target)();
            }
        }
    }
    refresh();
    return error;
}

auto settings_list::run() -> bool {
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
    for (const auto& binding : shortcuts_) {
        context.register_action(binding.hint.action, binding.hint.label);
    }

    const auto hints = [&](bool show_all, bool adjustable) {
        auto result = std::vector<
            action_hint>{{"CONFIRM", to_translation("Select")}, {"QUIT", to_translation("Back")}};
        for (const auto& binding : shortcuts_) {
            if (show_all || shortcut_available(binding)) { result.push_back(binding.hint); }
        }
        if (adjustable) {
            result.push_back({"LEFT", to_translation("Previous value")});
            result.push_back({"RIGHT", to_translation("Next value")});
        }
        return result;
    };
    const auto has_descriptions = std::ranges::any_of(rows_, [](const row& entry) {
        return static_cast<bool>(entry.description);
    });
    const auto has_adjustable = std::ranges::any_of(rows_, [](const row& entry) {
        return is_adjustable(entry.value);
    });

    auto window = catacurses::window{};
    auto width = 0;
    auto label_width = 0;
    auto desc_height = 0;
    auto hint_height = 0;
    auto ui = ui_adaptor{};
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        width = std::min(86, TERMX - 2);
        const auto inner_width = width - 4;
        label_width = std::min(16, inner_width / 3);
        for (const auto& entry : rows_) {
            if (!std::holds_alternative<action>(entry.value)
                && !std::holds_alternative<heading>(entry.value)) {
                label_width =
                    std::max(label_width, std::min(utf8_width(entry.label), inner_width / 3));
            }
        }
        // Leave room for the list before reserving space for bounded auxiliary regions.
        const auto hint_count = static_cast<int>(
            format_action_hints(context, hints(true, has_adjustable), inner_width).size());
        hint_height = std::min({hint_count, 4, std::max(0, TERMY - 4)});
        const auto hint_region = hint_height > 0 ? hint_height + 1 : 0;
        desc_height = has_descriptions ? std::clamp(TERMY - hint_region - 5, 0, 3) : 0;
        const auto desc_region = desc_height > 0 ? desc_height + 1 : 0;
        set_page_size(
            std::min(static_cast<int>(rows_.size()), TERMY - hint_region - desc_region - 2));
        const auto height = page_size_ + hint_region + desc_region + 2;
        window =
            catacurses::newwin(height, width, point((TERMX - width) / 2, (TERMY - height) / 2));
        adaptor.position_from_window(window);
    });
    ui.on_redraw([&](const ui_adaptor&) {
        const auto inner_width = width - 4;
        const auto value_x = label_width + 4;
        const auto value_width = width - value_x - 2;
        werase(window);
        draw_border(window, BORDER_COLOR, " " + bounded_text(title_, inner_width - 2) + " ",
                    c_white);

        for (auto i = 0; i < page_size_ && offset_ + i < static_cast<int>(visible_.size()); ++i) {
            const auto row_id = visible_[offset_ + i];
            const auto& entry = rows_[row_id];
            if (std::holds_alternative<separator>(entry.value)) { continue; }
            const auto y = i + 1;
            const auto selected = row_id == selected_;
            const auto enabled = selectable(row_id);
            const auto is_heading = std::holds_alternative<heading>(entry.value);
            const auto has_value = !is_heading && !std::holds_alternative<action>(entry.value);
            const auto color =
                selected ? hilite(c_white)
                : enabled || is_heading
                    ? c_white
                    : c_dark_gray;
            if (selected) {
                mvwprintz(window, point(1, y), color, ">" + std::string(inner_width + 1, ' '));
            }
            mvwprintz(window, point(3, y), color,
                      bounded_text(entry.label, has_value ? label_width : inner_width - 1));
            if (has_value) {
                const auto value = display_value(entry.value);
                const auto value_color = selected ? color : enabled ? c_light_gray : c_dark_gray;
                const auto formatted =
                    is_adjustable(entry.value) && value_width > 4
                        ? "< " + bounded_text(value, value_width - 4) + " >"
                        : bounded_text(value, value_width);
                mvwprintz(window, point(value_x, y), value_color, formatted);
            }
        }
        if (page_size_ >= 3 && page_size_ < static_cast<int>(visible_.size())) {
            scrollbar()
                .offset_x(width - 1)
                .offset_y(1)
                .content_size(visible_.size())
                .viewport_pos(offset_)
                .viewport_size(page_size_)
                .apply(window);
        }

        auto y = page_size_ + 1;
        if (desc_height > 0) {
            draw_divider(window, width, y++);
            if (selected_ >= 0 && rows_[selected_].description) {
                const auto lines = foldstring(rows_[selected_].description(), inner_width);
                for (auto i = 0; i < desc_height && i < static_cast<int>(lines.size()); ++i) {
                    trim_and_print(window, point(2, y + i), inner_width, c_light_gray, lines[i]);
                }
            }
            y += desc_height;
        }
        if (hint_height > 0) {
            draw_divider(window, width, y++);
            const auto adjustable = selected_ >= 0 && is_adjustable(rows_[selected_].value);
            draw_action_hints(
                window, point(2, y),
                format_action_hints(context, hints(false, adjustable), inner_width), hint_height);
        }
        wnoutrefresh(window);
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
        if (const auto error = handle_action(id, edit)) { popup("%s", *error); }
        if (id == "HELP_KEYBINDINGS") { ui.mark_resize(); }
        ui.invalidate_ui();
    }
    return outcome_ == outcome::accepted;
}
