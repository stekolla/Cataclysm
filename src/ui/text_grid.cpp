#include "text_grid.h"

#include "color.h"
#include "output.h"
#include "ui/grid_renderer.h"
#include "ui/grid_storage.h"

text_grid game_ui::screen;
std::array<game_ui::color_pair, 100> game_ui::color_pairs;

void game_ui::set_color_pair(short index, base_color foreground, base_color background) {
    color_pairs[index] = {foreground, background};
}

text_grid::text_grid(point origin, point size) {
    if (origin.x < 0 || origin.y < 0) { return; }
    if (size.x == 0) { size.x = TERMX - origin.x; }
    if (size.y == 0) { size.y = TERMY - origin.y; }
    if (size.x <= 0 || size.y <= 0) { return; }
    cells = std::make_shared<grid_storage>(origin, size);
}

int text_grid::width() const { return cells ? cells->width : 0; }
int text_grid::height() const { return cells ? cells->height : 0; }
point text_grid::origin() const { return cells ? cells->pos : point_zero; }
const text_cell* text_grid::cell_at(point at) const {
    if (at.x < 0 || at.y < 0 || at.x >= width() || at.y >= height()) { return nullptr; }
    return &cells->line[at.y].chars[at.x];
}
void text_grid::print(point at, const nc_color& style, const std::string& text) const {
    set_color(style);
    print(at, text);
    reset_color();
}
point text_grid::cursor() const { return cells ? cells->cursor : point_zero; }
void text_grid::set_cursor(point at) const {
    if (cells && at.x >= 0 && at.x < width() && at.y >= 0 && at.y < height()) {
        cells->cursor = at;
    }
}
void text_grid::clear() const {
    if (cells) { cells->clear(); }
}
void text_grid::present() const {
#if defined(TILES)
    if (cells) { game_ui::present_grid(cells); }
#endif
}
void text_grid::set_color(const nc_color& style) const {
    if (!cells) { return; }
    const int index = style.to_color_pair_index();
    const auto pair = game_ui::color_pairs[index];
    using game_ui::grid_paint;
    cells->paint =
        index >= static_cast<int>(grid_paint::frame) && index <= static_cast<int>(grid_paint::marker)
            ? static_cast<grid_paint>(index)
            : grid_paint::normal;
    cells->FG = static_cast<game_ui::base_color>(pair.FG + (style.is_bold() ? 8 : 0));
    cells->BG = static_cast<game_ui::base_color>(pair.BG + (style.is_blink() ? 8 : 0));
}
void text_grid::reset_color() const {
    if (!cells) { return; }
    cells->FG = static_cast<game_ui::base_color>(8);
    cells->BG = game_ui::black;
    cells->paint = game_ui::grid_paint::normal;
}
void text_grid::print(point at, const std::string& text) const {
    if (cells) { cells->print(at, text); }
}
void text_grid::append(const std::string& text) const { print(cursor(), text); }
void text_grid::put(point at, int glyph) const { print(at, string_from_int(glyph)); }

void text_grid::horizontal_line(point at, int glyph, int length) const {
    set_color(BORDER_COLOR);
    for (int i = 0; i < length; ++i) { put(at + point(i, 0), glyph ? glyph : LINE_OXOX); }
    reset_color();
}
void text_grid::vertical_line(point at, int glyph, int length) const {
    set_color(BORDER_COLOR);
    for (int i = 0; i < length; ++i) { put(at + point(0, i), glyph ? glyph : LINE_XOXO); }
    reset_color();
}
void text_grid::border(
    int left, int right, int top, int bottom, int tl, int tr, int bl, int br) const {
    if (!cells) { return; }
    const point saved = cursor();
    const int x = width() - 1;
    const int y = height() - 1;
    for (int j = 1; j < y; ++j) {
        put(point(0, j), left ? left : LINE_XOXO);
        put(point(x, j), right ? right : LINE_XOXO);
    }
    for (int i = 1; i < x; ++i) {
        put(point(i, 0), top ? top : LINE_OXOX);
        put(point(i, y), bottom ? bottom : LINE_OXOX);
    }
    put(point_zero, tl ? tl : LINE_OXXO);
    put(point(x, 0), tr ? tr : LINE_OOXX);
    put(point(0, y), bl ? bl : LINE_XXOO);
    put(point(x, y), br ? br : LINE_XOOX);
    cells->cursor = saved;
    reset_color();
}
