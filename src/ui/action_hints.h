#pragma once

#include "translations.h"

#include <functional>
#include <string>
#include <vector>

class input_context;
struct input_event;
struct point;
namespace catacurses {
class window;
} // namespace catacurses
using text_grid = catacurses::window;

struct action_hint {
    std::string action;
    translation label;
};

// The same wrapped lines determine the required height and are drawn by the caller's layout.
auto format_action_hints(
    const input_context& context, const std::vector<action_hint>& hints, int width,
    const std::function<bool(const input_event&)>& usable_binding = {}) -> std::vector<std::string>;
void draw_action_hints(
    const text_grid& window, point position, const std::vector<std::string>& lines, int height);
