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

auto sectioned_summary::fold_sections(
    const std::vector<section>& sections, const menu_style::menu_layout& layout) -> columns {
    columns result;
    for (const auto& section : sections) {
        if (section.body.empty()) { continue; }
        const int column = layout.panes.size() > 1 && section.right;
        auto& lines = result[column];
        if (!lines.empty()) { lines.emplace_back(); }
        for (const auto& line : foldstring(section.heading, layout.panes[column].content.width)) {
            lines.push_back(text_viewport::section_heading(line));
        }
        auto body = section.body;
        while (body.ends_with('\n')) { body.pop_back(); }
        auto folded = foldstring(body, layout.panes[column].content.width);
        for (auto& line : folded) { lines.push_back(std::move(line)); }
    }
    return result;
}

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

    text_grid window;
    ui_adaptor ui;
    sectioned_summary::columns columns;
    std::vector<std::string> subtitle;
    int offset = 0;
    int total = 0;
    int rows = 0;
    int header_width = 0;
    int preview_rows = 0;
    std::optional<menu_style::menu_layout> layout;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        const bool hosted = static_cast<bool>(content.draw_frame);
        const bool compact = content.compact && !hosted;
        const int width = compact ? std::min(84, TERMX > 68 ? TERMX - 4 : TERMX) : TERMX;
        const int height = compact && TERMY > 16 ? TERMY - 2 : TERMY;
        const bool split =
            width >= (compact ? 64 : 92)
            && (!compact || content.draw_preview
                || std::ranges::any_of(content.sections, [](const section& entry) {
                       return entry.right && !entry.body.empty();
                   }));
        const int text_width = menu_style::menu_text_width(width);
        header_width = std::max(1, text_width - content.header_panel_width);
        if (content.max_header_text_width > 0) {
            header_width = std::min(header_width, content.max_header_text_width);
        }
        subtitle =
            content.subtitle.empty()
                ? std::vector<std::string>{}
                : foldstring(content.subtitle, header_width);
        const int header_rows = content.prepare_header ? content.prepare_header() : 0;
        const int hint_rows = format_action_hints(input, all_hints, text_width).size();
        preview_rows =
            !content.draw_preview ? 0
            : compact             ? std::clamp(height - hint_rows - 10, 0, 10)
                                  : std::clamp(height - hint_rows - 18, 0, 7);
        if (preview_rows < 4) { preview_rows = 0; }
        menu_style::menu_layout_spec spec{
            .width = width,
            .height = height,
            .top = hosted ? content.frame_rows : 1,
            .summary_rows =
                std::max(header_rows, static_cast<int>(subtitle.size()) + hosted)
                + (split ? 0 : preview_rows),
            .footer_rows = hint_rows,
            .pane_width = std::min(width, split ? 132 : width),
            .pane_dividers = false,
            .panes = split ? std::vector<menu_style::menu_pane_spec>{{1, 1, false}, {1}}
                           : std::vector<menu_style::menu_pane_spec>{{}}};
        layout = menu_style::calculate_menu_layout(spec);
        if (!layout) {
            window = text_grid(point_zero, point(TERMX, TERMY));
            adaptor.position_from_window(window);
            return;
        }
        columns = fold_sections(content.sections, *layout);
        total = std::max(columns[0].size(), columns[1].size() + (split ? preview_rows : 0));
        if (compact) {
            spec.max_content_rows = std::max(1, total);
            layout = menu_style::calculate_menu_layout(spec);
        }
        window = text_grid(
            point((TERMX - width) / 2, (TERMY - layout->height) / 2), point(width, layout->height));
        adaptor.position_from_window(window);
        rows = layout->body_scrollbar.height;
        offset = std::min(offset, text_viewport::max_offset(total, rows));
    });
    ui.on_redraw([&](const ui_adaptor&) {
        if (!layout) { return menu_style::draw_unavailable(window); }
        window.clear();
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
        auto preview = layout->summary;
        preview.y += preview.height - preview_rows;
        preview.height = preview_rows;
        for (std::size_t column = 0; column < layout->panes.size(); ++column) {
            const auto& lines = columns[column];
            auto bounds = layout->panes[column].content;
            if (column == 1 && preview_rows > 0) {
                preview = bounds;
                preview.height = preview_rows;
                bounds.y += preview_rows;
                bounds.height -= preview_rows;
            }
            const int column_offset =
                content.compact && !content.draw_frame
                    ? std::min(offset, text_viewport::max_offset(lines.size(), bounds.height))
                    : offset;
            text_viewport::
                draw(window, menu_style::origin(bounds), bounds.width, bounds.height, lines,
                     column_offset, menu_style::description(), report_color_error::yes, 0, false);
        }
        text_viewport::draw_overflow(window, layout->body_scrollbar, total, offset);
        const auto& footer = layout->footer;
        draw_action_hints(
            window, menu_style::origin(footer),
            format_action_hints(input, total > rows ? all_hints : hints, footer.width),
            footer.height);
        window.present();
        if (content.draw_overlay) { content.draw_overlay(); }
        if (preview_rows > 0) {
            preview.x += window.origin().x;
            preview.y += window.origin().y;
            content.draw_preview(preview);
        }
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
