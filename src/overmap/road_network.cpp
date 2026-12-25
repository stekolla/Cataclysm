#include "road_network.h"

#include "line.h"
#include "omdata.h"
#include "overmap.h"
#include "overmap_connection.h"
#include "overmap_generation_plan.h"
#include "simple_pathfinding.h"
#include "utils/scoped_rng.h"

#include <array>
#include <cmath>
#include <optional>
#include <ranges>
#include <tuple>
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

namespace {

using road_network::road_class;

auto border_side(point_om_omt p) -> int {
    if (p.y() == 0) { return 0; }
    if (p.x() == OMAPX - 1) { return 1; }
    if (p.y() == OMAPY - 1) { return 2; }
    if (p.x() == 0) { return 3; }
    return -1;
}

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
    const auto& road = *overmap_connection_id("local_road");
    const auto exits = connections_out.at(road.id);
    classified_roads_ = true;
    std::set<point_om_omt> pending;
    for (const auto& p : exits) { pending.insert(p.xy()); }
    for (const auto& town : cities) { pending.insert(town.pos); }
    const auto area_seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    const auto attempt = [&](point_om_omt a, point_om_omt b, road_class kind) {
        const auto route_rng = scoped_rng(overmap_generation::sample(
            overmap_generation::sample(area_seed, {a.x(), a.y()}), {b.x(), b.y()}));
        const auto cache = overmap_connection::scoped_subtype_cache();
        const auto path = lay_out_connection(
            road, a, b, 0, false,
            [&](auto p) {
                return (inbounds(p, 1) || p.xy() == a || p.xy() == b)
                    && !overmap_special_placements.contains(p)
                    && !required_unique_tiles.contains(p + tripoint_above)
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

void overmap::connect_required_road_access(unsigned int seed) {
    const auto& road = *overmap_connection_id("local_road");
    const auto area_seed = overmap_generation::sample(seed, {loc.x(), loc.y()});
    for (const auto& [endpoint, direction] : pending_required_road_access) {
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
        const auto linked = std::ranges::any_of(contacts | std::views::take(6), [&](auto p) {
            if (p == endpoint.xy()) { return true; }
            const auto path = lay_out_connection(road, endpoint.xy(), p, 0, false, [&](auto tile) {
                return inbounds(tile, 1) && !overmap_special_placements.contains(tile);
            });
            return !path.nodes.empty() && commit_city_access([&] {
                return build_connection(road, path, 0, direction)
                    && road_network::reachable(*this, endpoint).contains({p, 0});
            });
        });
        if (!linked) {
            DebugLog(DL::Warn, DC::MapGen)
                << "Failed required road access in " << loc.to_string() << " at "
                << endpoint.to_string();
        }
    }
    pending_required_road_access.clear();
}
