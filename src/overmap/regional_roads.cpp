#include "regional_roads.h"

#include "overmap_generation_plan.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <numbers>
#include <optional>
#include <queue>
#include <span>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace regional_roads {
namespace {

using road_network::road_class;
constexpr auto directions = std::array{point_north, point_east, point_south, point_west};
constexpr int no_direction = 4;
constexpr int coarse_step = 4;
constexpr auto coarse_grid = point{coarse_step, coarse_step};
constexpr int max_ribbon_width = 3;

class planning_timer {
public:
    explicit planning_timer(double* elapsed)
        : elapsed(elapsed),
          started(
              elapsed ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{}) {
    }
    ~planning_timer() {
        if (elapsed) {
            *elapsed +=
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - started)
                    .count();
        }
    }

private:
    double* elapsed;
    std::chrono::steady_clock::time_point started;
};

auto distance_squared(point a, point b) -> std::int64_t {
    const auto dx = static_cast<std::int64_t>(a.x) - b.x;
    const auto dy = static_cast<std::int64_t>(a.y) - b.y;
    return dx * dx + dy * dy;
}

auto length(point a, point b) -> int { return std::abs(a.x - b.x) + std::abs(a.y - b.y); }

auto floor_multiple(int v, int step) -> int {
    const auto rem = v % step;
    return v - rem - (rem < 0 ? step : 0);
}

auto align(point p, point step) -> point {
    return {floor_multiple(p.x, step.x), floor_multiple(p.y, step.y)};
}

auto pad(area bounds, int radius) -> area {
    const auto offset = point{radius, radius};
    return {bounds.min - offset, bounds.max + offset};
}

auto box_between(point a, point b) -> area {
    return {{std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}};
}

auto path_bounds(std::span<const point> path) -> area {
    auto bounds = area{path.front(), path.front()};
    for (const auto p : path) {
        bounds.min = {std::min(p.x, bounds.min.x), std::min(p.y, bounds.min.y)};
        bounds.max = {std::max(p.x, bounds.max.x), std::max(p.y, bounds.max.y)};
    }
    return bounds;
}

auto coarse_ribbon(std::span<const point> path, int width) -> std::unordered_set<point> {
    auto cells = std::unordered_set<point>();
    for (const auto p : path) {
        for (int y = -width; y <= width; ++y) {
            for (int x = -width; x <= width; ++x) { cells.insert(p + coarse_step * point{x, y}); }
        }
    }
    return cells;
}

auto box_gap(area a, area b) -> int {
    return std::max({0, a.min.x - b.max.x, b.min.x - a.max.x})
         + std::max({0, a.min.y - b.max.y, b.min.y - a.max.y});
}

struct travel_window {
    area box;
    int slack = 0;

    auto contains(point p) const -> bool { return box_gap(box, {p, p}) <= slack; }
    auto bounds() const -> area { return pad(box, slack); }
};

template <typename Apply>
void each_neighbor(std::span<const settlement> sorted, point a, int radius, const Apply& apply) {
    const auto coordinate_x = [](const settlement& town) { return town.position.x; };
    const auto first = std::ranges::lower_bound(sorted, a.x - radius, {}, coordinate_x);
    const auto last = std::ranges::upper_bound(sorted, a.x + radius, {}, coordinate_x);
    for (auto it = first; it != last; ++it) {
        if (const auto b = it->position;
            a != b && distance_squared(a, b) <= std::int64_t{radius} * radius) {
            apply(b);
        }
    }
}

struct endpoints {
    point a;
    point b;
    auto operator<(const endpoints& other) const -> bool {
        return std::tie(a, b) < std::tie(other.a, other.b);
    }
};

auto between(point a, point b) -> endpoints {
    if (b < a) { std::swap(a, b); }
    return {a, b};
}

auto can_intersect(travel_window window, endpoints pair) -> bool {
    return box_gap(window.box, box_between(pair.a, pair.b))
        <= window.slack + length(pair.a, pair.b) / 2;
}

struct step {
    point p;
    int dir;
    bool bent = false;
    auto operator==(const step&) const -> bool = default;
    auto operator<(const step& other) const -> bool {
        return std::tie(p, dir, bent) < std::tie(other.p, other.dir, other.bent);
    }
};

struct step_hash {
    auto operator()(const step& s) const -> std::size_t {
        return std::hash<point>{}(s.p) ^ (std::size_t{0x9e3779b9} * (2 * s.dir + s.bent));
    }
};

