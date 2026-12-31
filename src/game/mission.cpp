#include "mission.h"

#include "avatar.h"
#include "catalua_hooks.h"
#include "catalua_sol.h"
#include "creature.h"
#include "debug.h"
#include "enum_conversions.h"
#include "game.h"
#include "game/creature_lookup.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_group.h"
#include "kill_tracker.h"
#include "line.h"
#include "map/map.h"
#include "mapgen/mapgen_constructor.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "npc.h"
#include "npc_class.h"
#include "npctalk.h"
#include "output.h"
#include "overmap/overmap.h"
#include "overmap/overmapbuffer.h"
#include "profile.h"
#include "requirements.h"
#include "string_formatter.h"
#include "translations.h"

#include <algorithm>
#include <cstdlib>
#include <istream>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>
#include <unordered_map>
#include <utility>

auto mission_type::create(const character_id& npc_id) const -> mission {
    mission ret;
    ret.uid = g->assign_mission_id();
    ret.type = this;
    ret.npc_id = npc_id;
    ret.item_id = item_id;
    ret.item_count = item_count;
    ret.value = value;
    ret.follow_up = follow_up;
    ret.monster_species = monster_species;
    ret.monster_type = monster_type;
    ret.monster_kill_goal = monster_kill_goal;

    if (deadline_low != 0_turns || deadline_high != 0_turns) {
        ret.deadline = calendar::turn + rng(deadline_low, deadline_high);
    } else {
        ret.deadline = calendar::start_of_cataclysm;
    }

    return ret;
}

auto mission_type::tname() const -> std::string { return name.translated(); }

static std::unordered_map<int, mission> world_missions;

auto mission::reserve_new(const mission_type_id& type, const character_id& npc_id) -> mission* {
    auto tmp = mission_type::get(type)->create(npc_id);
    if (npc_id.is_valid()) {
        const npc* giver = ::find_npc(npc_id);
        if (giver != nullptr) { tmp.set_dimension(giver->get_dimension()); }
    }
    // TODO: Warn about overwrite?
    mission& miss = world_missions[tmp.uid] = tmp;
    return &miss;
}

auto mission::find(int id) -> mission* {
    const auto iter = world_missions.find(id);
    if (iter != world_missions.end()) { return &iter->second; }
    debugmsg("requested mission with uid %d does not exist", id);
    return nullptr;
}

auto mission::get_all_active() -> std::vector<mission*> {
    std::vector<mission*> ret;
    ret.reserve(world_missions.size());
    for (auto& pr : world_missions) { ret.push_back(&pr.second); }

    return ret;
}

void mission::add_existing(const mission& m) { world_missions[m.uid] = m; }

void mission::process_all() {
    ZoneScoped;
    // Completion can add a follow-up and invalidate the mission map's iterators.
    auto active = std::vector<mission*>();
    for (auto& [id, job] : world_missions) {
        if (job.in_progress()) { active.push_back(&job); }
    }
    for (auto* job : active) { job->process(); }
}

auto mission::to_ptr_vector(const std::vector<int>& vec) -> std::vector<mission*> {
    std::vector<mission*> result;
    for (auto& id : vec) {
        const auto miss = find(id);
        if (miss != nullptr) { result.push_back(miss); }
    }
    return result;
}

auto mission::to_uid_vector(const std::vector<mission*>& vec) -> std::vector<int> {
    std::vector<int> result;
    result.reserve(vec.size());
    for (auto& miss : vec) { result.push_back(miss->uid); }
    return result;
}

void mission::clear_all() { world_missions.clear(); }

void mission::on_creature_death(Creature& poor_dead_dude) {
    if (poor_dead_dude.is_hallucination()) { return; }
    auto* mon = dynamic_cast<monster*>(&poor_dead_dude);
    if (mon != nullptr) {
        if (mon->is_nemesis()) {
            // The nemesis monster doesn't have a mission attached because it's an overmap horde.
            bool legacy_notified = false;
            for (auto* job : ::get_avatar().get_active_missions()) {
                if (!legacy_notified && job->type->goal == MGOAL_KILL_NEMESIS) {
                    job->step_complete(1);
                    legacy_notified = true;
                }
                if (const auto* objective = job->find_active_objective([](const auto& node) {
                        return node.goal == MGOAL_KILL_NEMESIS;
                    })) {
                    job->completed_objectives.insert(objective->id);
                }
            }
            if (legacy_notified && mon->mission_id == -1) { return; }
        }
        if (mon->mission_id == -1) { return; }
        const auto mission = mission::find(mon->mission_id);
        if (!mission) { return; }
        if (mission->named_creatures.contains(mon->mission_target)) {
            mission->dead_targets.insert(mon->mission_target);
        }
        const auto type = mission->type;
        if (type->goal == MGOAL_FIND_MONSTER) { mission->fail(); }
        if (type->goal == MGOAL_KILL_MONSTER) { mission->step_complete(1); }
        if (type->goal == MGOAL_KILL_MONSTERS) {
            if (--mission->monster_kill_goal <= 0) { mission->step_complete(1); }
        }
        return;
    }
    npc* p = dynamic_cast<npc*>(&poor_dead_dude);
    if (p == nullptr) {
        // Must be the player
        for (auto& miss : ::get_avatar().get_active_missions()) {
            // mission is free and can be reused
            miss->player_id = character_id();
        }
        // The missions remains assigned to the (dead) character. This should not cause any problems
        // as the character is dismissed anyway.
        // Technically, the active missions could be moved to the failed mission section.
        return;
    }
    const auto dead_guys_id = p->getID();
    for (auto& e : world_missions) {
        mission& i = e.second;
        if (!i.in_progress()) { continue; }
        for (const auto& [id, subject] : i.named_npcs) {
            if (subject == dead_guys_id) { i.dead_targets.insert(id); }
        }
        // complete the mission if you needed killing
        if (i.type->goal == MGOAL_ASSASSINATE && i.target_npc_id == dead_guys_id) {
            i.step_complete(1);
        }
        // fail the mission if the mission giver dies
        if (i.npc_id == dead_guys_id) { i.fail(); }
        // fail the mission if recruit target dies
        if (i.type->goal == MGOAL_RECRUIT_NPC && i.target_npc_id == dead_guys_id) { i.fail(); }
    }
}

