#include "repair_menu.h"

#include "action_time_scale.h"
#include "avatar.h"
#include "bodypart.h"
#include "clothing_mod.h"
#include "craft_command.h"
#include "crafting.h"
#include "crafting_quality.h"
#include "fault.h"
#include "flag.h"
#include "game_inventory.h"
#include "inventory.h"
#include "item.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "material.h"
#include "messages.h"
#include "output.h"
#include "player_activity.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "skill.h"
#include "string_formatter.h"
#include "string_utils.h"
#include "ui.h"
#include "ui/detail_list.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace {
using repair = repair_item_actor;
const skill_id tailoring("tailor");
const skill_id fabrication("fabrication");
const quality_id sew("SEW");
const quality_id curved("SEW_CURVED");
const quality_id cut("CUT");
const activity_id modify("ACT_MODIFY_CLOTHING");
const activity_id mend("ACT_MEND_ITEM");
const activity_id fix("ACT_REPAIR_ITEM");

const sew_advanced_actor* sewing(const item* tool) {
    const auto* use = tool ? tool->type->get_use("sew_advanced") : nullptr;
    return use ? dynamic_cast<const sew_advanced_actor*>(use->get_actor_ptr()) : nullptr;
}

std::string state(const item& target) {
    std::string result =
        target.typeId().str() + "/" + std::to_string(clothing_mods::backing(target)) + "/"
        + std::to_string(target.damage());
    for (const auto& op : clothing_mods::get_all()) {
        if (op.installed(target)) { result += "/" + op.id.str(); }
    }
    return result;
}

bool garment(const item& target) {
    if (!target.type->armor || target.is_power_armor() || target.is_gun() || target.is_melee()
        || target.is_container() || target.is_pet_armor() || target.type->materials.empty()) {
        return false;
    }
    for (const auto& f :
         {flag_BLOCK_WHILE_WORN, flag_ARMOR_PLATE, flag_AURA, flag_PERSONAL, flag_NO_DROP,
          flag_PSEUDO}) {
        if (target.has_flag(f)) { return false; }
    }
    return target.get_layer() >= UNDERWEAR_LAYER && target.get_layer() <= BELTED_LAYER;
}

bool compatible(const item& target, const clothing_mod& op) {
    const auto layer = target.get_layer();
    const bool body = layer == REGULAR_LAYER || layer == OUTER_LAYER;
    const auto& cat = op.category;
    if (cat == "size") {
        if (target.has_flag(flag_resized_large) || target.has_flag(flag_resized_small)) {
            return false;
        }
        const auto& valid = target.type->armor->valid_mods;
        return std::ranges::contains(valid, op.flag.str())
            || std::ranges::contains(valid, op.id.str())
            || (op.flag == flag_resized_large
                    ? (target.has_flag(flag_VARSIZE) && !target.has_flag(flag_OVERSIZE))
                    : (!target.has_flag(flag_UNDERSIZE) && target.has_flag(flag_OVERSIZE)));
    }
    if (cat == "armor"
        && (!body || target.get_avg_coverage() == 0 || target.type->get_use("holster"))) {
        return false;
    }
    if (cat == "lining" && !(body || (layer == UNDERWEAR_LAYER && op.skintight))) { return false; }
    if (cat == "utility"
        && (layer == UNDERWEAR_LAYER
            || !(layer == WAIST_LAYER || target.covers(bodypart_id("torso"))
                 || target.covers(bodypart_id("leg_l")) || target.covers(bodypart_id("leg_r"))))) {
        return false;
    }
    if (op.min_torso && target.get_coverage(bodypart_id("torso")) < op.min_torso) { return false; }
    if (cat == "treatment" && !op.effects.empty()) {
        if (std::ranges::all_of(op.effects, [&](const flag_id& f) {
                return target.has_flag(f) && !target.has_var("fitted_flag_" + f.str());
            })) {
            return false;
        }
        if (std::ranges::contains(op.effects, flag_STURDY) && target.has_flag(flag_FRAGILE)) {
            return false;
        }
    }
    return true;
}

