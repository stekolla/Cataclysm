#pragma once

#include "catacharset.h"
#include "output.h"
#include "ui/pane_layout.h"

namespace menu_style {

inline auto text() -> nc_color { return c_white; }
inline auto selected() -> nc_color { return hilite(text()); }
inline auto disabled() -> nc_color { return c_dark_gray; }
inline auto description() -> nc_color { return c_light_gray; }
inline auto hotkey() -> nc_color { return c_yellow; }

inline void draw_title(
    const catacurses::window& window, const menu_region& bounds, const std::string& title,
    nc_color color, report_color_error color_error = report_color_error::yes) {
    if (title.empty() || bounds.width < 1) { return; }
    const auto label = " " + trim_by_length(title, bounds.width) + " ";
    const int label_width = utf8_width(remove_color_tags(label));
    const int x = bounds.x - 1 + (bounds.width + 2 - label_width) / 2;
    trim_and_print(window, point(x, bounds.y), label_width, color, label, color_error);
}

inline void draw_frame(
    const catacurses::window& window, const std::string& title, nc_color frame,
    nc_color title_color, report_color_error color_error = report_color_error::yes,
    int title_left_pad = 0, int title_right_pad = 0) {
    draw_border(window, frame);
    draw_title(
        window,
        {title_left_pad + 2, 0, menu_text_width(getmaxx(window) - title_left_pad - title_right_pad),
         1},
        title, title_color, color_error);
}

inline void draw_divider(const catacurses::window& window, int y, nc_color frame) {
    const auto width = getmaxx(window);
    mvwputch(window, point(0, y), frame, LINE_XXXO);
    for (auto x = 1; x < width - 1; ++x) { mvwputch(window, point(x, y), frame, LINE_OXOX); }
    mvwputch(window, point(width - 1, y), frame, LINE_XOXX);
}

inline auto origin(const menu_region& region) -> point { return {region.x, region.y}; }

inline void draw_structure(
    const catacurses::window& window, const menu_layout& layout, nc_color frame = BORDER_COLOR) {
    for (int y : {layout.header_divider, layout.lower_divider, layout.footer_divider}) {
        if (y >= 0) { draw_divider(window, y, frame); }
    }
    for (const int x : layout.dividers) {
        if (layout.header_divider >= 0) {
            mvwputch(window, point(x, layout.header_divider), frame, LINE_OXXX);
        }
        for (int y = layout.pane_top; y < layout.pane_end; ++y) {
            mvwputch(window, point(x, y), frame, LINE_XOXO);
        }
        mvwputch(window, point(x, layout.pane_end), frame, LINE_XXOX);
    }
}

inline void draw_menu(
    const catacurses::window& window, const menu_layout& layout, const std::string& title,
    nc_color frame = BORDER_COLOR) {
    draw_border(window, frame);
    draw_structure(window, layout, frame);
    if (layout.header_divider < 0) {
        for (const int x : layout.dividers) { mvwputch(window, point(x, 0), frame, LINE_OXXX); }
    }
    draw_title(window, layout.title, title, text());
}

inline void draw_heading(
    const catacurses::window& window, const menu_pane& pane, const std::string& heading) {
    if (pane.heading.height > 0) { draw_title(window, pane.heading, heading, text()); }
}

inline void draw_menu_tabs(
    const catacurses::window& window, const menu_region& region,
    const std::vector<std::string>& labels, std::size_t active) {
    if (labels.empty() || region.height == 0 || region.width < 3) { return; }
    const auto count = std::min<int>(labels.size(), region.width / 3);
    const int start =
        std::clamp<int>(static_cast<int>(active) - count / 2, 0, labels.size() - count);
    int natural_width = 0;
    for (int i = 0; i < count; ++i) { natural_width += utf8_width(labels[start + i], true) + 4; }
    int x = region.x;
    for (int i = 0; i < count; ++i) {
        const bool selected = start + i == static_cast<int>(active);
        const auto& label = labels[start + i];
        const int width =
            natural_width <= region.width ? utf8_width(label, true) + 4 : region.width / count;
        trim_and_print(
            window, point(x, region.y), width - 1, selected ? menu_style::selected() : text(),
            (selected ? "> " : "  ") + label);
        x += width;
    }
}

inline void draw_unavailable(const catacurses::window& window) {
    werase(window);
    trim_and_print(
        window, point_zero, getmaxx(window), text(), _("Not enough space for this menu."));
    wnoutrefresh(window);
}

} // namespace menu_style