void mission::on_talk_with_npc(const character_id& npc_id) {
    if (const auto* objective = find_active_objective([&](const mission_objective& node) {
            if (node.goal != MGOAL_TALK_TO_NPC && node.goal != MGOAL_FIND_NPC) { return false; }
            const auto target = named_npcs.find(node.target);
            return target != named_npcs.end() && target->second == npc_id;
        })) {
        completed_objectives.insert(objective->id);
        process();
        return;
    }
    switch (type->goal) {
        case MGOAL_TALK_TO_NPC:
            // If our goal is to talk to this npc, and we haven't yet completed a step for this
            // mission, then complete a step.
            if (npc_id == target_npc_id && step == 0) { step_complete(1); }
            break;
        default:
            break;
    }
}

auto mission::reserve_random(
    const mission_origin origin, const tripoint_abs_omt& p, const character_id& npc_id)
    -> mission* {
    const auto type = mission_type::get_random_id(origin, p);
    if (type.is_null()) { return nullptr; }
    return mission::reserve_new(type, npc_id);
}

void mission::assign(avatar& u) {
    if (player_id == u.getID()) {
        debugmsg("strange: player is already assigned to mission %d", uid);
        return;
    }
    if (player_id.is_valid()) {
        debugmsg("tried to assign mission %d to player, but mission is already assigned to %d", uid,
                 player_id.get_value());
        return;
    }
    const bool starting = status == mission_status::yet_to_start;
    if (starting && !npc_id.is_valid() && !type->stages.front().objective.mission_parameters) {
        set_dimension(u.get_dimension());
    }
    const bool missing_target = starting && type->prepare_target && !type->prepare_target(this);
    if (missing_target && npc_id.is_valid()) { return; }

    player_id = u.getID();
    u.on_mission_assignment(*this);
    if (missing_target) {
        // A scripted assignment without a giver has no offer to return to.
        fail();
        return;
    }
    if (starting) {
        const kill_tracker& kills = ::get_kill_tracker();
        if (type->goal == MGOAL_KILL_MONSTER_TYPE && monster_type != mtype_id::NULL_ID()) {
            kill_count_to_reach = kills.kill_count(monster_type) + monster_kill_goal;
        } else if (type->goal == MGOAL_KILL_MONSTER_SPEC) {
            kill_count_to_reach = kills.kill_count(monster_species) + monster_kill_goal;
        }
        if (type->deadline_low != 0_turns || type->deadline_high != 0_turns) {
            deadline = calendar::turn + rng(type->deadline_low, type->deadline_high);
        } else {
            deadline = calendar::start_of_cataclysm;
        }
        type->start(this);
        if (status != mission_status::yet_to_start) { return; }
        status = mission_status::in_progress;
        enter_stage(0);
        if (!in_progress()) { return; }
        cata::run_hooks("on_mission_start", [&](auto& params) {
            params["mission_type"] = this->type;
            params["mission"] = this;
        });
    }
}

void mission::fail() {
    if (status == mission_status::failure || status == mission_status::success) { return; }
    status = mission_status::failure;
    if (::get_avatar().getID() == player_id) { ::get_avatar().on_mission_finished(*this); }

    type->fail(this);
    cata::run_hooks("on_mission_end", [&](auto& params) {
        params["mission_type"] = this->type;
        params["mission"] = this;
    });
}

void mission::request_stage_failure() {
    if (status == mission_status::yet_to_start) {
        fail();
        return;
    }
    if (!in_progress()) { return; }
    if (active_stage >= type->stages.size() || type->stages.front().objective.mission_parameters) {
        fail();
    } else {
        stage_failure_requested = true;
    }
}

void mission::set_target_to_mission_giver() {
    if (has_target() && !objective_destination) { objective_destination = target; }
    const auto giver = ::find_npc(npc_id);
    if (giver != nullptr) {
        target = giver->abs_omt_pos();
    } else {
        target = overmap::invalid_tripoint;
    }
}

void mission::step_complete(const int _step) {
    step = _step;
    switch (type->goal) {
        case MGOAL_FIND_ITEM:
        case MGOAL_FIND_ITEM_GROUP:
        case MGOAL_FIND_MONSTER:
        case MGOAL_ASSASSINATE:
        case MGOAL_KILL_MONSTER:
        case MGOAL_KILL_MONSTERS:
        case MGOAL_COMPUTER_TOGGLE:
        case MGOAL_TALK_TO_NPC:
            // Go back and report.
            set_target_to_mission_giver();
            break;
        default:
            // Suppress warnings
            break;
    }
}

void mission::wrap_up() {
    if (!in_progress()) { return; }
    if (!type->stages.front().objective.mission_parameters && active_stage < type->stages.size()) {
        debugmsg("Cannot finish mission %d before its final stage is complete", uid);
        return;
    }
    auto& u = ::get_avatar();
    if (u.getID() != player_id) {
        // This is called from npctalk.cpp, the npc should only offer the option to wrap up mission
        // that have been assigned to the current player.
        debugmsg("mission::wrap_up called, player %d was assigned, but current player is %d",
                 player_id.get_value(), u.getID().get_value());
        return;
    }

    const auto& first = type->stages.front();
    if (first.objective.mission_parameters) {
        completed_objectives.insert(first.objective.id);
        completed_stages.insert(first.id);
        enter_stage(type->stages.size());
    }
    status = mission_status::success;
    u.on_mission_finished(*this);
    if (first.objective.mission_parameters) { consume_goal_items(first.objective.goal, u); }
    type->end(this);
    cata::run_hooks("on_mission_end", [&](auto& params) {
        params["mission_type"] = this->type;
        params["mission"] = this;
    });
}

