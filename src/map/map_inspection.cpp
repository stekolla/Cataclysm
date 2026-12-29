#include "map/map_inspection.h"

#include "calendar.h"
#include "game.h"
#include "get_version.h"
#include "item.h"
#include "itype.h"
#include "json.h"
#include "map/item_visibility.h"
#include "map/mapbuffer.h"
#include "map/mapdata.h"
#include "map/submap.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_trace.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "overmap/omdata.h"
#include "overmap/overmap.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "overmap/site_location.h"
#include "trap.h"
#include "vehicle/veh_type.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"
#include "vehicle/vpart_position.h"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <stdexcept>

namespace map_inspection {
auto door_state(const ter_t& terrain, const furn_t& furniture) -> const char* {
    if (terrain.has_flag("LOCKED") || furniture.has_flag("LOCKED")) { return "locked"; }
    if (!terrain.open.is_null() || !furniture.open.is_null()) { return "closed"; }
    if (!terrain.close.is_null() || !furniture.close.is_null()) { return "open"; }
    return nullptr;
}

namespace {
constexpr int omt_width = 2 * SEEX;
constexpr int omt_height = 2 * SEEY;

template <typename Coord> auto xyz(const Coord& p) -> std::array<int, 3> {
    return {p.x(), p.y(), p.z()};
}

void write_item(
    JsonOut& out, const item& item, const tripoint_abs_ms& p, const std::string& storage,
    const std::string& container = {}) {
    out.start_object();
    out.member("position", xyz(p));
    out.member("id", item.typeId().str());
    out.member("count", 1);
    out.member("charges", item.charges);
    out.member("storage", storage);
    if (!container.empty()) { out.member("container", container); }
    out.end_object();
    for (const auto* child : item.contents.all_items_top()) {
        write_item(out, *child, p, "item", item.typeId().str());
    }
}

auto vertical_links(const mapgen_constructor& map, const point_omt_ms& p)
    -> std::vector<std::string> {
    std::vector<std::string> result;
    if (map.has_flag(TFLAG_GOES_UP, p)) { result.emplace_back("up"); }
    if (map.has_flag(TFLAG_GOES_DOWN, p)) { result.emplace_back("down"); }
    if (map.has_flag(TFLAG_RAMP_UP, p) || map.has_flag(TFLAG_RAMP, p)) {
        result.emplace_back("ramp_up");
    }
    if (map.has_flag(TFLAG_RAMP_DOWN, p)) { result.emplace_back("ramp_down"); }
    if (map.has_flag(TFLAG_ELEVATOR, p)) { result.emplace_back("elevator"); }
    return result;
}

template <typename Fn> void write_array(JsonOut& out, const std::string& name, Fn&& write_values) {
    out.member(name);
    out.start_array();
    write_values();
    out.end_array();
}

auto find_segments(
    overmapbuffer& buffer, const tripoint_abs_omt& anchor, const overmap_special* special)
    -> std::vector<tripoint_abs_omt> {
    constexpr std::array neighbors =
        {tripoint(1, 0, 0),  tripoint(-1, 0, 0), tripoint(0, 1, 0),
         tripoint(0, -1, 0), tripoint(0, 0, 1),  tripoint(0, 0, -1)};
    std::vector<tripoint_abs_omt> result{anchor};
    std::set<tripoint_abs_omt> seen{anchor};
    for (size_t i = 0; i < result.size(); ++i) {
        for (const auto& offset : neighbors) {
            const auto q = result[i] + offset;
            if (q.z() < -OVERMAP_DEPTH || q.z() > OVERMAP_HEIGHT || !seen.insert(q).second) {
                continue;
            }
            if (overmap_site::special_at_existing(buffer, q) == special) {
                result.push_back(q);
                if (result.size() > max_segments) {
                    throw std::runtime_error(
                        "Natural facility exceeds the inspection segment limit");
                }
            }
        }
    }
    return result;
}

} // namespace

void write_visual(JsonOut& out, mapgen_constructor& map, const point_omt_ms& p) {
    auto stack = map.i_at(p);
    const auto vp = map.veh_at(p);
    if (stack.empty() && !vp) { return; }
    out.member("visual");
    out.start_object();
    if (!stack.empty()) {
        const auto access =
            item_visibility_for(map.has_flag("CONTAINER", p), map.has_flag(TFLAG_SEALED, p));
        out.member(
            "access",
            access == item_visibility::sealed ? "sealed"
            : access == item_visibility::adjacent
                ? "adjacent"
                : "exposed");
        if (access != item_visibility::sealed) {
            const item& top = **stack.rbegin();
            out.member("item", top.typeId().str());
            out.member("multiple", stack.size() > 1);
            if (top.is_corpse() && top.get_mtype()) {
                out.member("sprite", "corpse_" + top.get_mtype()->id.str());
            }
            if (!top.type->looks_like.str().empty()) {
                out.member("fallback", top.type->looks_like.str());
            }
        }
    }
    if (vp) {
        const vehicle& veh = vp->vehicle();
        const int idx = static_cast<int>(vp->part_index());
        char state = 0;
        const auto id = veh.part_id_string(idx, false, state);
        if (!id.is_null()) {
            out.member("part", "vp_" + id.str());
            out.member("state", state == 1 ? "open" : state == 2 ? "broken" : "intact");
            out.member("direction", units::to_degrees(veh.part_display_direction(idx)));
        }
    }
    out.end_object();
}

void write_parts(JsonOut& out, vehicle& veh) {
    write_array(out, "installed", [&] {
        for (int i = 0; i < veh.part_count(); ++i) {
            const vehicle_part& part = veh.part(i);
            if (part.removed) { continue; }
            out.start_object();
            out.member("id", part.info().get_id().str());
            out.member("offset", xyz(veh.abs_part_location(i) - veh.abs_ms_location()));
            out.member("hp", part.hp());
            out.member("damage", part.damage());
            out.member("broken", part.is_broken());
            if (!part.get_items().empty()) {
                write_array(out, "cargo", [&] {
                    for (auto* it : part.get_items()) { out.write(it->typeId().str()); }
                });
            }
            out.end_object();
        }
    });
}

void write_generation(
    JsonOut& out, const context& capture, const std::optional<tripoint_abs_omt>& origin,
    int rotation, const std::string& dimension) {
    out.member("generation");
    out.start_object();
    out.member("mode", capture.mode);
    out.member("location", capture.location);
    out.member("seed", capture.seed);
    out.member("runtime", capture.live ? "browser" : "native");
    out.member("dimension", dimension);
    out.member("turn", to_turn<int>(calendar::turn));
    out.member("revision", getVersionString());
    if (origin) { out.member("origin", xyz(*origin)); }
    if (rotation >= 0) { out.member("rotation", rotation); }
    out.member("settings");
    out.start_object();
    out.member("CITY_SIZE", get_option<int>("CITY_SIZE"));
    out.member("CITY_SPACING", get_option<int>("CITY_SPACING"));
    out.member("SPAWN_DENSITY", get_option<float>("SPAWN_DENSITY"));
    out.member("ITEM_SPAWNRATE", get_option<float>("ITEM_SPAWNRATE"));
    out.end_object();
    out.end_object();
}

void write_map(
    JsonOut& out, overmapbuffer& overmaps, mapbuffer& maps, const context& capture, site location,
    access policy, mapgen_trace::capture* trace) {
    if (location.segments.empty() || location.segments.size() > max_segments) {
        throw std::runtime_error("Inspection requires 1 to 256 overmap segments");
    }
    auto& segments = location.segments;
    if (trace) {
        trace->segments.reserve(segments.size());
        if (trace->relative) {
            trace->position = project_to<coords::ms>(location.origin) + *trace->relative;
        }
    }
    std::ranges::sort(segments, [](const auto& a, const auto& b) {
        return std::array{a.z(), a.y(), a.x()} < std::array{b.z(), b.y(), b.x()};
    });
    segments.erase(std::unique(segments.begin(), segments.end()), segments.end());
    std::array<int, 3> min = xyz(project_to<coords::ms>(segments.front()));
    std::array<int, 3> max = min;
    std::map<int, std::vector<tripoint_abs_omt>> floors;
    std::vector<submap*> submaps;
    std::vector<std::array<int, 3>> unavailable;
    std::vector<std::array<int, 3>> generated;
    std::set<tripoint_abs_omt> footprint(segments.begin(), segments.end());
    std::set<tripoint_abs_omt> checked_roads;
    std::vector<tripoint_abs_omt> roads;
    constexpr std::array edges = {point_north, point_east, point_south, point_west};
    for (const auto& segment : segments) {
        const auto p = xyz(project_to<coords::ms>(segment));
        const auto q = xyz(project_to<coords::ms>(segment) + point(omt_width - 1, omt_height - 1));
        for (size_t i = 0; i < p.size(); ++i) {
            min[i] = std::min(min[i], p[i]);
            max[i] = std::max(max[i], q[i]);
        }
        for (const auto& edge : edges) {
            const auto neighbor = segment + edge;
            if (footprint.contains(neighbor) || !checked_roads.insert(neighbor).second) {
                continue;
            }
            if (is_ot_match("road", overmaps.ter_existing(neighbor), ot_match_type::type)) {
                roads.push_back(neighbor);
            }
        }
        const auto base = project_to<coords::sm>(segment);
        constexpr std::array offsets{point_zero, point_east, point_south, point_south_east};
        std::array<submap*, offsets.size()> found;
        const auto retrieve = [&](bool resident) {
            for (size_t i = 0; i < offsets.size(); ++i) {
                found[i] =
                    resident ? maps.lookup_submap_in_memory(base + offsets[i])
                             : maps.lookup_submap(base + offsets[i]);
            }
            return std::ranges::all_of(found, [](const auto* sm) { return sm != nullptr; });
        };
        bool complete = retrieve(policy == access::resident);
        if (!complete && policy == access::generate_missing) {
            {
                const mapgen_trace::segment_scope tracing(trace, segment);
                maps.generate_omt(segment);
            }
            complete = retrieve(true);
            if (!complete) {
                throw std::runtime_error("Engine did not produce all requested submaps");
            }
            generated.push_back(xyz(segment));
        }
        if (!complete) {
            unavailable.push_back(xyz(segment));
            continue;
        }
        floors[segment.z()].push_back(segment);
        submaps.insert(submaps.end(), found.begin(), found.end());
    }

    out.start_object();
    out.member("format_version", 1);
    write_generation(
        out, capture, location.origin, location.rotation, maps.get_dimension_id().str());
    if (const auto placed = overmap_site::find_fixed(overmaps, segments.front());
        placed && placed->origin == location.origin && placed->turns * 90 == location.rotation) {
        write_array(out, "site_anchors", [&] {
            for (const auto& anchor : placed->definition.site_anchors()) {
                const auto tile = placed->tile_at(anchor);
                out.start_object();
                out.member("id", anchor.id);
                if (!anchor.role.empty()) { out.member("role", anchor.role); }
                out.member("overmap_tile", xyz(tile));
                if (const auto square = placed->square_at(anchor)) {
                    out.member("position", xyz(*square));
                }
                const auto floor = floors.find(tile.z());
                out.member("captured",
                           floor != floors.end()
                               && std::ranges::find(floor->second, tile) != floor->second.end());
                out.end_object();
            }
        });
    }
    out.member("coverage");
    out.start_object();
    out.member("unavailable_segments", unavailable);
    out.member("generated_segments", generated);
    out.member("monsters", capture.live ? "active" : "unavailable");
    out.member("deferred_spawns", "stored");
    out.end_object();
    out.member("bounds");
    out.start_object();
    out.member("min", min);
    out.member("max", max);
    out.end_object();
    write_array(out, "segments", [&] {
        for (const auto& segment : segments) {
            out.start_object();
            out.member("position", xyz(segment));
            out.member("terrain", overmaps.ter_existing(segment).id().str());
            out.end_object();
        }
    });
    write_array(out, "floors", [&] {
        mapgen_constructor map(maps);
        for (const auto& [z, floor] : floors) {
            out.start_object();
            out.member("z", z);
            write_array(out, "tiles", [&] {
                for (const auto& segment : floor) {
                    if (!map.bind_omt_for_hook(segment)) {
                        throw std::runtime_error("Could not bind generated map for inspection");
                    }
                    const auto base = project_to<coords::ms>(segment);
                    for (const auto& p : map.points_on_zlevel()) {
                        const auto ter = map.ter(p);
                        const auto furn = map.furn(p);
                        out.start_object();
                        out.member("position", xyz(base + p.raw()));
                        out.member("terrain", ter.id().str());
                        out.member("furniture", furn.id().str());
                        write_visual(out, map, p);
                        out.member("passable", map.passable(p) && !map.has_flag(TFLAG_NO_FLOOR, p));
                        if (const auto* door = door_state(ter.obj(), furn.obj())) {
                            out.member("door", door);
                        }
                        if (const auto links = vertical_links(map, p); !links.empty()) {
                            out.member("vertical", links);
                        }
                        out.end_object();
                    }
                }
            });
            out.end_object();
        }
    });
    write_array(out, "roads", [&] {
        for (const auto& road : roads) {
            out.start_object();
            out.member("position",
                       xyz(project_to<coords::ms>(road) + point(omt_width / 2, omt_height / 2)));
            out.member("terrain", overmaps.ter_existing(road).id().str());
            out.end_object();
        }
    });
    if (capture.live) {
        write_array(out, "monsters", [&] {
            for (const auto& monster : g->all_monsters()) {
                if (monster.get_dimension() != maps.get_dimension_id()
                    || !footprint.contains(project_to<coords::omt>(monster.abs_pos()))) {
                    continue;
                }
                out.start_object();
                out.member("position", xyz(monster.abs_pos()));
                out.member("id", monster.type->id.str());
                out.member("friendly", monster.friendly != 0);
                out.end_object();
            }
        });
    }
    write_array(out, "deferred_spawns", [&] {
        for (const auto* sm : submaps) {
            const auto base = project_to<coords::ms>(sm->position());
            for (const auto& spawn : sm->spawns) {
                out.start_object();
                out.member("position", xyz(base + spawn.pos.raw()));
                out.member("id", spawn.type.str());
                out.member("count", spawn.count);
                out.member("friendly", spawn.is_friendly());
                out.member("faction_id", spawn.faction_id);
                out.end_object();
            }
        }
    });
    write_array(out, "npcs", [&] {
        for (const auto& [z, floor] : floors) {
            for (const auto& segment : floor) {
                for (const auto& person : overmaps.get_npcs_near_omt(segment, 0)) {
                    if (project_to<coords::omt>(person->abs_pos()) != segment) { continue; }
                    out.start_object();
                    out.member("position", xyz(person->abs_pos()));
                    out.member("id", person->myclass.str());
                    out.member("name", person->disp_name());
                    out.end_object();
                }
            }
        }
    });
    write_array(out, "vehicles", [&] {
        for (const auto* sm : submaps) {
            for (const auto& v : sm->vehicles) {
                out.start_object();
                out.member("position", xyz(v->abs_ms_location()));
                out.member("id", v->type.str());
                out.member("name", v->name);
                out.member("rotation", units::to_degrees(v->face.dir()));
                out.member("parts", v->part_count());
                write_parts(out, *v);
                write_array(out, "footprint", [&] {
                    for (const auto& p : v->get_points()) { out.write(xyz(p)); }
                });
                int damage = 0;
                for (int i = 0; i < v->part_count(); ++i) { damage += v->part(i).damage(); }
                out.member("total_part_damage", damage);
                out.end_object();
            }
        }
    });
    write_array(out, "items", [&] {
        for (const auto* sm : submaps) {
            const auto base = project_to<coords::ms>(sm->position());
            for (int y = 0; y < SEEY; ++y) {
                for (int x = 0; x < SEEX; ++x) {
                    const point_sm_ms p(x, y);
                    const auto where = sm->get_furn(p).id().str();
                    for (const auto& itm : sm->get_items(p)) {
                        write_item(out, *itm, base + p.raw(),
                                   where == "f_null" ? "ground" : "furniture", where);
                    }
                }
            }
            for (const auto& v : sm->vehicles) {
                for (int i = 0; i < v->part_count(); ++i) {
                    for (const auto* itm : v->part(i).get_items()) {
                        write_item(out, *itm, v->abs_part_location(i), "vehicle", v->type.str());
                    }
                }
            }
        }
    });
    write_array(out, "fields", [&] {
        for (const auto* sm : submaps) {
            const auto base = project_to<coords::ms>(sm->position());
            for (int y = 0; y < SEEY; ++y) {
                for (int x = 0; x < SEEX; ++x) {
                    for (const auto& [id, field] : sm->get_field(point_sm_ms(x, y))) {
                        out.start_object();
                        out.member("position", xyz(base + point(x, y)));
                        out.member("id", id.id().str());
                        out.member("intensity", field.get_field_intensity());
                        out.end_object();
                    }
                }
            }
        }
    });
    write_array(out, "traps", [&] {
        for (const auto* sm : submaps) {
            const auto base = project_to<coords::ms>(sm->position());
            for (int y = 0; y < SEEY; ++y) {
                for (int x = 0; x < SEEX; ++x) {
                    const auto trap = sm->get_effective_trap(point_sm_ms(x, y));
                    if (trap == tr_null) { continue; }
                    out.start_object();
                    out.member("position", xyz(base + point(x, y)));
                    out.member("id", trap.id().str());
                    out.end_object();
                }
            }
        }
    });
    out.end_object();
}

auto find_site(overmapbuffer& buffer, const tripoint_abs_omt& anchor, bool allow_estimate) -> site {
    if (auto placed = overmap_site::find_fixed(buffer, anchor)) {
        return {placed->origin, placed->turns * 90, std::move(placed->tiles)};
    }
    if (const auto* special = overmap_site::special_at_existing(buffer, anchor)) {
        return {anchor, -1,
                allow_estimate ? find_segments(buffer, anchor, special)
                               : std::vector<tripoint_abs_omt>{anchor}};
    }
    const auto terrain = buffer.ter_existing(anchor);
    return {anchor, terrain->get_rotation() * 90, {anchor}};
}

} // namespace map_inspection
