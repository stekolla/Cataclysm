#include "ui/menu_style.h"

#include "ui/grid_storage.h"
#include "ui/tab_navigation.h"

#include <cstdint>

namespace menu_style {

auto frame_color(nc_color color) -> nc_color {
    return color == BORDER_COLOR ? game_ui::paint_color(game_ui::grid_paint::frame) : color;
}
auto title_color() -> nc_color { return game_ui::paint_color(game_ui::grid_paint::title).bold(); }
auto heading_color() -> nc_color {
    return game_ui::paint_color(game_ui::grid_paint::heading).bold();
}
auto section_color() -> nc_color {
    return game_ui::paint_color(game_ui::grid_paint::section).bold();
}
void fill_row(const text_grid& window, point at, int width, nc_color color) {
    if (width > 0) { window.print(at, color, std::string(width, ' ')); }
}
void draw_selection(const text_grid& window, point at, int width) {
    if (width <= 0) { return; }
    const auto gutter = at - point_east;
    const auto* pad = window.cell_at(gutter);
    if (pad && pad->ch == " ") {
        window.print(gutter, game_ui::paint_color(game_ui::grid_paint::marker).bold(), " ");
    }
    fill_row(window, at, width, selected());
}
void draw_section(
    const text_grid& window, point at, int width, const std::string& label,
    report_color_error errors) {
    fill_row(window, at, width, section_color());
    trim_and_print(window, at, width, section_color(), label, errors);
}

void draw_menu_tabs(
    const text_grid& window, const menu_layout& layout, const tab_navigation& tabs,
    nc_color frame) {
    frame = frame_color(frame);
    const auto& region = layout.tabs;
    if (region.height == 0) { return; }

    const int baseline = region.y + region.height - 1;
    const auto has_divider = [&](int x) {
        return baseline == layout.header_divider && std::ranges::binary_search(layout.dividers, x);
    };
    draw_divider(window, baseline, frame);
    if (region.y == 0) {
        mvwputch(window, point(0, baseline), frame, LINE_OXXO);
        mvwputch(window, point(layout.width - 1, baseline), frame, LINE_OOXX);
    }
    if (baseline == layout.header_divider) {
        for (int x : layout.dividers) { mvwputch(window, point(x, baseline), frame, LINE_OXXX); }
    }
    if (tabs.tabs().empty() || region.width < 4) { return; }

    // Keep the active tab in the visible slice while reserving room for translated labels.
    constexpr int chrome = 3; // Two borders and a gap for the active-tab arrows.
    std::vector<int> widths;
    std::int64_t total = 0;
    for (const auto& tab : tabs.tabs()) {
        widths.push_back(std::max(1, utf8_width(tab.label, true)));
        total += static_cast<std::int64_t>(widths.back()) + chrome;
    }
    const std::size_t count =
        total <= region.width
            ? widths.size()
            : std::min<std::size_t>(widths.size(), std::max(1, region.width / 8));
    const std::size_t active = tabs.index();
    const std::size_t start = std::min(active - std::min(active, count / 2), widths.size() - count);
    int remaining = region.width - static_cast<int>(count) * chrome;
    // Short labels keep their natural width and free space for longer neighbors.
    std::vector<int> sorted(widths.begin() + start, widths.begin() + start + count);
    std::ranges::sort(sorted);
    int label_limit = remaining;
    int labels_left = count;
    for (int width : sorted) {
        label_limit = remaining / labels_left;
        if (width > label_limit) { break; }
        remaining -= width;
        --labels_left;
    }
    int left = region.x;
    for (std::size_t i = start; i < start + count; ++i) {
        const auto& label = tabs.tabs()[i].label;
        const bool selected = i == active;
        const int width = std::min(widths[i], label_limit);
        const int right = left + width + 1;
        mvwputch(window, point(left, region.y), frame, LINE_OXXO);
        mvwputch(window, point(right, region.y), frame, LINE_OOXX);
        mvwputch(window, point(left, region.y + 1), frame, LINE_XOXO);
        mvwputch(window, point(right, region.y + 1), frame, LINE_XOXO);
        trim_and_print(
            window, point(left + 1, region.y + 1), width, selected ? h_white : c_light_gray, label);
        for (int x = left + 1; x < right; ++x) {
            mvwputch(window, point(x, region.y), frame, LINE_OXOX);
            if (selected) { mvwputch(window, point(x, baseline), c_black, ' '); }
        }
        if (selected) {
            mvwputch(window, point(left - 1, region.y + 1), h_light_gray, '<');
            mvwputch(window, point(right + 1, region.y + 1), h_light_gray, '>');
            mvwputch(window, point(left, baseline), frame,
                     has_divider(left) ? LINE_XOXX : LINE_XOOX);
            mvwputch(window, point(right, baseline), frame,
                     has_divider(right) ? LINE_XXXO : LINE_XXOO);
        } else {
            for (int x : {left, right}) {
                mvwputch(window, point(x, baseline), frame, has_divider(x) ? LINE_XXXX : LINE_XXOX);
            }
        }
        left = right + 2;
    }
}

} // namespace menu_style