void mission::consume_goal_items(mission_goal goal, avatar& u) {
    std::vector<item_comp> comps;
    switch (goal) {
        case MGOAL_FIND_ITEM_GROUP: {
            inventory tmp_inv = u.crafting_inventory();
            std::vector<item*> items = std::vector<item*>();
            tmp_inv.dump(items);
            item_group_id grp_type = type->group_id;
            itype_id container = type->container_id;
            bool specific_container_required = !container.is_null();
            bool remove_container = type->remove_container;
            itype_id empty_container = type->empty_container;

            std::map<itype_id, int> matches = std::map<itype_id, int>();
            get_all_item_group_matches(
                items, grp_type, matches, container, itype_id::NULL_ID(),
                specific_container_required);

            for (std::pair<const itype_id, int>& cnt : matches) {
                if (cnt.second >= type->item_count) {
                    comps.emplace_back(cnt.first, type->item_count);
                }
            }

            u.consume_items(comps);

            if (remove_container) {
                std::vector<item_comp> container_comp = std::vector<item_comp>();
                if (!empty_container.is_null()) {
                    container_comp.emplace_back(empty_container, type->item_count);
                    u.consume_items(container_comp);
                } else {
                    container_comp.emplace_back(container, type->item_count);
                    u.consume_items(container_comp);
                }
            }
        } break;

        case MGOAL_FIND_ITEM:
            comps.emplace_back(type->item_id, item_count);
            u.consume_items(comps);
            break;
        case MGOAL_FIND_ANY_ITEM:
            u.remove_mission_items(uid);
            break;
        default:
            // Suppress warnings
            break;
    }
}

auto mission::is_complete(const character_id& _npc_id) const -> bool {
    if (status == mission_status::success) { return true; }
    const auto& objective = type->stages.front().objective;
    if (objective.mission_parameters) { return objective_ready(objective, _npc_id); }
    return in_progress() && active_stage == type->stages.size()
        && (!npc_id.is_valid() || npc_id == _npc_id);
}

bool mission::objective_ready(
    const mission_objective& objective, const character_id& reporting_npc) const {
    const bool concise = objective.mission_parameters;
    auto& player = get_avatar();
    const bool can_report = !npc_id.is_valid() || npc_id == reporting_npc;
    if (objective.goal == MGOAL_INTERACT || objective.goal == MGOAL_DELIVER
        || objective.goal == MGOAL_COMPUTER_TOGGLE || objective.goal == MGOAL_KILL_NEMESIS) {
        return concise && step >= 1;
    }
    if (objective.goal == MGOAL_ESCORT) { return escort_has_arrived(objective); }
    if (objective.goal == MGOAL_CONDITION) {
        auto context = condition_context();
        if (concise) {
            return npc_id == reporting_npc && context.beta && type->test_goal_condition(context);
        }
        if (context.beta) { return objective.condition(context); }
        auto placeholder = standard_npc("Default");
        context.beta = &placeholder;
        return objective.condition(context);
    }
    if (objective.goal == MGOAL_NULL) { return !concise; }
    if (objective.goal == MGOAL_TALK_TO_NPC) { return concise && step >= 1; }
    if (objective.goal == MGOAL_FIND_NPC) { return concise && npc_id == reporting_npc; }
    if (objective.goal == MGOAL_FIND_ANY_ITEM) {
        return (!concise || can_report) && player.has_mission_item(uid);
    }
    if (objective.goal == MGOAL_KILL_MONSTER_TYPE || objective.goal == MGOAL_KILL_MONSTER_SPEC) {
        if (concise) {
            const auto& tracker = ::get_kill_tracker();
            const auto kills =
                objective.goal == MGOAL_KILL_MONSTER_TYPE
                    ? tracker.kill_count(monster_type)
                    : tracker.kill_count(monster_species);
            return kills >= kill_count_to_reach;
        }
        const auto baseline = kill_baselines.find(objective.id);
        return baseline != kill_baselines.end()
            && objective_kills(objective) - baseline->second >= objective.count;
    }
    if (objective.goal == MGOAL_RECRUIT_NPC_CLASS) {
        const auto npcs = get_overmapbuffer(player.get_dimension()).get_npcs_near_player(100);
        return std::ranges::any_of(npcs, [&](const auto& actor) {
            return actor->myclass == (concise ? recruit_class : objective.recruit_class)
                && actor->is_player_ally();
        });
    }
    if (objective.goal == MGOAL_GO_TO_TYPE) {
        return is_ot_match(
            concise ? type->target_id.str() : objective.terrain.str(),
            get_overmapbuffer(player.get_dimension()).ter(player.abs_omt_pos()),
            ot_match_type::type);
    }
    if (objective.goal == MGOAL_KILL_MONSTER || objective.goal == MGOAL_ASSASSINATE) {
        return concise ? step >= 1 : dead_targets.contains(objective.target);
    }
    if (objective.goal == MGOAL_KILL_MONSTERS) {
        return concise ? step >= 1 : std::ranges::all_of(objective.targets, [&](const auto& id) {
            return dead_targets.contains(id);
        });
    }
    if (objective.goal == MGOAL_RECRUIT_NPC) {
        const auto target = named_npcs.find(objective.target);
        const auto* actor =
            concise ? ::find_npc(target_npc_id)
            : target == named_npcs.end()
                ? nullptr
                : ::find_npc(target->second);
        return actor && actor->is_player_ally();
    }
    if (objective.goal == MGOAL_FIND_MONSTER) {
        if (concise && !can_report) { return false; }
        return g->get_creature_if([&](const Creature& subject) {
            const auto* mon = subject.as_monster();
            return mon && mon->mission_id == uid
                && (concise
                    || (mon->mission_target == objective.target && !mon->is_dead_state()
                        && mon->get_dimension() == player.get_dimension()));
        }) != nullptr;
    }
    if (objective.goal == MGOAL_GO_TO) {
        if (concise) { return rl_dist(player.abs_omt_pos(), target) <= 1; }
        const auto location = named_locations.find(objective.target);
        return location != named_locations.end()
            && location->second.dimension == player.get_dimension()
            && rl_dist(location->second.position, player.abs_omt_pos()) <= 1;
    }
    if (objective.goal == MGOAL_FIND_ITEM_GROUP) {
        auto inventory = player.crafting_inventory();
        auto items = std::vector<item*>();
        inventory.dump(items);
        auto group = concise ? type->group_id : objective.item_group;
        const auto& container = concise ? type->container_id : objective.container;
        const auto count = concise ? type->item_count : objective.count;
        auto matches = std::map<itype_id, int>();
        auto requires_container = !container.is_null();
        get_all_item_group_matches(
            items, group, matches, container, itype_id::NULL_ID(), requires_container);
        return std::ranges::any_of(matches, [&](const auto& entry) {
            return entry.second >= count;
        });
    }
    if (objective.goal != MGOAL_FIND_ITEM || (concise && !can_report)) { return false; }
    const auto& inventory = player.crafting_inventory();
    if (concise) {
        return inventory.has_amount(type->item_id, item_count)
            || (inventory.has_amount(type->item_id, 1)
                && inventory.has_charges(type->item_id, item_count));
    }
    return item::count_by_charges(objective.item)
             ? inventory.has_charges(objective.item, objective.count)
             : inventory.has_amount(objective.item, objective.count);
}

