#include "road_network.h"

#include "line.h"
#include "omdata.h"
#include "overmap.h"
#include "overmap_connection.h"
#include "overmap_generation_plan.h"
#include "overmap_location.h"
#include "rural_road_routes.h"
#include "simple_pathfinding.h"
#include "utils/scoped_rng.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <list>
#include <optional>
#include <queue>
#include <ranges>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace road_network {
namespace {

const overmap_connection_id road("local_road");
const oter_type_str_id bridge_ground("bridgehead_ground");
const oter_type_str_id bridge_ramp("bridgehead_ramp");
const oter_type_str_id bridge_deck("bridge_road");
const oter_type_str_id dam_ground("damhead_ground");
const oter_type_str_id dam_ramp("damhead_ramp");
const oter_type_str_id dam_deck("dam_road");

auto ramp(const oter_id& id) -> bool {
    const auto& type = id->get_type_id();
    return type == bridge_ramp || type == dam_ramp;
}

auto ground(const oter_id& id) -> bool {
    const auto& type = id->get_type_id();
    return type == bridge_ground || type == dam_ground;
}

auto deck(const oter_id& id) -> bool {
    const auto& type = id->get_type_id();
    return type == bridge_deck || type == dam_deck;
}

auto points_toward(const overmap_connection& connection, const oter_id& id, om_direction::type dir)
    -> bool {
    if (ground(id)) { return dir == id->get_dir(); }
    if (ramp(id)) { return dir == om_direction::opposite(id->get_dir()); }
    if (deck(id)) { return om_direction::are_parallel(id->get_dir(), dir); }
    if (!connection.has(id)) { return false; }
    return id->is_rotatable()
             ? om_direction::are_parallel(id->get_dir(), dir)
             : id->has_connection(dir);
}

auto links_vertical(const oter_id& lower, const oter_id& upper) -> bool {
    const auto& first = lower->get_type_id();
    const auto& second = upper->get_type_id();
    return ((first == bridge_ground && second == bridge_ramp)
            || (first == dam_ground && second == dam_ramp))
        && lower->get_dir() == upper->get_dir();
}

template <typename Visit> void flood(const overmap& om, tripoint_om_omt start, const Visit& visit) {
    if (!is_road(om, start) || !visit(start)) { return; }
    const auto& connection = *road;
    std::vector<tripoint_om_omt> pending{start};
    for (size_t i = 0; i < pending.size(); ++i) {
        const auto p = pending[i];
        const auto id = om.ter(p);
        for (const auto dir : om_direction::all) {
            if (!points_toward(connection, id, dir)) { continue; }
            const auto q = p + om_direction::displace(dir);
            if (overmap::inbounds(q)
                && points_toward(connection, om.ter(q), om_direction::opposite(dir)) && visit(q)) {
                pending.push_back(q);
            }
        }
        const bool lower = ground(id);
        if (lower || ramp(id)) {
            const auto q = p + (lower ? tripoint_above : tripoint_below);
            if (linked(om, p, q) && visit(q)) { pending.push_back(q); }
        }
    }
}

} // namespace

auto canonical_edge(tripoint_om_omt a, tripoint_om_omt b) -> edge {
    return a < b ? edge{a, b} : edge{b, a};
}

auto is_road(const overmap& om, tripoint_om_omt p) -> bool {
    if (!overmap::inbounds(p)) { return false; }
    const auto id = om.ter(p);
    return road->has(id) || ground(id) || ramp(id) || deck(id);
}

auto linked(const overmap& om, tripoint_om_omt a, tripoint_om_omt b) -> bool {
    if (!overmap::inbounds(a) || !overmap::inbounds(b)) { return false; }
    const auto first = om.ter(a);
    const auto second = om.ter(b);
    if (a.z() != b.z()) {
        if (a.xy() != b.xy() || std::abs(a.z() - b.z()) != 1) { return false; }
        const auto lower = a.z() < b.z() ? first : second;
        const auto upper = a.z() < b.z() ? second : first;
        return links_vertical(lower, upper);
    }
    const auto& connection = *road;
    for (const auto dir : om_direction::all) {
        if (a + om_direction::displace(dir) == b) {
            return points_toward(connection, first, dir)
                && points_toward(connection, second, om_direction::opposite(dir));
        }
    }
    return false;
}

auto exits_at(const overmap& om, tripoint_om_omt p) -> bool {
    if (!overmap::inbounds(p)) { return false; }
    const auto& connection = *road;
    for (const auto dir : om_direction::all) {
        if (!overmap::inbounds(p + om_direction::displace(dir))
            && points_toward(connection, om.ter(p), dir)) {
            return true;
        }
    }
    return false;
}

auto reachable(const overmap& om, tripoint_om_omt start) -> std::set<tripoint_om_omt> {
    std::set<tripoint_om_omt> result;
    flood(om, start, [&](auto p) { return result.insert(p).second; });
    return result;
}

auto label_components(const overmap& om) -> components {
    components result;
    int next = 0;
    for (int z : {0, 1}) {
        for (int y = 0; y < OMAPY; ++y) {
            for (int x = 0; x < OMAPX; ++x) {
                const tripoint_om_omt p{x, y, z};
                if (result.contains(p) || !is_road(om, p)) { continue; }
                ++next;
                flood(om, p, [&](auto q) { return result.try_emplace(q, next).second; });
            }
        }
    }
    return result;
}

} // namespace road_network

auto road_network::rural_frontage_patch(unsigned int area_seed, point_om_omt p) -> unsigned int {
    constexpr int patch_width = 20;
    return overmap_generation::
        sample(area_seed, {(p.x() + 7) / patch_width, (p.y() + 13) / patch_width});
}

