#pragma once

namespace tileset_loading {

inline constexpr char local_default_id[] = "cataclysm_dusk";
inline constexpr char overmap_default_id[] = "cataclysm_dusk_overmap";

enum class load_mode { precheck, world, change, reload };

/// Publish both contexts together. Startup and world loading can retry the bundled
/// default. Interactive changes throw on failure and retain the previous contexts.
void load_pair(load_mode mode);
void report_loaded_tilesets();

/// Starts decoding the images of the tilesets in use (TILES and OVERMAP_TILES) on worker
/// threads, except a tileset that is loaded already. The tileset picks the decoded images up when
/// it loads.
auto decode_images_ahead() -> void;
/// Drops the images decoded ahead that no tileset picked up.
auto discard_images_decoded_ahead() -> void;
/// Load while mapgen workers are busy. Report coverage after data finalization.
auto load_for_active_world() -> void;

} // namespace tileset_loading
