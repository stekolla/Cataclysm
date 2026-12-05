#pragma once

#include "catacharset.h"
#include "output.h"

namespace menu_style {

inline auto text() -> nc_color { return c_white; }
inline auto selected() -> nc_color { return hilite(text()); }
inline auto disabled() -> nc_color { return c_dark_gray; }
inline auto description() -> nc_color { return c_light_gray; }
inline auto hotkey() -> nc_color { return c_yellow; }

inline void draw_frame(
    const catacurses::window& window, const std::string& title, nc_color frame,
    nc_color title_color, report_color_error color_error = report_color_error::yes,
    int title_left_pad = 0, int title_right_pad = 0) {
    draw_border(window, frame);
    const auto width = getmaxx(window) - title_left_pad - title_right_pad;
    if (title.empty() || width <= 4) { return; }
    const auto label = " " + trim_by_length(title, width - 4) + " ";
    const auto offset = (width - utf8_width(remove_color_tags(label))) / 2;
    trim_and_print(window, point(title_left_pad + offset, 0), width - offset - 1, title_color,
                   label, color_error);
}

inline void draw_divider(const catacurses::window& window, int y, nc_color frame) {
    const auto width = getmaxx(window);
    mvwputch(window, point(0, y), frame, LINE_XXXO);
    for (auto x = 1; x < width - 1; ++x) { mvwputch(window, point(x, y), frame, LINE_OXOX); }
    mvwputch(window, point(width - 1, y), frame, LINE_XOXX);
}

} // namespace menu_style