bool matches(const item& tool, const item& target, const clothing_mod& op) {
    const auto* actor = sewing(&tool);
    if (!actor || !target.made_of_any(actor->materials)) { return false; }
    if (actor->used_skill == fabrication) {
        return op.metal
            && (op.category == "size" || std::ranges::contains(actor->clothing_mods, op.id));
    }
    if (op.category == "size" && op.metal) { return false; }
    if (tool.get_quality(sew) >= 1) { return true; }
    return std::ranges::contains(actor->clothing_mods, op.id);
}

int duration(const clothing_mod& op, int size) {
    return op.category == "utility" || op.category == "size"
             ? op.minutes
             : (op.minutes * size + 2) / 3;
}

struct job {
    const clothing_mod* old = nullptr;
    const clothing_mod* next = nullptr;
    int levels = 0;
    bool strip = false;
    int moves = 0;
    int charges = 0;
    int returned = 0;
    item* backing_tool = nullptr;
    int backing_charges = 0;
    float speed = 1;
    std::map<skill_id, int> skills;
    requirement_data needs;
    std::string blockers;
    std::string details;
    std::vector<std::pair<itype_id, int>> missing;
    void block(const std::string& reason) { blockers += reason + "\n"; }
};

void describe_requirements(job& work, player& who, const item& target, const item* tool) {
    const auto& inv = who.crafting_inventory();
    auto filter = [&](const item& i) {
        return &i != &target && &i != tool && is_crafting_component(i);
    };
    if (!work.needs.can_make_with_inventory(inv, filter)) {
        work.block(_("Missing supplies or tool qualities."));
    }
    for (const auto& group : work.needs.get_components()) {
        bool enough = false;
        std::vector<std::pair<itype_id, int>> shortages;
        for (const auto& c : group) {
            if (&c != &group.front()) { work.details += _("or "); }
            const int have =
                c.type->count_by_charges()
                    ? inv.charges_of(c.type, INT_MAX, filter)
                    : inv.amount_of(c.type, false, INT_MAX, filter);
            work.details +=
                string_format(_("%s  %d/%d\n"), item::nname(c.type, c.count), have, c.count);
            if (have >= c.count) {
                enough = true;
            } else {
                shortages.emplace_back(c.type, c.count - have);
            }
        }
        if (!enough) {
            work.missing.insert(work.missing.end(), shortages.begin(), shortages.end());
        }
    }
    if (!work.needs.get_tools().empty() || !work.needs.get_qualities().empty()) {
        for (const auto& line : work.needs.get_folded_tools_list(44, c_white, inv)) {
            work.details += line + "\n";
        }
    }
    for (const auto& [id, level] : work.skills) {
        const int have = who.get_skill_level(id);
        work.details += string_format(_("%s  %d/%d\n"), id->name(), have, level);
        if (have < level) { work.block(_("Insufficient skill.")); }
    }
    if (who.is_underwater() || who.is_mounted()) { work.block(_("Cannot work here.")); }
}

void compare(job& work, const Character& who, const item& target, const item& after) {
    const auto delta = [&](const std::string& label, int a, int b) {
        if (a != b) { work.details += string_format(_("%s  %d → %d\n"), label, a, b); }
    };
    delta(_("Bash"), target.bash_resist(), after.bash_resist());
    delta(_("Cut"), target.cut_resist(), after.cut_resist());
    delta(_("Stab"), target.stab_resist(), after.stab_resist());
    delta(_("Ballistic"), target.bullet_resist(), after.bullet_resist());
    delta(_("Acid"), target.acid_resist(), after.acid_resist());
    delta(_("Fire"), target.fire_resist(), after.fire_resist());
    delta(_("Environment"), target.get_env_resist(), after.get_env_resist());
    for (const auto& bp : who.get_all_body_parts()) {
        if (target.covers(bp)) {
            delta(_("Encumbrance"), target.get_encumber(who, bp), after.get_encumber(who, bp));
            break;
        }
    }
    delta(_("Warmth"), target.get_warmth(), after.get_warmth());
    delta(_("Mass (g)"), units::to_gram(target.weight()), units::to_gram(after.weight()));
    delta(_("Storage (ml)"), units::to_milliliter(target.get_storage()),
          units::to_milliliter(after.get_storage()));
    for (const auto* op : {work.old, work.next}) {
        if (!op) { continue; }
        for (const auto& effect : op->effects) {
            if (op->category == "treatment" && target.has_flag(effect) != after.has_flag(effect)) {
                work.details +=
                    (after.has_flag(effect) ? "+ " : "- ") + replace_colors(effect->info()) + "\n";
            }
        }
    }
    if (who.is_worn(target)) {
        if (!who.can_wear(after, true).success()) { work.block(_("Take this item off first.")); }
        const auto lost = target.get_storage() - after.get_storage();
        if (lost > 0_ml && who.volume_carried() + lost > who.volume_capacity()) {
            work.block(_("Free inventory space first."));
        }
    }
}

