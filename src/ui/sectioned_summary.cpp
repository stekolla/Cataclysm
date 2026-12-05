#include "ui/sectioned_summary.h"

#include "catacharset.h"
#include "input.h"
#include "output.h"
#include "translations.h"
#include "ui/menu_style.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"

#include <algorithm>
#include <array>
#include <utility>

auto sectioned_summary::run(const page& content) -> std::string {
    input_context input(content.context);
    input.register_updown();
    for (const auto* id : {"PAGE_UP", "PAGE_DOWN", "QUIT", "HELP_KEYBINDINGS"}) {
        input.register_action(id);
    }
    std::vector<action_hint> hints;
    for (const auto& action : content.actions) {
        input.register_action(action.hint.action, action.hint.label);
        hints.push_back(action.hint);
    }
    hints.push_back({"QUIT", to_translation("Back")});
    hints.push_back({"HELP_KEYBINDINGS", to_translation("Help")});
    auto all_hints = hints;
    all_hints.push_back({"PAGE_UP", to_translation("Page up")});
    all_hints.push_back({"PAGE_DOWN", to_translation("Page down")});

    catacurses::window window;
    ui_adaptor ui;
    std::array<std::vector<std::string>, 2> columns;
    std::vector<std::string> subtitle;
    int offset = 0;
    int total = 0;
    int rows = 0;
    int top = 0;
    int column_width = 0;
    int hint_rows = 0;
    int header_width = 0;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        window = catacurses::newwin(TERMY, TERMX, point_zero);
        const bool split = TERMX >= 92;
        column_width = split ? (std::min(TERMX, 132) - 8) / 2 : TERMX - 5;
        columns = {};
        for (const auto& section : content.sections) {
            if (section.body.empty()) { continue; }
            auto& lines = columns[split && section.right];
            if (!lines.empty()) { lines.emplace_back(); }
            lines.push_back(colorize(section.heading, c_white));
            auto body = section.body;
            while (body.ends_with('\n')) { body.pop_back(); }
            auto folded = foldstring(body, column_width);
            for (auto& line : folded) { lines.push_back(std::move(line)); }
        }
        total = std::max(columns[0].size(), columns[1].size());
        header_width = std::max(1, TERMX - content.header_panel_width - 4);
        if (content.max_header_text_width > 0) {
            header_width = std::min(header_width, content.max_header_text_width);
        }
        subtitle =
            content.subtitle.empty()
                ? std::vector<std::string>{}
                : foldstring(content.subtitle, header_width);
        const int header_rows =
            !split && content.narrow_header_rows > 0
                ? content.narrow_header_rows
                : content.header_rows;
        top = content.frame_rows + std::max(header_rows, 2 + static_cast<int>(subtitle.size()));
        hint_rows = format_action_hints(input, all_hints, TERMX - 4).size();
        rows = std::max(1, TERMY - top - hint_rows - 2);
        offset = std::min(offset, text_viewport::max_offset(total, rows));
        if (content.on_resize) { content.on_resize(); }
        adaptor.position_from_window(window);
    });
    ui.on_redraw([&](const ui_adaptor&) {
        werase(window);
        if (content.draw_frame) {
            content.draw_frame(window);
        } else {
            menu_style::draw_frame(window, "", BORDER_COLOR, menu_style::text());
        }
        trim_and_print(window, point(2, content.frame_rows), header_width, c_white, content.title);
        int y = content.frame_rows + 1;
        for (const auto& line : subtitle) {
            trim_and_print(window, point(2, y++), header_width, menu_style::description(), line);
        }
        for (int column = 0; column < static_cast<int>(columns.size()); ++column) {
            const auto& lines = columns[column];
            const int x = 2 + column * (column_width + 3);
            for (int row = 0; row < rows && offset + row < static_cast<int>(lines.size()); ++row) {
                trim_and_print(window, point(x, top + row), column_width, menu_style::description(),
                               lines[offset + row]);
            }
        }
        if (total > rows && rows >= 3) {
            scrollbar()
                .offset_x(getmaxx(window) - 2)
                .offset_y(top)
                .content_size(total)
                .viewport_pos(offset)
                .viewport_size(rows)
                .scroll_to_last(false)
                .apply(window);
        }
        menu_style::draw_divider(window, top + rows, BORDER_COLOR);
        draw_action_hints(
            window, point(2, top + rows + 1),
            format_action_hints(input, total > rows ? all_hints : hints, getmaxx(window) - 4),
            hint_rows);
        wnoutrefresh(window);
        if (content.draw_overlay) { content.draw_overlay(); }
    });
    ui.mark_resize();
    while (true) {
        ui_manager::redraw();
        const auto id = input.handle_input();
        if (id == "QUIT" && (!content.confirm_exit || content.confirm_exit())) { return id; }
        if (id == "UP" || id == "DOWN" || id == "PAGE_UP" || id == "PAGE_DOWN") {
            const int step = id == "UP" || id == "DOWN" ? 1 : std::max(1, rows - 1);
            text_viewport::
                scroll(offset, id == "UP" || id == "PAGE_UP" ? -step : step, total, rows);
        } else if (id == "HELP_KEYBINDINGS") {
            ui.mark_resize();
        } else {
            const auto action = std::ranges::find_if(content.actions, [&](const auto& a) {
                return a.hint.action == id;
            });
            if (action != content.actions.end() && action->invoke()) { return id; }
        }
        ui.invalidate_ui();
    }
}
