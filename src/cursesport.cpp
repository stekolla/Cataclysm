#if defined(TILES) || defined(_WIN32)
#    include "cursesport.h"

#    include "catacharset.h"
#    include "color.h"
#    include "cursesdef.h"
#    include "game_ui.h"
#    include "output.h"
#    include "wcwidth.h"

#    include <cstdint>
#    include <memory>

catacurses::window catacurses::stdscr;
std::array<cata_cursesport::pairs, 100> cata_cursesport::colorpairs; // storage for pair'ed colored

static bool wmove_internal(const catacurses::window& win_, point p) {
    if (!win_) { return false; }
    cata_cursesport::WINDOW& win = *win_.get<cata_cursesport::WINDOW>();
    if (p.x >= win.width) { return false; }
    if (p.y >= win.height) { return false; }
    if (p.y < 0) { return false; }
    if (p.x < 0) { return false; }
    win.cursor = p;
    return true;
}

//***********************************
// Pseudo-Curses Functions           *
//***********************************

catacurses::window catacurses::newwin(int nlines, int ncols, point begin) {
    if (begin.y < 0 || begin.x < 0) {
        return window(); // it's the caller's problem now (since they have logging functions
                         // declared)
    }

    // default values
    if (ncols == 0) { ncols = TERMX - begin.x; }
    if (nlines == 0) { nlines = TERMY - begin.y; }

    if (ncols <= 0 || nlines <= 0) { return {}; }
    return window(std::make_shared<grid_storage>(begin, point(ncols, nlines)));
}

// Borders the window with fancy lines!
void catacurses::wborder(
    const window& win_, chtype ls, chtype rs, chtype ts, chtype bs, chtype tl, chtype tr, chtype bl,
    chtype br) {
    cata_cursesport::WINDOW* const win = win_.get<cata_cursesport::WINDOW>();
    if (win == nullptr) {
        // TODO: log this
        return;
    }
    int i = 0;
    int j = 0;
    point old = win->cursor; // methods below move the cursor, save the value!

    const chtype border_ls = ls ? ls : LINE_XOXO;
    const chtype border_rs = rs ? rs : LINE_XOXO;
    const chtype border_ts = ts ? ts : LINE_OXOX;
    const chtype border_bs = bs ? bs : LINE_OXOX;
    const chtype border_tl = tl ? tl : LINE_OXXO;
    const chtype border_tr = tr ? tr : LINE_OOXX;
    const chtype border_bl = bl ? bl : LINE_XXOO;
    const chtype border_br = br ? br : LINE_XOOX;

    for (j = 1; j < win->height - 1; j++) { mvwaddch(win_, point(0, j), border_ls); }
    for (j = 1; j < win->height - 1; j++) { mvwaddch(win_, point(win->width - 1, j), border_rs); }
    for (i = 1; i < win->width - 1; i++) { mvwaddch(win_, point(i, 0), border_ts); }
    for (i = 1; i < win->width - 1; i++) { mvwaddch(win_, point(i, win->height - 1), border_bs); }
    mvwaddch(win_, point_zero, border_tl);
    mvwaddch(win_, point(win->width - 1, 0), border_tr);
    mvwaddch(win_, point(0, win->height - 1), border_bl);
    mvwaddch(win_, point(win->width - 1, win->height - 1), border_br);

    // methods above move the cursor, put it back
    wmove(win_, old);
    wattroff(win_, c_white);
}

void catacurses::mvwhline(const window& win, point p, chtype ch, int n) {
    wattron(win, BORDER_COLOR);
    const chtype hline_char = ch ? ch : LINE_OXOX;
    for (int i = 0; i < n; i++) { mvwaddch(win, p + point(i, 0), hline_char); }
    wattroff(win, BORDER_COLOR);
}

void catacurses::mvwvline(const window& win, point p, chtype ch, int n) {
    wattron(win, BORDER_COLOR);
    const chtype vline_char = ch ? ch : LINE_XOXO;
    for (int j = 0; j < n; j++) { mvwaddch(win, p + point(0, j), vline_char); }
    wattroff(win, BORDER_COLOR);
}

void catacurses::wnoutrefresh(const window& win_) {
    cata_cursesport::WINDOW* const win = win_.get<cata_cursesport::WINDOW>();
    // TODO: log win == nullptr
    if (win != nullptr && win->draw) { cata_cursesport::curses_drawwindow(win_); }
}

// Refreshes a window, causing it to redraw on top.
void catacurses::wrefresh(const window& win) {
    wnoutrefresh(win);
    doupdate();
}

// Refreshes the main window, causing it to redraw on top.
void catacurses::refresh() { return wrefresh(stdscr); }

void catacurses::doupdate() { refresh_display(); }

void catacurses::wredrawln(const window& /*win*/, int /*beg_line*/, int /*num_lines*/) {
    /**
     * This is a no-op for non-curses implementations. wincurse.cpp doesn't
     * use windows console for rendering, and sdltiles.cpp doesn't either.
     * If we had a console-based windows implementation, we'd need to do
     * something here to force the line to redraw.
     */
}

