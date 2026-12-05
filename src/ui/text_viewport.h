#pragma once

#include "output.h"
#include "point.h"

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
    report_color_error errors = report_color_error::yes) {
    const int count = lines.size();
    for (int row = 0; row < rows && offset + row < count; ++row) {
        trim_and_print(window, origin + point(0, row), width, color, lines[offset + row], errors);
    }
    if (count > rows && rows >= 3) {
        scrollbar()
            .offset_x(origin.x + width)
            .offset_y(origin.y)
            .content_size(count)
            .viewport_pos(offset)
            .viewport_size(rows)
            .scroll_to_last(false)
            .apply(window);
    } else if (count > rows && rows > 0) {
        if (offset > 0) { mvwputch(window, origin + point(width, 0), c_light_gray, '^'); }
        if (offset + rows < count) {
            mvwputch(window, origin + point(width, rows - 1), c_light_gray, 'v');
        }
    }
}
} // namespace text_viewport
