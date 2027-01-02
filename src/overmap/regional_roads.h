#pragma once

#include "point.h"
#include "road_network.h"

#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace regional_roads {

struct settlement {
    point position;
    int size;
};

struct ground {
    int construction_cost;
    bool allows_turns;
};

struct route {
    point first;
    point last;
    road_network::road_class kind;
    bool shortcut;
    std::vector<point> path;
};

struct area {
    point min;
    point max;

    auto contains(point p) const -> bool;
};

struct settings {
    unsigned seed;
    int city_size;
    int city_spacing;
    point overmap_size;
};

struct planning_work {
    int coarse_searches = 0;
    int coarse_expansions = 0;
    int exact_searches = 0;
    int exact_expansions = 0;
    int failed_refinements = 0;
    int detour_searches = 0;
    int detour_expansions = 0;
    int fallback_queries = 0;
    double coarse_ms = 0;
    double exact_ms = 0;
    double detour_ms = 0;
    double shortcut_ms = 0;
    double fallback_ms = 0;
    double lock_wait_ms = 0;
};

// Repair an overmap-local segment; the caller supplies the permitted corridor and step costs.
auto repair_path(
    point first, point last, point arrival, const std::function<int(point, point, bool)>& cost,
    int* expansions) -> std::vector<point>;

auto share_parallel_path(
    std::span<const point> planned, point arrival, const std::function<bool(point, point)>& linked,
    const std::function<int(point, point, bool)>& cost, int* expansions) -> std::vector<point>;

// All coordinates are absolute OMTs. Queries may use any lossless spatial index.
class planner {
public:
    using settlements = std::function<std::vector<settlement>(area)>;
    using terrain = std::function<ground(point)>;

    planner(settings config, settlements towns, terrain surface, terrain coarse_surface = {});
    ~planner();
    auto settlements_in(area bounds) -> std::vector<settlement>;
    auto routes_in(area bounds, planning_work* work = nullptr) -> std::vector<const route*>;
    // Estimated OMT paths for site scoring, not routes to construct.
    auto backbone_routes_in(area bounds) -> std::vector<const route*>;

private:
    class implementation;
    std::unique_ptr<implementation> state;
};

} // namespace regional_roads