struct visit {
    int cost = std::numeric_limits<int>::max();
    step previous{};
};

// The score is cumulative construction cost; arrival direction is part of the state.
template <bool TrackBends = false, typename Cost>
auto find_path(
    point a, point b, int stride, Cost cost, int* expansions,
    int limit = std::numeric_limits<int>::max(), int step_cost = 1, int arrival = no_direction,
    std::optional<area> grid = std::nullopt, int turn_cost = 0) -> std::vector<point> {
    using entry = std::tuple<int, int, step>;
    auto pending = std::priority_queue<entry, std::vector<entry>, std::greater<entry>>();
    auto visited = std::unordered_map<step, visit, step_hash>();
    // Coarse corridors already bound the search. Index their grid directly without changing
    // costs, queue order, or the tie-break for reaching a state.
    const int width = grid ? (grid->max.x - grid->min.x) / stride + 1 : 0;
    const int height = grid ? (grid->max.y - grid->min.y) / stride + 1 : 0;
    constexpr int directions_per_cell = TrackBends ? 2 * no_direction + 1 : no_direction + 1;
    const auto cells = std::size_t{directions_per_cell} * width * height;
    constexpr std::size_t max_dense_states = 262144;
    auto dense = std::vector<visit>(cells <= max_dense_states ? cells : 0);
    const auto state = [&](step s) -> visit& {
        if (dense.empty()) { return visited[s]; }
        assert(grid->contains(s.p));
        const point local = s.p - grid->min;
        const auto tile = local.y / stride * width + local.x / stride;
        const int heading = TrackBends ? 2 * s.dir + s.bent : s.dir;
        return dense[tile * directions_per_cell + heading];
    };
    const auto start = step{a, arrival};
    state(start) = {0, start};
    pending.emplace(length(a, b) / stride * step_cost, 0, start);
    while (!pending.empty()) {
        const auto [estimate, negative_score, current] = pending.top();
        pending.pop();
        if (estimate > limit) { break; }
        const int score = -negative_score;
        if (state(current).cost != score) { continue; }
        if (expansions) { ++*expansions; }
        if (current.p == b) {
            auto path = std::vector<point>();
            for (auto node = current;; node = state(node).previous) {
                path.push_back(node.p);
                if (node == start) { break; }
            }
            std::ranges::reverse(path);
            return path;
        }
        for (int dir = 0; dir < no_direction; ++dir) {
            if (current.dir != no_direction && (dir + 2) % no_direction == current.dir) {
                continue;
            }
            const auto next =
                step{current.p + directions[dir] * stride, dir,
                     TrackBends && current.dir != no_direction && current.dir != dir};
            const auto weight = cost(current, next);
            if (weight < 0) { continue; }
            const int total = score + weight;
            auto& previous = state(next);
            if (previous.cost <= total) { continue; }
            previous = {total, current};
            // Each outstanding axis requires travel in its target direction. At most
            // one of those directions can continue the current heading without a turn.
            const auto delta = b - next.p;
            const int turns =
                (delta.x != 0) + (delta.y != 0)
                - (delta.x * directions[dir].x + delta.y * directions[dir].y > 0);
            const int remaining = length(next.p, b) / stride * step_cost + turns * turn_cost;
            if (total + remaining <= limit) { pending.emplace(total + remaining, -total, next); }
        }
    }
    return {};
}

auto heading(point delta) -> int {
    return static_cast<int>(std::ranges::find(directions, delta) - directions.begin());
}

auto opposite(int dir) -> int { return (dir + 2) % no_direction; }

class road_links {
public:
    void add(const route& line, travel_window window) {
        for (std::size_t i = 1; i < line.path.size(); ++i) {
            const auto a = line.path[i - 1];
            const auto b = line.path[i];
            if (!window.contains(a) && !window.contains(b)) { continue; }
            const auto dir = heading(b - a);
            links[a] |= 1 << dir;
            links[b] |= 1 << opposite(dir);
        }
    }

    auto at(point p) const -> unsigned {
        const auto found = links.find(p);
        return found == links.end() ? 0 : found->second;
    }

    auto empty() const -> bool { return links.empty(); }

    auto linked(point p, int dir) const -> bool { return at(p) & (1 << dir); }

