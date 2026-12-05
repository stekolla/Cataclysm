#pragma once

#include "cursesdef.h"
#include "ui/action_hints.h"

#include <functional>
#include <string>
#include <vector>

namespace sectioned_summary {
struct section {
    std::string heading;
    std::string body;
    bool right = false;
};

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
    int header_rows = 3;
    int narrow_header_rows = 0;
    int header_panel_width = 0;
    int max_header_text_width = 0;
    std::function<void(const catacurses::window&)> draw_frame = {};
    std::function<void()> on_resize = {};
    std::function<void()> draw_overlay = {};
    std::function<bool()> confirm_exit = {};
};

auto run(const page& content) -> std::string;
} // namespace sectioned_summary