auto mission::escort_has_arrived(const mission_objective& objective) const -> bool {
    const auto location = named_locations.find(objective.destination);
    if (location == named_locations.end()) { return false; }
    const auto& [position, dimension] = location->second;
    const auto& player = get_avatar();
    if (objective.accompany
        && (player.get_dimension() != dimension || player.abs_omt_pos() != position)) {
        return false;
    }

    const auto arrived = [&](const Creature& subject) {
        return !subject.is_dead_state() && subject.get_dimension() == dimension
            && project_to<coords::omt>(subject.abs_pos()) == position;
    };
    if (const auto subject = named_npcs.find(objective.target); subject != named_npcs.end()) {
        const auto* actor = ::find_npc(subject->second);
        return actor && arrived(*actor);
    }
    if (!named_creatures.contains(objective.target)) { return false; }
    return g->get_creature_if([&](const Creature& subject) {
        const auto* mon = dynamic_cast<const monster*>(&subject);
        return mon && mon->mission_id == uid && mon->mission_target == objective.target
            && mon->friendly != 0 && arrived(*mon);
    }) != nullptr;
}

auto mission::objective_is_viable(const mission_objective& objective) const -> bool {
    if (dead_targets.empty() || objective_is_complete(objective.id)) { return true; }
    if (objective.children.empty()) {
        return (objective.goal != MGOAL_ESCORT && objective.goal != MGOAL_RECRUIT_NPC
                && objective.goal != MGOAL_FIND_MONSTER && objective.goal != MGOAL_INTERACT)
            || !dead_targets.contains(objective.target);
    }
    const auto viable = [&](const auto& child) { return objective_is_viable(child); };
    return objective.any
             ? std::ranges::any_of(objective.children, viable)
             : std::ranges::all_of(objective.children, viable);
}

bool mission::advance_objective(
    const mission_objective& objective, const character_id& reporting_npc) {
    if (completed_objectives.contains(objective.id)) { return true; }
    if (!objective_is_viable(objective)) { return false; }
    if (objective.children.empty()) {
        if (!objective_ready(objective, reporting_npc)) { return false; }
    } else {
        bool complete = !objective.any;
        for (const auto& child : objective.children) {
            const bool child_complete = advance_objective(child, reporting_npc);
            if (objective.any && child_complete) {
                const auto discard = [&](const auto& self, const mission_objective& node) -> void {
                    completed_objectives.erase(node.id);
                    for (const auto& nested : node.children) { self(self, nested); }
                };
                for (const auto& alternative : objective.children) {
                    if (&alternative != &child) { discard(discard, alternative); }
                }
                complete = true;
                break;
            }
            if (!objective.any && !child_complete) { complete = false; }
        }
        if (!complete) { return false; }
    }
    completed_objectives.insert(objective.id);
    return true;
}

void mission::apply_objective_effects(const mission_objective& objective) {
    if (!in_progress() || stage_failure_requested
        || (objective.any && !objective_is_complete(objective.id))) {
        return;
    }
    for (const auto& child : objective.children) { apply_objective_effects(child); }
    if (in_progress() && !stage_failure_requested && objective.end
        && objective_is_complete(objective.id)
        && applied_objective_effects.insert(objective.id).second) {
        objective.end(this);
    }
}

void mission::get_all_item_group_matches(
    std::vector<item*>& items, item_group_id& grp_type, std::map<itype_id, int>& matches,
    const itype_id& required_container, const itype_id& actual_container,
    bool& specific_container_required) {
    for (item* itm : items) {
        bool correct_container =
            (required_container == actual_container) || !specific_container_required;

        bool item_in_group = item_group::group_contains_item(grp_type, itm->typeId());

        // check whether item itself is target
        if (item_in_group && correct_container) { matches[itm->typeId()] += itm->count(); }

        // recursivly check item contents for target
        if (itm->is_container() && !itm->is_container_empty()) {
            // TODO!: check, this is some weird shit
            std::vector<item*> content_list = itm->contents.all_items_top();
            std::vector<item*> content = std::vector<item*>();

            // list of item into list item*
            std::ranges::transform(content_list, std::back_inserter(content), [](item* p) {
                return p;
            });

            get_all_item_group_matches(
                content, grp_type, matches, required_container, (itm->typeId()),
                specific_container_required);
        }
    }
}

auto mission::has_deadline() const -> bool { return deadline != calendar::start_of_cataclysm; }

auto mission::get_deadline() const -> time_point { return deadline; }

