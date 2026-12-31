#include "assign.h"
#include "calendar.h"
#include "condition.h"
#include "debug.h"
#include "enum_conversions.h"
#include "generic_factory.h"
#include "init.h"
#include "item.h"
#include "json.h"
#include "mission.h" // IWYU pragma: associated
#include "npc.h"
#include "rng.h"
#include "type_id_implement.h"

#include <algorithm>
#include <cstdlib>
#include <set>

enum legacy_mission_type_id {
    MISSION_NULL,
    MISSION_GET_ANTIBIOTICS,
    MISSION_GET_SOFTWARE,
    MISSION_GET_ZOMBIE_BLOOD_ANAL,
    MISSION_RESCUE_DOG,
    MISSION_KILL_ZOMBIE_MOM,
    MISSION_REACH_SAFETY,
    MISSION_GET_FLAG,                     // patriot 1
    MISSION_GET_BLACK_BOX,                // patriot 2
    MISSION_GET_BLACK_BOX_TRANSCRIPT,     // patriot 3
    MISSION_EXPLORE_SARCOPHAGUS,          // patriot 4
    MISSION_GET_RELIC,                    // martyr 1
    MISSION_RECOVER_PRIEST_DIARY,         // martyr 2
    MISSION_INVESTIGATE_CULT,             // martyr 3
    MISSION_INVESTIGATE_PRISON_VISIONARY, // martyr 4
    MISSION_GET_RECORD_WEATHER,           // scientist 1
    MISSION_GET_RECORD_PATIENT,           // humanitarian 1
    MISSION_REACH_FEMA_CAMP,              // humanitarian 2
    MISSION_REACH_FARM_HOUSE,             // humanitarian 3
    MISSION_GET_RECORD_ACCOUNTING,        // vigilante 1
    MISSION_GET_SAFE_BOX,                 // vigilante 2
    MISSION_GET_DEPUTY_BADGE,             // vigilante 3
    MISSION_KILL_JABBERWOCK,              // demon slayer 1
    MISSION_KILL_100_Z,                   // demon slayer 2
    MISSION_KILL_HORDE_MASTER,            // demon slayer 3
    MISSION_RECRUIT_TRACKER,              // demon slayer 4
    MISSION_JOIN_TRACKER,                 // demon slayer 4b
    MISSION_FREE_MERCHANTS_EVAC_1,        // Clear Back Bay
    MISSION_FREE_MERCHANTS_EVAC_2,        // Kill Raiders
    MISSION_FREE_MERCHANTS_EVAC_4,        // Acquire Plutonium Cells
    MISSION_OLD_GUARD_REP_1,              // Bandit Pair
    MISSION_OLD_GUARD_REP_2,              // Raider Informant
    MISSION_OLD_GUARD_REP_3,              // Missing without a trace
    MISSION_OLD_GUARD_REP_4,              // Raider Camp
    MISSION_OLD_GUARD_NEC_1,              // Locate Commo team for Necropolis Commander
    MISSION_OLD_GUARD_NEC_2,              // Cull Nightmares
    MISSION_OLD_GUARD_NEC_COMMO_1,        // Build a radio repeater mod
    MISSION_OLD_GUARD_NEC_COMMO_2,        // Disable external power connection
    MISSION_OLD_GUARD_NEC_COMMO_3,        // Install repeater mod in local radio station
    MISSION_OLD_GUARD_NEC_COMMO_4,        // Cyclical mission to install repeater mods
    MISSION_RANCH_FOREMAN_1,              // Rebuild civilization one 2x4 at a time
    MISSION_RANCH_FOREMAN_2,              // Beds need blankets to make
    MISSION_RANCH_FOREMAN_3,              // You can never have enough nails!
    MISSION_RANCH_FOREMAN_4,              // Need salt to trade for seed
    MISSION_RANCH_FOREMAN_5,              // Need liquid fertilizer
    MISSION_RANCH_FOREMAN_6,              // Need stone for well and fireplaces
    MISSION_RANCH_FOREMAN_7,              // Need pipes to finish well and parts for lumberyard
    MISSION_RANCH_FOREMAN_8,              // Need motors to finish sawmill
    MISSION_RANCH_FOREMAN_9,              // Need bleach to sterilize for clinic
    MISSION_RANCH_FOREMAN_10,             // Need first aid kits for clinic
    MISSION_RANCH_FOREMAN_11,             // Need welders for chop-shop
    MISSION_RANCH_FOREMAN_12,             // Need car batteries to power equipment
    MISSION_RANCH_FOREMAN_13,             // Need pair of two-way radios for scavengers
    MISSION_RANCH_FOREMAN_14,             // Need 5 backpacks for scavengers
    MISSION_RANCH_FOREMAN_15,             // Need Homebrewer's Bible for Bar
    MISSION_RANCH_FOREMAN_16,             // Need Sugar for Bar
    MISSION_RANCH_FOREMAN_17,             // Need glass sheets for 1st green house
    MISSION_RANCH_NURSE_1,                // Need aspirin
    MISSION_RANCH_NURSE_2,                // Need hotplates
    MISSION_RANCH_NURSE_3,                // Need multivitamins
    MISSION_RANCH_NURSE_4,                // Need charcoal water filters
    MISSION_RANCH_NURSE_5,                // Need chemistry set
    MISSION_RANCH_NURSE_6,                // Need filter masks
    MISSION_RANCH_NURSE_7,                // Need rubber gloves
    MISSION_RANCH_NURSE_8,                // Need X-Acto
    MISSION_RANCH_NURSE_9,                // Need Guide to Advanced Emergency Care
    MISSION_RANCH_NURSE_10,               // Need flu shot
    MISSION_RANCH_NURSE_11,               // Need empty syringes
    MISSION_RANCH_SCAVENGER_1,            // Need knife spears
    MISSION_RANCH_SCAVENGER_2,            // Need wearable flashlights
    MISSION_RANCH_SCAVENGER_3,            // Need leather body armor
    MISSION_RANCH_SCAVENGER_4,            // Need Molotov cocktails
    MISSION_RANCH_BARTENDER_1,            // Need Stills
    MISSION_RANCH_BARTENDER_2,            // Need Yeast
    MISSION_RANCH_BARTENDER_3,            // Need Sugar Beet Seeds
    MISSION_RANCH_BARTENDER_4,            // Need Metal Tanks
    MISSION_RANCH_BARTENDER_5,            // Need 55-Gallon Drums
    MISSION_FREE_MERCHANTS_EVAC_3,        // Info from Commune
    NUM_MISSION_IDS
};

