#include "avatar.h"
#include "catalua_effects.h"
#include "computer.h"
#include "debug.h"
#include "dialogue.h"
#include "enum_conversions.h"
#include "enums.h"
#include "game.h"
#include "game/creature_lookup.h"
#include "game/mission_item.h"
#include "item.h"
#include "json.h"
#include "line.h"
#include "map/mapbuffer.h"
#include "map/mapdata.h"
#include "map_iterator.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_functions.h"
#include "messages.h"
#include "mission.h"
#include "mission_plan.h"
#include "npc.h"
#include "overmap/om_direction.h"
#include "overmap/omdata.h"
#include "overmap/overmap.h"
#include "overmap/overmap_special.h"
#include "overmap/overmapbuffer.h"
#include "overmap/regional_plan.h"
#include "overmap/site_location.h"
#include "point.h"
#include "popup.h"
#include "rng.h"
#include "translations.h"
#include "type_id.h"

#include <algorithm>
#include <cassert>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

static tripoint_abs_omt reveal_destination(
    const std::vector<std::string>& types, overmapbuffer& omb) {
    const tripoint_abs_omt your_pos = get_player_character().abs_omt_pos();

    omt_find_params params{};
    for (const auto& type : types) { params.types.emplace_back(type, ot_match_type::type); }
    params.search_range = {0, rng(40, 80)};
    params.search_layers = std::nullopt;

    const tripoint_abs_omt center_pos = omb.find_random(your_pos, params);

    if (center_pos != overmap::invalid_tripoint) {
        omb.reveal(center_pos, 2);
        return center_pos;
    }

    return overmap::invalid_tripoint;
}

static void reveal_target(mission* miss, const std::vector<std::string>& omter_ids) {
    const npc* p = ::find_npc(miss->get_npc_id());
    if (p == nullptr) {
        debugmsg("couldn't find an NPC!");
        return;
    }

    auto& omb = get_overmapbuffer(miss->get_dimension());
    const tripoint_abs_omt destination = reveal_destination(omter_ids, omb);
    if (destination != overmap::invalid_tripoint) {
        const oter_id oter = omb.ter(destination);
        add_msg(_("%s has marked the only %s known to them on your map."), p->name,
                oter->get_name());
        miss->set_target(destination);
        if (one_in(3)
            && mission_util::reveal_road(::get_avatar().abs_omt_pos(), destination, omb)) {
            add_msg(_("%s also marks the road that leads to it…"), p->name);
        }
    }
}

bool mission_util::reveal_road(
    const tripoint_abs_omt& source, const tripoint_abs_omt& dest, overmapbuffer& omb) {
    const tripoint_abs_omt source_road = omb.find_road_for_reveal(source);
    const tripoint_abs_omt dest_road = omb.find_road_for_reveal(dest);

    omt_route_params route_params;
    route_params.popup = make_shared_fast<throbber_popup>(_("Please wait…"));

    return omb.reveal_route(source_road, dest_road, route_params);
}

/**
 * Reveal the cloest overmap terrain of a type and return the its location
 */
tripoint_abs_omt mission_util::reveal_om_ter(
    const std::string& omter, int reveal_rad, bool must_see, overmapbuffer& omb, int target_z) {
    omt_find_params find_params{};
    find_params.types.emplace_back(omter, ot_match_type::type);
    find_params.search_range = {0, 0};
    // TODO: Determine if search_layers can be safely constrained to { target_z, target_z }
    find_params.search_layers = omt_find_all_layers;
    find_params.seen = must_see ? std::make_optional(true) : std::nullopt;

    // Missions are normally on z-level 0, but allow an optional argument.
    tripoint_abs_omt loc = get_player_character().abs_omt_pos();
    loc.z() = target_z;
    // Check the immediate neighborhood before searching distant overmaps for more
    // matches. A unique headquarters may only have one tile of the requested type.
    find_params.search_range.second = 4;
    auto place = omb.find_closest(loc, find_params);
    if (place == overmap::invalid_tripoint) {
        find_params.search_range.second = 0;
        place = omb.find_closest(loc, find_params);
    }
    if (place != overmap::invalid_tripoint && reveal_rad >= 0) { omb.reveal(place, reveal_rad); }
    return place;
}

/**
 * Given a (valid!) city reference, select a random house within the city borders.
 * @return global overmap terrain coordinates of the house.
 */
static tripoint_abs_omt random_house_in_city(const city_reference& cref, overmapbuffer& omb) {
    // TODO: fix point types
    const tripoint_abs_omt city_center_omt = project_to<coords::omt>(cref.abs_sm_pos);
    std::vector<tripoint_abs_omt> valid;
    for (const tripoint_abs_omt& p : points_in_radius(city_center_omt, cref.city->size)) {
        if (omb.check_ot("house", ot_match_type::prefix, p)) { valid.push_back(p); }
    }
    return random_entry(valid, city_center_omt); // center of the city is a good fallback
}

tripoint_abs_omt mission_util::random_house_in_closest_city(overmapbuffer& omb) {
    Character& player_character = get_player_character();
    // TODO: fix point types
    const tripoint_abs_sm center(player_character.abs_sm_pos());
    const city_reference cref = omb.closest_city(center);
    if (!cref) {
        debugmsg("could not find closest city");
        return ::get_avatar().abs_omt_pos();
    }
    return random_house_in_city(cref, omb);
}

