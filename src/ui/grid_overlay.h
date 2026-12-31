#pragma once

#if defined(TILES)
#    include "point.h"
#    include "sdl_wrappers.h"

class text_grid;

/// Clip direct SDL drawing to a grid region. Check the scope before drawing:
/// a parent clip can exclude the entire region. On exit the previous clip is
/// restored and the next grid presentation repaints the covered cells.
class [[nodiscard]] grid_overlay {
public:
    grid_overlay(point origin, point size);
    explicit grid_overlay(const text_grid& grid);
    /// For full-screen images drawn in physical display-buffer pixels.
    static grid_overlay full_display();
    grid_overlay(const grid_overlay&) = delete;
    grid_overlay& operator=(const grid_overlay&) = delete;
    ~grid_overlay();
    explicit operator bool() const { return active; }

private:
    grid_overlay(point origin, point size, SDL_Rect bounds);
    point origin;
    point size;
    SDL_Rect previous{};
    bool clipped = false;
    bool active = false;
};
#endif