namespace {

using road_network::road_class;

auto border_side(point_om_omt p) -> int {
    if (p.y() == 0) { return 0; }
    if (p.x() == OMAPX - 1) { return 1; }
    if (p.y() == OMAPY - 1) { return 2; }
    if (p.x() == 0) { return 3; }
    return -1;
}

constexpr int route_horizon = 56;
constexpr int map_area = OMAPX * OMAPY;
constexpr int no_route = std::numeric_limits<int>::max() / 4;
constexpr int survey_interval = 4;
constexpr int remote_distance = 7;

auto tile_index(point_om_omt p) -> int { return p.y() * OMAPX + p.x(); }

auto route_sample(unsigned int seed, point_om_omt p) -> unsigned int {
    return overmap_generation::sample(seed, {p.x(), p.y()});
}

auto development_pressure(const overmap& om, int radius, int spacing) -> std::vector<double> {
    constexpr int horizon_sq = route_horizon * route_horizon;
    const auto influence = [](int radius, int d2) {
        const double r2 = static_cast<double>(radius) * radius;
        return d2 < horizon_sq ? r2 / (r2 + d2) * (1.0 - d2 / double{horizon_sq}) : 0.0;
    };
    std::vector<double> pressure(map_area, 1.0);
    if (radius > 0) {
        // A summed-area table integrates the reference kernel outside any clipped map rectangle.
        constexpr int width = 2 * route_horizon + 2;
        std::vector<double> integral(width * width);
        const auto at = [&](int x, int y) -> double& { return integral[y * width + x]; };
        for (int y = 1; y < width; ++y) {
            for (int x = 1; x < width; ++x) {
                const int dx = x - route_horizon - 1;
                const int dy = y - route_horizon - 1;
                at(x, y) = influence(radius, dx * dx + dy * dy) + at(x - 1, y) + at(x, y - 1)
                         - at(x - 1, y - 1);
            }
        }
        const double density =
            std::ldexp(1.0, -spacing) / overmap_generation::settlement_area(radius);
        const double total = at(width - 1, width - 1);
        for (int y = 0; y < OMAPY; ++y) {
            const auto top = std::max(0, route_horizon - y);
            const auto bottom = std::min(width - 1, route_horizon + OMAPY - y);
            for (int x = 0; x < OMAPX; ++x) {
                const auto left = std::max(0, route_horizon - x);
                const auto right = std::min(width - 1, route_horizon + OMAPX - x);
                const double inside =
                    at(right, bottom) - at(left, bottom) - at(right, top) + at(left, top);
                pressure[tile_index({x, y})] += density * std::max(0.0, total - inside);
            }
        }
    }
    for (const auto& town : om.cities) {
        for (int y = std::max(0, town.pos.y() - route_horizon);
             y < std::min(OMAPY, town.pos.y() + route_horizon + 1); ++y) {
            for (int x = std::max(0, town.pos.x() - route_horizon);
                 x < std::min(OMAPX, town.pos.x() + route_horizon + 1); ++x) {
                const auto d = point_om_omt{x, y} - town.pos;
                pressure[tile_index({x, y})] += influence(town.size, d.x() * d.x() + d.y() * d.y());
            }
        }
    }
    return pressure;
}

class regional_topology {
    struct distance_field {
        int source;
        std::vector<int> steps;
        int revision = 0;
    };
    std::vector<int> ids_ = std::vector<int>(2 * map_area, -1);
    std::vector<std::vector<int>> adjacency_;
    std::vector<int> edited_at_;
    std::list<distance_field> cache_;
    std::vector<tripoint_om_omt> positions_;
    std::vector<tripoint_om_omt> exits_;
    std::vector<tripoint_om_omt> settlements_;
    const overmap& om_;

    void add_node(tripoint_om_omt p) {
        auto& id = ids_[p.z() * map_area + tile_index(p.xy())];
        if (id >= 0) { return; }
        id = static_cast<int>(positions_.size());
        positions_.push_back(p);
        adjacency_.emplace_back();
        edited_at_.push_back(0);
    }

    void add_links(tripoint_om_omt p) {
        const int from = id(p);
        const auto link = [&](tripoint_om_omt q) {
            const int to = id(q);
            if (to >= 0 && !std::ranges::contains(adjacency_[from], to)
                && road_network::linked(om_, p, q)) {
                adjacency_[from].push_back(to);
                adjacency_[to].push_back(from);
            }
        };
        for (const auto dir : om_direction::all) { link(p + om_direction::displace(dir)); }
        link(p + (p.z() == 0 ? tripoint_above : tripoint_below));
    }

public:
    explicit regional_topology(const overmap& om): om_(om) {
        for (int z : {0, 1}) {
            for (int y = 0; y < OMAPY; ++y) {
                for (int x = 0; x < OMAPX; ++x) {
                    if (road_network::is_road(om, {x, y, z})) { add_node({x, y, z}); }
                }
            }
        }
        for (const auto p : positions_) { add_links(p); }
        for (const auto exit : om.connections_out.at(road_network::road)) {
            if (id(exit) >= 0 && road_network::exits_at(om, exit)) { exits_.push_back(exit); }
        }
        for (const auto& town : om.cities) {
            if (!om.is_island_town(town.pos) && id({town.pos, 0}) >= 0) {
                settlements_.emplace_back(town.pos, 0);
            }
        }
    }

    auto id(tripoint_om_omt p) const -> int {
        return p.z() >= 0 && p.z() <= 1 && overmap::inbounds(p)
                 ? ids_[p.z() * map_area + tile_index(p.xy())]
                 : -1;
    }
    auto positions() const -> std::span<const tripoint_om_omt> { return positions_; }
    auto degree(point_om_omt p) const -> int {
        return static_cast<int>(adjacency_[id({p, 0})].size()) + registered_exit(p);
    }
    auto registered_exit(point_om_omt p) const -> bool {
        return std::ranges::
            contains(om_.connections_out.at(road_network::road), tripoint_om_omt{p, 0});
    }

    auto distances(point_om_omt p, int* revision = nullptr) -> const std::vector<int>& {
        const int start = id({p, 0});
        const auto cached = std::ranges::find(cache_, start, &distance_field::source);
        if (cached != cache_.end()) {
            cache_.splice(cache_.begin(), cache_, cached);
            if (revision) { *revision = cache_.front().revision; }
            return cache_.front().steps;
        }
        // Keep repeated source queries cheap without keeping a field for every possible junction.
        constexpr std::size_t cache_capacity = 24;
        if (cache_.size() == cache_capacity) { cache_.pop_back(); }
        auto& field = cache_.emplace_front(start, std::vector<int>(positions_.size(), no_route));
        auto& steps = field.steps;
        if (start < 0) {
            if (revision) { *revision = 0; }
            return steps;
        }
        std::vector<int> pending{start};
        steps[start] = 0;
        for (std::size_t i = 0; i < pending.size(); ++i) {
            field.revision = std::max(field.revision, edited_at_[pending[i]]);
            for (const auto next : adjacency_[pending[i]]) {
                if (steps[next] == no_route) {
                    steps[next] = steps[pending[i]] + 1;
                    pending.push_back(next);
                }
            }
        }
        if (revision) { *revision = field.revision; }
        return steps;
    }

    auto distance(const std::vector<int>& steps, tripoint_om_omt p) const -> int {
        const int node = id(p);
        return node >= 0 && static_cast<std::size_t>(node) < steps.size() ? steps[node] : no_route;
    }

    auto exterior(const std::vector<int>& steps) const -> bool {
        return std::ranges::any_of(exits_, [&](auto p) { return distance(steps, p) != no_route; });
    }

    auto required_link(const std::vector<int>& a, const std::vector<int>& b) const -> bool {
        const auto has_settlement = [&](const auto& steps) {
            return std::ranges::any_of(settlements_, [&](auto p) {
                return distance(steps, p) != no_route;
            });
        };
        const bool exterior_a = exterior(a);
        const bool exterior_b = exterior(b);
        return (exterior_a && !exterior_b && has_settlement(b))
            || (exterior_b && !exterior_a && has_settlement(a));
    }

    auto existing_travel(
        point_om_omt target, const std::vector<int>& a, const std::vector<int>& b) const -> int {
        int best = distance(a, {target, 0});
        for (const auto first : exits_) {
            const auto to_border = distance(a, first);
            if (to_border >= best) { continue; }
            for (const auto second : exits_) {
                if (first == second) { continue; }
                const auto from_border = distance(b, second);
                best = std::min(
                    best, to_border + manhattan_dist(first.xy(), second.xy()) + 2 + from_border);
            }
        }
        return best;
    }

