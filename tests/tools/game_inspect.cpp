#include "calendar.h"
#include "cata_locale.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "debug.h"
#include "game.h"
#include "game/active_world.h"
#include "game/savegame_format.h"
#include "get_version.h"
#include "init.h"
#include "item.h"
#include "json.h"
#include "loading_ui.h"
#include "map/mapbuffer.h"
#include "map/mapdata.h"
#include "map/submap.h"
#include "mapgen/mapgen_constructor.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap/om_direction.h"
#include "overmap/omdata.h"
#include "overmap/overmap.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "path_info.h"
#include "regional_settings.h"
#include "rng.h"
#include "scenario.h"
#include "trap.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"
#include "world.h"
#include "worldfactory.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr int max_overmaps = 16;
constexpr int max_segments = 256;
constexpr int omt_width = 2 * SEEX;
constexpr int omt_height = 2 * SEEY;

template <typename Coord> auto xyz(const Coord& p) -> std::array<int, 3> {
    return {p.x(), p.y(), p.z()};
}

struct request {
    std::string mode;
    std::string id;
    unsigned int seed;
    int rotation;
    int limit;
};

struct instance {
    tripoint_abs_omt origin;
    int rotation;
    std::vector<tripoint_abs_omt> segments;
};

void initialize(unsigned int seed, const std::filesystem::path& user_dir) {
    if (!std::filesystem::is_directory(user_dir) || !std::filesystem::is_empty(user_dir)) {
        throw std::runtime_error("Inspector requires an existing, empty user directory");
    }
    test_mode = true;
    setupDebug(DebugOutput::std_err);
    PATH_INFO::init_base_path("");
    PATH_INFO::init_user_dir(user_dir.string());
    PATH_INFO::set_standard_filenames();
    PATH_INFO::set_config_dir(PATH_INFO::user_dir() + "config/");
    std::filesystem::create_directories(PATH_INFO::config_dir());
    std::filesystem::create_directories(PATH_INFO::savedir());
    if (!init_locale()) { throw std::runtime_error("Unable to initialize locale"); }
    get_options().init();
    get_options().load();
    init_colors();

    rng_set_engine_seed(seed);
    g = std::make_unique<game>();
    g->new_game = true;
    g->load_static_data();
    world_generator->init();
    WORLDINFO* info = world_generator->make_new_world(std::to_string(seed));
    if (!info) { throw std::runtime_error("Unable to create inspection world"); }
    world_generator->set_active_world(info);
    loading_ui ui(false);
    init::load_world_modfiles(ui, get_active_world(), SAVE_ARTIFACTS);
    g->scen = scenario::generic();
    g->start_calendar();
    rng_set_engine_seed(seed);
}

