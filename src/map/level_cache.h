#pragma once

#include "cata_dynamic_bitset.h"
#include "coordinates.h"
#include "lightmap.h"
#include "shadowcasting.h"

#include <cstdint>
#include <list>
#include <map>
#include <set>
#include <utility>
#include <vector>

class vehicle;

struct level_cache {
    // Zeros all relevant values.
    // Default constructor creates a zero-sized cache used as a null sentinel only.
    level_cache();
    // Normal constructor: mx = SEEX * mapsize, my = SEEY * mapsize.
    explicit level_cache(int mx, int my);
    level_cache(const level_cache& other) = default;
    auto operator=(const level_cache& other) -> level_cache& = default;

    // Runtime dimensions for this cache.
    // cache_x = SEEX * mapsize, cache_y = SEEY * mapsize, cache_mapsize = mapsize.
    int cache_x = 0;
    int cache_y = 0;
    int cache_mapsize = 0;

    /// Flat index for tile-coordinate arrays: vec[x * cache_y + y].
    /// Uses the runtime cache_y stride (= SEEY * mapsize) so that all
    /// vector accesses correctly reflect the actual loaded-area dimensions.
    auto idx(int x, int y) const -> int { return x * cache_y + y; }
    // Flat index for submap-coordinate bitsets: bitset[sx * cache_mapsize + sy]
    auto bidx(int sx, int sy) const -> int { return sx * cache_mapsize + sy; }
    /// True if the tile-coordinate point_bub_ms & is within this cache's rendered area.
    auto inbounds(const point_bub_ms& p) const -> bool {
        return p.x() >= 0 && p.x() < cache_x && p.y() >= 0 && p.y() < cache_y;
    }

    // ---- per-submap dirty bitsets (size: cache_mapsize²) ----
    cata_dynamic_bitset transparency_cache_dirty;
    cata_dynamic_bitset outside_cache_dirty;
    cata_dynamic_bitset floor_cache_dirty;
    // FIX ABSORPTION AND WALL CACHE CALLS
    // absorption_cache_dirty is for tile sound absorption checking/rebuild purposes.
    // Should be set for a tile position if the tile in question changes significantly, or if a tile
    // feature that affects sound propagation is added/removed.
    cata_dynamic_bitset absorption_cache_dirty;
    cata_dynamic_bitset sound_wall_cache_dirty;

    bool seen_cache_dirty = false;
    // Set by map mutations and dynamic light-state changes; cleared after
    // generate_lightmap completes for this level.
    bool lightmap_dirty = true;
    // True when CPU lm contains current lighting for the whole level. SDL GPU
    // lighting may keep resident GPU lm current while leaving this false.
    bool lm_cpu_cache_valid = false;
    // Incremented whenever CPU lm contents are invalidated before a rebuild.
    uint64_t lm_cpu_cache_generation = 0;
    // Per-level visibility dirtiness. The map-level aggregate flag is the source
    // of truth for gameplay consumers that need completed player visibility.
    bool visibility_cache_dirty = true;
    // Set by build_floor_cache; true when at least one tile has a floor.
    bool has_any_floor = true;
    bool has_any_vehicle_floor = false;
    bool suspension_cache_initialized = false;
    bool suspension_cache_dirty = false;
    // Vehicle floor cache dirty: set when vehicle below moves
    bool vehicle_floor_cache_dirty = false;
    // Vehicle cache dirty: set when vehicle here moves
    bool vehicle_caches_dirty = false;
    std::list<point_abs_ms> suspension_cache;

    // ---- 12 tile-coordinate arrays (size: cache_x * cache_y) ----
    // All indexed as: vec[x * cache_y + y]  (X-outer layout, matching old C-array
    // [MAPSIZE_X][MAPSIZE_Y])
    std::vector<float> lm;
    std::vector<float> sm;
    // To prevent redundant ray casting into neighbors: precalculate bulk light source positions.
    // This is only valid for the duration of generate_lightmap
    std::vector<float> light_source_buffer;
    std::vector<float> colored_light_source_buffer;
    std::vector<uint32_t> light_source_color_buffer;
    // Source tiles touched in light_source_buffer.
    std::vector<point_bub_ms> light_source_points;

    // True when the tile has sky access via the 3×3 overhang rule (top-down floor cascade).
    // False means fully enclosed — protected from rain, wind, weather effects.
    std::vector<char> outside_cache;

    // True when at least one tile within 3×3 above has overhead coverage (floor or sheltered
    // tile at z+1).  Distinct from outside_cache: a tile can be outside yet sheltered (overhang).
    std::vector<char> sheltered_cache;

    // true when vehicle below has "ROOF" or "OPAQUE" part, furniture below has "SUN_ROOF_ABOVE"
    //      or terrain doesn't have "NO_FLOOR" flag
    // false otherwise
    // i.e. non-zero == has floor
    // Stored as char (not bool) for contiguous storage; non-zero means true.
    std::vector<char> floor_cache;

    // Subset of floor_cache: entries contributed by vehicle ROOF or OPAQUE parts only
    // (set by vehicle_caching_internal_above).  Used to exclude vehicle-derived floors
    // from floor_crossing_blocked and to stamp a fixed roof-shadow pass.
    // Stored as char for contiguous storage; non-zero means true.
    std::vector<char> vehicle_floor_cache;

    // stores cached transparency of the tiles
    // units: "transparency" (see LIGHT_TRANSPARENCY_OPEN_AIR)
    std::vector<float> transparency_cache;

    // true when light entering a tile diagonally is blocked by the walls of a turned vehicle. The
    // direction is the direction that the light must be travelling. check the nw value of x+1, y+1
    // to find the se value of a tile and the ne of x-1, y+1 for sw
    std::vector<diagonal_blocks> vehicle_obscured_cache;

    // same as above but for obstruction rather than light
    std::vector<diagonal_blocks> vehicle_obstructed_cache;

    // stores "visibility" of the tiles to the player
    // values range from 1 (fully visible to player) to 0 (not visible)
    std::vector<float> seen_cache;

    // same as `seen_cache` (same units) but contains values for cameras and mirrors
    // effective "visibility_cache" is calculated as "max(seen_cache, camera_cache)"
    std::vector<float> camera_cache;

    // stores resulting apparent brightness to player, calculated by map::apparent_light_at
    std::vector<lit_level> visibility_cache;

    std::vector<uint32_t> colored_light_cache;
    bool colored_light_cache_active = false;

    // per-tile map-memory seen bitset (size: cache_x * cache_y), indexed [x + y * cache_x]
    cata_dynamic_bitset map_memory_seen_cache;
    std::vector<tripoint_bub_ms> map_memory_seen_cache_dirty_points;
    bool map_memory_seen_cache_dirty_all = true;

    bool veh_in_active_range = false;
    std::vector<bool> veh_exists_at;
    std::map<tripoint_bub_ms, std::pair<vehicle*, int>> veh_cached_parts;
    std::set<vehicle*> vehicle_list;
    std::set<vehicle*> zone_vehicles;

    // stores cached sound absorption amounts of tiles
    // In 100ths of decibels
    // This is in level_cache instead of sound cache as this is a function of terrain,
    // and we dont want to regenerate this for every single sound.
    std::vector<short> absorption_cache;
    // sound_wall_cache is set alongside the absorption cache, and is used during the process for
    // floodfilling sounds.
    std::vector<bool> sound_wall_cache;
};
