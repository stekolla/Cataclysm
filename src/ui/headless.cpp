#if !defined(TILES)
#    include "color.h"
#    include "cursesdef.h"
#    include "cursesport.h"
#    include "input.h"
#    include "output.h"

catacurses::window catacurses::newscr;
void catacurses::init_interface() {
    stdscr = newwin(FULL_SCREEN_HEIGHT, FULL_SCREEN_WIDTH, point_zero);
    newscr = stdscr;
    init_colors();
}

void catacurses::endwin() {
    newscr = {};
    stdscr = {};
}

// Tests inspect grid contents directly and never access the host terminal.
void cata_cursesport::curses_drawwindow(const catacurses::window&) {}
void refresh_display() {}
void input_manager::pump_events() {}
void input_manager::set_timeout(int delay) { input_timeout = delay; }
input_event input_manager::get_input_event() {
    input_event event;
    event.type = input_event_t::timeout;
    return event;
}
#endif
