#include "platform/browser_gameplay.h"

#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catalua_impl.h"
#include "computer.h"
#include "effect.h"
#include "game.h"
#include "game/active_world.h"
#include "game/creature_lookup.h"
#include "init.h"
#include "item.h"
#include "json.h"
#include "line.h"
#include "map/map.h"
#include "map/map_inspection.h"
#include "map/mapbuffer.h"
#include "map/mapdata.h"
#include "mission.h"
#include "mtype.h"
#include "npc.h"
#include "npctalk.h"
#include "overmap/omdata.h"
#include "overmap/overmap.h"
#include "overmap/overmapbuffer.h"
#include "platform/browser_snapshot.h"
#include "rng.h"
#include "scent_map.h"
#include "skill.h"
#include "thread_pool.h"
#include "vehicle/vehicle.h"
#include "vehicle/vpart_position.h"
#include "weather/weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <emscripten.h>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

// JS only queues data. These imports are called by the engine at its input boundaries.
// clang-format off
EM_JS(bool, browser_gameplay_enabled, (), { return Boolean(globalThis.__cataBrowserGameplay); });

EM_JS(int, browser_gameplay_request_size, (), {
    const bridge = globalThis.__cataBrowserGameplay;
    if (!bridge) { return 0; }
    bridge.available = true;
    return bridge.pending && !bridge.pending.claimed ? bridge.pending.bytes.length : 0;
});

EM_JS(void, browser_gameplay_read, (char* buffer), {
    const request = globalThis.__cataBrowserGameplay.pending;
    HEAPU8.set(request.bytes, buffer);
    request.claimed = true;
    request.started = performance.now();
});

EM_JS(void, browser_gameplay_reply, (const char* buffer, int length, bool ok), {
    const request = globalThis.__cataBrowserGameplay.pending;
    if (request && request.claimed) {
        // Measure inside Chromium, excluding command transport and harness polling.
        const started = request.started;
        const elapsed = performance.now() - started;
        requestAnimationFrame(() => {
            console.debug("Gameplay command: " + elapsed.toFixed(1) + " ms, next frame: " +
                          (performance.now() - started).toFixed(1) + " ms");
        });
        request.reply = {
            ok: Boolean(ok),
            // TextDecoder needs an unshared copy when the player uses pthreads.
            text: new TextDecoder().decode(HEAPU8.slice(buffer, buffer + length)),
        };
    }
});
// clang-format on

