#include "dialogue_win.h"

#include "input.h"
#include "translations.h"
#include "ui/action_hints.h"
#include "ui/menu_style.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"

#if defined(TILES)
#    include "character_preview.h"
#endif

#include <algorithm>
#include <utility>

void dialogue_window::resize_dialogue(ui_adaptor& ui) {
    const auto modal_extent = [](int available, int baseline) {
        return std::min(available, baseline + std::max(0, available - baseline) / 2);
    };
    const int width = modal_extent(TERMX, FULL_SCREEN_WIDTH);
    const int height = modal_extent(TERMY, FULL_SCREEN_HEIGHT);
    window = catacurses::newwin(height, width, point((TERMX - width) / 2, (TERMY - height) / 2));
    ui.position_from_window(window);
}

void dialogue_window::add_to_history(dialogue_message message) {
    history.push_back(std::move(message));
    history_width = 0;
    history_offset = 0;
}

void dialogue_window::scroll_history(int direction) {
    text_viewport::scroll(history_offset, direction, history_lines.size(), history_rows);
}

void dialogue_window::reset_response_scroll() {
    response_offset = 0;
    last_selection.reset();
}

size_t dialogue_window::scroll_responses(int direction, size_t selection) {
    const int previous = response_offset;
    text_viewport::scroll(
        response_offset, direction * std::max(1, response_height - 1), response_count,
        response_height);
    if (response_offset == previous) {
        if (response_spans.empty() || response_count <= response_height) { return selection; }
        const auto endpoint = direction > 0 ? response_spans.size() - 1 : 0;
        last_selection = endpoint;
        return endpoint;
    }
    // Keep the selection while paging through a single oversized response. Otherwise move
    // to the first response visible on the new page (including a wrapped continuation).
    const auto first = std::ranges::find_if(response_spans, [&](const response_rows& span) {
        return span.end > response_offset;
    });
    last_selection = first - response_spans.begin();
    return *last_selection;
}