static const std::map<std::string, std::function<void(mission*)>> mission_function_map = {{
    // Starts
    {"standard", {}},
    {"place_dog", mission_start::place_dog},
    {"place_zombie_mom", mission_start::place_zombie_mom},
    {"kill_horde_master", mission_start::kill_horde_master},
    {"kill_nemesis", mission_start::kill_nemesis},
    {"place_npc_software", mission_start::place_npc_software},
    {"place_priest_diary", mission_start::place_priest_diary},
    {"place_deposit_box", mission_start::place_deposit_box},
    {"find_safety", mission_start::find_safety},
    {"place_book", mission_start::place_book},
    {"reveal_refugee_center", mission_start::reveal_refugee_center},
    {"create_lab_console", mission_start::create_lab_console},
    {"create_hidden_lab_console", mission_start::create_hidden_lab_console},
    {"create_ice_lab_console", mission_start::create_ice_lab_console},
    {"reveal_lab_train_depot", mission_start::reveal_lab_train_depot},
    // Endings
    {"deposit_box", mission_end::deposit_box}
    // Failures
}};

static const std::map<std::string, std::function<bool(const tripoint_abs_omt&)>>
    tripoint_function_map = {
        {{"never", mission_place::never},
         {"always", mission_place::always},
         {"near_town", mission_place::near_town}}};