    auto extra_cost(step from, step to) const -> int {
        const auto delta = directions[to.dir];
        const auto side = point{-delta.y, delta.x};
        for (const auto offset : {side, -side, 2 * side, -2 * side}) {
            if (linked(from.p + offset, to.dir)) { return 12; }
        }
        const auto near_junction = [&](point p) {
            return at(p) != 0 && std::popcount(at(p)) < 3
                && std::ranges::any_of(
                       directions,
                       [&](point dir) {
                           return std::popcount(at(p + dir)) >= 3
                               || std::popcount(at(p + 2 * dir)) >= 3;
                       });
        };
        return near_junction(from.p) || near_junction(to.p) ? 18 : 0;
    }

private:
    std::unordered_map<point, std::uint8_t> links;
};

} // namespace

auto area::contains(point p) const -> bool {
    return min.x <= p.x && p.x <= max.x && min.y <= p.y && p.y <= max.y;
}

auto repair_path(
    point first, point last, point arrival, const std::function<int(point, point, bool)>& cost,
    int* expansions) -> std::vector<point> {
    return find_path(
        first, last, 1,
        [&](step from, step to) {
            return cost(from.p, to.p, from.dir != no_direction && from.dir != to.dir);
        },
        expansions, std::numeric_limits<int>::max(), 1, heading(arrival));
}

auto share_parallel_path(
    std::span<const point> planned, point arrival, const std::function<bool(point, point)>& linked,
    const std::function<int(point, point, bool)>& cost, int* expansions) -> std::vector<point> {
    const auto parallel_steps = [&](std::span<const point> path) {
        constexpr int minimum_run = 3;
        auto runs = std::array<int, 2>{};
        auto previous = point{};
        int total = 0;
        for (std::size_t i = 1; i < path.size(); ++i) {
            const auto a = path[i - 1];
            const auto b = path[i];
            const auto dir = b - a;
            const bool reused = linked(a, b);
            if (dir != previous || reused) { runs = {}; }
            previous = dir;
            if (reused) { continue; }
            const auto side = point{-dir.y, dir.x};
            for (std::size_t s = 0; s < runs.size(); ++s) {
                const auto offset = s == 0 ? side : -side;
                if (!linked(a + offset, b + offset)) {
                    runs[s] = 0;
                    continue;
                }
                if (++runs[s] == minimum_run) {
                    total += minimum_run;
                } else if (runs[s] > minimum_run) {
                    ++total;
                }
            }
        }
        return total;
    };
    const int original_parallel = parallel_steps(planned);
    if (original_parallel == 0) { return {}; }

    auto ribbon = std::unordered_set<point>();
    for (const auto p : planned) {
        ribbon.insert(p);
        for (const auto dir : directions) { ribbon.insert(p + dir); }
    }
    auto shared = repair_path(
        planned.front(), planned.back(), arrival,
        [&](point a, point b, bool turn) {
            if (!ribbon.contains(b)) { return -1; }
            const int base = cost(a, b, turn);
            return base < 0 ? -1 : base + (linked(a, b) ? 0 : 4);
        },
        expansions);
    // Allow one lateral step onto the shared road and one back off, not a detour.
    if (shared.empty() || shared.size() > planned.size() + 2
        || parallel_steps(shared) >= original_parallel) {
        return {};
    }
    const auto reused_steps = [&](std::span<const point> path) {
        int steps = 0;
        for (std::size_t i = 1; i < path.size(); ++i) { steps += linked(path[i - 1], path[i]); }
        return steps;
    };
    if (std::ssize(shared) - reused_steps(shared) >= std::ssize(planned) - reused_steps(planned)) {
        return {};
    }
    return shared;
}

class planner::implementation {
public:
    implementation(settings config, settlements towns, terrain surface, terrain coarse_surface)
        : config(config),
          towns(std::move(towns)),
          surface(std::move(surface)),
          coarse_surface(coarse_surface ? std::move(coarse_surface) : this->surface) {
        if (config.city_size <= 0) { return; }
        const double density =
            overmap_generation::settlement_density(config.city_size, config.city_spacing);
        const int hub_reference = overmap_generation::settlement_sizes(config.city_size)[1].last;
        const double hub_fraction = overmap_generation::
            settlement_expected(config.city_size, [&](int size) { return size >= hub_reference; });
        const double catchment = 1 / std::sqrt(density * hub_fraction);
        hub_range_squared = catchment * catchment;
        local_range = static_cast<int>(
            std::ceil(std::sqrt(4 * std::log(20.0) / (std::numbers::pi * density))));
    }

    auto settlements_in(area bounds) -> std::vector<settlement> {
        const auto lock = std::scoped_lock(mutex);
        return towns(bounds);
    }

