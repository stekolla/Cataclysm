#pragma once

#include "ui/action_hints.h"
#include "ui/pane_layout.h"
#include "ui/text_grid.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace sectioned_summary {
struct section {
    std::string heading;
    std::string body;
    bool right = false;
};

// Fold into the host's one or two panes without taking over its frame or input loop.
using columns = std::array<std::vector<std::string>, 2>;
auto fold_sections(const std::vector<section>& sections, const menu_style::menu_layout& layout)
    -> columns;

struct action {
    action_hint hint;
    std::function<bool()> invoke;
};

struct page {
    std::string context;
    std::string title;
    std::string subtitle = {};
    std::vector<section> sections = {};
    std::vector<action> actions = {};
    int frame_rows = 1;
    int header_panel_width = 0;
    int max_header_text_width = 0;
    std::function<void(const text_grid&)> draw_frame = {};
    std::function<int()> prepare_header = {};
    std::function<void()> draw_overlay = {};
    std::function<bool()> confirm_exit = {};
    // Optional borderless preview; pinned above the right column, or above stacked sections.
    std::function<void(const menu_style::menu_region&)> draw_preview = {};
    // Standalone page centered and sized to its wrapped content and available viewport.
    bool compact = false;
};

auto run(const page& content) -> std::string;
} // namespace sectioned_summary
