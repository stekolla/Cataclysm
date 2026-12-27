#include "regional_roads.h"

#include "debug.h"
#include "overmap_generation_plan.h"

#include <algorithm>
#include <array>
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
#include <set>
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

enum class backbone_scope { refined_routes, coarse_trip };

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
    road_class kind;
    auto operator<(const endpoints& other) const -> bool {
        return std::tie(a, b, kind) < std::tie(other.a, other.b, other.kind);
    }
};

auto between(point a, point b, road_class kind) -> endpoints {
    if (b < a) { std::swap(a, b); }
    return {a, b, kind};
}

auto can_intersect(travel_window window, endpoints pair, int coarse_slack = 0) -> bool {
    return box_gap(window.box, box_between(pair.a, pair.b))
        <= window.slack + length(pair.a, pair.b) / 2 + coarse_slack;
}

struct step {
    point p;
    int dir;
    auto operator==(const step&) const -> bool = default;
    auto operator<(const step& other) const -> bool {
        return std::tie(p, dir) < std::tie(other.p, other.dir);
    }
};

struct step_hash {
    auto operator()(const step& s) const -> std::size_t {
        return std::hash<point>{}(s.p) ^ (std::size_t{0x9e3779b9} * s.dir);
    }
};

struct visit {
    int cost = std::numeric_limits<int>::max();
    step previous{};
};

// The score is cumulative construction cost; arrival direction is part of the state.
template <typename Cost>
auto find_path(
    point a, point b, int stride, Cost cost, int* expansions,
    int limit = std::numeric_limits<int>::max(), int step_cost = 1, int arrival = no_direction,
    std::optional<area> grid = std::nullopt) -> std::vector<point> {
    using entry = std::tuple<int, int, step>;
    auto pending = std::priority_queue<entry, std::vector<entry>, std::greater<entry>>();
    auto visited = std::unordered_map<step, visit, step_hash>();
    // Coarse corridors already bound the search. Index their grid directly without changing
    // costs, queue order, or the tie-break for reaching a state.
    const int width = grid ? (grid->max.x - grid->min.x) / stride + 1 : 0;
    const int height = grid ? (grid->max.y - grid->min.y) / stride + 1 : 0;
    constexpr int directions_per_cell = no_direction + 1;
    const auto cells = std::size_t{directions_per_cell} * width * height;
    constexpr std::size_t max_dense_states = 262144;
    auto dense = std::vector<visit>(cells <= max_dense_states ? cells : 0);
    const auto state = [&](step s) -> visit& {
        if (dense.empty()) { return visited[s]; }
        assert(grid->contains(s.p));
        const point local = s.p - grid->min;
        const auto tile = local.y / stride * width + local.x / stride;
        return dense[tile * directions_per_cell + s.dir];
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
            const auto next = step{current.p + directions[dir] * stride, dir};
            const auto weight = cost(current, next);
            if (weight < 0) { continue; }
            const int total = score + weight;
            auto& previous = state(next);
            if (previous.cost <= total) { continue; }
            previous = {total, current};
            pending.emplace(total + length(next.p, b) / stride * step_cost, -total, next);
        }
    }
    return {};
}

} // namespace

auto area::contains(point p) const -> bool {
    return min.x <= p.x && p.x <= max.x && min.y <= p.y && p.y <= max.y;
}