auto mission::get_description() const -> std::string {
    if (in_progress() && !type->stages.front().objective.mission_parameters) {
        if (active_stage == type->stages.size()) { return _("Report back to the quest giver."); }
        const auto& stage = type->stages[active_stage];
        auto description = stage.description.translated();
        const auto append =
            [&](const auto& self, const mission_objective& node, int depth) -> void {
            description += "\n" + std::string(depth * 2, ' ');
            if (node.children.empty()) {
                const auto requirement = [&]() -> std::string {
                    if (!node.description.empty()) { return node.description.translated(); }
                    switch (node.goal) {
                        case MGOAL_ESCORT:
                            return _("Escort the subject to the designated location.");
                        case MGOAL_DELIVER:
                            return string_format(
                                _("Deliver %1$d %2$s"), node.count,
                                item::nname(node.item, node.count));
                        case MGOAL_INTERACT:
                        case MGOAL_COMPUTER_TOGGLE:
                            return _("Perform the designated interaction.");
                        case MGOAL_GO_TO:
                        case MGOAL_GO_TO_TYPE:
                            return _("Reach the designated location.");
                        case MGOAL_FIND_ITEM:
                            return string_format(
                                _("Acquire %1$d %2$s"), node.count,
                                item::nname(node.item, node.count));
                        case MGOAL_FIND_ITEM_GROUP:
                        case MGOAL_FIND_ANY_ITEM:
                            return _("Recover the required supplies.");
                        case MGOAL_KILL_MONSTER:
                        case MGOAL_KILL_MONSTERS:
                        case MGOAL_KILL_NEMESIS:
                        case MGOAL_ASSASSINATE:
                            return _("Eliminate the designated target.");
                        case MGOAL_KILL_MONSTER_TYPE:
                        case MGOAL_KILL_MONSTER_SPEC:
                            return string_format(
                                _("Defeat %d of the designated enemies."), node.count);
                        case MGOAL_TALK_TO_NPC:
                            return _("Talk to the designated person.");
                        case MGOAL_FIND_NPC:
                        case MGOAL_FIND_MONSTER:
                            return _("Find the designated subject.");
                        case MGOAL_RECRUIT_NPC:
                        case MGOAL_RECRUIT_NPC_CLASS:
                            return _("Recruit the designated ally.");
                        default:
                            return _("Meet the stage requirement.");
                    }
                }();
                description +=
                    completed_objectives.contains(node.id)
                        ? string_format(_("Completed: %s"), requirement)
                    : !objective_is_active(node.id)
                        ? string_format(_("Unavailable: %s"), requirement)
                        : requirement;
            } else {
                description += node.any ? _("Any of:") : _("All of:");
                for (const auto& child : node.children) { self(self, child, depth + 1); }
            }
            if (!node.children.empty() && !objective_is_viable(node)) {
                description += _(" (Unavailable)");
            }
        };
        append(append, stage.objective, 0);
        return description;
    }
    return type->description.translated();
}

auto mission::active_destination() const -> const std::string* {
    if (!in_progress() || active_stage >= type->stages.size()) { return nullptr; }
    const auto& destination = type->stages[active_stage].destination;
    return destination.empty() ? nullptr : &destination;
}

auto mission::has_target() const -> bool { return get_target() != overmap::invalid_tripoint; }

auto mission::get_objective_destination() const -> std::optional<tripoint_abs_omt> {
    if (objective_destination) { return objective_destination; }
    if (has_target()) { return get_target(); }
    return std::nullopt;
}

auto mission::get_target() const -> tripoint_abs_omt {
    if (const auto* id = active_destination()) {
        const auto location = named_locations.find(*id);
        return location == named_locations.end()
                 ? overmap::invalid_tripoint
                 : location->second.position;
    }
    if (in_progress() && active_stage == type->stages.size() && npc_id.is_valid()) {
        const auto* giver = ::find_npc(npc_id);
        return giver ? giver->abs_omt_pos() : overmap::invalid_tripoint;
    }
    return target;
}

auto mission::get_target_dimension() const -> const dimension_id& {
    if (const auto* id = active_destination()) {
        const auto location = named_locations.find(*id);
        if (location != named_locations.end()) { return location->second.dimension; }
    }
    if (in_progress() && active_stage == type->stages.size() && npc_id.is_valid()) {
        if (const auto* giver = ::find_npc(npc_id)) { return giver->get_dimension(); }
    }
    return dimension_id_;
}

auto mission::get_type() const -> const mission_type& {
    if (type == nullptr) {
        debugmsg("Null mission type");
        return mission_type::get_all().front();
    }

    return *type;
}

auto mission::has_follow_up() const -> bool { return !follow_up.is_null(); }

auto mission::get_follow_up() const -> mission_type_id { return follow_up; }

auto mission::get_value() const -> int { return value; }

auto mission::get_id() const -> int { return uid; }

auto mission::get_item_id() const -> const itype_id& { return item_id; }

auto mission::get_dimension() const -> const dimension_id& { return dimension_id_; }

auto mission::has_failed() const -> bool { return status == mission_status::failure; }

auto mission::in_progress() const -> bool { return status == mission_status::in_progress; }

auto mission::stage_is_active(const std::string& id) const -> bool {
    return in_progress() && active_stage < type->stages.size()
        && type->stages[active_stage].id == id;
}

auto mission::objective_is_active(const std::string& id) const -> bool {
    if (!in_progress() || stage_failure_requested || active_stage >= type->stages.size()) {
        return false;
    }
    const auto contains = [&](const auto& self, const mission_objective& objective) -> bool {
        if (objective_is_complete(objective.id) || !objective_is_viable(objective)) {
            return false;
        }
        return objective.id == id
            || std::ranges::any_of(objective.children, [&](const auto& child) {
                   return self(self, child);
               });
    };
    return contains(contains, type->stages[active_stage].objective);
}

auto mission::objective_is_complete(const std::string& id) const -> bool {
    return completed_objectives.contains(id);
}

auto mission::variable_equals(const std::string& key, const std::string& value) const -> bool {
    const auto found = variables.find(key);
    return found != variables.end() && found->second == value;
}

void mission::set_variable(const std::string& key, const std::string& value) {
    variables.insert_or_assign(key, value);
}

auto mission::condition_context() const -> mission_goal_condition_context {
    auto context = mission_goal_condition_context();
    context.alpha = &get_avatar();
    context.beta = npc_id.is_valid() ? ::find_npc(npc_id) : nullptr;
    context.mission_context = this;
    if (context.beta) {
        for (auto* job : context.beta->chatbin.missions_assigned) {
            if (job->get_assigned_player_id() == player_id) {
                context.missions_assigned.push_back(job);
            }
        }
    }
    return context;
}

auto mission::objective_kills(const mission_objective& objective) const -> int {
    const auto& tracker = ::get_kill_tracker();
    return objective.goal == MGOAL_KILL_MONSTER_TYPE
             ? tracker.kill_count(objective.monster_type)
             : tracker.kill_count(objective.monster_species);
}

