#include "ui/action_hints.h"

#include "catacharset.h"
#include "input.h"
#include "output.h"
#include "point.h"
#include "string_formatter.h"

#include <algorithm>
#include <utility>

auto format_action_hints(
    const input_context& context, const std::vector<action_hint>& hints, int width,
    const std::function<bool(const input_event&)>& usable_binding) -> std::vector<std::string> {
    auto lines = std::vector<std::string>{};
    if (width <= 0) { return lines; }

    for (const auto& hint : hints) {
        std::string portable_key;
        auto key = context.get_desc(hint.action, 1, [&](const input_event& event) {
            if (event.type != input_event_t::keyboard
                || (usable_binding && !usable_binding(event))) {
                return false;
            }
            if (event.sequence.size() == 1) {
                portable_key = inp_mngr.get_keyname(event.sequence.front(), event.type, true);
            }
            return true;
        });
        if (portable_key == "RETURN") { key = pgettext("key name", "Enter"); }
        if (portable_key == "TAB") { key = pgettext("key name", "Tab"); }
        if (portable_key == "BACKTAB") { key = pgettext("key name", "Shift+Tab"); }
        if (portable_key == "ESC") { key = pgettext("key name", "Esc"); }
        auto text = string_format(_("[%1$s] %2$s"), key, hint.label.translated());
        if (!lines.empty() && utf8_width(lines.back()) + 3 + utf8_width(text) <= width) {
            lines.back() += "   " + text;
        } else {
            for (auto& line : foldstring(text, width)) { lines.push_back(std::move(line)); }
        }
    }
    return lines;
}

void draw_action_hints(
    const catacurses::window& window, point position, const std::vector<std::string>& lines,
    int height) {
    const auto count = std::min(height, static_cast<int>(lines.size()));
    for (auto row = 0; row < count; ++row) {
        mvwprintz(window, position + point(0, row), c_light_gray, lines[row]);
    }
}
