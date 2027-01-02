#pragma once

struct point;
class nc_color;
class avatar;
class Creature;
class text_grid;

namespace hybrid_hud {
inline constexpr int top_rows = 1;
inline constexpr int bottom_rows = 2;
inline constexpr int width = 30;
auto left_width() -> int;
auto right_width() -> int;
auto map_rows() -> int;
auto sidebar_width() -> int;
void draw(avatar& player);
#if defined(TILES)
struct meter {
    int columns;
    int segments;
    int value;
    int maximum;
};
void draw_meter(point origin, const meter& bar, nc_color color);
void draw_threat_icon(const Creature& subject, point origin);
void draw_map(avatar& player, const text_grid& window);
#endif
} // namespace hybrid_hud