void mission::enter_stage(std::size_t index) {
    active_stage = index;
    kill_baselines.clear();
    if (index >= type->stages.size()) { return; }
    const auto& stage = type->stages[index];
    const auto snapshot = [&](const auto& self, const mission_objective& objective) -> void {
        if (!objective.mission_parameters
            && (objective.goal == MGOAL_KILL_MONSTER_TYPE
                || objective.goal == MGOAL_KILL_MONSTER_SPEC)) {
            kill_baselines.emplace(objective.id, objective_kills(objective));
        }
        for (const auto& child : objective.children) { self(self, child); }
    };
    snapshot(snapshot, stage.objective);
    if (stage.start) { stage.start(this); }
}

auto mission::for_dialogue(const player* speaker, const npc* listener, mission* context)
    -> mission* {
    mission* selected = context ? context : listener ? listener->chatbin.mission_selected : nullptr;
    return speaker && selected && selected->get_assigned_player_id() == speaker->getID()
                && speaker->getID().is_valid()
             ? selected
             : nullptr;
}

void mission::process() {
    if (!in_progress()) { return; }

    if (deadline > calendar::start_of_cataclysm && calendar::turn > deadline) {
        fail();
        return;
    }
    if (player_id != get_avatar().getID()) { return; }
    if (active_stage < type->stages.size()) {
        const auto& stage = type->stages[active_stage];
        if (!stage.objective.mission_parameters) {
            if (stage_failure_requested || !objective_is_viable(stage.objective)) {
                stage_failure_requested = false;
                failed_stages.insert(stage.id);
                if (!stage.failure_next) {
                    fail();
                    return;
                }
                enter_stage(*stage.failure_next);
                return;
            }
            const bool complete = advance_objective(stage.objective, character_id());
            apply_objective_effects(stage.objective);
            if (!in_progress() || stage_failure_requested) { return; }
            if (complete) {
                if (stage.end) { stage.end(this); }
                if (!in_progress() || stage_failure_requested) { return; }
                completed_stages.insert(stage.id);
                auto next_stage = active_stage + 1;
                for (const auto& rule : stage.transitions) {
                    if ((rule.completed_objective.empty()
                         || objective_is_complete(rule.completed_objective))
                        && (!rule.variable
                            || variable_equals(rule.variable->first, rule.variable->second))) {
                        if (rule.condition) {
                            auto context = condition_context();
                            std::optional<standard_npc> placeholder;
                            if (!context.beta) {
                                placeholder.emplace("Default");
                                context.beta = &*placeholder;
                            }
                            if (!rule.condition(context)) { continue; }
                        }
                        next_stage = rule.next_stage;
                        break;
                    }
                }
                enter_stage(next_stage);
            }
        }
    }
    if (!npc_id.is_valid() && is_complete(npc_id)) {
        wrap_up();
    } else if (!type->report_to_giver && is_complete(npc_id)) {
        if (auto* giver = ::find_npc(npc_id)) {
            talk_function::report_mission_success(*giver, *this);
            if (std::ranges::contains(giver->chatbin.missions_assigned, this)) {
                talk_function::release_mission(*giver, *this);
            }
        }
    }
}

auto mission::get_npc_id() const -> character_id { return npc_id; }

auto mission::get_likely_rewards() const -> const std::vector<std::pair<int, itype_id>>& {
    return type->likely_rewards;
}

auto mission::has_generic_rewards() const -> bool { return type->has_generic_rewards; }

void mission::set_target(const tripoint_abs_omt& p) { target = p; }

void mission::set_target_npc_id(const character_id& npc_id) { target_npc_id = npc_id; }

void mission::register_location(const std::string& id, const mission_location& location) {
    const auto target = type->named_targets.find(id);
    if (target == type->named_targets.end() || target->second != mission_target_kind::location
        || location.position == overmap::invalid_tripoint) {
        debugmsg("Invalid location target registration %s for mission %s", id, type->id.str());
        return;
    }
    if (!named_locations.emplace(id, location).second) {
        debugmsg("Location target %s already registered for mission %s", id, type->id.str());
    }
}

auto mission::find_location(const std::string& id) const -> const mission_location* {
    const auto location = named_locations.find(id);
    return location == named_locations.end() ? nullptr : &location->second;
}

void mission::register_fixture(const std::string& id, const mission_fixture& fixture) {
    const auto target = type->named_targets.find(id);
    if (target == type->named_targets.end() || target->second != mission_target_kind::fixture
        || fixture.furniture.is_null() || !named_fixtures.emplace(id, fixture).second) {
        debugmsg("Invalid or duplicate fixture %s for mission %s", id, type->id.str());
    }
}

auto mission::fixture_objective_at(const tripoint_bub_ms& pos) const -> const mission_objective* {
    auto& here = get_map();
    const auto& player = get_avatar();
    if (!here.inbounds(pos) || player.get_dimension() != here.get_bound_dimension()
        || player.bub_pos().z() != pos.z() || rl_dist(player.bub_pos(), pos) > 1
        || player.is_mounted()) {
        return nullptr;
    }
    const mission_objective* missing_supplies = nullptr;
    const auto* available = find_active_objective([&](const mission_objective& node) {
        if (node.goal != MGOAL_DELIVER && node.goal != MGOAL_INTERACT) { return false; }
        const auto target = named_fixtures.find(node.target);
        const auto matches =
            target != named_fixtures.end() && target->second.dimension == here.get_bound_dimension()
            && target->second.position == map_local_to_abs(here, pos)
            && target->second.furniture == here.furn(pos).id();
        if (matches && node.goal == MGOAL_DELIVER && delivery_items(node).empty()) {
            if (!missing_supplies) { missing_supplies = &node; }
            return false;
        }
        return matches;
    });
    return available ? available : missing_supplies;
}

auto mission::examine_fixture(const tripoint_bub_ms& pos) -> bool {
    for (auto* job : get_avatar().get_active_missions()) {
        const auto* objective = job->fixture_objective_at(pos);
        if (!objective) { continue; }
        if (objective->goal == MGOAL_INTERACT) {
            add_msg(_("You inspect the %s."), get_map().furnname(pos));
            job->use_fixture(pos, objective->id);
        } else if (job->delivery_items(*objective).empty()) {
            add_msg(_("You are not carrying enough supplies for this delivery."));
        } else if (query_yn(_("Deposit %1$d %2$s?"), objective->count,
                            item::nname(objective->item, objective->count))
                   && !job->use_fixture(pos, objective->id)) {
            add_msg(_("The receptacle cannot accept the delivery."));
        }
        return true;
    }
    return false;
}