    auto travel_using(
        const pf::directed_path<point_om_omt>& path, point_om_omt destination,
        const std::vector<int>& a, const std::vector<int>& b, int best) const -> int {
        const int road_count = static_cast<int>(positions_.size());
        std::vector<int> path_index(road_count, -1);
        std::vector<int> path_ids;
        int next_id = road_count;
        for (const auto& node : path.nodes) {
            const int node_id = id({node.pos, 0});
            if (node_id >= 0) { path_index[node_id] = static_cast<int>(path_ids.size()); }
            path_ids.push_back(node_id >= 0 ? node_id : next_id++);
        }
        std::vector<int> new_index(next_id - road_count);
        for (std::size_t i = 0; i < path_ids.size(); ++i) {
            if (path_ids[i] >= road_count) {
                new_index[path_ids[i] - road_count] = static_cast<int>(i);
            }
        }
        const auto index_on_path = [&](int p) {
            return p < road_count ? path_index[p] : new_index[p - road_count];
        };
        const auto point_at = [&](int p) {
            return p < road_count ? positions_[p].xy() : path.nodes[index_on_path(p)].pos;
        };
        const auto old_distance = [](const auto& steps, int p) {
            return static_cast<std::size_t>(p) < steps.size() ? steps[p] : no_route;
        };
        std::vector<int> shortest(next_id, no_route);
        using entry = std::tuple<int, int, int>;
        std::priority_queue<entry, std::vector<entry>, std::greater<>> queue;
        const auto visit = [&](int p, int steps) {
            const int optimistic = steps + manhattan_dist(point_at(p), destination);
            if (optimistic >= best || steps >= shortest[p]) { return; }
            best = std::min(best, steps + old_distance(b, p));
            shortest[p] = steps;
            queue.emplace(optimistic, steps, p);
        };
        // Seed every entry to the proposed path with its existing travel distance. Off the
        // path, only explore distances improved by new links; unchanged travel is already known.
        for (int p : path_ids) { visit(p, old_distance(a, p)); }
        while (!queue.empty()) {
            const auto [optimistic, steps, p] = queue.top();
            queue.pop();
            if (optimistic >= best) { break; }
            if (steps != shortest[p]) { continue; }
            const int path_pos = index_on_path(p);
            if (path_pos > 0) { visit(path_ids[path_pos - 1], steps + 1); }
            if (path_pos >= 0 && static_cast<std::size_t>(path_pos + 1) < path_ids.size()) {
                visit(path_ids[path_pos + 1], steps + 1);
            }
            if (p < road_count) {
                for (const int q : adjacency_[p]) {
                    if (steps + 1 < old_distance(a, q)) { visit(q, steps + 1); }
                }
            }
        }
        return best;
    }

    void update(const pf::directed_path<point_om_omt>& path, int revision) {
        std::vector<tripoint_om_omt> affected;
        for (const auto& node : path.nodes) {
            const tripoint_om_omt p{node.pos, 0};
            add_node(p);
            affected.push_back(p);
            for (const auto dir : om_direction::all) {
                const auto q = p + om_direction::displace(dir);
                if (id(q) >= 0) { affected.push_back(q); }
            }
            add_links(p);
        }
        for (const auto p : affected) { edited_at_[id(p)] = revision; }
        cache_.remove_if([&](const auto& field) {
            return std::ranges::any_of(affected, [&](auto p) {
                return distance(field.steps, p) != no_route;
            });
        });
    }
};

struct rural_lot {
    point_om_omt center;
    std::vector<point_om_omt> frontage;
    bool served;
};

auto plan_rural_road(
    const overmap& om, const regional_topology& topology, const std::array<double, 2>& demand,
    const std::vector<bool>& blocked, unsigned int seed) -> std::vector<rural_lot> {
    int capacity =
        overmap_generation::stochastic_round(demand[0], overmap_generation::mix(seed, 1))
        + overmap_generation::stochastic_round(demand[1], overmap_generation::mix(seed, 2));
    if (!capacity) { return {}; }
    static const overmap_location_id field("field");
    static const overmap_location_id forest("forest");
    std::vector<int> distance(map_area, remote_distance);
    for (const auto p : topology.positions()) {
        if (p.z() == 0) { distance[tile_index(p.xy())] = 0; }
    }
    for (int y = 0; y < OMAPY; ++y) {
        for (int x = 0; x < OMAPX; ++x) {
            auto& at = distance[tile_index({x, y})];
            if (x > 0) { at = std::min(at, distance[tile_index({x - 1, y})] + 1); }
            if (y > 0) { at = std::min(at, distance[tile_index({x, y - 1})] + 1); }
        }
    }
    for (int y = OMAPY - 1; y >= 0; --y) {
        for (int x = OMAPX - 1; x >= 0; --x) {
            auto& at = distance[tile_index({x, y})];
            if (x + 1 < OMAPX) { at = std::min(at, distance[tile_index({x + 1, y})] + 1); }
            if (y + 1 < OMAPY) { at = std::min(at, distance[tile_index({x, y + 1})] + 1); }
        }
    }

    std::vector<point_om_omt> eligible;
    for (int y = 2 + static_cast<int>((seed >> 2) % survey_interval); y < OMAPY - 2;
         y += survey_interval) {
        for (int x = 2 + static_cast<int>(seed % survey_interval); x < OMAPX - 2;
             x += survey_interval) {
            bool open_field = true;
            bool open_forest = true;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const point_om_omt p{x + dx, y + dy};
                    const auto terrain = om.ter({p, 0});
                    open_field &= !blocked[tile_index(p)] && field->test(terrain);
                    open_forest &= !blocked[tile_index(p)] && forest->test(terrain);
                }
            }
            if (open_field || open_forest) { eligible.emplace_back(x, y); }
        }
    }
    std::ranges::sort(eligible, {}, [&](auto p) { return std::pair{route_sample(seed, p), p}; });
    const auto patch_seed = route_sample(0, point_om_omt{om.pos().raw()});
    std::vector<rural_lot> lots;
    std::vector<bool> too_close(map_area);
    for (const auto center : eligible) {
        if (too_close[tile_index(center)]) { continue; }
        rural_lot lot{center, {}, distance[tile_index(center)] < remote_distance};
        for (const auto dir : om_direction::all) {
            const auto forward = om_direction::displace(dir);
            const auto across = om_direction::displace(om_direction::turn_left(dir));
            for (int dx = -1; dx <= 1; ++dx) {
                const auto p = center + forward * 2 + across * dx;
                if (!blocked[tile_index(p)]
                    && road_network::rural_frontage_patch(patch_seed, p) % 3 != 0) {
                    lot.frontage.push_back(p);
                }
            }
        }
        if (lot.frontage.empty()) { continue; }
        lots.push_back(std::move(lot));
        if (--capacity == 0) { break; }
        for (int dy = -remote_distance + 1; dy < remote_distance; ++dy) {
            for (int dx = -remote_distance + 1; dx < remote_distance; ++dx) {
                const auto p = center + point{dx, dy};
                if (std::abs(dx) + std::abs(dy) < remote_distance && overmap::inbounds(p)) {
                    too_close[tile_index(p)] = true;
                }
            }
        }
    }
    return lots;
}

constexpr int corridor_width = 4 * survey_interval;
constexpr int bucket_columns = (OMAPX + corridor_width - 1) / corridor_width;
constexpr int bucket_rows = (OMAPY + corridor_width - 1) / corridor_width;

