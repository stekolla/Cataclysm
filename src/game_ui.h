#pragma once

namespace game_ui {
void init_ui();
#if defined(TILES)
auto isometric_map() -> bool;
#else
constexpr auto isometric_map() -> bool { return false; }
#endif
auto invalidate_main_ui_adaptor() -> void;
} // namespace game_ui

// defined in sdltiles.cpp
void to_map_font_dim_width(int& w);
void to_map_font_dim_height(int& h);
void to_map_font_dimension(int& w, int& h);
void from_map_font_dimension(int& w, int& h);
void to_overmap_font_dimension(int& w, int& h);
void reinitialize_framebuffer(bool force_invalidate = false);