auto mission::use_fixture(const tripoint_bub_ms& pos, const std::string& objective_id) -> bool {
    const auto* objective = fixture_objective_at(pos);
    if (!objective || objective->id != objective_id) { return false; }
    if (objective->goal == MGOAL_INTERACT) {
        return record_interaction(objective->target, objective->action);
    }
    process();
    objective = fixture_objective_at(pos);
    if (!objective || objective->id != objective_id) { return false; }
    return transfer_delivery(*objective, [&](std::vector<detached_ptr<item>>& items) {
        auto& here = get_map();
        if (here.has_flag("NOITEM", pos) || here.has_flag("DESTROY_ITEM", pos)
            || here.has_flag("SEALED", pos) || here.has_flag("SWIMMABLE", pos)
            || here.get_field(pos, field_type_str_id("fd_fire").id())) {
            return false;
        }
        const auto stack = here.i_at(pos);
        if (stack.size() + items.size() > static_cast<std::size_t>(stack.count_limit())) {
            return false;
        }
        auto free = stack.free_volume();
        for (const auto& portion : items) {
            if (portion->made_of(LIQUID) || portion->has_flag(flag_id("NO_DROP"))
                || portion->volume() > free) {
                return false;
            }
            free -= portion->volume();
        }
        for (auto& portion : items) { here.add_item(pos, std::move(portion)); }
        return true;
    });
}

void mission::register_npc(const std::string& id, const character_id& npc_id) {
    const auto target = type->named_targets.find(id);
    if (target == type->named_targets.end() || target->second != mission_target_kind::npc
        || !npc_id.is_valid()) {
        debugmsg("Invalid NPC target registration %s for mission %s", id, type->id.str());
        return;
    }
    if (!named_npcs.emplace(id, npc_id).second) {
        debugmsg("NPC target %s already registered for mission %s", id, type->id.str());
    }
}

auto mission::register_terminal(const std::string& id) -> bool {
    const auto target = type->named_targets.find(id);
    if (target == type->named_targets.end() || target->second != mission_target_kind::terminal
        || !named_terminals.insert(id).second) {
        debugmsg("Invalid or duplicate terminal target %s for mission %s", id, type->id.str());
        return false;
    }
    return true;
}

auto mission::register_creature(const std::string& id) -> bool {
    const auto target = type->named_targets.find(id);
    if (target == type->named_targets.end() || target->second != mission_target_kind::creature
        || !named_creatures.insert(id).second) {
        debugmsg("Invalid or duplicate creature target %s for mission %s", id, type->id.str());
        return false;
    }
    return true;
}

auto mission::bind_item(const std::string& id, item& subject) -> bool {
    const auto target = type->named_targets.find(id);
    if (target == type->named_targets.end() || target->second != mission_target_kind::item
        || !named_items.insert(id).second) {
        debugmsg("Invalid or duplicate item target %s for mission %s", id, type->id.str());
        return false;
    }
    subject.mission_id = uid;
    subject.set_var("mission_target", id);
    return true;
}

auto mission::place_bound_item(
    const std::string& id, detached_ptr<item> subject, mapgen_constructor& map,
    const point_omt_ms& pos) -> bool {
    if (!bind_item(id, *subject)) { return false; }
    if (map.add_item_or_charges(pos, item::in_its_container(std::move(subject)))) {
        named_items.erase(id);
        return false;
    }
    return true;
}

auto mission::item_activation_objective(const std::string& id, const std::string& action) const
    -> const mission_objective* {
    if (!named_items.contains(id)) { return nullptr; }
    return find_active_objective([&](const mission_objective& node) {
        return node.goal == MGOAL_INTERACT && node.target == id && node.action == action;
    });
}

auto mission::notify_item_activation(const mission_objective& objective) -> bool {
    if (item_activation_objective(objective.target, objective.action) != &objective) {
        return false;
    }
    return record_interaction(objective.target, objective.action);
}
auto mission::find_active_objective(const std::function<bool(const mission_objective&)>& predicate)
    const -> const mission_objective* {
    if (!in_progress() || stage_failure_requested || player_id != get_avatar().getID()
        || active_stage >= type->stages.size() || (has_deadline() && calendar::turn > deadline)) {
        return nullptr;
    }
    const auto find =
        [&](const auto& self, const mission_objective& objective) -> const mission_objective* {
        if (objective_is_complete(objective.id) || !objective_is_viable(objective)) {
            return nullptr;
        }
        if (predicate(objective)) { return &objective; }
        for (const auto& child : objective.children) {
            if (const auto* match = self(self, child)) { return match; }
        }
        return nullptr;
    };
    return find(find, type->stages[active_stage].objective);
}

auto mission::notify_interaction(
    const npc& actor, const std::string& target_id, const std::string& action) -> bool {
    const auto target = named_npcs.find(target_id);
    return target != named_npcs.end() && target->second == actor.getID()
        && record_interaction(target_id, action);
}

auto mission::notify_terminal_interaction(const std::string& target_id, const std::string& action)
    -> bool {
    return named_terminals.contains(target_id) && record_interaction(target_id, action);
}

auto mission::terminal_action_available(
    const std::string& target_id, const std::string& action) const -> bool {
    return named_terminals.contains(target_id)
        && find_active_objective([&](const mission_objective& node) {
               return (node.goal == MGOAL_INTERACT || node.goal == MGOAL_COMPUTER_TOGGLE)
                   && node.target == target_id && node.action == action;
           });
}

auto mission::record_interaction(const std::string& target_id, const std::string& action) -> bool {
    const auto* objective = find_active_objective([&](const mission_objective& node) {
        return (node.goal == MGOAL_INTERACT || node.goal == MGOAL_COMPUTER_TOGGLE)
            && node.target == target_id && node.action == action;
    });
    if (!objective) { return false; }
    completed_objectives.insert(objective->id);
    process();
    return !has_failed() && !stage_failure_requested && objective_is_complete(objective->id);
}

