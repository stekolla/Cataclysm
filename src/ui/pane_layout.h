#pragma once

namespace menu_style {

// The bounds are the columns occupied by the frame or dividers, not the pane itself.
struct pane_layout {
    int left = 0;
    int right = 0;

    constexpr int content_x() const { return left + 2; }
    constexpr int scrollbar_x() const { return right - 1; }
    constexpr int content_width() const { return scrollbar_x() - content_x() - 1; }
};

} // namespace menu_style