void write_generation(
    JsonOut& out, const request& req, std::string_view mode,
    const std::optional<tripoint_abs_omt>& origin = {}, int rotation = -1) {
    out.member("generation");
    out.start_object();
    out.member("mode", std::string(mode));
    out.member("location", req.id);
    out.member("seed", req.seed);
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

auto terrain_matches(const std::string& id, const oter_id& terrain) -> bool {
    const oter_type_str_id type(id);
    return is_ot_match(id, terrain, type.is_valid() ? ot_match_type::type : ot_match_type::exact);
}

auto place(overmapbuffer& buffer, const request& req) -> instance {
    const tripoint_abs_omt origin(OMAPX / 2, OMAPY / 2, 0);
    const auto dir = static_cast<om_direction::type>(req.rotation / 90);
    const overmap_special_id special(req.id);
    const oter_type_str_id terrain(req.id);
    const oter_str_id exact(req.id);
    if (special.is_valid()) {
        if (!special->is_rotatable() && req.rotation != 0) {
            throw std::runtime_error("Overmap special does not support rotation: " + req.id);
        }
        auto segments = buffer.place_special(*special, origin, dir, false, true);
        if (!segments || segments->empty()) {
            throw std::runtime_error("Engine could not place overmap special: " + req.id);
        }
        return {origin, req.rotation, std::move(*segments)};
    }
    if (!terrain.is_valid() && !exact.is_valid()) {
        throw std::runtime_error("Unknown overmap special or terrain: " + req.id);
    }
    auto id = terrain.is_valid() ? terrain->get_first() : exact.id();
    if (!id->is_rotatable() && req.rotation != 0) {
        throw std::runtime_error("Overmap terrain does not support rotation: " + req.id);
    }
    if (id->is_rotatable()) { id = id->get_rotated(dir); }
    buffer.ter_set(origin, id);
    return {origin, id->get_rotation() * 90, {origin}};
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

auto door_state(const ter_t& terrain, const furn_t& furniture) -> const char* {
    if (terrain.has_flag("LOCKED") || furniture.has_flag("LOCKED")) { return "locked"; }
    if (!terrain.open.is_null() || !furniture.open.is_null()) { return "closed"; }
    if (!terrain.close.is_null() || !furniture.close.is_null()) { return "open"; }
    return nullptr;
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

void write_map(
    JsonOut& out, overmapbuffer& overmaps, mapbuffer& maps, const request& req, instance site,
    std::string_view mode) {
    if (site.segments.empty() || site.segments.size() > max_segments) {
        throw std::runtime_error("Inspection requires 1 to 256 overmap segments");
    }
    auto& segments = site.segments;
    std::ranges::sort(segments, [](const auto& a, const auto& b) {
        return std::array{a.z(), a.y(), a.x()} < std::array{b.z(), b.y(), b.x()};
    });
    segments.erase(std::unique(segments.begin(), segments.end()), segments.end());
    std::array<int, 3> min = xyz(project_to<coords::ms>(segments.front()));
    std::array<int, 3> max = min;
    std::map<int, std::vector<tripoint_abs_omt>> floors;
    std::vector<submap*> submaps;
    std::set<tripoint_abs_omt> footprint(segments.begin(), segments.end());
    std::set<tripoint_abs_omt> checked_roads;
    std::vector<tripoint_abs_omt> roads;
    constexpr std::array edges = {point_north, point_east, point_south, point_west};
    for (const auto& segment : segments) {
        floors[segment.z()].push_back(segment);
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
        maps.generate_omt(segment);
        const auto base = project_to<coords::sm>(segment);
        for (const auto offset : {point_zero, point_east, point_south, point_south_east}) {
            auto* sm = maps.lookup_submap_in_memory(base + offset);
            if (!sm) { throw std::runtime_error("Engine did not produce all requested submaps"); }
            submaps.push_back(sm);
        }
    }

    out.start_object();
    out.member("format_version", 1);
    write_generation(out, req, mode, site.origin, site.rotation);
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
    write_array(out, "monsters", [] {});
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
        for (const auto& segment : segments) {
            for (const auto& person : overmaps.get_npcs_near_omt(segment, 0)) {
                if (project_to<coords::omt>(person->abs_pos()) != segment) { continue; }
                out.start_object();
                out.member("position", xyz(person->abs_pos()));
                out.member("id", person->myclass.str());
                out.member("name", person->disp_name());
                out.end_object();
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

auto search_areas(int limit) -> std::vector<point_abs_om> {
    std::vector<point_abs_om> areas;
    for (int ring = 0; static_cast<int>(areas.size()) < limit; ++ring) {
        for (int y = -ring; y <= ring && static_cast<int>(areas.size()) < limit; ++y) {
            for (int x = -ring; x <= ring && static_cast<int>(areas.size()) < limit; ++x) {
                if (std::max(std::abs(x), std::abs(y)) == ring) { areas.emplace_back(x, y); }
            }
        }
    }
    return areas;
}

auto placed_special_at(overmapbuffer& buffer, const tripoint_abs_omt& p)
    -> std::optional<overmap_special_id> {
    const auto where = project_remain<coords::om>(p);
    const auto* om = buffer.get_existing(where.quotient);
    return om ? om->overmap_special_at(tripoint_om_omt(where.remainder, p.z())) : std::nullopt;
}

auto find_segments(
    overmapbuffer& buffer, const tripoint_abs_omt& anchor, const overmap_special_id& special)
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
            if (placed_special_at(buffer, q) == special) {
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

auto find_instance(
    overmapbuffer& buffer, const tripoint_abs_omt& anchor, const overmap_special_id& special)
    -> instance {
    const auto anchor_terrain = buffer.ter_existing(anchor);
    if (special->get_subtype() == overmap_special_subtype::fixed && !special->has_flag("BLOB")
        && special->get_nested_specials().empty()) {
        const auto locations = special->required_locations();
        for (const auto& location : locations) {
            const auto& terrain = special->get_terrain_at(location.p);
            if (terrain->get_type_id() != anchor_terrain->get_type_id()) { continue; }
            for (int turns = 0; turns < (special->is_rotatable() ? 4 : 1); ++turns) {
                const auto dir = static_cast<om_direction::type>(turns);
                if (terrain->get_rotated(dir) != anchor_terrain) { continue; }
                const auto origin = anchor - om_direction::rotate(location.p, dir);
                std::vector<tripoint_abs_omt> segments;
                for (const auto& loc : locations) {
                    const auto pos = origin + om_direction::rotate(loc.p, dir);
                    if (placed_special_at(buffer, pos) != special
                        || buffer.ter_existing(pos)
                               != special->get_terrain_at(loc.p)->get_rotated(dir)) {
                        break;
                    }
                    segments.push_back(pos);
                }
                if (segments.size() == locations.size()) {
                    return {origin, turns * 90, std::move(segments)};
                }
            }
        }
    }
    return {anchor, -1, find_segments(buffer, anchor, special)};
}

void write_regions(JsonOut& out, overmapbuffer& buffer, mapbuffer& maps, const request& req) {
    const overmap_special_id special(req.id);
    const bool by_special = special.is_valid();
    if (req.id != "-" && !by_special && !oter_type_str_id(req.id).is_valid()
        && !oter_str_id(req.id).is_valid()) {
        throw std::runtime_error("Unknown overmap special or terrain: " + req.id);
    }
    const auto areas = search_areas(req.limit);
    buffer.generate(areas);
    std::set<tripoint_abs_omt> seen;
    std::vector<instance> matches;
    out.start_object();
    out.member("format_version", 1);
    write_generation(out, req, "natural");
    write_array(out, "overmaps", [&] {
        for (const auto& area : areas) {
            auto& om = buffer.get(area);
            const auto base = project_to<coords::omt>(area);
            std::map<std::string, int> terrain_counts;
            std::map<std::string, int> special_counts;
            for (int y = 0; y < OMAPY; ++y) {
                for (int x = 0; x < OMAPX; ++x) {
                    const tripoint_om_omt local(x, y, 0);
                    const auto abs = tripoint_abs_omt(base + point(x, y), 0);
                    const auto id = om.ter(local);
                    const auto placed = om.overmap_special_at(local);
                    if (req.id != "-"
                        && !(by_special ? placed == special : terrain_matches(req.id, id))) {
                        continue;
                    }
                    ++terrain_counts[id->get_type_id().str()];
                    if (placed) { ++special_counts[placed->str()]; }
                    if (req.mode != "find" || seen.contains(abs)) { continue; }
                    auto site =
                        by_special ? find_instance(buffer, abs, special)
                                   : instance{abs, id->get_rotation() * 90, {abs}};
                    seen.insert(site.segments.begin(), site.segments.end());
                    matches.push_back(std::move(site));
                }
            }
            out.start_object();
            out.member("position", std::array{area.x(), area.y()});
            out.member("region", om.get_settings().id);
            out.member("city_count", om.cities.size());
            if (req.mode == "region") {
                out.member("terrain_counts", terrain_counts);
                out.member("special_counts", special_counts);
            }
            out.end_object();
        }
    });
    if (req.mode == "find") {
        write_array(out, "matches", [&] {
            for (const auto& entry : matches) {
                out.start_object();
                out.member("position", xyz(entry.origin));
                if (entry.rotation >= 0) { out.member("rotation", entry.rotation); }
                out.member("segments", entry.segments.size());
                out.end_object();
            }
        });
        if (req.rotation >= 0 && !matches.empty()) {
            out.member("map");
            write_map(out, buffer, maps, req, std::move(matches.front()), "natural");
        }
    }
    out.end_object();
}

template <typename T> auto number(std::string_view input) -> T {
    T value{};
    const auto [end, code] = std::from_chars(input.data(), input.data() + input.size(), value);
    if (code != std::errc{} || end != input.data() + input.size()) {
        throw std::runtime_error("Invalid numeric argument: " + std::string(input));
    }
    return value;
}

void inspect(const request& req, const char* user_dir, const char* output_file) {
    const on_out_of_scope cleanup([] {
        if (g) {
            g->discard_game_session();
            g.reset();
        }
    });
    initialize(req.seed, user_dir);
    std::ofstream output(output_file);
    if (!output) { throw std::runtime_error("Could not open inspection result"); }
    JsonOut json(output);
    auto& overmaps = get_overmapbuffer(dimension_id{});
    auto& maps = MAPBUFFER_REGISTRY.get(dimension_id{});
    if (req.mode == "generate") {
        write_map(json, overmaps, maps, req, place(overmaps, req), "forced");
    } else {
        write_regions(json, overmaps, maps, req);
    }
    output << '\n';
    output.close();
    if (!output) { throw std::runtime_error("Could not write inspection result"); }
}

} // namespace

auto main(int argc, char** argv) -> int {
    try {
        if (argc != 8) {
            throw std::runtime_error("Expected MODE ID SEED ROTATION LIMIT USER_DIR OUTPUT");
        }
        const request
            req{argv[1], argv[2], number<unsigned int>(argv[3]), number<int>(argv[4]),
                number<int>(argv[5])};
        if ((req.mode != "generate" && req.mode != "find" && req.mode != "region")
            || (req.rotation != -1
                && (req.rotation < 0 || req.rotation > 270 || req.rotation % 90 != 0))
            || (req.mode == "generate" && req.rotation < 0) || req.limit < 1
            || req.limit > max_overmaps) {
            throw std::runtime_error("Invalid mode, rotation or overmap limit");
        }
        inspect(req, argv[6], argv[7]);
        return debug_has_error_been_observed() ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << "Inspector: " << error.what() << '\n';
        return 1;
    }
}
