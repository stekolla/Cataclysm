#include "catch/catch.hpp"
#include "ui/grid_storage.h"

TEST_CASE("grid_tracks_changed_rows_and_wide_glyphs", "[unit][text_grid]") {
    grid_storage grid(point(8, 2), point(4, 2));
    for (auto& row : grid.line) { row.touched = false; }
    grid.print(point(-1, 0), "ignored");
    CHECK_FALSE(grid.draw);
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
