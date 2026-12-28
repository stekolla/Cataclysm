#include "regional_settings.h"

#include "consistency_report.h"
#include "debug.h"
#include "int_id.h"
#include "json.h"
#include "mapgen/map_extras.h"
#include "overmap/overmap_special.h"
#include "overmap/unique_site_batch.h"
#include "rng.h"
#include "string_formatter.h"
#include "string_id.h"

#include <algorithm>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

ter_furn_id::ter_furn_id(): ter(t_null), furn(f_null) {}

namespace {

constexpr auto baseline_id = "default";
std::optional<mapgen_settings> baseline;

template <typename T>
void read_required(const JsonObject& jo, const std::string& member, T& result) {
    if (!jo.read(member, result)) { jo.throw_error(string_format("%s required", member)); }
}

template <typename Weight>
void read_weights(const JsonObject& jo, std::map<std::string, Weight>& weights) {
    for (const JsonMember member : jo) {
        if (member.is_comment()) { continue; }
        if constexpr (std::is_same_v<Weight, int>) {
            weights.emplace(member.name(), member.get_int());
        } else {
            weights.emplace(member.name(), member.get_float());
        }
    }
}

void load_buildings(const JsonObject& jo, building_bin& buildings) {
    for (const JsonMember member : jo) {
        if (!member.is_comment()) {
            buildings.add(overmap_special_id(member.name()), member.get_int());
        }
    }
}

void load_field_coverage(const JsonObject& jo, groundcover_extra& config) {
    double coverage;
    read_required(jo, "percent_coverage", coverage);
    config.mpercent_coverage = static_cast<int>(coverage * 10000.0);
    read_required(jo, "default_ter", config.default_ter_str);
    read_weights(jo.get_object("other"), config.percent_str);

    double boost_chance;
    if (jo.read("boost_chance", boost_chance) && boost_chance != 0.0) {
        config.boost_chance = static_cast<int>(boost_chance * 10000.0);
        read_required(jo, "boosted_percent_coverage", coverage);
        config.boosted_mpercent_coverage = static_cast<int>(coverage * 10000.0);
        read_required(jo, "boosted_other_percent", coverage);
        config.boosted_other_mpercent = static_cast<int>(coverage * 10000.0);
        read_weights(jo.get_member("boosted_other").get_object(), config.boosted_percent_str);
    }
}

void load_forest_composition(const JsonObject& jo, forest_mapgen_settings& config) {
    for (const JsonMember member : jo) {
        if (member.is_comment()) { continue; }
        const JsonObject entry = member.get_object();
        auto& biome = config.unfinalized_biomes[member.name()];
        read_required(entry, "sparseness_adjacency_factor", biome.sparseness_adjacency_factor);
        read_required(entry, "item_group", biome.item_group);
        read_required(entry, "item_group_chance", biome.item_group_chance);
        read_required(entry, "item_spawn_iterations", biome.item_spawn_iterations);
        read_weights(entry.get_member("groundcover").get_object(), biome.unfinalized_groundcover);
        for (const JsonMember component : entry.get_member("components").get_object()) {
            if (component.is_comment()) { continue; }
            const JsonObject data = component.get_object();
            auto& result = biome.unfinalized_biome_components[component.name()];
            read_required(data, "chance", result.chance);
            read_required(data, "sequence", result.sequence);
            read_weights(data.get_member("types").get_object(), result.unfinalized_types);
        }
        for (const JsonMember furniture : entry.get_member("terrain_furniture").get_object()) {
            if (furniture.is_comment()) { continue; }
            const JsonObject data = furniture.get_object();
            auto& result = biome.unfinalized_terrain_dependent_furniture[furniture.name()];
            read_required(data, "chance", result.chance);
            read_weights(data.get_member("furniture").get_object(), result.unfinalized_furniture);
        }
    }
}

void load_forest_trail(const JsonObject& jo, forest_trail_settings& config) {
    read_required(jo, "chance", config.chance);
    read_required(jo, "border_point_chance", config.border_point_chance);
    read_required(jo, "minimum_forest_size", config.minimum_forest_size);
    read_required(jo, "random_point_min", config.random_point_min);
    read_required(jo, "random_point_max", config.random_point_max);
    read_required(jo, "random_point_size_scalar", config.random_point_size_scalar);
    read_required(jo, "trailhead_chance", config.trailhead_chance);
    read_required(jo, "trailhead_road_distance", config.trailhead_road_distance);
    read_required(jo, "trail_center_variance", config.trail_center_variance);
    read_required(jo, "trail_width_offset_min", config.trail_width_offset_min);
    read_required(jo, "trail_width_offset_max", config.trail_width_offset_max);
    read_weights(jo.get_member("trail_terrain").get_object(), config.unfinalized_trail_terrain);
    load_buildings(jo.get_member("trailheads").get_object(), config.trailheads);
}

void load_overmap_forest(const JsonObject& jo, overmap_forest_settings& config) {
    read_required(jo, "noise_threshold_forest", config.noise_threshold_forest);
    read_required(jo, "noise_threshold_forest_thick", config.noise_threshold_forest_thick);
    read_required(
        jo, "noise_threshold_swamp_adjacent_water", config.noise_threshold_swamp_adjacent_water);
    read_required(jo, "noise_threshold_swamp_isolated", config.noise_threshold_swamp_isolated);
    read_required(
        jo, "river_floodplain_buffer_distance_min", config.river_floodplain_buffer_distance_min);
    read_required(
        jo, "river_floodplain_buffer_distance_max", config.river_floodplain_buffer_distance_max);
}

void load_overmap_lake(const JsonObject& jo, overmap_lake_settings& config) {
    read_required(jo, "noise_threshold_lake", config.noise_threshold_lake);
    read_required(jo, "lake_size_min", config.lake_size_min);
    read_required(jo, "lake_depth", config.lake_depth);
    jo.read("lake_surface_column_oters", config.lake_surface_column_oters);
    jo.read("lake_shore_column_oters", config.lake_shore_column_oters);
    for (const std::string id : jo.get_member("shore_extendable_overmap_terrain").get_array()) {
        config.unfinalized_shore_extendable_overmap_terrain.push_back(id);
    }
    for (const JsonObject entry :
         jo.get_member("shore_extendable_overmap_terrain_aliases").get_array()) {
        shore_extendable_overmap_terrain_alias alias;
        entry.read("om_terrain", alias.overmap_terrain);
        entry.read("alias", alias.alias);
        alias.match_type =
            entry.get_enum_value<ot_match_type>("om_terrain_match_type", ot_match_type::contains);
        config.shore_extendable_overmap_terrain_aliases.push_back(std::move(alias));
    }
}

void load_city(const JsonObject& jo, city_settings& config) {
    jo.read("city_size", config.city_size);
    jo.read("city_spacing", config.city_spacing);
    config.neighborhoods.load(jo);
}

auto load_isolated_city_special_settings(const JsonObject& jo) -> isolated_city_special_settings {
    auto settings = isolated_city_special_settings();
    jo.read("special", settings.special);
    jo.read("placement", settings.placement);
    jo.read("min_city_size", settings.min_city_size);
    jo.read("max_city_size", settings.max_city_size);
    jo.read("min_island_radius", settings.min_island_radius);
    jo.read("max_island_radius", settings.max_island_radius);
    jo.read("chance", settings.chance);
    return settings;
}

auto load_isolated_city_special_settings_array(
    const JsonObject& jo, const std::string& member,
    std::vector<isolated_city_special_settings>& settings) -> void {
    if (!jo.has_array(member)) { return; }
    settings.clear();
    for (const JsonObject entry : jo.get_array(member)) {
        settings.push_back(load_isolated_city_special_settings(entry));
    }
}

auto load_isolated_city_settings(const JsonObject& jo, isolated_city_settings& settings) -> void {
    jo.read("enabled", settings.enabled);
    jo.read("city_size", settings.city_size);
    jo.read("min_city_size", settings.min_city_size);
    jo.read("max_city_size", settings.max_city_size);
    jo.read("city_spacing", settings.city_spacing);
    jo.read("island_radius", settings.island_radius);
    jo.read("shore_width", settings.shore_width);
    jo.read("land_padding", settings.land_padding);
    jo.read("road_padding", settings.road_padding);
    jo.read("coastline_variance", settings.coastline_variance);
    jo.read("register_city", settings.register_city);
    jo.read("base_oter", settings.base_oter);
    jo.read("land_oter", settings.land_oter);
    jo.read("shore_oter", settings.shore_oter);
    jo.read("center_oter", settings.center_oter);
    jo.read("road_connection", settings.road_connection);
    load_isolated_city_special_settings_array(jo, "required_specials", settings.required_specials);
    load_isolated_city_special_settings_array(jo, "optional_specials", settings.optional_specials);
}

auto check_isolated_city_settings(consistency_report& rep, const mapgen_settings& settings)
    -> void {
    const auto& config = settings.isolated_city;
    if (!config.enabled) { return; }

    const auto check_required_oter = [&rep](const char* member, const oter_str_id& id) {
        if (!id.is_valid()) {
            rep.warn("isolated_city.%s references unknown overmap terrain \"%s\"", member,
                     id.str());
        }
    };
    const auto check_optional_oter = [&rep](const char* member, const oter_str_id& id) {
        if (!id.str().empty() && !id.is_valid()) {
            rep.warn("isolated_city.%s references unknown overmap terrain \"%s\"", member,
                     id.str());
        }
    };

    const auto base_oter =
        config.base_oter.str().empty() ? settings.default_oter : config.base_oter;
    check_required_oter("base_oter", base_oter);
    check_required_oter("land_oter", config.land_oter);
    check_required_oter("center_oter", config.center_oter);
    check_optional_oter("shore_oter", config.shore_oter);

    if (!config.road_connection.is_valid()) {
        rep.warn("isolated_city.road_connection references unknown overmap connection \"%s\"",
                 config.road_connection.str());
    }

    const auto check_anchor =
        [&rep](const char* member, const isolated_city_special_settings& anchor) {
            if (!anchor.special.is_valid()) {
                rep.warn("isolated_city.%s references unknown overmap special \"%s\"", member,
                         anchor.special.str());
            }
            if (anchor.placement != "center" && anchor.placement != "land"
                && anchor.placement != "shore") {
                rep.warn("isolated_city.%s uses invalid placement \"%s\"", member,
                         anchor.placement);
            }
            if (anchor.min_city_size < 0) {
                rep.warn("isolated_city.%s min_city_size must be 0 or greater", member);
            }
            if (anchor.max_city_size < -1) {
                rep.warn("isolated_city.%s max_city_size must be -1 or greater", member);
            }
            if (anchor.max_city_size >= 0 && anchor.max_city_size < anchor.min_city_size) {
                rep.warn("isolated_city.%s max_city_size must be greater than or equal to "
                         "min_city_size",
                         member);
            }
            if (anchor.min_island_radius < 0) {
                rep.warn("isolated_city.%s min_island_radius must be 0 or greater", member);
            }
            if (anchor.max_island_radius < -1) {
                rep.warn("isolated_city.%s max_island_radius must be -1 or greater", member);
            }
            if (anchor.max_island_radius >= 0
                && anchor.max_island_radius < anchor.min_island_radius) {
                rep.warn("isolated_city.%s max_island_radius must be greater than or equal to "
                         "min_island_radius",
                         member);
            }
            if (anchor.chance < 0 || anchor.chance > 100) {
                rep.warn("isolated_city.%s chance must be between 0 and 100", member);
            }
        };
    for (const auto& anchor : config.required_specials) {
        check_anchor("required_specials", anchor);
    }
    for (const auto& anchor : config.optional_specials) {
        check_anchor("optional_specials", anchor);
    }

    if (config.city_size < -1) { rep.warn("isolated_city.city_size must be -1 or greater"); }
    if (config.min_city_size < 1) { rep.warn("isolated_city.min_city_size must be 1 or greater"); }
    if (config.max_city_size < -1) {
        rep.warn("isolated_city.max_city_size must be -1 or greater");
    }
    if (config.max_city_size >= 0 && config.max_city_size < config.min_city_size) {
        rep.warn(
            "isolated_city.max_city_size must be greater than or equal to "
            "min_city_size");
    }
    if (config.city_spacing < -1) { rep.warn("isolated_city.city_spacing must be -1 or greater"); }
    if (config.island_radius < -1) {
        rep.warn("isolated_city.island_radius must be -1 or greater");
    }
    if (config.shore_width < 0) { rep.warn("isolated_city.shore_width must be 0 or greater"); }
    if (config.land_padding < -1) { rep.warn("isolated_city.land_padding must be -1 or greater"); }
    if (config.road_padding < -1) { rep.warn("isolated_city.road_padding must be -1 or greater"); }
    if (config.coastline_variance < -1) {
        rep.warn("isolated_city.coastline_variance must be -1 or greater");
    }
}

} // namespace