// The same plan is rebuilt against live inventory at completion. No payment during preview.
job plan(player& who, const item& target, const clothing_mod* op, item* tool,
         item* backing_tool = nullptr) {
    job work;
    const int size = clothing_mods::units_for(target);
    const int support = clothing_mods::support(target);
    work.levels = clothing_mods::backing(target);
    int required = 0;
    for (const auto& current : clothing_mods::get_all()) {
        if (!current.installed(target)) { continue; }
        if (op && current.category == op->category) {
            work.old = &current;
        } else {
            required = std::max(required, current.support);
        }
    }
    if (op != work.old) { work.next = op; }
    int minutes = 0;
    bool cutting = false;
    if (!op) {
        if (!work.levels || support <= required) {
            work.block(_("This backing is still required."));
            return work;
        }
        --work.levels;
        work.strip = true;
        minutes = std::max(5, (10 * size + 3) / 4);
        cutting = true;
        work.details += _("The backing strips will be lost.\n");
    }
    if (work.old) {
        const auto& old = *work.old;
        minutes += std::max(5, (duration(old, size) + 3) / 4);
        cutting = old.category != "treatment";
        if (work.next) { work.details += string_format(_("Remove %s\n"), _(old.implement_prompt)); }
        if (old.recover) {
            work.returned = target.damage() > 0 ? size / 2 : size;
            work.details += string_format(
                _("Return %d × %s. Lost: %d.\n"), work.returned, item::nname(old.item_string, size),
                size - work.returned);
        } else {
            work.details += _("No materials recovered.\n");
        }
    }
    if (work.next) {
        const auto& next = *work.next;
        if (!compatible(target, next)) {
            work.block(_("Incompatible garment."));
            return work;
        }
        const int backing = std::max(0, next.support - support);
        work.levels += backing;
        minutes += duration(next, size) + 10 * size * backing;
        const bool treatment = next.category == "treatment";
        const bool resize = next.category == "size";
        const int scale =
            next.category == "utility" ? 1
            : resize                   ? target.volume() / 750_ml + 1
                                       : size;
        const auto* actor = sewing(tool);
        const bool powered =
            actor
            && (actor->used_skill == fabrication
                || (tool->get_quality(sew) < 1 && tool->get_quality(curved) < 1));
        const bool welding = powered && actor->used_skill == fabrication;
        const skill_id primary = welding ? actor->used_skill : next.skill;
        work.skills[primary] = next.difficulty;
        if (next.secondary_skill && !welding) {
            work.skills[next.secondary_skill] = next.secondary_level;
        }
        if (powered && next.powered_skill) { work.skills[next.powered_skill] = next.powered_level; }
        if (backing) {
            work.skills[tailoring] = std::max(work.skills[tailoring], 3);
            work.needs.get_components().push_back(
                {item_comp(itype_id("backing_strip"), backing * size)});
            work.details += string_format(
                _("Add %d backing level(s), %d minutes\n"), backing, 10 * size * backing);
        }
        if (!treatment) {
            cutting = true;
            const int quality = next.support == 2 || next.difficulty >= 4 ? 3 : 1;
            if (!tool || !matches(*tool, target, next)) {
                work.block(_("Select a compatible tool."));
            }
            if (powered) {
                work.charges = std::max(1, tool->ammo_required()) * size;
                if (backing) {
                    work.backing_charges = 5 * size * backing;
                    auto suitable = [&](const item& i) {
                        return &i != tool && &i != &target && sewing(&i) && i.get_quality(sew) >= 1
                            && i.ammo_remaining() >= work.backing_charges;
                    };
                    if (backing_tool && suitable(*backing_tool)) {
                        work.backing_tool = backing_tool;
                    }
                    if (!backing_tool) {
                        auto available = who.items_with(suitable);
                        if (!available.empty()) { work.backing_tool = available.front(); }
                    }
                    if (!work.backing_tool) {
                        work.block(string_format(
                            _("Backing requires a sewing kit with %d charges."),
                            work.backing_charges));
                    } else {
                        work.details += string_format(
                            _("Backing · %s  %d/%d charges\n"), work.backing_tool->tname(),
                            work.backing_tool->ammo_remaining(), work.backing_charges);
                    }
                }
            } else {
                const bool use_curved =
                    tool && tool->get_quality(sew) < 1 && tool->get_quality(curved) > 0
                    && matches(*tool, target, next);
                if (!use_curved && (!tool || tool->get_quality(sew) < quality)) {
                    work.block(string_format(_("Sewing %d required."), quality));
                }
                work.charges =
                    resize ? target.volume() / 125_ml + 10
                    : next.category == "utility"
                        ? 10 * next.count_per_unit
                        : size * (next.category == "armor" ? 10 : 5);
                work.charges += 5 * size * backing;
            }
            if (tool) {
                work.details += string_format(
                    _("%s  %d/%d charges\n"), tool->tname(), tool->ammo_remaining(), work.charges);
                if (tool->ammo_remaining() < work.charges) { work.block(_("Load more charges.")); }
                work.speed = tool->type->crafting_speed_modifier;
                if (work.speed == 1 && !powered && tool->get_quality(sew) >= quality
                    && sew->crafting_speed_bonus_per_level > 0) {
                    work.speed = std::pow(
                        sew->crafting_speed_bonus_per_level,
                        std::max(0, tool->get_quality(sew)
                                        - std::max(quality, sew->crafting_speed_level_offset)));
                }
            }
        }
        auto input = next.item_string;
        if (next.use_base_material && actor) {
            for (const auto& material : target.made_of()) {
                if (actor->materials.contains(material) && material->repaired_with()) {
                    input = material->repaired_with();
                    break;
                }
            }
        }
        if (input) {
            work.needs.get_components().push_back({item_comp(input, scale * next.count_per_unit)});
        }
        if (next.supplies) { work.needs = work.needs + next.supplies.obj() * scale; }
    }
    if (cutting) {
        work.needs = work.needs + requirement_data({}, {{quality_requirement(cut, 1, 1)}}, {});
    }
    work.speed *= crafting_tools_speed_multiplier(who, work.needs);
    work.moves = to_moves<int>(1_minutes) * minutes;
    auto after = item::spawn(target);
    clothing_mods::change(*after, work.old, work.next, work.levels);
    compare(work, who, target, *after);
    describe_requirements(work, who, target, tool);
    return work;
}

