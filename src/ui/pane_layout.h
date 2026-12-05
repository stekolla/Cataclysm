#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace menu_style {

inline constexpr int primary_tab_rows = 3;

// The bounds are the columns occupied by the frame or dividers, not the pane itself.
struct pane_layout {
    int left = 0;
    int right = 0;
    bool scrollbar = true;

    constexpr int content_x() const { return left + 2; }
    constexpr int scrollbar_x() const { return right - 1; }
    constexpr int content_width() const { return right - content_x() - (scrollbar ? 2 : 1); }
};

// Origins are window-local; widths and heights are exclusive extents.
struct menu_region {
    int x;
    int y;
    int width;
    int height;
};

struct menu_pane_spec {
    int weight = 1;
    int min_width = 1; // Drawable content columns, excluding padding and scrollbar.
    bool scrollbar = true;
};

struct menu_layout_spec {
    int width;
    int height;
    int top = 1; // First row below the title or host; zero for a tab-topped frame.
    bool primary_tabs = false;
    int summary_rows = 0;
    bool pane_headings = false;
    bool pane_headings_on_frame = false; // Replaces the global title on a standalone frame.
    int lower_rows = 0;                  // Optional full-width content below the panes.
    int footer_rows = 0;
    int min_content_rows = 1;
    int max_content_rows = 0; // Nonzero shrinks a standalone frame to fit.
    int pane_width = 0;       // Optional limit for a hosted preview or compact columns.
    bool pane_dividers = true;
    std::vector<menu_pane_spec> panes{{}};
};

struct menu_pane {
    pane_layout columns;
    menu_region heading;
    menu_region content;
    menu_region interior; // Includes padded columns for an embedded renderer.
    menu_region scrollbar;
};

struct menu_layout {
    int width;
    int height;
    menu_region title;
    menu_region tabs;
    menu_region summary;
    menu_region lower;
    menu_region footer;
    menu_region body_scrollbar;
    int header_divider;
    int lower_divider;
    int footer_divider;
    int pane_top;
    int pane_end;
    std::vector<int> dividers;
    std::vector<menu_pane> panes;
};

constexpr int menu_text_width(int width) { return std::max(0, width - 4); }

inline auto calculate_menu_layout(const menu_layout_spec& spec) -> std::optional<menu_layout> {
    const int pane_width = spec.pane_width == 0 ? spec.width : spec.pane_width;
    if (spec.width < 5 || pane_width < 5 || pane_width > spec.width
        || spec.top < (spec.primary_tabs ? 0 : 1) || spec.summary_rows < 0 || spec.lower_rows < 0
        || spec.footer_rows < 0 || spec.min_content_rows < 1
        || (spec.max_content_rows != 0 && spec.max_content_rows < spec.min_content_rows)
        || (spec.pane_headings_on_frame
            && (spec.top != 1 || spec.primary_tabs || spec.summary_rows > 0 || spec.pane_headings))
        || spec.panes.empty()) {
        return std::nullopt;
    }
    const int tab_rows = spec.primary_tabs ? primary_tab_rows : 0;
    const bool header = spec.summary_rows > 0 || spec.pane_headings;
    const auto fixed_rows =
        static_cast<std::int64_t>(spec.top) + tab_rows + spec.summary_rows + header
        + spec.lower_rows + (spec.lower_rows > 0) + spec.footer_rows + (spec.footer_rows > 0) + 1;
    if (spec.height - fixed_rows < spec.min_content_rows) { return std::nullopt; }
    const int rows =
        spec.max_content_rows > 0
            ? std::min<int>(spec.height - fixed_rows, spec.max_content_rows)
            : spec.height - fixed_rows;
    const int header_divider = spec.top + tab_rows + spec.summary_rows;
    const int pane_top = header_divider + header;
    const int pane_end = pane_top + rows;
    const int footer_divider = pane_end + spec.lower_rows + (spec.lower_rows > 0);
    const int text_width = menu_text_width(spec.width);
    menu_layout layout{
        spec.width,
        static_cast<int>(fixed_rows) + rows,
        {2, 0, spec.pane_headings_on_frame ? 0 : text_width, 1},
        {2, spec.top, text_width, tab_rows},
        {2, spec.top + tab_rows, text_width, spec.summary_rows},
        {2, pane_end + (spec.lower_rows > 0), menu_text_width(pane_width), spec.lower_rows},
        {2, footer_divider + (spec.footer_rows > 0), text_width, spec.footer_rows},
        {spec.width - 2, pane_top, 1, rows},
        header ? header_divider : (spec.primary_tabs ? header_divider - 1 : -1),
        spec.lower_rows > 0 ? pane_end : -1,
        spec.footer_rows > 0 ? footer_divider : -1,
        pane_top,
        pane_end,
        {},
        {}};

    const auto count = spec.panes.size();
    std::vector<int> minimums;
    std::int64_t min_total = 0;
    std::int64_t weight = 0;
    for (const auto& pane : spec.panes) {
        if (pane.weight <= 0 || pane.min_width < 1
            || pane.min_width > pane_width - (pane.scrollbar ? 5 : 4)) {
            return std::nullopt;
        }
        minimums.push_back(pane.min_width + (pane.scrollbar ? 3 : 2));
        min_total += minimums.back();
        weight += pane.weight;
    }
    int space = pane_width - 2;
    if (min_total + static_cast<std::int64_t>(count) - 1 > space) { return std::nullopt; }
    space -= count - 1;

    // Fix panes whose proportional share cannot meet their minimum, then apportion the rest.
    std::vector<int> widths(count, 0);
    bool constrained;
    do {
        constrained = false;
        for (std::size_t i = 0; i < count; ++i) {
            if (widths[i] == 0
                && static_cast<std::int64_t>(space) * spec.panes[i].weight < minimums[i] * weight) {
                widths[i] = minimums[i];
                space -= widths[i];
                weight -= spec.panes[i].weight;
                constrained = true;
            }
        }
    } while (constrained);
    std::int64_t cumulative_weight = 0;
    int apportioned = 0;
    int left = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (widths[i] == 0) {
            cumulative_weight += spec.panes[i].weight;
            const int end = space * cumulative_weight / weight;
            widths[i] = end - apportioned;
            apportioned = end;
        }
        const pane_layout columns{left, left + widths[i] + 1, spec.panes[i].scrollbar};
        layout.panes.push_back(
            {columns,
             {left + 2, spec.pane_headings_on_frame ? 0 : header_divider,
              menu_text_width(widths[i] + 2),
              spec.pane_headings || spec.pane_headings_on_frame ? 1 : 0},
             {columns.content_x(), pane_top, columns.content_width(), rows},
             {left + 1, pane_top, widths[i], rows},
             {columns.scrollbar_x(), pane_top, columns.scrollbar ? 1 : 0, rows}});
        left = columns.right;
        if (spec.pane_dividers && i + 1 < count) { layout.dividers.push_back(left); }
    }
    return layout;
}

} // namespace menu_style