    auto backbone_routes_in(area bounds) -> std::vector<const route*> {
        const auto lock = std::scoped_lock(mutex);
        if (local_range <= 0) { return {}; }
        const auto [cached, inserted] = backbone_areas.try_emplace(
            std::pair{bounds.min, bounds.max});
        if (inserted) {
            // Site scoring is deliberately cheap. These sketches are never used to
            // establish access, reuse pavement, or compare travel on the backbone.
            const auto search = travel_window{bounds, 2 * coarse_step};
            each_pair(search, local_range, [&](endpoints pair) {
                if (!preferred(pair)) { return; }
                const auto& coarse = coarse_corridor(pair, nullptr);
                if (coarse.empty()) { return; }
                const auto [it, fresh] =
                    estimates.try_emplace(pair, route{pair.a, pair.b, kind(pair), false, {}});
                auto& line = it->second;
                if (fresh) {
                    point at = pair.a;
                    line.path.push_back(at);
                    const auto append = [&](point to) {
                        while (at.x != to.x) {
                            at.x += at.x < to.x ? 1 : -1;
                            line.path.push_back(at);
                        }
                        while (at.y != to.y) {
                            at.y += at.y < to.y ? 1 : -1;
                            line.path.push_back(at);
                        }
                    };
                    for (auto p : coarse) { append(p); }
                    append(pair.b);
                }
                if (intersects(line, {bounds})) { cached->second.push_back(&line); }
            });
        }
        return cached->second;
    }

    auto routes_in(area bounds, planning_work* work) -> std::vector<const route*> {
        const auto started =
            work ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        const auto lock = std::scoped_lock(mutex);
        if (work) {
            work->lock_wait_ms =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - started)
                    .count();
        }
        if (local_range <= 0) { return {}; }
        const auto [cached, inserted] = route_areas.try_emplace(std::pair{bounds.min, bounds.max});
        if (!inserted) { return cached->second; }
        auto& result = cached->second;
        backbone_in({bounds}, work, [&](const route& line) { result.push_back(&line); });
        {
            const auto timer = planning_timer(work ? &work->shortcut_ms : nullptr);
            each_pair({bounds}, local_range, [&](endpoints pair) {
                if (preferred(pair) || !geometric_edge(pair, true)
                    || !could_refine_into(coarse_corridor(pair, work), {bounds})
                    || fallback(pair.a, work) == pair.b || fallback(pair.b, work) == pair.a) {
                    return;
                }
                if (const auto* line = shortcut(pair, work); line && intersects(*line, {bounds})) {
                    result.push_back(line);
                }
            });
        }
        std::ranges::sort(result, [](const route* a, const route* b) {
            return std::tuple{a->shortcut, a->kind != road_class::arterial, a->first, a->last}
                 < std::tuple{b->shortcut, b->kind != road_class::arterial, b->first, b->last};
        });
        return result;
    }

