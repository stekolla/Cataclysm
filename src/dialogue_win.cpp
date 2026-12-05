#include "dialogue_win.h"

#include "catacharset.h"
#include "input.h"
#include "output.h"
#include "point.h"
#include "translations.h"
#include "ui/action_hints.h"
#include "ui_manager.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

void dialogue_window::resize_dialogue(ui_adaptor& ui) {
    int win_beginy = TERMY > FULL_SCREEN_HEIGHT ? (TERMY - FULL_SCREEN_HEIGHT) / 4 : 0;
    int win_beginx = TERMX > FULL_SCREEN_WIDTH ? (TERMX - FULL_SCREEN_WIDTH) / 4 : 0;
    int maxy = win_beginy ? TERMY - 2 * win_beginy : FULL_SCREEN_HEIGHT;
    int maxx = win_beginx ? TERMX - 2 * win_beginx : FULL_SCREEN_WIDTH;
    d_win = catacurses::newwin(maxy, maxx, point(win_beginx, win_beginy));
    ui.position_from_window(d_win);
    curr_page = 0;
    draw_cache.clear();
    for (size_t idx = 0; idx < history.size(); idx++) { cache_msg(history[idx], idx); }
}

namespace {
constexpr auto header_height = 3;
auto dialogue_divider_x(const catacurses::window& w) -> int {
    const auto winx = getmaxx(w);
    const auto inner_w = winx - 2;
    return 1 + inner_w * 3 / 5;
}
} // namespace

void dialogue_window::print_header(const std::string& name) {
    draw_border(d_win);
    const auto winy = getmaxy(d_win);
    const auto winx = getmaxx(d_win);
    const auto divider_x = dialogue_divider_x(d_win);

    // Header separator (full width, inside border)
    mvwhline(d_win, point(1, header_height), LINE_OXOX, winx - 2);

    // Left/right divider starts below header
    mvwvline(d_win, point(divider_x, header_height + 1), LINE_XOXO, winy - header_height - 2);

    // Restore border tees for the divider
    mvwputch(d_win, point(divider_x, header_height), BORDER_COLOR, LINE_OXXX);
    mvwputch(d_win, point(divider_x, winy - 1), BORDER_COLOR, LINE_XXOX);

    // Header text in top-left of header panel
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwprintz(d_win, point(1, 1), c_white, _("Dialogue:"));
    mvwprintz(d_win, point(11, 1), c_light_green, name);

    // Right panel label just below header
    mvwprintz(d_win, point(divider_x + 2, header_height + 1), c_white, _("Your response:"));
    npc_name = name;
}

void dialogue_window::clear_window_texts() {
    werase(d_win);
    print_header(npc_name);
}

void dialogue_window::add_to_history(const std::string& msg) {
    size_t idx = history.size();
    history.push_back(msg);
    history_offset = 0;
    if (d_win) { cache_msg(msg, idx); }
}

int dialogue_window::history_limit() const {
    const auto visible = std::max(1, getmaxy(d_win) - header_height - 4);
    const auto overflow = static_cast<int>(draw_cache.size()) - visible;
    return overflow > 2 ? overflow : 0;
}

void dialogue_window::scroll_history(int direction) {
    history_offset = std::clamp(history_offset + direction, 0, history_limit());
}

