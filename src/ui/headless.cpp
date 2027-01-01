#if !defined(TILES)
#    include "color.h"
#    include "input.h"
#    include "output.h"
#    include "ui/grid_renderer.h"
#    include "ui/headless_input.h"
#    include "ui/text_grid.h"

#    include <utility>

namespace {
headless_input::source scripted_input;
std::function<void()> scripted_checkpoint;
} // namespace

void headless_input::set_source(source input, std::function<void()> checkpoint) {
    scripted_input = std::move(input);
    scripted_checkpoint = std::move(checkpoint);
}
auto headless_input::active() -> bool { return static_cast<bool>(scripted_input); }
auto headless_input::read(std::string_view context) -> input_event {
    if (scripted_input) { return scripted_input(context); }
    input_event event;
    event.type = input_event_t::timeout;
    return event;
}
void headless_input::gameplay_boundary() {
    if (scripted_checkpoint) { scripted_checkpoint(); }
}

void game_ui::initialize() {
    screen = text_grid(point_zero, point(FULL_SCREEN_WIDTH, FULL_SCREEN_HEIGHT));
    init_colors();
}

void game_ui::shutdown() { screen = {}; }

// Tests inspect grid contents directly and never access the host terminal.
void refresh_display() {}
void input_manager::pump_events() {}
void input_manager::set_timeout(int delay) { input_timeout = delay; }
input_event input_manager::get_input_event() { return headless_input::read({}); }
#endif