private:
    settings config;
    settlements towns;
    terrain surface;
    terrain coarse_surface;
    std::mutex mutex;
    double hub_range_squared = 0;
    int local_range = 0;
    std::map<point, bool> hubs;
    std::map<endpoints, bool> preferred_edges;
    std::map<point, std::optional<point>> fallback_neighbors;
    std::map<endpoints, std::vector<point>> coarse_corridors;
    std::map<endpoints, route> estimates;
    std::map<endpoints, std::optional<route>> corridors;
    std::map<endpoints, std::optional<route>> shortcuts;
    std::map<std::pair<point, point>, std::vector<const route*>> route_areas;
    std::map<std::pair<point, point>, std::vector<const route*>> backbone_areas;
    std::unordered_map<point, int> coarse_ground;

    static auto discovery_margin(int radius) -> int {
        // Each axis can extend D1/2 beyond the endpoints' box. For an endpoint separation
        // of at most radius, 1.5*|dx| + 0.5*|dy| <= sqrt(2.5)*radius, and likewise for y.
        return static_cast<int>(std::ceil(std::sqrt(2.5) * radius));
    }

    auto hub(point p) -> bool {
        const auto [entry, inserted] = hubs.try_emplace(p);
        if (!inserted) { return entry->second; }
        const auto rank = [&](const settlement& s) {
            return std::tuple{
                s.size, overmap_generation::sample(config.seed, {s.position.x, s.position.y}),
                s.position};
        };
        const auto reach = static_cast<int>(std::ceil(std::sqrt(hub_range_squared)));
        const auto sites = towns(pad({p, p}, reach));
        const auto town = std::ranges::find(sites, p, &settlement::position);
        assert(town != sites.end());
        const auto score = rank(*town);
        entry->second = std::ranges::none_of(sites, [&](const settlement& other) {
            return distance_squared(p, other.position) <= hub_range_squared && rank(other) > score;
        });
        return entry->second;
    }

    auto nearby(area bounds) -> std::vector<settlement> {
        auto sites = towns(bounds);
        std::ranges::sort(sites, std::less{}, &settlement::position);
        return sites;
    }

    template <typename Apply> void each_pair(travel_window window, int radius, const Apply& apply) {
        const auto sites = nearby(pad(window.bounds(), discovery_margin(radius)));
        for (const auto& town : sites) {
            each_neighbor(sites, town.position, radius, [&](point b) {
                if (!(town.position < b)) { return; }
                const auto pair = endpoints{town.position, b};
                if (can_intersect(window, pair)) { apply(pair); }
            });
        }
    }

    auto geometric_edge(endpoints pair, bool gabriel) -> bool {
        const auto squared = distance_squared(pair.a, pair.b);
        const auto reach = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(squared))));
        const auto box = box_between(pair.a, pair.b);
        const auto span = point{reach, reach};
        const auto sites = towns({box.max - span, box.min + span});
        return std::ranges::none_of(sites, [&](const settlement& town) {
            if (town.position == pair.a || town.position == pair.b) { return false; }
            const auto a = distance_squared(pair.a, town.position);
            const auto b = distance_squared(pair.b, town.position);
            return (gabriel ? a + b : std::max(a, b)) < squared;
        });
    }

    auto preferred(endpoints pair) -> bool {
        const auto [at, inserted] = preferred_edges.try_emplace(pair);
        if (inserted) {
            at->second =
                distance_squared(pair.a, pair.b) <= std::int64_t{local_range} * local_range
                && geometric_edge(pair, false);
        }
        return at->second;
    }

    auto kind(endpoints pair) -> road_class {
        // Promote the backbone spokes serving regional hubs instead of laying
        // a second set of hub-to-hub roads over the settlement network.
        return preferred(pair) && (hub(pair.a) || hub(pair.b))
                 ? road_class::arterial
                 : road_class::collector;
    }

    auto coarse_cost(point p) -> int {
        const auto [at, inserted] = coarse_ground.try_emplace(p, -1);
        if (!inserted) { return at->second; }
        const auto center = coarse_surface(p + point{coarse_step / 2, coarse_step / 2});
        if (center.construction_cost >= 0) { return at->second = center.construction_cost; }
        // Only an entirely blocked cell is conclusive. Look for narrower passages.
        for (int y = 0; y < coarse_step; ++y) {
            for (int x = 0; x < coarse_step; ++x) {
                const auto cost = coarse_surface(p + point{x, y}).construction_cost;
                if (cost >= 0) { return at->second = 20 + cost; }
            }
        }
        return at->second;
    }

    auto exact_cost(step from, step to, bool& allows_turns) -> int {
        const auto a = surface(from.p);
        const auto b = surface(to.p);
        if (a.construction_cost < 0 || b.construction_cost < 0) { return -1; }
        allows_turns = a.allows_turns;
        const auto base_a = align(from.p, config.overmap_size);
        const auto base_b = align(to.p, config.overmap_size);
        const auto edge_allowed = [&](point p, point base, ground tile) {
            const auto local = p - base;
            const bool x_edge = local.x == 0 || local.x == config.overmap_size.x - 1;
            const bool y_edge = local.y == 0 || local.y == config.overmap_size.y - 1;
            if (!x_edge && !y_edge) { return true; }
            // The connection builder needs aligned, dry approaches on both sides of a seam.
            return tile.allows_turns && !(x_edge && y_edge)
                && (x_edge ? directions[to.dir].x != 0 : directions[to.dir].y != 0);
        };
        if (!edge_allowed(from.p, base_a, a) || !edge_allowed(to.p, base_b, b)) { return -1; }
        if (base_a != base_b) {
            const auto delta = directions[to.dir];
            for (const auto p : {from.p - delta, to.p + delta}) {
                const auto approach = surface(p);
                if (approach.construction_cost < 0 || !approach.allows_turns) { return -1; }
            }
        }
        return b.construction_cost;
    }

    auto coarse_corridor(endpoints pair, planning_work* work) -> const std::vector<point>& {
        const auto [at, inserted] = coarse_corridors.try_emplace(pair);
        if (!inserted) { return at->second; }
        const auto timer = planning_timer(work ? &work->coarse_ms : nullptr);
        const bool arterial = kind(pair) == road_class::arterial;
        const auto can_leave = [&](point p) {
            return coarse_surface(p).construction_cost >= 0
                && std::ranges::any_of(directions, [&](point dir) {
                       return coarse_surface(p + dir).construction_cost >= 0;
                   });
        };
        if (!can_leave(pair.a) || !can_leave(pair.b)) { return at->second; }
        const auto direct = length(pair.a, pair.b);
        const auto envelope = pad(box_between(pair.a, pair.b), direct / 2 + 2 * coarse_step);
        if (work) { ++work->coarse_searches; }
        at->second = find_path(
            align(pair.a, coarse_grid), align(pair.b, coarse_grid), coarse_step,
            [&](step from, step to) {
                if (length(pair.a, to.p) + length(to.p, pair.b) > 2 * direct + 2 * coarse_step) {
                    return -1;
                }
                const int ground_cost = coarse_cost(to.p);
                if (ground_cost < 0) { return -1; }
                const int turn =
                    from.dir != no_direction && from.dir != to.dir ? (arterial ? 16 : 9) : 0;
                return 24 + ground_cost + turn;
            },
            work ? &work->coarse_expansions : nullptr, std::numeric_limits<int>::max(), 24,
            no_direction, area{align(envelope.min, coarse_grid), align(envelope.max, coarse_grid)},
            arterial ? 16 : 9);
        return at->second;
    }

    auto refine(endpoints pair, road_class kind, const road_links& roads, planning_work* work)
        -> std::vector<point> {
        const auto& coarse = coarse_corridor(pair, work);
        if (coarse.empty()) { return {}; }
        const auto timer = planning_timer(work ? &work->exact_ms : nullptr);
        const auto direct = length(pair.a, pair.b);
        const int turn_cost = kind == road_class::arterial ? 40 : 24;
        constexpr int new_step = 24;
        constexpr int shared_step = 18;
        auto coarse_bounds = path_bounds(coarse);
        coarse_bounds.max += coarse_grid - point{1, 1};
        const auto search = [&](const road_links& reference, area bounds, const auto& ribbon) {
            if (work) { ++work->exact_searches; }
            // Arrivals with different headings share the same directed construction
            // cost. Cache only within this ribbon and reference network. Turn legality
            // and the consecutive bend penalty still depend on the arrival state.
            struct edge_costs {
                std::array<int, 4> weight = {-2, -2, -2, -2};
                bool allows_turns = false;
            };
            const auto size = bounds.max - bounds.min + point{1, 1};
            const auto count = static_cast<std::size_t>(size.x) * size.y;
            auto cache = std::vector<edge_costs>(count <= 32768 ? count : 0);
            const auto construction = [&](step from, step to, bool& allows_turns) {
                if (length(pair.a, to.p) + length(to.p, pair.b) > 2 * direct
                    || !ribbon.contains(align(to.p, coarse_grid))) {
                    return -1;
                }
                const int ground = exact_cost(from, to, allows_turns);
                if (ground < 0) { return -1; }
                if (reference.empty()) { return new_step + ground; }
                if (reference.linked(from.p, to.dir)) { return shared_step; }
                return new_step + ground + reference.extra_cost(from, to);
            };
            return find_path<true>(
                pair.a, pair.b, 1,
                [&](step from, step to) {
                    edge_costs scratch;
                    const auto p = from.p - bounds.min;
                    auto& edges = cache.empty() ? scratch : cache[p.y * size.x + p.x];
                    auto& weight = edges.weight[to.dir];
                    if (weight == -2) { weight = construction(from, to, edges.allows_turns); }
                    if (weight < 0 || (to.bent && !edges.allows_turns)) { return -1; }
                    return weight + (to.bent ? turn_cost + (from.bent ? 20 : 0) : 0);
                },
                work ? &work->exact_expansions : nullptr, std::numeric_limits<int>::max(),
                reference.empty() ? new_step : shared_step, no_direction, bounds, turn_cost);
        };
        for (int width : {1, max_ribbon_width}) {
            const auto ribbon = coarse_ribbon(coarse, width);
            const auto bounds = pad(coarse_bounds, width * coarse_step);
            auto path = search(roads, bounds, ribbon);
            if (path.empty()) { continue; }
            const int coarse_length = (static_cast<int>(coarse.size()) - 1) * coarse_step;
            if (!roads.empty()
                && static_cast<int>(path.size()) - 1 > std::max(direct, coarse_length) + 4) {
                auto unshared = search({}, bounds, ribbon);
                if (!unshared.empty()
                    && path.size()
                           > unshared.size() + std::max<std::size_t>(4, unshared.size() / 5)) {
                    return unshared;
                }
            }
            return path;
        }
        if (work) { ++work->failed_refinements; }
        return {};
    }

    static auto intersects(const route& line, travel_window window) -> bool {
        return std::ranges::any_of(line.path, [&](point p) { return window.contains(p); });
    }

    static auto could_refine_into(const std::vector<point>& coarse, travel_window window) -> bool {
        constexpr int radius = max_ribbon_width * coarse_step;
        constexpr auto low = point{radius, radius};
        constexpr auto high = low + coarse_grid - point{1, 1};
        return std::ranges::any_of(coarse, [&](point p) {
            return box_gap(window.box, {p - low, p + high}) <= window.slack;
        });
    }

    void mark_preferred_access(endpoints pair) {
        if (preferred(pair)) {
            fallback_neighbors.try_emplace(pair.a);
            fallback_neighbors.try_emplace(pair.b);
        }
    }

    auto cached_corridor(
        endpoints pair, road_class type, const road_links& roads, planning_work* work)
        -> const route* {
        const auto [at, inserted] = corridors.try_emplace(pair);
        if (inserted) {
            auto path = refine(pair, type, roads, work);
            if (!path.empty()) {
                at->second = route{pair.a, pair.b, type, false, std::move(path)};
                mark_preferred_access(pair);
            }
        }
        return at->second ? &*at->second : nullptr;
    }

    auto corridor(endpoints pair, planning_work* work) -> const route* {
        if (const auto at = corridors.find(pair); at != corridors.end()) {
            return at->second ? &*at->second : nullptr;
        }
        const auto type = kind(pair);
        auto roads = road_links();
        const auto& coarse = coarse_corridor(pair, work);
        if (type == road_class::collector && !coarse.empty()) {
            const auto window = travel_window{path_bounds(coarse), 3 * coarse_step};
            const auto nearby_cells = coarse_ribbon(coarse, 2);
            // Only nearby frozen arterial routes are references for collectors. The
            // coarse screening is independent of which overmaps were requested earlier.
            each_pair(window, local_range, [&](endpoints edge) {
                if (kind(edge) == road_class::arterial
                    && std::ranges::any_of(coarse_corridor(edge, work), [&](point p) {
                           return nearby_cells.contains(p);
                       })) {
                    if (const auto* line = cached_corridor(edge, road_class::arterial, {}, work)) {
                        roads.add(*line, window);
                    }
                }
            });
        }
        return cached_corridor(pair, type, roads, work);
    }

    auto feasible(endpoints pair, planning_work* work) -> bool {
        if (const auto at = corridors.find(pair); at != corridors.end()) {
            return bool(at->second);
        }
        if (kind(pair) == road_class::arterial) {
            return cached_corridor(pair, road_class::arterial, {}, work) != nullptr;
        }
        // Arterial reuse changes costs, not which terrain steps are legal. Resolve
        // off-window access without planning its reference arteries unless we need its path.
        if (refine(pair, road_class::collector, {}, work).empty()) {
            corridors.try_emplace(pair);
            return false;
        }
        mark_preferred_access(pair);
        return true;
    }

    auto fallback(point a, planning_work* work) -> std::optional<point> {
        if (const auto entry = fallback_neighbors.find(a); entry != fallback_neighbors.end()) {
            return entry->second;
        }
        const auto timer = planning_timer(work ? &work->fallback_ms : nullptr);
        if (work) { ++work->fallback_queries; }
        const int radius = 2 * local_range;
        auto sites = towns(pad({a, a}, radius));
        std::erase_if(sites, [&](const settlement& town) {
            return town.position == a
                || distance_squared(a, town.position) > std::int64_t{radius} * radius;
        });
        std::ranges::sort(sites, {}, [&](const settlement& town) {
            return std::pair{distance_squared(a, town.position), town.position};
        });
        for (const auto& town : sites) {
            const auto pair = between(a, town.position);
            if (preferred(pair) && feasible(pair, work)) { return std::nullopt; }
        }
        for (const auto& town : sites) {
            if (feasible(between(a, town.position), work)) {
                return fallback_neighbors.try_emplace(a, town.position).first->second;
            }
        }
        fallback_neighbors.try_emplace(a);
        return std::nullopt;
    }

    template <typename Apply>
    void backbone_in(travel_window window, planning_work* work, const Apply& apply) {
        const auto add = [&](endpoints pair) {
            if (!could_refine_into(coarse_corridor(pair, work), window)) { return; }
            if (const auto* line = corridor(pair, work); line && intersects(*line, window)) {
                apply(*line);
            }
        };
        each_pair(window, local_range, [&](endpoints pair) {
            if (preferred(pair)) { add(pair); }
        });
        each_pair(window, 2 * local_range, [&](endpoints pair) {
            const auto might_choose = [&](point a, point b) {
                const auto found = fallback_neighbors.find(a);
                return found == fallback_neighbors.end() || found->second == b;
            };
            if ((!might_choose(pair.a, pair.b) && !might_choose(pair.b, pair.a))
                || preferred(pair)) {
                return;
            }
            if (const auto at = coarse_corridors.find(pair);
                at != coarse_corridors.end() && !could_refine_into(at->second, window)) {
                return;
            }
            if (fallback(pair.a, work) == pair.b || fallback(pair.b, work) == pair.a) { add(pair); }
        });
    }

    auto backbone_links(travel_window window, planning_work* work) -> road_links {
        auto roads = road_links();
        backbone_in(window, work, [&](const route& line) { roads.add(line, window); });
        return roads;
    }

    auto shortcut(endpoints pair, planning_work* work) -> const route* {
        const auto [at, inserted] = shortcuts.try_emplace(pair);
        if (!inserted) { return at->second ? &*at->second : nullptr; }
        const int direct = length(pair.a, pair.b);
        const auto box = box_between(pair.a, pair.b);
        const auto short_enough = [&](const road_links& roads, int limit) {
            const auto timer = planning_timer(work ? &work->detour_ms : nullptr);
            if (work) { ++work->detour_searches; }
            const auto trip = find_path(
                pair.a, pair.b, 1,
                [&](step from, step to) {
                    if (!roads.linked(from.p, to.dir)) { return -1; }
                    const bool turn = from.dir != no_direction && from.dir != to.dir;
                    return turn && !surface(from.p).allows_turns ? -1 : 1;
                },
                work ? &work->detour_expansions : nullptr, limit);
            return !trip.empty();
        };
        // A feasible backbone trip within this lower bound beats any refined shortcut.
        const int lower_limit = std::max(3 * direct / 2, direct + 4);
        if (short_enough(backbone_links({box, (lower_limit - direct) / 2}, work), lower_limit)) {
            return nullptr;
        }
        auto roads = backbone_links({box, direct / 2 + 2}, work);
        auto path = refine(pair, road_class::collector, roads, work);
        if (path.empty()) { return nullptr; }
        const int travel = static_cast<int>(path.size()) - 1;
        int pavement = 0;
        for (std::size_t i = 1; i < path.size(); ++i) {
            pavement += !roads.linked(path[i - 1], heading(path[i] - path[i - 1]));
        }
        if (pavement == 0) { return nullptr; }
        // A short missing link can save a long trip. Apply the same detour
        // tolerance even when most of the candidate already has pavement.
        const int limit = std::max(3 * travel / 2, travel + 4);
        const int slack = (limit - direct) / 2;
        if (limit > lower_limit) {
            if (slack > direct / 2 + 2) { roads = backbone_links({box, slack}, work); }
            if (short_enough(roads, limit)) { return nullptr; }
        }
        at->second = route{pair.a, pair.b, road_class::collector, true, std::move(path)};
        return &*at->second;
    }
};

planner::planner(settings config, settlements towns, terrain surface, terrain coarse_surface)
    : state(std::make_unique<implementation>(
          config, std::move(towns), std::move(surface), std::move(coarse_surface))) {}

planner::~planner() = default;

auto planner::settlements_in(area bounds) -> std::vector<settlement> {
    return state->settlements_in(bounds);
}

auto planner::routes_in(area bounds, planning_work* work) -> std::vector<const route*> {
    return state->routes_in(bounds, work);
}

auto planner::backbone_routes_in(area bounds) -> std::vector<const route*> {
    return state->backbone_routes_in(bounds);
}

} // namespace regional_roads