namespace browser_gameplay {
namespace {
std::optional<std::string> started_world;
bool creating = false;
bool opening_dialogue = false;
bool mission_setup = false;

auto request() -> std::string {
    std::string data(browser_gameplay_request_size(), '\0');
    if (!data.empty()) { browser_gameplay_read(data.data()); }
    return data;
}

void reply(const std::string& text, bool ok = true) {
    browser_gameplay_reply(text.data(), text.size(), ok);
}

auto array(sol::state_view lua) -> sol::table {
    auto result = lua.create_table();
    result[sol::metatable_key] = lua.create_table_with("__browser_array", true);
    return result;
}

// Only JSON-shaped values cross the transport; never stringify a userdata or invoke a metamethod.
void write_value(JsonOut& json, const sol::object& value, int depth = 0) {
    if (depth > 32) { throw std::runtime_error("Lua result is cyclic or nested too deeply"); }
    switch (value.get_type()) {
        case sol::type::none:
        case sol::type::lua_nil:
            json.write_null();
            break;
        case sol::type::boolean:
            json.write(value.as<bool>());
            break;
        case sol::type::number: {
            const auto n = value.as<double>();
            if (!std::isfinite(n)) { throw std::runtime_error("Non-finite number in Lua result"); }
            json.write(n);
            break;
        }
        case sol::type::string:
            json.write(value.as<std::string>());
            break;
        case sol::type::table: {
            const auto table = value.as<sol::table>();
            std::map<std::string, sol::object> fields;
            std::map<int, sol::object> elements;
            for (const auto& [key, entry] : table) {
                if (key.get_type() == sol::type::string) {
                    fields.emplace(key.as<std::string>(), entry);
                } else if (key.get_type() == sol::type::number && key.is<int>()
                           && key.as<int>() > 0) {
                    elements.emplace(key.as<int>(), entry);
                } else {
                    throw std::runtime_error("Lua result keys must be strings or array indices");
                }
            }
            const sol::optional<sol::table> metadata = table[sol::metatable_key];
            if (elements.empty() && !(metadata && metadata->raw_get_or("__browser_array", false))) {
                json.start_object();
                for (const auto& [key, entry] : fields) {
                    json.member(key);
                    write_value(json, entry, depth + 1);
                }
                json.end_object();
            } else {
                if (!fields.empty()
                    || (!elements.empty()
                        && static_cast<size_t>(elements.rbegin()->first) != elements.size())) {
                    throw std::runtime_error(
                        "Lua result arrays must be contiguous without named keys");
                }
                json.start_array();
                for (const auto& [index, entry] : elements) { write_value(json, entry, depth + 1); }
                json.end_array();
            }
            break;
        }
        default:
            throw std::runtime_error("Lua results must be JSON-compatible values");
    }
}

auto write_json(const sol::object& value) -> std::string {
    std::ostringstream output;
    JsonOut json(output);
    write_value(json, value);
    return output.str();
}

auto position(sol::state_view lua, const auto& pos) -> sol::table {
    return lua.create_table_with("x", pos.x(), "y", pos.y(), "z", pos.z());
}

auto overmap_here() -> overmapbuffer& { return get_overmapbuffer(get_avatar().get_dimension()); }

auto find_actor(const std::string& id) -> shared_ptr_fast<npc> {
    if (!npc_template_id(id).is_valid()) {
        throw std::runtime_error("Invalid NPC template: " + id);
    }
    const auto& u = get_avatar();
    shared_ptr_fast<npc> nearest;
    for (const auto& actor : overmap_here().get_npcs_near_player(240)) {
        if (actor->idz != id || actor->is_dead_state()) { continue; }
        const auto rank = [&](const npc& candidate) {
            return std::pair(rl_dist(candidate.abs_pos(), u.abs_pos()), candidate.getID());
        };
        if (!nearest || rank(*actor) < rank(*nearest)) { nearest = actor; }
    }
    if (!nearest) {
        throw std::runtime_error(
            "NPC not found on generated maps within 120 overmap tiles: " + id
            + ". Load the NPC's overmap location first.");
    }
    return nearest;
}

auto npc_info(sol::state_view lua, const npc& actor) -> sol::table {
    return lua.create_table_with(
        "template_id", actor.idz, "instance_id", actor.getID().get_value(), "name",
        actor.get_name(), "position", position(lua, actor.abs_pos()), "distance",
        rl_dist(actor.abs_pos(), get_avatar().abs_pos()));
}

void refresh_gameplay() {
    // Setup can change inventory or the map without advancing the turn.
    get_avatar().invalidate_crafting_inventory();
    g->invalidate_main_ui_adaptor();
}

void land_near(const tripoint_abs_ms& target, int radius, bool adjacent) {
    auto& u = get_avatar();
    auto& here = get_map();
    const auto center = abs_to_bub(target);
    for (const auto& tile : here.points_in_radius(center, radius)) {
        if ((adjacent && square_dist(tile, center) != 1) || !here.inbounds(tile)
            || !here.passable(tile) || (tile != u.bub_pos() && !g->is_empty(tile))) {
            continue;
        }
        g->place_player(tile);
        refresh_gameplay();
        return;
    }
    throw std::runtime_error("No clear landing tile near " + target.to_string());
}

void relocate(const tripoint_abs_omt& target) {
    g->place_player_overmap(target);
    land_near(project_to<coords::ms>(target) + point(SEEX, SEEY), 10, false);
}

void approach(const shared_ptr_fast<npc>& actor) {
    if (!actor->is_active() || actor->abs_pos().z() != get_avatar().abs_pos().z()) {
        g->place_player_overmap(actor->abs_omt_pos());
    }
    if (!actor->is_active()) { throw std::runtime_error("NPC did not load: " + actor->idz); }
    land_near(actor->abs_pos(), 1, true);
}

auto move_to_actor(sol::state_view lua, const std::string& id) -> sol::table {
    const auto actor = find_actor(id);
    approach(actor);
    return npc_info(lua, *actor);
}

auto location(sol::state_view lua) -> sol::table {
    const auto omt = get_avatar().abs_omt_pos();
    return lua.create_table_with(
        "terrain_id", overmap_here().ter_existing(omt).id().str(), "position", position(lua, omt));
}

auto go_to(sol::state_view lua, const std::string& id) -> sol::table {
    const auto terrain = oter_type_str_id(id).is_valid();
    if (!terrain && !oter_str_id(id).is_valid()) {
        throw std::runtime_error("Invalid overmap terrain: " + id);
    }
    const auto origin = get_avatar().abs_omt_pos();
    const auto match = terrain ? ot_match_type::type : ot_match_type::exact;
    const auto query = [&](bool existing) {
        return overmap_here().find_closest(
            origin,
            {
                .types = {{id, match}},
                .exclude_types = {},
                .search_range = {0, 360},
                .search_layers = omt_find_all_layers,
                .existing_only = existing,
                .max_results = 1,
                .force_sync = true,
            });
    };
    auto destination = query(true);
    if (destination == overmap::invalid_tripoint) { destination = query(false); }
    if (destination == overmap::invalid_tripoint) {
        throw std::runtime_error("Terrain not found within 360 overmap tiles: " + id);
    }
    relocate(destination);
    return location(lua);
}

auto give(sol::state_view lua, const std::string& id, int quantity, bool charges) -> sol::table {
    const itype_id type(id);
    if (!type.is_valid()) { throw std::runtime_error("Invalid item: " + id); }
    if (quantity < 1 || quantity > 10'000) {
        throw std::runtime_error("Item quantity must be from 1 to 10000");
    }
    auto& u = get_avatar();
    auto sample = item::spawn(type, calendar::turn);
    const bool counted = sample->count_by_charges();
    if (charges && !counted) { throw std::runtime_error(id + " is not counted by charges"); }
    if (charges) { sample->charges = quantity; }
    const auto copies = charges ? 1 : quantity;
    for (int i = 1; i < copies; ++i) { u.i_add(item::spawn(*sample)); }
    u.i_add(std::move(sample));
    refresh_gameplay();
    return lua.create_table_with(
        "id", id, "quantity", counted ? u.charges_of(type) : u.amount_of(type), "unit",
        counted ? "charges" : "items");
}

auto known_mission(const std::string& id) -> mission_type_id {
    const auto type = mission_type_id(id);
    if (!type.is_valid()) { throw std::runtime_error("Invalid mission: " + id); }
    return type;
}

auto mission_from(const std::vector<mission*>& jobs, const std::string& id) -> mission* {
    mission* result = nullptr;
    for (auto* job : jobs) {
        if (job->get_type().id.str() != id) { continue; }
        if (result) { throw std::runtime_error("More than one matching mission: " + id); }
        result = job;
    }
    return result;
}

auto target_of(const mission& job) -> std::optional<tripoint_abs_omt> {
    if (const auto target = job.get_objective_destination()) { return target; }
    if (job.has_target()) { return job.get_target(); }
    return std::nullopt;
}

auto mission_info(sol::state_view lua, const mission& job) -> sol::table {
    const auto& type = job.get_type();
    const bool ready = job.is_assigned() && !job.has_failed() && job.is_complete(job.get_npc_id());
    const auto status =
        !job.is_assigned()   ? "not_assigned"
        : job.has_failed()   ? "failed"
        : !job.in_progress() ? "completed"
        : ready              ? "awaiting_turn_in"
                             : "active";
    auto result = lua.create_table_with(
        "id", type.id.str(), "instance_id", job.get_id(), "giver", job.get_npc_id().get_value(),
        "status", status, "objective_complete", ready, "goal", io::enum_to_string(type.goal));
    for (const auto& stage : type.stages) {
        if (job.stage_is_active(stage.id)) {
            result["stage"] = stage.id;
            result["objective"] = stage.objective.id;
            result["goal"] = io::enum_to_string(stage.objective.goal);
            if (!stage.objective.item.is_null()) {
                result["objective_item"] = stage.objective.item.str();
                result["objective_count"] = stage.objective.count;
            }
            break;
        }
    }
    if (const auto target = target_of(job)) {
        result["target"] = position(lua, *target);
        result["target_dimension"] = job.get_target_dimension().str();
    }
    return result;
}

auto mission_state(sol::state_view lua, const std::string& id) -> sol::table {
    known_mission(id);
    const auto& u = get_avatar();
    for (const auto& jobs :
         {u.get_active_missions(), u.get_completed_missions(), u.get_failed_missions()}) {
        if (auto* job = mission_from(jobs, id)) { return mission_info(lua, *job); }
    }
    return lua.create_table_with("id", id, "status", "not_assigned", "objective_complete", false);
}

auto mission_assign(sol::state_view lua, const std::string& id, const std::string& giver)
    -> sol::table {
    const auto type = known_mission(id);
    const auto actor = find_actor(giver);
    if (mission_from(get_avatar().get_active_missions(), id)) {
        throw std::runtime_error("Mission is already active: " + id);
    }
    auto* job = mission_from(actor->chatbin.missions, id);
    if (!job) {
        // Dialogue-only offers do not have an instance before acceptance.
        job = mission::reserve_new(type, actor->getID());
        actor->add_new_mission(job);
    }
    if (job->is_assigned()) { throw std::runtime_error("Mission is already assigned: " + id); }
    const auto restore_setup = restore_on_out_of_scope(mission_setup);
    mission_setup = true;
    actor->chatbin.mission_selected = job;
    talk_function::assign_mission(*actor);
    refresh_gameplay();
    if (!job->in_progress()) { throw std::runtime_error("Mission did not start: " + id); }
    return mission_info(lua, *job);
}

auto active_mission(const std::string& id) -> mission& {
    known_mission(id);
    auto* result = mission_from(get_avatar().get_active_missions(), id);
    if (!result) { throw std::runtime_error("Mission is not active: " + id); }
    return *result;
}

auto mission_complete(sol::state_view lua, const std::string& id) -> sol::table {
    auto& job = active_mission(id);
    auto* giver = ::find_npc(job.get_npc_id());
    if (!giver || !std::ranges::contains(giver->chatbin.missions_assigned, &job)) {
        throw std::runtime_error("Mission's assigned quest giver could not be found: " + id);
    }
    if (!job.is_complete(giver->getID())) {
        throw std::runtime_error("Mission objectives are not satisfied: " + id);
    }
    const auto restore_setup = restore_on_out_of_scope(mission_setup);
    mission_setup = true;
    talk_function::report_mission_success(*giver, job);
    if (job.in_progress() || job.has_failed()) {
        throw std::runtime_error("Mission did not complete: " + id);
    }
    talk_function::release_mission(*giver, job);
    refresh_gameplay();
    return mission_info(lua, job);
}

auto mission_goto(sol::state_view lua, const std::string& id) -> sol::table {
    auto& job = active_mission(id);
    const auto target = target_of(job);
    if (!target) { throw std::runtime_error("Mission does not have a target: " + id); }
    if (job.get_target_dimension() != get_avatar().get_dimension()) {
        throw std::runtime_error("Mission target is in a different dimension: " + id);
    }
    relocate(*target);
    return location(lua);
}

auto confirm_terminal_signal(int x, int y, int z) -> void {
    auto& here = get_map();
    const auto local = abs_to_map_local(here, tripoint_abs_ms(x, y, z));
    const auto& player = get_avatar();
    if (!here.inbounds(local) || player.bub_pos().z() != local.z()
        || rl_dist(player.bub_pos(), local) > 1 || !here.has_flag("CONSOLE", local)) {
        throw std::runtime_error("There is no working console within reach");
    }
    auto* terminal = here.computer_at(local);
    if (!terminal || !terminal->mission_action_available("mission_signal")
        || !terminal->notify_mission_interaction("mission_signal")) {
        throw std::runtime_error("The terminal did not complete an active mission objective");
    }
}

auto player_info(sol::state_view lua, const avatar& u) -> sol::table {
    auto hp = lua.create_table();
    for (const auto& part : u.get_all_body_parts(true)) {
        hp[part.id().str()] =
            lua.create_table_with("current", u.get_hp(part), "max", u.get_hp_max(part));
    }
    return lua.create_table_with(
        "name", u.get_name(), "position", position(lua, u.abs_pos()), "dimension",
        u.get_dimension().str(), "health", hp);
}

auto observed_missions(sol::state_view lua, const avatar& u) -> sol::table {
    auto missions = array(lua);
    for (const auto& group :
         {u.get_active_missions(), u.get_completed_missions(), u.get_failed_missions()}) {
        for (const auto* job : group) { missions.add(mission_info(lua, *job)); }
    }
    for (const auto& actor : g->all_npcs()) {
        for (const auto* job : actor.chatbin.missions) {
            if (!job->is_assigned()) { missions.add(mission_info(lua, *job)); }
        }
    }
    return missions;
}

class item_totals {
    struct quantity {
        int count = 0;
        long long charges = 0;
    };
    std::map<std::string, quantity> totals;

public:
    void add(const item& entry) {
        auto& total = totals[entry.typeId().str()];
        ++total.count;
        if (entry.count_by_charges()) { total.charges += entry.charges; }
    }