tripoint_abs_omt mission_util::target_closest_lab_entrance(
    const tripoint_abs_omt& origin, int reveal_rad, mission* miss) {
    auto& omb = get_overmapbuffer(miss->get_dimension());
    omt_find_params find_params;
    find_params.types.emplace_back("lab_stairs", ot_match_type::contains);
    find_params.search_range = {0, 0};
    find_params.search_layers = std::nullopt;

    // Get the surface locations for labs and for spaces above hidden lab stairs.
    tripoint_abs_omt surface = omb.find_closest(tripoint_abs_omt(origin.xy(), 0), find_params);

    find_params.types.front().first = "hidden_lab_stairs";
    tripoint_abs_omt underground = omb.find_closest(tripoint_abs_omt(origin.xy(), -1), find_params);

    tripoint_abs_omt closest;
    if (square_dist(surface.xy(), origin.xy()) <= square_dist(underground.xy(), origin.xy())) {
        closest = surface;
    } else {
        closest = underground;
    }

    if (closest == overmap::invalid_tripoint) { return closest; }

    // Reveal / Target surface regardless
    closest = tripoint_abs_omt(closest.xy(), 0);
    if (reveal_rad >= 0) { omb.reveal(closest, reveal_rad); }
    miss->set_target(closest);
    return closest;
}

static overmapbuffer& get_omb_for_params(const mission_target_params& params) {
    if (params.mission_pointer) {
        return get_overmapbuffer(params.mission_pointer->get_dimension());
    }
    if (params.guy) { return get_overmapbuffer(params.guy->get_dimension()); }
    return get_overmapbuffer(get_avatar().get_dimension());
}

static auto working_terminal(overmapbuffer& omb, const tripoint_abs_ms& pos) -> computer* {
    auto& buffer = MAPBUFFER_REGISTRY.get(omb.get_dimension_id());
    const auto lookup = mapbuffer_lookup_options{.mode = mapbuffer_lookup_mode::load_or_generate};
    const auto terrain = buffer.get_ter(pos, lookup);
    return terrain && terrain->obj().has_flag("CONSOLE")
             ? buffer.get_computer(pos, lookup)
             : nullptr;
}

using terminal_lookup = std::function<computer*(overmapbuffer&, const tripoint_abs_omt&)>;

