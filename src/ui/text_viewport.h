#pragma once

#include "output.h"
#include "point.h"
#include "ui/pane_layout.h"

#include <algorithm>
#include <string>
#include <vector>

namespace text_viewport {
inline auto max_offset(int lines, int rows) -> int { return std::max(0, lines - rows); }

inline void scroll(int& offset, int delta, int lines, int rows) {
    offset = std::clamp(offset + delta, 0, max_offset(lines, rows));
}

inline void draw_overflow(
    const catacurses::window& window, const menu_style::menu_region& track, int count, int offset) {
    if (track.width == 0 || track.height <= 0 || count <= track.height) { return; }
    if (track.height >= 3) {
        scrollbar()
            .offset_x(track.x)
            .offset_y(track.y)
            .content_size(count)
            .viewport_pos(offset)
            .viewport_size(track.height)
            .scroll_to_last(false)
            .apply(window);
    } else {
        if (offset > 0) { mvwputch(window, point(track.x, track.y), c_light_gray, '^'); }
        if (offset + track.height < count) {
            mvwputch(window, point(track.x, track.y + track.height - 1), c_light_gray, 'v');
        }
    }
}

inline void draw(
    const catacurses::window& window, point origin, int width, int rows,
    const std::vector<std::string>& lines, int offset, nc_color color,
    report_color_error errors = report_color_error::yes, int scrollbar_gap = 0,
    bool show_scrollbar = true) {
    const int count = lines.size();
    for (int row = 0; row < rows && offset + row < count; ++row) {
        trim_and_print(window, origin + point(0, row), width, color, lines[offset + row], errors);
    }
    if (show_scrollbar) {
        draw_overflow(window, {origin.x + width + scrollbar_gap, origin.y, 1, rows}, count, offset);
    }
}

inline void draw(
    const catacurses::window& window, menu_style::pane_layout pane, int y, int rows,
    const std::vector<std::string>& lines, int offset, nc_color color) {
    draw(window, point(pane.content_x(), y), pane.content_width(), rows, lines, offset, color,
         report_color_error::yes, pane.scrollbar_x() - pane.content_x() - pane.content_width(),
         pane.scrollbar);
}

inline void draw(
    const catacurses::window& window, const menu_style::menu_pane& pane,
    const std::vector<std::string>& lines, int offset, nc_color color, int skip_rows = 0) {
    draw(window, pane.columns, pane.content.y + skip_rows, pane.content.height - skip_rows, lines,
         offset, color);
}
} // namespace text_viewport
