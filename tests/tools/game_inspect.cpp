#include "calendar.h"
#include "cata_locale.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "debug.h"
#include "enum_conversions.h"
#include "game.h"
#include "game/active_world.h"
#include "game/savegame_format.h"
#include "init.h"
#include "init_content.h"
#include "item.h"
#include "json.h"
#include "json_source_location.h"
#include "loading_ui.h"
#include "map/map_inspection.h"
#include "map/mapbuffer.h"
#include "map/mapdata.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_preview.h"
#include "mapgen/mapgen_trace.h"
#include "mod_manager.h"
#include "options.h"
#include "output.h"
#include "overmap/city_layout_observer.h"
#include "overmap/om_direction.h"
#include "overmap/omdata.h"
#include "overmap/overmap.h"
#include "overmap/overmap_connection.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "overmap/road_network.h"
#include "overmap/rural_road_routes.h"
#include "path_info.h"
#include "rng.h"
#include "scenario.h"
#include "vehicle/vehicle.h"
#include "world.h"
#include "worldfactory.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr int max_overmaps = 16;

auto feasible_road_tile(const overmap& om, tripoint_om_omt p) -> char {
    const auto above = p + tripoint_above;
    if (om.is_unique_site_reserved(p) || om.is_unique_site_reserved(above)
        || om.overmap_special_at(p) || om.overmap_special_at(above)) {
        return ' ';
    }
    const auto& road = *overmap_connection_id("local_road");
    const auto* subtype = road.pick_subtype_for(om.ter(p));
    if (!subtype) { return ' '; }
    if (subtype->terrain->has_flag(oter_flags::is_bridge)) {
        // Existing decks and ramps are already represented by the physical links.
        return om.ter(above) == oter_str_id("open_air").id() ? '~' : ' ';
    }
    return subtype->allows_turns() ? '+' : '-';
}

template <typename Coord> auto xyz(const Coord& p) -> std::array<int, 3> {
    return {p.x(), p.y(), p.z()};
}

struct request {
    std::string mode;
    std::string id;
    unsigned int seed;
    int rotation;
    int limit;
    std::optional<int> city_size = std::nullopt;
    std::optional<int> city_spacing = std::nullopt;
    bool street_layout = false;
    bool placements = false;
    point_abs_om center{};
    std::string_view generation_order{};
    bool warm_repeat = false;
};

using map_inspection::site;