auto get_mapgen_settings() -> const mapgen_settings& { return baseline.value(); }

void load_mapgen_settings(const JsonObject& jo) {
    if (jo.get_string("id") != baseline_id || baseline) {
        jo.throw_error("Expected a single region_settings definition with id 'default'");
    }

    auto config = mapgen_settings();
    read_required(jo, "default_oter", config.default_oter);
    read_required(jo, "river_scale", config.river_scale);
    read_required(jo, "base_weather", config.base_weather);
    for (const JsonArray pair : jo.get_member("default_groundcover").get_array()) {
        if (!config.default_groundcover_str.add(ter_str_id(pair.get_string(0)), pair.get_int(1))) {
            jo.throw_error(
                "default_groundcover requires pairs of terrain id and nonnegative weight");
        }
    }
    if (config.default_groundcover_str.get_weight() <= 0) {
        jo.throw_error("default_groundcover requires a positive total weight");
    }

    load_field_coverage(jo.get_member("field_coverage").get_object(), config.field_coverage);
    load_forest_composition(
        jo.get_member("forest_mapgen_settings").get_object(), config.forest_composition);
    load_forest_trail(jo.get_member("forest_trail_settings").get_object(), config.forest_trail);
    load_overmap_forest(
        jo.get_member("overmap_forest_settings").get_object(), config.overmap_forest);
    load_overmap_lake(jo.get_member("overmap_lake_settings").get_object(), config.overmap_lake);
    load_city(jo.get_member("city").get_object(), config.city_spec);
    const JsonObject population = jo.get_object("omt_population");
    for (const JsonMember entry : population.get_object("contexts")) {
        if (entry.is_comment()) { continue; }
        const JsonObject definition = entry.get_object();
        auto& context = config.population_contexts[entry.name()];
        if (definition.has_object("background")) {
            context.background.deserialize(definition.get_object("background"));
        }
        if (definition.has_object("wildlife")) {
            context.wildlife.deserialize(definition.get_object("wildlife"));
        }
        context.proximity = definition.get_bool("proximity", false);
        context.use_neighborhood_group = definition.get_bool("neighborhood_group", false);
        context.use_neighborhood_count = definition.get_bool("neighborhood_count", false);
    }
    for (const JsonMember entry : population.get_object("neighborhoods")) {
        if (!entry.is_comment()) {
            config.neighborhood_populations[entry.name()].deserialize(entry.get_object());
        }
    }
    if (jo.has_object("isolated_city")) {
        load_isolated_city_settings(jo.get_object("isolated_city"), config.isolated_city);
    }

    for (const JsonMember group : jo.get_member("map_extras").get_object()) {
        if (group.is_comment()) { continue; }
        const JsonObject data = group.get_object();
        auto& extras = config.extras[group.name()];
        read_required(data, "chance", extras.chance);
        for (const JsonMember member : data.get_member("extras").get_object()) {
            if (!member.is_comment()) { extras.values.add(member.name(), member.get_int()); }
        }
    }

    const JsonObject flags = jo.get_member("overmap_feature_flag_settings").get_object();
    for (const std::string flag : flags.get_member("blacklist").get_array()) {
        config.overmap_feature_flag.blacklist.insert(flag);
    }
    for (const std::string flag : flags.get_member("whitelist").get_array()) {
        config.overmap_feature_flag.whitelist.insert(flag);
    }

    const JsonObject assets = jo.get_member("terrain_and_furniture").get_object();
    for (const JsonMember entry : assets.get_member("terrain").get_object()) {
        if (!entry.is_comment()) {
            read_weights(entry.get_object(), config.assets.unfinalized_terrain[entry.name()]);
        }
    }
    for (const JsonMember entry : assets.get_member("furniture").get_object()) {
        if (!entry.is_comment()) {
            read_weights(entry.get_object(), config.assets.unfinalized_furniture[entry.name()]);
        }
    }

    baseline.emplace(std::move(config));
}

