#pragma once

#include "fluid_grid.h"
#include "overmap.h"
#include "overmap_generation_plan.h"
#include "overmap_special.h"
#include "regional_plan.h"
#include "rng.h"
#include "site_clearance.h"

namespace regional_plan {
// State carried across independent slices of the same generation pipeline.
// No global RNG, registry or cache guard survives a return to gameplay.
struct layout_state {
    std::vector<tripoint_om_omt> secondary;
    std::unordered_set<tripoint_om_omt> approaches;
    site_placement::surface_clearance clearance;
    std::vector<city> neighbors;
    size_t town_count = 0;
    std::map<overmap_special_id, std::vector<tripoint_om_omt>> access;
    citygen::occurrence_allowances allowances;
    bool destination_roads = false;
};

// Share the post-lake vegetation pass between route surveys, site surveys
// and layout jobs only while planning one world.
struct vegetation_cache {
    struct entry {
        oter_id surface[OMAPX][OMAPY];
        cata_default_random_engine draws;
    };
    std::map<point_abs_om, entry> areas;
    static inline thread_local vegetation_cache* active = nullptr;
};

using town_sites = std::vector<std::pair<point_om_omt, int>>;
using town_plan = std::map<point_abs_om, town_sites>;
auto survey_towns(const overmap_generation::inputs& inputs) -> town_plan;
auto towns_at(point_abs_om pos) -> const town_sites*;
auto rejected_origin(const overmap_special_id& site) -> std::optional<tripoint_abs_omt>;
struct area_job {
    enum class stage { terrain, network, settlements, properties, complete };
    stage phase = stage::terrain;
    overmap_generation::inputs inputs;
    std::unique_ptr<overmap> map;
    overmap_special_batch batch;
    layout_state layout;
    cata_default_random_engine draws;
    fluid_grid::connection_map fluid;
    area_job(point_abs_om pos, const overmap_generation::inputs& options);
    auto step() -> bool;
    auto placements() const -> const auto& { return map->overmap_special_placements; }
    void reserve(
        std::vector<start_reservation>& sites, bool missions, const tripoint_abs_omt& center,
        std::map<start_location_id, tripoint_abs_omt>& choices);
    void replay(const std::vector<start_reservation>& sites);
    void activate(overmap& live);
};
auto take_prepared(point_abs_om pos) -> std::unique_ptr<area_job>;
} // namespace regional_plan
