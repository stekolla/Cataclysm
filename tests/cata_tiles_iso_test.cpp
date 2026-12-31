#if defined(TILES)

#    include "avatar.h"
#    include "cata_tiles.h"
#    include "cata_utility.h"
#    include "catch/catch.hpp"
#    include "game_ui.h"
#    include "map/map.h"
#    include "map_memory.h"
#    include "options.h"
#    include "options_helpers.h"
#    include "output.h"
#    include "overlay_ordering.h"
#    include "sdl_geometry.h"
#    include "sdl_wrappers.h"
#    include "sdltiles.h"
#    include "tile_helpers.h"
#    include "tileset_loading.h"
#    include "ui/map_viewport.h"

#    include <array>
#    include <map>
#    include <memory>
#    include <vector>

TEST_CASE("map_viewport_picks_relative_to_scaled_sidebar", "[tiles][wasm]") {
    map_viewport view{point(80, 16), point(320, 192), point(32, 32), point(5, 3), 2, false};
    const point center(480, 224);
    CHECK(view.offset_at(center) == point_zero);
    CHECK(view.offset_at(point(160, 32)) == point(-5, -3));
    CHECK_FALSE(view.offset_at(point(159, 32)));
    CHECK_FALSE(view.offset_at(point(800, 32)));
    CHECK_FALSE(view.offset_at(point(160, 416)));
    CHECK(view.offset_at(point(799, 415)) == point(4, 2));
    view.isometric = true;
    CHECK(view.offset_at(center) == point_zero);
    CHECK(view.offset_at(center + point(32, -16)) == point_east);
    CHECK(view.offset_at(center + point(32, 16)) == point_south);
    view.tile = point(64, 64);
    CHECK(view.offset_at(center + point(64, -32)) == point_east);
    view.tile = point_zero;
    CHECK_FALSE(view.offset_at(center));
}

// Checks that each tile context keeps the projection of its own tileset.
// Loads HitButton_iso into the map context, then ASCIITiles (ortho) into a separate
// overmap context, as OVERMAP_TILES does. Moving one tile east must still move the
// iso context's screen position right by half and up by a quarter tile width,
// and the input projection must still follow the map context.
TEST_CASE("iso_tile_context_keeps_iso_after_ortho_context_loads", "[tiles][iso][wasm]") {
    tile_context_fixture fixture(/*alias_overmap_context=*/true);
    if (!fixture.valid()) {
        WARN("skipped: this environment cannot set up a headless tile context");
        return;
    }
    const std::vector<mod_id> no_mods;
    auto& map_tiles = *tilecontext;
    map_tiles.load_tileset(
        "HitButton_iso", no_mods, /*precheck=*/false, /*force=*/true,
        /*pump_events=*/false);
    GeometryRenderer_Ptr geometry = std::make_unique<DefaultGeometryRenderer>();
    auto overmap_tiles = cata_tiles(get_sdl_renderer(), geometry);
    overmap_tiles.load_tileset(
        "ASCIITiles", no_mods, /*precheck=*/false, /*force=*/true,
        /*pump_events=*/false);

    CHECK(game_ui::isometric_map());
    const auto origin = map_tiles.player_to_screen(point_bub_ms(0, 0));
    const auto east = map_tiles.player_to_screen(point_bub_ms(1, 0));
    CHECK(east.x - origin.x == map_tiles.get_tile_width() / 2);
    CHECK(east.y - origin.y == -map_tiles.get_tile_width() / 4);

    const auto ortho_origin = overmap_tiles.player_to_screen(point_bub_ms(0, 0));
    const auto ortho_east = overmap_tiles.player_to_screen(point_bub_ms(1, 0));
    CHECK(ortho_east.x - ortho_origin.x == overmap_tiles.get_tile_width());
    CHECK(ortho_east.y == ortho_origin.y);
}

#    if defined(__EMSCRIPTEN__)
TEST_CASE("legacy_memory_has_a_distinct_tile_marker", "[tiles][wasm]") {
    tile_context_fixture fixture(/*alias_overmap_context=*/true);
    REQUIRE(fixture.valid());
    auto& you = get_avatar();
    // Place one cell outside the bubble so no live terrain can supply an image.
    const tripoint_bub_ms target(-2, -2, you.bub_pos().z());
    const auto pos = bub_to_abs(target);
    const bool was_enabled = you.should_show_map_memory();
    const auto cleanup = on_out_of_scope([&]() {
        you.clear_memorized_tile(pos);
        if (you.should_show_map_memory() != was_enabled) { you.toggle_map_memory(); }
    });
    you.clear_memorized_tile(pos);
    if (!was_enabled) { you.toggle_map_memory(); }
    const int width = tilecontext->get_tile_width();
    const int height = tilecontext->get_tile_height();
    const auto sample = [&]() {
        std::multimap<point, formatted_text> strings;
        color_block_overlay_container blocks;
        tilecontext->draw(point_zero, target + point(POSX, POSY), width, height, strings, blocks);
        const SDL_Rect pixel{width / 2, height / 2, 1, 1};
        const SDL_Surface_Ptr surface(SDL_RenderReadPixels(get_sdl_renderer().get(), &pixel));
        REQUIRE(surface);
        std::array<Uint8, 3> rgb{};
        Uint8 alpha = 0;
        REQUIRE(SDL_ReadSurfacePixel(surface.get(), 0, 0, &rgb[0], &rgb[1], &rgb[2], &alpha));
        return rgb;
    };
    const auto unseen = sample();
    you.memorize_symbol(pos, '#');
    const auto marker = sample();
    CHECK(marker != unseen);
    you.memorize_symbol(pos, '.');
    CHECK(sample() == marker);
    you.toggle_map_memory();
    CHECK(sample() == unseen);
    CHECK(you.memory_at(pos) == map_memory_kind::legacy_symbol);
}