void finalize_mapgen_settings() {
    if (!baseline) { throw std::runtime_error("Missing shared map generation settings (default)"); }
    if (!baseline->base_weather.is_valid()) {
        throw std::runtime_error(string_format(
            "Unknown base weather '%s' in map generation settings", baseline->base_weather.str()));
    }
    baseline->finalize();
}

void reset_mapgen_settings() {
    overmap_unique_sites::reset_world_cache();
    baseline.reset();
}

void groundcover_extra::finalize() // FIXME: return bool for failure
{
    default_ter = ter_id(default_ter_str);

    ter_furn_id tf_id;
    int wtotal = 0;
    int btotal = 0;

    for (std::map<std::string, double>::const_iterator it = percent_str.begin();
         it != percent_str.end(); ++it) {
        tf_id.ter = t_null;
        tf_id.furn = f_null;
        if (it->second < 0.0001) { continue; }
        const ter_str_id tid(it->first);
        const furn_str_id fid(it->first);
        if (tid.is_valid()) {
            tf_id.ter = tid.id();
        } else if (fid.is_valid()) {
            tf_id.furn = fid.id();
        } else {
            debugmsg("No clue what '%s' is!  No such terrain or furniture", it->first.c_str());
            continue;
        }
        wtotal += static_cast<int>(it->second * 10000.0);
        weightlist[wtotal] = tf_id;
    }

    for (std::map<std::string, double>::const_iterator it = boosted_percent_str.begin();
         it != boosted_percent_str.end(); ++it) {
        tf_id.ter = t_null;
        tf_id.furn = f_null;
        if (it->second < 0.0001) { continue; }
        const ter_str_id tid(it->first);
        const furn_str_id fid(it->first);

        if (tid.is_valid()) {
            tf_id.ter = tid.id();
        } else if (fid.is_valid()) {
            tf_id.furn = fid.id();
        } else {
            debugmsg("No clue what '%s' is!  No such terrain or furniture", it->first.c_str());
            continue;
        }
        btotal += static_cast<int>(it->second * 10000.0);
        boosted_weightlist[btotal] = tf_id;
    }

    if (wtotal > 1000000) {
        std::stringstream ss;
        for (auto it = percent_str.begin(); it != percent_str.end(); ++it) {
            if (it != percent_str.begin()) { ss << '+'; }
            ss << it->second;
        }
        debugmsg("plant coverage total (%s=%de-4) exceeds 100%%", ss.str(), wtotal);
    }
    if (btotal > 1000000) {
        std::stringstream ss;
        for (auto it = boosted_percent_str.begin(); it != boosted_percent_str.end(); ++it) {
            if (it != boosted_percent_str.begin()) { ss << '+'; }
            ss << it->second;
        }
        debugmsg("boosted plant coverage total (%s=%de-4) exceeds 100%%", ss.str(), btotal);
    }

    tf_id.furn = f_null;
    tf_id.ter = default_ter;
    weightlist[1000000] = tf_id;
    boosted_weightlist[1000000] = tf_id;

    percent_str.clear();
    boosted_percent_str.clear();
}

