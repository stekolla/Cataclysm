#include "faction.h"

#include "avatar.h"
#include "bionics.h"
#include "character.h"
#include "debug.h"
#include "game.h"
#include "game_constants.h"
#include "item.h"
#include "json.h"
#include "line.h"
#include "mtype.h"
#include "npc.h"
#include "output.h"
#include "pimpl.h"
#include "point.h"
#include "skill.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translations.h"
#include "type_id.h"
#include "ui/detail_list.h"

#include <algorithm>
#include <bitset>
#include <cstdlib>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace npc_factions {
std::vector<faction_template> all_templates;
} // namespace npc_factions

faction_template::faction_template() {
    likes_u = 0;
    respects_u = 0;
    known_by_u = true;
    food_supply = 0;
    wealth = 0;
    size = 0;
    power = 0;
    lone_wolf_faction = false;
    currency = itype_id::NULL_ID();
}

faction::faction(const faction_template& templ) {
    id = templ.id;
    // first init *all* members, than copy those from the template
    static_cast<faction_template&>(*this) = templ;
}

void faction_template::load(const JsonObject& jsobj) {
    faction_template fac(jsobj);
    npc_factions::all_templates.emplace_back(fac);
}

void faction_template::check_consistency() {
    for (const faction_template& fac : npc_factions::all_templates) {
        for (const auto& epi : fac.epilogue_data) {
            if (!std::get<2>(epi).is_valid()) {
                debugmsg("There's no snippet with id %s", std::get<2>(epi).str());
            }
        }
    }
}

void faction_template::reset() { npc_factions::all_templates.clear(); }

void faction_template::load_relations(const JsonObject& jsobj) {
    for (const JsonMember fac : jsobj.get_object("relations")) {
        JsonObject rel_jo = fac.get_object();
        std::bitset<npc_factions::rel_types> fac_relation(0);
        for (const auto& rel_flag : npc_factions::relation_strs) {
            fac_relation.set(rel_flag.second, rel_jo.get_bool(rel_flag.first, false));
        }
        relations[fac.name()] = fac_relation;
    }
}

faction_template::faction_template(const JsonObject& jsobj)
    : name(jsobj.get_string("name")),
      likes_u(jsobj.get_int("likes_u")),
      respects_u(jsobj.get_int("respects_u")),
      known_by_u(jsobj.get_bool("known_by_u")),
      id(faction_id(jsobj.get_string("id"))),
      desc(jsobj.get_string("description")),
      size(jsobj.get_int("size")),
      power(jsobj.get_int("power")),
      food_supply(jsobj.get_int("food_supply")),
      wealth(jsobj.get_int("wealth")) {
    if (jsobj.has_string("currency")) {
        jsobj.read("currency", currency, true);
    } else {
        currency = itype_id::NULL_ID();
    }
    lone_wolf_faction = jsobj.get_bool("lone_wolf_faction", false);
    load_relations(jsobj);
    mon_faction = mfaction_str_id(jsobj.get_string("mon_faction", "human"));
    for (const JsonObject jao : jsobj.get_array("epilogues")) {
        epilogue_data.emplace(
            jao.get_int("power_min", std::numeric_limits<int>::min()),
            jao.get_int("power_max", std::numeric_limits<int>::max()),
            snippet_id(jao.get_string("id", "epilogue_faction_default")));
    }
}

std::string faction::describe() const {
    std::string ret = _(desc);
    return ret;
}

std::vector<std::string> faction::epilogue() const {
    std::vector<std::string> ret;
    for (const std::tuple<int, int, snippet_id>& epilogue_entry : epilogue_data) {
        if (power >= std::get<0>(epilogue_entry) && power < std::get<1>(epilogue_entry)) {
            ret.emplace_back(std::get<2>(epilogue_entry)->translated());
        }
    }
    return ret;
}