static std::optional<tripoint_abs_omt> find_or_create_om_terrain(
    const tripoint_abs_omt& origin_pos, const mission_target_params& params,
    const terminal_lookup& required_terminal = {}, bool require_no_vehicles = false,
    int ordinary_range = mission_plan::ordinary_search_range) {
    auto& omb = get_omb_for_params(params);
    const bool unique =
        params.overmap_special && params.overmap_special->is_valid()
        && params.overmap_special->obj().has_flag("GLOBALLY_UNIQUE");
    const int search_range = params.search_range.value_or(unique ? 0 : ordinary_range);
    const auto usable = [&](const tripoint_abs_omt& pos) {
        const auto target = pos + params.offset.value_or(tripoint_rel_omt{});
        if (require_no_vehicles) {
            auto local = mapgen_constructor(MAPBUFFER_REGISTRY.get(omb.get_dimension_id()));
            if (!local.load(target) || !local.get_vehicles().empty()) { return false; }
        }
        return !required_terminal || required_terminal(omb, target);
    };
    tripoint_abs_omt target_pos = overmap::invalid_tripoint;

    auto make_find_params = [&](bool existing_only) {
        omt_find_params find_params;
        find_params.types.emplace_back(params.overmap_terrain, params.overmap_terrain_match_type);
        find_params.search_range = {params.min_distance, search_range};
        find_params.om_special = params.overmap_special;
        find_params.existing_only = existing_only;
        find_params.seen =
            params.must_see ? std::make_optional(true)
            : params.cant_see
                ? std::make_optional(false)
                : std::nullopt;
        find_params.popup = make_shared_fast<throbber_popup>(_("Please wait…"));
        if (params.z.has_value()) {
            find_params.search_layers = std::make_pair(params.z.value(), params.z.value());
        } else {
            // TODO: Change to omt_find_all_layers if things don't work as expected
            find_params.search_layers = std::nullopt;
        }
        return find_params;
    };

    // Special offsets are relative to z = 0, even for wholly underground sites.
    // Only the terrain search uses the target floor.
    const auto site_origin = tripoint_abs_omt(origin_pos.xy(), 0);
    if (params.mission_pointer && omb.get_dimension_id().is_empty()) {
        const auto planned =
            mission_plan::quest_target(params.mission_pointer->mission_id(), origin_pos);
        if (planned) {
            const int distance = square_dist(planned->xy(), origin_pos.xy());
            const auto expected_special = [&] {
                if (!params.overmap_special) { return true; }
                if (const auto existing = omb.get_existing_om_global(*planned)) {
                    return existing.om
                        ->check_overmap_special_type(*params.overmap_special, existing.local);
                }
                return regional_plan::special_at(*planned) == params.overmap_special;
            };
            if (planned->z() == origin_pos.z() && distance >= params.min_distance
                && (search_range == 0 || distance <= search_range) && expected_special()
                && is_ot_match(params.overmap_terrain, omb.ter_for_display(*planned),
                               params.overmap_terrain_match_type)
                && (!params.must_see || omb.seen(*planned))
                && (!params.cant_see || !omb.seen(*planned)) && usable(*planned)) {
                return planned;
            }
        }
    }

    if (unique) {
        const auto& id = *params.overmap_special;
        const auto search = make_find_params(params.must_see);
        auto targets = omb.find_unique_special(id, origin_pos, search);
        if (targets.empty() && params.create_if_necessary && !params.must_see && !required_terminal
            && id->has_flag("ON_DEMAND_UNIQUE")
            && omb.place_special(id, site_origin, params.min_distance,
                                 search_range > 0 ? search_range : ordinary_range)) {
            targets = omb.find_unique_special(id, origin_pos, search);
        }
        std::erase_if(targets, [&](const auto& target) { return !usable(target); });
        if (!targets.empty()) { return params.random ? random_entry(targets) : targets.front(); }
        if (required_terminal) { add_msg(m_bad, _("No working mission terminal could be found.")); }
        return std::nullopt;
    }

    omt_find_params find_params = make_find_params(true);

    bool placed_special = false;
    auto get_target_position = [&]() {
        // Either find a random or closest match, based on the criteria.
        if (params.random) {
            target_pos = omb.find_random(origin_pos, find_params);
        } else {
            target_pos = omb.find_closest(origin_pos, find_params);
        }
        if (target_pos != overmap::invalid_tripoint && !usable(target_pos)) {
            const auto rejected = target_pos;
            auto alternatives = omb.find_all(origin_pos, find_params);
            std::ranges::stable_sort(alternatives, {}, [&](const tripoint_abs_omt& pos) {
                return square_dist(origin_pos, pos);
            });
            auto iter = std::ranges::find_if(alternatives, [&](const tripoint_abs_omt& pos) {
                return pos != rejected && usable(pos);
            });
            target_pos = iter == alternatives.end() ? overmap::invalid_tripoint : *iter;
        }

        // If we didn't find a match, and we're allowed to create new terrain, and the player didn't
        // have to see the location beforehand, then we can attempt to create the new terrain.
        if (target_pos == overmap::invalid_tripoint && !required_terminal
            && params.create_if_necessary && !params.must_see) {
            // If this terrain is part of an overmap special...
            if (params.overmap_special) {
                if (!placed_special) {
                    placed_special = omb.place_special(
                        *params.overmap_special, site_origin, params.min_distance, search_range);
                    if (placed_special) {
                        // Verify the requested terrain and floor within the new site.
                        auto check = make_find_params(true);
                        check.om_special = params.overmap_special;
                        target_pos = omb.find_closest(origin_pos, check);
                        if (target_pos != overmap::invalid_tripoint && !usable(target_pos)) {
                            target_pos = overmap::invalid_tripoint;
                        }
                    }
                }
            } else if (params.replaceable_overmap_terrain) {
                // This terrain wasn't part of an overmap special, but we do have a replacement
                // terrain specified. Find a random location of that replacement type.
                find_params.seen = std::nullopt;
                find_params.types.front().first = *params.replaceable_overmap_terrain;
                target_pos = omb.find_random(origin_pos, find_params);

                // We didn't find it, so allow this search to create new overmaps and try again.
                find_params.existing_only = false;
                if (target_pos == overmap::invalid_tripoint) {
                    target_pos = omb.find_random(origin_pos, find_params);
                }

                // We found a match, so set this position (which was our replacement terrain)
                // to our desired mission terrain.
                if (target_pos != overmap::invalid_tripoint) {
                    omb.ter_set(target_pos, oter_id(params.overmap_terrain));
                }
            }
        }
    };

    // First try to get the position where we only allow existing overmaps.
    get_target_position();

    if (target_pos == overmap::invalid_tripoint && !params.must_see) {
        // If it's invalid, then that means we couldn't find it or create it (if allowed) on
        // our current overmap. We'll now go ahead and try again but allow it to create new
        // overmaps.
        find_params = make_find_params(false);
        get_target_position();
    }

    // If we got here and this is still invalid, it means that we couldn't find it nor create it
    // on any overmap (new or existing) within the allowed search range.
    if (target_pos == overmap::invalid_tripoint) {
        if (required_terminal) { add_msg(m_bad, _("No working mission terminal could be found.")); }
        return std::nullopt;
    }
    return target_pos;
}

static auto get_mission_om_origin(const mission_target_params& params, bool require_origin = true)
    -> std::optional<tripoint_abs_omt> {
    const auto& avatar = get_player_character();
    auto origin_pos = avatar.abs_omt_pos();
    const auto& dimension = get_omb_for_params(params).get_dimension_id();
    if (params.mission_pointer && params.plan_from_special && dimension.is_empty()
        && regional_plan::ready()) {
        const auto anchor = regional_plan::origin(*params.plan_from_special);
        if (!anchor) { return std::nullopt; }
        origin_pos = *anchor;
    } else if (!params.origin_u) {
        npc* guy = nullptr;

        if (params.guy) {
            guy = params.guy;
        } else if (params.mission_pointer) {
            guy = ::find_npc(params.mission_pointer->get_npc_id());
        }
        if (guy && guy->get_dimension() == dimension) {
            origin_pos = guy->abs_omt_pos();
        } else if (require_origin) {
            return std::nullopt;
        }
    } else if (require_origin && avatar.get_dimension() != dimension) {
        return std::nullopt;
    }
    if (params.z) { origin_pos.z() = *params.z; }
    return origin_pos;
}

