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

inline void draw(
    const catacurses::window& window, point origin, int width, int rows,
    const std::vector<std::string>& lines, int offset, nc_color color,
    report_color_error errors = report_color_error::yes, int scrollbar_gap = 0) {
    const int count = lines.size();
    const int scrollbar_x = origin.x + width + scrollbar_gap;
    for (int row = 0; row < rows && offset + row < count; ++row) {
        trim_and_print(window, origin + point(0, row), width, color, lines[offset + row], errors);
    }
    if (count > rows && rows >= 3) {
        scrollbar()
            .offset_x(scrollbar_x)
            .offset_y(origin.y)
            .content_size(count)
            .viewport_pos(offset)
            .viewport_size(rows)
            .scroll_to_last(false)
            .apply(window);
    } else if (count > rows && rows > 0) {
        if (offset > 0) { mvwputch(window, point(scrollbar_x, origin.y), c_light_gray, '^'); }
        if (offset + rows < count) {
            mvwputch(window, point(scrollbar_x, origin.y + rows - 1), c_light_gray, 'v');
        }
    }
}

inline void draw(
    const catacurses::window& window, menu_style::pane_layout pane, int y, int rows,
    const std::vector<std::string>& lines, int offset, nc_color color) {
    draw(window, point(pane.content_x(), y), pane.content_width(), rows, lines, offset, color,
         report_color_error::yes, pane.scrollbar_x() - pane.content_x() - pane.content_width());
}
} // namespace text_viewport