void faction::add_to_membership(
    const character_id& guy_id, const std::string& guy_name, const bool known) {
    members[guy_id] = std::make_pair(guy_name, known);
}

void faction::remove_member(const character_id& guy_id) {
    for (auto it = members.cbegin(), next_it = it; it != members.cend(); it = next_it) {
        ++next_it;
        if (guy_id == it->first) {
            members.erase(it);
            break;
        }
    }
    if (members.empty()) {
        for (const faction_template& elem : npc_factions::all_templates) {
            // This is a templated base faction - don't delete it, just leave it as zero members for
            // now. Only want to delete dynamically created factions.
            if (elem.id == id) { return; }
        }
        ::get_faction_manager().remove_faction(id);
    }
}

// Used in game.cpp
std::string fac_ranking_text(int val) {
    if (val <= -100) { return _("Archenemy"); }
    if (val <= -80) { return _("Wanted Dead"); }
    if (val <= -60) { return _("Enemy of the People"); }
    if (val <= -40) { return _("Wanted Criminal"); }
    if (val <= -20) { return _("Not Welcome"); }
    if (val <= -10) { return _("Pariah"); }
    if (val <= -5) { return _("Disliked"); }
    if (val >= 100) { return _("Hero"); }
    if (val >= 80) { return _("Idol"); }
    if (val >= 60) { return _("Beloved"); }
    if (val >= 40) { return _("Highly Valued"); }
    if (val >= 20) { return _("Valued"); }
    if (val >= 10) { return _("Well-Liked"); }
    if (val >= 5) { return _("Liked"); }

    return _("Neutral");
}

// Used in game.cpp
std::string fac_respect_text(int val) {
    // Respected, feared, etc.
    if (val >= 100) { return pgettext("Faction respect", "Legendary"); }
    if (val >= 80) { return pgettext("Faction respect", "Unchallenged"); }
    if (val >= 60) { return pgettext("Faction respect", "Mighty"); }
    if (val >= 40) { return pgettext("Faction respect", "Famous"); }
    if (val >= 20) { return pgettext("Faction respect", "Well-Known"); }
    if (val >= 10) { return pgettext("Faction respect", "Spoken Of"); }

    // Disrespected, laughed at, etc.
    if (val <= -100) { return pgettext("Faction respect", "Worthless Scum"); }
    if (val <= -80) { return pgettext("Faction respect", "Vermin"); }
    if (val <= -60) { return pgettext("Faction respect", "Despicable"); }
    if (val <= -40) { return pgettext("Faction respect", "Parasite"); }
    if (val <= -20) { return pgettext("Faction respect", "Leech"); }
    if (val <= -10) { return pgettext("Faction respect", "Laughingstock"); }

    return pgettext("Faction respect", "Neutral");
}

std::string fac_wealth_text(int val, int size) {
    // Wealth per person
    val = val / size;
    if (val >= 1000000) { return pgettext("Faction wealth", "Filthy rich"); }
    if (val >= 750000) { return pgettext("Faction wealth", "Affluent"); }
    if (val >= 500000) { return pgettext("Faction wealth", "Prosperous"); }
    if (val >= 250000) { return pgettext("Faction wealth", "Well-Off"); }
    if (val >= 100000) { return pgettext("Faction wealth", "Comfortable"); }
    if (val >= 85000) { return pgettext("Faction wealth", "Wanting"); }
    if (val >= 70000) { return pgettext("Faction wealth", "Failing"); }
    if (val >= 50000) { return pgettext("Faction wealth", "Impoverished"); }
    return pgettext("Faction wealth", "Destitute");
}

std::string faction::food_supply_text() {
    // Convert to how many days you can support the population
    int val = food_supply / (size * 288);
    if (val >= 30) { return pgettext("Faction food", "Overflowing"); }
    if (val >= 14) { return pgettext("Faction food", "Well-Stocked"); }
    if (val >= 6) { return pgettext("Faction food", "Scrapping By"); }
    if (val >= 3) { return pgettext("Faction food", "Malnourished"); }
    return pgettext("Faction food", "Starving");
}