template <typename T> struct regional_buckets {
    std::array<std::vector<T>, bucket_columns * bucket_rows> cells;

    static auto cell(point_om_omt p) -> int {
        return (p.y() / corridor_width) * bucket_columns + p.x() / corridor_width;
    }
    void add(point_om_omt p, T value) { cells[cell(p)].push_back(value); }

    template <typename Visit> void near(point_om_omt p, Visit visit) const {
        for (int y = std::max(0, p.y() - route_horizon) / corridor_width;
             y <= std::min(OMAPY - 1, p.y() + route_horizon) / corridor_width; ++y) {
            for (int x = std::max(0, p.x() - route_horizon) / corridor_width;
                 x <= std::min(OMAPX - 1, p.x() + route_horizon) / corridor_width; ++x) {
                const auto i = y * bucket_columns + x;
                if (!cells[i].empty()) { visit(i, cells[i]); }
            }
        }
    }
};

} // namespace

auto overmap::road_class_at(tripoint_om_omt a, tripoint_om_omt b) const
    -> std::optional<road_class> {
    if (!inbounds(a)) { std::swap(a, b); }
    if (!inbounds(b)) {
        if (!road_network::is_road(*this, a)
            || std::ranges::none_of(om_direction::all, [&](auto dir) {
                   return a + om_direction::displace(dir) == b
                       && road_network::points_toward(*road_network::road, ter(a), dir);
               })) {
            return std::nullopt;
        }
        const auto exits = connections_out.find(overmap_connection_id("local_road"));
        if (exits == connections_out.end() || !std::ranges::contains(exits->second, a)) {
            return std::nullopt;
        }
    } else if (!road_network::linked(*this, a, b)) {
        return std::nullopt;
    }
    const auto it = road_classes_.find(road_network::canonical_edge(a, b));
    return it != road_classes_.end() ? it->second
         : classified_roads_
             ? road_class::local
             : road_class::unclassified;
}

void overmap::classify_road_path(const pf::directed_path<point_om_omt>& path, road_class kind) {
    if (kind == road_class::local || path.nodes.empty()) { return; }
    const auto mark = [&](tripoint_om_omt a, tripoint_om_omt b) {
        if (road_class_at(a, b)) {
            auto& classification = road_classes_[road_network::canonical_edge(a, b)];
            classification = std::max(classification, kind);
        }
    };
    auto previous = path.nodes.front().pos;
    for (const auto& node : path.nodes | std::views::drop(1)) {
        const auto next = node.pos;
        if (road_network::linked(*this, {previous, 0}, {next, 0})) {
            mark({previous, 0}, {next, 0});
        } else if (road_network::linked(*this, {previous, 1}, {next, 1})) {
            mark({previous, 0}, {previous, 1});
            mark({previous, 1}, {next, 1});
            mark({next, 0}, {next, 1});
        }
        previous = next;
    }
    for (const auto endpoint : {path.nodes.front().pos, path.nodes.back().pos}) {
        for (const auto dir : om_direction::all) {
            const auto outside = endpoint + om_direction::displace(dir);
            if (!inbounds(outside)) { mark({endpoint, 0}, {outside, 0}); }
        }
    }
}

void overmap::place_roads(unsigned int seed) {
    const auto started = std::chrono::steady_clock::now();
    road_network::regional_road_metrics metrics;
    const auto& road = *overmap_connection_id("local_road");
    const auto exits = connections_out.at(road.id);
    classified_roads_ = true;
    std::set<point_om_omt> pending;
    for (const auto& p : exits) { pending.insert(p.xy()); }
    for (const auto& town : cities) { pending.insert(town.pos); }
    const auto area_seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    const auto attempt = [&](point_om_omt a, point_om_omt b, road_class kind) {
        ++metrics.routing_attempts;
        const auto route_rng = scoped_rng(overmap_generation::sample(
            overmap_generation::sample(area_seed, {a.x(), a.y()}), {b.x(), b.y()}));
        const auto cache = overmap_connection::scoped_subtype_cache();
        const auto path = lay_out_connection(
            road, a, b, 0, false,
            [&](auto p) {
                return (inbounds(p, 1) || p.xy() == a || p.xy() == b)
                    && !overmap_special_placements.contains(p)
                    && !unique_site_tiles.contains(p + tripoint_above)
                    && !overmap_special_placements.contains(p + tripoint_above)
                    && (!road_network::is_road(*this, p) || road.has(ter(p)));
            },
            kind == road_class::arterial);
        if (path.nodes.empty() || !commit_city_access([&] {
                return build_connection(road, path, 0)
                    && road_network::reachable(*this, {a, 0}).contains({b, 0})
                    && (inbounds(a, 1) || road_network::exits_at(*this, {a, 0}))
                    && (inbounds(b, 1) || road_network::exits_at(*this, {b, 0}));
            })) {
            return false;
        }
        classify_road_path(path, kind);
        ++metrics.routes_built;
        return true;
    };

    std::vector<std::pair<point_om_omt, point_om_omt>> trunks;
    for (size_t i = 0; i < exits.size(); ++i) {
        for (size_t j = i + 1; j < exits.size(); ++j) {
            trunks.emplace_back(exits[i].xy(), exits[j].xy());
        }
    }
    std::ranges::sort(trunks, {}, [](const auto& pair) {
        const auto& [a, b] = pair;
        const bool opposite = std::abs(border_side(a) - border_side(b)) == 2;
        const int offset =
            border_side(a) % 2 == 0 ? std::abs(a.x() - b.x()) : std::abs(a.y() - b.y());
        return std::tuple{!opposite, offset, a, b};
    });
    std::vector<point_om_omt> seeds;
    for (const auto& [a, b] : trunks) {
        if (attempt(a, b, road_class::arterial) || attempt(b, a, road_class::arterial)) {
            seeds.push_back(a);
            break;
        }
    }
    if (seeds.empty() && !pending.empty()) {
        seeds.push_back(exits.empty() ? *pending.begin() : exits.front().xy());
    }
    const auto join = [&](point_om_omt root) {
        auto connected = road_network::reachable(*this, {root, 0});
        std::vector<point_om_omt> contacts;
        const auto collect_contacts = [&] {
            contacts.clear();
            for (const auto p : connected) {
                if (p.z() == 0 && road.has(ter(p)) && inbounds(p, 1)) {
                    contacts.push_back(p.xy());
                }
            }
            if (contacts.empty()) { contacts.push_back(root); }
        };
        collect_contacts();
        pending.erase(root);
        for (const auto& p : connected) {
            if (p.z() == 0) { pending.erase(p.xy()); }
        }
        bool changed = true;
        while (changed && !pending.empty()) {
            changed = false;
            const auto distance = [&](point_om_omt a, point_om_omt b) {
                return manhattan_dist(a, b);
            };
            std::vector<std::pair<int, point_om_omt>> outstanding;
            for (const auto p : pending) {
                int closest = distance(p, root);
                for (const auto q : connected) { closest = std::min(closest, distance(p, q.xy())); }
                outstanding.emplace_back(closest, p);
            }
            std::ranges::sort(outstanding);
            for (const auto& [closest, target] : outstanding) {
                if (!pending.contains(target)) { continue; }
                const auto rank_contact = [&](auto p) {
                    return std::tuple{distance(p, target), p};
                };
                std::vector<point_om_omt> tried;
                const auto nearest_contact = [&]() -> std::optional<point_om_omt> {
                    auto eligible =
                        contacts | std::views::filter([&](auto p) {
                            return std::ranges::none_of(tried, [&](auto previous) {
                                return square_dist(previous, p) < 4;
                            });
                        });
                    const auto nearest = std::ranges::min_element(eligible, {}, rank_contact);
                    return nearest != eligible.end() ? std::optional{*nearest} : std::nullopt;
                };
                auto nearest = nearest_contact();
                const auto kind =
                    border_side(target) >= 0 || border_side(root) < 0
                            || distance(*nearest, target) > 8
                        ? road_class::arterial
                        : road_class::local;
                while (nearest) {
                    const auto p = *nearest;
                    if (attempt(p, target, kind) || attempt(target, p, kind)) {
                        connected = road_network::reachable(*this, {root, 0});
                        collect_contacts();
                        for (const auto& node : connected) {
                            if (node.z() == 0) { pending.erase(node.xy()); }
                        }
                        changed = true;
                        break;
                    }
                    tried.push_back(p);
                    if (tried.size() == 5) { break; }
                    nearest = nearest_contact();
                }
            }
        }
    };
    for (const auto root : seeds) { join(root); }
    auto remaining = pending;
    for (const auto target : remaining) {
        if (pending.contains(target)) { join(target); }
    }
    if (road_network::observe_regional_roads) {
        metrics.milliseconds =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                .count();
        road_network::observe_regional_roads(*this, "backbone", metrics);
    }
}

