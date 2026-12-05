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
    int header_width = 0;
    std::optional<menu_style::menu_layout> layout;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        window = catacurses::newwin(TERMY, TERMX, point_zero);
        const bool split = TERMX >= 92;
        const int text_width = menu_style::menu_text_width(TERMX);
        header_width = std::max(1, text_width - content.header_panel_width);
        if (content.max_header_text_width > 0) {
            header_width = std::min(header_width, content.max_header_text_width);
        }
        subtitle =
            content.subtitle.empty()
                ? std::vector<std::string>{}
                : foldstring(content.subtitle, header_width);
        const int header_rows = content.prepare_header ? content.prepare_header() : 0;
        const bool hosted = static_cast<bool>(content.draw_frame);
        const int hint_rows = format_action_hints(input, all_hints, text_width).size();
        layout = menu_style::calculate_menu_layout(
            {.width = TERMX,
             .height = TERMY,
             .top = hosted ? content.frame_rows : 1,
             .summary_rows = std::max(header_rows, static_cast<int>(subtitle.size()) + hosted),
             .footer_rows = hint_rows,
             .pane_width = std::min(TERMX, split ? 132 : TERMX),
             .pane_dividers = false,
             .panes = split ? std::vector<menu_style::menu_pane_spec>{{1, 1, false}, {1}}
                            : std::vector<menu_style::menu_pane_spec>{{}}});
        adaptor.position_from_window(window);
        if (!layout) { return; }
        columns = {};
        for (const auto& section : content.sections) {
            if (section.body.empty()) { continue; }
            const int column = split && section.right;
            auto& lines = columns[column];
            if (!lines.empty()) { lines.emplace_back(); }
            lines.push_back(colorize(section.heading, c_white));
            auto body = section.body;
            while (body.ends_with('\n')) { body.pop_back(); }
            auto folded = foldstring(body, layout->panes[column].content.width);
            for (auto& line : folded) { lines.push_back(std::move(line)); }
        }
        total = std::max(columns[0].size(), columns[1].size());
        rows = layout->body_scrollbar.height;
        offset = std::min(offset, text_viewport::max_offset(total, rows));
    });
    ui.on_redraw([&](const ui_adaptor&) {
        if (!layout) { return menu_style::draw_unavailable(window); }
        werase(window);
        auto header = layout->summary;
        if (content.draw_frame) {
            content.draw_frame(window);
            menu_style::draw_structure(window, *layout);
            trim_and_print(window, menu_style::origin(header), header_width, c_white, content.title);
            ++header.y;
        } else {
            menu_style::draw_menu(window, *layout, content.title);
        }
        for (const auto& line : subtitle) {
            trim_and_print(
                window, point(header.x, header.y++), header_width, menu_style::description(), line);
        }
        for (std::size_t column = 0; column < layout->panes.size(); ++column) {
            const auto& lines = columns[column];
            const auto& bounds = layout->panes[column].content;
            text_viewport::
                draw(window, menu_style::origin(bounds), bounds.width, bounds.height, lines, offset,
                     menu_style::description(), report_color_error::yes, 0, false);
        }
        text_viewport::draw_overflow(window, layout->body_scrollbar, total, offset);
        const auto& footer = layout->footer;
        draw_action_hints(
            window, menu_style::origin(footer),
            format_action_hints(input, total > rows ? all_hints : hints, footer.width),
            footer.height);
        wnoutrefresh(window);
        if (content.draw_overlay) { content.draw_overlay(); }
    });
    ui.mark_resize();
    while (true) {
        ui_manager::redraw();
        const auto id = input.handle_input();
        if (id == "QUIT" && (!content.confirm_exit || content.confirm_exit())) { return id; }
        if (!layout && id != "HELP_KEYBINDINGS") { continue; }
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