nc_color faction::food_supply_color() {
    int val = food_supply / (size * 288);
    if (val >= 30) {
        return c_green;
    } else if (val >= 14) {
        return c_light_green;
    } else if (val >= 6) {
        return c_yellow;
    } else if (val >= 3) {
        return c_light_red;
    } else {
        return c_red;
    }
}

auto faction::relationship_flags_with(const faction_id& guy_id) const
    -> const std::bitset<npc_factions::rel_types>* {
    const auto rel_data = relations.find(guy_id.c_str());
    return rel_data != relations.end() ? &rel_data->second : nullptr;
}

bool faction::has_relationship(const faction_id& guy_id, npc_factions::relationship flag) const {
    const auto rel_data = relationship_flags_with(guy_id);
    return rel_data != nullptr && rel_data->test(flag);
}

std::string fac_combat_ability_text(int val) {
    if (val >= 150) { return pgettext("Faction combat lvl", "Legendary"); }
    if (val >= 130) { return pgettext("Faction combat lvl", "Expert"); }
    if (val >= 115) { return pgettext("Faction combat lvl", "Veteran"); }
    if (val >= 105) { return pgettext("Faction combat lvl", "Skilled"); }
    if (val >= 95) { return pgettext("Faction combat lvl", "Competent"); }
    if (val >= 85) { return pgettext("Faction combat lvl", "Untrained"); }
    if (val >= 75) { return pgettext("Faction combat lvl", "Crippled"); }
    if (val >= 50) { return pgettext("Faction combat lvl", "Feeble"); }
    return pgettext("Faction combat lvl", "Worthless");
}

void npc_factions::finalize() {
    if (g) { ::get_faction_manager().create_if_needed(); }
}

void faction_manager::clear() { factions.clear(); }

void faction_manager::remove_faction(const faction_id& id) {
    if (id.str().empty() || id == faction_id("no_faction")) { return; }
    for (auto it = factions.cbegin(), next_it = it; it != factions.cend(); it = next_it) {
        ++next_it;
        if (id == it->first) {
            factions.erase(it);
            break;
        }
    }
}

void faction_manager::create_if_needed() {
    if (!factions.empty()) { return; }
    for (const auto& fac_temp : npc_factions::all_templates) { factions[fac_temp.id] = fac_temp; }
}

faction* faction_manager::add_new_faction(
    const std::string& name_new, const faction_id& id_new, const faction_id& template_id) {
    for (const faction_template& fac_temp : npc_factions::all_templates) {
        if (template_id == fac_temp.id) {
            faction fac(fac_temp);
            fac.name = name_new;
            fac.id = id_new;
            factions[fac.id] = fac;
            return &factions[fac.id];
        }
    }
    return nullptr;
}

faction* faction_manager::get(const faction_id& id, const bool complain) {
    if (id.is_null()) { return get(faction_id("no_faction")); }
    for (auto& elem : factions) {
        if (elem.first == id) {
            if (!elem.second.validated) {
                for (const faction_template& fac_temp : npc_factions::all_templates) {
                    if (fac_temp.id == id) {
                        elem.second.currency = fac_temp.currency;
                        elem.second.lone_wolf_faction = fac_temp.lone_wolf_faction;
                        elem.second.name = fac_temp.name;
                        elem.second.desc = fac_temp.desc;
                        elem.second.mon_faction = fac_temp.mon_faction;
                        elem.second.epilogue_data = fac_temp.epilogue_data;
                        for (const auto& rel_data : fac_temp.relations) {
                            if (!elem.second.relations.contains(rel_data.first)) {
                                elem.second.relations[rel_data.first] = rel_data.second;
                            }
                        }
                        break;
                    }
                }
                elem.second.validated = true;
            }
            return &elem.second;
        }
    }
    for (const faction_template& elem : npc_factions::all_templates) {
        // id isn't already in factions map, so load in the template.
        if (elem.id == id) {
            factions[elem.id] = elem;
            if (!factions.empty()) { factions[elem.id].validated = true; }
            return &factions[elem.id];
        }
    }
    // Sometimes we add new IDs to the map, sometimes we want to check if its already there.
    if (complain) { debugmsg("Requested non-existing faction '%s'", id.str()); }
    return nullptr;
}