ter_furn_id groundcover_extra::pick(bool boosted) const {
    if (boosted) { return boosted_weightlist.lower_bound(rng(0, 1000000))->second; }
    return weightlist.lower_bound(rng(0, 1000000))->second;
}

void forest_biome_component::finalize() {
    for (const std::pair<const std::string, int>& pr : unfinalized_types) {
        ter_furn_id tf_id;
        tf_id.ter = t_null;
        tf_id.furn = f_null;
        const ter_str_id tid(pr.first);
        const furn_str_id fid(pr.first);
        if (tid.is_valid()) {
            tf_id.ter = tid.id();
        } else if (fid.is_valid()) {
            tf_id.furn = fid.id();
        } else {
            continue;
        }
        types.add(tf_id, pr.second);
    }
}

void forest_biome_terrain_dependent_furniture::finalize() {
    for (const std::pair<const std::string, int>& pr : unfinalized_furniture) {
        const furn_str_id fid(pr.first);
        if (!fid.is_valid()) { continue; }
        furniture.add(fid.id(), pr.second);
    }
}

ter_furn_id forest_biome::pick() const {
    // Iterate through the biome components (which have already been put into sequence), roll for
    // the one_in chance that component contributes a feature, and if so pick that feature and
    // return it. If a given component does not roll as success, proceed to the next feature in
    // sequence until a feature is picked or none are picked, in which case an empty feature is
    // returned.
    const ter_furn_id* result = nullptr;
    for (auto& pr : biome_components) {
        if (one_in(pr.chance)) {
            result = pr.types.pick();
            break;
        }
    }

    if (result == nullptr) { return ter_furn_id(); }

    return *result;
}