std::string summary(const item& target) {
    std::string result = target.durability_indicator(true) + " " + target.tname(1, false);
    if (garment(target)) {
        const std::string layers[] =
            {_("Personal"), _("Skintight"), _("Normal"), _("Waist"), _("Outer"), _("Belted")};
        const std::string support[] = {_("Light"), _("Standard"), _("Heavy")};
        result += string_format(
            _("  ·  %s  ·  %s support  ·  %d units"), layers[target.get_layer()],
            support[clothing_mods::support(target)], clothing_mods::units_for(target));
    }
    return result;
}

struct choice {
    job work;
    std::function<void()> start;
};

void craft_missing(avatar& who, const job& work) {
    const auto available = who.get_available_recipes(who.crafting_inventory());
    std::vector<std::pair<const recipe*, int>> recipes;
    uilist list;
    list.text = _("Craft missing components");
    for (const auto& [id, count] : work.missing) {
        for (const auto* rec : available.search_result(id)) {
            const int n = std::max(1, rec->makes_amount());
            recipes.emplace_back(rec, (count + n - 1) / n);
            list.addentry(-1, true, -1, string_format(_("%s (need %d)"), rec->result_name(), count));
        }
    }
    if (recipes.empty()) {
        popup(_("No known recipe for missing components."));
        return;
    }
    if (recipes.size() > 1) {
        list.query();
        if (list.ret < 0) { return; }
    }
    const auto [rec, qty] = recipes[recipes.size() == 1 ? 0 : list.ret];
    crafting::craft_component(who, *rec, qty);
}