    auto to_table(sol::state_view lua) const -> sol::table {
        auto result = array(lua);
        for (const auto& [id, total] : totals) {
            result.add(
                lua.create_table_with("id", id, "count", total.count, "charges", total.charges));
        }
        return result;
    }
};

auto observed_inventory(sol::state_view lua, const avatar& u, bool equipment) -> sol::table {
    item_totals items;
    item_totals worn;
    item_totals wielded;
    const auto held = equipment ? u.wielded_items() : std::vector<item*>{};
    u.visit_items([&](const item* entry) {
        items.add(*entry);
        if (equipment && u.is_worn(*entry)) { worn.add(*entry); }
        if (std::ranges::find(held, entry) != held.end()) { wielded.add(*entry); }
        return VisitResponse::NEXT;
    });
    if (!equipment) { return items.to_table(lua); }
    return lua.create_table_with(
        "items", items.to_table(lua), "worn", worn.to_table(lua), "wielded", wielded.to_table(lua));
}

auto game_state(sol::state_view lua) -> sol::table {
    const auto& u = get_avatar();
    auto npcs = array(lua);
    auto monsters = array(lua);
    for (const auto& actor : g->all_npcs()) { npcs.add(npc_info(lua, actor)); }
    for (const auto& actor : g->all_monsters()) {
        monsters.add(lua.create_table_with(
            "id", actor.type->id.str(), "position", position(lua, actor.abs_pos()), "distance",
            rl_dist(actor.abs_pos(), u.abs_pos())));
    }
    const auto vehicle = get_map().veh_at(u.bub_pos());
    const bool driving =
        g->remoteveh() != nullptr || (vehicle && vehicle->vehicle().player_in_control(u));
    return lua.create_table_with(
        "driving", driving, "runtime", "gameplay", "player", player_info(lua, u), "location",
        location(lua), "npcs", npcs, "monsters", monsters, "inventory",
        observed_inventory(lua, u, false), "missions", observed_missions(lua, u));
}

auto observed_variables(sol::state_view lua, const Creature& actor, const JsonArray& keys)
    -> sol::table {
    auto variables = lua.create_table();
    for (const std::string key : keys) {
        if (const auto value = actor.get_value(key); !value.empty()) { variables[key] = value; }
    }
    return variables;
}

auto observed_player(sol::state_view lua, const avatar& u, const JsonArray& keys) -> sol::table {
    auto result = player_info(lua, u);
    result["attributes"] = lua.create_table_with(
        "strength", u.get_str(), "dexterity", u.get_dex(), "intelligence", u.get_int(),
        "perception", u.get_per());
    auto skills = lua.create_table();
    for (const auto& skill : Skill::skills) {
        skills[skill.ident().str()] = u.get_skill_level(skill.ident());
    }
    result["skills"] = skills;
    auto effects = array(lua);
    for (const auto& [id, parts] : u.get_effects()) {
        for (const auto& [part, effect] : parts) {
            if (!effect) { continue; }
            effects.add(lua.create_table_with(
                "id", id.str(), "bodypart", part.str(), "intensity", effect.get_intensity(),
                "turns_remaining", to_turns<int>(effect.get_duration())));
        }
    }
    result["effects"] = effects;
    if (keys.size() != 0) { result["variables"] = observed_variables(lua, u, keys); }
    return result;
}

auto observed_npc(sol::state_view lua, const npc& actor, const JsonArray& keys) -> sol::table {
    auto result = npc_info(lua, actor);
    result["attitude"] = npc_attitude_id(actor.get_attitude());
    result["first_topic"] = actor.chatbin.first_topic;
    const auto& opinion = actor.op_of_u;
    result["opinion"] = lua.create_table_with(
        "trust", opinion.trust, "fear", opinion.fear, "value", opinion.value, "anger",
        opinion.anger);
    if (keys.size() != 0) { result["variables"] = observed_variables(lua, actor, keys); }
    return result;
}

auto observed_economy(sol::state_view lua, const avatar& player, const std::string& filter)
    -> sol::table {
    auto merchants = array(lua);
    for (const auto& actor : g->all_npcs()) {
        if ((!filter.empty() && actor.idz != filter) || !actor.is_shopkeeper()) { continue; }
        const auto currency = actor.merchant_currency();
        item_totals stock;
        for (const auto* entry : actor.commercial_items()) { stock.add(*entry); }
        auto merchant = lua.create_table_with(
            "template_id", actor.idz, "instance_id", actor.getID().get_value(), "stock",
            stock.to_table(lua), "credit", actor.op_of_u.owed);
        if (!currency.is_empty() && currency.is_valid()) {
            merchant["currency"] = currency.str();
            merchant["player_currency_items"] = player.amount_of(currency);
            merchant["player_currency_charges"] = player.charges_of(currency);
        }
        merchants.add(merchant);
    }
    return lua.create_table_with("cash", player.cash, "merchants", merchants);
}

auto observed_tiles(sol::state_view lua, const JsonArray& tiles) -> sol::table {
    auto result = array(lua);
    const auto& here = get_map();
    if (tiles.size() == 0 || tiles.size() > 32) {
        throw std::runtime_error("Expected 1 to 32 tiles");
    }
    for (JsonObject tile : tiles) {
        const auto x = tile.get_int("x");
        const auto y = tile.get_int("y");
        const auto z = tile.get_int("z");
        if (x < -100'000'000 || x > 100'000'000 || y < -100'000'000 || y > 100'000'000
            || z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT) {
            throw std::runtime_error("State tile coordinate is out of bounds");
        }
        const auto absolute = tripoint_abs_ms(x, y, z);
        const auto p = abs_to_map_local(here, absolute);
        auto entry = lua.create_table_with("position", position(lua, absolute));
        if (!here.inbounds(p) || !here.get_submap_at(p)) {
            entry["unavailable"] = "outside active map";
        } else {
            const auto& terrain = here.ter(p).obj();
            const auto& furniture = here.furn(p).obj();
            entry["terrain"] = terrain.id.str();
            entry["furniture"] = furniture.id.str();
            if (const auto* door = map_inspection::door_state(terrain, furniture)) {
                entry["door"] = door;
            }
        }
        result.add(entry);
    }
    return result;
}

auto selected_state(sol::state_view lua, const std::string& input) -> sol::table {
    std::istringstream stream(input);
    JsonIn json(stream);
    const auto options = json.get_object();
    const auto& u = get_avatar();
    const auto* active_world = get_active_world();
    auto game = lua.create_table_with(
        "name", "Cataclysm: Fault Lines", "world",
        active_world ? active_world->info->world_name : "", "character", u.get_name(),
        "character_id", u.getID().get_value());
    if (active_world) { game["seed"] = g->get_seed(); }
    auto result = lua.create_table_with(
        "runtime", "gameplay", "game", game, "player_position", position(lua, u.abs_pos()),
        "dimension", u.get_dimension().str(), "turn",
        to_turns<int>(calendar::turn - calendar::turn_zero), "location", location(lua));
    const auto filter = options.get_string("npc", "");
    const auto keys = options.get_array("variables");
    const auto tiles = options.get_array("tiles");
    if (keys.size() > 16) { throw std::runtime_error("Select up to 16 dialogue variables"); }
    for (const std::string name : options.get_array("include")) {
        if (name == "player") {
            result[name] = observed_player(lua, u, keys);
        } else if (name == "inventory") {
            result[name] = observed_inventory(lua, u, true);
        } else if (name == "npc") {
            auto npcs = array(lua);
            for (const auto& actor : g->all_npcs()) {
                if (filter.empty() || actor.idz == filter) {
                    npcs.add(observed_npc(lua, actor, keys));
                }
            }
            result[name] = npcs;
        } else if (name == "missions") {
            result[name] = observed_missions(lua, u);
        } else if (name == "map") {
            result[name] = observed_tiles(lua, tiles);
        } else if (name == "economy") {
            result[name] = observed_economy(lua, u, filter);
        } else if (name == "world") {
            const auto& weather = get_weather();
            result[name] = lua.create_table_with(
                "turn", to_turns<int>(calendar::turn - calendar::turn_zero), "dimension",
                u.get_dimension().str(), "weather", weather.weather_id.str(), "temperature_c",
                units::to_celsius(weather.get_temperature(u.abs_pos())), "wind_speed",
                weather.windspeed, "wind_direction", weather.winddirection, "outside",
                get_map().is_outside(u.bub_pos()));
        } else {
            throw std::runtime_error("Unknown state category: " + name);
        }
    }
    return result;
}

auto game_lua() -> sol::state& {
    auto* active = DynamicDataLoader::get_instance().lua.get();
    if (!active) { throw std::runtime_error("There is no active game Lua state"); }
    return active->lua;
}

auto export_map(const std::string& input) -> std::string {
    std::istringstream stream(input);
    JsonIn json(stream);
    const auto options = json.get_object();
    const auto& player = get_avatar();
    const auto anchor = project_to<coords::omt>(player.abs_pos());
    const auto& dimension = player.get_dimension();
    auto& overmaps = get_overmapbuffer(dimension);
    auto& maps = MAPBUFFER_REGISTRY.get(dimension);
    map_inspection::site site{anchor, -1, {anchor}};
    if (options.get_bool("site", false)) {
        site = map_inspection::find_site(overmaps, anchor, false);
    } else if (options.has_member("segments")) {
        site.segments.clear();
        for (JsonArray point : options.get_array("segments")) {
            if (point.size() != 3 || site.segments.size() == map_inspection::max_segments) {
                throw std::runtime_error("Invalid export footprint");
            }
            const auto x = point.get_int(0);
            const auto y = point.get_int(1);
            const auto z = point.get_int(2);
            if (x < -1'000'000 || x > 1'000'000 || y < -1'000'000 || y > 1'000'000
                || z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT) {
                throw std::runtime_error("Export coordinate is out of bounds");
            }
            site.segments.emplace_back(x, y, z);
        }
        if (!site.segments.empty()) {
            site.origin = site.segments.front();
            if (options.has_member("origin")) {
                const auto origin = options.get_array("origin");
                if (origin.size() != 3) { throw std::runtime_error("Invalid footprint origin"); }
                site.origin =
                    tripoint_abs_omt(origin.get_int(0), origin.get_int(1), origin.get_int(2));
            }
        }
    } else {
        const auto radius = options.get_int("radius", 0);
        if (radius < 0 || radius > 3) {
            throw std::runtime_error("Export radius must be from 0 to 3");
        }
        site.segments.clear();
        for (int y = -radius; y <= radius; ++y) {
            for (int x = -radius; x <= radius; ++x) {
                site.segments.push_back(anchor + point(x, y));
            }
        }
    }
    const auto location = overmaps.ter_existing(site.origin).id().str();
    std::ostringstream output;
    JsonOut out(output);
    map_inspection::write_map(
        out, overmaps, maps, {"live", location, g->get_seed(), true}, std::move(site),
        map_inspection::access::existing);
    auto result = std::move(output).str();
    if (result.size() > 32 * 1024 * 1024) { throw std::runtime_error("Map export exceeds 32 MiB"); }
    return result;
}

template <typename... Args>
void bind(sol::table& api, const char* name, sol::table (*operation)(sol::state_view, Args...)) {
    api.set_function(name, [operation](sol::this_state state, Args... args) {
        return operation(sol::state_view(state), args...);
    });
}

// Capture immutable benchmark inputs in the development player. Keep conversion
// to the diagnostic Lua transport outside the measured game-state extraction.
auto concurrency_snapshot(sol::state_view lua) -> sol::table {
    const auto origin = get_avatar().bub_pos();
    auto& here = get_map();
    const auto begin = emscripten_get_now();
    constexpr int side = 83;
    const auto corner = origin - tripoint_rel_ms(41, 41, 0);
    std::vector<char> blockers(side * side);
    here.scent_blockers(blockers, corner, origin + tripoint_rel_ms(41, 41, 0));
    std::vector<int> scent;
    scent.reserve(side * side);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const int transfer = blockers[x * side + y];
            const auto value = g->scent.get(corner + tripoint_rel_ms(x, y, 0));
            scent.push_back((transfer << 20) | std::clamp(value, 0, 65535));
        }
    }
    const auto middle = emscripten_get_now();
    std::vector<int> visibility;
    visibility.reserve(128 * 128);
    for (int y = -64; y < 64; ++y) {
        for (int x = -64; x < 64; ++x) {
            const auto pos = origin + tripoint_rel_ms(x, y, 0);
            visibility.push_back(here.inbounds(pos) && here.is_transparent(pos) ? 255 : 0);
        }
    }
    const auto end = emscripten_get_now();
    auto result = lua.create_table_with("scentMs", middle - begin, "visibilityMs", end - middle);
    auto values = array(lua);
    for (int value : scent) { values.add(value); }
    result["scent"] = values;
    auto mask = array(lua);
    for (int value : visibility) { mask.add(value); }
    result["visibility"] = mask;
    return result;
}