auto repair_path(
    point first, point last, point arrival, const std::function<int(point, point, bool)>& cost,
    int* expansions) -> std::vector<point> {
    const auto dir = std::ranges::find(directions, arrival) - directions.begin();
    return find_path(
        first, last, 1,
        [&](step from, step to) {
            return cost(from.p, to.p, from.dir != no_direction && from.dir != to.dir);
        },
        expansions, std::numeric_limits<int>::max(), 1, static_cast<int>(dir));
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
        const double disk = std::numbers::pi * hub_range_squared;
        const double hub_density = -std::expm1(-density * disk) / disk;
        const auto range = [](double rate) {
            return static_cast<int>(
                std::ceil(std::sqrt(4 * std::log(20.0) / (std::numbers::pi * rate))));
        };
        local_range = range(density);
        regional_range = range(hub_density);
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
            const auto search = travel_window{bounds, coarse_step};
            for (const auto& pair : backbone_in(search, nullptr, backbone_scope::coarse_trip)) {
                const auto [it, fresh] =
                    coarse_backbone.try_emplace(pair, route{pair.a, pair.b, pair.kind, false, {}});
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
                    for (auto p : coarse_corridor(pair, nullptr)) { append(p); }
                    append(pair.b);
                }
                if (intersects(line, bounds)) { cached->second.push_back(&line); }
            }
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
        auto selected = backbone_in({bounds}, work);
        for (const auto kind : {road_class::arterial, road_class::collector}) {
            const int radius = range(kind);
            const auto possible = nearby(pad(bounds, discovery_margin(radius)), kind);
            for (const auto& town : possible) {
                each_neighbor(possible, town.position, radius, [&](point b) {
                    if (!(town.position < b)) { return; }
                    const auto pair = between(town.position, b, kind);
                    if (!can_intersect({bounds}, pair) || selected.contains(pair)
                        || !geometric_edge(pair, true)) {
                        return;
                    }
                    const auto& direct = coarse_corridor(pair, work);
                    if (could_refine_into(direct, bounds) && !short_trip(pair, direct, work)) {
                        selected.insert(pair);
                    }
                });
            }
        }
        auto& result = cached->second;
        for (const auto& pair : selected) {
            if (const auto* line = corridor(pair, work)) {
                if (intersects(*line, bounds)) { result.push_back(line); }
            } else if (work) {
                ++work->failed_refinements;
            }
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
    int regional_range = 0;
    std::map<point, bool> hubs;
    std::map<endpoints, bool> preferred_edges;
    std::map<std::pair<point, road_class>, std::optional<point>> fallback_neighbors;
    std::map<endpoints, std::vector<point>> coarse_corridors;
    std::map<endpoints, route> coarse_backbone;
    std::map<endpoints, std::optional<route>> corridors;
    std::map<endpoints, bool> shortcut_decisions;
    std::map<std::pair<point, point>, std::vector<const route*>> route_areas;
    std::map<std::pair<point, point>, std::vector<const route*>> backbone_areas;
    std::unordered_map<point, int> coarse_ground;

    auto range(road_class kind) const -> int {
        return kind == road_class::arterial ? regional_range : local_range;
    }

    static auto discovery_margin(int radius) -> int {
        // Each axis can extend D1/2 beyond the endpoints' box. For an endpoint separation
        // of at most radius, 1.5*|dx| + 0.5*|dy| <= sqrt(2.5)*radius, and likewise for y.
        return static_cast<int>(std::ceil(std::sqrt(2.5) * radius));
    }

    auto hub(const settlement& town) -> bool {
        const auto [entry, inserted] = hubs.try_emplace(town.position);
        if (!inserted) { return entry->second; }
        const auto rank = [&](const settlement& s) {
            return std::tuple{
                s.size, overmap_generation::sample(config.seed, {s.position.x, s.position.y}),
                s.position};
        };
        const auto score = rank(town);
        const auto reach = static_cast<int>(std::ceil(std::sqrt(hub_range_squared)));
        const auto sites = towns(pad({town.position, town.position}, reach));
        entry->second = std::ranges::none_of(sites, [&](const settlement& other) {
            return distance_squared(town.position, other.position) <= hub_range_squared
                && rank(other) > score;
        });
        return entry->second;
    }

    auto nearby(area bounds, road_class kind) -> std::vector<settlement> {
        auto sites = towns(bounds);
        if (kind == road_class::arterial) {
            std::erase_if(sites, [&](const settlement& town) { return !hub(town); });
        }
        std::ranges::sort(sites, std::less{}, &settlement::position);
        return sites;
    }

    auto neighbors(point a, road_class kind, int radius) -> std::vector<point> {
        auto result = std::vector<point>();
        for (const auto& town : towns(pad({a, a}, radius))) {
            if (town.position != a
                && distance_squared(a, town.position) <= std::int64_t{radius} * radius
                && (kind != road_class::arterial || hub(town))) {
                result.push_back(town.position);
            }
        }
        return result;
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
            return (gabriel ? a + b : std::max(a, b)) < squared
                && (pair.kind != road_class::arterial || hub(town));
        });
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

    auto exact_cost(step from, step to, bool arterial) -> int {
        const auto a = surface(from.p);
        const auto b = surface(to.p);
        if (a.construction_cost < 0 || b.construction_cost < 0) { return -1; }
        const bool turn = from.dir != no_direction && from.dir != to.dir;
        if (turn && !a.allows_turns) { return -1; }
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
        return 1 + b.construction_cost + (arterial && turn ? 3 : 0);
    }

    auto coarse_corridor(endpoints pair, planning_work* work) -> const std::vector<point>& {
        const auto [at, inserted] = coarse_corridors.try_emplace(pair);
        if (!inserted) { return at->second; }
        const bool arterial = pair.kind == road_class::arterial;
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
                const int turn = arterial && from.dir != no_direction && from.dir != to.dir ? 3 : 0;
                return 1 + ground_cost + turn;
            },
            work ? &work->coarse_expansions : nullptr, std::numeric_limits<int>::max(), 1,
            no_direction, area{align(envelope.min, coarse_grid), align(envelope.max, coarse_grid)});
        return at->second;
    }

    auto corridor(endpoints pair, planning_work* work) -> const route* {
        const auto [at, inserted] = corridors.try_emplace(pair);
        if (!inserted) { return at->second ? &*at->second : nullptr; }
        const auto& coarse = coarse_corridor(pair, work);
        if (coarse.empty()) { return nullptr; }
        const auto direct = length(pair.a, pair.b);
        const bool arterial = pair.kind == road_class::arterial;
        auto ribbon = std::unordered_set<point>();
        const auto refine = [&](int width) {
            for (const auto p : coarse) {
                for (int dy = -width; dy <= width; ++dy) {
                    for (int dx = -width; dx <= width; ++dx) {
                        ribbon.insert(p + coarse_step * point{dx, dy});
                    }
                }
            }
            if (work) { ++work->exact_searches; }
            return find_path(
                pair.a, pair.b, 1,
                [&](step from, step to) {
                    if (length(pair.a, to.p) + length(to.p, pair.b) > 2 * direct
                        || !ribbon.contains(align(to.p, coarse_grid))) {
                        return -1;
                    }
                    return exact_cost(from, to, arterial);
                },
                work ? &work->exact_expansions : nullptr);
        };
        auto path = refine(1);
        if (path.empty()) {
            // Refine a wider band once without exhaustively routing the regional envelope.
            path = refine(max_ribbon_width);
        }
        if (path.empty()) {
            DebugLog(DL::Warn, DC::MapGen)
                << "Could not refine destination road " << pair.a.to_string() << " to "
                << pair.b.to_string();
            return nullptr;
        }
        at->second = route{
            pair.a, pair.b, pair.kind,
            shortcut_decisions.contains(pair) && shortcut_decisions.at(pair), std::move(path)};
        return &*at->second;
    }

    auto preferred(endpoints pair, planning_work* work) -> bool {
        const auto [at, inserted] = preferred_edges.try_emplace(pair);
        if (inserted) {
            at->second = geometric_edge(pair, false) && !coarse_corridor(pair, work).empty();
        }
        return at->second;
    }

    auto fallback(point a, road_class kind, std::vector<point> relevant, planning_work* work)
        -> std::optional<point> {
        const auto key = std::pair{a, kind};
        if (const auto at = fallback_neighbors.find(key); at != fallback_neighbors.end()) {
            return at->second;
        }
        const auto rank = [&](point b) { return std::pair{distance_squared(a, b), b}; };
        const auto r = range(kind);
        auto local = neighbors(a, kind, r);
        for (const auto b : local) {
            if (preferred(between(a, b, kind), work)) {
                fallback_neighbors.try_emplace(key);
                return std::nullopt;
            }
        }
        const auto feasible = [&](point b) {
            return !coarse_corridor(between(a, b, kind), work).empty();
        };
        std::ranges::sort(relevant, {}, rank);
        const auto candidate = std::ranges::find_if(relevant, feasible);
        if (candidate == relevant.end()) { return std::nullopt; }

        // A feasible link to this window caps the global nearest-neighbor query. If a
        // closer link goes elsewhere, it still wins, regardless of the requested window.
        const auto cutoff = rank(*candidate);
        if (cutoff.first > std::int64_t{r} * r) {
            const int reach = static_cast<int>(
                std::ceil(std::sqrt(static_cast<double>(cutoff.first))));
            local = neighbors(a, kind, reach);
        }
        std::ranges::sort(local, {}, rank);
        auto best = *candidate;
        for (const auto b : local) {
            if (rank(b) >= cutoff) { break; }
            if (feasible(b)) {
                best = b;
                break;
            }
        }
        fallback_neighbors.try_emplace(key, best);
        return best;
    }

    static auto intersects(const route& line, area bounds) -> bool {
        return std::ranges::any_of(line.path, [&](point p) { return bounds.contains(p); });
    }

    static auto could_refine_into(const std::vector<point>& coarse, area bounds) -> bool {
        const auto search = pad(bounds, (max_ribbon_width + 1) * coarse_step);
        return std::ranges::any_of(coarse, [&](point p) { return search.contains(p); });
    }

    auto backbone_in(
        travel_window window, planning_work* work,
        backbone_scope scope = backbone_scope::refined_routes) -> std::set<endpoints> {
        const auto bounds = window.bounds();
        const bool coarse_only = scope == backbone_scope::coarse_trip;
        // The starting anchor can be up to three tiles away on each axis before A* steps.
        const int coarse_slack = coarse_only ? 2 * (coarse_step - 1) : 0;
        const auto relevant = [&](endpoints pair) {
            return can_intersect(window, pair, coarse_slack);
        };
        const auto overlaps = [&](endpoints pair) {
            const auto& path = coarse_corridor(pair, work);
            return coarse_only
                     ? std::ranges::any_of(path, [&](point p) { return window.contains(p); })
                     : could_refine_into(path, bounds);
        };
        auto found = std::set<endpoints>();
        for (const auto kind : {road_class::arterial, road_class::collector}) {
            const int radius = range(kind);
            const auto local_bounds = pad(bounds, discovery_margin(radius) + coarse_slack);
            const auto outer = pad(bounds, discovery_margin(2 * radius) + coarse_slack);
            // Both endpoint-to-window legs are bounded even when the corridor crosses the
            // window far from either destination.
            const int max_gap = static_cast<int>(std::ceil(3 * std::sqrt(2.0) * radius));
            auto possible = towns(outer);
            std::erase_if(possible, [&](const settlement& town) {
                return box_gap(window.box, {town.position, town.position})
                         > window.slack + max_gap + coarse_slack
                    || (kind == road_class::arterial && !hub(town));
            });
            std::ranges::sort(possible, std::less{}, &settlement::position);
            const auto local_squared = std::int64_t{radius} * radius;
            for (const auto& town : possible) {
                const auto a = town.position;
                auto relevant_neighbors = std::vector<point>();
                const bool can_be_preferred = local_bounds.contains(a);
                const auto key = std::pair{a, kind};
                const bool needs_fallback = !fallback_neighbors.contains(key);
                if (can_be_preferred || needs_fallback) {
                    each_neighbor(possible, a, needs_fallback ? 2 * radius : radius, [&](point b) {
                        const auto pair = between(a, b, kind);
                        if (!relevant(pair)) { return; }
                        if (needs_fallback) { relevant_neighbors.push_back(b); }
                        if (can_be_preferred && a < b && distance_squared(a, b) <= local_squared
                            && preferred(pair, work)) {
                            fallback_neighbors.try_emplace(std::pair{a, kind});
                            fallback_neighbors.try_emplace(std::pair{b, kind});
                            if (overlaps(pair)) { found.insert(pair); }
                        }
                    });
                }
                const auto cached = fallback_neighbors.find(key);
                const auto b =
                    cached != fallback_neighbors.end() ? cached->second
                    : relevant_neighbors.empty()
                        ? std::nullopt
                        : fallback(a, kind, std::move(relevant_neighbors), work);
                if (b) {
                    const auto pair = between(a, *b, kind);
                    if (relevant(pair) && overlaps(pair)) { found.insert(pair); }
                }
            }
        }
        return found;
    }

    auto short_trip(endpoints pair, const std::vector<point>& direct, planning_work* work) -> bool {
        const auto [at, inserted] = shortcut_decisions.try_emplace(pair);
        if (!inserted) { return !at->second; }
        const auto a = direct.front();
        const auto b = direct.back();
        if (a == b) {
            at->second = true;
            return false;
        }
        const int correction = length(pair.a, pair.b) - length(a, b);
        const int direct_length = (static_cast<int>(direct.size()) - 1) * coarse_step + correction;
        const int limit = 3 * direct_length / 2 - correction;
        const auto window = travel_window{box_between(a, b), (limit - length(a, b)) / 2};

        // Every vertex of a trip within the budget is in this window. Discover its backbone
        // once, without letting the graph walk issue new requests for surrounding overmaps.
        auto links = std::unordered_map<point, std::uint8_t>();
        for (const auto& edge : backbone_in(window, work, backbone_scope::coarse_trip)) {
            const auto& path = coarse_corridor(edge, work);
            for (std::size_t i = 1; i < path.size(); ++i) {
                const auto from = path[i - 1];
                const auto to = path[i];
                if (!window.contains(from) || !window.contains(to)) { continue; }
                const auto dir =
                    std::ranges::find(directions, (to - from) / coarse_step) - directions.begin();
                links[from] |= 1 << dir;
                links[to] |= 1 << ((dir + 2) % no_direction);
            }
        }
        if (work) { ++work->detour_searches; }
        const auto path = find_path(
            a, b, coarse_step,
            [&](step from, step to) {
                const auto found = links.find(from.p);
                if (found == links.end() || !(found->second & (1 << to.dir))) { return -1; }
                return coarse_step;
            },
            work ? &work->detour_expansions : nullptr, limit, coarse_step);
        const bool shorter = !path.empty();
        at->second = !shorter;
        return shorter;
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
