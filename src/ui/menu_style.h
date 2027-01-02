#pragma once

#include "catacharset.h"
#include "output.h"
#include "ui/pane_layout.h"
#include "ui/text_grid.h"

class tab_navigation;

namespace menu_style {

inline auto text() -> nc_color { return c_white; }
inline auto selected() -> nc_color { return h_yellow; }
auto frame_color(nc_color color = BORDER_COLOR) -> nc_color;
auto title_color() -> nc_color;
auto heading_color() -> nc_color;
auto section_color() -> nc_color;
void fill_row(const text_grid& window, point at, int width, nc_color color);
void draw_selection(const text_grid& window, point at, int width);
void draw_section(
    const text_grid& window, point at, int width, const std::string& label,
    report_color_error errors = report_color_error::yes);
inline auto disabled() -> nc_color { return c_dark_gray; }
inline auto description() -> nc_color { return c_light_gray; }
inline auto hotkey() -> nc_color { return c_yellow; }

inline void draw_title(
    const text_grid& window, const menu_region& bounds, const std::string& title, nc_color color,
    report_color_error color_error = report_color_error::yes) {
    if (title.empty() || bounds.width < 1) { return; }
    if (color == text()) { color = title_color(); }
    fill_row(window, point(bounds.x - 1, bounds.y), bounds.width + 2, color);
    const auto label = " " + trim_by_length(title, bounds.width) + " ";
    const int label_width = utf8_width(remove_color_tags(label));
    const int x = bounds.x - 1 + (bounds.width + 2 - label_width) / 2;
    trim_and_print(window, point(x, bounds.y), label_width, color, label, color_error);
}

inline void draw_frame(
    const text_grid& window, const std::string& title, nc_color frame, nc_color title_color,
    report_color_error color_error = report_color_error::yes, int title_left_pad = 0,
    int title_right_pad = 0) {
    draw_border(window, frame_color(frame));
    draw_title(
        window,
        {title_left_pad + 2, 0, menu_text_width(window.width() - title_left_pad - title_right_pad),
         1},
        title, title_color, color_error);
}

inline void draw_divider(const text_grid& window, int y, nc_color frame) {
    frame = frame_color(frame);
    const auto width = window.width();
    mvwputch(window, point(0, y), frame, LINE_XXXO);
    for (auto x = 1; x < width - 1; ++x) { mvwputch(window, point(x, y), frame, LINE_OXOX); }
    mvwputch(window, point(width - 1, y), frame, LINE_XOXX);
}

inline auto origin(const menu_region& region) -> point { return {region.x, region.y}; }

inline void draw_structure(
    const text_grid& window, const menu_layout& layout, nc_color frame = BORDER_COLOR) {
    frame = frame_color(frame);
    const bool tab_baseline =
        layout.tabs.height > 0 && layout.header_divider == layout.tabs.y + layout.tabs.height - 1;
    for (int y : {layout.header_divider, layout.lower_divider, layout.footer_divider}) {
        if (y >= 0 && !(tab_baseline && y == layout.header_divider)) {
            draw_divider(window, y, frame);
        }
    }
    for (const int x : layout.dividers) {
        if (layout.header_divider >= 0 && !tab_baseline) {
            mvwputch(window, point(x, layout.header_divider), frame, LINE_OXXX);
        }
        for (int y = layout.pane_top; y < layout.pane_end; ++y) {
            mvwputch(window, point(x, y), frame, LINE_XOXO);
        }
        mvwputch(window, point(x, layout.pane_end), frame, LINE_XXOX);
    }
}

inline void draw_menu(
    const text_grid& window, const menu_layout& layout, const std::string& title,
    nc_color frame = BORDER_COLOR) {
    frame = frame_color(frame);
    const bool tab_topped = layout.tabs.height > 0 && layout.tabs.y == 0;
    if (tab_topped) {
        draw_custom_border(window, 1, 1, 0, 1, 0, 0, 1, 1, frame, point(0, layout.tabs.height - 1));
    } else {
        draw_border(window, frame);
    }
    draw_structure(window, layout, frame);
    if (layout.header_divider < 0) {
        for (const int x : layout.dividers) { mvwputch(window, point(x, 0), frame, LINE_OXXX); }
    }
    if (!tab_topped) { draw_title(window, layout.title, title, text()); }
}

inline void draw_heading(
    const text_grid& window, const menu_pane& pane, const std::string& heading) {
    if (pane.heading.height > 0) { draw_title(window, pane.heading, heading, heading_color()); }
}

void draw_menu_tabs(
    const text_grid& window, const menu_layout& layout, const tab_navigation& tabs,
    nc_color frame = BORDER_COLOR);

inline void draw_unavailable(const text_grid& window) {
    window.clear();
    trim_and_print(window, point_zero, window.width(), text(), _("Not enough space for this menu."));
    window.present();
}

} // namespace menu_style