namespace io {
template <> std::string enum_to_string<mission_origin>(mission_origin data) {
    switch (data) {
        // *INDENT-OFF*
        case ORIGIN_NULL:
            return "ORIGIN_NULL";
        case ORIGIN_GAME_START:
            return "ORIGIN_GAME_START";
        case ORIGIN_OPENER_NPC:
            return "ORIGIN_OPENER_NPC";
        case ORIGIN_ANY_NPC:
            return "ORIGIN_ANY_NPC";
        case ORIGIN_SECONDARY:
            return "ORIGIN_SECONDARY";
        case ORIGIN_COMPUTER:
            return "ORIGIN_COMPUTER";
        // *INDENT-ON*
        case mission_origin::NUM_ORIGIN:
            break;
    }
    debugmsg("Invalid mission_origin");
    abort();
}

template <> std::string enum_to_string<mission_goal>(mission_goal data) {
    switch (data) {
        // *INDENT-OFF*
        case MGOAL_NULL:
            return "MGOAL_NULL";
        case MGOAL_GO_TO:
            return "MGOAL_GO_TO";
        case MGOAL_GO_TO_TYPE:
            return "MGOAL_GO_TO_TYPE";
        case MGOAL_FIND_ITEM:
            return "MGOAL_FIND_ITEM";
        case MGOAL_FIND_ANY_ITEM:
            return "MGOAL_FIND_ANY_ITEM";
        case MGOAL_FIND_ITEM_GROUP:
            return "MGOAL_FIND_ITEM_GROUP";
        case MGOAL_FIND_MONSTER:
            return "MGOAL_FIND_MONSTER";
        case MGOAL_FIND_NPC:
            return "MGOAL_FIND_NPC";
        case MGOAL_ASSASSINATE:
            return "MGOAL_ASSASSINATE";
        case MGOAL_KILL_MONSTER:
            return "MGOAL_KILL_MONSTER";
        case MGOAL_KILL_MONSTER_TYPE:
            return "MGOAL_KILL_MONSTER_TYPE";
        case MGOAL_KILL_MONSTER_SPEC:
            return "MGOAL_KILL_MONSTER_SPEC";
        case MGOAL_KILL_NEMESIS:
            return "MGOAL_KILL_NEMESIS";
        case MGOAL_RECRUIT_NPC:
            return "MGOAL_RECRUIT_NPC";
        case MGOAL_RECRUIT_NPC_CLASS:
            return "MGOAL_RECRUIT_NPC_CLASS";
        case MGOAL_COMPUTER_TOGGLE:
            return "MGOAL_COMPUTER_TOGGLE";
        case MGOAL_TALK_TO_NPC:
            return "MGOAL_TALK_TO_NPC";
        case MGOAL_CONDITION:
            return "MGOAL_CONDITION";
        case MGOAL_KILL_MONSTERS:
            return "MGOAL_KILL_MONSTERS";
        case MGOAL_INTERACT:
            return "MGOAL_INTERACT";
        case MGOAL_DELIVER:
            return "MGOAL_DELIVER";
        case MGOAL_ESCORT:
            return "MGOAL_ESCORT";
        // *INDENT-ON*
        case mission_goal::NUM_MGOAL:
            break;
    }
    debugmsg("Invalid mission_goal");
    abort();
}
} // namespace io

generic_factory<mission_type> mission_type_factory("mission_type");
static DynamicDataLoader::deferred_json deferred;

IMPLEMENT_STRING_AND_INT_IDS(mission_type, mission_type_factory);

void mission_type::load_mission_type(const JsonObject& jo, const std::string& src) {
    mission_type_factory.load(jo, src);
}

void mission_type::reset() {
    mission_type_factory.reset();
    deferred.clear();
}

template <typename Fun>
void assign_function(
    const JsonObject& jo, const std::string& id, Fun& target,
    const std::map<std::string, Fun>& cont) {
    if (jo.has_string(id)) {
        const auto iter = cont.find(jo.get_string(id));
        if (iter != cont.end()) {
            target = iter->second;
        } else {
            jo.throw_error("Invalid mission function", id);
        }
    }
}