static auto resolve_mission_target(
    const mission_target_params& params, const terminal_lookup& required_terminal = {},
    bool require_no_vehicles = false) -> std::optional<tripoint_abs_omt> {
    const auto origin = get_mission_om_origin(params);
    if (!origin) { return std::nullopt; }
    auto target =
        find_or_create_om_terrain(*origin, params, required_terminal, require_no_vehicles);
    if (target && params.offset) { *target += *params.offset; }
    return target;
}

static void record_mission_target(const mission_target_params& params, tripoint_abs_omt target) {
    auto& omb = get_omb_for_params(params);
    if (params.reveal_radius) { omb.reveal(target, *params.reveal_radius); }
    if (params.register_as.empty()) {
        params.mission_pointer->set_target(target);
    } else {
        params.mission_pointer
            ->register_location(params.register_as, {target, omb.get_dimension_id()});
    }
}

std::optional<tripoint_abs_omt> mission_util::assign_mission_target(
    const mission_target_params& params) {
    const auto target = resolve_mission_target(params);
    if (target) { record_mission_target(params, *target); }
    return target;
}

tripoint_abs_omt mission_util::get_om_terrain_pos(const mission_target_params& params) {
    // use the player or NPC's current position, adjust for the z value if any
    auto origin = get_mission_om_origin(params, false);
    if (!origin) { return overmap::invalid_tripoint; }
    const auto origin_pos = *origin;

    tripoint_abs_omt target_pos = origin_pos;
    if (!params.overmap_terrain.empty()) {
        // Existing dialogue map updates are outside mission assignment policy.
        auto lookup = params;
        if (!lookup.search_range) { lookup.search_range = OMAPX * 14; }
        auto temp_pos = find_or_create_om_terrain(origin_pos, lookup);
        if (temp_pos) { target_pos = *temp_pos; }
    }

    if (params.offset) { target_pos += *params.offset; }

    // If we specified a reveal radius, then go ahead and reveal around our found position.
    if (params.reveal_radius) {
        get_omb_for_params(params).reveal(target_pos, *params.reveal_radius);
    }

    return target_pos;
}

/**
 * Set target of mission to closest overmap terrain of that type,
 * reveal the area around it (uses reveal with reveal_rad),
 * and returns the mission target.
 */
tripoint_abs_omt mission_util::target_om_ter(
    const std::string& omter, int reveal_rad, mission* miss, bool must_see, int target_z) {
    auto& omb = get_overmapbuffer(miss->get_dimension());
    const tripoint_abs_omt place = reveal_om_ter(omter, reveal_rad, must_see, omb, target_z);
    miss->set_target(place);
    return place;
}

tripoint_abs_omt mission_util::target_om_ter_random(
    const std::string& omter, int reveal_rad, mission* miss, bool must_see, int range,
    tripoint_abs_omt loc) {
    auto& omb = get_overmapbuffer(miss->get_dimension());
    if (loc == overmap::invalid_tripoint) { loc = ::get_avatar().abs_omt_pos(); }

    omt_find_params find_params{};
    find_params.types.emplace_back(omter, ot_match_type::type);
    find_params.search_range = {0, range};
    find_params.search_layers = std::nullopt;
    find_params.seen = must_see ? std::make_optional(true) : std::nullopt;

    auto places = omb.find_all(loc, find_params);
    if (places.empty()) { return ::get_avatar().abs_omt_pos(); }
    const overmap* loc_om = omb.get_existing_om_global(loc).om;
    assert(loc_om);

    std::vector<tripoint_abs_omt> places_om;
    for (auto& i : places) {
        if (loc_om == omb.get_existing_om_global(i).om) { places_om.push_back(i); }
    }

    const tripoint_abs_omt place = random_entry(places_om);
    if (reveal_rad >= 0) { omb.reveal(place, reveal_rad); }
    miss->set_target(place);
    return place;
}

mission_target_params mission_util::parse_mission_om_target(const JsonObject& jo) {
    mission_target_params p;
    if (jo.has_member("om_terrain")) { p.overmap_terrain = jo.get_string("om_terrain"); }
    if (jo.has_member("om_terrain_match_type")) {
        p.overmap_terrain_match_type = jo.get_enum_value<ot_match_type>("om_terrain_match_type");
    }
    if (jo.get_bool("origin_npc", false)) { p.origin_u = false; }
    if (jo.has_member("om_terrain_replace")) {
        p.replaceable_overmap_terrain = jo.get_string("om_terrain_replace");
    }
    if (jo.has_member("om_special")) {
        p.overmap_special = overmap_special_id(jo.get_string("om_special"));
    }
    if (jo.has_member("plan_from_special")) {
        p.plan_from_special = overmap_special_id(jo.get_string("plan_from_special"));
        if (p.plan_from_special->is_empty() || !p.origin_u) {
            jo.throw_error(
                "Plan from a named special or the current NPC position", "plan_from_special");
        }
    }
    if (jo.has_member("reveal_radius")) {
        p.reveal_radius = std::max(1, jo.get_int("reveal_radius"));
    }
    if (jo.has_member("must_see")) { p.must_see = jo.get_bool("must_see"); }
    if (jo.has_member("cant_see")) { p.cant_see = jo.get_bool("cant_see"); }
    if (jo.has_member("exclude_seen")) { p.random = jo.get_bool("exclude"); }
    if (jo.has_member("random")) { p.random = jo.get_bool("random"); }
    if (jo.has_member("search_range")) { p.search_range = std::max(1, jo.get_int("search_range")); }
    if (jo.has_member("min_distance")) { p.min_distance = std::max(1, jo.get_int("min_distance")); }
    if (jo.has_member("offset_x") || jo.has_member("offset_y") || jo.has_member("offset_z")) {
        tripoint_rel_omt offset;
        if (jo.has_member("offset_x")) { offset.x() = jo.get_int("offset_x"); }
        if (jo.has_member("offset_y")) { offset.y() = jo.get_int("offset_y"); }
        if (jo.has_member("offset_z")) { offset.z() = jo.get_int("offset_z"); }
        p.offset = offset;
    }
    if (jo.has_member("z")) { p.z = jo.get_int("z"); }
    return p;
}