TEST_CASE("tileset_pair_recovers_at_startup_and_rolls_back_a_failed_reload", "[tiles][wasm]") {
    using namespace tileset_loading;
    const auto restore_order = restore_on_out_of_scope(tileset_mutation_overlay_ordering);
    const auto restore_sets = restore_on_out_of_scope(TILESETS);
    tile_context_fixture fixture(/*alias_overmap_context=*/true);
    REQUIRE(fixture.valid());
    const override_option local("TILES", "HitButton_iso");
    const override_option overmap("OVERMAP_TILES", local_default_id);
    const override_option force("FORCE_TILESET_RELOAD", "false");
    REQUIRE(get_option<std::string>("TILES") == "HitButton_iso");
    // Use the small test atlas for the default and simulate a missing selection.
    TILESETS.at(local_default_id) = TILESETS.at("ASCIITiles");
    TILESETS.erase("HitButton_iso");
    load_pair(load_mode::precheck);
    CHECK(get_option<std::string>("TILES") == local_default_id);
    CHECK(tilecontext == overmap_tilecontext);
    load_pair(load_mode::world);
    CHECK(tilecontext->current_tileset()->get_tileset_id() == local_default_id);

    const auto previous = tilecontext;
    get_options().get_option("TILES").setValue("ASCIITiles");
    load_pair(load_mode::change);
    CHECK(tilecontext != overmap_tilecontext);
    CHECK(overmap_tilecontext == previous);

    const auto working = tilecontext;
    TILESETS.erase(local_default_id);
    CHECK_THROWS_AS(load_pair(load_mode::reload), std::runtime_error);
    CHECK(tilecontext == working);
    CHECK(overmap_tilecontext == previous);
}

/// Load both browser defaults and the previous selection through a real SDL tile context.
TEST_CASE("browser_default_tileset_loads", "[tiles][wasm]") {
    tile_context_fixture fixture(/*alias_overmap_context=*/true);
    REQUIRE(fixture.valid());
    const auto no_mods = std::vector<mod_id>();
    for (const auto* id : {"cataclysm_dusk", "cataclysm_dusk_overmap", "UNDEAD_PEOPLE_BASE"}) {
        CAPTURE(id);
        tilecontext->load_tileset(
            id, no_mods, /*precheck=*/false, /*force=*/true,
            /*pump_events=*/false);
        REQUIRE(tilecontext->current_tileset());
        CHECK(tilecontext->current_tileset()->get_tileset_id() == id);
        CHECK(tilecontext->get_tile_width() > 0);
        CHECK(tilecontext->get_tile_height() > 0);
    }

    SECTION("missing world art resolves to one drawable marker") {
        const auto missing = tilecontext->tile_type_search(
            {"cataclysm_test_missing", C_ITEM, "AMMO", 0, 0});
        const auto note = tilecontext->tile_type_search({"x", C_OVERMAP_NOTE, "", 0, 0});
        REQUIRE(missing);
        REQUIRE(note);
        CHECK(note->tt == missing->tt);
        CHECK(note->found_id == missing->found_id);
        CHECK_FALSE(tilecontext->find_tile_looks_like("cataclysm_test_missing", C_ITEM));
        const auto* sprite = missing->tt->sprite.fg.pick(0);
        const auto* mask = missing->tt->masks.tint.fg.pick(0);
        REQUIRE(sprite);
        REQUIRE(mask);
        REQUIRE(sprite->size() == 1);
        REQUIRE(mask->size() == 1);
        const auto* set = tilecontext->current_tileset();
        const auto texture =
            set->get_or_default(sprite->front(), mask->front(), tileset_fx_type::none);
        REQUIRE(texture.tex);
        const auto [width, height] = texture.tex->dimension();
        CHECK(width == set->get_tile_width());
        CHECK(height == set->get_tile_height());
    }
}
#    endif

#endif // TILES