void mission_type::load(const JsonObject& jo, const std::string& src) {
    const bool strict = is_strict_enabled(src);

    mandatory(jo, was_loaded, "name", name);

    mandatory(jo, was_loaded, "difficulty", difficulty);
    mandatory(jo, was_loaded, "value", value);

    if (jo.has_member("origins")) {
        origins.clear();
        for (auto& m : jo.get_tags("origins")) {
            origins.emplace_back(io::string_to_enum<mission_origin>(m));
        }
    }

    if (std::ranges::any_of(origins, [](mission_origin origin) {
            return origin == ORIGIN_ANY_NPC || origin == ORIGIN_OPENER_NPC
                || origin == ORIGIN_SECONDARY;
        })) {
        auto djo = jo.get_object("dialogue");
        // TODO: There should be a cleaner way to do it
        mandatory(djo, was_loaded, "describe", dialogue["describe"]);
        mandatory(djo, was_loaded, "offer", dialogue["offer"]);
        mandatory(djo, was_loaded, "accepted", dialogue["accepted"]);
        mandatory(djo, was_loaded, "rejected", dialogue["rejected"]);
        mandatory(djo, was_loaded, "advice", dialogue["advice"]);
        mandatory(djo, was_loaded, "inquire", dialogue["inquire"]);
        optional(djo, was_loaded, "completion_response", dialogue["completion_response"]);
        mandatory(djo, was_loaded, "success", dialogue["success"]);
        optional(djo, was_loaded, "success_lie", dialogue["success_lie"]);
        mandatory(djo, was_loaded, "failure", dialogue["failure"]);
    }

    optional(jo, was_loaded, "description", description);
    optional(jo, was_loaded, "reward_description", reward_description);
    optional(jo, was_loaded, "urgent", urgent);
    optional(jo, was_loaded, "item", item_id, itype_id::NULL_ID());
    optional(jo, was_loaded, "item_group", group_id);
    optional(jo, was_loaded, "count", item_count, 1);
    optional(jo, was_loaded, "required_container", container_id, itype_id::NULL_ID());
    optional(jo, was_loaded, "remove_container", remove_container);
    // intended for situations where closed and open container are different
    optional(jo, was_loaded, "empty_container", empty_container, itype_id::NULL_ID());
    optional(jo, was_loaded, "has_generic_rewards", has_generic_rewards, false);

    const auto parse_phase =
        [&](const JsonObject& owner, const std::string& phase,
            std::function<void(mission*)>& phase_func, bool collect_rewards = false,
            bool allow_required_lua = false, bool allow_required_map_update = false) {
            if (owner.has_string(phase)) {
                if (collect_rewards) { likely_rewards.clear(); }
                assign_function(owner, phase, phase_func, mission_function_map);
            } else if (owner.has_member(phase)) {
                const JsonObject effect = owner.get_object(phase);
                if (!allow_required_lua && effect.has_member("require_lua_success")) {
                    effect.throw_error(
                        "Only stage and objective completion can require Lua success",
                        "require_lua_success");
                }
                if (!parse_funcs(effect, phase_func, collect_rewards,
                                 allow_required_map_update || allow_required_lua)) {
                    deferred.emplace_back(jo.get_source_location(), src);
                    jo.allow_omitted_members();
                    owner.allow_omitted_members();
                    effect.allow_omitted_members();
                    return false;
                }
            }
            return true;
        };
    stages.clear();
    named_targets.clear();
    if (jo.has_member("stages")) {
        if (jo.has_member("goal")) { jo.throw_error("Specify either goal or stages, not both"); }
        goal = MGOAL_NULL;
        report_to_giver = jo.get_bool("report_to_giver", true);
        if (jo.has_member("targets")) {
            const auto targets = jo.get_object("targets");
            for (const auto& member : targets) {
                if (member.is_comment()) { continue; }
                const auto kind = member.get_string();
                if (member.name().empty()
                    || (kind != "location" && kind != "npc" && kind != "terminal"
                        && kind != "creature" && kind != "fixture" && kind != "item")) {
                    targets.throw_error("Invalid named mission target ID or kind", member.name());
                }
                named_targets.emplace(
                    member.name(),
                    kind == "npc"        ? mission_target_kind::npc
                    : kind == "terminal" ? mission_target_kind::terminal
                    : kind == "creature" ? mission_target_kind::creature
                    : kind == "fixture"  ? mission_target_kind::fixture
                    : kind == "item"
                        ? mission_target_kind::item
                        : mission_target_kind::location);
            }
        }
        const auto read_target =
            [&](const JsonObject& owner, const std::string& field, mission_target_kind kind) {
                auto id = owner.get_string(field);
                const auto found = named_targets.find(id);
                if (found == named_targets.end() || found->second != kind) {
                    owner.throw_error(
                        "Unknown named mission target or incompatible target kind", field);
                }
                return id;
            };
        std::map<std::string, std::size_t> objective_stages;
        std::set<std::string> stage_ids;
        std::size_t next_group = 0;
        const auto read_objective =
            [&](const auto& self, const JsonObject& obj, bool deferred_alternative)
            -> std::optional<mission_objective> {
            mission_objective result;
            obj.read("description", result.description);
            const bool all = obj.has_member("all_of");
            result.any = obj.has_member("any_of");
            if (static_cast<int>(all) + static_cast<int>(result.any) + obj.has_member("goal")
                != 1) {
                obj.throw_error("Specify exactly one of goal, all_of, or any_of");
            }
            if (all || result.any) {
                result.id = obj.get_string("id", "");
                for (const JsonObject child : obj.get_array(all ? "all_of" : "any_of")) {
                    auto parsed =
                        self(self, child,
                             deferred_alternative || (result.any && !child.has_member("goal")));
                    if (!parsed) {
                        obj.allow_omitted_members();
                        return std::nullopt;
                    }
                    result.children.push_back(std::move(*parsed));
                }
                if (result.children.empty()) {
                    obj.throw_error("Objective groups cannot be empty");
                }
            } else {
                result.id = obj.get_string("id");
                result.goal = obj.get_enum_value<mission_goal>("goal");
                if (result.id.empty()) { obj.throw_error("Objective ID cannot be empty", "id"); }
                if (result.goal == MGOAL_FIND_ITEM || result.goal == MGOAL_DELIVER) {
                    obj.read("item", result.item, true);
                    result.count = obj.get_int("count", 1);
                    if (result.count < 1) {
                        obj.throw_error("Item count must be positive", "count");
                    }
                    if (result.goal == MGOAL_DELIVER) {
                        if (deferred_alternative) {
                            obj.throw_error(
                                "Delivery cannot be part of a grouped alternative", "goal");
                        }
                        if (obj.has_member("deposit")) {
                            if (obj.has_member("recipient")) {
                                obj.throw_error("Specify either recipient or deposit", "deposit");
                            }
                            result.target =
                                read_target(obj, "deposit", mission_target_kind::fixture);
                        } else {
                            result.target = read_target(obj, "recipient", mission_target_kind::npc);
                        }
                        result.mission_item = obj.get_bool("mission_item", false);
                    }
                } else if (result.goal == MGOAL_GO_TO) {
                    result.target = read_target(obj, "target", mission_target_kind::location);
                } else if (result.goal == MGOAL_GO_TO_TYPE) {
                    obj.read("destination", result.terrain, true);
                } else if (result.goal == MGOAL_FIND_ITEM_GROUP) {
                    obj.read("item_group", result.item_group, true);
                    obj.read("required_container", result.container);
                    result.count = obj.get_int("count", 1);
                    if (result.count < 1) {
                        obj.throw_error("Item count must be positive", "count");
                    }
                } else if (result.goal == MGOAL_KILL_MONSTER_TYPE
                           || result.goal == MGOAL_KILL_MONSTER_SPEC) {
                    if (result.goal == MGOAL_KILL_MONSTER_TYPE) {
                        obj.read("monster_type", result.monster_type, true);
                    } else {
                        obj.read("monster_species", result.monster_species, true);
                    }
                    result.count = obj.get_int("count");
                    if (result.count < 1) {
                        obj.throw_error("Kill count must be positive", "count");
                    }
                } else if (result.goal == MGOAL_RECRUIT_NPC_CLASS) {
                    obj.read("recruit_class", result.recruit_class, true);
                } else if (result.goal == MGOAL_INTERACT) {
                    result.target = obj.get_string("target");
                    const auto target = named_targets.find(result.target);
                    if (target == named_targets.end()
                        || (target->second != mission_target_kind::npc
                            && target->second != mission_target_kind::terminal
                            && target->second != mission_target_kind::fixture
                            && target->second != mission_target_kind::item)) {
                        obj.throw_error(
                            "Expected a named NPC, terminal, fixture, or item", "target");
                    }
                    result.action = obj.get_string("action");
                    if (result.action.empty()) {
                        obj.throw_error("Action cannot be empty", "action");
                    }
                    if (target->second == mission_target_kind::fixture
                        && result.action != "inspect") {
                        obj.throw_error("Fixture interaction requires inspect", "action");
                    }
                    if (target->second == mission_target_kind::terminal
                        && result.action != "mission_signal"
                        && (result.action != "download_software" || item_id.is_null())) {
                        obj.throw_error(
                            "Terminal objectives require mission_signal or download_software with a mission item",
                            "action");
                    }
                } else if (result.goal == MGOAL_COMPUTER_TOGGLE) {
                    result.target = read_target(obj, "target", mission_target_kind::terminal);
                    result.action = "mission_signal";
                } else if (result.goal == MGOAL_KILL_MONSTERS) {
                    obj.read("targets", result.targets, true);
                    const auto unique = std::set(result.targets.begin(), result.targets.end());
                    if (unique.empty() || unique.size() != result.targets.size()
                        || !std::ranges::all_of(unique, [&](const auto& id) {
                               const auto target = named_targets.find(id);
                               return target != named_targets.end()
                                   && target->second == mission_target_kind::creature;
                           })) {
                        obj.throw_error(
                            "Expected a nonempty list of distinct named creatures", "targets");
                    }
                } else if (result.goal == MGOAL_KILL_MONSTER || result.goal == MGOAL_FIND_MONSTER) {
                    result.target = read_target(obj, "target", mission_target_kind::creature);
                } else if (result.goal == MGOAL_ASSASSINATE || result.goal == MGOAL_RECRUIT_NPC
                           || result.goal == MGOAL_TALK_TO_NPC || result.goal == MGOAL_FIND_NPC) {
                    result.target = read_target(obj, "target", mission_target_kind::npc);
                } else if (result.goal == MGOAL_CONDITION) {
                    result.condition = conditional_t<mission_goal_condition_context>(
                        obj.get_member("condition"));
                } else if (result.goal == MGOAL_FIND_ANY_ITEM || result.goal == MGOAL_NULL
                           || result.goal == MGOAL_KILL_NEMESIS) {
                    // These goals have no objective-specific parameters.
                } else if (result.goal == MGOAL_ESCORT) {
                    result.target = obj.get_string("target");
                    const auto target = named_targets.find(result.target);
                    if (target == named_targets.end()
                        || (target->second != mission_target_kind::npc
                            && target->second != mission_target_kind::creature)) {
                        obj.throw_error("Expected a named NPC or creature", "target");
                    }
                    result.destination =
                        read_target(obj, "destination", mission_target_kind::location);
                    result.accompany = obj.get_bool("accompany", true);
                } else {
                    obj.throw_error("Unsupported goal in authored stage", "goal");
                }
            }
            if (result.id.starts_with("@")) {
                obj.throw_error("Reserved objective ID prefix", "id");
            }
            if (result.id.empty()) { result.id = "@" + std::to_string(next_group++); }
            if (!objective_stages.emplace(result.id, stages.size()).second) {
                obj.throw_error("Duplicate objective ID", "id");
            }
            if (!parse_phase(obj, "end", result.end, false, true)) { return std::nullopt; }
            return result;
        };
        std::vector<JsonArray> transitions;
        std::vector<std::string> failure_targets;
        for (const JsonObject stage : jo.get_array("stages")) {
            mission_stage definition;
            definition.id = stage.get_string("id");
            if (definition.id.empty() || definition.id.starts_with("@")
                || !stage_ids.insert(definition.id).second) {
                stage.throw_error("Stage IDs must be nonempty and unique", "id");
            }
            stage.read("description", definition.description, true);
            if (stage.has_member("destination")) {
                definition.destination =
                    read_target(stage, "destination", mission_target_kind::location);
            }
            auto objective = read_objective(read_objective, stage.get_object("objectives"), false);
            if (!objective) {
                jo.allow_omitted_members();
                stage.allow_omitted_members();
                return;
            }
            definition.objective = std::move(*objective);
            transitions.push_back(stage.get_array("transitions"));
            if (stage.has_member("failure_next")) {
                auto next = stage.get_string("failure_next");
                if (next.empty()) { stage.throw_error("Enter a stage ID", "failure_next"); }
                failure_targets.push_back(std::move(next));
            } else {
                failure_targets.emplace_back();
            }
            if (!parse_phase(stage, "start", definition.start, false, false, true)
                || !parse_phase(stage, "end", definition.end, false, true)) {
                return;
            }
            stages.push_back(std::move(definition));
        }
        if (stages.empty()) { jo.throw_error("Mission stages cannot be empty", "stages"); }
        std::vector<bool> reachable(stages.size() + 1);
        reachable.front() = true;
        for (std::size_t index = 0; index < stages.size(); ++index) {
            const auto& stage_id = stages[index].id;
            if (!reachable[index]) {
                jo.throw_error("Unreachable mission stage: " + stage_id, "stages");
            }
            const auto later_stage = [&](const std::string& id) -> std::optional<std::size_t> {
                const auto found = std::ranges::find(stages, id, &mission_stage::id);
                if (found == stages.end() || found <= stages.begin() + index) {
                    return std::nullopt;
                }
                return found - stages.begin();
            };
            if (!failure_targets[index].empty()) {
                stages[index].failure_next = later_stage(failure_targets[index]);
                if (!stages[index].failure_next) {
                    jo.throw_error(
                        "failure_next in " + stage_id + " must name a later stage", "stages");
                }
                reachable[*stages[index].failure_next] = true;
            }
            bool has_default = false;
            for (const JsonObject transition : transitions[index]) {
                if (has_default) {
                    transition.throw_error(
                        "Transition in " + stage_id + " follows an unconditional transition");
                }
                mission_transition rule;
                if (transition.has_member("completed_objective")) {
                    rule.completed_objective = transition.get_string("completed_objective");
                    const auto objective = objective_stages.find(rule.completed_objective);
                    if (rule.completed_objective.starts_with("@")
                        || objective == objective_stages.end()) {
                        transition.throw_error("Unknown objective", "completed_objective");
                    }
                    if (objective->second > index) {
                        transition.throw_error(
                            "Transition in " + stage_id + " cannot check a future objective",
                            "completed_objective");
                    }
                }
                if (transition.has_member("mission_var")) {
                    const auto var = transition.get_object("mission_var");
                    auto key = var.get_string("key");
                    if (key.empty()) {
                        var.throw_error("Mission variable key cannot be empty", "key");
                    }
                    rule.variable.emplace(std::move(key), var.get_string("value"));
                }
                if (transition.has_member("condition")) {
                    rule.condition = conditional_t<mission_goal_condition_context>(
                        transition.get_member("condition"));
                }
                const auto next = transition.get_string("next_stage");
                const auto destination =
                    next == "@complete" ? std::optional(stages.size()) : later_stage(next);
                if (!destination) {
                    transition.throw_error("Transition must name a later stage", "next_stage");
                }
                rule.next_stage = *destination;
                reachable[rule.next_stage] = true;
                has_default = rule.completed_objective.empty() && !rule.variable && !rule.condition;
                stages[index].transitions.push_back(std::move(rule));
            }
            if (!has_default) { reachable[index + 1] = true; }
        }
    } else {
        goal = jo.get_enum_value<decltype(goal)>("goal");
        if (goal == MGOAL_INTERACT || goal == MGOAL_DELIVER || goal == MGOAL_ESCORT) {
            jo.throw_error("This goal requires a stage", "goal");
        }
        mission_stage definition;
        definition.id = "default";
        definition.objective.id = "default";
        definition.objective.goal = goal;
        definition.objective.mission_parameters = true;
        if (goal == MGOAL_COMPUTER_TOGGLE) {
            definition.objective.action = jo.get_string("computer_action");
            if (definition.objective.action != "complete_disable_external_power"
                && definition.objective.action != "repeater_mod") {
                jo.throw_error("Unsupported shared terminal action", "computer_action");
            }
        }
        stages.push_back(std::move(definition));
    }

    assign_function(jo, "place", place, tripoint_function_map);
    if (jo.has_member("start")) {
        prepare_target = {};
        planned_target.reset();
    }
    if (!parse_phase(jo, "start", start, false, false, true)) { return; }
    if (!parse_phase(jo, "end", end, true)) { return; }
    if (!parse_phase(jo, "fail", fail)) { return; }

    assign(jo, "deadline_low", deadline_low, false, 1_days);
    assign(jo, "deadline_high", deadline_high, false, 1_days);

    optional(jo, was_loaded, "followup", follow_up, mission_type_id::NULL_ID());
    optional(jo, was_loaded, "monster_species", monster_species);
    optional(jo, was_loaded, "monster_type", monster_type, mtype_id::NULL_ID());
    optional(jo, was_loaded, "monster_kill_goal", monster_kill_goal);

    optional(jo, was_loaded, "recruit_class", recruit_class, npc_class_id::NULL_ID());

    assign(jo, "destination", target_id, strict);

    if (jo.has_member("goal_condition")) {
        read_condition<mission_goal_condition_context>(jo, "goal_condition", goal_condition, true);
    }
}

