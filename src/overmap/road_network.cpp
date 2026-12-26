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
#include <cmath>
#include <cstdint>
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

auto road_network::rural_frontage_patch(unsigned int area_seed, point_om_omt p) -> unsigned int {
    constexpr int patch_width = 20;
    return overmap_generation::
        sample(area_seed, {(p.x() + 7) / patch_width, (p.y() + 13) / patch_width});
}

auto road_network::plan_rural_road(
    const overmap& om, std::span<const point_om_omt> sorted_arterial_contacts,
    const std::function<bool(tripoint_om_omt)>& protected_tile, unsigned int seed)
    -> std::optional<std::pair<point_om_omt, point_om_omt>> {
    if (sorted_arterial_contacts.empty()) { return std::nullopt; }
    const auto& connection = *road;
    static const overmap_location_id field("field");
    static const overmap_location_id forest("forest");
    const auto can_pave = [&](tripoint_om_omt p) {
        if (!om.inbounds(p, 2) || protected_tile(p)) { return false; }
        const auto terrain = om.ter(p);
        return !terrain->is_river() && !terrain->is_lake() && !terrain->is_lake_shore()
            && (field->test(terrain) || forest->test(terrain)) && connection.can_start_at(terrain);
    };
    const auto contact = [&](tripoint_om_omt p, om_direction::type across) {
        if (!om.inbounds(p, 2) || protected_tile(p) || !connection.has(om.ter(p))
            || !om.ter(p)->is_linear()
            || !std::binary_search(
                sorted_arterial_contacts.begin(), sorted_arterial_contacts.end(), p.xy())) {
            return false;
        }
        for (const auto d : om_direction::all) {
            const auto kind = om.road_class_at(p, p + om_direction::displace(d));
            if (om_direction::are_parallel(d, across)) {
                if (is_road(om, p + om_direction::displace(d))) { return false; }
            } else if (kind != road_class::arterial) {
                return false;
            }
        }
        return true;
    };
    constexpr int remote_distance = 7;
    const auto index = [](point_om_omt p) { return p.y() * OMAPX + p.x(); };
    // Distance to the pre-existing network, capped at the distance needed for new frontage.
    std::vector<std::uint8_t> distance(OMAPX * OMAPY, remote_distance);
    for (int y = 0; y < OMAPY; ++y) {
        for (int x = 0; x < OMAPX; ++x) {
            auto& d = distance[index({x, y})];
            if (is_road(om, {x, y, 0})) { d = 0; }
            if (x > 0) { d = std::min<int>(d, distance[index({x - 1, y})] + 1); }
            if (y > 0) { d = std::min<int>(d, distance[index({x, y - 1})] + 1); }
        }
    }
    for (int y = OMAPY - 1; y >= 0; --y) {
        for (int x = OMAPX - 1; x >= 0; --x) {
            auto& d = distance[index({x, y})];
            if (x + 1 < OMAPX) { d = std::min<int>(d, distance[index({x + 1, y})] + 1); }
            if (y + 1 < OMAPY) { d = std::min<int>(d, distance[index({x, y + 1})] + 1); }
        }
    }

    enum form : std::size_t { cross_country, farm_lane, crossroads, destination, form_count };
    using candidate = std::tuple<int, int, std::uint32_t, point_om_omt, point_om_omt>;
    std::array<std::optional<candidate>, form_count> best;
    const auto sample = [](unsigned int key, point_om_omt p) {
        return overmap_generation::sample(key, {p.x(), p.y()});
    };
    const auto consider =
        [&](form kind, int lots, int length, point_om_omt start, point_om_omt end) {
            const candidate proposed{-lots, length, sample(sample(seed, start), end), start, end};
            if (!best[kind] || proposed < *best[kind]) { best[kind] = proposed; }
        };
    const auto area_seed = overmap_generation::sample(0, {om.pos().x(), om.pos().y()});
    const auto subtype_cache = overmap_connection::scoped_subtype_cache();
    constexpr int maximum_length = 56;
    for (const auto start : sorted_arterial_contacts) {
        if (sample(seed, start) % 4 != 0) { continue; }
        struct arm {
            point_om_omt end;
            int lots = 0;
            int length = 0;
        };
        std::array<arm, 4> arms;
        for (const auto cross : om_direction::all) {
            const auto across = om_direction::displace(cross);
            const auto side = om_direction::displace(om_direction::turn_left(cross));
            if (!contact({start, 0}, cross)) { continue; }
            int remote = 0;
            int lots = 0;
            int fields = 0;
            int last_lot = 0;
            for (int length = 1; length <= maximum_length; ++length) {
                const auto end = start + across * length;
                if (!om.inbounds(end, 2)) { break; }
                if (distance[index(end)] == 0) {
                    if (length >= 24 && remote * 2 >= length && lots >= 3
                        && contact({end, 0}, cross)) {
                        consider(cross_country, lots, length, start, end);
                    }
                    break;
                }
                if (!can_pave({end, 0}) || distance[index(end + side)] == 0
                    || distance[index(end - side)] == 0) {
                    break;
                }
                if (distance[index(end)] >= remote_distance) { ++remote; }
                if (length % 4 == 0 && distance[index(end)] >= remote_distance
                    && rural_frontage_patch(area_seed, end) % 3 != 0) {
                    // Count disjoint lots behind the survey point, so they fit on a dead end too.
                    for (const auto offset : {side, -side}) {
                        bool open_field = true;
                        bool open_forest = true;
                        for (int along = 0; along < 3; ++along) {
                            for (int depth = 1; depth <= 3; ++depth) {
                                const tripoint_om_omt p{end - across * along + offset * depth, 0};
                                if (!om.inbounds(p, 2) || protected_tile(p)) {
                                    open_field = open_forest = false;
                                } else {
                                    open_field &= field->test(om.ter(p));
                                    open_forest &= forest->test(om.ter(p));
                                }
                            }
                        }
                        fields += open_field;
                        if (open_field || open_forest) {
                            ++lots;
                            last_lot = length;
                        }
                    }
                }
                if (length < 16 || length % 4 != 0 || last_lot != length
                    || distance[index(end + across)] == 0) {
                    continue;
                }
                if (length <= 28 && fields >= 3) {
                    consider(farm_lane, fields, length, start, end);
                }
                if (length <= 20 && lots >= 2) {
                    auto& branch = arms[static_cast<int>(cross)];
                    if (lots > branch.lots) { branch = {end, lots, length}; }
                }
                if (length >= 32 && length <= 48 && lots >= 4) {
                    consider(destination, lots, length, start, end);
                }
            }
        }
        for (int axis = 0; axis < 2; ++axis) {
            const auto& a = arms[axis];
            const auto& b = arms[axis + 2];
            if (a.lots && b.lots) {
                consider(crossroads, a.lots + b.lots, a.length + b.length, a.end, b.end);
            }
        }
    }
    // Choose a seeded form before comparing sites; none of the forms is a universal fallback.
    for (std::size_t i = 0; i < form_count; ++i) {
        if (const auto& result = best[(seed + i) % form_count]) {
            auto from = std::get<3>(*result);
            auto to = std::get<4>(*result);
            if (to < from) { std::swap(from, to); }
            return std::pair{from, to};
        }
    }
    return std::nullopt;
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