// Prints a formatted string to a window at the current cursor, base function
void catacurses::wprintw(const window& win, const std::string& text) {
    if (!win) {
        // TODO: log this
        return;
    }

    auto* grid = win.get<grid_storage>();
    grid->print(grid->cursor, text);
}

// Prints a formatted string to a window, moves the cursor
void catacurses::mvwprintw(const window& win, point p, const std::string& text) {
    if (!wmove_internal(win, p)) { return; }
    auto* grid = win.get<grid_storage>();
    grid->print(grid->cursor, text);
}

// Resizes the underlying terminal after a Window's console resize(maybe?) Not used in TILES
void catacurses::resizeterm() { game_ui::init_ui(); }

// erases a window of all text and attributes
void catacurses::werase(const window& win_) {
    cata_cursesport::WINDOW* const win = win_.get<cata_cursesport::WINDOW>();
    if (win == nullptr) {
        // TODO: log this
        return;
    }

    win->clear();
}

// erases the main window of all text and attributes
void catacurses::erase() { return werase(stdscr); }

// pairs up a foreground and background color and puts it into the array of pairs
void catacurses::init_pair(const short pair, const base_color f, const base_color b) {
    cata_cursesport::colorpairs[pair].FG = f;
    cata_cursesport::colorpairs[pair].BG = b;
}

// moves the cursor in a window
void catacurses::wmove(const window& win_, point p) {
    if (!wmove_internal(win_, p)) { return; }
    cata_cursesport::WINDOW* const win = win_.get<cata_cursesport::WINDOW>();
    win->cursor = p;
}

// Clears the main window     I'm not sure if its suppose to do this?
void catacurses::clear() { return wclear(stdscr); }

// adds a character to the window
void catacurses::mvwaddch(const window& win, point p, const chtype ch) {
    if (!wmove_internal(win, p)) { return; }
    return waddch(win, ch);
}

// clears a window
void catacurses::wclear(const window& win_) {
    cata_cursesport::WINDOW* const win = win_.get<cata_cursesport::WINDOW>();
    werase(win_);
    if (win == nullptr) {
        // TODO: log this
        return;
    }

    for (int i = 0; i < win->pos.y && i < stdscr.get<cata_cursesport::WINDOW>()->height; i++) {
        stdscr.get<cata_cursesport::WINDOW>()->line[i].touched = true;
    }
}

// gets the max x of a window (the width)
int catacurses::getmaxx(const window& win) {
    return win ? win.get<cata_cursesport::WINDOW>()->width : 0;
}

// gets the max y of a window (the height)
int catacurses::getmaxy(const window& win) {
    return win ? win.get<cata_cursesport::WINDOW>()->height : 0;
}

// gets the beginning x of a window (the x pos)
int catacurses::getbegx(const window& win) {
    return win ? win.get<cata_cursesport::WINDOW>()->pos.x : 0;
}

// gets the beginning y of a window (the y pos)
int catacurses::getbegy(const window& win) {
    return win ? win.get<cata_cursesport::WINDOW>()->pos.y : 0;
}

// gets the current cursor x position in a window
int catacurses::getcurx(const window& win) {
    return win ? win.get<cata_cursesport::WINDOW>()->cursor.x : 0;
}

// gets the current cursor y position in a window
int catacurses::getcury(const window& win) {
    return win ? win.get<cata_cursesport::WINDOW>()->cursor.y : 0;
}

void catacurses::curs_set(int) {}

void catacurses::wattron(const window& win_, const nc_color& attrs) {
    cata_cursesport::WINDOW* const win = win_.get<cata_cursesport::WINDOW>();
    if (win == nullptr) {
        // TODO: log this
        return;
    }

    int pairNumber = attrs.to_color_pair_index();
    win->FG = cata_cursesport::colorpairs[pairNumber].FG;
    win->BG = cata_cursesport::colorpairs[pairNumber].BG;
    if (attrs.is_bold()) { win->FG = static_cast<base_color>(win->FG + 8); }
    if (attrs.is_blink()) { win->BG = static_cast<base_color>(win->BG + 8); }
}

void catacurses::wattroff(const window& win_, int) {
    cata_cursesport::WINDOW* const win = win_.get<cata_cursesport::WINDOW>();
    if (win == nullptr) {
        // TODO: log this
        return;
    }

    win->FG = static_cast<base_color>(8); // reset to white
    win->BG = black;                      // reset to black
}

void catacurses::waddch(const window& win, const chtype ch) { wprintw(win, string_from_int(ch)); }

static constexpr int A_BLINK = 0x00000800; /* Added characters are blinking. */
static constexpr int A_BOLD = 0x00002000;  /* Added characters are bold. */
static constexpr int A_COLOR = 0x03fe0000; /* Color bits */

nc_color nc_color::from_color_pair_index(const int index) {
    return nc_color(index << 17 & A_COLOR);
}

int nc_color::to_color_pair_index() const { return (attribute_value & A_COLOR) >> 17; }

nc_color nc_color::bold() const { return nc_color(attribute_value | A_BOLD); }

bool nc_color::is_bold() const { return attribute_value & A_BOLD; }

nc_color nc_color::blink() const { return nc_color(attribute_value | A_BLINK); }

bool nc_color::is_blink() const { return attribute_value & A_BLINK; }

#endif
