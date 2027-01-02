#pragma once

#include "point.h"
#include "ui/grid_paint.h"

#include <string>
#include <utility>
#include <vector>

namespace game_ui {
enum base_color : short;
} // namespace game_ui

// A wide glyph uses an empty string in its second cell.
struct text_cell {
    std::string ch = " ";
    game_ui::base_color FG{};
    game_ui::base_color BG{};
    game_ui::grid_paint paint{};

    text_cell() = default;
    explicit text_cell(std::string glyph): ch(std::move(glyph)) {}
    bool operator==(const text_cell&) const = default;
};

struct text_row {
    bool touched = true;
    std::vector<text_cell> chars;
};

struct grid_storage {
    point pos;
    int width;
    int height;
    game_ui::base_color FG = static_cast<game_ui::base_color>(8);
    game_ui::base_color BG{};
    game_ui::grid_paint paint{};
    point cursor = point_zero;
    std::vector<text_row> line;

    grid_storage(point origin, point size)
        : pos(origin),
          width(size.x),
          height(size.y),
          line(height) {
        for (auto& row : line) { row.chars.resize(width); }
    }
    void print(point at, const std::string& text);
    void clear() {
        for (auto& row : line) {
            row.chars.assign(width, text_cell{});
            row.touched = true;
        }
        cursor = point_zero;
    }
};