bool repairable(const repair& actor, const item& target) {
    return !target.is_firearm() && !target.has_flag(flag_NO_REPAIR)
        && !(target.count_by_charges() && !target.is_stackable())
        && target.made_of_any(actor.materials)
        && std::ranges::none_of(actor.materials, [&](const material_id& material) {
               return material->repaired_with() == target.typeId();
           });
}

bool usable(const item& tool, const item& target) {
    for (const auto& [key, use] : tool.type->use_methods) {
        if (const auto* actor = dynamic_cast<const repair*>(use.get_actor_ptr());
            actor && repairable(*actor, target)) {
            return true;
        }
    }
    const auto* actor = sewing(&tool);
    return actor && garment(target) && target.made_of_any(actor->materials);
}

void start_mod(avatar& who, item& target, item* tool, const clothing_mod* op, const job& work) {
    who.assign_activity(modify, work.moves, -1, INT_MIN, op ? op->id.str() : "strip");
    auto& act = *who.activity;
    act.targets.emplace_back(&target);
    act.str_values.push_back(state(target));
    if (work.charges) { act.add_tool(tool); }
    if (work.backing_tool) { act.add_tool(work.backing_tool); }
    act.index = work.charges && tool->has_flag(flag_PSEUDO) ? INT_MIN : -1;
    // Workstations supply the pseudo-tool id at index 1 after activation.
    act.str_values.emplace_back();
    act.position = static_cast<int>(std::round(work.speed * 10000));
    for (const auto& [skill, level] : work.skills) {
        act.str_values.push_back(skill.str());
        act.str_values.push_back(std::to_string(level));
    }
}

} // namespace

bool repair_menu::work_action(const use_function& use) {
    return dynamic_cast<const repair*>(use.get_actor_ptr())
        || dynamic_cast<const sew_advanced_actor*>(use.get_actor_ptr());
}

void repair_menu::pick(avatar& who, item& tool) {
    auto* target = game_menus::inv::titled_filter_menu(
        [&](const item& candidate) { return &candidate != &tool && usable(tool, candidate); }, who,
        _("Repair & Modify"), _("No compatible items nearby."), 1);
    if (target) { open(who, *target, &tool); }
}