bool mission_type::test_goal_condition(const mission_goal_condition_context& d) const {
    if (goal_condition) { return goal_condition(d); }
    return true;
}

void mission_type::finalize() { DynamicDataLoader::get_instance().load_deferred(deferred); }

void mission_type::check_consistency() {
    for (const auto& m : get_all()) {
        for (const auto& stage : m.stages) {
            const auto check_objective =
                [&](const auto& self, const mission_objective& objective) -> void {
                if (objective.mission_parameters) { return; }
                const auto check = [&](const auto& id, const char* field) {
                    if (id.is_null() || !id.is_valid()) {
                        debugmsg("Mission %s stage %s objective %s has invalid %s: %s",
                                 m.id.c_str(), stage.id, objective.id, field, id.str());
                    }
                };
                switch (objective.goal) {
                    case MGOAL_FIND_ITEM:
                    case MGOAL_DELIVER:
                        check(objective.item, "item");
                        break;
                    case MGOAL_FIND_ITEM_GROUP:
                        check(objective.item_group, "item_group");
                        if (!objective.container.is_null()) {
                            check(objective.container, "required_container");
                        }
                        break;
                    case MGOAL_GO_TO_TYPE:
                        check(objective.terrain, "destination");
                        break;
                    case MGOAL_RECRUIT_NPC_CLASS:
                        check(objective.recruit_class, "recruit_class");
                        break;
                    case MGOAL_KILL_MONSTER_TYPE:
                        check(objective.monster_type, "monster_type");
                        break;
                    case MGOAL_KILL_MONSTER_SPEC:
                        check(objective.monster_species, "monster_species");
                        break;
                    default:
                        break;
                }
                for (const auto& child : objective.children) { self(self, child); }
            };
            check_objective(check_objective, stage.objective);
        }
        if (!m.item_id.is_empty() && !m.item_id.is_valid()) {
            debugmsg("Mission %s has undefined item id %s", m.id.c_str(), m.item_id.c_str());
        }
        // 40 is an arbitrary limit, but it's enough to convey the meaning.
        // Any extra details and such belong in the 'description' field.
        if (json_report_strict && m.name.debug_get_raw().length() > 40) {
            debugmsg(
                "Mission %s has name that exceeds recommended width of 40 characters (\"%s\").  "
                "Consider moving the details into 'description' field.",
                m.id, m.name.debug_get_raw());
        }
    }
}