void dialogue_window::print_history(const input_context& context) {
    if (history.empty()) { return; }
    const auto bottom = getmaxy(d_win) - 2;
    const auto width = dialogue_divider_x(d_win) - 1;
    const auto limit = history_limit();
    auto curline = bottom;
    if (limit > 0) {
        const auto hints = format_action_hints(
            context,
            {{"SCROLL_UP", to_translation("Older")}, {"SCROLL_DOWN", to_translation("Newer")}},
            width);
        draw_action_hints(d_win, point(1, bottom - 1), hints, 2);
        curline -= 2;
    }
    history_offset = std::min(history_offset, limit);
    int curindex = static_cast<int>(draw_cache.size()) - 1 - history_offset;
    // Highligh last two messages: indicates the most recent exchange betwen player and NPC
    const auto first_msg_to_highlight = history.size() > 2 ? history.size() - 2 : 0;
    // Print at line 2 and below, line 1 contains the header, line 0 the border
    while (curindex >= 0 && curline >= header_height + 1) {
        const std::pair<std::string, size_t>& msg = draw_cache[curindex];
        const nc_color col = (msg.second >= first_msg_to_highlight) ? c_white : c_light_gray;
        auto cur_col = col;
        print_colored_text(d_win, point(1, curline), cur_col, col, draw_cache[curindex].first);
        curline--;
        curindex--;
    }
}

struct page_entry {
    nc_color col;
    std::vector<std::string> lines;
    size_t response_index = 0;
    char letter = '\0';
};

struct page {
    std::vector<page_entry> entries;
};

static std::vector<page> split_to_pages(
    const std::vector<talk_data>& responses, int page_w, int page_h) {
    page this_page;
    std::vector<page> ret;
    const int fold_width = std::max(1, page_w - 3);
    int this_h = 0;
    const auto finish_page = [&]() {
        ret.push_back(std::move(this_page));
        this_page = page{};
        this_h = 0;
    };
    size_t response_index = 0;
    for (const talk_data& resp : responses) {
        const std::vector<std::string> folded = foldstring(resp.text, fold_width);
        const auto line_count = static_cast<int>(folded.size());
        if (!this_page.entries.empty() && line_count > page_h - this_h) { finish_page(); }
        auto start = 0;
        do {
            const auto end = std::min(start + page_h - this_h, line_count);
            auto entry = page_entry{
                .col = resp.col,
                .lines = {},
                .response_index = response_index,
                .letter = start == 0 ? resp.letter : '\0',
            };
            for (auto line = start; line < end; ++line) {
                entry.lines.push_back(line == 0 ? folded[line] : "   " + folded[line]);
            }
            this_page.entries.push_back(std::move(entry));
            this_h += end - start;
            start = end;
            if (start < line_count) { finish_page(); }
        } while (start < line_count);
        ++response_index;
    }
    if (!this_page.entries.empty()) { finish_page(); }
    return ret;
}

static void print_responses(
    const catacurses::window& w, const page& responses, size_t selected_response) {
    // Responses go on the right side of the window, add 2 for border + space
    const auto divider_x = dialogue_divider_x(w);
    const auto x_start = divider_x + 1;
    // First line we can print on, +1 for border, +2 for your name + newline
    const auto y_start = 2 + 1 + header_height;

    int curr_y = y_start;
    for (const page_entry& entry : responses.entries) {
        const auto selected = entry.response_index == selected_response;
        const auto col = selected ? hilite(entry.col) : entry.col;
        const auto letter_col = selected ? hilite(entry.col) : c_light_green;
        bool first_line = true;
        for (const std::string& line : entry.lines) {
            // add letter and space to only first line
            if (first_line && entry.letter != '\0') {
                mvwprintz(w, point(x_start, curr_y), letter_col,
                          string_format(" %c ", entry.letter));
                mvwprintz(w, point(x_start + 3, curr_y), col, line);
                first_line = false;
            } else {
                mvwprintz(w, point(x_start, curr_y), col, line);
            }
            curr_y += 1;
        }
    }
}