void repair_menu::open(avatar& who, item& target, item* selected) {
    auto tools = who.items_with([&](const item& candidate) {
        return &candidate != &target && usable(candidate, target);
    });
    if (selected && !std::ranges::contains(tools, selected)) { tools.push_back(selected); }
    if (!selected && !tools.empty()) {
        selected = tools.front();
        for (auto* t : tools) {
            if (sewing(t) && t->get_quality(sew) > selected->get_quality(sew)) { selected = t; }
        }
    }
    int focus = 0;
    for (;;) {
        std::vector<choice> choices;
        std::vector<detail_list::section> groups;
        for (const auto& title :
             {_("Maintenance"), _("Alterations"), _("Armor"), _("Lining"), _("Treatment"),
              _("Utility")}) {
            groups.push_back({title, {}});
        }
        auto add = [&](int group, const std::string& label, job work, std::function<void()> start,
                       const item& owner) {
            const auto time =
                crafting::estimate_work(who, owner, work.moves, work.skills, work.speed);
            if (time.combined_speed <= 0) { work.block(_("Working conditions prevent this job.")); }
            work.details += crafting::describe_time(time);
            const int index = choices.size();
            groups[group].entries.push_back(
                {index, label, label, colorize(work.blockers, c_light_red) + work.details,
                 !work.blockers.empty()});
            choices.push_back({std::move(work), std::move(start)});
        };
        auto faults = [&](item& owner) {
            for (const auto& f : owner.faults) {
                for (const auto& [id, method] : f->mending_methods()) {
                    job work;
                    work.moves = to_moves<int>(method.time);
                    work.skills = method.skills;
                    work.needs = method.requirements.obj();
                    work.speed = crafting_tools_speed_multiplier(who, work.needs);
                    work.details = owner.tname() + "\n" + method.description.translated() + "\n";
                    if (method.turns_into) {
                        work.details +=
                            string_format(_("Turns into %s\n"), method.turns_into->obj().name());
                    }
                    if (method.also_mends) {
                        work.details +=
                            string_format(_("Also mends %s\n"), method.also_mends->obj().name());
                    }
                    describe_requirements(work, who, owner, nullptr);
                    add(
                        0, method.name.translated(), work,
                        [&, f, id, moves = work.moves]() {
                            who.assign_activity(mend, moves, -1, INT_MIN, f.str());
                            who.activity->targets.emplace_back(&owner);
                            who.activity->str_values.push_back(id);
                        },
                        owner);
                }
            }
        };
        faults(target);
        for (auto* mod : target.gunmods()) { faults(*mod); }
        // A missing tool still has useful requirements to inspect. Use its actual actor for
        // estimates.
        const itype* repair_type = selected ? selected->type : nullptr;
        if (!repair_type && !target.repaired_with().empty()) {
            repair_type = &target.repaired_with().begin()->obj();
        }
        if (repair_type && !target.is_firearm() && !target.has_flag(flag_NO_REPAIR)) {
            for (const auto& [key, use] : repair_type->use_methods) {
                const auto* actor = dynamic_cast<const repair*>(use.get_actor_ptr());
                if (!actor || !repairable(*actor, target)) { continue; }
                for (auto action :
                     {repair::RT_REPAIR, repair::RT_REFIT, repair::RT_DOWNSIZING,
                      repair::RT_UPSIZING, repair::RT_REINFORCE, repair::RT_PRACTICE}) {
                    const int level = who.get_skill_level(actor->used_skill);
                    if (!actor->supports(target, action, level)) { continue; }
                    job work;
                    work.moves = actor->move_cost;
                    const auto chance = actor->repair_chance(who, target, action);
                    if (action != repair::RT_PRACTICE && chance.first <= 0) {
                        work.block(_("No chance of success."));
                    }
                    work.details = string_format(
                        _("%s\n%s %d\nPer attempt · Success %.1f%% · Damage %.1f%%\n"),
                        selected ? selected->tname() : item::nname(repair_type->get_id()),
                        actor->used_skill->name(), level, 100 * chance.first, 100 * chance.second);
                    if (!selected) {
                        work.block(_("A compatible repair tool is required."));
                    } else {
                        work.details += string_format(
                            _("%d/%d charges per attempt\n"), selected->ammo_remaining(),
                            selected->ammo_required());
                        if (!actor->can_use_tool(who, *selected, false)) {
                            work.block(_("Cannot use this tool."));
                        }
                    }
                    if (!actor->can_repair_target(who, target, false)) {
                        work.block(_("Cannot repair with the available materials."));
                    }
                    std::vector<item_comp> alternatives;
                    for (const auto& mat : actor->get_valid_materials(target)) {
                        if (mat->repaired_with()) {
                            alternatives.emplace_back(
                                mat->repaired_with(), actor->get_material_amt_needed(target, true));
                        }
                    }
                    if (!alternatives.empty()) {
                        work.needs.get_components().push_back(alternatives);
                    }
                    describe_requirements(work, who, target, selected);
                    work.skills[actor->used_skill] = actor->repair_recipe_difficulty(who, target);
                    add(
                        action == repair::RT_REFIT || action == repair::RT_UPSIZING
                                || action == repair::RT_DOWNSIZING
                            ? 1
                            : 0,
                        action == repair::RT_REINFORCE ? _("Reinforce durability")
                        : action == repair::RT_REPAIR  ? _("Repair damage")
                        : action == repair::RT_REFIT
                            ? _("Refit")
                            : repair::action_description(action),
                        work,
                        [&, key, action, actor]() {
                            who.assign_activity(
                                fix, 0,
                                selected->has_flag(flag_PSEUDO)
                                    ? INT_MIN
                                    : who.get_item_position(selected),
                                action, actor->used_skill.str());
                            who.activity->str_values.push_back(key);
                            if (selected->has_flag(flag_PSEUDO)) {
                                who.activity->targets.emplace_back();
                            } else {
                                who.activity->targets.emplace_back(selected);
                            }
                            who.activity->targets.emplace_back(&target);
                        },
                        target);
                }
            }
        }
        if (garment(target)) {
            auto modification = [&](const clothing_mod* op, int group) {
                const bool remove = !op || op->installed(target);
                if (!remove && !compatible(target, *op)) { return; }
                if (!remove && op->category == "size"
                    && op->metal
                           != (selected && sewing(selected)
                               && sewing(selected)->used_skill == fabrication)) {
                    return;
                }
                const auto label =
                    !op                                     ? _("Strip one backing level")
                    : remove && !op->destroy_prompt.empty() ? _(op->destroy_prompt)
                    : remove ? string_format(_("Remove %s"), _(op->implement_prompt))
                             : _(op->implement_prompt);
                auto work = plan(
                    who, target, op, remove || op->category == "treatment" ? nullptr : selected);
                add(
                    group, label, work,
                    [&, op, index = choices.size()]() {
                        start_mod(who, target, selected, op, choices[index].work);
                    },
                    target);
            };
            for (const auto& op : clothing_mods::get_all()) {
                modification(
                    &op,
                    op.category == "size"     ? 1
                    : op.category == "armor"  ? 2
                    : op.category == "lining" ? 3
                    : op.category == "treatment"
                        ? 4
                        : 5);
            }
            if (clothing_mods::backing(target)) { modification(nullptr, 1); }
        }
        std::erase_if(groups, [](const auto& group) { return group.entries.empty(); });
        detail_list menu(
            _("Repair & Modify"), "REPAIR_MODIFY",
            {{{0, _("Work")}, _("No applicable work with this tool."), {}}}, {.list_percent = 38});
        menu.set_summary(summary(target) + (selected ? "  ·  " + selected->tname() : ""));
        menu.set_sections(0, std::move(groups));
        menu.select_entry(focus);
        menu.add_action(
            {"CONFIRM", to_translation("Start"), [&](std::optional<int> id) {
                 if (!id) { return false; }
                 auto& row = choices[*id];
                 if (!row.work.blockers.empty()) { return false; }
                 if ((row.work.old || row.work.strip)
                     && !query_yn(_("Remove installed material and proceed?"))) {
                     return false;
                 }
                 row.start();
                 return true;
             }});
        menu.add_action(
            {"SWITCH_TOOL", to_translation("Tool"), [&](std::optional<int> id) {
                 if (tools.empty()) {
                     popup(_("No compatible tools."));
                     return false;
                 }
                 uilist list;
                 list.text = _("Select tool");
                 for (const auto* t : tools) { list.addentry(-1, true, -1, t->tname()); }
                 list.query();
                 if (list.ret < 0) { return false; }
                 selected = tools[list.ret];
                 focus = id.value_or(0);
                 return true;
             }});
        menu.add_action(
            {"CRAFT_COMPONENT", to_translation("Craft"), [&](std::optional<int> id) {
                 if (!id) { return false; }
                 craft_missing(who, choices[*id].work);
                 return !!who.activity;
             }});
        if (menu.run().action != "SWITCH_TOOL") { return; }
    }
}

