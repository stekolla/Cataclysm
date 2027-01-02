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

#if defined(__EMSCRIPTEN__)
#    include "action.h"
#    include "avatar.h"
#    include "cached_options.h"
#    include "cata_tiles.h"
#    include "cata_utility.h"
#    include "game.h"
#    include "input.h"
#    include "loading_ui.h"
#    include "options.h"
#    include "options_helpers.h"
#    include "output.h"
#    include "sdl_wrappers.h"
#    include "sdltiles.h"
#    include "tileset_loading.h"
#    include "ui/grid_overlay.h"
#    include "ui_manager.h"
#    include "vehicle/vehicle.h"
#    include "vehicle/vehicle_preview.h"

#    include <algorithm>
#    include <array>
#    include <vector>

namespace {
template <typename F> void with_grid_renderer(F run) {
    const auto restore_screen = restore_on_out_of_scope(game_ui::screen);
    const auto restore_options = restore_on_out_of_scope(get_options());
    const auto restore_timeout = on_out_of_scope([timeout = inp_mngr.get_timeout()] {
        inp_mngr.set_timeout(timeout);
    });
    const auto close_screen = on_out_of_scope([] { game_ui::shutdown(); });
    game_ui::initialize();
    clear_sdl_display_buffer();
    run();
}
auto grid_pixels(const text_grid& panel) {
    const auto area = get_window_dimensions(panel);
    const SDL_Rect
        rect{area.window_pos_pixel.x, area.window_pos_pixel.y, area.window_size_pixel.x,
             area.window_size_pixel.y};
    const SDL_Surface_Ptr surface(SDL_RenderReadPixels(get_sdl_renderer().get(), &rect));
    REQUIRE(surface);
    const auto* start = static_cast<const Uint8*>(surface->pixels);
    return std::vector<Uint8>(start, start + surface->pitch * surface->h);
}

auto sample_pixel(int x = 0) {
    const SDL_Rect pixel{x, 0, 1, 1};
    const SDL_Surface_Ptr surface(SDL_RenderReadPixels(get_sdl_renderer().get(), &pixel));
    REQUIRE(surface);
    std::array<Uint8, 3> rgb{};
    Uint8 alpha = 0;
    REQUIRE(SDL_ReadSurfacePixel(surface.get(), 0, 0, &rgb[0], &rgb[1], &rgb[2], &alpha));
    return rgb;
}
} // namespace

TEST_CASE("grid_frame_update_preserves_child_rows", "[wasm][text_grid]") {
    with_grid_renderer([] {
        const text_grid frame(point_zero, point(4, 3));
        const text_grid header(point_zero, point(4, 1));
        frame.clear();
        frame.present();
        const auto background = sample_pixel();
        const auto color = nc_color::from_color_pair_index(9);
        header.print(point_zero, color, " ");
        header.present();
        const auto foreground = sample_pixel();
        CHECK(foreground != background);
        frame.print(point(0, 2), color, " ");
        frame.present();
        CHECK(sample_pixel() == foreground);
        frame.clear();
        frame.present();
        CHECK(sample_pixel() == background);
    });
}

TEST_CASE("grid_overlays_clip_and_restore_blank_cells", "[wasm][text_grid]") {
    with_grid_renderer([] {
        auto* renderer = get_sdl_renderer().get();
        const text_grid frame(point_zero, point(3, 1));
        frame.clear();
        frame.present();
        const auto background = sample_pixel();
        const int width = get_sdl_font_size().x;
        REQUIRE_FALSE(SDL_RenderClipEnabled(renderer));
        {
            const grid_overlay outer(point_zero, point(2, 1));
            REQUIRE(outer);
            {
                const grid_overlay excluded(point(2, 0), point(1, 1));
                CHECK_FALSE(excluded);
            }
            {
                const grid_overlay inner(point_east, point(2, 1));
                REQUIRE(inner);
                REQUIRE(SDL_SetRenderDrawColor(renderer, 255, 0, 255, 255));
                REQUIRE(SDL_RenderFillRect(renderer, nullptr));
            }
            SDL_Rect clip{};
            REQUIRE(SDL_GetRenderClipRect(renderer, &clip));
            CHECK(clip.x == 0);
            CHECK(clip.w == 2 * width);
        }
        CHECK_FALSE(SDL_RenderClipEnabled(renderer));
        CHECK(sample_pixel() == background);
        CHECK(sample_pixel(width) != background);
        CHECK(sample_pixel(2 * width) == background);
        frame.clear();
        frame.present();
        CHECK(sample_pixel(width) == background);
    });
}