void forest_biome::finalize() {
    for (auto& pr : unfinalized_biome_components) {
        pr.second.finalize();
        biome_components.push_back(pr.second);
    }

    std::sort(biome_components.begin(), biome_components.end(),
              [](const forest_biome_component& a, const forest_biome_component& b) {
                  return a.sequence < b.sequence;
              });

    for (const std::pair<const std::string, int>& pr : unfinalized_groundcover) {
        const ter_str_id tid(pr.first);
        if (!tid.is_valid()) { continue; }
        groundcover.add(tid.id(), pr.second);
    }

    for (auto& pr : unfinalized_terrain_dependent_furniture) {
        pr.second.finalize();
        const ter_id t(pr.first);
        terrain_dependent_furniture[t] = pr.second;
    }
}

void forest_mapgen_settings::finalize() {
    for (auto& pr : unfinalized_biomes) {
        pr.second.finalize();
        const oter_id ot(pr.first);
        biomes[ot] = pr.second;
    }
}

void forest_trail_settings::finalize() {
    for (const std::pair<const std::string, int>& pr : unfinalized_trail_terrain) {
        const ter_str_id tid(pr.first);
        if (!tid.is_valid()) {
            debugmsg("Tried to add invalid terrain %s to forest_trail_settings trail_terrain.",
                     tid.c_str());
            continue;
        }
        trail_terrain.add(tid.id(), pr.second);
    }

    trailheads.finalize();
}