auto run_lua(const std::string& code) -> std::string {
    auto& lua = game_lua();
    auto api = lua.create_table();
    bind(api, "concurrency_snapshot", &concurrency_snapshot);
    api.set_function("concurrency_probe", [](sol::this_state state, unsigned seed) {
        if (seed != 0) { rng_set_engine_seed(seed); }
        auto engine = rng_get_engine();
        auto& pool = get_thread_pool();
        const bool dispatched = pool.submit_returning([] { return is_pool_worker_thread(); }).get();
        return sol::state_view(state).create_table_with(
            "workers", pool.num_workers(), "dispatched", dispatched, "next_random", engine());
    });
    bind(api, "go_to", &go_to);
    bind(api, "npc", &move_to_actor);
    api.set_function("npc_value", [](const std::string& id, const std::string& key) {
        return find_actor(id)->get_value(key);
    });
    bind(api, "give", &give);
    bind(api, "mission_assign", &mission_assign);
    bind(api, "mission_complete", &mission_complete);
    bind(api, "mission_goto", &mission_goto);
    bind(api, "mission_state", &mission_state);
    api.set_function("confirm_terminal_signal", &confirm_terminal_signal);
    bind(api, "state", &game_state);
    api.set_function("set_turn", [](const time_point& turn) { calendar::turn = turn; });
    auto env = sol::environment(lua, sol::create, lua.globals());
    env["harness"] = api;
    auto result = lua.safe_script(code, env, sol::script_pass_on_error, "@browser.lua");
    if (!result.valid()) { throw std::runtime_error(sol::error(result).what()); }
    std::ostringstream output;
    JsonOut json(output);
    if (result.return_count() == 1) {
        write_value(json, result.get<sol::object>());
    } else if (result.return_count() > 1) {
        json.start_array();
        for (const auto& entry : result) { write_value(json, entry.get<sol::object>()); }
        json.end_array();
    } else {
        json.write_null();
    }
    return output.str();
}
} // namespace