void dialogue_window::display_responses(
    const std::vector<talk_data>& responses, size_t selected, bool back_available,
    const input_context& context, const std::string& title, const Character* preview) {
    std::vector<action_hint> hints{
        {"CONFIRM", to_translation("Respond")},
        {"QUIT", to_translation("Leave")},
    };
    if (preview) { hints.push_back({"INSPECT_NPC", to_translation("Inspect NPC")}); }
    if (back_available) { hints.push_back({"DIALOGUE_BACK", to_translation("Back")}); }
    const auto append_history = [](auto& h) {
        h.push_back({"SCROLL_UP", to_translation("Older")});
        h.push_back({"SCROLL_DOWN", to_translation("Newer")});
    };
    const auto append_paging = [](auto& h) {
        h.push_back({"PAGE_UP", to_translation("Page up")});
        h.push_back({"PAGE_DOWN", to_translation("Page down")});
    };
    const action_hint help{"HELP_KEYBINDINGS", to_translation("Help")};
    auto all_hints = hints;
    append_history(all_hints);
    append_paging(all_hints);
    all_hints.push_back(help);
    const int width = getmaxx(window);
    const auto layout = menu_style::calculate_menu_layout(
        {.width = width,
         .height = getmaxy(window),
         .pane_headings_on_frame = true,
         .footer_rows = static_cast<int>(
             format_action_hints(context, all_hints, menu_style::menu_text_width(width)).size()),
         .min_content_rows = 3,
         .panes = {{3, 12}, {2, 12}}});
    if (!layout) {
        history_rows = response_height = response_count = 0;
        response_spans.clear();
        return menu_style::draw_unavailable(window);
    }

    werase(window);
    menu_style::draw_menu(window, *layout, {});
    auto conversation = layout->panes[0];
    auto options = layout->panes[1];
    menu_style::draw_heading(window, conversation, _("Conversation"));
    menu_style::draw_heading(window, options, title);
    int preview_rows = 0;
#if defined(TILES)
    if (preview && character_preview_window::existing_available()) {
        preview_rows = std::clamp(options.content.height - 9, 0, 10);
        if (preview_rows < 4) { preview_rows = 0; }
    }
    const menu_style::menu_region preview_bounds{
        getbegx(window) + options.content.x, getbegy(window) + options.content.y,
        options.content.width, preview_rows};
#endif
    trim_and_print(window, point(options.content.x, options.content.y + preview_rows),
                   options.content.width, menu_style::text(), _("Your response"));
    const int reserved_rows = preview_rows + 2;
    options.content.y += reserved_rows;
    options.content.height -= reserved_rows;
    options.scrollbar.y += reserved_rows;
    options.scrollbar.height -= reserved_rows;

    if (history_width != conversation.content.width) {
        history_width = conversation.content.width;
        history_lines.clear();
        for (size_t i = 0; i < history.size(); ++i) {
            const dialogue_message& message = history[i];
            const bool recent = history.size() - i <= 2;
            if (i > 0) { history_lines.emplace_back(); }
            if (message.type != dialogue_message_type::narrative) {
                const auto label_color =
                    message.type == dialogue_message_type::player ? c_light_cyan : c_yellow;
                for (const auto& line : foldstring(message.speaker, history_width)) {
                    history_lines.push_back(colorize(line, label_color));
                }
            }
            const auto color = recent ? c_white : c_light_gray;
            const int indent = message.type == dialogue_message_type::narrative ? 2 : 0;
            for (const auto& line : foldstring(message.text, history_width - indent)) {
                history_lines.push_back(std::string(indent, ' ') + colorize(line, color));
            }
        }
    }
    history_rows = conversation.content.height;
    const int history_size = history_lines.size();
    const int history_max = text_viewport::max_offset(history_size, history_rows);
    history_offset = std::clamp(history_offset, 0, history_max);
    const int history_start = history_max - history_offset;
    text_viewport::
        draw(window, menu_style::origin(conversation.content), history_width, history_rows,
             history_lines, history_start, menu_style::text(), report_color_error::yes, 0, false);
    text_viewport::draw_overflow(window, conversation.scrollbar, history_size, history_start);
    if (history_max > 0) { append_history(hints); }

    response_spans.clear();
    std::vector<std::vector<std::string>> wrapped;
    constexpr int indent = 3;
    response_height = options.content.height;
    response_count = 0;
    for (const auto& response : responses) {
        wrapped.push_back(foldstring(response.text, options.content.width - indent));
        const int start = response_count;
        response_count += std::max<int>(1, wrapped.back().size());
        response_spans.push_back({start, response_count});
    }
    if (selected < response_spans.size()) {
        const auto [first, end] = response_spans[selected];
        if (last_selection != selected) {
            if (end - first > response_height) {
                response_offset = first;
            } else {
                response_offset = std::clamp(response_offset, end - response_height, first);
            }
        } else if (first >= response_offset + response_height || end <= response_offset) {
            response_offset = first;
        }
    }
    last_selection = selected;
    text_viewport::scroll(response_offset, 0, response_count, response_height);
    for (size_t i = 0; i < response_spans.size(); ++i) {
        const auto [first, end] = response_spans[i];
        const bool active = i == selected;
        const auto color = active ? menu_style::selected() : responses[i].col;
        for (int row = std::max(first, response_offset);
             row < std::min(end, response_offset + response_height); ++row) {
            const point pos(options.content.x, options.content.y + row - response_offset);
            if (row == first && responses[i].letter != '\0') {
                mvwputch(window, pos, active ? color : menu_style::hotkey(), responses[i].letter);
            }
            if (!wrapped[i].empty()) {
                trim_and_print(window, pos + point(indent, 0), options.content.width - indent,
                               color, wrapped[i][row - first]);
            }
        }
    }
    text_viewport::draw_overflow(window, options.scrollbar, response_count, response_offset);
    if (response_count > response_height) { append_paging(hints); }

    hints.push_back(help);
    const auto& footer = layout->footer;
    draw_action_hints(window, menu_style::origin(footer),
                      format_action_hints(context, hints, footer.width), footer.height);
    wnoutrefresh(window);
#if defined(TILES)
    if (preview_rows > 0) { character_preview_window::display_existing(*preview, preview_bounds); }
#endif
}
