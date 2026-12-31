#if defined(TILES)

#    include "cached_options.h"
#    include "cata_tiles.h"
#    include "cata_utility.h"
#    include "catch/catch.hpp"
#    include "sdl_geometry.h"
#    include "sdl_wrappers.h"
#    include "sdltiles.h"
#    include "tile_helpers.h"

#    include <memory>
#    include <vector>

// Checks that each tile context keeps the projection of its own tileset.
// Loads HitButton_iso into the map context, then ASCIITiles (ortho) into a separate
// overmap context, as OVERMAP_TILES does. Moving one tile east must still move the
// iso context's screen position right by half and up by a quarter tile width,
// and the global tile_iso must still follow the map context.
TEST_CASE("iso_tile_context_keeps_iso_after_ortho_context_loads", "[tiles][iso][wasm]") {
    tile_context_fixture fixture(/*alias_overmap_context=*/true);
    if (!fixture.valid()) {
        WARN("skipped: this environment cannot set up a headless tile context");
        return;
    }
    const auto saved_tile_iso = tile_iso;
    const on_out_of_scope restore_tile_iso([&] { tile_iso = saved_tile_iso; });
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

    CHECK(tile_iso);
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
/// The browser must load the complete bundled desktop tileset, not just its metadata.
/// Load it through a real SDL tile context to catch missing sprites or texture errors.
TEST_CASE("browser_default_tileset_loads", "[tiles][wasm]") {
    const auto saved_tile_iso = tile_iso;
    const on_out_of_scope restore_tile_iso([&] { tile_iso = saved_tile_iso; });
    tile_context_fixture fixture(/*alias_overmap_context=*/true);
    REQUIRE(fixture.valid());
    const auto no_mods = std::vector<mod_id>();
    tilecontext->load_tileset(
        "UNDEAD_PEOPLE_BASE", no_mods, /*precheck=*/false, /*force=*/true,
        /*pump_events=*/false);
    REQUIRE(tilecontext->current_tileset());
    CHECK(tilecontext->current_tileset()->get_tileset_id() == "UNDEAD_PEOPLE_BASE");
    CHECK(tilecontext->get_tile_width() > 0);
    CHECK(tilecontext->get_tile_height() > 0);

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