void mission_util::set_reveal(
    const std::string& terrain, std::vector<std::function<void(mission* miss)>>& funcs) {
    const auto mission_func = [terrain](mission* miss) { reveal_target(miss, {terrain}); };
    funcs.emplace_back(mission_func);
}

void mission_util::set_reveal_any(
    const JsonArray& ja, std::vector<std::function<void(mission* miss)>>& funcs) {
    std::vector<std::string> terrains;
    for (const std::string terrain : ja) { terrains.push_back(terrain); }
    const auto mission_func = [terrains](mission* miss) {
        reveal_target(miss, {random_entry(terrains)});
    };
    funcs.emplace_back(mission_func);
}

static auto parse_target_assignment(
    const JsonObject& jo, mission_target_requirement* requirement,
    const std::map<std::string, mission_target_kind>& named_targets)
    -> std::function<bool(mission*)> {
    mission_target_params p = mission_util::parse_mission_om_target(jo);
    if (jo.has_member("register_as")) {
        p.register_as = jo.get_string("register_as");
        if (p.register_as.empty()) {
            jo.throw_error("Named target ID cannot be empty", "register_as");
        }
    }
    struct terminal_binding {
        std::string target;
        translation name;
        terminal_lookup locate;
    };
    std::optional<terminal_binding> terminal;
    std::optional<std::pair<std::string, std::string>> existing_npc;
    if (jo.has_member("bind_mission_npc")) {
        const auto binding = jo.get_object("bind_mission_npc");
        auto target = binding.get_string("target");
        auto npc_template = binding.get_string("template");
        if (target.empty() || npc_template.empty()) {
            binding.throw_error("Specify a named NPC target and NPC template");
        }
        const auto named = named_targets.find(target);
        if (named == named_targets.end() || named->second != mission_target_kind::npc) {
            binding.throw_error("Expected a named mission NPC target", "target");
        }
        existing_npc.emplace(std::move(target), std::move(npc_template));
    }
    if (jo.has_member("bind_mission_terminal")) {
        const auto binding = jo.get_object("bind_mission_terminal");
        auto& [target, name, locate] = terminal.emplace();
        target = binding.get_string("target");
        binding.read("name", name, true);
        if (binding.has_member("site_anchor")) {
            auto id = binding.get_string("site_anchor");
            if (requirement) { requirement->terminal_anchor = id; }
            if (id.empty() || binding.has_member("position")) {
                binding.throw_error(
                    "Specify a nonempty site_anchor instead of position", "site_anchor");
            }
            locate = [id = std::move(id)](overmapbuffer& omb, const tripoint_abs_omt& tile)
                -> computer* {
                const auto site = overmap_site::find_fixed(omb, tile);
                const auto* anchor = site ? site->find_anchor(id) : nullptr;
                if (!anchor) { return nullptr; }
                const auto square = site->square_at(*anchor);
                return square ? working_terminal(omb, *square) : nullptr;
            };
        } else {
            point local;
            binding.read("position", local, true);
            if (local.x < 0 || local.y < 0 || local.x >= SEEX * 2 || local.y >= SEEY * 2) {
                binding
                    .throw_error("Expected a canonical tile within one overmap tile", "position");
            }
            locate = [local](overmapbuffer& omb, const tripoint_abs_omt& tile) {
                const auto rotation = oter_get_rotations(omb.ter(tile));
                const auto offset = local.rotate(rotation, {SEEX * 2, SEEY * 2});
                return working_terminal(omb, project_to<coords::ms>(tile) + point_rel_ms(offset));
            };
        }
    }
    std::vector<mission_target_landmark> related;
    for (const JsonObject& entry : jo.get_array("related_locations")) {
        auto id = entry.get_string("register_as");
        if (id.empty()) { entry.throw_error("Named target ID cannot be empty", "register_as"); }
        if (entry.has_member("site_anchor")) {
            auto anchor = entry.get_string("site_anchor");
            if (anchor.empty() || entry.has_member("offset") || entry.has_member("om_terrain")) {
                entry.throw_error("Specify a nonempty site_anchor instead of offset and om_terrain",
                                  "site_anchor");
            }
            related.push_back({std::move(id), {}, {}, std::move(anchor)});
        } else {
            tripoint offset;
            entry.read("offset", offset, true);
            related.push_back(
                {std::move(id), entry.get_string("om_terrain"), tripoint_rel_omt(offset), {}});
        }
    }
    if (requirement) {
        requirement->target = p;
        requirement->landmarks = related;
        requirement->requires_terminal = terminal.has_value();
    }
    const bool require_no_vehicles = jo.get_bool("require_no_vehicles", false);
    if (require_no_vehicles && p.replaceable_overmap_terrain) {
        // Inspecting vehicles would generate the old terrain before replacing it.
        jo.throw_error("Vehicle checks require a fixed terrain type", "om_terrain_replace");
    }
    return [p, related, terminal, existing_npc, require_no_vehicles](mission* miss) {
        mission_target_params mtp = p;
        mtp.mission_pointer = miss;
        const auto anchor = resolve_mission_target(
            mtp, terminal ? terminal->locate : terminal_lookup{}, require_no_vehicles);
        if (!anchor) {
            DebugLog(DL::Warn, DC::Map)
                << "Mission " << miss->get_type().id.str() << " could not resolve "
                << p.overmap_terrain << " at origin "
                << get_mission_om_origin(mtp).value_or(overmap::invalid_tripoint).to_string();
            return false;
        }
        const auto reveal_target_and_route = [&] {
            record_mission_target(mtp, *anchor);
            auto& buffer = get_omb_for_params(mtp);
            if (mtp.reveal_radius.value_or(0) > 0 && buffer.get_dimension_id().is_empty()
                && regional_plan::ready()
                && (mtp.plan_from_special
                    || (mtp.overmap_special && regional_plan::origin(*mtp.overmap_special)))) {
                mission_util::reveal_road(get_player_character().abs_omt_pos(), *anchor, buffer);
            }
        };
        if (related.empty() && !terminal && !existing_npc) {
            reveal_target_and_route();
            return true;
        }
        auto& omb = get_omb_for_params(mtp);
        std::optional<character_id> npc_id;
        if (existing_npc) {
            const auto nearby = omb.get_npcs_near_omt(*anchor, 0);
            for (const auto& actor : nearby) {
                if (actor->idz != existing_npc->second || actor->is_dead_state()) { continue; }
                if (npc_id) { return false; }
                npc_id = actor->getID();
            }
            if (!npc_id) { return false; }
        }
        const auto rotation = oter_get_rotation_dir(omb.ter(*anchor));
        const auto use_anchors =
            std::ranges::any_of(related, [](const mission_target_landmark& entry) {
                return !entry.site_anchor.empty();
            });
        const auto site = use_anchors ? overmap_site::find_fixed(omb, *anchor) : std::nullopt;
        std::vector<std::pair<std::string, tripoint_abs_omt>> locations;
        for (const auto& entry : related) {
            if (!entry.site_anchor.empty()) {
                const auto* landmark = site ? site->find_anchor(entry.site_anchor) : nullptr;
                if (!landmark) {
                    debugmsg("Mission %s: could not resolve site anchor %s for %s",
                             miss->get_type().id.str(), entry.site_anchor, entry.id);
                    return false;
                }
                locations.emplace_back(entry.id, site->tile_at(*landmark));
                continue;
            }
            const auto offset =
                rotation == om_direction::type::invalid
                    ? entry.offset
                    : om_direction::rotate(entry.offset, rotation);
            const auto position = *anchor + offset;
            const auto terrain = omb.ter(position);
            if (!is_ot_match(entry.terrain, terrain, ot_match_type::type)
                || oter_get_rotation_dir(terrain) != rotation) {
                debugmsg("Mission %s: expected %s at related location %s",
                         miss->get_type().id.str(), entry.terrain, entry.id);
                return false;
            }
            locations.emplace_back(entry.id, position);
        }
        if (terminal) {
            const auto option =
                computer_option(terminal->name.translated(), COMPACT_MISSION_SIGNAL, 0);
            auto* console = terminal->locate(omb, *anchor);
            if (!console || !console->bind_mission_signal(*miss, terminal->target, option)) {
                add_msg(m_bad,
                        _("No working mission terminal could be linked at the selected site."));
                return false;
            }
        }
        reveal_target_and_route();
        if (npc_id) { miss->register_npc(existing_npc->first, *npc_id); }
        for (const auto& [id, position] : locations) {
            miss->register_location(id, {position, omb.get_dimension_id()});
        }
        return true;
    };
}

