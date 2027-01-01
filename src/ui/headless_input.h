#pragma once

#include <functional>
#include <string_view>

struct input_event;

namespace headless_input {

// The development playtest process installs a source. Other headless tools keep timeout input.
using source = std::function<input_event(std::string_view context)>;
void set_source(source input, std::function<void()> checkpoint = {});
auto active() -> bool;
auto read(std::string_view context) -> input_event;
void gameplay_boundary();

} // namespace headless_input