void overmap::connect_secondary_roads(
    std::span<const tripoint_om_omt> secondary, unsigned int seed) {
    const auto started = std::chrono::steady_clock::now();
    road_network::regional_road_metrics metrics;
    const auto& road = *overmap_connection_id("local_road");
    const auto primary = connections_out.at(road.id);
    auto& exits = connections_out.at(road.id);
    exits.insert(exits.end(), secondary.begin(), secondary.end());

    std::vector<std::pair<tripoint_om_omt, road_class>> required;
    for (const auto p : primary) {
        if (!road_network::exits_at(*this, p)) { required.emplace_back(p, road_class::arterial); }
    }
    for (const auto p : secondary) { required.emplace_back(p, road_class::collector); }
    if (required.empty()) { return; }
    metrics.candidates = static_cast<int>(required.size());
    auto components = road_network::label_components(*this);
    const auto area_seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    for (const auto& [exit, kind] : required) {
        const auto side = static_cast<std::size_t>(border_side(exit.xy()));
        const std::array inward{point_south, point_west, point_north, point_east};
        const auto inland = inward[side];
        const auto allowed = [&](tripoint_om_omt p) {
            return (inbounds(p, 1) || p == exit) && !unique_site_tiles.contains(p)
                && !overmap_special_placements.contains(p)
                && !unique_site_tiles.contains(p + tripoint_above)
                && !overmap_special_placements.contains(p + tripoint_above)
                && (!road_network::is_road(*this, p) || road.has(ter(p)));
        };
        const auto route_rng = scoped_rng(
            overmap_generation::sample(area_seed, {exit.x(), exit.y()}));
        const auto trail = [&](tripoint_om_omt p) {
            return is_ot_match("forest_trail", ter(p), ot_match_type::prefix);
        };
        const auto try_path = [&](const auto& path, point_om_omt target, bool clear_trails) {
            if (path.nodes.empty() || !commit_city_access([&] {
                    if (clear_trails) {
                        const oter_id forest("forest");
                        for (const auto& node : path.nodes) {
                            const tripoint_om_omt p{node.pos, 0};
                            if (trail(p)) { ter_set(p, forest); }
                        }
                    }
                    return build_connection(road, path, 0) && road_network::exits_at(*this, exit)
                        && road_network::reachable(*this, exit).contains({target, 0});
                })) {
                return false;
            }
            classify_road_path(path, kind);
            ++metrics.routes_built;
            return true;
        };
        std::vector<point_om_omt> contacts;
        for (const auto& [p, component] : components) {
            if (p.z() == 0 && inbounds(p, 1) && allowed(p)) { contacts.push_back(p.xy()); }
        }
        const auto rank = [&](point_om_omt p) {
            return std::pair{manhattan_dist(exit.xy(), p), p};
        };
        std::ranges::sort(contacts, {}, rank);
        std::vector<point_om_omt> tried;
        bool built = false;
        for (const auto target : contacts) {
            if (std::ranges::any_of(tried, [&](auto p) { return square_dist(p, target) < 4; })) {
                continue;
            }
            ++metrics.routing_attempts;
            if ((built = try_path(lay_out_connection(road, exit.xy(), target, 0, false, allowed),
                                  target, false))) {
                break;
            }
            tried.push_back(target);
            if (tried.size() == 5) { break; }
        }
        if (!built) {
            for (const auto target : tried) {
                ++metrics.routing_attempts;
                if ((built = try_path(
                         lay_out_connection(road, exit.xy(), target, 0, false, allowed, false, true),
                         target, true))) {
                    break;
                }
            }
        }
        if (!built && allowed(exit)) {
            // A forest trail may cross a dry survey. Only replace trail tiles on a committed
            // approach, and keep the shared exit fixed even when no inland road exists yet.
            constexpr int approach = 24;
            const auto direction_to = [](auto dir) { return static_cast<int>(dir); };
            const auto unset = direction_to(om_direction::type::invalid);
            std::vector<int> parent(map_area, unset);
            std::vector<point_om_omt> queue{exit.xy()};
            parent[tile_index(exit.xy())] = direction_to(om_direction::type::last);
            const auto path_to = [&](point_om_omt p) {
                pf::directed_path<point_om_omt> path;
                while (p != exit.xy()) {
                    const auto dir = static_cast<om_direction::type>(parent[tile_index(p)]);
                    path.nodes.emplace_back(p, dir);
                    p += om_direction::displace(dir);
                }
                path.nodes.emplace_back(exit.xy());
                return path;
            };
            std::optional<point_om_omt> inland_target;
            ++metrics.routing_attempts;
            for (std::size_t i = 0; i < queue.size(); ++i) {
                const auto p = queue[i];
                ++metrics.expansions;
                const auto delta = (p - exit.xy()).raw();
                if (!inland_target && delta.x * inland.x + delta.y * inland.y >= approach) {
                    inland_target = p;
                    if (contacts.empty()) { break; }
                }
                if (p != exit.xy() && road.has(ter({p, 0}))
                    && (built = try_path(path_to(p), p, true))) {
                    break;
                }
                for (const auto dir : om_direction::all) {
                    const auto q = p + om_direction::displace(dir);
                    if (!allowed({q, 0}) || parent[tile_index(q)] != unset) { continue; }
                    const auto terrain = ter({q, 0});
                    if (terrain->is_lake() || terrain->is_lake_shore() || terrain->is_river()
                        || (!trail({q, 0})
                            && !(road.has(terrain) ? terrain->is_linear()
                                                   : road.can_start_at(terrain)))) {
                        continue;
                    }
                    parent[tile_index(q)] = direction_to(om_direction::opposite(dir));
                    queue.push_back(q);
                }
            }
            if (!built && contacts.empty() && inland_target) {
                built = try_path(path_to(*inland_target), *inland_target, true);
            }
        }
        if (built) {
            components = road_network::label_components(*this);
        } else {
            DebugLog(DL::Warn, DC::MapGen)
                << "Unresolved inland road approach in " << loc.to_string() << " at "
                << exit.to_string();
        }
    }
    if (road_network::observe_regional_roads) {
        metrics.milliseconds =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                .count();
        road_network::observe_regional_roads(*this, "boundary_approaches", metrics);
    }
}

