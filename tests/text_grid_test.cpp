#include "catch/catch.hpp"
#include "color.h"
#include "ui/grid_storage.h"
#include "ui/text_grid.h"

TEST_CASE("grid_tracks_changed_rows_and_wide_glyphs", "[unit][text_grid]") {
    grid_storage grid(point(8, 2), point(4, 2));
    for (auto& row : grid.line) { row.touched = false; }
    grid.print(point(-1, 0), "ignored");
    CHECK_FALSE(grid.line[0].touched);
    grid.print(point_zero, "e\u0301界");
    CHECK(grid.line[0].chars[0].ch == "e\u0301");
    CHECK(grid.line[0].chars[1].ch == "界");
    CHECK(grid.line[0].chars[2].ch.empty());
    CHECK_FALSE(grid.line[1].touched);
    grid.print(point(2, 0), "x");
    CHECK(grid.line[0].chars[1].ch == " ");
    grid.print(point(3, 0), "界");
    CHECK(grid.line[0].chars[3].ch == " ");
    CHECK(grid.line[1].chars[0].ch == "界");
    CHECK(grid.line[1].chars[1].ch.empty());
    grid.print(point(3, 1), "界");
    CHECK(grid.line[1].chars[3].ch == " ");
    grid.clear();
    CHECK(grid.line[1].chars[0].ch == " ");
    CHECK(grid.cursor == point_zero);
}

TEST_CASE("text_grid_copies_share_a_surface_until_layout_replaces_it", "[unit][text_grid]") {
    text_grid grid(point(3, 1), point(8, 2));
    auto saved = grid;
    grid.print(point(1, 0), "menu");
    CHECK(saved.origin() == point(3, 1));
    REQUIRE(saved.cell_at(point(1, 0)));
    CHECK(saved.cell_at(point(1, 0))->ch == "m");
    CHECK_FALSE(saved.cell_at(point(8, 0)));
    CHECK_FALSE(saved.cell_at(point(-1, 0)));
    grid = text_grid(point_zero, point(3, 1));
    grid.clear();
    CHECK(saved.cell_at(point(1, 0))->ch == "m");
    CHECK(grid.cell_at(point(1, 0))->ch == " ");
}

TEST_CASE("grid_resolves_bright_palette_colors", "[data][text_grid]") {
    const text_grid grid(point_zero, point(4, 1));
    const auto style = nc_color::from_color_pair_index(2);
    grid.print(point_zero, style.bold().blink(), "A");
    grid.print(point_east, style, "B");
    REQUIRE(grid.cell_at(point_zero));
    REQUIRE(grid.cell_at(point_east));
    CHECK(grid.cell_at(point_zero)->FG == game_ui::red + 8);
    CHECK(grid.cell_at(point_zero)->BG == game_ui::black + 8);
    CHECK(grid.cell_at(point_east)->FG == game_ui::red);
    CHECK(grid.cell_at(point_east)->BG == game_ui::black);
}