bool enabled() { return browser_gameplay_enabled(); }
bool create_character() { return creating; }
bool mission_setup_active() { return mission_setup; }

auto title(const std::function<std::string(const std::string&)>& new_game) -> title_result {
    const auto data = request();
    if (data.empty()) { return title_result::idle; }
    if (data == "state" || data.starts_with("state\n")) {
        reply(R"({"runtime":"title"})");
    } else if (data.starts_with("new\n")) {
        try {
            creating = true;
            started_world = new_game(data.substr(4));
            creating = false;
            return title_result::created;
        } catch (const std::exception& error) {
            creating = false;
            reply(error.what(), false);
        }
    } else if (data.starts_with("snapshot-load\n")) {
        try {
            started_world = browser_snapshot::load(data.substr(14));
            return title_result::restored;
        } catch (const std::exception& error) { reply(error.what(), false); }
    } else {
        reply("This command requires an active game at the gameplay screen.", false);
    }
    return title_result::idle;
}

void gameplay() {
    if (started_world) {
        reply(*started_world);
        started_world.reset();
        return;
    }
    const auto data = request();
    if (data.empty()) { return; }
    try {
        if (data.starts_with("lua\n")) {
            reply(run_lua(data.substr(4)));
        } else if (data.starts_with("export\n")) {
            reply(export_map(data.substr(7)));
        } else if (data == "snapshot-save") {
            reply(browser_snapshot::save());
        } else if (data == "state") {
            reply(write_json(game_state(game_lua())));
        } else if (data.starts_with("state\n")) {
            reply(write_json(selected_state(game_lua(), data.substr(6))));
        } else if (data.starts_with("talk\n")) {
            const auto actor = find_actor(data.substr(5));
            if (!actor->is_active() || actor->abs_pos().z() != get_avatar().abs_pos().z()) {
                approach(actor);
            }
            opening_dialogue = true;
            actor->talk_to_u();
            if (opening_dialogue) {
                throw std::runtime_error("The NPC did not open dialogue: " + actor->idz);
            }
            refresh_gameplay();
        } else {
            throw std::runtime_error("This command requires the title screen.");
        }
    } catch (const std::exception& error) {
        opening_dialogue = false;
        reply(error.what(), false);
    }
}

void dialogue(const std::string& topic, std::span<const std::string> responses) {
    if (opening_dialogue) {
        opening_dialogue = false;
        reply(R"({"runtime":"dialogue"})");
    }
    const auto data = request();
    if (data.empty()) { return; }
    if (data != "state" && !data.starts_with("state\n")) {
        reply("Only state inspection is available while dialogue is open.", false);
        return;
    }
    try {
        auto& lua = game_lua();
        auto state = data == "state" ? game_state(lua) : selected_state(lua, data.substr(6));
        auto options = array(lua);
        for (const auto& response : responses) { options.add(response); }
        state["runtime"] = "dialogue";
        state["dialogue"] = lua.create_table_with("topic", topic, "responses", options);
        reply(write_json(state));
    } catch (const std::exception& error) { reply(error.what(), false); }
}
} // namespace browser_gameplay