auto overmap::place_regional_roads(
    int reference_size, int city_spacing, const std::array<double, 2>& rural_demand,
    const std::function<bool(tripoint_om_omt)>& blocked, unsigned int seed) -> bool {
    using road_network::regional_road_metrics;
    const auto& road = *road_network::road;
    const auto route_rng = scoped_rng(seed);
    regional_topology topology(*this);
    if (topology.positions().empty()) { return false; }

    const auto pressure = development_pressure(*this, reference_size, city_spacing);
    const double peak_pressure = *std::ranges::max_element(pressure);
    static const overmap_location_id field("field");
    static const overmap_location_id forest("forest");
    std::vector<bool> protected_land(map_area);
    std::vector<bool> allowed(map_area);
    for (int y = 0; y < OMAPY; ++y) {
        for (int x = 0; x < OMAPX; ++x) { protected_land[tile_index({x, y})] = blocked({x, y, 0}); }
    }
    for (int y = 0; y < OMAPY; ++y) {
        for (int x = 0; x < OMAPX; ++x) {
            const tripoint_om_omt p{x, y, 0};
            const auto idx = tile_index(p.xy());
            if (protected_land[idx]) { continue; }
            const auto terrain = ter(p);
            allowed[idx] =
                topology.id(p) >= 0
                    ? road.has(terrain) && terrain->is_linear()
                    : !terrain->is_lake_shore() && !terrain->is_river() && !terrain->is_lake()
                          && (field->test(terrain) || forest->test(terrain))
                          && road.can_start_at(terrain);
            // The connection builder can also edit neighboring linear roads when it joins them.
            if (allowed[idx] && std::ranges::any_of(om_direction::all, [&](auto dir) {
                    const auto q = p + om_direction::displace(dir);
                    return inbounds(q) && protected_land[tile_index(q.xy())] && road.has(ter(q))
                        && ter(q)->is_linear() && !road_network::linked(*this, p, q);
                })) {
                allowed[idx] = false;
            }
        }
    }
    const auto usable = [&](point_om_omt p) { return inbounds(p) && allowed[tile_index(p)]; };
    const auto open_toward = [&](point_om_omt a, point_om_omt b) {
        const int distance = manhattan_dist(a, b);
        return std::ranges::any_of(om_direction::all, [&](auto dir) {
            const auto p = a + om_direction::displace(dir);
            return usable(p) && topology.id({p, 0}) < 0 && manhattan_dist(p, b) < distance;
        });
    };

    struct surveyed_route {
        pf::directed_path<point_om_omt> path;
        int tried_at = -1;
        bool single_gap = false;
    };
    struct opportunity {
        point_om_omt a;
        point_om_omt b;
        point_om_omt origin;
        point_om_omt destination;
        double demand;
        double roll;
        bool access_only = false;
        surveyed_route survey{};
    };
    enum class pass { settlements, rural, connectors };
    std::vector<rural_lot> lots;
    std::unordered_map<int, std::vector<int>> frontage;
    const auto frontage_value = [&](const rural_lot& lot) {
        return 8 * pressure[tile_index(lot.center)];
    };
    std::vector<int> paved_at(map_area, -1);
    int revision = 0;
    regional_road_metrics metrics;
    const auto evaluate = [&](opportunity& candidate, pass stage) {
        auto& [a, b, origin, destination, demand, roll, access_only, survey] = candidate;
        const int direct = manhattan_dist(a, b);
        if (survey.tried_at >= 0 && survey.path.nodes.empty()) { return; }
        const auto new_paving = [&] {
            return std::ranges::any_of(survey.path.nodes, [&](const auto& node) {
                return paved_at[tile_index(node.pos)] > survey.tried_at;
            });
        };
        // A single gap between the trip endpoints can't earn more travel or frontage
        // benefit when the rest of the network improves without shortening the gap.
        if (survey.single_gap && !new_paving()) { return; }
        int from_revision = 0;
        int to_revision = 0;
        const auto& from = topology.distances(origin, &from_revision);
        const bool exterior = topology.exterior(from);
        if (access_only && !exterior) { return; }
        const auto& to = access_only ? from : topology.distances(destination, &to_revision);
        if (survey.tried_at >= 0 && std::max(from_revision, to_revision) <= survey.tried_at
            && !new_paving()) {
            return;
        }
        const bool required =
            stage == pass::connectors && topology.distance(from, {destination, 0}) == no_route
            && topology.required_link(from, to);
        const int existing =
            access_only ? no_route : topology.existing_travel(destination, from, to);
        const bool rural_access = stage != pass::settlements && (exterior || topology.exterior(to));
        const bool transport = stage != pass::rural && existing != no_route;
        const auto potential_frontage = [&](int budget) {
            double benefit = 0;
            for (const auto& lot : lots) {
                if (!lot.served
                    && manhattan_dist(a, lot.center) + manhattan_dist(b, lot.center) <= budget + 6
                    && std::ranges::any_of(lot.frontage, [&](auto p) {
                           return manhattan_dist(a, p) + manhattan_dist(b, p) <= budget;
                       })) {
                    benefit += frontage_value(lot);
                }
            }
            return benefit;
        };
        // A route that must build at least one tile cannot pass the probability test if
        // even its optimistic travel and frontage gains cannot pay for that tile.
        const double maximum_gain =
            transport
                ? (demand > 0 ? demand : peak_pressure)
                      * std::max(0, existing - manhattan_dist(origin, destination))
                : 0;
        if (!required && maximum_gain * (1 - roll) <= 1
            && (!rural_access || potential_frontage(route_horizon) * (1 - roll) <= 1)) {
            return;
        }
        if (survey.tried_at < 0) {
            const int padding = (route_horizon - direct) / 2;
            const point_om_omt
                min{std::max(0, std::min(a.x(), b.x()) - padding),
                    std::max(0, std::min(a.y(), b.y()) - padding)};
            const point_om_omt
                max{std::min(OMAPX, std::max(a.x(), b.x()) + padding + 1),
                    std::min(OMAPY, std::max(a.y(), b.y()) + padding + 1)};
            const auto scorer = [&](pf::directed_node<point> current, auto) {
                const auto p = min + current.pos;
                const int rest = manhattan_dist(p, b);
                return usable(p) && manhattan_dist(a, p) + rest <= route_horizon
                         ? pf::node_score(0, rest + 1)
                         : pf::node_score::rejected;
            };
            // Greedy routing searches only the local corridor, with a work limit independent of
            // hardware.
            pf::search_work work{route_horizon * survey_interval};
            ++metrics.routing_attempts;
            auto path =
                pf::greedy_path((a - min).raw(), (b - min).raw(), (max - min).raw(), scorer, &work);
            metrics.expansions += work.expanded;
            if (!path.nodes.empty() && path.nodes.size() <= route_horizon + 1) {
                for (const auto& node : path.nodes) {
                    survey.path.nodes.emplace_back(min + node.pos, node.dir);
                }
            }
        }
        survey.tried_at = revision;
        if (survey.path.nodes.empty()) { return; }

        std::vector<point_om_omt> new_tiles;
        std::set<int> served;
        double new_pressure = 0;
        for (const auto& node : survey.path.nodes) {
            if (topology.id({node.pos, 0}) >= 0) { continue; }
            new_tiles.push_back(node.pos);
            new_pressure += pressure[tile_index(node.pos)];
            if (rural_access) {
                if (const auto it = frontage.find(tile_index(node.pos)); it != frontage.end()) {
                    for (int id : it->second) {
                        if (!lots[id].served) { served.insert(id); }
                    }
                }
            }
        }
        if (new_tiles.empty()) { return; }
        const bool single_gap =
            stage == pass::connectors && new_tiles.size() + 2 == survey.path.nodes.size();
        survey.single_gap =
            single_gap && existing != no_route && (rural_access || frontage.empty());
        double rural_benefit = 0;
        for (int id : served) { rural_benefit += frontage_value(lots[id]); }
        const double traffic = demand > 0 ? demand : new_pressure / new_tiles.size();
        int savings = 0;
        if (transport
            && (required || rural_benefit * (1 - roll) > new_tiles.size()
                || traffic * std::max(0, existing - manhattan_dist(origin, destination)) * (1 - roll)
                       > new_tiles.size())) {
            const auto length = static_cast<int>(survey.path.nodes.size()) - 1;
            savings =
                single_gap
                    ? std::max(0, existing - length)
                    : existing - topology.travel_using(survey.path, destination, from, to, existing);
        }
        const double transport_benefit = savings * traffic;
        const double benefit = std::max(rural_benefit, transport_benefit);
        if (!required && benefit * (1 - roll) <= new_tiles.size()) { return; }
        if (!commit_city_access([&] {
                if (!build_connection(road, survey.path, 0)) { return false; }
                for (std::size_t i = 1; i < survey.path.nodes.size(); ++i) {
                    if (!road_network::linked(*this, {survey.path.nodes[i - 1].pos, 0},
                                              {survey.path.nodes[i].pos, 0})) {
                        return false;
                    }
                }
                return true;
            })) {
            DebugLog(DL::Warn, DC::MapGen)
                << "Failed regional road in " << loc.to_string() << " from " << a.to_string()
                << " to " << b.to_string();
            survey.path.nodes.clear();
            return;
        }
        classify_road_path(survey.path, road_class::collector);
        ++revision;
        topology.update(survey.path, revision);
        for (const auto p : new_tiles) { paved_at[tile_index(p)] = revision; }
        for (int id : served) { lots[id].served = true; }
        ++metrics.routes_built;
        metrics.travel_saved += savings;
        metrics.lots_served += static_cast<int>(served.size());
        metrics.tiles_built += static_cast<int>(new_tiles.size());
        survey.path.nodes.clear();
    };

    const auto elapsed = [](auto start) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
            .count();
    };
    const auto report = [&](std::string_view stage, auto started) {
        if (road_network::observe_regional_roads) {
            metrics.milliseconds = elapsed(started);
            road_network::observe_regional_roads(*this, stage, metrics);
        }
        metrics = {};
    };
    const auto process = [&](std::vector<opportunity>& candidates, pass stage) {
        std::ranges::sort(candidates, {}, [](const auto& c) {
            return std::tuple{manhattan_dist(c.a, c.b), c.a, c.b, c.origin, c.destination};
        });
        int previous;
        do {
            previous = revision;
            for (auto& candidate : candidates) { evaluate(candidate, stage); }
        } while (revision != previous);
    };

    struct contact {
        point_om_omt p;
        bool dead_end;
    };
    const auto contacts = [&] {
        regional_buckets<contact> result;
        for (const auto p : topology.positions()) {
            if (p.z() != 0 || !usable(p.xy())) { continue; }
            const bool dead = topology.degree(p.xy()) == 1;
            if (dead
                || (p.x() + p.y()) % survey_interval == static_cast<int>(seed % survey_interval)) {
                result.add(p.xy(), {p.xy(), dead});
            }
        }
        return result;
    };
    const auto pair_roll = [&](point_om_omt a, point_om_omt b) {
        if (b < a) { std::swap(a, b); }
        return overmap_generation::unit_sample(route_sample(route_sample(seed, a), b));
    };
    using corridor_key = std::tuple<int, int, int>;
    const auto through_routes = [&](const auto& roads, auto& known) {
        std::vector<opportunity> candidates;
        constexpr int reach = (route_horizon + corridor_width - 1) / corridor_width;
        for (int source = 0; source < static_cast<int>(roads.cells.size()); ++source) {
            if (roads.cells[source].empty()) { continue; }
            const int sx = source % bucket_columns;
            const int sy = source / bucket_columns;
            for (int y = sy; y <= std::min(bucket_rows - 1, sy + reach); ++y) {
                for (int x = std::max(0, sx - reach); x <= std::min(bucket_columns - 1, sx + reach);
                     ++x) {
                    const int target = y * bucket_columns + x;
                    if (target < source || roads.cells[target].empty()) { continue; }
                    std::array<bool, 3> surveyed{};
                    for (int form = 0; form < 3; ++form) {
                        surveyed[form] = known.contains({source, target, form});
                    }
                    if (std::ranges::all_of(surveyed, std::identity{})) { continue; }
                    std::array<std::optional<opportunity>, 3> choices;
                    for (const auto a : roads.cells[source]) {
                        for (const auto b : roads.cells[target]) {
                            if (target == source && !(a.p < b.p)) { continue; }
                            const int form = a.dead_end + b.dead_end;
                            if (surveyed[form]) { continue; }
                            const int d = manhattan_dist(a.p, b.p);
                            if (d < 2 || d > route_horizon) { continue; }
                            auto& best = choices[form];
                            if (best
                                && std::tuple{d, a.p, b.p} >= std::tuple{
                                       manhattan_dist(best->a, best->b), best->a, best->b}) {
                                continue;
                            }
                            if (!open_toward(a.p, b.p) || !open_toward(b.p, a.p)) { continue; }
                            best = opportunity{a.p, b.p, a.p, b.p, 0, pair_roll(a.p, b.p)};
                        }
                    }
                    for (int form = 0; form < 3; ++form) {
                        if (!choices[form]) { continue; }
                        known.emplace(source, target, form);
                        candidates.push_back(std::move(*choices[form]));
                    }
                }
            }
        }
        return candidates;
    };

    auto started = std::chrono::steady_clock::now();
    if (reference_size > 0 && cities.size() > 1) {
        const auto roads = contacts();
        regional_buckets<std::size_t> towns;
        std::vector<std::vector<point_om_omt>> access(cities.size());
        for (std::size_t i = 0; i < cities.size(); ++i) {
            const auto& town = cities[i];
            if (is_island_town(town.pos) || topology.id({town.pos, 0}) < 0) { continue; }
            towns.add(town.pos, i);
            const auto& from = topology.distances(town.pos);
            roads.near(town.pos, [&](int, const auto& near) {
                std::optional<point_om_omt> closest;
                int steps = std::min(route_horizon, 2 * town.size + corridor_width);
                for (const auto c : near) {
                    const int travel = topology.distance(from, {c.p, 0});
                    if (travel < steps || (travel == steps && closest && c.p < *closest)) {
                        closest = c.p;
                        steps = travel;
                    }
                }
                if (closest) { access[i].push_back(*closest); }
            });
        }
        std::vector<opportunity> candidates;
        const double reference_area = overmap_generation::settlement_area(reference_size);
        for (std::size_t i = 0; i < cities.size(); ++i) {
            if (access[i].empty()) { continue; }
            const auto& a = cities[i];
            towns.near(a.pos, [&](int, const auto& near) {
                for (const auto j : near) {
                    const auto& b = cities[j];
                    if (j <= i || access[j].empty()
                        || manhattan_dist(a.pos, b.pos) > route_horizon) {
                        continue;
                    }
                    const auto& from = topology.distances(a.pos);
                    const auto& to = topology.distances(b.pos);
                    auto best = std::tuple{topology.existing_travel(b.pos, from, to), a.pos, b.pos};
                    const int existing = std::get<0>(best);
                    for (const auto start : access[i]) {
                        for (const auto end : access[j]) {
                            const int gap = manhattan_dist(start, end);
                            if (gap < 2 || gap > route_horizon) { continue; }
                            const auto rank = std::tuple{
                                topology.distance(from, {start, 0}) + gap
                                    + topology.distance(to, {end, 0}),
                                start, end};
                            if (rank < best && open_toward(start, end) && open_toward(end, start)) {
                                best = rank;
                            }
                        }
                    }
                    const auto [travel, start, end] = best;
                    if (travel >= existing || existing == no_route) { continue; }
                    const double demand =
                        std::sqrt(overmap_generation::settlement_area(a.size)
                                  * overmap_generation::settlement_area(b.size))
                        / reference_area;
                    candidates.push_back(
                        {start, end, a.pos, b.pos, demand, pair_roll(a.pos, b.pos)});
                }
            });
        }
        metrics.candidates = static_cast<int>(candidates.size());
        process(candidates, pass::settlements);
    }
    report("intersettlement", started);

    started = std::chrono::steady_clock::now();
    lots = plan_rural_road(*this, topology, rural_demand, protected_land, seed);
    for (std::size_t i = 0; i < lots.size(); ++i) {
        const auto& lot = lots[i];
        if (lot.served) { continue; }
        for (const auto p : lot.frontage) {
            frontage[tile_index(p)].push_back(static_cast<int>(i));
        }
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) { allowed[tile_index(lot.center + point{x, y})] = false; }
        }
    }
    if (!frontage.empty()) {
        const auto roads = contacts();
        std::set<corridor_key> rural_corridors;
        auto candidates = through_routes(roads, rural_corridors);
        for (const auto& lot : lots) {
            if (lot.served) { continue; }
            roads.near(lot.center, [&](int cell, const auto& near) {
                auto best = std::tuple{route_horizon + 1, lot.center, lot.center};
                for (const auto a : near) {
                    for (const auto b : lot.frontage) {
                        const int length = manhattan_dist(a.p, b);
                        const auto rank = std::tuple{length, a.p, b};
                        if (length <= route_horizon && rank < best && usable(b)
                            && open_toward(a.p, b)) {
                            best = rank;
                        }
                    }
                }
                const auto [length, a, b] = best;
                if (length <= route_horizon) {
                    const point_om_omt bucket{cell % bucket_columns, cell / bucket_columns};
                    candidates.push_back({a, b, a, b, 0, pair_roll(bucket, lot.center), true});
                }
            });
        }
        metrics.candidates = static_cast<int>(candidates.size());
        process(candidates, pass::rural);
    }
    report("rural", started);

    started = std::chrono::steady_clock::now();
    std::set<corridor_key> known;
    std::vector<opportunity> candidates;
    int previous;
    do {
        previous = revision;
        const auto added = through_routes(contacts(), known);
        if (added.empty()) { break; }
        metrics.candidates += static_cast<int>(added.size());
        candidates.insert(candidates.end(), added.begin(), added.end());
        process(candidates, pass::connectors);
    } while (previous != revision);
    report("connectors", started);
    return revision > 0;
}