template <> const faction& string_id<faction>::obj() const {
    const faction* ptr = ::get_faction_manager().get(*this, true);
    if (ptr) {
        return *ptr;
    } else {
        static faction null_fac;
        return null_fac;
    }
}

template <> bool string_id<faction>::is_valid() const {
    if (!g) {
        return std::ranges::any_of(npc_factions::all_templates, [this](const faction_template& f) {
            return f.id == *this || (is_null() && f.id == faction_id("no_faction"));
        });
    }
    return ::get_faction_manager().get(*this, false) != nullptr;
}

namespace {
enum faction_tab : int { followers_tab, factions_tab, lore_tab, creatures_tab };

enum class follower_contact {
    local,
    radio,
    out_of_range,
    player_needs_radio,
    npc_needs_radio,
    both_need_radios
};

auto contact_with(const avatar& player, const npc& follower) -> follower_contact {
    if (rl_dist(player.abs_omt_pos(), follower.abs_omt_pos()) <= 3
        && rl_dist(player.bub_pos(), follower.bub_pos()) <= SEEX * 2
        && player.sees(follower.bub_pos())) {
        return follower_contact::local;
    }
    static const flag_id two_way_radio("TWO_WAY_RADIO");
    static const enchantment_flag_id radio("RADIO");
    const auto has_radio = [&](const Character& who) {
        return who.has_item_with_flag(two_way_radio, true) || who.has_enchantment_flag(radio);
    };
    const bool player_has_radio = has_radio(player);
    const bool follower_has_radio = has_radio(follower);
    if (!player_has_radio && !follower_has_radio) { return follower_contact::both_need_radios; }
    if (!player_has_radio) { return follower_contact::player_needs_radio; }
    if (!follower_has_radio) { return follower_contact::npc_needs_radio; }

    // Keep the existing elevation-based range and integer rounding for each endpoint.
    const int player_z = player.bub_pos().z();
    const int follower_z = follower.bub_pos().z();
    int max_range = 200;
    max_range *= 1 + player_z * 0.1;
    max_range *= 1 + follower_z * 0.1;
    if (((player_z >= 0 && follower_z >= 0) || player_z == follower_z)
        && square_dist(player.abs_sm_pos(), follower.abs_sm_pos()) <= max_range) {
        return follower_contact::radio;
    }
    return follower_contact::out_of_range;
}

auto can_talk(follower_contact contact) -> bool {
    return contact == follower_contact::local || contact == follower_contact::radio;
}

auto contact_text(follower_contact contact) -> std::string {
    switch (contact) {
        case follower_contact::local:
            return _("Within interaction range");
        case follower_contact::radio:
            return _("Within radio range");
        case follower_contact::out_of_range:
            return _("Not within radio range");
        case follower_contact::player_needs_radio:
            return _("You do not have a radio");
        case follower_contact::npc_needs_radio:
            return _("Follower does not have a radio");
        case follower_contact::both_need_radios:
            return _("Both you and follower need a radio");
    }
    debugmsg("Invalid follower contact: %d", static_cast<int>(contact));
    return _("Contact unavailable");
}

auto follower_details(const npc& follower, follower_contact contact) -> std::string {
    std::string details =
        colorize(_("Status"), c_white) + "\n"
        + colorize(contact_text(contact), can_talk(contact) ? c_light_green : c_light_red);
    std::string status;
    if (follower.current_target() != nullptr) {
        status = colorize(_("In Combat!"), c_light_red);
    } else if (follower.in_sleep_state()) {
        status = _("Sleeping");
    } else if (follower.is_following()) {
        status = _("Following");
    } else if (follower.is_leader()) {
        status = _("Leading");
    } else if (follower.is_patrolling()) {
        status = _("Patrolling");
    } else if (follower.is_guarding()) {
        status = _("Guarding");
    }
    if (!status.empty()) { details += "\n" + string_format(_("Status: %s"), status); }
    if (follower.has_companion_mission()) {
        details += '\n';
        details += _("On a companion mission");
    }
    const auto [condition, condition_color] = follower.hp_description();
    details += "\n" + string_format(_("Condition: %s"), colorize(condition, condition_color));

    const auto need = [](const std::pair<std::string, nc_color>& value) {
        return colorize(
            value.first.empty() ? pgettext("needs", "Nominal") : value.first, value.second);
    };
    details += "\n\n" + colorize(_("Needs"), c_white);
    details += "\n" + string_format(_("Hunger: %s"), need(follower.get_hunger_description()));
    details += "\n" + string_format(_("Thirst: %s"), need(follower.get_thirst_description()));
    details += "\n" + string_format(_("Fatigue: %s"), need(follower.get_fatigue_description()));
    details += "\n\n" + colorize(_("Equipment"), c_white);
    details += "\n" + string_format(_("Wielding: %s"), follower.primary_weapon().tname());
    details += "\n\n" + colorize(_("Skills"), c_white);
    details +=
        "\n"
        + string_format(_("Best combat skill: %s: %d"), follower.best_skill().obj().name(),
                        follower.best_skill_level());
    const auto skills = Skill::get_skills_sorted_by([&](const Skill& a, const Skill& b) {
        return localized_compare(
            std::pair(-follower.get_skill_level(a.ident()), a.name()),
            std::pair(-follower.get_skill_level(b.ident()), b.name()));
    });
    details += '\n';
    details += _("Best other skills:");
    int count = 0;
    for (const auto* skill : skills) {
        if (skill->is_combat_skill()) { continue; }
        details += "\n  "
                 + string_format("%s: %d", skill->name(), follower.get_skill_level(skill->ident()));
        if (++count == 3) { break; }
    }
    return details;
}

auto follower_entries() -> std::vector<detail_list::entry> {
    std::vector<detail_list::entry> entries;
    for (const auto id : g->get_follower_list()) {
        const auto* follower = g->find_npc(id);
        if (!follower) { continue; }
        const auto name = follower->disp_name();
        const auto contact = contact_with(get_avatar(), *follower);
        entries.push_back(
            {id.get_value(), name, name, follower_details(*follower, contact),
             !can_talk(contact) && !follower->has_companion_mission()});
    }
    return entries;
}

auto faction_entries(const std::map<faction_id, faction>& factions, std::map<faction_id, int>& ids)
    -> std::vector<detail_list::entry> {
    std::vector<detail_list::entry> entries;
    for (const auto& [key, fac] : factions) {
        if (!fac.known_by_u || key == faction_id("your_followers")) { continue; }
        const int entry_id = ids.try_emplace(key, ids.size()).first->second;
        const auto name = _(fac.name);
        entries.push_back(
            {entry_id, name, name,
             string_format(_("Attitude to you: %s"), fac_ranking_text(fac.likes_u)) + "\n"
                 + string_format(_("Faction strength: %d"), fac.power) + "\n\n" + fac.describe()});
    }
    return entries;
}

auto lore_entries(std::map<snippet_id, int>& ids) -> std::vector<detail_list::entry> {
    std::vector<detail_list::entry> entries;
    for (const auto& snippet : get_avatar().get_snippets()) {
        const auto text = SNIPPET.get_snippet_by_id(snippet);
        if (!text) {
            debugmsg("Discovered lore snippet does not exist: %s", snippet.str());
            continue;
        }
        const auto title = SNIPPET.get_name_by_id(snippet);
        const auto name = title && !title->empty() ? title->translated() : snippet.str();
        const int entry_id = ids.try_emplace(snippet, ids.size()).first->second;
        entries.push_back({entry_id, name, name, text->translated()});
    }
    std::ranges::stable_sort(entries, [](const auto& a, const auto& b) {
        return localized_compare(a.label, b.label);
    });
    return entries;
}

auto creature_entries(std::map<mtype_id, int>& ids) -> std::vector<detail_list::entry> {
    const auto& known = get_avatar().get_known_monsters();
    std::vector<mtype_id> creatures(known.begin(), known.end());
    std::ranges::stable_sort(creatures, [](const auto& a, const auto& b) {
        return localized_compare(a->nname(), b->nname());
    });
    std::vector<detail_list::entry> entries;
    for (const auto& creature : creatures) {
        const auto name =
            string_format("%s  %s", colorize(creature->sym, creature->color), creature->nname());
        const int entry_id = ids.try_emplace(creature, ids.size()).first->second;
        entries.push_back({entry_id, name, name, creature->faction_details()});
    }
    return entries;
}
} // namespace