mission_type_id mission_type::from_legacy(int old_id) {
    static const std::vector<mission_type_id> old_id_vec = {
        {mission_type_id("MISSION_NULL"), mission_type_id("MISSION_GET_ANTIBIOTICS"),
         mission_type_id("MISSION_GET_SOFTWARE"), mission_type_id("MISSION_GET_ZOMBIE_BLOOD_ANAL"),
         mission_type_id("MISSION_RESCUE_DOG"), mission_type_id("MISSION_KILL_ZOMBIE_MOM"),
         mission_type_id("MISSION_REACH_SAFETY"), mission_type_id("MISSION_GET_FLAG"),
         mission_type_id("MISSION_GET_BLACK_BOX"),
         mission_type_id("MISSION_GET_BLACK_BOX_TRANSCRIPT"),
         mission_type_id("MISSION_EXPLORE_SARCOPHAGUS"), mission_type_id("MISSION_GET_RELIC"),
         mission_type_id("MISSION_RECOVER_PRIEST_DIARY"),
         mission_type_id("MISSION_INVESTIGATE_CULT"),
         mission_type_id("MISSION_INVESTIGATE_PRISON_VISIONARY"),
         mission_type_id("MISSION_GET_RECORD_WEATHER"),
         mission_type_id("MISSION_GET_RECORD_PATIENT"), mission_type_id("MISSION_REACH_FEMA_CAMP"),
         mission_type_id("MISSION_REACH_FARM_HOUSE"),
         mission_type_id("MISSION_GET_RECORD_ACCOUNTING"), mission_type_id("MISSION_GET_SAFE_BOX"),
         mission_type_id("MISSION_GET_DEPUTY_BADGE"), mission_type_id("MISSION_KILL_JABBERWOCK"),
         mission_type_id("MISSION_KILL_100_Z"), mission_type_id("MISSION_KILL_HORDE_MASTER"),
         mission_type_id("MISSION_RECRUIT_TRACKER"), mission_type_id("MISSION_JOIN_TRACKER"),
         mission_type_id("MISSION_FREE_MERCHANTS_EVAC_1"),
         mission_type_id("MISSION_FREE_MERCHANTS_EVAC_2"),
         mission_type_id("MISSION_FREE_MERCHANTS_EVAC_4"),
         mission_type_id("MISSION_OLD_GUARD_REP_1"), mission_type_id("MISSION_OLD_GUARD_REP_2"),
         mission_type_id("MISSION_OLD_GUARD_REP_3"), mission_type_id("MISSION_OLD_GUARD_REP_4"),
         mission_type_id("MISSION_OLD_GUARD_NEC_1"), mission_type_id("MISSION_OLD_GUARD_NEC_2"),
         mission_type_id("MISSION_OLD_GUARD_NEC_COMMO_1"),
         mission_type_id("MISSION_OLD_GUARD_NEC_COMMO_2"),
         mission_type_id("MISSION_OLD_GUARD_NEC_COMMO_3"),
         mission_type_id("MISSION_OLD_GUARD_NEC_COMMO_4"),
         mission_type_id("MISSION_RANCH_FOREMAN_1"), mission_type_id("MISSION_RANCH_FOREMAN_2"),
         mission_type_id("MISSION_RANCH_FOREMAN_3"), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id::NULL_ID(), mission_type_id::NULL_ID(), mission_type_id::NULL_ID(),
         mission_type_id("MISSION_FREE_MERCHANTS_EVAC_3"),
         // This is to help with the bugged find book mission
         mission_type_id("MISSION_NULL")}};

    if (old_id >= 0 && old_id < static_cast<int>(old_id_vec.size())) { return old_id_vec[old_id]; }

    debugmsg("Invalid legacy mission id: %d", old_id);
    return mission_type_id("MISSION_NULL");
}

const mission_type* mission_type::get(const mission_type_id& id) {
    if (id.is_null()) { return nullptr; }

    return &id.obj();
}

const std::vector<mission_type>& mission_type::get_all() { return mission_type_factory.get_all(); }

mission_type_id mission_type::get_random_id(
    const mission_origin origin, const tripoint_abs_omt& p) {
    std::vector<mission_type_id> valid;
    for (auto& t : get_all()) {
        if (!std::ranges::contains(t.origins, origin)) { continue; }
        if (t.place(p)) { valid.push_back(t.id); }
    }
    return random_entry(valid, mission_type_id::NULL_ID());
}