void overmap::verify_settlement_roads() const {
    const auto components = road_network::label_components(*this);
    std::set<int> exterior;
    const auto exits = connections_out.find(overmap_connection_id("local_road"));
    if (exits != connections_out.end()) {
        for (const auto p : exits->second) {
            if (components.contains(p) && road_network::exits_at(*this, p)) {
                exterior.insert(components.at(p));
            } else {
                DebugLog(DL::Warn, DC::MapGen)
                    << "Unbuilt road exit in " << loc.to_string() << " at " << p.to_string();
            }
        }
    }
    std::map<int, int> town_counts;
    for (const auto& town : cities) {
        const auto found = components.find({town.pos, 0});
        if (!is_island_town(town.pos) && found != components.end()) {
            ++town_counts[found->second];
        }
    }
    for (const auto& town : cities) {
        if (is_island_town(town.pos)) { continue; }
        const auto found = components.find({town.pos, 0});
        if (found != components.end() && exterior.contains(found->second)) { continue; }
        const auto status =
            found != components.end() && town_counts[found->second] > 1
                ? "internal-only"
                : "unresolved";
        DebugLog(DL::Warn, DC::MapGen)
            << "Settlement road " << status << " in " << loc.to_string() << " at "
            << town.pos.to_string();
    }
}