void initialize(const request& req, const std::filesystem::path& user_dir) {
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
    init::initialize_content_catalog();
    get_options().init();
    get_options().load();
    init_colors();

    rng_set_engine_seed(req.seed);
    g = std::make_unique<game>();
    g->new_game = true;
    g->load_static_data();
    world_generator->init();
    WORLDINFO* info = world_generator->make_new_world(std::to_string(req.seed));
    if (!info) { throw std::runtime_error("Unable to create inspection world"); }
    if (req.city_size) { info->WORLD_OPTIONS.at("CITY_SIZE").setValue(*req.city_size); }
    if (req.city_spacing) { info->WORLD_OPTIONS.at("CITY_SPACING").setValue(*req.city_spacing); }
    world_generator->set_active_world(info);
    loading_ui ui(false);
    init::load_world_modfiles(ui, get_active_world(), SAVE_ARTIFACTS);
    g->scen = scenario::generic();
    g->start_calendar();
    rng_set_engine_seed(req.seed);
    if (req.mode == "region") {
        setDebugLogClasses(enum_bitset<DC>().set(DC::Main).set(DC::DebugMsg).set(DC::MapGen), true);
        setDebugLogLevels(enum_bitset<DL>().set(DL::Warn).set(DL::Error), true);
    }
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

auto search_areas(int limit, point_abs_om center = {}) -> std::vector<point_abs_om> {
    std::vector<point_abs_om> areas;
    for (int ring = 0; static_cast<int>(areas.size()) < limit; ++ring) {
        for (int y = -ring; y <= ring && static_cast<int>(areas.size()) < limit; ++y) {
            for (int x = -ring; x <= ring && static_cast<int>(areas.size()) < limit; ++x) {
                if (std::max(std::abs(x), std::abs(y)) == ring) {
                    areas.push_back(center + point{x, y});
                }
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
    // A wreck on the lakebed or a site in the air can have no surface member.
    // Keep the existing surface scan for region statistics and multi-level sites.
    int search_z = 0;
    if (req.mode == "find" && by_special
        && special->get_subtype() == overmap_special_subtype::fixed) {
        const auto& members = special->required_locations();
        if (!members.empty()
            && std::ranges::none_of(members, [](const auto& entry) { return entry.p.z() == 0; })) {
            search_z = members.front().p.z();
        }
    }
    if (req.id != "-" && !by_special && !oter_type_str_id(req.id).is_valid()
        && !oter_str_id(req.id).is_valid()) {
        throw std::runtime_error("Unknown overmap special or terrain: " + req.id);
    }
    const auto areas = search_areas(req.limit, req.center);
    struct layout_snapshot {
        citygen::layout_stage stage;
        std::vector<citygen::neighborhood> districts;
        std::vector<std::string> rows;
        std::vector<std::array<int, 3>> road_links;
        std::vector<std::array<int, 2>> pads;
        std::vector<std::array<int, 4>> physical_road_links;
    };
    struct settlement_placement {
        point_om_omt center;
        int size;
        citygen::property_placement property;
    };
    struct region_reports {
        std::map<point_abs_om, std::vector<layout_snapshot>> layouts;
        std::map<point_abs_om, std::vector<settlement_placement>> placements;
        std::map<point_abs_om, std::map<std::string, road_network::regional_road_metrics>> roads;
        std::map<point_abs_om, double> generation_ms;
        std::mutex mutex;
    };
    const auto reports = req.mode == "region" ? std::make_shared<region_reports>() : nullptr;
    const auto generate = [&] {
        const auto generate_one = [&](point_abs_om area) {
            const auto started = std::chrono::steady_clock::now();
            buffer.get(area);
            if (reports) {
                reports->generation_ms.try_emplace(
                    area,
                    std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - started)
                        .count());
            }
        };
        if (req.generation_order == "reverse") {
            for (const auto area : areas | std::views::reverse) { generate_one(area); }
        } else if (req.generation_order == "forward") {
            for (const auto area : areas) { generate_one(area); }
        } else {
            buffer.generate(areas);
        }
    };
    const auto generation_start = std::chrono::steady_clock::now();
    {
        const auto restore = restore_on_out_of_scope(citygen::observe_layout);
        const auto restore_placement = restore_on_out_of_scope(citygen::observe_placement);
        const auto restore_roads = restore_on_out_of_scope(road_network::observe_regional_roads);
        if (reports) {
            road_network::observe_regional_roads =
                [reports](const overmap& om, std::string_view stage,
                          road_network::regional_road_metrics metrics) {
                    const std::scoped_lock lock(reports->mutex);
                    reports->roads[om.pos()].emplace(stage, metrics);
                };
        }
        if (req.street_layout) {
            citygen::observe_layout =
                [areas,
                 reports](const overmap& om, citygen::layout_stage stage,
                          const std::vector<citygen::settlement_plan>& plans,
                          const std::vector<citygen::neighborhood>& districts) {
                    if (!std::ranges::contains(areas, om.pos())) { return; }
                    layout_snapshot snapshot{stage, districts, {}, {}, {}, {}};
                    for (size_t i = 0; i < plans.size(); ++i) {
                        const auto& plan = plans[i];
                        const size_t offset = snapshot.districts.size();
                        for (const auto& district : plan.districts) {
                            citygen::neighborhood summary;
                            summary.profile = district.kind->id;
                            summary.center = om.cities[i].pos;
                            summary.target_area = district.budget;
                            snapshot.districts.push_back(std::move(summary));
                            for (const auto p : district.pad) {
                                snapshot.pads.push_back({p.x(), p.y()});
                            }
                        }
                        for (const auto& [p, owner] : plan.owners) {
                            snapshot.districts[offset + owner].spans.push_back(
                                {p.y(), p.x(), p.x()});
                        }
                    }
                    for (int y = 0; y < OMAPY; ++y) {
                        std::string row;
                        for (int x = 0; x < OMAPX; ++x) {
                            const tripoint_om_omt p{x, y, 0};
                            const auto terrain = om.ter(p);
                            char tile = '.';
                            if (terrain->is_river() || terrain->is_lake()
                                || terrain->is_lake_shore()) {
                                tile = '~';
                            } else if (om.overmap_special_at(p)) {
                                tile = 'B';
                            }
                            int links = 0;
                            auto strongest = road_network::road_class::local;
                            for (const auto dir : om_direction::all) {
                                const auto kind =
                                    om.road_class_at(p, p + om_direction::displace(dir));
                                if (!kind) { continue; }
                                const int code =
                                    *kind == road_network::road_class::arterial ? 3
                                    : *kind == road_network::road_class::collector
                                        ? 2
                                        : 1;
                                links |= code << (2 * static_cast<int>(dir));
                                strongest = std::max(strongest, *kind);
                            }
                            if (links) {
                                snapshot.road_links.push_back({x, y, links});
                                tile = strongest == road_network::road_class::arterial ? 'A'
                                     : strongest == road_network::road_class::collector
                                         ? 'C'
                                         : 'r';
                            }
                            row += tile;
                        }
                        snapshot.rows.push_back(std::move(row));
                    }
                    if (stage == citygen::layout_stage::complete) {
                        const auto directions = std::array{
                            tripoint_north, tripoint_east,  tripoint_south,
                            tripoint_west,  tripoint_above, tripoint_below};
                        for (int y = 0; y < OMAPY; ++y) {
                            for (int x = 0; x < OMAPX; ++x) {
                                for (int z : {0, 1}) {
                                    const auto p = tripoint_om_omt{x, y, z};
                                    if (!road_network::is_road(om, p)) { continue; }
                                    int links = 0;
                                    for (std::size_t i = 0; i < directions.size(); ++i) {
                                        if (road_network::linked(om, p, p + directions[i])) {
                                            links |= 1 << i;
                                        }
                                    }
                                    if (links) {
                                        snapshot.physical_road_links.push_back({x, y, z, links});
                                    }
                                }
                            }
                        }
                    }
                    const std::scoped_lock lock(reports->mutex);
                    reports->layouts[om.pos()].push_back(std::move(snapshot));
                };
        }
        if (req.placements) {
            citygen::observe_placement =
                [areas, reports](
                    const overmap& om, const city& town, citygen::property_placement property) {
                    if (!std::ranges::contains(areas, om.pos())) { return; }
                    const std::scoped_lock lock(reports->mutex);
                    reports->placements[om.pos()].push_back(
                        {town.pos, town.size, std::move(property)});
                };
        }
        generate();
    }
    const auto generation_end = std::chrono::steady_clock::now();
    std::set<tripoint_abs_omt> seen;
    std::vector<site> matches;
    out.start_object();
    out.member("format_version", 1);
    map_inspection::write_generation(out, {"natural", req.id, req.seed});
    if (req.mode == "region") {
        out.member(
            "generation_ms",
            std::chrono::duration<double, std::milli>(generation_end - generation_start).count());
    }
    write_array(out, "overmaps", [&] {
        for (const auto& area : areas) {
            auto& om = buffer.get(area);
            const auto base = project_to<coords::omt>(area);
            std::map<std::string, int> terrain_counts;
            std::map<std::string, int> special_counts;
            std::vector<std::pair<overmap_special_id, site>> rural_sites;
            std::vector<std::tuple<int, int, std::string>> unique_tiles;
            std::vector<std::string> land_cover;
            std::vector<std::string> feasible_road_rows;
            std::vector<std::tuple<int, int, std::string, int, std::string>> agriculture;
            if (req.street_layout) {
                land_cover.resize(OMAPY);
                feasible_road_rows.resize(OMAPY);
                const auto audit_rng = scoped_rng(req.seed);
                const auto subtype_cache = overmap_connection::scoped_subtype_cache();
                for (int y = 0; y < OMAPY; ++y) {
                    for (int x = 0; x < OMAPX; ++x) {
                        feasible_road_rows[y] += feasible_road_tile(om, {x, y, 0});
                    }
                }
            }
            for (int y = 0; y < OMAPY; ++y) {
                for (int x = 0; x < OMAPX; ++x) {
                    const tripoint_om_omt local(x, y, search_z);
                    const auto abs = tripoint_abs_omt(base + point(x, y), search_z);
                    const auto id = om.ter(local);
                    const auto placed = om.overmap_special_at(local);
                    const auto& type = *id->get_type_id();
                    if (req.street_layout) {
                        land_cover[y] +=
                            id->has_flag(oter_flags::wooded)                         ? 'f'
                            : id->is_lake() || id->is_river() || id->is_lake_shore() ? '~'
                            : type.id.str() == "field"
                                ? '.'
                                : ' ';
                        if (type.land_use == oter_land_use::agricultural
                            || type.id.str().starts_with("agricultural_track")) {
                            agriculture.emplace_back(
                                x, y, type.id.str(), id->get_rotation() * 90,
                                placed ? placed->str() : "");
                        }
                    }
                    if (req.id != "-"
                        && !(by_special ? placed == special : terrain_matches(req.id, id))) {
                        continue;
                    }
                    ++terrain_counts[id->get_type_id().str()];
                    if (placed) { ++special_counts[placed->str()]; }
                    if (req.street_layout && placed && placed->obj().has_flag("GLOBALLY_UNIQUE")) {
                        unique_tiles.emplace_back(x, y, placed->str());
                    }
                    if (req.street_layout && placed && !seen.contains(abs)
                        && (placed->obj().has_flag("RURAL_HOMESTEAD")
                            || placed->obj().has_flag("RURAL_ROADSIDE")
                            || placed->obj().has_flag("RURAL_INDUSTRIAL"))) {
                        auto match = map_inspection::find_site(buffer, abs);
                        seen.insert(match.segments.begin(), match.segments.end());
                        rural_sites.emplace_back(*placed, std::move(match));
                    }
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
            out.member("city_count", om.cities.size());
            if (req.mode == "region") {
                if (const auto at = reports->generation_ms.find(area);
                    at != reports->generation_ms.end()) {
                    out.member("generation_ms", at->second);
                }
                out.member("road_generation");
                out.start_object();
                if (const auto it = reports->roads.find(area); it != reports->roads.end()) {
                    for (const auto& [stage, metrics] : it->second) {
                        out.member(stage);
                        out.start_object();
                        out.member("candidates", metrics.candidates);
                        out.member("routing_attempts", metrics.routing_attempts);
                        out.member("search_expansions", metrics.expansions);
                        out.member("routes_built", metrics.routes_built);
                        out.member("routes_unresolved", metrics.routes_unresolved);
                        if (stage == "settlement_access") {
                            out.member("settlements_relocated", metrics.settlements_relocated);
                            out.member("settlements_omitted", metrics.settlements_omitted);
                        }
                        out.member("crossings_committed", metrics.crossings_committed);
                        out.member("tiles_built", metrics.tiles_built);
                        out.member("lots_served", metrics.lots_served);
                        out.member("travel_saved", metrics.travel_saved);
                        out.member("milliseconds", metrics.milliseconds);
                        out.end_object();
                    }
                }
                out.end_object();
                if (req.street_layout) {
                    out.member("land_cover", land_cover);
                    out.member("feasible_road_rows", feasible_road_rows);
                    write_array(out, "agricultural_tiles", [&] {
                        for (const auto& [x, y, id, rotation, special] : agriculture) {
                            out.start_array();
                            out.write(x);
                            out.write(y);
                            out.write(id);
                            out.write(rotation);
                            out.write(special);
                            out.end_array();
                        }
                    });
                    write_array(out, "street_layout", [&] {
                        for (const auto& snapshot : reports->layouts.at(area)) {
                            out.start_object();
                            out.member(
                                "stage",
                                snapshot.stage == citygen::layout_stage::districts ? "districts"
                                : snapshot.stage == citygen::layout_stage::streets
                                    ? "streets"
                                    : "complete");
                            out.member("districts", snapshot.districts);
                            out.member("rows", snapshot.rows);
                            out.member("road_links", snapshot.road_links);
                            if (snapshot.stage == citygen::layout_stage::complete) {
                                out.member("physical_road_links", snapshot.physical_road_links);
                            }
                            out.member("pads", snapshot.pads);
                            out.end_object();
                        }
                    });
                }
                if (req.placements) {
                    write_array(out, "placements", [&] {
                        const auto it = reports->placements.find(area);
                        if (it == reports->placements.end()) { return; }
                        for (const auto& placed : it->second) {
                            out.start_object();
                            out.member("settlement_center", placed.center);
                            out.member("settlement_size", placed.size);
                            out.member("profile", placed.property.profile);
                            out.member("role", io::enum_to_string(placed.property.role));
                            out.member("id", placed.property.id);
                            out.member("origin", xyz(placed.property.origin));
                            out.member("rotation", placed.property.rotation);
                            out.end_object();
                        }
                    });
                }
                const auto components = road_network::label_components(om);
                const auto component_at = [&](tripoint_om_omt p) {
                    const auto it = components.find(p);
                    return it == components.end() ? 0 : it->second;
                };
                if (req.street_layout || req.placements) {
                    write_array(out, "global_unique_surface", [&] {
                        for (const auto& [x, y, id] : unique_tiles) {
                            out.start_array();
                            out.write(x);
                            out.write(y);
                            out.write(id);
                            out.end_array();
                        }
                    });
                    write_array(out, "rural_sites", [&] {
                        for (const auto& [id, placed] : rural_sites) {
                            out.start_object();
                            out.member("id", id.str());
                            const auto origin = tripoint_om_omt((placed.origin - base).raw());
                            out.member("origin", xyz(origin));
                            out.member("rotation", placed.rotation);
                            write_array(out, "access", [&] {
                                if (placed.rotation < 0) { return; }
                                const auto dir = static_cast<om_direction::type>(
                                    placed.rotation / 90);
                                for (const auto& con : id->connections) {
                                    if (con.p.z() != 0 || con.connection.str() != "local_road") {
                                        continue;
                                    }
                                    const auto at = origin + om_direction::rotate(con.p, dir);
                                    out.start_object();
                                    out.member("position", xyz(at));
                                    out.member("component", component_at(at));
                                    out.end_object();
                                }
                            });
                            out.end_object();
                        }
                    });
                }
                const auto exits = om.connections_out.find(overmap_connection_id("local_road"));
                std::set<int> exit_components;
                std::set<int> reciprocal_components;
                write_array(out, "road_exits", [&] {
                    if (exits == om.connections_out.end()) { return; }
                    for (const auto& p : exits->second) {
                        const auto component = component_at(p);
                        const bool outward = road_network::exits_at(om, p);
                        if (outward) { exit_components.insert(component); }
                        out.start_object();
                        out.member("position", xyz(p));
                        out.member("component", component);
                        out.member("outward", outward);
                        bool observed = false;
                        bool wrote_approach = false;
                        int outward_links = 0;
                        int reciprocal_links = 0;
                        for (const auto dir : om_direction::all) {
                            const auto next = p + om_direction::displace(dir);
                            if (overmap::inbounds(next)) { continue; }
                            const auto bit = 1 << static_cast<int>(dir);
                            if (om.road_class_at(p, next)) { outward_links |= bit; }
                            if (!outward && !wrote_approach) {
                                const auto inward = om_direction::displace(
                                    om_direction::opposite(dir));
                                wrote_approach = true;
                                write_array(out, "approach", [&] {
                                    for (int depth = 0; depth < 6; ++depth) {
                                        out.write(om.ter(p + inward * depth).id());
                                    }
                                });
                            }
                            const auto absolute_next = project_combine(area, next);
                            const auto neighbor = project_to<coords::om>(absolute_next.xy());
                            if (!std::ranges::contains(areas, neighbor)) { continue; }
                            observed = true;
                            const auto kind =
                                buffer.road_class_at(project_combine(area, p), absolute_next);
                            if (kind) { reciprocal_links |= bit; }
                        }
                        if (observed) { out.member("reciprocal", reciprocal_links != 0); }
                        if (reciprocal_links) { reciprocal_components.insert(component); }
                        out.member("outward_links", outward_links);
                        out.member("reciprocal_links", reciprocal_links);
                        out.end_object();
                    }
                });
                out.member("road_tiles", components.size());
                int arterial_edges = 0;
                int collector_edges = 0;
                int arterial_bends = 0;
                int sewer_entrances = 0;
                int bridge_decks = 0;
                for (const auto& [p, component] : components) {
                    const auto& terrain = om.ter(p);
                    sewer_entrances += terrain.id() == oter_str_id("road_nesw_manhole");
                    bridge_decks +=
                        terrain->type_is(oter_type_id("bridge_road"))
                        || terrain->type_is(oter_type_id("dam_road"));
                    std::vector<om_direction::type> directions;
                    for (const auto dir : om_direction::all) {
                        const auto next = p + om_direction::displace(dir);
                        const auto kind = om.road_class_at(p, next);
                        if (kind == road_network::road_class::arterial) {
                            directions.push_back(dir);
                            arterial_edges += overmap::inbounds(next) && p < next;
                        } else if (kind == road_network::road_class::collector) {
                            collector_edges += overmap::inbounds(next) && p < next;
                        }
                    }
                    if (directions.size() == 2
                        && !om_direction::are_parallel(directions[0], directions[1])) {
                        ++arterial_bends;
                    }
                }
                out.member("arterial_horizontal_edges", arterial_edges);
                out.member("collector_horizontal_edges", collector_edges);
                out.member("arterial_bends", arterial_bends);
                out.member("sewer_entrances", sewer_entrances);
                out.member("bridge_deck_tiles", bridge_decks);
                write_array(out, "cities", [&] {
                    for (const auto& town : om.cities) {
                        out.start_object();
                        out.member("name", town.name);
                        out.member("center", town.pos);
                        out.member("size", town.size);
                        const auto component = component_at({town.pos, 0});
                        out.member("road_component", component);
                        out.member("island_town", om.is_island_town(town.pos));
                        out.member("reaches_local_border", exit_components.contains(component));
                        out.member("reaches_sampled_crossing",
                                   reciprocal_components.contains(component));
                        out.end_object();
                    }
                });
                write_array(out, "neighborhoods", [&] {
                    for (const auto& district : om.neighborhoods()) {
                        out.start_object();
                        out.member("profile", district.profile);
                        out.member("center", district.center);
                        out.member("spans", district.spans);
                        out.member("target_area", district.target_area);
                        out.member("attempts", district.attempts);
                        out.member("placements", district.placements);
                        out.end_object();
                    }
                });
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
    if (req.warm_repeat) {
        buffer.clear();
        const auto started = std::chrono::steady_clock::now();
        generate();
        out.member(
            "warm_generation_ms",
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                .count());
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
    initialize(req, user_dir);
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

auto source_for(const JsonObject& req) -> json_source_location {
    const auto path = req.get_string("file");
    const auto index = req.get_int("index");
    if (!path.starts_with("data/json/") || path.find("..") != std::string::npos
        || !path.ends_with(".json") || index < 0) {
        throw std::invalid_argument("Invalid map source");
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) { throw std::runtime_error("Missing source " + path); }
    JsonIn in(file, path);
    if (in.test_array()) {
        auto list = in.get_array();
        if (static_cast<size_t>(index) >= list.size()) {
            throw std::invalid_argument("Definition index out of range");
        }
        auto entry = list.get_object(index);
        entry.allow_omitted_members();
        return entry.get_member_source_location("object");
    }
    if (index != 0) { throw std::invalid_argument("Expected one source definition"); }
    auto entry = in.get_object();
    entry.allow_omitted_members();
    return entry.get_member_source_location("object");
}

void write_asset(JsonOut& out, const std::string& id) {
    const auto describe = [&](const auto& entry) {
        out.member("id", entry.id.str());
        out.member("name", entry.name());
        out.member("description", entry.description.translated());
        out.member("movement_cost", entry.movecost);
        out.member("coverage", entry.coverage);
        out.member("flags", entry.get_flags());
        if (!entry.open.is_null()) { out.member("open", entry.open.str()); }
        if (!entry.close.is_null()) { out.member("close", entry.close.str()); }
    };
    if (ter_str_id(id).is_valid()) {
        describe(ter_str_id(id).obj());
    } else if (furn_str_id(id).is_valid()) {
        describe(furn_str_id(id).obj());
    } else {
        throw std::invalid_argument("Unknown terrain or furniture " + id);
    }
}

void write_preview(const JsonObject& req, JsonOut& out) {
    if (req.has_string("asset")) {
        write_asset(out, req.get_string("asset"));
        return;
    }
    mapgen_preview::request input;
    input.id = req.get_string("id");
    const auto draft =
        req.has_object("draft") ? std::optional(req.get_object("draft")) : std::nullopt;
    if (draft) {
        input.draft = &*draft;
        input.dimensions = point_rel_omt(req.get_int("columns", 1), req.get_int("rows", 1));
    }
    const auto seed = req.get_int("seed", 1);
    const auto rotation = req.get_int("rotation", 0);
    if (seed <= 0 || rotation < 0 || rotation >= 360 || rotation % 90 != 0) {
        throw std::invalid_argument("Invalid seed or rotation");
    }
    input.seed = seed;
    input.turns = rotation / 90;
    input.nested = req.get_bool("nested", false);
    input.terrain = req.get_string("terrain", "");
    input.background = req.get_string("background", "t_floor");
    const auto src = req.has_string("file") ? std::optional(source_for(req)) : std::nullopt;
    if (src) { input.source = &*src; }
    input.grid_origin = point_rel_ms(req.get_int("x", 0), req.get_int("y", 0));
    input.position =
        tripoint_abs_omt(req.get_int("omt_x", 0), req.get_int("omt_y", 0), req.get_int("z", 0));
    if (req.has_object("neighbors")) {
        const auto neighbors = req.get_object("neighbors");
        constexpr std::array names =
            {"north",     "east",      "south",     "west",  "northeast",
             "southeast", "southwest", "northwest", "above", "below"};
        for (size_t i = 0; i < names.size(); ++i) {
            input.neighbors[i] = neighbors.get_string(names[i], "");
        }
    }
    req.read("parameters", input.parameters);
    mapbuffer buffer;
    std::vector<std::string> warnings;
    mapgen_constructor scratch(buffer, warnings, input.seed);
    mapgen_trace::capture
        trace{.categories = 15, .relative = std::nullopt, .position = std::nullopt, .segments = {}};
    // Draft validation only needs the stored spawns. Avoid tracing every cell
    // in every rotation unless the caller explicitly asks for provenance.
    const bool trace_all = req.get_bool("trace", false);
    if (!trace_all) {
        trace.categories = static_cast<unsigned>(mapgen_trace::category::encounters);
    }
    point_rel_ms size;
    const auto start = std::chrono::steady_clock::now();
    {
        const mapgen_trace::segment_scope
            capture(trace_all || draft ? &trace : nullptr, input.position);
        size = mapgen_preview::generate(scratch, input);
    }
    out.member(
        "generation_us",
        static_cast<int>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - start)
                .count()));
    out.member("id", input.id);
    out.member("seed", seed);
    out.member("width", size.x());
    out.member("height", size.y());
    int unfilled = 0;
    out.member("cells");
    out.start_array();
    for (int y = 0; y < size.y(); ++y) {
        out.start_array();
        for (int x = 0; x < size.x(); ++x) {
            const point_omt_ms p(x, y);
            out.start_object();
            const auto& id = scratch.ter(p).obj().id.str();
            if (id == "t_null") { ++unfilled; }
            out.member("terrain", id);
            if (scratch.has_furn(p)) { out.member("furniture", scratch.furn(p).id().str()); }
            out.member("move_cost", scratch.move_cost(p));
            map_inspection::write_visual(out, scratch, p);
            if (draft) {
                out.member("passable", scratch.passable(p) && !scratch.has_flag(TFLAG_NO_FLOOR, p));
                if (const auto* door =
                        map_inspection::door_state(scratch.ter(p).obj(), scratch.furn(p).obj())) {
                    out.member("door", door);
                }
                if (scratch.has_flag(TFLAG_GOES_UP, p) || scratch.has_flag(TFLAG_GOES_DOWN, p)) {
                    out.member("vertical");
                    out.start_array();
                    if (scratch.has_flag(TFLAG_GOES_UP, p)) { out.write("up"); }
                    if (scratch.has_flag(TFLAG_GOES_DOWN, p)) { out.write("down"); }
                    out.end_array();
                }
            }
            auto stack = scratch.i_at(p);
            if (!stack.empty()) {
                out.member("items");
                out.start_array();
                for (const auto* it : stack) { out.write(it->typeId().str()); }
                out.end_array();
                if (draft) {
                    out.member("charges");
                    out.start_array();
                    for (const auto* it : stack) { out.write(it->charges); }
                    out.end_array();
                }
            }
            out.end_object();
        }
        out.end_array();
    }
    out.end_array();
    out.member("vehicles");
    out.start_array();
    for (auto* v : scratch.get_vehicles()) {
        out.start_object();
        out.member("id", v->type.str());
        map_inspection::write_parts(out, *v);
        const auto pos = v->abs_ms_location() - project_to<coords::ms>(input.position);
        out.member("origin", std::array{pos.x(), pos.y()});
        out.member("rotation", units::to_degrees(v->face.dir()));
        out.member("footprint");
        out.start_array();
        for (const auto& p : v->get_points(true)) {
            const auto rel = p - project_to<coords::ms>(input.position);
            out.write(std::array{rel.x(), rel.y()});
        }
        out.end_array();
        out.end_object();
    }
    out.end_array();
    if (unfilled) {
        warnings.push_back("Cells without terrain (t_null) · " + std::to_string(unfilled));
    }
    out.member("warnings", warnings);
    if (!trace.segments.empty()) { trace.write(out); }
}

auto previews() -> int {
    test_mode = true;
    setupDebug(DebugOutput::std_err);
    PATH_INFO::init_base_path("");
    PATH_INFO::init_user_dir("/tmp/cataclysm-preview/");
    PATH_INFO::set_standard_filenames();
    if (!init_locale()) { throw std::runtime_error("Unable to initialize locale"); }
    init::initialize_content_catalog();
    get_options().init();
    init_colors();
    loading_ui ui(false);
    const on_out_of_scope cleanup([] { DynamicDataLoader::get_instance().unload_data(); });
    init::load_content_packs(ui, init::content_catalog().get_default_mods());
    if (g || world_generator) {
        throw std::logic_error("Content loading initialized a game or world factory");
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        std::ostringstream result;
        try {
            std::istringstream stream(line);
            JsonIn in(stream);
            JsonOut out(result);
            out.start_object();
            write_preview(in.get_object(), out);
            out.end_object();
        } catch (const std::exception& e) {
            result.str("");
            JsonOut out(result);
            out.start_object();
            out.member("error", e.what());
            out.end_object();
        }
        if (g || world_generator) { throw std::logic_error("Mapgen initialized game state"); }
        std::cout << result.str() << std::endl;
    }
    return 0;
}

} // namespace

auto main(int argc, char** argv) -> int {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "preview") { return previews(); }
        if (argc != 8 && argc != 10 && argc != 13
            && !((argc == 11 || argc == 12) && argv[1] == std::string_view("region"))) {
            throw std::runtime_error(
                "Expected MODE ID SEED ROTATION LIMIT USER_DIR OUTPUT "
                "[TRACE MASK [X Y Z] | CITY_SIZE CITY_SPACING [X Y] "
                "[street-layout,placements,forward,reverse,warm-repeat]]");
        }
        request req{argv[1], argv[2], number<unsigned int>(argv[3]), number<int>(argv[4]),
                    number<int>(argv[5])};
        if ((req.mode != "generate" && req.mode != "find" && req.mode != "region")
            || (req.rotation != -1
                && (req.rotation < 0 || req.rotation > 270 || req.rotation % 90 != 0))
            || (req.mode == "generate" && req.rotation < 0) || req.limit < 1
            || req.limit > max_overmaps) {
            throw std::runtime_error("Invalid mode, rotation or overmap limit");
        }
        mapgen_trace::capture trace{};
        const char* trace_file = nullptr;
        if (req.mode == "region" && argc >= 10) {
            const auto setting =
                [](std::string_view value, int low, int high) -> std::optional<int> {
                if (value == "-") { return std::nullopt; }
                const auto parsed = number<int>(value);
                if (parsed < low || parsed > high) {
                    throw std::runtime_error("Invalid city generation setting");
                }
                return parsed;
            };
            req.city_size = setting(argv[8], 4, 12);
            req.city_spacing = setting(argv[9], 2, 5);
            if (argc >= 12) {
                const auto x = number<int>(argv[10]);
                const auto y = number<int>(argv[11]);
                if (x < -10000 || x > 10000 || y < -10000 || y > 10000) {
                    throw std::runtime_error("Region center coordinates must be in [-10000,10000]");
                }
                req.center = point_abs_om{x, y};
            }
            if (argc % 2 != 0) {
                std::string_view options = argv[argc - 1];
                while (!options.empty()) {
                    const auto comma = options.find(',');
                    const auto option = options.substr(0, comma);
                    if (option == "street-layout") {
                        req.street_layout = true;
                    } else if (option == "placements") {
                        req.placements = true;
                    } else if (option == "forward" || option == "reverse") {
                        req.generation_order = option;
                    } else if (option == "warm-repeat") {
                        req.warm_repeat = true;
                    } else {
                        throw std::runtime_error("Unknown region capture mode");
                    }
                    if (comma == std::string_view::npos) { break; }
                    options.remove_prefix(comma + 1);
                }
            }
        } else if (argc >= 10) {
            trace_file = argv[8];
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
        inspect(req, argv[6], argv[7], trace_file, trace_file ? &trace : nullptr);
        return debug_has_error_been_observed() ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << "Inspector: " << error.what() << '\n';
        return 1;
    }
}