struct map_update_policy {
    bool allowed;
    bool required = false;
};

static auto mission_item_present(const mission_location& location, const itype_id& id) -> bool {
    if (get_avatar().has_item_with_id(id)) { return true; }
    auto local = mapgen_constructor(MAPBUFFER_REGISTRY.get(location.dimension));
    if (!local.load(location.position)) { return false; }
    const auto matches = [&](const item& candidate) { return candidate.typeId() == id; };
    for (int y = 0; y < 2 * SEEY; ++y) {
        for (int x = 0; x < 2 * SEEX; ++x) {
            for (const item* candidate : local.i_at({x, y})) {
                if (matches(*candidate) || candidate->has_item_with(matches)) { return true; }
            }
        }
    }
    return false;
}

auto mission_util::recover_item(
    mission& job, const itype_id& item_id, const mapgen_update_func& update) -> bool {
    if (!job.in_progress()) { return false; }
    // Older assignments could start without resolving their marker.
    if (!job.has_target()) {
        const auto& prepare = job.get_type().prepare_target;
        if (!prepare || !prepare(&job) || !job.has_target()) { return false; }
    }
    const auto site = mission_location{job.get_target(), job.get_target_dimension()};
    return mission_item_present(site, item_id) || update(site.position, site.dimension, &job);
}