void repair_menu::do_turn(player_activity* act, player* who) {
    if (act->moves_left <= 0) { return; }
    if (act->targets.empty() || !act->targets.back()) {
        act->set_to_null();
        return;
    }
    auto& target = *act->targets.back();
    std::map<skill_id, int> skills;
    float tools = 1;
    if (act->id() == modify) {
        tools = act->position / 10000.0f;
        for (size_t i = 2; i + 1 < act->str_values.size(); i += 2) {
            skills[skill_id(act->str_values[i])] = std::stoi(act->str_values[i + 1]);
        }
    } else if (act->id() == mend) {
        const auto* method = fault_id(act->name)->find_mending_method(act->get_str_value(0, ""));
        if (!method) {
            act->set_to_null();
            return;
        }
        skills = method->skills;
        tools = crafting_tools_speed_multiplier(*who, method->requirements.obj());
    } else {
        auto* tool = act->coords.empty() ? act->targets.front().get() : workstation(*act);
        const auto* use = tool ? tool->get_use(act->str_values.front()) : nullptr;
        const auto* actor = use ? dynamic_cast<const repair*>(use->get_actor_ptr()) : nullptr;
        if (!actor) {
            act->set_to_null();
            return;
        }
        skills[actor->used_skill] = actor->repair_recipe_difficulty(*who, target);
    }
    const auto speed =
        crafting::estimate_work(*who, target, act->moves_left, skills, tools).combined_speed;
    if (speed <= 0) {
        who->add_msg_if_player(_("You can't continue under these conditions."));
        act->set_to_null();
        return;
    }
    const auto progress = action_time_scale::activity_progress_from_actor_moves(*who) * speed;
    if (progress >= act->moves_left) {
        who->moves -=
            action_time_scale::actor_moves_for_activity_progress(*who, act->moves_left / speed);
        act->moves_left = 0;
    } else if (progress > 0) {
        act->moves_left -= std::max(1, static_cast<int>(std::round(progress)));
        who->moves = 0;
    }
}