void overmap::connect_unique_road_access(unsigned int seed) {
    const auto road_id = overmap_connection_id("local_road");
    const auto& road = *road_id;
    const auto area_seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    std::erase_if(pending_unique_connections, [&](const auto& access) {
        const auto& [id, endpoint, direction, town] = access;
        if (id != road_id || endpoint.z() != 0) { return false; }
        const auto rng = scoped_rng(
            overmap_generation::sample(area_seed, {endpoint.x(), endpoint.y()}));
        const auto cache = overmap_connection::scoped_subtype_cache();
        std::vector<point_om_omt> contacts;
        for (const auto& [edge, kind] : road_classes_) {
            if (kind == road_class::arterial && edge.first.z() == 0 && inbounds(edge.first, 1)
                && road.has(ter(edge.first))) {
                contacts.push_back(edge.first.xy());
            }
        }
        for (const auto& town : cities) {
            if (road.has(ter({town.pos, 0}))) { contacts.push_back(town.pos); }
        }
        std::ranges::sort(contacts, {}, [&](auto p) {
            return std::tuple{manhattan_dist(p, endpoint.xy()), p};
        });
        const auto unique = std::ranges::unique(contacts);
        contacts.erase(unique.begin(), unique.end());
        return std::ranges::any_of(contacts | std::views::take(6), [&](auto p) {
            if (p == endpoint.xy()) {
                if (direction == cube_direction::last) { return true; }
                pf::directed_path<point_om_omt> entrance;
                entrance.nodes.emplace_back(p, om_direction::type::invalid);
                return commit_city_access([&] {
                    return build_connection(road, entrance, 0, direction);
                });
            }
            const auto path = lay_out_connection(road, endpoint.xy(), p, 0, false, [&](auto tile) {
                return inbounds(tile, 1) && !overmap_special_placements.contains(tile);
            });
            return !path.nodes.empty() && commit_city_access([&] {
                return build_connection(road, path, 0, direction)
                    && road_network::reachable(*this, endpoint).contains({p, 0});
            });
        });
    });
}