void faction_manager::display() const {
    g->validate_npc_followers();
    std::map<faction_id, int> faction_ids;
    std::map<snippet_id, int> lore_ids;
    std::map<mtype_id, int> creature_ids;
    detail_list menu(
        _("Journal"), "FACTION MANAGER",
        {{{followers_tab, _("Followers")}, _("You have no followers."), follower_entries()},
         {{factions_tab, _("Factions")},
          _("You don't know of any factions."),
          faction_entries(all(), faction_ids)},
         {{lore_tab, _("Lore")},
          _("You haven't learned anything about the world."),
          lore_entries(lore_ids)},
         {{creatures_tab, _("Creatures")},
          _("You haven't recorded sightings of any creatures.  Taking photos can be a good way to keep track of them."),
          creature_entries(creature_ids)}},
        {.directional_tabs = true});
    const auto selected_follower = [&](std::optional<int> id) -> npc* {
        if (menu.active_tab() != followers_tab || !id) { return nullptr; }
        return g->find_npc(character_id(*id));
    };
    const auto refresh = [&] {
        menu.set_entries(followers_tab, follower_entries());
        menu.set_entries(factions_tab, faction_entries(all(), faction_ids));
        menu.set_entries(lore_tab, lore_entries(lore_ids));
        menu.set_entries(creatures_tab, creature_entries(creature_ids));
    };
    menu.add_action(
        {"CONFIRM", to_translation("Talk or recall"),
         [&](std::optional<int> id) {
             if (auto* follower = selected_follower(id)) {
                 if (follower->has_companion_mission()) {
                     follower->reset_companion_mission();
                     popup(_("%s returns from their mission"), follower->disp_name());
                 } else if (const auto contact = contact_with(get_avatar(), *follower);
                            can_talk(contact)) {
                     follower->talk_to_u(contact == follower_contact::radio);
                 }
             }
             refresh();
             return false;
         },
         [&](std::optional<int> id) {
             const auto* follower = selected_follower(id);
             return follower
                 && (follower->has_companion_mission()
                     || can_talk(contact_with(get_avatar(), *follower)));
         }});
    menu.add_action(
        {"SWAPTONPC", to_translation("Switch control"),
         [&](std::optional<int> id) {
             if (auto* follower = selected_follower(id);
                 follower && follower->is_player_ally()
                 && contact_with(get_avatar(), *follower) == follower_contact::local) {
                 get_avatar().control_npc(*follower);
             }
             refresh();
             return false;
         },
         [&](std::optional<int> id) {
             const auto* follower = selected_follower(id);
             return follower && follower->is_player_ally()
                 && contact_with(get_avatar(), *follower) == follower_contact::local;
         }});
    menu.run();
}