TEST_CASE("local_map_color_overlay_stops_at_a_partial_tile", "[wasm][text_grid]") {
    with_grid_renderer([] {
        tileset_loading::load_pair(tileset_loading::load_mode::world);
        const auto restore_origin = restore_on_out_of_scope(g->terrain_origin);
        const auto restore_center = restore_on_out_of_scope(g->ter_view_p);
        const auto restore_width = restore_on_out_of_scope(TERRAIN_WINDOW_TERM_WIDTH);
        const auto restore_height = restore_on_out_of_scope(TERRAIN_WINDOW_TERM_HEIGHT);
        const auto restore_x = restore_on_out_of_scope(POSX);
        const auto restore_y = restore_on_out_of_scope(POSY);
        POSX = 0;
        POSY = 0;
        g->terrain_origin = point_zero;
        g->ter_view_p = get_avatar().bub_pos();
        TERRAIN_WINDOW_TERM_WIDTH = 1;
        TERRAIN_WINDOW_TERM_HEIGHT = 1;
        const int edge = get_sdl_font_size().x;
        REQUIRE(tilecontext->get_tile_width() > edge);
        // The debug color block covers a full tile even when the viewport ends mid-tile.
        draw_local_map();
        const auto terrain = sample_pixel();
        const auto sidebar = sample_pixel(edge);
        g->display_toggle_overlay(ACTION_DISPLAY_TRANSPARENCY);
        const auto restore_overlay = on_out_of_scope([] {
            g->display_toggle_overlay(ACTION_DISPLAY_TRANSPARENCY);
        });
        draw_local_map();
        CHECK(sample_pixel() != terrain);
        CHECK(sample_pixel(edge) == sidebar);
    });
}

TEST_CASE("loading_image_can_be_covered_before_the_splash_closes", "[wasm][text_grid]") {
    with_grid_renderer([] {
        const auto restore_test_mode = restore_on_out_of_scope(test_mode);
        test_mode = false;
        const override_option images("LOADING_SCREEN_IMAGES", "true");
        auto& screen = game_ui::screen;
        screen.clear();
        screen.present();
        const auto blank = grid_pixels(screen);

        // Supply a bundled test texture without relying on world-specific image selection.
        loading_image_selection_state selection;
        selection.lookup_attempted = true;
        selection.paths = {"tests/data/tilesets/orthographic/tile.png"};
        const loading_image_splash splash(selection);
        ui_manager::redraw();
        REQUIRE_FALSE(std::ranges::equal(grid_pixels(screen), blank));
        screen.clear();
        screen.present();
        CHECK(std::ranges::equal(grid_pixels(screen), blank));
    });
}

TEST_CASE("vehicle_preview_clears_when_the_grid_repaints", "[wasm][text_grid]") {
    with_grid_renderer([] {
        tileset_loading::load_pair(tileset_loading::load_mode::world);
        const text_grid panel(point_zero, point(16, 8));
        panel.clear();
        panel.present();
        const auto blank = grid_pixels(panel);
        const vehicle bike(vproto_id("bicycle"), 0, 0);
        const vehicle_preview preview{bike, tripoint_mnt_veh::zero()};
        const auto width = tilecontext->get_tile_width();
        const auto height = tilecontext->get_tile_height();
        const auto ratio = tilecontext->get_tile_ratiox();
        tilecontext->display_vehicle(preview, panel, 32);
        CHECK(tilecontext->get_tile_width() == width);
        CHECK(tilecontext->get_tile_height() == height);
        CHECK(tilecontext->get_tile_ratiox() == ratio);
        REQUIRE_FALSE(std::ranges::equal(grid_pixels(panel), blank));
        panel.clear();
        panel.present();
        CHECK(std::ranges::equal(grid_pixels(panel), blank));
    });
}
#endif