auto mission::delivery_objective(const npc& recipient, const std::string& objective_id) const
    -> const mission_objective* {
    return find_active_objective([&](const mission_objective& node) {
        if (node.goal != MGOAL_DELIVER || node.id != objective_id) { return false; }
        const auto target = named_npcs.find(node.target);
        return target != named_npcs.end() && target->second == recipient.getID();
    });
}

auto mission::delivery_items(const mission_objective& objective) const -> std::vector<item*> {
    auto items = get_avatar().items_with([&](const item& candidate) {
        return candidate.typeId() == objective.item && candidate.count() > 0
            && candidate.contents.empty()
            && (!objective.mission_item || candidate.mission_id == uid);
    });
    auto remaining = objective.count;
    for (auto iter = items.begin(); iter != items.end(); ++iter) {
        remaining -= (*iter)->count();
        if (remaining <= 0) {
            items.erase(iter + 1, items.end());
            return items;
        }
    }
    return {};
}

auto mission::can_deliver_to(const npc& recipient, const std::string& objective_id) const -> bool {
    const auto* objective = delivery_objective(recipient, objective_id);
    return objective && !delivery_items(*objective).empty();
}

auto mission::deliver_to(npc& recipient, const std::string& objective_id) -> bool {
    if (!can_deliver_to(recipient, objective_id)) { return false; }
    // Let already-satisfied alternatives settle before making an irreversible transfer.
    process();
    const auto* objective = delivery_objective(recipient, objective_id);
    if (!objective) { return false; }
    return transfer_delivery(*objective, [&](std::vector<detached_ptr<item>>& items) {
        for (auto& portion : items) { recipient.i_add(std::move(portion)); }
        return true;
    });
}

auto mission::transfer_delivery(
    const mission_objective& objective,
    const std::function<bool(std::vector<detached_ptr<item>>&)>& receive) -> bool {
    const auto items = delivery_items(objective);
    if (items.empty()) { return false; }

    auto remaining = objective.count;
    auto transfer = std::vector<detached_ptr<item>>();
    for (auto* candidate : items) {
        auto portion = candidate->split(remaining);
        if (!portion) {
            for (auto& restored : transfer) { get_avatar().i_add(std::move(restored)); }
            get_avatar().invalidate_crafting_inventory();
            debugmsg("Unable to detach item for mission delivery %s", objective.id);
            return false;
        }
        remaining -= portion->count();
        transfer.push_back(std::move(portion));
    }
    if (!receive(transfer)) {
        for (auto& restored : transfer) { get_avatar().i_add(std::move(restored)); }
        get_avatar().invalidate_crafting_inventory();
        return false;
    }
    get_avatar().invalidate_crafting_inventory();
    completed_objectives.insert(objective.id);
    process();
    return true;
}

auto mission::is_assigned() const -> bool { return player_id.is_valid() || legacy_no_player_id; }

auto mission::get_assigned_player_id() const -> character_id { return player_id; }

void mission::set_player_id_legacy_0c(character_id id) {
    if (!legacy_no_player_id || player_id.is_valid()) {
        debugmsg("Not a legacy mission, tried to set id %d", id.get_value());
    } else {
        player_id = id;
        legacy_no_player_id = false;
    }
}

auto mission::name() -> std::string {
    if (type == nullptr) { return "NULL"; }
    return type->tname();
}

auto mission::mission_id() -> mission_type_id {
    if (type == nullptr) { return mission_type_id("NULL"); }
    return type->id;
}

auto mission::dialogue_for_topic(const std::string& in_topic) const -> std::string {
    // The internal keys are pretty ugly, it's better to translate them here than globally
    static const std::map<std::string, std::string> topic_translation = {
        {{"TALK_MISSION_DESCRIBE", "describe"},
         {"TALK_MISSION_DESCRIBE_URGENT", "describe"},
         {"TALK_MISSION_OFFER", "offer"},
         {"TALK_MISSION_ACCEPTED", "accepted"},
         {"TALK_MISSION_REJECTED", "rejected"},
         {"TALK_MISSION_ADVICE", "advice"},
         {"TALK_MISSION_INQUIRE", "inquire"},
         {"TALK_MISSION_SUCCESS", "success"},
         {"TALK_MISSION_SUCCESS_LIE", "success_lie"},
         {"TALK_MISSION_FAILURE", "failure"}}};

    const auto& replacement = topic_translation.find(in_topic);
    const std::string& topic =
        replacement != topic_translation.end() ? replacement->second : in_topic;

    const auto& response = type->dialogue.find(topic);
    if (response != type->dialogue.end()) { return response->second.translated(); }

    return string_format(
        "Someone forgot to code this message id is %s, topic is %s!", type->id.c_str(),
        topic.c_str());
}

mission::mission(): deadline(calendar::start_of_cataclysm) {
    type = nullptr;
    status = mission_status::yet_to_start;
    value = 0;
    uid = -1;
    target = tripoint_abs_omt(tripoint_min);
    item_id = itype_id::NULL_ID();
    item_count = 1;
    recruit_class = npc_class_id::NULL_ID();
    target_npc_id = character_id();
    monster_type = mtype_id::NULL_ID();
    monster_kill_goal = -1;
    npc_id = character_id();
    good_fac_id = -1;
    bad_fac_id = -1;
    step = 0;
    player_id = character_id();
}

void mission::register_kill_needed() { monster_kill_goal++; }

namespace io {
template <>
auto enum_to_string<mission::mission_status>(mission::mission_status data) -> std::string {
    switch (data) {
        // *INDENT-OFF*
        case mission::mission_status::yet_to_start:
            return "yet_to_start";
        case mission::mission_status::in_progress:
            return "in_progress";
        case mission::mission_status::success:
            return "success";
        case mission::mission_status::failure:
            return "failure";
        // *INDENT-ON*
        case mission::mission_status::num_mission_status:
            break;
    }
    debugmsg("Invalid mission_status");
    abort();
}

} // namespace io

auto mission::status_from_string(const std::string& s) -> mission::mission_status {
    return io::string_to_enum<mission::mission_status>(s);
}

auto mission::status_to_string(mission::mission_status st) -> std::string {
    return io::enum_to_string<mission::mission_status>(st);
}