void repair_menu::modify_finish(player_activity* act, player* who) {
    act->set_to_null();
    if (act->targets.size() != 1 || !act->targets.front()) { return; }
    auto& target = *act->targets.front();
    const bool accessible =
        who->has_item(target)
        || ((target.where() == item_location_type::map
             || target.where() == item_location_type::vehicle)
            && rl_dist(target.bub_pos(), who->bub_pos()) <= 1);
    if (!garment(target) || state(target) != act->get_str_value(0, "") || !accessible) {
        who->add_msg_if_player(_("The garment changed or is no longer available."));
        return;
    }
    const clothing_mod* op = nullptr;
    if (act->name != "strip") {
        const clothing_mod_id id(act->name);
        if (!id.is_valid()) { return; }
        op = &id.obj();
    }
    item* tool = nullptr;
    if (!act->coords.empty()) {
        tool = workstation(*act);
    } else if (!act->get_tools().empty()) {
        if (!act->get_tools().front()) { return; }
        tool = act->get_tools().front().get();
        if (!who->has_item(*tool)
            && (tool->where() != item_location_type::map
                || rl_dist(tool->bub_pos(), who->bub_pos()) > 1)) {
            return;
        }
    }
    who->invalidate_crafting_inventory();
    item* backing_tool = nullptr;
    const size_t primary = act->coords.empty() ? 1 : 0;
    if (act->get_tools().size() > primary) {
        const auto& ref = act->get_tools()[primary];
        if (!ref || !who->has_item(*ref)) { return; }
        backing_tool = ref.get();
    }
    const auto work = plan(*who, target, op, tool, backing_tool);
    if (work.backing_tool != backing_tool) { return; }
    if (!work.blockers.empty()) {
        who->add_msg_if_player(m_info, "%s", work.blockers);
        return;
    }
    auto filter = [&](const item& i) {
        return &i != &target && &i != tool && is_crafting_component(i);
    };
    // Resolve every alternative before consuming anything, including mixed nearby/carried inputs.
    inventory nearby;
    nearby.form_from_map(who->bub_pos(), PICKUP_RANGE, who);
    std::vector<comp_selection<item_comp>> payment;
    for (const auto& group : work.needs.get_components()) {
        auto selection = who->select_item_component(group, 1, nearby, true, filter);
        if (selection.use_from == usage_from::cancel || selection.use_from == usage_from::none) {
            return;
        }
        payment.push_back(selection);
    }
    for (const auto& component : payment) { who->consume_items(component, 1, filter); }
    if (backing_tool) { backing_tool->ammo_consume(work.backing_charges, who->bub_pos()); }
    if (work.charges) {
        const int original = tool->charges;
        tool->ammo_consume(work.charges, who->bub_pos());
        if (!act->coords.empty()) { discharge(*act, *tool, original); }
    }
    clothing_mods::change(target, work.old, work.next, work.levels);
    if (work.next) {
        who->practice(
            sewing(tool) && sewing(tool)->used_skill == fabrication ? fabrication : tailoring,
            3 * clothing_mods::units_for(target) + 3, work.next->difficulty + 1);
    }
    who->add_msg_if_player(m_good, _("You finish modifying your %s."), target.tname());
    for (int i = 0; i < work.returned; ++i) {
        who->i_add_or_drop(item::spawn(work.old->item_string, calendar::turn));
    }
    who->reset_encumbrance();
    who->invalidate_crafting_inventory();
    who->inv_restack();
}
