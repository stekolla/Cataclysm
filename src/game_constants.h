#pragma once

// Maximum configurable reality bubble size.
// The REALITY_BUBBLE_SIZE option is capped to this value.
static constexpr int REALITY_BUBBLE_SIZE_MAX = 16;

// MAPSIZE is the number of submaps in each direction.
// Formula: 2 * REALITY_BUBBLE_SIZE_MAX + 3
static constexpr int MAPSIZE = 2 * REALITY_BUBBLE_SIZE_MAX + 3;
static constexpr int HALF_MAPSIZE = static_cast<int>(MAPSIZE / 2);

// SEEX/SEEY define the size of a nonant, or grid.
// All map segments will need to be at least this wide.
static constexpr int SEEX = 12;
static constexpr int SEEY = SEEX;

static constexpr int MAPSIZE_X = SEEX * MAPSIZE;
static constexpr int MAPSIZE_Y = SEEY * MAPSIZE;

static constexpr int HALF_MAPSIZE_X = SEEX * HALF_MAPSIZE;
static constexpr int HALF_MAPSIZE_Y = SEEY * HALF_MAPSIZE;

static constexpr int MAX_VIEW_DISTANCE = SEEX * HALF_MAPSIZE;

/**
 * Size of the overmap. This is the number of overmap terrain tiles per dimension in one overmap,
 * it's just like SEEX/SEEY for submaps.
 */
static constexpr int OMAPX = 180;
static constexpr int OMAPY = OMAPX;

// Size of a square unit of terrain saved to a directory.
static constexpr int SEG_SIZE = 32;

// Size of a square unit of tile memory saved in a single file, in mm_submaps.
static constexpr int MM_REG_SIZE = 8;

// Number of z-levels below 0 (not including 0).
static constexpr int OVERMAP_DEPTH = 10;
// Number of z-levels above 0 (not including 0).
static constexpr int OVERMAP_HEIGHT = 10;
// Total number of z-levels.
static constexpr int OVERMAP_LAYERS = 1 + OVERMAP_DEPTH + OVERMAP_HEIGHT;

/// Player-facing size setting (1–REALITY_BUBBLE_SIZE_MAX, default 4).
/// Represents the submap radius: how many submaps the player can see beyond the center.
extern int g_reality_bubble_size;
/// Submap radius = size+1 (half the loaded grid width; center submap is implied).
extern int g_half_mapsize;
/// Total submaps per dimension = 2*size+3.
extern int g_mapsize;
/// Tile width of the loaded area = SEEX * g_mapsize.
extern int g_mapsize_x;
/// Tile height of the loaded area = SEEY * g_mapsize.
extern int g_mapsize_y;
/// Half tile width = SEEX * g_half_mapsize.
extern int g_half_mapsize_x;
/// Half tile height = SEEY * g_half_mapsize.
extern int g_half_mapsize_y;
/// Maximum player sight range = SEEX * g_half_mapsize.
extern int g_max_view_distance;
/// Visibility threshold at max view distance for "obstructed" determination.
/// Computed as 1/exp(LIGHT_TRANSPARENCY_OPEN_AIR * g_max_view_distance).
/// Scales with bubble size so vision cutoff matches g_max_view_distance.
extern float g_visible_threshold;
