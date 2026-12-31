#pragma once

#include "point.h"
#include "string_formatter.h"

#include <memory>
#include <string>
#include <utility>

class nc_color;
struct grid_storage;
struct text_cell;

namespace game_ui {
enum base_color : short { black, red, green, yellow, blue, magenta, cyan, white };
void set_color_pair(short index, base_color foreground, base_color background);
} // namespace game_ui

// Copies refer to the same surface so layout and redraw callbacks can share it.
// Origin and size are measured in text cells. A zero dimension extends to the screen edge.
class text_grid {
    std::shared_ptr<grid_storage> cells;

public:
    text_grid() = default;
    text_grid(point origin, point size);
    explicit operator bool() const { return static_cast<bool>(cells); }
    bool operator==(const text_grid&) const = default;
    int width() const;
    int height() const;
    point origin() const;
    const text_cell* cell_at(point at) const;
    void print(point at, const nc_color& style, const std::string& text) const;
    point cursor() const;
    void set_cursor(point at) const;
    void set_color(const nc_color& style) const;
    void reset_color() const;
    void clear() const;
    void present() const;
    void print(point at, const std::string& text) const;
    template <typename... Args> void print(point at, const char* fmt, Args&&... args) const {
        print(at, string_format(fmt, std::forward<Args>(args)...));
    }
    void append(const std::string& text) const;
    template <typename... Args> void append(const char* fmt, Args&&... args) const {
        append(string_format(fmt, std::forward<Args>(args)...));
    }
    void put(point at, int glyph) const;
    void horizontal_line(point at, int glyph, int length) const;
    void vertical_line(point at, int glyph, int length) const;
    void border(int left, int right, int top, int bottom, int tl, int tr, int bl, int br) const;
};

namespace game_ui {
extern text_grid screen;
void initialize();
void shutdown();
} // namespace game_ui