static void print_keybindings(const catacurses::window& w, bool back_available) {
    const int winx = getmaxx(w);

    const std::string col0 = _("[L] Look at");
    const std::string col1 = _("[S] Size up stats");
    const std::string col2 = _("[Y] Yell");
    const std::string col3 = _("[O] Check opinion");

    const int col0_width = std::max(utf8_width(col0), utf8_width(col2));
    const int col1_width = std::max(utf8_width(col1), utf8_width(col3));

    const int grid_width = col0_width + 2 + col1_width;
    const int x = std::max(1, winx - 1 - grid_width);
    const int y = 1;

    mvwprintz(w, point(x, y), c_light_gray, col0);
    mvwprintz(w, point(x + col0_width + 2, y), c_light_gray, col1);
    mvwprintz(w, point(x, y + 1), c_light_gray, col2);
    mvwprintz(w, point(x + col0_width + 2, y + 1), c_light_gray, col3);

    const auto leave = _("[Esc] Leave");
    const auto hint_y = y + 1;
    trim_and_print(w, point(1, hint_y), x - 2, c_light_gray, leave);
    const auto back_x = 1 + utf8_width(leave) + 2;
    if (back_available && back_x < x - 1) {
        trim_and_print(
            w, point(back_x, hint_y), x - back_x - 1, c_light_gray, _("[Backspace] Back"));
    }
}

void dialogue_window::cache_msg(const std::string& msg, size_t idx) {
    const auto divider_x = dialogue_divider_x(d_win);
    const auto folded = foldstring(msg, divider_x - 1);
    draw_cache.emplace_back("", idx);
    for (const std::string& fs : folded) { draw_cache.emplace_back(fs, idx); }
}

void dialogue_window::refresh_response_display() {
    curr_page = 0;
    can_scroll_down = false;
    can_scroll_up = false;
}

std::optional<size_t> dialogue_window::page_responses(bool forward) {
    if (forward && can_scroll_down) {
        ++curr_page;
        return next_page_start;
    }
    if (!forward && can_scroll_up) {
        --curr_page;
        return prev_page_start;
    }
    return std::nullopt;
}

void dialogue_window::display_responses(
    const std::vector<talk_data>& responses, size_t selected_response, bool back_available,
    const input_context& context) {
    const int win_maxy = getmaxy(d_win);
    clear_window_texts();
    print_history(context);

    // TODO: cache paged entries
    // -2 for borders, -2 for your name + newline, -4 for keybindings
    const auto page_h = std::max(1, win_maxy - 2 - 2 - 4);
    const auto divider_x = dialogue_divider_x(d_win);
    const auto page_w = getmaxx(d_win) - divider_x - 2; // -2 for borders
    const std::vector<page> pages = split_to_pages(responses, page_w, page_h);
    const auto has_selection = [&](const page& candidate) {
        return std::ranges::any_of(candidate.entries, [&](const page_entry& entry) {
            return entry.response_index == selected_response;
        });
    };
    if (!pages.empty()) {
        if (curr_page >= pages.size()) { curr_page = pages.size() - 1; }
        // Keep the current page if it shows a continuation of the selected response.
        if (!has_selection(pages[curr_page])) {
            const auto selected_page = std::ranges::find_if(pages, has_selection);
            if (selected_page != pages.end()) { curr_page = selected_page - pages.begin(); }
        }
        print_responses(d_win, pages[curr_page], selected_response);
    }
    print_keybindings(d_win, back_available);
    can_scroll_up = curr_page > 0;
    can_scroll_down = curr_page + 1 < pages.size();

    if (can_scroll_up) { prev_page_start = pages[curr_page - 1].entries.front().response_index; }
    if (can_scroll_down) { next_page_start = pages[curr_page + 1].entries.front().response_index; }
    if (!pages.empty()) {
        const auto indicator =
            pages.size() > 1
                ? string_format(_("%1$s / %2$s  Page %3$zu/%4$zu"), context.get_desc("PAGE_UP", 1),
                                context.get_desc("PAGE_DOWN", 1), curr_page + 1, pages.size())
                : string_format(_("Page %zu/%zu"), curr_page + 1, pages.size());
        const auto right = getmaxx(d_win) - 1;
        const auto indicator_x = std::max(divider_x + 1, right - utf8_width(indicator));
        trim_and_print(
            d_win, point(indicator_x, win_maxy - 1), right - indicator_x, c_light_gray, indicator);
    }
    wnoutrefresh(d_win);
}