void overmap_lake_settings::finalize() {
    const auto check_column_oters =
        [](const std::vector<oter_str_id>& oters, const std::string& member) {
            for (const auto& oter : oters) {
                if (!oter.is_valid()) {
                    debugmsg("Tried to add invalid overmap terrain %s to overmap_lake_settings %s.",
                             oter.c_str(), member.c_str());
                }
            }
        };

    check_column_oters(lake_surface_column_oters, "lake_surface_column_oters");
    check_column_oters(lake_shore_column_oters, "lake_shore_column_oters");

    for (const std::string& oid : unfinalized_shore_extendable_overmap_terrain) {
        const oter_str_id ot(oid);
        if (!ot.is_valid()) {
            debugmsg(
                "Tried to add invalid overmap terrain %s to overmap_lake_settings shore_extendable_overmap_terrain.",
                ot.c_str());
            continue;
        }
        shore_extendable_overmap_terrain.emplace_back(ot.id());
    }

    for (shore_extendable_overmap_terrain_alias& alias : shore_extendable_overmap_terrain_aliases) {
        if (std::find(shore_extendable_overmap_terrain.begin(),
                      shore_extendable_overmap_terrain.end(), alias.alias)
            == shore_extendable_overmap_terrain.end()) {
            debugmsg(
                " %s was referenced as an alias in overmap_lake_settings shore_extendable_overmap_terrain_alises, but the value is not present in the shore_extendable_overmap_terrain.",
                alias.alias.c_str());
            continue;
        }
    }
}

void mapgen_asset_distributions::finalize() {
    for (auto const& template_pr : unfinalized_terrain) {
        const ter_str_id template_tid(template_pr.first);
        if (!template_tid.is_valid()) {
            debugmsg(
                "Tried to add invalid mapgen template terrain %s to terrain_and_furniture terrain.",
                template_tid.c_str());
            continue;
        }
        for (auto const& actual_pr : template_pr.second) {
            const ter_str_id tid(actual_pr.first);
            if (!tid.is_valid()) {
                debugmsg(
                    "Tried to add invalid mapgen terrain %s to terrain_and_furniture terrain template %s.",
                    tid.c_str(), template_tid.c_str());
                continue;
            }
            terrain[template_tid.id()].add(tid.id(), actual_pr.second);
        }
    }

    for (auto const& template_pr : unfinalized_furniture) {
        const furn_str_id template_fid(template_pr.first);
        if (!template_fid.is_valid()) {
            debugmsg(
                "Tried to add invalid mapgen template furniture %s to terrain_and_furniture furniture.",
                template_fid.c_str());
            continue;
        }
        for (auto const& actual_pr : template_pr.second) {
            const furn_str_id fid(actual_pr.first);
            if (!fid.is_valid()) {
                debugmsg(
                    "Tried to add invalid mapgen furniture %s to terrain_and_furniture furniture template %s.",
                    fid.c_str(), template_fid.c_str());
                continue;
            }
            furniture[template_fid.id()].add(fid.id(), actual_pr.second);
        }
    }
}

