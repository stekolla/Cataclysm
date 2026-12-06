#include "calendar.h"
#include "cata_locale.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "debug.h"
#include "game.h"
#include "game/active_world.h"
#include "game/savegame_format.h"
#include "init.h"
#include "json.h"
#include "loading_ui.h"
#include "map/map_inspection.h"
#include "map/mapbuffer.h"
#include "mapgen/mapgen_trace.h"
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

using map_inspection::site;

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

auto terrain_matches(const std::string& id, const oter_id& terrain) -> bool {
    const oter_type_str_id type(id);
    return is_ot_match(id, terrain, type.is_valid() ? ot_match_type::type : ot_match_type::exact);
}

auto place(overmapbuffer& buffer, const request& req) -> site {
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

template <typename Fn> void write_array(JsonOut& out, const std::string& name, Fn&& write_values) {
    out.member(name);
    out.start_array();
    write_values();
    out.end_array();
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
    std::vector<site> matches;
    out.start_object();
    out.member("format_version", 1);
    map_inspection::write_generation(out, {"natural", req.id, req.seed});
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
                    auto match =
                        by_special ? map_inspection::find_site(buffer, abs)
                                   : site{abs, id->get_rotation() * 90, {abs}};
                    seen.insert(match.segments.begin(), match.segments.end());
                    matches.push_back(std::move(match));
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
            map_inspection::write_map(
                out, buffer, maps, {"natural", req.id, req.seed}, std::move(matches.front()),
                map_inspection::access::generate_missing);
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

void inspect(
    const request& req, const char* user_dir, const char* output_file, const char* trace_file,
    mapgen_trace::capture* trace) {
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
        const auto location = place(overmaps, req);
        const map_inspection::context capture{"forced", req.id, req.seed};
        map_inspection::write_map(
            json, overmaps, maps, capture, location, map_inspection::access::generate_missing,
            trace);
        if (trace) {
            std::ofstream companion(trace_file);
            if (!companion) { throw std::runtime_error("Could not open trace companion"); }
            JsonOut trace_json(companion);
            trace_json.start_object();
            trace_json.member("format_version", 1);
            map_inspection::write_generation(
                trace_json, capture, location.origin, location.rotation,
                maps.get_dimension_id().str());
            trace->write(trace_json);
            trace_json.end_object();
            companion << '\n';
            companion.close();
            if (!companion) { throw std::runtime_error("Could not write trace companion"); }
        }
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
        if (argc != 8 && argc != 10 && argc != 13) {
            throw std::runtime_error(
                "Expected MODE ID SEED ROTATION LIMIT USER_DIR OUTPUT [TRACE MASK [X Y Z]]");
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
        mapgen_trace::capture trace{};
        if (argc >= 10) {
            trace.categories = number<unsigned>(argv[9]);
            if (req.mode != "generate" || trace.categories == 0 || trace.categories > 15) {
                throw std::runtime_error("Invalid trace mode or categories");
            }
            if (argc == 13) {
                const auto x = number<int>(argv[10]);
                const auto y = number<int>(argv[11]);
                const auto z = number<int>(argv[12]);
                if (x < -1000000 || x > 1000000 || y < -1000000 || y > 1000000 || z < -1000000
                    || z > 1000000) {
                    throw std::runtime_error("Trace coordinates must be in [-1000000,1000000]");
                }
                trace.relative = tripoint_rel_ms(x, y, z);
            }
        }
        inspect(req, argv[6], argv[7], argc >= 10 ? argv[8] : nullptr,
                argc >= 10 ? &trace : nullptr);
        return debug_has_error_been_observed() ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << "Inspector: " << error.what() << '\n';
        return 1;
    }
}