static bool set_update_mapgen(
    const JsonObject& jo, std::vector<std::function<void(mission*)>>& funcs,
    const std::map<std::string, mission_target_kind>& named_targets, map_update_policy& policy) {
    const bool required = jo.get_bool("require_success", false);
    if (required && !policy.allowed) {
        jo.throw_error("Only mission starts, stages or objectives can require map update success",
                       "require_success");
    }
    policy.required |= required;
    const bool verify = jo.get_bool("cancel_on_collision", required);
    const auto location = jo.get_string("location", "");
    if (jo.has_member("location")) {
        const auto target = named_targets.find(location);
        if (target == named_targets.end() || target->second != mission_target_kind::location
            || jo.has_member("om_terrain")) {
            jo.throw_error("Specify a named mission location instead of om_terrain", "location");
        }
    }
    const auto unless_item_present =
        jo.has_member("unless_item_present")
            ? std::optional(itype_id(jo.get_string("unless_item_present")))
            : std::nullopt;
    bool defer = false;
    mapgen_update_func update_map = add_mapgen_update_func(jo, defer, verify);
    if (defer) {
        jo.allow_omitted_members();
        return false;
    }

    const auto terrain =
        jo.has_member("om_terrain") ? std::optional(jo.get_string("om_terrain")) : std::nullopt;
    funcs.emplace_back(
        [update_map = std::move(update_map), terrain, location, unless_item_present,
         required](mission* miss) {
            auto destination = mission_location{miss->get_target(), miss->get_target_dimension()};
            if (!location.empty()) {
                const auto* registered = miss->find_location(location);
                destination.position = overmap::invalid_tripoint;
                if (registered) { destination = *registered; }
            } else if (terrain) {
                destination.dimension = miss->get_dimension();
                destination.position = mission_util::
                    reveal_om_ter(*terrain, 1, false, get_overmapbuffer(destination.dimension));
            }
            if (destination.position != overmap::invalid_tripoint
                && ((unless_item_present && mission_item_present(destination, *unless_item_present))
                    || update_map(destination.position, destination.dimension, miss))) {
                return;
            }
            if (!location.empty() && destination.position == overmap::invalid_tripoint) {
                DebugLog(DL::Warn, DC::Main)
                    << "Mission " << miss->get_type().id.str()
                    << ": map update location is not registered: " << location;
            } else {
                DebugLog(DL::Warn, DC::Main)
                    << "Mission " << miss->get_type().id.str()
                    << ": map update could not be applied at " << destination.position.to_string()
                    << " in dimension " << destination.dimension.str();
            }
            if (required) {
                add_msg(m_bad, _("A required mission map change could not be applied."));
                miss->request_stage_failure();
            }
        });
    return true;
}

static bool load_funcs(
    const JsonObject& jo, std::vector<std::function<void(mission*)>>& funcs,
    const std::map<std::string, mission_target_kind>& named_targets, map_update_policy& policy) {
    if (jo.has_string("reveal_om_ter")) {
        const std::string target_terrain = jo.get_string("reveal_om_ter");
        mission_util::set_reveal(target_terrain, funcs);
    } else if (jo.has_object("reveal_om_ter")) {
        const JsonObject reveal = jo.get_object("reveal_om_ter");
        std::vector<std::string> alternatives;
        for (const std::string type : reveal.get_array("any_of")) { alternatives.push_back(type); }
        if (alternatives.empty()) { reveal.throw_error("Expected at least one terrain", "any_of"); }
        funcs.emplace_back([alternatives = std::move(alternatives)](mission* miss) {
            reveal_target(miss, alternatives);
        });
    } else if (jo.has_member("reveal_om_ter")) {
        mission_util::set_reveal_any(jo.get_array("reveal_om_ter"), funcs);
    }

    if (jo.has_member("register_mission_giver")) {
        const auto id = jo.get_string("register_mission_giver");
        if (id.empty()) {
            jo.throw_error("Named target ID cannot be empty", "register_mission_giver");
        }
        funcs.emplace_back([id](mission* miss) { miss->register_npc(id, miss->get_npc_id()); });
    }

    if (jo.has_member("reveal_mission_location")) {
        const auto location = jo.get_object("reveal_mission_location");
        const auto id = location.get_string("target");
        const auto target = named_targets.find(id);
        if (target == named_targets.end() || target->second != mission_target_kind::location) {
            location.throw_error("Expected a named mission location", "target");
        }
        const auto radius = location.get_int("radius", 1);
        if (radius < 0) { location.throw_error("Expected a nonnegative radius", "radius"); }
        funcs.emplace_back([id, radius](mission* miss) {
            if (const auto* destination = miss->find_location(id)) {
                auto& buffer = get_overmapbuffer(destination->dimension);
                buffer.reveal(destination->position, radius);
                if (destination->dimension.is_empty() && regional_plan::ready()) {
                    mission_util::
                        reveal_road(get_avatar().abs_omt_pos(), destination->position, buffer);
                }
            }
        });
    }

    if (jo.has_object("update_mapgen")) {
        JsonObject update_mapgen = jo.get_object("update_mapgen");
        if (!set_update_mapgen(update_mapgen, funcs, named_targets, policy)) { return false; }
    } else {
        for (JsonObject update_mapgen : jo.get_array("update_mapgen")) {
            if (!set_update_mapgen(update_mapgen, funcs, named_targets, policy)) { return false; }
        }
    }

    return true;
}

