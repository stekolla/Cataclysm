#pragma once

#include <string>

namespace tileset_loading {

auto local_map_path() -> std::string;
auto overmap_path() -> std::string;

enum class load_mode { precheck, world, reload };

/// Publish the local and overmap Dusk contexts together after both loads succeed.
void load_pair(load_mode mode);
void report_loaded_tilesets();

/// Starts decoding the Dusk atlases on worker threads unless they are already loaded.
auto decode_images_ahead() -> void;
/// Drops the images decoded ahead that no tileset picked up.
auto discard_images_decoded_ahead() -> void;
/// Load while mapgen workers are busy. Report coverage after data finalization.
auto load_for_active_world() -> void;

} // namespace tileset_loading