ter_id mapgen_asset_distributions::resolve(const ter_id& tid) const {
    ter_id result = tid;
    auto distribution = terrain.find(result);
    while (distribution != terrain.end()) {
        result = *distribution->second.pick();
        distribution = terrain.find(result);
    }
    return result;
}

furn_id mapgen_asset_distributions::resolve(const furn_id& fid) const {
    furn_id result = fid;
    auto distribution = furniture.find(result);
    while (distribution != furniture.end()) {
        result = *distribution->second.pick();
        distribution = furniture.find(result);
    }
    return result;
}

void mapgen_settings::finalize() {
    for (const auto& entry : default_groundcover_str) {
        default_groundcover.add(entry.obj.id(), entry.weight);
    }
    default_groundcover_str.clear();
    field_coverage.finalize();
    city_spec.neighborhoods.finalize();
    forest_composition.finalize();
    forest_trail.finalize();
    overmap_lake.finalize();
    assets.finalize();
}

void building_bin::add(const overmap_special_id& building, int weight) {
    if (finalized) {
        debugmsg("Tried to add special %s to a finalized building bin", building.c_str());
        return;
    }

    unfinalized_buildings[building] = weight;
}

overmap_special_id building_bin::pick() const {
    if (!finalized) {
        debugmsg("Tried to pick a special out of a non-finalized bin");
        return overmap_special_id("null");
    }

    const auto* result = buildings.pick();
    if (!result) { return overmap_special_id("null"); }
    return *result;
}

void building_bin::clear() {
    finalized = false;
    buildings.clear();
    unfinalized_buildings.clear();
    all.clear();
}

void building_bin::finalize() {
    if (finalized) {
        debugmsg(
            "Tried to finalize a finalized bin (that's a code-side error which can't be fixed with jsons)");
        return;
    }
    // Empty bins are valid — pick() returns null_special, causing no building to be placed.

    for (const std::pair<const overmap_special_id, int>& pr : unfinalized_buildings) {
        overmap_special_id current_id = pr.first;
        if (!current_id.is_valid()) {
            // First, try to convert oter to special
            oter_type_str_id converted_id(pr.first.str());
            if (!converted_id.is_valid()) {
                debugmsg(
                    "Tried to add city building %s, but it is neither a special nor a terrain type",
                    pr.first.c_str());
                continue;
            } else {
                all.emplace_back(pr.first.str());
            }
            current_id = overmap_specials::create_building_from(converted_id);
        }
        buildings.add(current_id, pr.second);
    }

    finalized = true;
}

void check_mapgen_settings() {
    const auto& settings = get_mapgen_settings();
    consistency_report rep;
    const auto check_population = [&](const std::string& id, const overmap_static_spawns& pop) {
        if (pop.group && !pop.group.is_valid()) {
            rep.warn("population '%s' uses unknown monster group '%s'", id, pop.group);
        }
    };
    for (const auto& [id, context] : settings.population_contexts) {
        check_population(id, context.background);
        check_population(id, context.wildlife);
    }
    for (const auto& [id, population] : settings.neighborhood_populations) {
        check_population(id, population);
        if (!settings.city_spec.neighborhoods.profiles.contains(id)) {
            rep.warn("population '%s' has no settlement neighborhood profile", id);
        }
    }
    for (const auto& [id, profile] : settings.city_spec.neighborhoods.profiles) {
        if (!settings.neighborhood_populations.contains(id)) {
            rep.warn("settlement neighborhood '%s' has no population profile", id);
        }
    }
    for (const auto& [extras_group, extras] : settings.extras) {
        for (const auto& [extra_id, extra_weight] : extras.values) {
            string_id<map_extra> id(extra_id);
            if (!id.is_valid()) { rep.warn("defines unknown map extra '%s'", id); }
        }
    }
    check_isolated_city_settings(rep, settings);
    if (!rep.is_empty()) { debugmsg(rep.format("region_settings", baseline_id)); }
}