auto mission_type::parse_funcs(
    const JsonObject& jo, std::function<void(mission*)>& phase_func, bool collect_rewards,
    bool allow_required_map_update) -> bool {
    std::vector<std::function<void(mission * miss)>> funcs;
    if (jo.has_member("assign_mission_target")) {
        const auto target = jo.get_object("assign_mission_target");
        // A marker for a type of terrain or an item can be just a hint. Only gate
        // acceptance when the mission needs this particular site.
        const bool binding =
            target.has_member("register_as") || target.has_member("related_locations")
            || target.has_member("bind_mission_terminal") || target.has_member("bind_mission_npc");
        const bool initial = &phase_func == &start;
        const bool required =
            initial && (goal == MGOAL_GO_TO || binding || jo.has_member("update_mapgen"));
        const bool plan =
            initial
            && (required || target.has_member("plan_from_special")
                || std::ranges::contains(origins, ORIGIN_GAME_START));
        auto* requirement = plan ? &planned_target.emplace() : nullptr;
        auto assign = parse_target_assignment(target, requirement, named_targets);
        if (required) {
            prepare_target = std::move(assign);
        } else {
            funcs.emplace_back([assign = std::move(assign), binding](mission* miss) {
                if (assign(miss)) { return; }
                // A later update must never reuse a previous stage's destination.
                miss->set_target(overmap::invalid_tripoint);
                if (binding) { miss->request_stage_failure(); }
            });
        }
    }
    auto policy = map_update_policy{.allowed = allow_required_map_update};
    if (!load_funcs(jo, funcs, named_targets, policy)) { return false; }

    /* this is a kind of gross hijack of the dialogue responses effect system, but I don't want to
     * write that code in two places so here it goes.
     */
    talk_effect_t talk_effects;
    talk_effects.load_effect(jo);
    const auto effect_npc = jo.get_string("effect_npc", "");
    if (jo.has_member("effect_npc")) {
        const auto target = named_targets.find(effect_npc);
        if (target == named_targets.end() || target->second != mission_target_kind::npc) {
            jo.throw_error("Expected a named mission NPC target", "effect_npc");
        }
    }
    const auto lua_effect =
        jo.has_member("lua")
            ? std::optional(cata::load_lua_effect_id(jo, cata::lua_effect_kind::mission))
            : std::nullopt;
    const bool require_lua_success = jo.get_bool("require_lua_success", false);
    if (require_lua_success && !lua_effect) {
        jo.throw_error(
            "A required Lua effect needs a registered Lua callback", "require_lua_success");
    }
    phase_func = [funcs, talk_effects, effect_npc, lua_effect, require_lua_success,
                  required = policy.required](mission* miss) {
        ::dialogue d;
        auto* giver = ::find_npc(miss->get_npc_id());
        d.beta = giver;
        standard_npc default_npc("Default");
        if (d.beta == nullptr) { d.beta = &default_npc; }
        d.alpha = &::get_avatar();
        d.mission_context = miss;
        if (!effect_npc.empty()) {
            const auto target = miss->named_npcs.find(effect_npc);
            d.beta = target == miss->named_npcs.end() ? nullptr : ::find_npc(target->second);
            if (!d.beta) {
                debugmsg("Mission %s: missing NPC for effect: %s", miss->get_type().id.str(),
                         effect_npc);
                if (required) { miss->request_stage_failure(); }
                return;
            }
        }
        const bool already_failed = miss->has_failed();
        const bool already_requested_failure = miss->stage_failure_requested;
        const auto failed = [&] {
            return (!already_failed && miss->has_failed())
                || (!already_requested_failure && miss->stage_failure_requested);
        };
        const auto apply_effects = [&] {
            for (const auto& effect : talk_effects.effects) {
                effect(d);
                if (failed()) { return; }
            }
        };
        // A required update gates the phase's grants, variables and Lua callback.
        if (!required) { apply_effects(); }
        for (const auto& mission_function : funcs) {
            if (failed()) { return; }
            mission_function(miss);
        }
        if (failed()) { return; }
        if (required) { apply_effects(); }
        if (failed()) { return; }
        if (lua_effect
            && !cata::
                   run_lua_mission_effect(*lua_effect, *miss, *d.alpha, giver, require_lua_success)
            && require_lua_success) {
            add_msg(m_bad, _("A required mission operation failed."));
            miss->request_stage_failure();
        }
    };

    if (collect_rewards) {
        likely_rewards.clear();
        for (const auto& effect : talk_effects.effects) {
            const auto& rewards = effect.get_likely_rewards();
            likely_rewards.insert(likely_rewards.end(), rewards.begin(), rewards.end());
        }
    }

    return true;
}
