#include "npctalk.h"

#include "activity_type.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catalua_effects.h"
#include "catalua_hooks.h"
#include "catalua_sol.h"
#include "character.h"
#include "character_effects.h"
#include "character_functions.h"
#include "character_id.h"
#include "clzones.h"
#include "color.h"
#include "condition.h"
#include "creature.h"
#include "debug.h"
#include "dialogue.h" // IWYU pragma: associated
#include "enums.h"
#include "faction.h"
#include "flag.h"
#include "game.h"
#include "game/creature_lookup.h"
#include "game/mission_item.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "help.h"
#include "input.h"
#include "item.h"
#include "item_category.h"
#include "item_contents.h"
#include "itype.h"
#include "json.h"
#include "line.h"
#include "magic/magic.h"
#include "make_static.h"
#include "map/map.h"
#include "mapgen/mapgen_functions.h"
#include "martialarts.h"
#include "message_types.h"
#include "messages.h"
#include "mission.h"
#if defined(CATA_BROWSER_GAMEPLAY)
#    include "platform/browser_gameplay.h"
#endif
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "npc/merchant.h"
#include "npc_class.h"
#include "npctrade.h"
#include "options.h"
#include "output.h"
#include "overmap/overmap.h"
#include "overmap/overmapbuffer.h"
#include "overmap/regional_plan.h"
#include "pimpl.h"
#include "player.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "string_id.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "text_snippets.h"
#include "translations.h"
#include "type_id.h"
#include "ui.h"
#include "ui/look_around.h"
#include "ui/sectioned_summary.h"
#include "ui_manager.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle/veh_type.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"
#include "vehicle/vpart_position.h"
#include "vehicle/vpart_range.h"

#if defined(TILES)
#    include "character_preview.h"
#endif

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

static const activity_id ACT_AIM("ACT_AIM");
static const activity_id ACT_SOCIALIZE("ACT_SOCIALIZE");
static const activity_id ACT_TRAIN("ACT_TRAIN");
static const activity_id ACT_WAIT_NPC("ACT_WAIT_NPC");

static const efftype_id effect_lying_down("lying_down");
static const efftype_id effect_narcosis("narcosis");
static const efftype_id effect_npc_suspend("npc_suspend");
static const efftype_id effect_pacified("pacified");
static const efftype_id effect_pet("pet");
static const efftype_id effect_riding("riding");
static const efftype_id effect_sleep("sleep");
static const efftype_id effect_under_op("under_operation");

static const itype_id fuel_type_animal("animal");

static const zone_type_id zone_type_npc_investigate_only("NPC_INVESTIGATE_ONLY");
static const zone_type_id zone_type_npc_no_investigate("NPC_NO_INVESTIGATE");

static const skill_id skill_speech("speech");

static const trait_id trait_DEBUG_MIND_CONTROL("DEBUG_MIND_CONTROL");
static const trait_id trait_PROF_FOODP("PROF_FOODP");
static const trait_id trait_SHOUT2("SHOUT2");
static const trait_id trait_SHOUT3("SHOUT3");

static std::map<std::string, json_talk_topic> json_talk_topics;

// Every OWED_VAL that the NPC owes you counts as +1 towards convincing
enum { OWED_VAL = 1000 };

int topic_category(const talk_topic& the_topic);

std::string give_item_to(npc& p, bool allow_use);

std::string talk_trial::name() const {
    static const std::array<std::string, NUM_TALK_TRIALS> texts = {
        {"", translate_marker("LIE"), translate_marker("PERSUADE"), translate_marker("INTIMIDATE"),
         ""}};
    if (static_cast<size_t>(type) >= texts.size()) {
        debugmsg("invalid trial type %d", static_cast<int>(type));
        return std::string();
    }
    return texts[type].empty() ? std::string() : _(texts[type]);
}

/** Time (in turns) and cost (in cent) for training: */
time_duration calc_skill_training_time(const npc& p, const skill_id& skill) {
    return 1_minutes + 30_seconds * get_avatar().get_skill_level(skill)
         - 1_seconds * p.get_skill_level(skill);
}

int calc_skill_training_cost(const npc& p, const skill_id& skill) {
    if (p.is_player_ally()) { return 0; }
    avatar& you = get_avatar();
    return 1000 * (1 + you.get_skill_level(skill)) * (1 + you.get_skill_level(skill));
}

// TODO: all styles cost the same and take the same time to train,
// maybe add values to the ma_style class to makes this variable
// TODO: maybe move this function into the ma_style class? Or into the NPC class?
time_duration calc_ma_style_training_time(const npc&, const matype_id& /* id */) {
    return 30_minutes;
}

int calc_ma_style_training_cost(const npc& p, const matype_id& /* id */) {
    if (p.is_player_ally()) { return 0; }

    return 800;
}

int npc::calc_spell_training_cost(const bool knows, int difficulty, int level) {
    if (is_player_ally()) { return 0; }
    int ret = (100 * std::max(1, difficulty) * std::max(1, level));
    if (!knows) { ret = ret * 2; }
    return ret;
}

// Rescale values from "mission scale" to "opinion scale"
int npc_trading::cash_to_favor(const npc&, int cash) {
    // TODO: It should affect different NPCs to a different degree
    // Square root of mission value in dollars
    // ~31 for zed mom, 50 for horde master, ~63 for plutonium cells
    double scaled_mission_val = std::sqrt(cash / 100.0);
    return roll_remainder(scaled_mission_val);
}

enum npc_chat_menu {
    NPC_CHAT_DONE,
    NPC_CHAT_TALK,
    NPC_CHAT_YELL,
    NPC_CHAT_MONOLOGUE,
    NPC_CHAT_EMOTE_OVERLAY,
    NPC_CHAT_SENTENCE,
    NPC_CHAT_GUARD,
    NPC_CHAT_FOLLOW,
    NPC_CHAT_MOVE_TO_POS,
    NPC_CHAT_CONTROL,
    NPC_CHAT_AWAKE,
    NPC_CHAT_MOUNT,
    NPC_CHAT_DISMOUNT,
    NPC_CHAT_DANGER,
    NPC_CHAT_ORDERS,
    NPC_CHAT_NO_GUNS,
    NPC_CHAT_FOLLOW_CLOSE,
    NPC_CHAT_MOVE_FREELY,
    NPC_CHAT_SLEEP,
    NPC_CHAT_FORBID_ENGAGE,
    NPC_CHAT_CLEAR_OVERRIDES,
    NPC_CHAT_ANIMAL_VEHICLE_FOLLOW,
    NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW,
    NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW,
    NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW
};

// given a vector of NPCs, presents a menu to allow a player to pick one.
// everyone == true adds another entry at the end to allow selecting all listed NPCs
// this implies a return value of npc_list.size() means "everyone"
static int npc_select_menu(
    const std::vector<npc*>& npc_list, const std::string& prompt, const bool everyone = true) {
    if (npc_list.empty()) { return -1; }
    const int npc_count = npc_list.size();
    if (npc_count == 1) {
        return 0;
    } else {
        uilist nmenu;
        nmenu.text = prompt;
        for (auto& elem : npc_list) { nmenu.addentry(-1, true, MENU_AUTOASSIGN, (elem)->name); }
        if (npc_count > 1 && everyone) { nmenu.addentry(-1, true, MENU_AUTOASSIGN, _("Everyone")); }
        nmenu.query();
        return nmenu.ret;
    }
}

static void npc_batch_override_toggle(
    const std::vector<npc*>& npc_list, ally_rule rule, bool state) {
    for (npc* p : npc_list) { p->rules.toggle_specific_override_state(rule, state); }
}

static void npc_temp_orders_menu(const std::vector<npc*>& npc_list) {
    if (npc_list.empty()) { return; }
    npc* guy = npc_list.front();

    bool done = false;
    uilist nmenu;

    while (!done) {
        int override_count = 0;
        std::string output_string =
            string_format(_("%s currently has these temporary orders:"), guy->name);
        for (const auto& rule : ally_rule_strs) {
            if (guy->rules.has_override_enable(rule.second.rule)) {
                override_count++;
                output_string += "\n  ";
                output_string +=
                    (guy->rules.has_override(rule.second.rule)
                         ? rule.second.rule_true_text
                         : rule.second.rule_false_text);
            }
        }
        if (override_count == 0) { output_string += std::string("\n  ") + _("None.") + "\n"; }
        if (npc_list.size() > 1) {
            output_string +=
                std::string("\n") + _("Other followers might have different temporary orders.");
        }
        nmenu.reset();
        nmenu.text = _("Issue what temporary order?");
        nmenu.desc_enabled = true;
        parse_tags(output_string, get_avatar(), *guy);
        nmenu.footer_text = output_string;
        nmenu.addentry(NPC_CHAT_DONE, true, 'd', _("Done issuing orders"));
        nmenu.addentry(
            NPC_CHAT_FORBID_ENGAGE, true, 'f',
            guy->rules.has_override_enable(ally_rule::forbid_engage)
                ? _("Go back to your usual engagement habits")
                : _("Don't engage hostiles for the time being"));
        nmenu.addentry(
            NPC_CHAT_NO_GUNS, true, 'g',
            guy->rules.has_override_enable(ally_rule::use_guns)
                ? _("Use whatever weapon you normally would")
                : _("Don't use ranged weapons for a while"));
        nmenu.addentry(
            NPC_CHAT_FOLLOW_CLOSE, true, 'c',
            guy->rules.has_override_enable(ally_rule::follow_close)
                    && guy->rules.has_override(ally_rule::follow_close)
                ? _("Go back to keeping your usual distance")
                : _("Stick close to me for now"));
        nmenu.addentry(
            NPC_CHAT_MOVE_FREELY, true, 'm',
            guy->rules.has_override_enable(ally_rule::follow_close)
                    && !guy->rules.has_override(ally_rule::follow_close)
                ? _("Go back to keeping your usual distance")
                : _("Move farther from me if you need to"));
        nmenu.addentry(
            NPC_CHAT_SLEEP, true, 's',
            guy->rules.has_override_enable(ally_rule::allow_sleep)
                ? _("Go back to your usual sleeping habits")
                : _("Take a nap if you need it"));
        nmenu.addentry(
            NPC_CHAT_CLEAR_OVERRIDES, true, 'o', _("Let's go back to your usual behaviors"));
        nmenu.query();

        switch (nmenu.ret) {
            case NPC_CHAT_FORBID_ENGAGE:
                npc_batch_override_toggle(npc_list, ally_rule::forbid_engage, true);
                break;
            case NPC_CHAT_NO_GUNS:
                npc_batch_override_toggle(npc_list, ally_rule::use_guns, false);
                break;
            case NPC_CHAT_FOLLOW_CLOSE:
                npc_batch_override_toggle(npc_list, ally_rule::follow_close, true);
                break;
            case NPC_CHAT_MOVE_FREELY:
                npc_batch_override_toggle(npc_list, ally_rule::follow_close, false);
                break;
            case NPC_CHAT_SLEEP:
                npc_batch_override_toggle(npc_list, ally_rule::allow_sleep, true);
                break;
            case NPC_CHAT_CLEAR_OVERRIDES:
                for (npc* p : npc_list) { p->rules.clear_overrides(); }
                break;
            default:
                done = true;
                break;
        }
    }
}

static void tell_veh_stop_following() {
    for (wrapped_vehicle& veh : get_map().get_vehicles()) {
        vehicle* v = veh.v;
        if (v->has_engine_type(fuel_type_animal, false) && v->is_owned_by(get_avatar())) {
            v->is_following = false;
            v->engine_on = false;
        }
    }
}

static void assign_veh_to_follow() {
    for (wrapped_vehicle& veh : get_map().get_vehicles()) {
        vehicle* v = veh.v;
        if (v->has_engine_type(fuel_type_animal, false) && v->is_owned_by(get_avatar())) {
            v->activate_animal_follow();
        }
    }
}

static void tell_magic_veh_to_follow() {
    for (wrapped_vehicle& veh : get_map().get_vehicles()) {
        vehicle* v = veh.v;
        if (v->magic) {
            for (const vpart_reference& vp : v->get_all_parts()) {
                const vpart_info& vpi = vp.info();
                if (vpi.has_flag("MAGIC_FOLLOW") && v->is_owned_by(get_avatar())) {
                    v->activate_magical_follow();
                    break;
                }
            }
        }
    }
}

static void tell_magic_veh_stop_following() {
    for (wrapped_vehicle& veh : get_map().get_vehicles()) {
        vehicle* v = veh.v;
        if (v->magic) {
            for (const vpart_reference& vp : v->get_all_parts()) {
                const vpart_info& vpi = vp.info();
                if (vpi.has_flag("MAGIC_FOLLOW")) {
                    v->is_following = false;
                    v->engine_on = false;
                    break;
                }
            }
        }
    }
}

static bool handle_emote(player& u, efftype_id effect, int emote_choice) {
    // player wants to clear effect
    if (emote_choice == 'a') {
        u.remove_effect(u.last_emote);
        u.last_emote = efftype_id::NULL_ID();
        return false;
    } else if (u.has_effect(u.last_emote) && !(u.last_emote == effect)) {
        // if player is still emoting from last emote, clear it
        u.remove_effect(u.last_emote);
    }
    // decide whether to apply permanently or temporarily
    const bool permanent = u.has_effect(effect);
    if (permanent) {
        u.add_effect(effect, 9999_days, bodypart_str_id::NULL_ID());
        u.add_msg_if_player(_("You will keep emoting."));
    } else {
        u.add_effect(effect, 30_seconds, bodypart_str_id::NULL_ID());
    }
    u.last_emote = effect;
    return true;
}

void game::chat() {
    int volume = u.get_shout_volume();

    const std::vector<npc*> available = get_npcs_if([&](const npc& guy) {
        // TODO: Get rid of the z-level check when z-level vision gets "better"
        return u.bub_pos().z() == guy.bub_pos().z() && u.sees(guy.bub_pos())
            && rl_dist(u.bub_pos(), guy.bub_pos()) <= SEEX * 2;
    });
    const int available_count = available.size();
    const std::vector<npc*> followers = get_npcs_if([&](const npc& guy) {
        return guy.is_player_ally() && guy.is_following() && guy.can_hear(u.bub_pos(), volume);
    });
    const int follower_count = followers.size();
    const std::vector<npc*> guards = get_npcs_if([&](const npc& guy) {
        return guy.mission == NPC_MISSION_GUARD_ALLY && guy.can_hear(u.bub_pos(), volume);
    });
    const int guard_count = guards.size();

    if (u.has_trait(trait_PROF_FOODP)
        && !(u.is_wearing(itype_id("foodperson_mask"))
             || u.is_wearing(itype_id("foodperson_mask_on")))) {
        u.add_msg_if_player(m_warning, _("You can't speak without your face!"));
        return;
    }
    std::vector<vehicle*> animal_vehicles;
    std::vector<vehicle*> following_vehicles;
    std::vector<vehicle*> magic_vehicles;
    std::vector<vehicle*> magic_following_vehicles;
    for (auto& veh : m.get_vehicles()) {
        auto& v = veh.v;
        if (v->has_engine_type(fuel_type_animal, false) && v->is_owned_by(u)) {
            animal_vehicles.push_back(v);
            if (v->is_following) { following_vehicles.push_back(v); }
        }
        if (v->magic) {
            for (const vpart_reference& vp : v->get_all_parts()) {
                const vpart_info& vpi = vp.info();
                if (vpi.has_flag("MAGIC_FOLLOW")) {
                    magic_vehicles.push_back(v);
                    if (v->is_following) { magic_following_vehicles.push_back(v); }
                    break;
                }
            }
        }
    }

    uilist nmenu;
    nmenu.text = std::string(_("What do you want to do?"));

    if (!available.empty()) {
        nmenu.addentry(
            NPC_CHAT_TALK, true, 't',
            available_count == 1
                ? string_format(_("Talk to %s"), available.front()->name)
                : _("Talk to…"));
    }
    nmenu.addentry(
        NPC_CHAT_YELL, true, 'a',
        u.has_trait(trait_SHOUT2) ? _("Scream")
        : u.has_trait(trait_SHOUT3)
            ? _("Howl")
            : _("Yell"));
    nmenu.addentry(NPC_CHAT_SENTENCE, true, 'b', _("Yell a sentence"));
    nmenu.addentry(NPC_CHAT_MONOLOGUE, true, 'O', _("Monologue"));
    nmenu.addentry(NPC_CHAT_EMOTE_OVERLAY, true, 'E', _("Emote"));
    if (!animal_vehicles.empty()) {
        nmenu.addentry(NPC_CHAT_ANIMAL_VEHICLE_FOLLOW, true, 'F',
                       _("Whistle at your animals pulling vehicles to follow you."));
    }
    if (!magic_vehicles.empty()) {
        nmenu.addentry(
            NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW, true, 'Q',
            _("Utter a magical command that will order your magical vehicles to follow you."));
    }
    if (!magic_following_vehicles.empty()) {
        nmenu.addentry(
            NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW, true, 'q',
            _("Utter a magical command that will order your magical vehicles to stop following you."));
    }
    if (!following_vehicles.empty()) {
        nmenu.addentry(NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW, true, 'S',
                       _("Whistle at your animals pulling vehicles to stop following you."));
    }
    if (!guards.empty()) {
        nmenu.addentry(
            NPC_CHAT_FOLLOW, true, 'f',
            guard_count == 1
                ? string_format(_("Tell %s to follow"), guards.front()->name)
                : _("Tell someone to follow…"));
    }
    if (!followers.empty()) {
        nmenu.addentry(
            NPC_CHAT_CONTROL, true, 'C',
            follower_count == 1
                ? string_format(_("Control %s"), followers.front()->get_name())
                : _("Control someone…"));
        nmenu.addentry(
            NPC_CHAT_GUARD, true, 'g',
            follower_count == 1
                ? string_format(_("Tell %s to guard"), followers.front()->name)
                : _("Tell someone to guard…"));
        nmenu.addentry(
            NPC_CHAT_MOVE_TO_POS, true, 'G',
            follower_count == 1
                ? string_format(_("Tell %s to move to location"), followers.front()->get_name())
                : _("Tell someone to move to location…"));
        nmenu.addentry(NPC_CHAT_AWAKE, true, 'w', _("Tell everyone on your team to wake up"));
        nmenu.addentry(NPC_CHAT_MOUNT, true, 'M', _("Tell everyone on your team to mount up"));
        nmenu.addentry(NPC_CHAT_DISMOUNT, true, 'm', _("Tell everyone on your team to dismount"));
        nmenu.addentry(
            NPC_CHAT_DANGER, true, 'D', _("Tell everyone on your team to prepare for danger"));
        nmenu.addentry(NPC_CHAT_CLEAR_OVERRIDES, true, 'r',
                       _("Tell everyone on your team to relax (Clear Overrides)"));
        nmenu.addentry(NPC_CHAT_ORDERS, true, 'o', _("Tell everyone on your team to temporarily…"));
    }
    std::string yell_msg;
    std::string monologue_msg;
    bool is_order = true;
    bool is_yell = true;
    nmenu.query();

    if (nmenu.ret < 0) { return; }

    switch (nmenu.ret) {
        case NPC_CHAT_TALK: {
            is_yell = false;

            const int npcselect = npc_select_menu(available, _("Talk to whom?"), false);
            if (npcselect < 0) { return; }
            available[npcselect]->talk_to_u();
            break;
        }
        case NPC_CHAT_EMOTE_OVERLAY: {
            is_yell = false;

            uilist emenu;
            emenu.text = std::string(_("Emote what status effect?"));

            // category: utility
            emenu.addentry('a', true, 'a', _("Clear"));

            std::vector<efftype_id> all_effects = find_all_effect_types();
            char key = 'b';

            // This map will hold dynamic emote entries
            std::map<efftype_id, std::string> dynamic_emote_map;
            std::map<int, efftype_id> dynamic_emote_key_map; // Map from menu key (int) to
                                                             // efftype_id

            // Iterate through all effect types to create dynamic emote entries
            for (const efftype_id& effect_id : all_effects) {
                const effect_type& etype = effect_id.obj();
                std::string effect_str = effect_id.str();

                if (!effect_str.ends_with("_emote")) { continue; }

                // Create a temporary effect to get the display name
                effect temp_effect(
                    &etype, 0_turns, bodypart_str_id::NULL_ID(), 1, calendar::turn_zero);
                std::string display_name = temp_effect.disp_name();

                replace_first(display_name, " (emote)", "");

                // Dynamically add to the emote map
                dynamic_emote_map[effect_id] = display_name;
                dynamic_emote_key_map[key] = effect_id;

                // Add the entry to the menu dynamically
                emenu.addentry(key, true, key, _(display_name));

                // Increment the key for the next emote
                key++;
            }

            emenu.query();

            if (emenu.ret < 0) { return; }

            // Assuming `NULL_ID()` is a placeholder for "no effect"
            efftype_id selected_effect_id = efftype_id::NULL_ID();
            if (dynamic_emote_key_map.contains(emenu.ret)) {
                selected_effect_id = dynamic_emote_key_map[emenu.ret]; // Get the efftype_id using
                                                                       // the int key
            }
            handle_emote(u, selected_effect_id, emenu.ret);

            break;
        }
        case NPC_CHAT_YELL: {
            is_order = false;
            break;
        }
        case NPC_CHAT_SENTENCE: {
            std::string popupdesc = _("Enter a sentence to yell");
            string_input_popup popup;
            popup.title(_("Yell a sentence"))
                .width(64)
                .description(popupdesc)
                .identifier("sentence")
                .max_length(128)
                .query();
            yell_msg = popup.text();
            is_order = false;
            break;
        }
        case NPC_CHAT_MONOLOGUE: {
            is_yell = false;

            // Build help text
            const auto& help_fmt = _(
                "<color_light_gray>You can add a prefix to your monologue to set the tone or emotion."
                " Valid prefixes are:</color> %s\n"
                "\n"
                "<color_white>Examples:</color>\n"
                "  <color_light_green>good: You feel like it's going to be a good day.</color>\n"
                "  <color_light_red>bad: You don't like the look of this place…</color>\n"
                "  <color_light_blue>info: The empty house reminds you of old times.</color>\n"
                "  <color_yellow>warning: You say 'Stay close, I hear something moving!'</color>\n"
                "\n"
                "<color_light_gray>Leave off the prefix for a neutral monologue.</color>\n");

            std::vector<std::string> type_strings;
            const auto& type_list = msg_type_and_names();

            for (auto it = type_list.begin(); it != type_list.end(); ++it) {
                if (debug_mode || it->first != m_debug) {
                    const auto& col_name = get_all_colors().get_name(msgtype_to_color(it->first));
                    type_strings.push_back(string_format(
                        pgettext("message log", "<color_%s>%s</color>"), col_name,
                        pgettext("message type", it->second)));
                }
            }

            // Join them with commas, period at the end
            std::string type_text;
            for (size_t i = 0; i < type_strings.size(); ++i) {
                type_text += type_strings[i];
                if (i + 1 < type_strings.size()) {
                    type_text += "<color_light_gray>, </color>";
                } else {
                    type_text += "<color_light_gray>.</color>";
                }
            }

            std::string popupdesc = string_format(help_fmt, type_text);

            string_input_popup popup;
            popup.title(_(""))
                .width(64)
                .description(popupdesc)
                .identifier("sentence")
                .max_length(128)
                .query();
            monologue_msg = popup.text();
            is_order = false;
            break;
        }
        case NPC_CHAT_GUARD: {
            const int npcselect = npc_select_menu(followers, _("Who should guard here?"));
            if (npcselect < 0) { return; }
            if (npcselect == follower_count) {
                for (npc* them : followers) { talk_function::assign_guard(*them); }
                yell_msg = _("Everyone guard here!");
            } else {
                talk_function::assign_guard(*followers[npcselect]);
                yell_msg = string_format(_("Guard here, %s!"), followers[npcselect]->name);
            }
            break;
        }
        case NPC_CHAT_MOVE_TO_POS: {
            const int npcselect = npc_select_menu(followers, _("Who should move?"));
            if (npcselect < 0) { return; }

            map& here = get_map();
            std::optional<tripoint_bub_ms> p = look_around::show(*this);

            if (!p) { return; }

            if (here.impassable(*p)) {
                add_msg(m_info, _("This destination can't be reached."));
                return;
            }

            const auto& to = p.value();
            if (npcselect == follower_count) {
                for (npc* them : followers) { them->goto_to_this_pos = bub_to_abs(to); }
                yell_msg = _("Everyone move there!");
            } else {
                followers[npcselect]->goto_to_this_pos = bub_to_abs(to);
                yell_msg = string_format(_("Move there, %s!"), followers[npcselect]->get_name());
            }
            break;
        }
        case NPC_CHAT_CONTROL: {
            const int npcselect =
                npc_select_menu(followers, _("Who do you want to control?"), false);
            if (npcselect < 0) { return; }
            get_avatar().control_npc(*followers[npcselect]);
            return;
        }
        case NPC_CHAT_FOLLOW: {
            const int npcselect = npc_select_menu(guards, _("Who should follow you?"));
            if (npcselect < 0) { return; }
            if (npcselect == guard_count) {
                for (npc* them : guards) { talk_function::stop_guard(*them); }
                yell_msg = _("Everyone follow me!");
            } else {
                talk_function::stop_guard(*guards[npcselect]);
                yell_msg = string_format(_("Follow me, %s!"), guards[npcselect]->name);
            }
            break;
        }
        case NPC_CHAT_AWAKE: {
            for (npc* them : followers) { talk_function::wake_up(*them); }
            yell_msg = _("Stay awake!");
            break;
        }
        case NPC_CHAT_MOUNT: {
            for (npc* them : followers) {
                if (them->has_effect(effect_riding)) { continue; }
                talk_function::find_mount(*them);
            }
            yell_msg = _("Mount up!");
            break;
        }
        case NPC_CHAT_DISMOUNT: {
            for (npc* them : followers) {
                if (them->has_effect(effect_riding)) { them->npc_dismount(); }
            }
            yell_msg = _("Dismount!");
            break;
        }
        case NPC_CHAT_DANGER: {
            for (npc* them : followers) { them->rules.set_danger_overrides(); }
            yell_msg = _(
                "We're in danger.  Stay awake, stay close, don't go wandering off, "
                "and don't open any doors.");
            break;
        }
        case NPC_CHAT_CLEAR_OVERRIDES: {
            for (npc* p : followers) { talk_function::clear_overrides(*p); }
            yell_msg = _("As you were.");
            break;
        }
        case NPC_CHAT_ORDERS: {
            is_yell = false;
            npc_temp_orders_menu(followers);
            break;
        }
        case NPC_CHAT_ANIMAL_VEHICLE_FOLLOW: {
            is_yell = false;
            assign_veh_to_follow();
            break;
        }
        case NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW: {
            is_yell = false;
            tell_veh_stop_following();
            break;
        }
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW: {
            is_yell = false;
            tell_magic_veh_to_follow();
            break;
        }
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW: {
            is_yell = false;
            tell_magic_veh_stop_following();
            break;
        }
        default:
            return;
    }

    if (is_yell) { u.shout(yell_msg, is_order); }
    if (!monologue_msg.empty()) {
        // Normalize input for case-insensitive matching
        std::string lower = monologue_msg;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);

        bool matched = false;
        const auto& type_list = msg_type_and_names();

        for (const auto& entry : type_list) {
            if (!debug_mode && entry.first == m_debug) {
                continue; // skip debug type unless debug_mode is on
            }

            std::string type_name = pgettext("message type", entry.second);
            std::string prefix = type_name + ":"; // e.g. "good:" or "bad:"

            // lowercase for comparison
            std::string lower_prefix = prefix;
            std::transform(
                lower_prefix.begin(), lower_prefix.end(), lower_prefix.begin(), ::tolower);

            if (lower.rfind(lower_prefix, 0) == 0) {
                // Match found: remove prefix
                std::string text = monologue_msg.substr(prefix.size());

                // Trim a leading space if present
                if (!text.empty() && text[0] == ' ') { text = text.substr(1); }

                add_msg(entry.first, _("%s"), text);
                matched = true;
                break;
            }
        }

        if (!matched) {
            // No prefix: just show plain text
            add_msg(_("%s"), monologue_msg);
        }
    }

    u.moves -= 100;
}

void npc::handle_sound(const short heard_vol, sound_event sound) {

    // Remember that our heard volume is in milli-decibels spl
    // Only sounds that are marked as being from a monster/npc/the player are passed to
    // handle_sound, so we have a source creature.
    const auto& spos = sound.origin;

    // What entity is the source of the sound? We effectively have two logic cases, source is a
    // monster or source is a "player" i.e., the player character or an npc.
    Creature* const critter = ::critter_at<Creature>(spos);
    // If we get passed a sound and we have no critter, then its an actual enviornmental sound or
    // said critter is dead. Jump out either way. If a sound is set to ambient but was played from a
    // creatures tile, we blame it on the creature because we are evil.
    if (!critter) { return; }

    const auto s_abs_pos = bub_to_abs(sound.origin);
    const std::string& description = sound.description.empty() ? _("a noise") : sound.description;

    const auto& source_monster = sound.from_monster;
    const auto& source_player = sound.from_player;
    const auto& source_npc = sound.from_npc;

    add_msg(m_debug, "%s heard '%s', priority %d at volume %d mdB from %d:%d, my pos %d:%d",
            disp_name(), description, static_cast<int>(sound.category), heard_vol, s_abs_pos.x(),
            s_abs_pos.y(), abs_pos().x(), abs_pos().y());

    // bool player_ally = get_player_character().bub_pos() == spos && is_player_ally();
    player* const sound_source = ::critter_at<player>(spos);
    bool npc_ally = sound_source && sound_source->is_npc() && is_ally(*sound_source);

    // Is the player the source of the sound, and is the NPC an ally of the player?
    const bool player_ally =
        ((source_player || (get_player_character().bub_pos() == sound.origin)) && is_player_ally());

    // ONLY reference this in cases where we know the sound source is an NPC
    // Character const *npc_critter = dynamic_cast<Character>( *critter );

    // Is the sound source an NPC, and is the source NPC an ally of the hearing NPC?
    // const bool npc_ally = ( source_npc ) ? ( critter->as_npc()->is_ally( *this ) ) : false;

    // Is the sound source a monster, and is said monster an ally of the hearing NPC?

    // Grab the attitude of our monster or set it to null if it the source is not a monster.
    const monster* mon = critter->as_monster();
    const monster_attitude mon_att =
        (source_monster && mon) ? (mon->attitude(this->as_character())) : MATT_NULL;

    // NPCs should generally ignore low priority sounds from non-hostile monsters such as dogs
    const bool mon_nonhostile = (source_monster) ? (mon_att != MATT_ATTACK) : false;

    if ((player_ally || npc_ally) && sound.category == sounds::sound_t::order) {
        say("<acknowledged>");
    }

    // Dont react to a sound if the NPC sees the source. Hallucinations dont react to sound.
    if (sees(spos) || is_hallucination()) { return; }

    // We have 2 main cases: Sound came from a monster, and sound came from a player derived entity
    // (player character and NPCs) We split the player derived entity case internally for player
    // character source and NPC source.

    // ignore low priority sounds if the NPC "knows" it came from a friend.
    // TODO: NPC will need to respond to talking noise eventually
    // but only for bantering purposes, not for investigating.
    if (sound.category < sounds::sound_t::alarm) {
        if (player_ally) {
            add_msg(m_debug, "Allied NPC ignored same faction %s", name);
            return;
        }
        if (npc_ally) {
            add_msg(m_debug, "NPC ignored same faction %s", name);
            return;
        }
        if (mon_nonhostile) {
            add_msg(m_debug, "NPC ignored non-hostile monster");
            return;
        }
        // discount if sound source is player, or seen by player,
        // and listener is friendly and sound source is combat or alert only.
        if (is_player_ally()) {
            // Moved the sees check behind a relevant filter as its a bit more expensive.
            if (get_avatar().sees(sound.origin)) {
                add_msg(m_debug, "NPC %s ignored low priority noise that player can see", name);
                return;
                // discount if sound source is player, or seen by player,
                // listener is neutral and sound type is worth investigating.
            }
        }
        // If the NPC is not hostile to the person and they are not breaking something, ignore the
        // noise.
        if ((source_npc || source_player)) {
            // Only check the attitude group if the sound source is a player.h derived entity.
            if (sound.category < sounds::sound_t::destructive_activity
                && get_attitude_group(get_attitude()) != attitude_group::hostile) {
                return;
            }
        }
    }
    // patrolling guards will investigate more readily than stationary NPCS
    int investigate_dist = 10;
    if (mission == NPC_MISSION_GUARD_ALLY || mission == NPC_MISSION_GUARD_PATROL) {
        investigate_dist = 50;
    }
    if (rules.has_flag(ally_rule::ignore_noise)) { investigate_dist = 0; }
    if (ai_cache.total_danger < 1.0f) {
        if (sound.category == sounds::sound_t::movement && !in_vehicle) {
            bool should_check = rl_dist(bub_pos(), sound.origin) < investigate_dist;
            if (should_check) {
                const zone_manager& mgr = zone_manager::get_manager();
                if (mgr.has(zone_type_npc_no_investigate, s_abs_pos, fac_id)) {
                    should_check = false;
                } else if (mgr.has(zone_type_npc_investigate_only, abs_pos(), fac_id)
                           && !mgr.has(zone_type_npc_investigate_only, s_abs_pos, fac_id)) {
                    should_check = false;
                }
            }

            // We always want to respond to allied combat sounds unless ignore noise is set or its
            // in a no-invstigate zone. "No matter what you hear, what I say, do not open this
            // door!"
            if (investigate_dist > 0 && sound.category == sounds::sound_t::combat
                && (player_ally || npc_ally || mon_nonhostile)) {
                // We already know we dont see the sound, so we are going to warn about it as long
                // as the source is an ally. Only set false if the monster is a source that is not
                // our friend, just neutral.
                bool should_reinforce = true;
                if (mon_nonhostile) {
                    if (mon_att != MATT_FRIEND && mon_att != MATT_FOLLOW
                        && mon_att != MATT_FPASSIVE) {
                        should_reinforce = false;
                    }
                }
                if (should_reinforce && should_check) {
                    sound_to_warn_about temp_warning;
                    temp_warning.type = "combat_noise";
                    temp_warning.duration = rng(1, 10) * 1_minutes;
                    ai_cache.warn_about_queue.push_back(temp_warning);
                    add_msg(m_debug, "%s added noise at pos %d:%d", name, s_abs_pos.x(),
                            s_abs_pos.y());
                    dangerous_sound temp_sound;
                    temp_sound.abs_pos = s_abs_pos;
                    // Convert out of mdB spl to dB spl
                    temp_sound.volume = std::floor(0.01 * heard_vol);
                    temp_sound.type = sound.category;
                    if (!ai_cache.sound_alerts.empty()) {
                        if (ai_cache.sound_alerts.back().abs_pos != s_abs_pos) {
                            ai_cache.sound_alerts.push_back(temp_sound);
                        }
                    } else {
                        ai_cache.sound_alerts.push_back(temp_sound);
                    }
                }
            } else if (ai_cache.total_danger < 1.0f) {

                sound_to_warn_about temp_warning;
                temp_warning.duration = rng(1, 10) * 1_minutes;

                if (sound.category == sounds::sound_t::movement && !in_vehicle) {

                    // At this point we know that the movement sound is from a hostile creature,
                    // npc, or player.
                    temp_warning.type = "movement_noise";
                    temp_warning.name = description;
                    ai_cache.warn_about_queue.push_back(temp_warning);

                } else if (sound.category > sounds::sound_t::movement) {

                    if ((sound.category == sounds::sound_t::speech
                         || sound.category == sounds::sound_t::alert
                         || sound.category == sounds::sound_t::order)) {

                        temp_warning.type = "speech_noise";
                        if (source_npc || source_player) {

                            if (!has_faction_relationship(
                                    *critter->as_character(), npc_factions::knows_your_voice)) {
                                // The faction does not know the voice of the NPC in question, so
                                // alert.
                                ai_cache.warn_about_queue.push_back(temp_warning);
                            }
                        } else if (source_monster && !mon_nonhostile) {

                            // Report if a hostile monster makes speech noise as well.
                            ai_cache.warn_about_queue.push_back(temp_warning);
                        }

                    } else if (sound.category > sounds::sound_t::activity) {

                        temp_warning.type = "combat_noise";
                        ai_cache.warn_about_queue.push_back(temp_warning);
                    }

                    if (should_check) {
                        add_msg(m_debug, "%s added noise at pos %d:%d", name, s_abs_pos.x(),
                                s_abs_pos.y());
                        dangerous_sound temp_sound;

                        temp_sound.abs_pos = s_abs_pos;
                        // Convert out of mdB spl to dB spl
                        temp_sound.volume = std::floor(0.01 * heard_vol);
                        temp_sound.type = sound.category;
                        if (!ai_cache.sound_alerts.empty()) {

                            if (ai_cache.sound_alerts.back().abs_pos != s_abs_pos) {

                                ai_cache.sound_alerts.push_back(temp_sound);
                            }

                        } else {

                            ai_cache.sound_alerts.push_back(temp_sound);
                        }
                    }
                }
            }
        }
    }
}

void npc_chatbin::check_missions() {
    // TODO: or simply fail them? Some missions might only need to be reported.
    auto& ma = missions_assigned;
    const auto last = std::remove_if(ma.begin(), ma.end(), [](class mission const* m) {
        return !m->is_assigned();
    });
    std::copy(last, ma.end(), std::back_inserter(missions));
    ma.erase(last, ma.end());
}

void npc::talk_to_u(bool radio_contact, bool enforce_first_topic) {
    avatar& you = get_avatar();
    if (you.is_dead_state()) {
        set_attitude(NPCATT_NULL);
        return;
    }
    const bool has_mind_control = you.has_trait(trait_DEBUG_MIND_CONTROL);
    // This is necessary so that we don't bug the player over and over
    if (get_attitude() == NPCATT_TALK) {
        set_attitude(NPCATT_NULL);
    } else if (!has_mind_control
               && (get_attitude() == NPCATT_FLEE || get_attitude() == NPCATT_FLEE_TEMP)) {
        add_msg(_("%s is fleeing from you!"), name);
        return;
    } else if (!has_mind_control && get_attitude() == NPCATT_KILL) {
        add_msg(_("%s is hostile!"), name);
        return;
    }
    if (get_faction()) { get_faction()->known_by_u = true; }
    set_known_to_u(true);
    dialogue d;
    d.alpha = &you;
    d.beta = this;

    chatbin.check_missions();
    for (auto* job : std::vector(chatbin.missions_assigned)) {
        if (!job->get_type().report_to_giver && !job->in_progress() && !job->has_failed()
            && job->is_complete(getID())) {
            talk_function::release_mission(*this, *job);
        }
    }

    // For each active mission we have, let the mission know we talked to this NPC.
    for (auto& mission : you.get_active_missions()) { mission->on_talk_with_npc(this->getID()); }

    for (auto& mission : chatbin.missions_assigned) {
        if (mission->get_assigned_player_id() == you.getID()) {
            d.missions_assigned.push_back(mission);
        }
    }
    std::optional<size_t> navigation_root;
    if (!enforce_first_topic) {
        d.add_topic(chatbin.first_topic);
        if (d.topic_stack.back().id == chatbin.first_topic) { navigation_root = 0; }
    }
    if (radio_contact) {
        d.add_topic("TALK_RADIO");
        d.by_radio = true;
    } else if (is_leader()) {
        d.add_topic("TALK_LEADER");
    } else if (is_player_ally() && (is_walking_with() || has_activity())) {
        d.add_topic("TALK_FRIEND");
    } else if (get_attitude() == NPCATT_RECOVER_GOODS) {
        d.add_topic("TALK_STOLE_ITEM");
    }
    you.dialogue_by_radio = d.by_radio;
    int most_difficult_mission = 0;
    for (auto& mission : chatbin.missions) {
        const auto& type = mission->get_type();
        if (type.urgent && type.difficulty > most_difficult_mission) {
            d.add_topic("TALK_MISSION_DESCRIBE_URGENT");
            chatbin.mission_selected = mission;
            most_difficult_mission = type.difficulty;
        }
    }
    most_difficult_mission = 0;
    bool chosen_urgent = false;
    for (auto& mission : chatbin.missions_assigned) {
        if (mission->get_assigned_player_id() != you.getID()) {
            // Not assigned to the player that is currently talking to the npc
            continue;
        }
        const auto& type = mission->get_type();
        // Self-resolving missions use their own handoff dialogue. A generic inquiry
        // would force the player to deny completing an available delivery.
        if (!type.report_to_giver && mission->in_progress()) { continue; }
        if ((type.urgent && !chosen_urgent)
            || (type.difficulty > most_difficult_mission && (type.urgent || !chosen_urgent))) {
            chosen_urgent = type.urgent;
            d.add_topic("TALK_MISSION_INQUIRE");
            chatbin.mission_selected = mission;
            most_difficult_mission = type.difficulty;
        }
    }

    // Needs
    if (has_effect(effect_npc_suspend)) { d.add_topic("TALK_REBOOT"); }
    if (has_effect(effect_sleep) || has_effect(effect_lying_down)) {
        if (has_effect(effect_narcosis)) {
            d.add_topic("TALK_SEDATED");
        } else {
            d.add_topic("TALK_WAKE_UP");
        }
    }

    const bool uses_startup_placeholder = d.topic_stack.empty();
    if (uses_startup_placeholder) { d.add_topic(chatbin.first_topic); }
    if (!uses_startup_placeholder && d.topic_stack.back().id == "TALK_NONE") {
        d.topic_stack.back() = talk_topic(pick_talk_topic(you));
    }

    moves -= 100;

    if (you.is_deaf()) {
        if (d.topic_stack.back().id == "TALK_MUG"
            || d.topic_stack.back().id == "TALK_STRANGER_AGGRESSIVE") {
            make_angry();
            d.add_topic("TALK_DEAF_ANGRY");
        } else {
            d.add_topic("TALK_DEAF");
        }
    }

    if (you.has_trait(trait_PROF_FOODP)
        && !(you.is_wearing(itype_id("foodperson_mask"))
             || you.is_wearing(itype_id("foodperson_mask_on")))) {
        d.add_topic("TALK_NOFACE");
    }

    if (has_trait(trait_PROF_FOODP)
        && !(is_wearing(itype_id("foodperson_mask"))
             || is_wearing(itype_id("foodperson_mask_on")))) {
        d.add_topic("TALK_NPC_NOFACE");
    }

    decide_needs();

    const auto hook_results = cata::run_hooks("on_dialogue_start", [&, this](auto& params) {
        params["npc"] = this;
        params["next_topic"] = d.topic_stack.back().id;
    });
    for (const auto& result : hook_results) {
        if (!result.second.is<sol::table>()) { continue; };
        auto new_topic = result.second.as<sol::table>().get<std::string>("result");
        if (!new_topic.empty() && new_topic != d.topic_stack.back().id) { d.add_topic(new_topic); }
    }
    if (enforce_first_topic) {
        if (uses_startup_placeholder) { d.topic_stack.erase(d.topic_stack.begin()); }
        d.add_topic(chatbin.first_topic);
        if (d.topic_stack.back().id == chatbin.first_topic) {
            navigation_root = d.topic_stack.size() - 1;
        }
    }
    d.initialize_navigation(navigation_root);

    dialogue_window d_win;
    // Main dialogue loop
    bool entering = true;
    do {
        if (entering) {
            if (chatbin.mission_selected != nullptr) {
                if (chatbin.mission_selected->is_assigned()
                    && chatbin.mission_selected->get_assigned_player_id() != you.getID()) {
                    // Don't talk about a mission that is assigned to someone else.
                    chatbin.mission_selected = nullptr;
                }
            }
            if (chatbin.mission_selected == nullptr) {
                // if possible, select a mission to talk about
                if (!chatbin.missions.empty()) {
                    chatbin.mission_selected = chatbin.missions.front();
                } else if (!d.missions_assigned.empty()) {
                    chatbin.mission_selected = d.missions_assigned.front();
                }
            }
        }
        d.prepare_responses(d_win, d.topic_stack.back(), entering);
        entering = true;
        const auto parent = d.parent_context();
        const auto selection = d.opt(d_win);
        if (selection.action == dialogue_action::leave) { break; }
        if (selection.action == dialogue_action::back) {
            entering = !d.resume_parent();
            continue;
        }
        talk_topic next = selection.topic;

        const auto hook_results = cata::run_hooks("on_dialogue_option", [&, this](auto& params) {
            params["npc"] = this;
            params["next_topic"] = next.id;
        });
        auto final_result = d.topic_stack.back().id;
        for (const auto& result : hook_results) {
            if (!result.second.is<sol::table>()) { continue; };
            final_result =
                result.second.as<sol::table>().get_or<std::string>("result", final_result);
            // Allow higher priority topics to veto, but still trigger subsequent calls?
            // auto allowed = result.second.as<sol::table>().get<sol::object>( "allowed" );
            // if ( allowed.is<bool>() && !allowed.as<bool>() ) { break; };
        }
        const bool redirected =
            selection.action != dialogue_action::forced_end && !final_result.empty()
            && final_result != d.topic_stack.back().id;
        if (redirected) {
            next = talk_topic(final_result);
        } else if (selection.action == dialogue_action::stay) {
            entering = false;
            continue;
        }

        d.transition_to(next, selection.authored && !redirected ? parent : std::nullopt);
        if (d.done) { d.beta->say(_("Bye.")); }
    } while (!d.done);

    cata::run_hooks("on_dialogue_end", [&, this](auto& params) { params["npc"] = this; });

    if (you.activity->id() == ACT_AIM && !you.has_weapon()) {
        you.cancel_activity();
        // don't query certain activities that are started from dialogue
    } else if (
        you.activity->id() == ACT_TRAIN || you.activity->id() == ACT_WAIT_NPC
        || you.activity->id() == ACT_SOCIALIZE || you.activity->index == getID().get_value()) {
        return;
    }

    if (!you.has_effect(effect_under_op)) {
        g->cancel_activity_or_ignore_query(
            distraction_type::talked_to, string_format(_("%s talked to you."), name));
    }
}

std::string dialogue::dynamic_line(const talk_topic& the_topic) const {
    if (!the_topic.item_type.is_null()) { cur_item = the_topic.item_type; }

    // For compatibility
    const auto& topic = the_topic.id;
    const auto iter = json_talk_topics.find(topic);
    if (iter != json_talk_topics.end()) {
        const std::string line = iter->second.get_dynamic_line(*this);
        if (!line.empty()) { return line; }
    }

    if (topic == "TALK_NPC_NOFACE") { return string_format(_("&%s stays silent."), beta->name); }

    if (topic == "TALK_NOFACE") {
        return _("&You can't talk without your face.");
    } else if (topic == "TALK_DEAF") {
        return _("&You are deaf and can't talk.");

    } else if (topic == "TALK_DEAF_ANGRY") {
        return string_format(
            _("&You are deaf and can't talk.  When you don't respond, %s becomes angry!"),
            beta->name);
    }
    if (topic == "TALK_SEDATED") {
        int firstaid_lvl = get_player_character().get_skill_level(skill_id("firstaid"));
        time_duration dur = character_funcs::
            estimate_effect_dur(firstaid_lvl, effect_narcosis, 15_minutes, 6, *beta);
        return string_format(
            _("%1$s is sedated and can't be moved or woken up until the medication or sedation wears off.\nYou estimate it will wear off in %2$s."),
            beta->name, to_string_approx(dur));
    }

    const auto& p = beta; // for compatibility, later replace it in the code below
    // Those topics are handled by the mission system, see there.
    static const std::unordered_set<std::string> mission_topics = {
        {"TALK_MISSION_DESCRIBE", "TALK_MISSION_DESCRIBE_URGENT", "TALK_MISSION_OFFER",
         "TALK_MISSION_ACCEPTED", "TALK_MISSION_REJECTED", "TALK_MISSION_ADVICE",
         "TALK_MISSION_INQUIRE", "TALK_MISSION_SUCCESS", "TALK_MISSION_SUCCESS_LIE",
         "TALK_MISSION_FAILURE"}};
    if (mission_topics.contains(topic)) {
        if (p->chatbin.mission_selected == nullptr) {
            return "mission_selected == nullptr; BUG!  (npctalk.cpp:dynamic_line)";
        }
        mission* miss = p->chatbin.mission_selected;
        const auto& type = miss->get_type();
        // TODO: make it a member of the mission class, maybe at mission instance specific data
        const std::string& ret = miss->dialogue_for_topic(topic);
        if (ret.empty()) {
            debugmsg("Bug in npctalk.cpp:dynamic_line.  Wrong mission_id(%s) or topic(%s)",
                     type.id.c_str(), topic.c_str());
            return "";
        }

        if (topic == "TALK_MISSION_SUCCESS" && miss->has_follow_up()) {
            switch (rng(1, 3)) {
                case 1:
                    return ret + _("  And I have more I'd like you to do.");
                case 2:
                    return ret
                         + _("  I could use a hand with something else if you are interested.");
                case 3:
                    return ret + _("  If you are interested, I have another job for you.");
            }
        }

        if (topic == "TALK_MISSION_ACCEPTED") {
            const auto entry = type.dialogue.find("advice");
            if (entry != type.dialogue.end()) {
                const auto advice = entry->second.translated();
                const auto first = advice.find_first_not_of(" \t\r\n");
                if (first != std::string::npos) {
                    const auto last = advice.find_last_not_of(" \t\r\n");
                    const auto trimmed = advice.substr(first, last - first + 1);
                    if (trimmed != "…" && trimmed.find_first_not_of('.') != std::string::npos
                        && !ret.contains(trimmed)) {
                        return ret + "  " + trimmed;
                    }
                }
            }
        }

        return ret;
    }

    avatar& you = get_avatar();
    if (topic == "TALK_NONE" || topic == "TALK_DONE") {
        return _("Bye.");
    } else if (topic == "TALK_TRAIN") {
        if (!you.backlog.empty() && you.backlog.front()->id() == ACT_TRAIN) {
            return _("Shall we resume?");
        }
        std::vector<skill_id> trainable = p->skills_offered_to(you);
        std::vector<matype_id> styles = p->styles_offered_to(you);
        const std::vector<spell_id> spells = p->magic->spells();
        std::vector<spell_id> teachable_spells;
        for (const spell_id& sp : spells) {
            if (you.magic->can_learn_spell(you, sp)) { teachable_spells.emplace_back(sp); }
        }
        if (trainable.empty() && styles.empty() && teachable_spells.empty()) {
            return _("Sorry, but it doesn't seem I have anything to teach you.");
        } else {
            return _("Here's what I can teach you…");
        }
    } else if (topic == "TALK_HOW_MUCH_FURTHER") {
        // TODO: this ignores the z-component
        const tripoint_abs_omt player_pos = p->abs_omt_pos();
        int dist = rl_dist(player_pos, p->goal);
        std::string response;
        dist *= 100;
        if (dist >= 1300) {
            int miles = dist / 25;                       // *100, e.g. quarter mile is "25"
            miles -= miles % 25;                         // Round to nearest quarter-mile
            int fullmiles = (miles - miles % 100) / 100; // Left of the decimal point
            if (fullmiles <= 0) { fullmiles = 0; }
            response = string_format(_("%d.%d miles."), fullmiles, miles);
        } else {
            response = string_format(vgettext("%d foot.", "%d feet.", dist), dist);
        }
        return response;
    } else if (topic == "TALK_DESCRIBE_MISSION") {
        switch (p->mission) {
            case NPC_MISSION_SHELTER:
                return string_format(
                    _("I'm holing up here for safety.  Long term, %s"),
                    p->myclass.obj().get_job_description());
            case NPC_MISSION_SHOPKEEP:
                return _("I run the shop here.");
            case NPC_MISSION_GUARD:
            case NPC_MISSION_GUARD_ALLY:
            case NPC_MISSION_GUARD_PATROL:
                return string_format(
                    _("Currently, I'm guarding this location.  Overall, %s"),
                    p->myclass.obj().get_job_description());
            case NPC_MISSION_ACTIVITY:
                return string_format(
                    _("Right now, I'm <current_activity>.  In general, %s"),
                    p->myclass.obj().get_job_description());
            case NPC_MISSION_TRAVELLING:
            case NPC_MISSION_NULL:
                return p->myclass.obj().get_job_description();
            default:
                return string_format(
                    "ERROR: Someone forgot to code an npc_mission text for "
                    "mission: %d.",
                    static_cast<int>(p->mission));
        } // switch (p->mission)
    } else if (topic == "TALK_MIND_CONTROL") {
        const auto player_id = get_avatar().getID();
        for (auto* miss : p->chatbin.missions_assigned) {
            if (miss->get_assigned_player_id() == player_id) { miss->fail(); }
        }
        std::erase_if(p->chatbin.missions_assigned, [player_id](const auto* miss) {
            return miss->get_assigned_player_id() == player_id;
        });
        if (p->chatbin.mission_selected != nullptr
            && p->chatbin.mission_selected->get_assigned_player_id() == player_id) {
            p->chatbin.mission_selected = nullptr;
        }
        const bool not_following = !g->get_follower_list().contains(p->getID());
        talk_function::follow(*p);
        if (not_following) { return _("YES, MASTER!"); }
    }

    return string_format("I don't know what to say for %s. (BUG (npctalk.cpp:dynamic_line))", topic);
}

void dialogue::apply_speaker_effects(const talk_topic& the_topic) {
    const auto& topic = the_topic.id;
    const auto iter = json_talk_topics.find(topic);
    if (iter == json_talk_topics.end()) { return; }
    for (json_dynamic_line_effect& npc_effect : iter->second.get_speaker_effects()) {
        if (npc_effect.test_condition(*this)) { npc_effect.apply(*this); }
    }
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, const bool first) {
    talk_response result = talk_response();
    result.truetext = no_translation(text);
    result.truefalse_condition = [](const dialogue&) { return true; };
    result.success.next_topic = talk_topic(r);
    if (first) {
        responses.insert(responses.begin(), result);
        return responses.front();
    } else {
        responses.push_back(result);
        return responses.back();
    }
}

talk_response& dialogue::add_response_done(const std::string& text) {
    return add_response(text, "TALK_DONE");
}

talk_response& dialogue::add_response_none(const std::string& text) {
    return add_response(text, "TALK_NONE");
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, talkfunction_ptr effect_success,
    const bool first) {
    talk_response& result = add_response(text, r, first);
    result.success.set_effect(effect_success);
    return result;
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, std::function<void(npc&)> effect_success,
    dialogue_consequence consequence, const bool first) {
    talk_response& result = add_response(text, r, first);
    result.success.set_effect_consequence(effect_success, consequence);
    return result;
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, mission* miss, const bool first) {
    if (miss == nullptr) { debugmsg("tried to select null mission"); }
    talk_response& result = add_response(text, r, first);
    result.mission_selected = miss;
    return result;
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, const skill_id& skill, const bool first) {
    talk_response& result = add_response(text, r, first);
    result.skill = skill;
    return result;
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, const spell_id& sp, const bool first) {
    talk_response& result = add_response(text, r, first);
    result.dialogue_spell = sp;
    return result;
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, const martialart& style, const bool first) {
    talk_response& result = add_response(text, r, first);
    result.style = style.id;
    return result;
}

talk_response& dialogue::add_response(
    const std::string& text, const std::string& r, const itype_id& item_type, const bool first) {
    if (item_type.is_null()) { debugmsg("explicitly specified null item"); }

    talk_response& result = add_response(text, r, first);
    result.success.next_topic.item_type = item_type;
    return result;
}

void dialogue::gen_responses(const talk_topic& the_topic) {
    const auto& topic = the_topic.id; // for compatibility, later replace it in the code below
    const auto p = beta;              // for compatibility, later replace it in the code below
    auto& ret = responses;            // for compatibility, later replace it in the code below
    ret.clear();
    const auto iter = json_talk_topics.find(topic);
    if (iter != json_talk_topics.end()) {
        json_talk_topic& jtt = iter->second;
        const bool replace_built_in = jtt.gen_responses(*this);
        if (topic == "TALK_MISSION_INQUIRE" && p && p->chatbin.mission_selected) {
            const auto& lines = p->chatbin.mission_selected->get_type().dialogue;
            const auto authored = lines.find("completion_response");
            if (authored != lines.end() && !authored->second.empty()) {
                const auto completion =
                    std::ranges::find_if(ret, [](const talk_response& response) {
                        return response.success.next_topic.id == "TALK_MISSION_SUCCESS";
                    });
                if (completion != ret.end()) { completion->truetext = authored->second; }
            }
        }
        if (replace_built_in) { return; }
    }
    avatar& you = get_avatar();
    if (topic == "TALK_MISSION_LIST") {
        for (auto* miss : p->chatbin.missions) {
            add_response(miss->get_type().tname(), "TALK_MISSION_OFFER", miss, true);
        }
    } else if (topic == "TALK_MISSION_LIST_ASSIGNED") {
        if (missions_assigned.size() == 1) {
            add_response(_("I have news."), "TALK_MISSION_INQUIRE", missions_assigned.front());
        } else {
            for (auto& miss_it : missions_assigned) {
                add_response(miss_it->get_type().tname(), "TALK_MISSION_INQUIRE", miss_it);
            }
        }
    } else if (topic == "TALK_TRAIN") {
        if (!you.backlog.empty() && you.backlog.front()->id() == ACT_TRAIN
            && you.backlog.front()->index == p->getID().get_value()) {
            player_activity& backlog = *you.backlog.front();
            const skill_id skillt(backlog.name);
            // TODO: This is potentially dangerous. A skill and a martial art
            // could have the same ident!
            if (!skillt.is_valid()) {
                const matype_id styleid = matype_id(backlog.name);
                if (!styleid.is_valid()) {
                    const spell_id& sp_id = spell_id(backlog.name);
                    if (p->magic->knows_spell(sp_id)) {
                        add_response(string_format(_("Yes, let's resume training %s"), sp_id->name),
                                     "TALK_TRAIN_START", sp_id);
                    }
                } else {
                    const martialart& style = styleid.obj();
                    add_response(string_format(_("Yes, let's resume training %s"), style.name),
                                 "TALK_TRAIN_START", style);
                }
            } else {
                add_response(string_format(_("Yes, let's resume training %s"), skillt->name()),
                             "TALK_TRAIN_START", skillt);
            }
        }
        std::vector<matype_id> styles = p->styles_offered_to(you);
        std::vector<skill_id> trainable = p->skills_offered_to(you);
        const std::vector<spell_id> spells = p->magic->spells();
        std::vector<spell_id> teachable_spells;
        for (const spell_id& sp : spells) {
            const spell& temp_spell = p->magic->get_spell(sp);
            if (you.magic->can_learn_spell(you, sp)) {
                if (you.magic->knows_spell(sp)) {
                    const spell& player_spell = you.magic->get_spell(sp);
                    if (player_spell.is_max_level()
                        || player_spell.get_level() >= temp_spell.get_level()) {
                        continue;
                    }
                }
                teachable_spells.emplace_back(sp);
            }
        }
        if (trainable.empty() && styles.empty() && teachable_spells.empty()) {
            add_response_none(_("Oh, okay."));
            return;
        }
        for (const spell_id& sp : teachable_spells) {
            const spell& temp_spell = p->magic->get_spell(sp);
            const bool knows = you.magic->knows_spell(sp);
            const int cost = p->calc_spell_training_cost(
                knows, temp_spell.get_difficulty(), temp_spell.get_level());
            std::string text;
            if (knows) {
                text = string_format(
                    _("%s: 1 hour lesson (cost %s)"), temp_spell.name(), format_money(cost));
            } else {
                text = string_format(
                    _("%s: teaching spell knowledge (cost %s)"), temp_spell.name(),
                    format_money(cost));
            }
            add_response(text, "TALK_TRAIN_START", sp);
        }
        for (auto& style_id : styles) {
            auto& style = style_id.obj();
            const int cost = calc_ma_style_training_cost(*p, style.id);
            //~Martial art style (cost in dollars)
            const std::string text =
                string_format(cost > 0 ? _("%s ( cost $%d )") : "%s", style.name, cost / 100);
            add_response(text, "TALK_TRAIN_START", style);
        }
        for (auto& trained : trainable) {
            const int cost = calc_skill_training_cost(*p, trained);
            SkillLevel skill_level_obj = you.get_skill_level_object(trained);
            const int cur_level = skill_level_obj.level();
            const int cur_level_exercise = skill_level_obj.exercise();
            skill_level_obj.train(100 * (cur_level + 1), true);
            const int next_level = skill_level_obj.level();
            const int next_level_exercise = skill_level_obj.exercise();

            //~Skill name: current level (exercise) -> next level (exercise) (cost in dollars)
            std::string text = string_format(
                cost > 0 ? _("%s: %d (%d%%) -> %d (%d%%) (cost $%d)")
                         : _("%s: %d (%d%%) -> %d (%d%%)"),
                trained.obj().name(), cur_level, cur_level_exercise, next_level,
                next_level_exercise, cost / 100);
            add_response(text, "TALK_TRAIN_START", trained);
        }
        add_response_none(_("Eh, never mind."));
    } else if (topic == "TALK_HOW_MUCH_FURTHER") {
        add_response_none(_("Okay, thanks."));
        add_response_done(_("Let's keep moving."));
    }

    if (you.has_trait(trait_DEBUG_MIND_CONTROL) && !p->is_player_ally()) {
        add_response(_("OBEY ME!"), "TALK_MIND_CONTROL");
        add_response_done(_("Bye."));
    }

    if (ret.empty()
        && (iter == json_talk_topics.end()
            || !(iter->second.has_replies() || iter->second.allows_back()))) {
        add_response_done(_("Bye."));
    }
}

static int parse_mod(const dialogue& d, const std::string& attribute, const int factor) {
    player& u = *d.alpha;
    npc& p = *d.beta;
    int modifier = 0;
    if (attribute == "ANGER") {
        modifier = p.op_of_u.anger;
    } else if (attribute == "FEAR") {
        modifier = p.op_of_u.fear;
    } else if (attribute == "TRUST") {
        modifier = p.op_of_u.trust;
    } else if (attribute == "VALUE") {
        modifier = p.op_of_u.value;
    } else if (attribute == "POS_FEAR") {
        modifier = std::max(0, p.op_of_u.fear);
    } else if (attribute == "AGGRESSION") {
        modifier = p.personality.aggression;
    } else if (attribute == "ALTRUISM") {
        modifier = p.personality.altruism;
    } else if (attribute == "BRAVERY") {
        modifier = p.personality.bravery;
    } else if (attribute == "COLLECTOR") {
        modifier = p.personality.collector;
    } else if (attribute == "MISSIONS") {
        modifier = p.assigned_missions_value() / OWED_VAL;
    } else if (attribute == "U_INTIMIDATE") {
        modifier = character_effects::intimidation(u);
    } else if (attribute == "NPC_INTIMIDATE") {
        modifier = character_effects::intimidation(u);
    }
    modifier *= factor;
    return modifier;
}

int talk_trial::calc_chance(const dialogue& d) const {
    player& u = *d.alpha;
    if (u.has_trait(trait_DEBUG_MIND_CONTROL)) { return 100; }
    const social_modifiers& u_mods = u.get_mutation_social_mods();

    npc& p = *d.beta;
    int chance = difficulty;
    switch (type) {
        case NUM_TALK_TRIALS:
            debugmsg("Called calc_chance with invalid talk_trial value %d", type);
            break;
        case TALK_TRIAL_LIE:
            chance += character_effects::talk_skill(u) - character_effects::talk_skill(p)
                    + p.op_of_u.trust * 3;
            chance += u_mods.lie;

            chance += u.bonus_from_enchantments(chance, enchantment_value_id("LIE"));
            break;
        case TALK_TRIAL_PERSUADE:
            chance += character_effects::talk_skill(u) - character_effects::talk_skill(p) / 2
                    + p.op_of_u.trust * 2 + p.op_of_u.value;
            chance += u_mods.persuade;

            chance += u.bonus_from_enchantments(chance, enchantment_value_id("PERSUADE"));
            break;
        case TALK_TRIAL_INTIMIDATE:
            chance += character_effects::intimidation(u) - character_effects::intimidation(p)
                    + p.op_of_u.fear * 2 - p.personality.bravery * 2;
            chance += u_mods.intimidate;

            chance += u.bonus_from_enchantments(chance, enchantment_value_id("INTIMIDATE"));
            break;
        case TALK_TRIAL_NONE:
            chance = 100;
            break;
        case TALK_TRIAL_CONDITION:
            chance = condition(d) ? 100 : 0;
            break;
    }
    for (const auto& this_mod : modifiers) {
        chance += parse_mod(d, this_mod.first, this_mod.second);
    }

    return std::max(0, std::min(100, chance));
}

bool talk_trial::roll(dialogue& d) const {
    player& u = *d.alpha;
    if (type == TALK_TRIAL_NONE || u.has_trait(trait_DEBUG_MIND_CONTROL)) { return true; }
    const int chance = calc_chance(d);
    const bool success = rng(0, 99) < chance;
    if (success) {
        u.practice(skill_speech, (100 - chance) / 10);
    } else {
        u.practice(skill_speech, (100 - chance) / 7);
    }
    return success;
}

int topic_category(const talk_topic& the_topic) {
    const auto& topic = the_topic.id;
    // TODO: ideally, this would be a property of the topic itself.
    // How this works: each category has a set of topics that belong to it, each set is checked
    // for the given topic and if a set contains, the category number is returned.
    static const std::unordered_set<std::string> topic_1 = {
        {"TALK_MISSION_START", "TALK_MISSION_DESCRIBE", "TALK_MISSION_OFFER",
         "TALK_MISSION_ACCEPTED", "TALK_MISSION_REJECTED", "TALK_MISSION_ADVICE",
         "TALK_MISSION_INQUIRE", "TALK_MISSION_SUCCESS", "TALK_MISSION_SUCCESS_LIE",
         "TALK_MISSION_FAILURE", "TALK_MISSION_END", "TALK_MISSION_DESCRIBE_URGENT",
         "TALK_MISSION_LIST", "TALK_MISSION_LIST_ASSIGNED"}};
    if (topic_1.contains(topic)) { return 1; }
    static const std::unordered_set<std::string> topic_2 = {
        {"TALK_SHARE_EQUIPMENT", "TALK_GIVE_EQUIPMENT", "TALK_DENY_EQUIPMENT"}};
    if (topic_2.contains(topic)) { return 2; }
    static const std::unordered_set<std::string> topic_3 = {{
        "TALK_SUGGEST_FOLLOW",
        "TALK_AGREE_FOLLOW",
        "TALK_DENY_FOLLOW",
    }};
    if (topic_3.contains(topic)) { return 3; }
    static const std::unordered_set<std::string> topic_4 = {{
        "TALK_COMBAT_ENGAGEMENT",
    }};
    if (topic_4.contains(topic)) { return 4; }
    static const std::unordered_set<std::string> topic_5 = {{
        "TALK_COMBAT_COMMANDS",
    }};
    if (topic_5.contains(topic)) { return 5; }
    static const std::unordered_set<std::string> topic_6 = {
        {"TALK_TRAIN", "TALK_TRAIN_START", "TALK_TRAIN_FORCE"}};
    if (topic_6.contains(topic)) { return 6; }
    static const std::unordered_set<std::string> topic_7 = {{
        "TALK_MISC_RULES",
    }};
    if (topic_7.contains(topic)) { return 7; }
    static const std::unordered_set<std::string> topic_8 = {{
        "TALK_AIM_RULES",
    }};
    if (topic_8.contains(topic)) { return 8; }
    static const std::unordered_set<std::string> topic_9 = {{
        "TALK_FRIEND",
        "TALK_GIVE_ITEM",
        "TALK_USE_ITEM",
    }};
    if (topic_9.contains(topic)) { return 9; }
    return -1; // Not grouped with other topics
}

namespace {
struct bulk_sale_quote {
    int quantity;
    itype_id currency;
    int payment;
    int credit;
    int currency_value;
};

auto quote_bulk_sale(const Character& seller, const npc& buyer, const itype_id& item_type)
    -> bulk_sale_quote {
    const auto by_charges = item::count_by_charges(item_type);
    const auto quantity = by_charges ? seller.charges_of(item_type) : seller.amount_of(item_type);
    auto* sample = item::spawn_temporary(item_type);
    if (by_charges) { sample->charges = quantity; }
    const auto price = static_cast<int>(sample->price(true) * (by_charges ? 1 : quantity));
    const auto* fac = buyer.get_faction();
    const auto currency = fac ? fac->currency : itype_id::NULL_ID();
    const auto currency_value =
        currency.is_empty() ? 0 : buyer.value(*item::spawn_temporary(currency));
    const auto total = price + buyer.op_of_u.owed;
    const auto payment = currency_value > 0 ? std::max(0, total / currency_value) : 0;
    return {
        .quantity = quantity,
        .currency = currency,
        .payment = payment,
        .credit = total - payment * currency_value,
        .currency_value = currency_value};
}

auto accept_bulk_sale(const dialogue& d) -> void {
    const auto quote = quote_bulk_sale(*d.alpha, *d.beta, d.cur_item);
    if (quote.quantity <= 0 || quote.currency_value <= 0) { return; }
    auto sold =
        item::count_by_charges(d.cur_item)
            ? d.alpha->use_charges(d.cur_item, quote.quantity)
            : d.alpha->use_amount(d.cur_item, quote.quantity);
    for (auto& it : sold) { d.beta->i_add(std::move(it)); }
    for (auto i = 0; i < quote.payment; ++i) { d.alpha->i_add(item::spawn(quote.currency)); }
    d.beta->op_of_u.owed = quote.credit;
}
} // namespace

void parse_tags(
    std::string& phrase, const Character& u, const Character& me, const itype_id& item_type) {
    phrase = SNIPPET.expand(remove_color_tags(phrase));

    size_t fa;
    size_t fb;
    std::string tag;
    do {
        fa = phrase.find('<');
        fb = phrase.find('>');
        int l = fb - fa + 1;
        if (fa != std::string::npos && fb != std::string::npos) {
            tag = phrase.substr(fa, fb - fa + 1);
        } else {
            return;
        }

        if (tag.size() > 12 && tag.substr(0, 11) == "<utalk_var_") {
            std::string u_var = tag.substr(2, tag.size() - 3);
            u_var = "npc" + u_var;
            tag = u_var;
            u_var = u.get_value(u_var);
            if (u_var.empty()) {
                debugmsg("Player talk variable not found.  '%s'  (%d - %d)", tag.c_str(), fa, fb);
                phrase.replace(fa, fb - fa + 1, "????");
            } else {
                phrase.replace(fa, l, u_var);
            }
        } else if (tag.size() > 14 && tag.substr(0, 13) == "<npctalk_var_") {
            std::string npc_var = tag.substr(1, tag.size() - 2);
            tag = npc_var;
            npc_var = me.get_value(npc_var);
            if (npc_var.empty()) {
                debugmsg("NPC talk variable not found.  '%s'  (%d - %d)", tag.c_str(), fa, fb);
                phrase.replace(fa, fb - fa + 1, "????");
            } else {
                phrase.replace(fa, l, npc_var);
            }
        }

        // Special, dynamic tags go here
        else if (tag == "<yrwp>") {
            phrase.replace(fa, l, remove_color_tags(u.primary_weapon().tname()));
        } else if (tag == "<mywp>") {
            if (!me.is_armed()) {
                phrase.replace(fa, l, _("fists"));
            } else {
                phrase.replace(fa, l, remove_color_tags(me.primary_weapon().tname()));
            }
        } else if (tag == "<ammo>") {
            if (!me.primary_weapon().is_gun()) {
                phrase.replace(fa, l, _("BADAMMO"));
            } else {
                phrase.replace(fa, l, me.primary_weapon().ammo_current()->nname(1));
            }
        } else if (tag == "<current_activity>") {
            std::string activity_name;
            const npc* guy = dynamic_cast<const npc*>(&me);
            if (guy->current_activity_id) {
                activity_name = guy->current_activity_id.obj().verb().translated();
            } else {
                activity_name = _("doing this and that");
            }
            phrase.replace(fa, l, activity_name);
        } else if (tag == "<punc>") {
            switch (rng(0, 2)) {
                case 0:
                    phrase.replace(fa, l, pgettext("punctuation", "."));
                    break;
                case 1:
                    phrase.replace(fa, l, pgettext("punctuation", "…"));
                    break;
                case 2:
                    phrase.replace(fa, l, pgettext("punctuation", "!"));
                    break;
            }
        } else if (tag == "<mypronoun>") {
            std::string npcstr = me.male ? pgettext("npc", "He") : pgettext("npc", "She");
            phrase.replace(fa, l, npcstr);
        } else if (tag == "<topic_item>") {
            phrase.replace(fa, l, item::nname(item_type, 2));
        } else if (tag == "<bulk_sale_quote>") {
            const auto quote = quote_bulk_sale(u, *me.as_npc(), item_type);
            //~ %1$d: units sold, %2$s: item name, %3$d: payment, %4$s: currency name
            auto line = string_format(
                _("For your entire stock of %2$s (%1$d), I'll pay you %3$d %4$s."), quote.quantity,
                item::nname(item_type, quote.quantity), quote.payment, item::nname(quote.currency));
            if (quote.credit > 0) {
                //~ %1$d and %2$d form a fraction of one unit of currency (%3$s).
                line +=
                    " "
                    + string_format(
                        _("You'll have %1$d/%2$d of a %3$s left as credit."), quote.credit,
                        quote.currency_value, item::nname(quote.currency));
            }
            phrase.replace(fa, l, line);
        } else if (tag == "<topic_item_price>") {
            item* tmp = item::spawn_temporary(item_type);
            phrase.replace(fa, l, format_money(tmp->price(true)));
        } else if (tag == "<topic_item_my_total_price>") {
            item* tmp = item::spawn_temporary(item_type);
            tmp->charges = me.charges_of(item_type);
            phrase.replace(fa, l, format_money(tmp->price(true)));
        } else if (tag == "<topic_item_your_total_price>") {
            item* tmp = item::spawn_temporary(item_type);
            tmp->charges = u.charges_of(item_type);
            phrase.replace(fa, l, format_money(tmp->price(true)));
        } else if (tag == "<interval>") {
            if (const auto* guy = me.as_npc()) {
                phrase.replace(fa, l, guy->get_restock_interval());
            }
        } else if (!tag.empty()) {
            debugmsg("Bad tag.  '%s' (%d - %d)", tag.c_str(), fa, fb);
            phrase.replace(fa, fb - fa + 1, "????");
        }
    } while (fa != std::string::npos && fb != std::string::npos);
}

void dialogue::add_topic(const std::string& topic_id) { add_topic(talk_topic(topic_id)); }

void dialogue::add_topic(const talk_topic& topic) {
    if (topic.id == "TALK_MISSION_LIST" && beta && beta->chatbin.missions.size() == 1) {
        beta->chatbin.mission_selected = beta->chatbin.missions.front();
        topic_stack.emplace_back("TALK_MISSION_OFFER");
    } else {
        if (topic.id == "TALK_MISSION_INQUIRE" && beta && missions_assigned.size() == 1) {
            beta->chatbin.mission_selected = missions_assigned.front();
        }
        topic_stack.push_back(topic);
    }
}

void dialogue::initialize_navigation(std::optional<size_t> root) {
    navigation_root = root;
    navigation_parents.resize(topic_stack.size());
}

bool dialogue::is_current_mission(const mission* selected) const {
    return !selected
        || std::ranges::find(beta->chatbin.missions, selected) != beta->chatbin.missions.end()
        || std::ranges::find_if(beta->chatbin.missions_assigned, [&](const mission* assigned) {
               return assigned == selected && assigned->get_assigned_player_id() == alpha->getID();
           }) != beta->chatbin.missions_assigned.end();
}

std::optional<dialogue_parent_context> dialogue::parent_context() const {
    if (topic_stack.empty() || navigation_parents.size() != topic_stack.size()) {
        return std::nullopt;
    }
    const auto index = topic_stack.size() - 1;
    if (topic_category(topic_stack.back()) != -1
        || (index != navigation_root && !navigation_parents[index])
        || !is_current_mission(beta->chatbin.mission_selected)) {
        return std::nullopt;
    }
    return dialogue_parent_context{cur_item, reason, beta->chatbin.mission_selected};
}

void dialogue::transition_to(
    const talk_topic& next, std::optional<dialogue_parent_context> parent) {
    if (next.id == "TALK_NONE") {
        const int category = topic_category(topic_stack.back());
        do {
            topic_stack.pop_back();
        } while (
            !topic_stack.empty() && category != -1
            && topic_category(topic_stack.back()) == category);
        navigation_parents.resize(topic_stack.size());
        if (navigation_root && *navigation_root >= topic_stack.size()) { navigation_root.reset(); }
    }
    if (next.id == "TALK_DONE" || topic_stack.empty()) {
        done = true;
    } else if (next.id == topic_stack.back().id) {
        topic_stack.back() = next;
    } else if (next.id != "TALK_NONE") {
        add_topic(next);
        const bool normal_entry = topic_stack.back().id == next.id && topic_category(next) == -1;
        navigation_parents.push_back(normal_entry ? std::move(parent) : std::nullopt);
    }
}

bool dialogue::can_go_back() const {
    if (topic_stack.size() < 2 || navigation_parents.size() != topic_stack.size()) { return false; }
    const auto topic = json_talk_topics.find(topic_stack.back().id);
    const auto& parent = navigation_parents.back();
    return parent && topic != json_talk_topics.end() && topic->second.allows_back()
        && parent->selected_mission == beta->chatbin.mission_selected
        && is_current_mission(parent->selected_mission);
}

bool dialogue::resume_parent() {
    if (!can_go_back()) { return false; }
    const auto& parent = *navigation_parents.back();
    cur_item = parent.item_type;
    reason = parent.reason;
    topic_stack.pop_back();
    navigation_parents.pop_back();
    return true;
}

bool dialogue::has_discussed(const talk_response& response) const {
    return response.reply && !topic_stack.empty()
        && discussed.contains({topic_stack.back().id, cur_item, response.reply});
}

std::optional<dialogue_result> dialogue::navigation_for_key(int key) const {
    if (key == KEY_ESCAPE) { return dialogue_result{dialogue_action::leave}; }
    if (key == KEY_BACKSPACE && can_go_back()) { return dialogue_result{dialogue_action::back}; }
    return std::nullopt;
}

talk_data talk_response::create_option_line(const dialogue& d, const char letter) {
    std::string ftext;
    text = (truefalse_condition(d) ? truetext : falsetext).translated();
    // dialogue w/ a % chance to work
    if (trial.type == TALK_TRIAL_NONE || trial.type == TALK_TRIAL_CONDITION) {
        // regular dialogue
        //~ %1$s is translated response text
        ftext = string_format(pgettext("talk option", "%1$s"), text);
    } else {
        // dialogue w/ a % chance to work
        //~ %1$s is translated trial type, %2$d is a number, and %3$s is the translated response
        // text
        ftext = string_format(
            pgettext("talk option", "[%1$s %2$d%%] %3$s"), trial.name(), trial.calc_chance(d),
            text);
    }
    parse_tags(ftext, *d.alpha, *d.beta, reply ? d.cur_item : success.next_topic.item_type);

    return {letter, c_white, ftext};
}

std::set<dialogue_consequence> talk_response::get_consequences(const dialogue& d) const {
    int chance = trial.calc_chance(d);
    if (chance >= 100) {
        return {success.get_consequence(d)};
    } else if (chance <= 0) {
        return {failure.get_consequence(d)};
    }

    return {{success.get_consequence(d), failure.get_consequence(d)}};
}

dialogue_consequence talk_effect_t::get_consequence(const dialogue& d) const {
    if (d.beta->op_of_u.anger + opinion.anger >= d.beta->hostile_anger_level()) {
        return dialogue_consequence::hostile;
    }
    return guaranteed_consequence;
}

static void append_inspection_line(std::string& section, const std::string& line) {
    if (!section.empty()) { section += '\n'; }
    section += line;
}

npc_inspection::assessment npc_inspection::assess(const Character& observer, const npc& subject) {
    ///\EFFECT_PER affects whether player can size up NPCs
    ///\EFFECT_INT slightly affects whether player can size up NPCs
    int ability = observer.per_cur * 3 + observer.int_cur;
    if (ability > 10) { ability = subject.is_ally(observer) ? 100 : std::min(ability, 100); }

    assessment result;
    const auto range = [&](int stat, int minimum, int uncertainty, const char* label) {
        std::string value = _("Unknown");
        if (ability >= minimum) {
            const int step = uncertainty / ability;
            const int lower = stat / step * step;
            value = string_format(_("%d - %d"), lower, lower + step);
        }
        //~ %1$s: attribute name, %2$s: estimated range or Unknown
        append_inspection_line(result.attributes, string_format(_("%1$s: %2$s"), label, value));
    };
    range(subject.str_max, 11, 100, _("Strength"));
    range(subject.dex_max, 40, 160, _("Dexterity"));
    range(subject.int_max, 50, 200, _("Intelligence"));
    range(subject.per_max, 60, 240, _("Perception"));

    if (ability <= 10) { return result; }
    const bool fatigue_visible = ability >= 100 - subject.get_fatigue() / 10;
    if (!fatigue_visible && ability < 100) { return result; }
    const auto rates = subject.calc_needs_rates();
    if (fatigue_visible) {
        auto fatigue = subject.get_fatigue_description().first;
        if (fatigue.empty()) {
            fatigue = _("Not tired");
            if (ability >= 100 && rates.fatigue > 0) {
                const auto sleep_at =
                    5_minutes * (fatigue_levels::tired - subject.get_fatigue()) / rates.fatigue;
                fatigue = string_format(
                    _("Not tired. Will need sleep in %s"), to_string_approx(sleep_at));
            }
        }
        append_inspection_line(result.condition, fatigue);
    }
    if (ability < 100) { return result; }
    if (subject.get_thirst() >= thirst_levels::thirsty) {
        append_inspection_line(result.condition, _("Thirsty"));
    } else if (rates.thirst > 0) {
        const auto thirst_at =
            5_minutes * (thirst_levels::thirsty - subject.get_thirst()) / rates.thirst;
        if (thirst_at > 1_hours) {
            append_inspection_line(
                result.condition,
                string_format(_("Will need water in %s"), to_string_approx(thirst_at)));
        }
    }
    const int deficit = subject.max_stored_kcal() - subject.get_stored_kcal();
    if (deficit >= 500) {
        append_inspection_line(result.condition, _("Hungry"));
    } else if (subject.bmr() > 0) {
        const auto hunger_at = 5_minutes * (500 - deficit) / subject.bmr();
        if (hunger_at > 1_hours) {
            append_inspection_line(
                result.condition,
                string_format(_("Will need food in %s"), to_string_approx(hunger_at)));
        }
    }
    return result;
}

static void inspect_npc(const Character& observer, const npc& subject, const std::string& title) {
    sectioned_summary::page page{.context = "NPC_INSPECTION", .title = title};
    std::string appearance = subject.male ? _("Male") : _("Female");
    const auto traits = subject.visible_mutations(0);
    if (!traits.empty()) { append_inspection_line(appearance, traits); }
    page.sections.push_back({_("Relationship"), subject.opinion_text(), true});
    page.sections.push_back({_("Appearance"), appearance});
    const auto assessment = npc_inspection::assess(observer, subject);
    page.sections.push_back({_("Estimated attributes"), assessment.attributes});
    std::string equipment;
    if (subject.is_armed()) {
        equipment = string_format(_("Wielding: %s"), subject.primary_weapon().tname());
    }
    if (!subject.worn.empty()) {
        append_inspection_line(equipment, _("Wearing:"));
        for (const item* worn : subject.worn) {
            append_inspection_line(equipment, "  " + worn->tname());
        }
    }
    page.sections.push_back({_("Equipment"), equipment});
    page.sections.push_back({_("Condition"), assessment.condition});
#if defined(TILES)
    if (character_preview_window::existing_available()) {
        page.draw_preview = [&](const menu_style::menu_region& bounds) {
            character_preview_window::display_existing(subject, bounds);
        };
    }
#endif
    page.compact = true;
    sectioned_summary::run(page);
}

static auto dialogue_speaker(const npc& subject) -> std::string {
    if (subject.uses_remote_dialogue()) { return subject.name; }
    // The generated display name includes the authored suffix, even on NPCs loaded from a save.
    const auto separator = string_format(pgettext("npc name", "%1$s, %2$s"), "", "");
    return separator.empty() ? subject.name : subject.name.substr(0, subject.name.find(separator));
}

static auto dialogue_title(const npc& subject) -> std::string {
    if (subject.uses_remote_dialogue() || dialogue_speaker(subject) != subject.name
        || subject.myclass.is_null() || !subject.myclass.is_valid()) {
        return subject.name;
    }
    return string_format(
        pgettext("npc name", "%1$s, %2$s"), subject.name, subject.myclass->get_name());
}

static void append_npc_line(
    dialogue_window& window, const dialogue& d, std::string challenge, const itype_id& item_type) {
    if (challenge.empty()) { return; }

    const char marker = challenge.front();
    parse_tags(challenge, *d.alpha, *d.beta, item_type);
    if (challenge.empty()) { return; }
    if (marker == '*' || marker == '&') { challenge.erase(0, 1); }
    const auto speaker = dialogue_speaker(*d.beta);
    if (marker == '*') {
        challenge = string_format(pgettext("npc does something", "%s %s"), speaker, challenge);
    } else {
        capitalize_letter(challenge);
    }
    const bool narrative = marker == '*' || marker == '&';
    window.add_to_history(
        {narrative ? dialogue_message_type::narrative : dialogue_message_type::npc,
         narrative ? std::string{} : speaker, std::move(challenge)});
}

void dialogue::prepare_responses(dialogue_window& window, const talk_topic& topic, bool entering) {
    if (entering) {
        const auto opening = dynamic_line(topic);
        gen_responses(topic);
        append_npc_line(window, *this, opening, topic.item_type);
        apply_speaker_effects(topic);
    } else {
        const auto selected = beta->chatbin.mission_selected;
        if (!is_current_mission(selected)) { beta->chatbin.mission_selected = nullptr; }
        gen_responses(topic);
    }
}

dialogue_result dialogue::opt(dialogue_window& d_win) {
    std::vector<talk_data> response_lines;
    constexpr std::string_view shortcuts = "abcdefghijklmnopqrstuvwxyz";
    for (size_t i = 0; i < responses.size(); i++) {
        response_lines.push_back(
            responses[i].create_option_line(*this, i < shortcuts.size() ? shortcuts[i] : '\0'));
    }
    auto selected_response = size_t{0};
    const auto title = dialogue_title(*beta);
    const bool back_available = can_go_back();
    const auto* preview = beta->uses_remote_dialogue() ? nullptr : beta;

    input_context ctxt("DIALOGUE_CHOOSE_RESPONSE");
    ctxt.register_updown();
    ctxt.register_action("CONFIRM");
    ctxt.register_action("QUIT");
    if (back_available) {
        ctxt.register_action("DIALOGUE_BACK", to_translation("Previous branch"));
    }
    if (preview) { ctxt.register_action("INSPECT_NPC", to_translation("Inspect NPC")); }
    ctxt.register_action("PAGE_UP", to_translation("Previous response page"));
    ctxt.register_action("PAGE_DOWN", to_translation("Next response page"));
    ctxt.register_action("SCROLL_UP", to_translation("Older dialogue"));
    ctxt.register_action("SCROLL_DOWN", to_translation("Newer dialogue"));
    ctxt.register_action("ANY_INPUT");
    ctxt.register_action("HELP_KEYBINDINGS");
#if defined(__ANDROID__)
    for (const auto& response : response_lines) {
        if (response.letter) { ctxt.register_manual_key(response.letter); }
    }
#endif

    d_win.reset_response_scroll();
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) { d_win.resize_dialogue(ui); });
    ui.mark_resize();

    ui.on_redraw([&](const ui_adaptor&) {
        d_win.display_responses(
            response_lines, selected_response, back_available, ctxt, title, preview);
    });

    const auto response_count = responses.size();
#if defined(CATA_BROWSER_GAMEPLAY)
    const auto harness = browser_gameplay::enabled();
    std::vector<std::string> response_text;
    if (harness) {
        for (const auto& response : response_lines) { response_text.push_back(response.text); }
    }
#endif
    while (true) {
        ui_manager::redraw();
#if defined(CATA_BROWSER_GAMEPLAY)
        if (harness) { browser_gameplay::dialogue(topic_stack.back().id, response_text); }
        const auto action = harness ? ctxt.handle_input(100) : ctxt.handle_input();
        if (harness && action == "TIMEOUT") { continue; }
#else
        const auto action = ctxt.handle_input();
#endif
        const auto& event = ctxt.get_raw_input();
        auto chosen = response_count;
        if (event.type == input_event_t::keyboard) {
            const auto key = event.get_first_input();
            if (const auto nav = navigation_for_key(key)) { return *nav; }
            // Authored shortcuts take precedence over movement or cancellation rebindings.
            if (key >= 'a' && key <= 'z') { chosen = shortcuts.find(static_cast<char>(key)); }
        }
        if (chosen >= response_count) {
            if (action == "QUIT") { return {dialogue_action::leave}; }
            if (action == "DIALOGUE_BACK") { return {dialogue_action::back}; }
            if (action == "INSPECT_NPC" && preview) {
                inspect_npc(*alpha, *preview, title);
            } else if (action == "SCROLL_UP" || action == "SCROLL_DOWN") {
                d_win.scroll_history(action == "SCROLL_UP" ? 1 : -1);
            } else if (action == "PAGE_UP" || action == "PAGE_DOWN") {
                selected_response =
                    d_win.scroll_responses(action == "PAGE_DOWN" ? 1 : -1, selected_response);
            } else if (response_count > 0 && action == "UP") {
                selected_response =
                    selected_response > 0 ? selected_response - 1 : response_count - 1;
            } else if (response_count > 0 && action == "DOWN") {
                selected_response = (selected_response + 1) % response_count;
            } else if (action == "CONFIRM") {
                chosen = selected_response;
            }
        }
        if (chosen >= response_count) { continue; }
        const auto consequences = responses[chosen].get_consequences(*this);
        if (consequences.contains(dialogue_consequence::hostile)) {
            if (!query_yn(_("You may be attacked!  Proceed?"))) { continue; }
        } else if (consequences.contains(dialogue_consequence::helpless)) {
            if (!query_yn(_("You'll be helpless!  Proceed?"))) { continue; }
        }
        return select_response(d_win, topic_stack.back(), chosen, response_lines[chosen].text);
    }
}

dialogue_result dialogue::select_response(
    dialogue_window& window, const talk_topic& topic, size_t index,
    const std::string& display_text) {
    const talk_response chosen = responses.at(index);
    window.add_to_history({dialogue_message_type::player, _("You"), display_text});

    if (!chosen.reply && chosen.mission_selected != nullptr) {
        beta->chatbin.mission_selected = chosen.mission_selected;
    }

    // We can't set both skill and style or training will bug out
    // TODO: Allow setting both skill and style
    if (!chosen.reply && chosen.skill) {
        beta->chatbin.skill = chosen.skill;
        beta->chatbin.style = matype_id::NULL_ID();
        beta->chatbin.dialogue_spell = spell_id();
    } else if (!chosen.reply && chosen.style) {
        beta->chatbin.style = chosen.style;
        beta->chatbin.skill = skill_id::NULL_ID();
        beta->chatbin.dialogue_spell = spell_id();
    } else if (!chosen.reply && chosen.dialogue_spell != spell_id()) {
        beta->chatbin.style = matype_id::NULL_ID();
        beta->chatbin.skill = skill_id::NULL_ID();
        beta->chatbin.dialogue_spell = chosen.dialogue_spell;
    }
    const bool success = chosen.trial.roll(*this);
    const auto& effects = success ? chosen.success : chosen.failure;
    const auto next = effects.apply(*this);
    if (next.id == "TALK_MISSION_ACCEPTED" && beta->chatbin.mission_selected
        && !beta->chatbin.mission_selected->is_assigned()) {
        append_npc_line(window, *this,
                        _("I can't confirm the location right now. Ask me again later."), cur_item);
        return {dialogue_action::stay, topic, true};
    }
    if (done || (next.id == "TALK_DONE" && beta->turned_hostile())
        || (chosen.reply && (beta->is_enemy() || next.id == "TALK_DONE"))) {
        return {dialogue_action::forced_end, talk_topic("TALK_DONE"), true};
    }
    if (chosen.reply) {
        const auto saved_reason = reason;
        auto line = (*chosen.reply)(*this);
        reason = saved_reason;
        append_npc_line(window, *this, std::move(line), cur_item);
        discussed.emplace(topic.id, cur_item, chosen.reply);
        return {dialogue_action::stay, topic, true};
    }
    return {dialogue_action::transition, next, true};
}

talk_trial::talk_trial(const JsonObject& jo) {
    static const std::unordered_map<std::string, talk_trial_type> types_map = {{
#define WRAP(value) {#value, TALK_TRIAL_##value}
        WRAP(NONE), WRAP(LIE), WRAP(PERSUADE), WRAP(INTIMIDATE), WRAP(CONDITION)
#undef WRAP
    }};
    const auto iter = types_map.find(jo.get_string("type", "NONE"));
    if (iter == types_map.end()) { jo.throw_error("invalid talk trial type", "type"); }
    type = iter->second;
    if (!(type == TALK_TRIAL_NONE || type == TALK_TRIAL_CONDITION)) {
        difficulty = jo.get_int("difficulty");
    }

    read_condition<dialogue>(jo, "condition", condition, false);

    if (jo.has_member("mod")) {
        for (JsonArray jmod : jo.get_array("mod")) {
            trial_mod this_modifier;
            this_modifier.first = jmod.next_string();
            this_modifier.second = jmod.next_int();
            modifiers.push_back(this_modifier);
        }
    }
}

static talk_topic load_inline_topic(const JsonObject& jo) {
    const std::string id = jo.get_string("id");
    json_talk_topics[id].load(jo);
    return talk_topic(id);
}

talk_effect_fun_t::talk_effect_fun_t(talkfunction_ptr ptr) {
    function = [ptr](const dialogue& d) {
        npc& p = *d.beta;
        ptr(p);
    };
}

talk_effect_fun_t::talk_effect_fun_t(const std::function<void(npc& p)>& ptr) {
    function = [ptr](const dialogue& d) {
        npc& p = *d.beta;
        ptr(p);
    };
}

talk_effect_fun_t::talk_effect_fun_t(const std::function<void(const dialogue& d)>& fun) {
    function = [fun](const dialogue& d) { fun(d); };
}

// TODO: Remove after effect permanence change
#include "effect.h"
void talk_effect_fun_t::set_add_effect(
    const JsonObject& jo, const std::string& member, bool is_npc) {
    efftype_id new_effect(jo.get_string(member));
    time_duration duration = 1_turns;
    bool permanent = false;
    if (jo.has_string("duration")) {
        const std::string dur_string = jo.get_string("duration");
        if (dur_string == "PERMANENT") {
            permanent = true;
            if (json_report_strict) {
                // This is immensely ugly, we need json.just_warn_with_context
                try {
                    jo.throw_error(
                        "Effect permanence has been moved to effect_type.  Set permanence there.",
                        "duration");
                } catch (const JsonError& e) { debugmsg("\n%s", e.what()); }
            }
        } else if (!dur_string.empty() && std::stoi(dur_string) > 0) {
            duration = time_duration::from_turns(std::stoi(dur_string));
        }
    } else {
        duration = time_duration::from_turns(jo.get_int("duration", 1));
    }
    function = [is_npc, new_effect, duration, permanent](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }
        actor->add_effect(new_effect, duration);
        if (permanent) { actor->get_effect(new_effect).set_permanent(); }
    };
}

void talk_effect_fun_t::set_remove_effect(
    const JsonObject& jo, const std::string& member, bool is_npc) {
    std::string old_effect = jo.get_string(member);
    function = [is_npc, old_effect](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }
        actor->remove_effect(efftype_id(old_effect));
    };
}

void talk_effect_fun_t::set_add_trait(
    const JsonObject& jo, const std::string& member, bool is_npc) {
    std::string new_trait = jo.get_string(member);
    function = [is_npc, new_trait](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }
        actor->set_mutation(trait_id(new_trait));
    };
}

void talk_effect_fun_t::set_remove_trait(
    const JsonObject& jo, const std::string& member, bool is_npc) {
    std::string old_trait = jo.get_string(member);
    function = [is_npc, old_trait](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }
        actor->unset_mutation(trait_id(old_trait));
    };
}

void talk_effect_fun_t::set_assign_mission(const JsonObject& jo, const std::string& member) {
    std::string mission_name = jo.get_string(member);
    function = [mission_name](const dialogue&) {
        avatar& player_character = get_avatar();

        const mission_type_id& mission_type = mission_type_id(mission_name);
        mission* new_mission = mission::reserve_new(mission_type, character_id());
        new_mission->assign(player_character);
    };
}

void talk_effect_fun_t::set_finish_mission(const JsonObject& jo, const std::string& member) {
    std::string mission_name = jo.get_string(member);
    bool success = jo.get_bool("success");
    function = [mission_name, success](const dialogue&) {
        avatar& player_character = get_avatar();

        const mission_type_id& mission_type = mission_type_id(mission_name);
        std::vector<mission*> missions = player_character.get_active_missions();
        for (mission* mission : missions) {
            if (mission->mission_id() == mission_type) {
                if (success) {
                    mission->wrap_up();
                } else {
                    mission->fail();
                }
                break;
            }
        }
    };
}

void talk_effect_fun_t::set_add_var(const JsonObject& jo, const std::string& member, bool is_npc) {
    const std::string var_name = get_talk_varname(jo, member);
    const std::string& value = jo.get_string("value");
    function = [is_npc, var_name, value](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }
        actor->set_value(var_name, value);
    };
}

void talk_effect_fun_t::set_mission_var(const JsonObject& jo) {
    const auto key = jo.get_string("set_mission_var");
    const auto value = jo.get_string("value");
    if (key.empty()) { jo.throw_error("Mission variable key cannot be empty", "set_mission_var"); }
    function = [key, value](const dialogue& d) {
        auto* job = mission::for_dialogue(d.alpha, d.beta, d.mission_context);
        if (!job || (!d.mission_context && !job->in_progress())) {
            debugmsg("set_mission_var requires an assigned mission in the dialogue context");
            return;
        }
        job->set_variable(key, value);
    };
}

void talk_effect_fun_t::set_mission_interaction(const JsonObject& jo) {
    const auto interaction = jo.get_object("mission_interaction");
    const auto target = interaction.get_string("target");
    const auto action = interaction.get_string("action");
    if (target.empty() || action.empty()) {
        interaction.throw_error("Mission interaction requires a nonempty target and action");
    }
    function = [target, action](const dialogue& d) {
        auto& player = get_avatar();
        if (d.alpha != &player || !d.beta || d.mission_context) { return; }
        for (auto* job : player.get_active_missions()) {
            job->notify_interaction(*d.beta, target, action);
        }
    };
}

void talk_effect_fun_t::set_mission_delivery(const JsonObject& jo) {
    const auto objective = jo.get_string("mission_deliver");
    if (objective.empty()) {
        jo.throw_error("Delivery objective ID cannot be empty", "mission_deliver");
    }
    function = [objective](const dialogue& d) {
        auto& player = get_avatar();
        if (d.alpha == &player && d.beta && !d.mission_context) {
            for (auto* job : player.get_active_missions()) {
                if (job->deliver_to(*d.beta, objective)) { return; }
            }
        }
        add_msg(m_info, _("You have no matching delivery to hand over."));
    };
}

void talk_effect_fun_t::set_remove_var(
    const JsonObject& jo, const std::string& member, bool is_npc) {
    const std::string var_name = get_talk_varname(jo, member, false);
    function = [is_npc, var_name](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }
        actor->remove_value(var_name);
    };
}

void talk_effect_fun_t::set_adjust_var(
    const JsonObject& jo, const std::string& member, bool is_npc) {
    const std::string var_name = get_talk_varname(jo, member, false);
    const int value = jo.get_int("adjustment");
    function = [is_npc, var_name, value](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }

        int adjusted_value = value;

        const std::string& var = actor->get_value(var_name);
        if (!var.empty()) { adjusted_value += std::stoi(var); }

        actor->set_value(var_name, std::to_string(adjusted_value));
    };
}

static void item_transfer_notice(const std::string& text) {
#if defined(CATA_BROWSER_GAMEPLAY)
    if (browser_gameplay::mission_setup_active()) {
        add_msg(text);
        return;
    }
#endif
    popup(text);
}

void talk_effect_fun_t::set_u_buy_item(
    const itype_id& item_name, int cost, int count, const std::string& container_name) {
    function = [item_name, cost, count, container_name](const dialogue& d) {
        npc& p = *d.beta;
        player& u = *d.alpha;
        if (!npc_trading::pay_npc(p, cost)) {
            popup(_("You can't afford it!"));
            return;
        }
        if (container_name.empty()) {
            detached_ptr<item> new_item = item::spawn(item_name, calendar::turn);
            item& obj = *new_item;
            if (new_item->count_by_charges()) {
                new_item->mod_charges(count - 1);
                u.i_add(std::move(new_item));
            } else {
                for (int i_cnt = 0; i_cnt < count; i_cnt++) { u.i_add(item::spawn(*new_item)); }
            }
            if (count == 1) {
                //~ %1%s is the NPC name, %2$s is an item
                item_transfer_notice(
                    string_format(_("%1$s gives you a %2$s."), p.name, obj.tname()));
            } else {
                //~ %1%s is the NPC name, %2$d is a number of items, %3$s are items
                item_transfer_notice(
                    string_format(_("%1$s gives you %2$d %3$s."), p.name, count, obj.tname()));
            }
        } else {
            detached_ptr<item> container = item::spawn(container_name, calendar::turn);
            container->put_in(item::spawn(item_name, calendar::turn, count));
            //~ %1%s is the NPC name, %2$s is an item
            item_transfer_notice(
                string_format(_("%1$s gives you a %2$s."), p.name, container->tname()));
            u.i_add(std::move(container));
        }
    };

    // Update structure used by mission descriptions.
    if (cost <= 0) { likely_rewards.emplace_back(count, item_name); }
}

void talk_effect_fun_t::set_u_sell_item(const itype_id& item_name, int cost, int count) {
    function = [item_name, cost, count](const dialogue& d) {
        npc& p = *d.beta;
        player& u = *d.alpha;
        if (item::count_by_charges(item_name) && u.has_charges(item_name, count)) {
            for (detached_ptr<item>& it : u.use_charges(item_name, count)) {
                p.i_add(std::move(it));
            }
        } else if (u.has_amount(item_name, count)) {
            for (detached_ptr<item>& it : u.use_amount(item_name, count)) {
                p.i_add(std::move(it));
            }
        } else {
            //~ %1$s is a translated item name
            popup(_("You don't have a %1$s!"), item::nname(item_name));
            return;
        }
        if (count == 1) {
            //~ %1%s is the NPC name, %2$s is an item
            item_transfer_notice(
                string_format(_("You give %1$s a %2$s."), p.name, item::nname(item_name)));
        } else {
            //~ %1%s is the NPC name, %2$d is a number of items, %3$s are items
            item_transfer_notice(string_format(
                _("You give %1$s %2$d %3$s."), p.name, count, item::nname(item_name, count)));
        }
        p.op_of_u.owed += cost;
    };
}

void talk_effect_fun_t::set_consume_item(
    const JsonObject& jo, const std::string& member, int count, bool is_npc) {
    itype_id item_name;
    jo.read(member, item_name, true);
    function = [is_npc, item_name, count](const dialogue& d) {
        // this is stupid, but I couldn't get the assignment to work
        const auto consume_item = [&](player& p, const itype_id& item_name, int count) {
            if (p.has_charges(item_name, count)) {
                p.use_charges(item_name, count);
            } else if (p.has_amount(item_name, count)) {
                p.use_amount(item_name, count);
            } else {
                item* old_item = item::spawn_temporary(item_name);
                //~ %1%s is the "You" or the NPC name, %2$s are a translated item name
                popup(_("%1$s doesn't have a %2$s!"), p.disp_name(), old_item->tname());
            }
        };
        if (is_npc) {
            consume_item(*d.beta, item_name, count);
        } else {
            consume_item(*d.alpha, item_name, count);
        }
    };
}

void talk_effect_fun_t::set_remove_item_with(
    const JsonObject& jo, const std::string& member, bool is_npc) {
    const std::string& item_name = jo.get_string(member);
    function = [is_npc, item_name](const dialogue& d) {
        player* actor = d.alpha;
        if (is_npc) { actor = dynamic_cast<player*>(d.beta); }
        itype_id item_id = itype_id(item_name);
        actor->remove_items_with([item_id](detached_ptr<item>&& it) {
            if (it->typeId() == item_id) {
                detached_ptr<item> del = std::move(it); // This acts as a delete
            }
            return VisitResponse::SKIP;
        });
    };
}

void talk_effect_fun_t::set_u_spend_ecash(int amount) {
    function = [amount](const dialogue& d) { d.alpha->cash -= amount; };
}

void talk_effect_fun_t::set_npc_change_faction(const std::string& faction_name) {
    function = [faction_name](const dialogue& d) {
        npc& p = *d.beta;
        p.set_fac(faction_id(faction_name));
    };
}

void talk_effect_fun_t::set_npc_change_class(const std::string& class_name) {
    function = [class_name](const dialogue& d) {
        npc& p = *d.beta;
        p.myclass = npc_class_id(class_name);
    };
}

void talk_effect_fun_t::set_change_faction_rep(int rep_change) {
    function = [rep_change](const dialogue& d) {
        npc& p = *d.beta;
        if (p.get_faction()->id != faction_id("no_faction")) {
            p.get_faction()->likes_u += rep_change;
            p.get_faction()->respects_u += rep_change;
        }
    };
}

void talk_effect_fun_t::set_add_debt(const std::vector<trial_mod>& debt_modifiers) {
    function = [debt_modifiers](const dialogue& d) {
        int debt = 0;
        for (const trial_mod& this_mod : debt_modifiers) {
            if (this_mod.first == "TOTAL") {
                debt *= this_mod.second;
            } else {
                debt += parse_mod(d, this_mod.first, this_mod.second);
            }
        }
        d.beta->op_of_u += npc_opinion(0, 0, 0, 0, debt);
    };
}

void talk_effect_fun_t::set_toggle_npc_rule(const std::string& rule) {
    function = [rule](const dialogue& d) {
        auto toggle = ally_rule_strs.find(rule);
        if (toggle == ally_rule_strs.end()) { return; }
        d.beta->rules.toggle_flag(toggle->second.rule);
        d.beta->wield_better_weapon();
    };
}

void talk_effect_fun_t::set_set_npc_rule(const std::string& rule) {
    function = [rule](const dialogue& d) {
        auto flag = ally_rule_strs.find(rule);
        if (flag == ally_rule_strs.end()) { return; }
        d.beta->rules.set_flag(flag->second.rule);
        d.beta->wield_better_weapon();
    };
}

void talk_effect_fun_t::set_clear_npc_rule(const std::string& rule) {
    function = [rule](const dialogue& d) {
        auto flag = ally_rule_strs.find(rule);
        if (flag == ally_rule_strs.end()) { return; }
        d.beta->rules.clear_flag(flag->second.rule);
        d.beta->wield_better_weapon();
    };
}

void talk_effect_fun_t::set_npc_engagement_rule(const std::string& setting) {
    function = [setting](const dialogue& d) {
        auto rule = combat_engagement_strs.find(setting);
        if (rule != combat_engagement_strs.end()) {
            d.beta->rules.engagement = rule->second;
            d.beta->invalidate_range_cache();
        }
    };
}

void talk_effect_fun_t::set_npc_aim_rule(const std::string& setting) {
    function = [setting](const dialogue& d) {
        auto rule = aim_rule_strs.find(setting);
        if (rule != aim_rule_strs.end()) {
            d.beta->rules.aim = rule->second;
            d.beta->invalidate_range_cache();
        }
    };
}

void talk_effect_fun_t::set_npc_cbm_reserve_rule(const std::string& setting) {
    function = [setting](const dialogue& d) {
        auto rule = cbm_reserve_strs.find(setting);
        if (rule != cbm_reserve_strs.end()) { d.beta->rules.cbm_reserve = rule->second; }
    };
}

void talk_effect_fun_t::set_npc_cbm_recharge_rule(const std::string& setting) {
    function = [setting](const dialogue& d) {
        auto rule = cbm_recharge_strs.find(setting);
        if (rule != cbm_recharge_strs.end()) { d.beta->rules.cbm_recharge = rule->second; }
    };
}

void talk_effect_fun_t::set_mapgen_update(const JsonObject& jo, const std::string& member) {
    if (jo.has_object(member)) {
        const auto recovery = jo.get_object(member);
        const auto mission_id = mission_type_id(recovery.get_string("mission"));
        const auto item_id = itype_id(recovery.get_string("unless_item_present"));
        bool defer = false;
        auto update = add_mapgen_update_func(recovery, defer, false);
        if (defer || !update) { jo.throw_error("Cannot load mission item recovery", member); }
        function = [mission_id, item_id, update = std::move(update)](const dialogue&) {
            for (mission* job : get_avatar().get_active_missions()) {
                if (job->get_type().id != mission_id) { continue; }
                if (!mission_util::recover_item(*job, item_id, update)) {
                    add_msg(m_bad, _("The search site couldn't be prepared. Try again later."));
                }
                return;
            }
        };
        return;
    }
    mission_target_params target_params = mission_util::parse_mission_om_target(jo);
    std::vector<std::string> update_ids;

    if (jo.has_string(member)) {
        update_ids.emplace_back(jo.get_string(member));
    } else if (jo.has_array(member)) {
        for (const std::string line : jo.get_array(member)) { update_ids.emplace_back(line); }
    }

    talk_effect_fun_t success;
    if (jo.has_object("on_success")) {
        if (!jo.has_string(member)) {
            jo.throw_error("on_success requires a single map update", member);
        }
        success.set_add_var(jo.get_object("on_success"), "u_add_var");
    }
    function = [target_params, update_ids, success](const dialogue& d) {
        mission_target_params update_params = target_params;
        update_params.guy = d.beta;
        const tripoint_abs_omt omt_pos = mission_util::get_om_terrain_pos(update_params);
        for (const std::string& mapgen_update_id : update_ids) {
            if (omt_pos != overmap::invalid_tripoint
                && run_mapgen_update_func(
                    mapgen_update_id, omt_pos, d.beta->chatbin.mission_selected)) {
                success(d);
            }
        }
    };
}

void talk_effect_fun_t::set_bulk_trade_accept(bool is_trade, bool is_npc) {
    function = [is_trade, is_npc](const dialogue& d) {
        player* seller = d.alpha;
        player* buyer = dynamic_cast<player*>(d.beta);
        if (is_npc) {
            seller = dynamic_cast<player*>(d.beta);
            buyer = d.alpha;
        }
        int seller_has = seller->charges_of(d.cur_item);
        // TODO!: check this, I don't think we should be spawning here, just moving
        detached_ptr<item> tmp = item::spawn(d.cur_item);
        tmp->charges = seller_has;
        if (is_trade) {
            int price = tmp->price(true) * (is_npc ? -1 : 1) + d.beta->op_of_u.owed;
            if (d.beta->get_faction() && !d.beta->get_faction()->currency.is_empty()) {
                const itype_id& pay_in = d.beta->get_faction()->currency;
                item* pay = item::spawn_temporary(pay_in);
                if (d.beta->value(*pay) > 0) {
                    int required = price / d.beta->value(*pay);
                    int buyer_has = required;
                    if (is_npc) {
                        buyer_has = std::min(buyer_has, buyer->charges_of(pay_in));
                        buyer->use_charges(pay_in, buyer_has);
                    } else {
                        if (buyer_has == 1) {
                            //~ %1%s is the NPC name, %2$s is an item
                            popup(_("%1$s gives you a %2$s."), d.beta->disp_name(), pay->tname());
                        } else if (buyer_has > 1) {
                            //~ %1%s is the NPC name, %2$d is a number of items, %3$s are items
                            popup(_("%1$s gives you %2$d %3$s."), d.beta->disp_name(), buyer_has,
                                  pay->tname());
                        }
                    }
                    for (int i = 0; i < buyer_has; i++) {
                        seller->i_add(item::spawn(*pay));
                        price -= d.beta->value(*pay);
                    }
                }
                d.beta->op_of_u.owed = price;
            }
        }
        seller->use_charges(d.cur_item, seller_has);
        buyer->i_add(std::move(tmp));
    };
}

void talk_effect_fun_t::set_npc_gets_item(bool to_use) {
    function = [to_use](const dialogue& d) { d.reason = give_item_to(*(d.beta), to_use); };
}

void talk_effect_fun_t::set_add_mission(const std::string& mission_id) {
    function = [mission_id](const dialogue& d) {
        npc& p = *d.beta;
        mission* miss = mission::reserve_new(mission_type_id(mission_id), p.getID());
        miss->assign(get_avatar());
        if (miss->is_assigned()) {
            p.chatbin.missions_assigned.push_back(miss);
        } else {
            p.add_new_mission(miss);
        }
    };
}

const std::vector<std::pair<int, itype_id>>& talk_effect_fun_t::get_likely_rewards() const {
    return likely_rewards;
}

void talk_effect_fun_t::set_u_buy_monster(
    const std::string& monster_type_id, int cost, int count, bool pacified,
    const translation& name) {
    function = [monster_type_id, cost, count, pacified, name](const dialogue& d) {
        npc& p = *d.beta;
        player& u = *d.alpha;
        if (!npc_trading::pay_npc(p, cost)) {
            popup(_("You can't afford it!"));
            return;
        }

        const mtype_id mtype(monster_type_id);

        for (int i = 0; i < count; i++) {
            monster* const mon_ptr = g->place_critter_around(mtype, u.bub_pos(), 3);
            if (!mon_ptr) {
                add_msg(m_debug, "Cannot place u_buy_monster, no valid placement locations.");
                break;
            }
            monster& tmp = *mon_ptr;
            // Our monster is always a pet.
            tmp.friendly = -1;
            tmp.add_effect(effect_pet, 1_turns, bodypart_str_id::NULL_ID());

            if (pacified) { tmp.add_effect(effect_pacified, 1_turns, bodypart_str_id::NULL_ID()); }

            if (!name.empty()) { tmp.unique_name = name.translated(); }
        }

        if (name.empty()) {
            popup(_("%1$s gives you %2$d %3$s."), p.name, count, mtype.obj().nname(count));
        } else {
            popup(_("%1$s gives you %2$s."), p.name, name);
        }
    };
}

void talk_effect_fun_t::set_u_learn_recipe(const std::string& learned_recipe_id) {
    function = [learned_recipe_id](const dialogue& d) {
        const recipe& r = recipe_id(learned_recipe_id).obj();
        d.alpha->learn_recipe(&r);
        popup(_("You learn how to craft %s."), r.result_name());
    };
}

void talk_effect_fun_t::set_npc_first_topic(const std::string& chat_topic) {
    function = [chat_topic](const dialogue& d) { d.beta->chatbin.first_topic = chat_topic; };
}

void talk_effect_t::set_effect_consequence(const talk_effect_fun_t& fun, dialogue_consequence con) {
    effects.push_back(fun);
    guaranteed_consequence = std::max(guaranteed_consequence, con);
}

void talk_effect_t::set_effect_consequence(
    const std::function<void(npc& p)>& ptr, dialogue_consequence con) {
    talk_effect_fun_t npctalk_setter(ptr);
    set_effect_consequence(npctalk_setter, con);
}

void talk_effect_t::set_effect(const talk_effect_fun_t& fun) {
    effects.push_back(fun);
    guaranteed_consequence = std::max(guaranteed_consequence, dialogue_consequence::none);
}

void talk_effect_t::set_effect(talkfunction_ptr ptr) {
    talk_effect_fun_t npctalk_setter(ptr);
    dialogue_consequence response;
    if (ptr == &talk_function::hostile) {
        response = dialogue_consequence::hostile;
    } else if (
        ptr == &talk_function::player_weapon_drop || ptr == &talk_function::player_weapon_away
        || ptr == &talk_function::start_mugging) {
        response = dialogue_consequence::helpless;
    } else {
        response = dialogue_consequence::none;
    }
    set_effect_consequence(npctalk_setter, response);
}

talk_topic talk_effect_t::apply(dialogue& d) const {
    // Need to get a reference to the mission before effects are applied, because effects can remove
    // the mission
    mission* miss = d.beta->chatbin.mission_selected;

    for (const talk_effect_fun_t& effect : effects) { effect(d); }
    d.beta->op_of_u += opinion;
    if (miss
        && (mission_opinion.trust || mission_opinion.fear || mission_opinion.value
            || mission_opinion.anger)) {
        int m_value = npc_trading::cash_to_favor(*d.beta, miss->get_value());
        npc_opinion mod = npc_opinion(
            mission_opinion.trust ? m_value / mission_opinion.trust : 0,
            mission_opinion.fear ? m_value / mission_opinion.fear : 0,
            mission_opinion.value ? m_value / mission_opinion.value : 0,
            mission_opinion.anger ? m_value / mission_opinion.anger : 0, 0);
        d.beta->op_of_u += mod;
    }
    if (d.beta->turned_hostile()) {
        d.beta->make_angry();
        return talk_topic("TALK_DONE");
    }

    // TODO: this is a hack, it should be in clear_mission or so, but those functions have
    // no access to the dialogue object.
    auto& ma = d.missions_assigned;
    ma.clear();
    // Update the missions we can talk about (must only be current, non-complete ones)
    for (auto& mission : d.beta->chatbin.missions_assigned) {
        if (mission->get_assigned_player_id() == d.alpha->getID()) { ma.push_back(mission); }
    }

    return next_topic;
}

talk_effect_t::talk_effect_t(const JsonObject& jo) {
    load_effect(jo);
    if (jo.has_object("topic")) {
        next_topic = load_inline_topic(jo.get_object("topic"));
    } else if (jo.has_string("topic")) {
        next_topic = talk_topic(jo.get_string("topic"));
    }
}

namespace {
struct resident_destination {
    std::string id;
    point tile;
    std::string chat;
    translation name;
};

auto relocation_effect(const JsonObject& jo) -> talk_effect_fun_t {
    const auto source = overmap_special_id(jo.get_string("from_special"));
    const auto terrain = jo.get_string("om_terrain");
    const auto update = jo.get_string("mapgen_update");
    auto residents = std::vector<resident_destination>{};
    for (const auto entry : jo.get_array("residents")) {
        const auto actor = entry.get_object();
        const auto id = actor.get_string("npc");
        const auto tile = point(actor.get_int("x"), actor.get_int("y"));
        if (id.empty() || tile.x < 0 || tile.y < 0 || tile.x >= SEEX * 2 || tile.y >= SEEY * 2
            || std::ranges::any_of(
                residents,
                [&](const auto& other) { return other.id == id || other.tile == tile; })) {
            actor.throw_error("Each resident needs a unique template and destination tile");
        }
        translation name;
        actor.read("name", name);
        residents.push_back({id, tile, actor.get_string("chat"), name});
    }
    if (residents.empty()) { jo.throw_error("Expected at least one resident", "residents"); }
    talk_effect_fun_t success;
    success.set_add_var(jo.get_object("on_success"), "u_add_var");
    return talk_effect_fun_t([source, terrain, update, residents, success](const dialogue& d) {
        auto& host = *d.beta;
        auto& buffer = get_overmapbuffer(host.get_dimension());
        omt_find_params search{};
        search.types.emplace_back(terrain, ot_match_type::type);
        search.search_range = {0, 3};
        search.search_layers = {0, 0};
        search.existing_only = true;
        const auto home = buffer.find_closest(host.abs_omt_pos(), search);
        if (home == overmap::invalid_tripoint) { return; }

        // Look in saved overmaps, including residents outside the reality bubble.
        const auto origin = regional_plan::origin(source);
        if (!origin || !host.get_dimension().is_empty()) { return; }
        const auto nearby = buffer.get_npcs_near(project_to<coords::sm>(*origin), 32);
        const auto rotation = oter_get_rotations(buffer.ter_existing(home));
        const auto& here = get_map();
        auto arrivals = std::vector<std::pair<npc*, tripoint_abs_ms>>{};
        for (const auto& resident : residents) {
            npc* mover = nullptr;
            for (const auto& actor : nearby) {
                if (actor->idz != resident.id) { continue; }
                if (mover || actor->is_dead_state() || actor->marked_for_death
                    || actor->is_player_ally() || actor->is_mounted() || actor->in_vehicle
                    || actor->has_companion_mission() || actor->is_enemy()) {
                    return;
                }
                mover = actor.get();
            }
            const auto pos =
                project_to<coords::ms>(home) + resident.tile.rotate(rotation, {SEEX * 2, SEEY * 2});
            const auto local = abs_to_map_local(here, pos);
            if (!mover || !here.inbounds(pos) || !here.passable(local) || !g->is_empty(local)
                || here.veh_at(local)) {
                return;
            }
            arrivals.emplace_back(mover, pos);
        }
        // Validate the whole household before changing the room or moving anyone.
        if (!run_mapgen_update_func(update, home)) { return; }
        for (size_t i = 0; i < arrivals.size(); ++i) {
            const auto& [actor, pos] = arrivals[i];
            actor->setpos(pos);
            if (!residents[i].name.empty()) { actor->name = residents[i].name.translated(); }
            actor->set_fac(host.get_faction()->id);
            actor->chatbin.first_topic = residents[i].chat;
        }
        g->load_npcs();
        success(d);
    });
}
} // namespace

void talk_effect_t::parse_sub_effect(const JsonObject& jo) {
    talk_effect_fun_t subeffect_fun;
    const bool is_npc = true;
    if (jo.has_member("lua")) {
        const auto id = cata::load_lua_effect_id(jo, cata::lua_effect_kind::dialogue);
        subeffect_fun = talk_effect_fun_t([id](const dialogue& d) {
            cata::run_lua_dialogue_effect(id, d);
        });
    } else if (jo.has_string("u_add_effect")) {
        subeffect_fun.set_add_effect(jo, "u_add_effect");
    } else if (jo.has_string("npc_add_effect")) {
        subeffect_fun.set_add_effect(jo, "npc_add_effect", is_npc);
    } else if (jo.has_string("u_lose_effect")) {
        subeffect_fun.set_remove_effect(jo, "u_lose_effect");
    } else if (jo.has_string("npc_lose_effect")) {
        subeffect_fun.set_remove_effect(jo, "npc_lose_effect", is_npc);
    } else if (jo.has_string("u_add_var")) {
        subeffect_fun.set_add_var(jo, "u_add_var");
    } else if (jo.has_string("npc_add_var")) {
        subeffect_fun.set_add_var(jo, "npc_add_var", is_npc);
    } else if (jo.has_string("u_lose_var")) {
        subeffect_fun.set_remove_var(jo, "u_lose_var");
    } else if (jo.has_string("npc_lose_var")) {
        subeffect_fun.set_remove_var(jo, "npc_lose_var", is_npc);
    } else if (jo.has_string("u_adjust_var")) {
        subeffect_fun.set_adjust_var(jo, "u_adjust_var");
    } else if (jo.has_string("npc_adjust_var")) {
        subeffect_fun.set_adjust_var(jo, "npc_adjust_var", is_npc);
    } else if (jo.has_string("u_add_trait")) {
        subeffect_fun.set_add_trait(jo, "u_add_trait");
    } else if (jo.has_string("npc_add_trait")) {
        subeffect_fun.set_add_trait(jo, "npc_add_trait", is_npc);
    } else if (jo.has_string("u_lose_trait")) {
        subeffect_fun.set_remove_trait(jo, "u_lose_trait");
    } else if (jo.has_string("npc_lose_trait")) {
        subeffect_fun.set_remove_trait(jo, "npc_lose_trait", is_npc);
    } else if (jo.has_int("u_spend_ecash")) {
        int cash_change = jo.get_int("u_spend_ecash");
        subeffect_fun.set_u_spend_ecash(cash_change);
    } else if (jo.has_string("u_sell_item") || jo.has_string("u_buy_item")
               || jo.has_string("u_consume_item") || jo.has_string("npc_consume_item")
               || jo.has_string("u_remove_item_with") || jo.has_string("npc_remove_item_with")) {
        int cost = 0;
        if (jo.has_int("cost")) { cost = jo.get_int("cost"); }
        int count = 1;
        if (jo.has_int("count")) { count = jo.get_int("count"); }
        std::string container_name;
        if (jo.has_string("container")) { container_name = jo.get_string("container"); }
        if (jo.has_string("u_sell_item")) {
            itype_id item_name;
            jo.read("u_sell_item", item_name, true);
            subeffect_fun.set_u_sell_item(item_name, cost, count);
        } else if (jo.has_string("u_buy_item")) {
            itype_id item_name;
            jo.read("u_buy_item", item_name, true);
            subeffect_fun.set_u_buy_item(item_name, cost, count, container_name);
        } else if (jo.has_string("u_consume_item")) {
            subeffect_fun.set_consume_item(jo, "u_consume_item", count);
        } else if (jo.has_string("npc_consume_item")) {
            subeffect_fun.set_consume_item(jo, "npc_consume_item", count, is_npc);
        } else if (jo.has_string("u_remove_item_with")) {
            subeffect_fun.set_remove_item_with(jo, "u_remove_item_with");
        } else if (jo.has_string("npc_remove_item_with")) {
            subeffect_fun.set_remove_item_with(jo, "npc_remove_item_with", is_npc);
        }
    } else if (jo.has_object("relocate_npcs")) {
        subeffect_fun = relocation_effect(jo.get_object("relocate_npcs"));
    } else if (jo.has_string("npc_take_over_shop")) {
        const auto shop = merchant_id(jo.get_string("npc_take_over_shop"));
        const auto source = jo.get_string("from_npc");
        subeffect_fun = talk_effect_fun_t([shop, source](const dialogue& d) {
            auto& recipient = *d.beta;
            if (recipient.is_shopkeeper() || !shop.is_valid()) { return; }
            // The predecessor may be on another floor and outside the active bubble.
            auto center = recipient.abs_omt_pos();
            center.z() = INT_MIN;
            auto& buffer = get_overmapbuffer(recipient.get_dimension());
            for (const auto& previous : buffer.get_npcs_near_omt(center, 4)) {
                if (previous->idz != source || previous->merchant_type() != shop) { continue; }
                recipient.commercial_stock.swap(previous->commercial_stock);
                recipient.restock = previous->restock;
                recipient.op_of_u.owed += std::exchange(previous->op_of_u.owed, 0);
                break;
            }
            recipient.merchant_override = shop;
        });
    } else if (jo.has_string("npc_change_class")) {
        std::string class_name = jo.get_string("npc_change_class");
        subeffect_fun.set_npc_change_class(class_name);
    } else if (jo.has_string("add_mission")) {
        std::string mission_id = jo.get_string("add_mission");
        subeffect_fun.set_add_mission(mission_id);
    } else if (jo.has_string("npc_change_faction")) {
        std::string faction_name = jo.get_string("npc_change_faction");
        subeffect_fun.set_npc_change_faction(faction_name);
    } else if (jo.has_int("u_faction_rep")) {
        int faction_rep = jo.get_int("u_faction_rep");
        subeffect_fun.set_change_faction_rep(faction_rep);
    } else if (jo.has_array("add_debt")) {
        std::vector<trial_mod> debt_modifiers;
        for (JsonArray jmod : jo.get_array("add_debt")) {
            trial_mod this_modifier;
            this_modifier.first = jmod.next_string();
            this_modifier.second = jmod.next_int();
            debt_modifiers.push_back(this_modifier);
        }
        subeffect_fun.set_add_debt(debt_modifiers);
    } else if (jo.has_string("toggle_npc_rule")) {
        const std::string rule = jo.get_string("toggle_npc_rule");
        subeffect_fun.set_toggle_npc_rule(rule);
    } else if (jo.has_string("set_npc_rule")) {
        const std::string rule = jo.get_string("set_npc_rule");
        subeffect_fun.set_set_npc_rule(rule);
    } else if (jo.has_string("clear_npc_rule")) {
        const std::string rule = jo.get_string("clear_npc_rule");
        subeffect_fun.set_clear_npc_rule(rule);
    } else if (jo.has_string("set_npc_engagement_rule")) {
        const std::string setting = jo.get_string("set_npc_engagement_rule");
        subeffect_fun.set_npc_engagement_rule(setting);
    } else if (jo.has_string("set_npc_aim_rule")) {
        const std::string setting = jo.get_string("set_npc_aim_rule");
        subeffect_fun.set_npc_aim_rule(setting);
    } else if (jo.has_string("set_npc_cbm_reserve_rule")) {
        const std::string setting = jo.get_string("set_npc_cbm_reserve_rule");
        subeffect_fun.set_npc_cbm_reserve_rule(setting);
    } else if (jo.has_string("set_npc_cbm_recharge_rule")) {
        const std::string setting = jo.get_string("set_npc_cbm_recharge_rule");
        subeffect_fun.set_npc_cbm_recharge_rule(setting);
    } else if (jo.has_member("mapgen_update")) {
        subeffect_fun.set_mapgen_update(jo, "mapgen_update");
    } else if (jo.has_string("u_buy_monster")) {
        const std::string& monster_type_id = jo.get_string("u_buy_monster");
        const int cost = jo.get_int("cost", 0);
        const int count = jo.get_int("count", 1);
        const bool pacified = jo.get_bool("pacified", false);
        translation name;
        jo.read("name", name);
        subeffect_fun.set_u_buy_monster(monster_type_id, cost, count, pacified, name);
    } else if (jo.has_string("u_learn_recipe")) {
        const std::string recipe_id = jo.get_string("u_learn_recipe");
        subeffect_fun.set_u_learn_recipe(recipe_id);
    } else if (jo.has_string("npc_first_topic")) {
        const std::string chat_topic = jo.get_string("npc_first_topic");
        subeffect_fun.set_npc_first_topic(chat_topic);
    } else if (jo.has_member("assign_mission")) {
        subeffect_fun.set_assign_mission(jo, "assign_mission");
    } else if (jo.has_string("finish_mission")) {
        subeffect_fun.set_finish_mission(jo, "finish_mission");
    } else if (jo.has_string("set_mission_var")) {
        subeffect_fun.set_mission_var(jo);
    } else if (jo.has_member("mission_interaction")) {
        subeffect_fun.set_mission_interaction(jo);
    } else if (jo.has_member("mission_deliver")) {
        subeffect_fun.set_mission_delivery(jo);
    } else if (jo.has_member("mission_fail")) {
        if (!jo.get_bool("mission_fail")) { jo.throw_error("Expected true", "mission_fail"); }
        subeffect_fun = talk_effect_fun_t([](const dialogue& d) {
            auto* job = mission::for_dialogue(d.alpha, d.beta, d.mission_context);
            if (!job || !job->in_progress()) {
                debugmsg("mission_fail requires an active mission in the dialogue context");
                return;
            }
            job->request_stage_failure();
        });
    } else {
        jo.throw_error("invalid sub effect syntax: " + jo.str());
    }
    set_effect(subeffect_fun);
}

void talk_effect_t::parse_string_effect(const std::string& effect_id, const JsonObject& jo) {
    static const std::unordered_map<std::string, void (*)(npc&)> static_functions_map = {{
#define WRAP(function) {#function, &talk_function::function}
        WRAP(assign_mission),
        WRAP(mission_success),
        WRAP(mission_failure),
        WRAP(clear_mission),
        WRAP(start_trade),
        WRAP(sort_loot),
        WRAP(find_mount),
        WRAP(dismount),
        WRAP(do_chop_plank),
        WRAP(do_vehicle_deconstruct),
        WRAP(do_vehicle_repair),
        WRAP(do_chop_trees),
        WRAP(do_fishing),
        WRAP(do_construction),
        WRAP(do_mining),
        WRAP(do_read),
        WRAP(do_butcher),
        WRAP(do_dissect),
        WRAP(do_farming),
        WRAP(do_craft),
        WRAP(assign_guard),
        WRAP(stop_guard),
        WRAP(buy_cow),
        WRAP(buy_chicken),
        WRAP(buy_horse),
        WRAP(wake_up),
        WRAP(control_npc),
        WRAP(reveal_stats),
        WRAP(end_conversation),
        WRAP(insult_combat),
        WRAP(give_equipment),
        WRAP(give_aid),
        WRAP(give_all_aid),
        WRAP(barber_beard),
        WRAP(barber_hair),
        WRAP(buy_haircut),
        WRAP(buy_shave),
        WRAP(morale_chat),
        WRAP(morale_chat_activity),
        WRAP(buy_10_logs),
        WRAP(buy_100_logs),
        WRAP(bionic_install),
        WRAP(bionic_remove),
        WRAP(follow),
        WRAP(follow_only),
        WRAP(deny_follow),
        WRAP(deny_lead),
        WRAP(deny_equipment),
        WRAP(deny_train),
        WRAP(deny_personal_info),
        WRAP(hostile),
        WRAP(flee),
        WRAP(leave),
        WRAP(stop_following),
        WRAP(revert_activity),
        WRAP(goto_location),
        WRAP(stranger_neutral),
        WRAP(start_mugging),
        WRAP(player_leaving),
        WRAP(drop_weapon),
        WRAP(drop_stolen_item),
        WRAP(remove_stolen_status),
        WRAP(player_weapon_away),
        WRAP(player_weapon_drop),
        WRAP(lead_to_safety),
        WRAP(start_training),
        WRAP(copy_npc_rules),
        WRAP(set_npc_pickup),
        WRAP(npc_die),
        WRAP(npc_thankful),
        WRAP(clear_overrides),
        WRAP(go_to_sleep),
        WRAP(nothing)
#undef WRAP
    }};
    const auto iter = static_functions_map.find(effect_id);
    if (iter != static_functions_map.end()) {
        set_effect(iter->second);
        return;
    }

    talk_effect_fun_t subeffect_fun;
    if (effect_id == "u_bulk_sale_accept") {
        set_effect(talk_effect_fun_t(accept_bulk_sale));
        return;
    }
    if (effect_id == "u_bulk_trade_accept" || effect_id == "npc_bulk_trade_accept"
        || effect_id == "u_bulk_donate" || effect_id == "npc_bulk_donate") {
        bool is_npc = effect_id == "npc_bulk_trade_accept" || effect_id == "npc_bulk_donate";
        bool is_trade = effect_id == "u_bulk_trade_accept" || effect_id == "npc_bulk_trade_accept";
        subeffect_fun.set_bulk_trade_accept(is_trade, is_npc);
        set_effect(subeffect_fun);
        return;
    }

    if (effect_id == "npc_gets_item" || effect_id == "npc_gets_item_to_use") {
        bool to_use = effect_id == "npc_gets_item_to_use";
        subeffect_fun.set_npc_gets_item(to_use);
        set_effect(subeffect_fun);
        return;
    }

    jo.throw_error("unknown effect string", effect_id);
}

void talk_effect_t::load_effect(const JsonObject& jo) {
    if (jo.has_member("opinion")) {
        JsonIn* ji = jo.get_raw("opinion");
        // Same format as when saving a game (-:
        opinion.deserialize(*ji);
    }
    if (jo.has_member("mission_opinion")) {
        JsonIn* ji = jo.get_raw("mission_opinion");
        // Same format as when saving a game (-:
        mission_opinion.deserialize(*ji);
    }
    static const std::string member_name("effect");
    if (!jo.has_member(member_name)) {
        return;
    } else if (jo.has_string(member_name)) {
        const std::string type = jo.get_string(member_name);
        parse_string_effect(type, jo);
    } else if (jo.has_object(member_name)) {
        JsonObject sub_effect = jo.get_object(member_name);
        parse_sub_effect(sub_effect);
    } else if (jo.has_array(member_name)) {
        for (const JsonValue entry : jo.get_array(member_name)) {
            if (entry.test_string()) {
                const std::string type = entry.get_string();
                parse_string_effect(type, jo);
            } else if (entry.test_object()) {
                JsonObject sub_effect = entry.get_object();
                parse_sub_effect(sub_effect);
            } else {
                jo.throw_error("invalid effect array syntax", member_name);
            }
        }
    } else {
        jo.throw_error("invalid effect syntax", member_name);
    }
}

talk_response::talk_response() {
    truefalse_condition = [](const dialogue&) { return true; };
    mission_selected = nullptr;
    skill = skill_id::NULL_ID();
    style = matype_id::NULL_ID();
    dialogue_spell = spell_id();
}

talk_response::talk_response(const JsonObject& jo) {
    if (jo.has_member("truefalsetext")) {
        JsonObject truefalse_jo = jo.get_object("truefalsetext");
        read_condition<dialogue>(truefalse_jo, "condition", truefalse_condition, true);
        truefalse_jo.read("true", truetext);
        truefalse_jo.read("false", falsetext);
    } else {
        jo.read("text", truetext);
        truefalse_condition = [](const dialogue&) { return true; };
    }
    if (jo.has_member("reply")) {
        for (const auto* field : {"topic", "success", "failure", "trial"}) {
            if (jo.has_member(field)) {
                jo.throw_error(string_format("reply cannot be combined with %s", field), "reply");
            }
        }
        if (!jo.has_string("reply") && !jo.has_array("reply") && !jo.has_object("reply")) {
            jo.throw_error("reply must be a dynamic line (string, array or object)", "reply");
        }
        reply = std::make_shared<dynamic_line_t>(dynamic_line_t::from_member(jo, "reply"));
        success.load_effect(jo);
        return;
    }
    if (jo.has_member("trial")) {
        JsonObject trial_obj = jo.get_object("trial");
        trial = talk_trial(trial_obj);
    }
    if (jo.has_member("success")) {
        JsonObject success_obj = jo.get_object("success");
        success = talk_effect_t(success_obj);
    } else if (jo.has_string("topic")) {
        // This is for simple topic switching without a possible failure
        success.next_topic = talk_topic(jo.get_string("topic"));
        success.load_effect(jo);
    } else if (jo.has_object("topic")) {
        success.next_topic = load_inline_topic(jo.get_object("topic"));
    }
    if (trial && !jo.has_member("failure")) {
        jo.throw_error("the failure effect is mandatory if a talk_trial has been defined");
    }
    if (jo.has_member("failure")) {
        JsonObject failure_obj = jo.get_object("failure");
        failure = talk_effect_t(failure_obj);
    }

    // TODO: mission_selected
    // TODO: skill
    // TODO: style
}

json_talk_repeat_response::json_talk_repeat_response(const JsonObject& jo) {
    if (jo.has_bool("is_npc")) { is_npc = true; }
    if (jo.has_bool("include_containers")) { include_containers = true; }
    if (jo.has_string("for_item")) {
        for_item.emplace_back(jo.get_string("for_item"));
    } else if (jo.has_array("for_item")) {
        for (const std::string line : jo.get_array("for_item")) { for_item.emplace_back(line); }
    } else if (jo.has_string("for_category")) {
        for_category.emplace_back(jo.get_string("for_category"));
    } else if (jo.has_array("for_category")) {
        for (const std::string line : jo.get_array("for_category")) {
            for_category.emplace_back(line);
        }
    } else {
        jo.throw_error("Repeat response with no repeat information!");
    }
    if (for_item.empty() && for_category.empty()) {
        jo.throw_error("Repeat response with empty repeat information!");
    }
    if (jo.has_object("response")) {
        JsonObject response_obj = jo.get_object("response");
        if (response_obj.has_member("reply")) {
            response_obj.throw_error("reply is not supported in repeat responses", "reply");
        }
        response = json_talk_response(response_obj);
    } else {
        jo.throw_error("Repeat response with no response!");
    }
}

json_talk_response::json_talk_response(const JsonObject& jo): actual_response(jo) {
    load_condition(jo);
}

void json_talk_response::load_condition(const JsonObject& jo) {
    is_switch = jo.get_bool("switch", false);
    is_default = jo.get_bool("default", false);
    read_condition<dialogue>(jo, "condition", condition, true);
}

bool json_talk_response::test_condition(const dialogue& d) const {
    if (condition) { return condition(d); }
    return true;
}

bool json_talk_response::gen_responses(dialogue& d, bool switch_done) const {
    if (!is_switch || !switch_done) {
        if (test_condition(d)) {
            d.responses.emplace_back(actual_response);
            return is_switch && !is_default;
        }
    }
    return false;
}

// repeat responses always go in front
bool json_talk_response::gen_repeat_response(
    dialogue& d, const itype_id& item_id, bool switch_done) const {
    if (!is_switch || !switch_done) {
        if (test_condition(d)) {
            talk_response result = actual_response;
            result.success.next_topic.item_type = item_id;
            result.failure.next_topic.item_type = item_id;
            d.responses.insert(d.responses.begin(), result);
            return is_switch && !is_default;
        }
    }
    return false;
}

dynamic_line_t dynamic_line_t::from_member(const JsonObject& jo, const std::string& member_name) {
    if (jo.has_array(member_name)) {
        return dynamic_line_t(jo.get_array(member_name));
    } else if (jo.has_object(member_name)) {
        return dynamic_line_t(jo.get_object(member_name));
    } else if (jo.has_string(member_name)) {
        return dynamic_line_t(jo.get_string(member_name));
    } else {
        return dynamic_line_t{};
    }
}

dynamic_line_t::dynamic_line_t(const std::string& line) {
    function = [line](const dialogue&) { return _(line); };
}

dynamic_line_t::dynamic_line_t(const JsonObject& jo) {
    if (jo.has_member("and")) {
        std::vector<dynamic_line_t> lines;
        for (const JsonValue entry : jo.get_array("and")) {
            if (entry.test_string()) {
                lines.emplace_back(entry.get_string());
            } else if (entry.test_array()) {
                lines.emplace_back(entry.get_array());
            } else if (entry.test_object()) {
                lines.emplace_back(entry.get_object());
            } else {
                entry.throw_error("invalid format: must be string, array or object");
            }
        }
        function = [lines](const dialogue& d) {
            std::string all_lines;
            for (const dynamic_line_t& line : lines) { all_lines += line(d); }
            return all_lines;
        };
    } else if (jo.get_bool("give_hint", false)) {
        function = [&](const dialogue&) { return get_hint(); };
    } else if (jo.get_bool("use_reason", false)) {
        function = [&](const dialogue& d) {
            std::string tmp = d.reason;
            d.reason.clear();
            return tmp;
        };
    } else if (jo.has_string("gendered_line")) {
        const std::string line = jo.get_string("gendered_line");
        if (!jo.has_array("relevant_genders")) {
            jo.throw_error(
                R"(dynamic line with "gendered_line" must also have "relevant_genders")");
        }
        std::vector<std::string> relevant_genders;
        for (const std::string gender : jo.get_array("relevant_genders")) {
            relevant_genders.push_back(gender);
            if (gender != "npc" && gender != "u") {
                jo.throw_error("Unexpected subject in relevant_genders; expected 'npc' or 'u'");
            }
        }
        function = [line](const dialogue& /*d*/) { return line; };
    } else {
        conditional_t<dialogue> dcondition;
        const dynamic_line_t yes = from_member(jo, "yes");
        const dynamic_line_t no = from_member(jo, "no");
        for (const std::string& sub_member : dialogue_data::simple_string_conds) {
            if (jo.has_bool(sub_member)) {
                // This also marks the member as visited.
                if (!jo.get_bool(sub_member)) { jo.throw_error("value must be true", sub_member); }
                dcondition = conditional_t<dialogue>(sub_member);
                function = [dcondition, yes, no](const dialogue& d) {
                    return (dcondition(d) ? yes : no)(d);
                };
                return;
            } else if (jo.has_member(sub_member)) {
                dcondition = conditional_t<dialogue>(sub_member);
                const dynamic_line_t yes_member = from_member(jo, sub_member);
                function = [dcondition, yes_member, no](const dialogue& d) {
                    return (dcondition(d) ? yes_member : no)(d);
                };
                return;
            }
        }
        for (const std::string& sub_member : dialogue_data::complex_conds) {
            if (jo.has_member(sub_member)) {
                dcondition = conditional_t<dialogue>(jo);
                function = [dcondition, yes, no](const dialogue& d) {
                    return (dcondition(d) ? yes : no)(d);
                };
                return;
            }
        }
        jo.throw_error("dynamic line not supported");
    }
}

dynamic_line_t::dynamic_line_t(const JsonArray& ja) {
    std::vector<dynamic_line_t> lines;
    for (const JsonValue entry : ja) {
        if (entry.test_string()) {
            lines.emplace_back(entry.get_string());
        } else if (entry.test_array()) {
            lines.emplace_back(entry.get_array());
        } else if (entry.test_object()) {
            lines.emplace_back(entry.get_object());
        } else {
            entry.throw_error("invalid format: must be string, array or object");
        }
    }
    function = [lines](const dialogue& d) {
        const dynamic_line_t& line = random_entry_ref(lines);
        return line(d);
    };
}

json_dynamic_line_effect::json_dynamic_line_effect(const JsonObject& jo, const std::string& id) {
    std::function<bool(const dialogue&)> tmp_condition;
    read_condition<dialogue>(jo, "condition", tmp_condition, true);
    talk_effect_t tmp_effect = talk_effect_t(jo);
    // if the topic has a sentinel, it means implicitly add a check for the sentinel value
    // and do not run the effects if it is set.  if it is not set, run the effects and
    // set the sentinel
    if (jo.has_string("sentinel")) {
        const std::string sentinel = jo.get_string("sentinel");
        const std::string varname = "npctalk_var_sentinel_" + id + "_" + sentinel;
        condition = [varname, tmp_condition](const dialogue& d) {
            return d.alpha->get_value(varname) != "yes" && tmp_condition(d);
        };
        std::function<void(const dialogue& d)> function = [varname](const dialogue& d) {
            d.alpha->set_value(varname, "yes");
        };
        tmp_effect.effects.emplace_back(function);
    } else {
        condition = tmp_condition;
    }
    effect = tmp_effect;
}

bool json_dynamic_line_effect::test_condition(const dialogue& d) const { return condition(d); }

void json_dynamic_line_effect::apply(dialogue& d) const { effect.apply(d); }

void json_talk_topic::load(const JsonObject& jo) {
    allow_back = jo.get_bool("allow_back", allow_back);
    if (jo.has_member("dynamic_line")) {
        dynamic_line = dynamic_line_t::from_member(jo, "dynamic_line");
    }
    if (jo.has_member("speaker_effect")) {
        std::string id = "no_id";
        if (jo.has_string("id")) {
            id = jo.get_string("id");
        } else if (jo.has_array("id")) {
            id = jo.get_array("id").next_string();
        }
        if (jo.has_object("speaker_effect")) {
            JsonObject speaker_effect = jo.get_object("speaker_effect");
            speaker_effects.emplace_back(speaker_effect, id);
        } else if (jo.has_array("speaker_effect")) {
            for (JsonObject speaker_effect : jo.get_array("speaker_effect")) {
                speaker_effects.emplace_back(speaker_effect, id);
            }
        }
    }
    for (JsonObject response : jo.get_array("responses")) { responses.emplace_back(response); }
    if (jo.has_object("repeat_responses")) {
        repeat_responses.emplace_back(jo.get_object("repeat_responses"));
    } else if (jo.has_array("repeat_responses")) {
        for (JsonObject elem : jo.get_array("repeat_responses")) {
            repeat_responses.emplace_back(elem);
        }
    }
    if (responses.empty()) { jo.throw_error("no responses for talk topic defined", "responses"); }
    replace_built_in_responses =
        jo.get_bool("replace_built_in_responses", replace_built_in_responses);
}

bool json_talk_topic::gen_responses(dialogue& d) const {
    d.responses.reserve(responses.size()); // A wild guess, can actually be more or less

    bool switch_done = false;
    for (auto& r : responses) { switch_done |= r.gen_responses(d, switch_done); }
    for (const json_talk_repeat_response& repeat : repeat_responses) {
        player* actor = d.alpha;
        if (repeat.is_npc) { actor = dynamic_cast<player*>(d.beta); }
        std::function<bool(const item&)> filter = return_true<item>;
        for (const itype_id& item_id : repeat.for_item) {
            if (actor->charges_of(item_id) > 0 || actor->has_amount(item_id, 1)) {
                switch_done |= repeat.response.gen_repeat_response(d, item_id, switch_done);
            }
        }
        for (const item_category_id& category_id : repeat.for_category) {
            const bool include_containers = repeat.include_containers;
            const auto items_with = actor->items_with(
                [category_id, include_containers](const item& it) {
                    if (include_containers) { return it.get_category().get_id() == category_id; }
                    return it.type && it.type->category_force == category_id;
                });
            for (const auto& it : items_with) {
                switch_done |= repeat.response.gen_repeat_response(d, it->typeId(), switch_done);
            }
        }
    }

    return replace_built_in_responses;
}

bool json_talk_topic::has_replies() const {
    return std::ranges::any_of(responses, &json_talk_response::has_reply);
}

std::string json_talk_topic::get_dynamic_line(const dialogue& d) const { return dynamic_line(d); }

std::vector<json_dynamic_line_effect> json_talk_topic::get_speaker_effects() const {
    return speaker_effects;
}

void json_talk_topic::check_consistency() const {
    // TODO: check that all referenced topic actually exist. This is currently not possible
    // as they only exist as built in strings, not in the json_talk_topics map.
}

void unload_talk_topics() { json_talk_topics.clear(); }

void load_talk_topic(const JsonObject& jo) {
    if (jo.has_array("id")) {
        for (auto& id : jo.get_string_array("id")) { json_talk_topics[id].load(jo); }
    } else {
        const std::string id = jo.get_string("id");
        json_talk_topics[id].load(jo);
    }
}

std::string npc::pick_talk_topic(const Character&) {
    if (personality.aggression > 0) {
        if (op_of_u.fear * 2 < personality.bravery && personality.altruism < 0) {
            set_attitude(NPCATT_MUG);
            return "TALK_MUG";
        }

        if (personality.aggression + personality.bravery - op_of_u.fear > 0) {
            return "TALK_STRANGER_AGGRESSIVE";
        }
    }

    if (op_of_u.fear * 2 > personality.altruism + personality.bravery) {
        return "TALK_STRANGER_SCARED";
    }

    if (op_of_u.fear * 2 > personality.bravery + op_of_u.trust) { return "TALK_STRANGER_WARY"; }

    if (op_of_u.trust - op_of_u.fear + (personality.bravery + personality.altruism) / 2 > 0) {
        return "TALK_STRANGER_FRIENDLY";
    }

    set_attitude(NPCATT_NULL);
    return "TALK_STRANGER_NEUTRAL";
}

enum consumption_result {
    REFUSED = 0,
    CONSUMED_SOME, // Consumption didn't fail, but don't delete the item
    CONSUMED_ALL   // Consumption succeeded, delete the item
};

// Returns true if we destroyed the item through consumption
static consumption_result try_consume(npc& p, item& it, std::string& reason) {
    // TODO: Unify this with 'player::consume_item()'
    bool consuming_contents = it.is_container() && !it.contents.empty();
    item& to_eat = consuming_contents ? it.contents.front() : it;
    const auto& comest = to_eat.get_comestible();
    if (!comest) {
        // Don't inform the player that we don't want to eat the lighter
        return REFUSED;
    }

    if (!p.will_accept_from_player(it)) {
        reason = _("I don't <swear> trust you enough to eat THIS…");
        return REFUSED;
    }

    // TODO: Make it not a copy+paste from player::consume_item
    int amount_used = 1;
    if (to_eat.is_food()) {
        if (!p.eat(to_eat)) {
            reason = _("It doesn't look like a good idea to consume this…");
            return REFUSED;
        } else {
            reason = _("Thanks, that hit the spot.");
        }
    } else if (to_eat.is_medication() || to_eat.get_contained().is_medication()) {
        if (comest->tool) {
            bool has = p.has_amount(comest->tool, 1);
            if (item::count_by_charges(comest->tool)) { has = p.has_charges(comest->tool, 1); }
            if (!has) {
                reason =
                    string_format(_("I need a %s to consume that!"), item::nname(comest->tool));
                return REFUSED;
            }
            p.use_charges(comest->tool, 1);
            reason = _("Thanks, I feel better already.");
        }
        if (to_eat.type->has_use()) {
            amount_used = to_eat.type->invoke(p, to_eat, p.bub_pos());
            if (amount_used <= 0) {
                reason = _("It doesn't look like a good idea to consume this…");
                return REFUSED;
            }
            reason = _("Thanks, I used it.");
        }

        to_eat.charges -= amount_used;
        p.consume_effects(to_eat);
        p.moves -= 250;
    } else {
        debugmsg("Unknown comestible type of item: %s\n", to_eat.tname());
    }

    if (to_eat.charges > 0) { return CONSUMED_SOME; }

    if (consuming_contents) {
        it.remove_item(it.contents.front());
        return CONSUMED_SOME;
    }

    // If not consuming contents and charge <= 0, we just ate the last charge from the stack
    return CONSUMED_ALL;
}

std::string give_item_to(npc& p, bool allow_use) {
    if (p.is_hallucination()) { return _("No thanks, I'm good."); }
    avatar& you = get_avatar();
    item* loc =
        game_menus::inv::titled_menu(you, _("Offer what?"), _("You have no items to offer."));
    if (!loc) { return _("Changed your mind?"); }
    item& given = *loc;

    if ((&given == &you.primary_weapon() && given.has_flag(flag_NO_UNWIELD))
        || (you.is_worn(given) && given.has_flag(flag_NO_TAKEOFF))) {
        // Bionic weapon or shackles
        return _("How?");
    }

    if (given.is_dangerous() && !you.has_trait(trait_DEBUG_MIND_CONTROL)) {
        return _("Are you <swear> insane!?");
    }

    bool taken = false;
    std::string reason = _("Nope.");
    int our_ammo = character_funcs::ammo_count_for(p, p.primary_weapon());
    int new_ammo = character_funcs::ammo_count_for(p, given);
    const double new_weapon_value = npc_ai::weapon_value(p, given, new_ammo);
    const double cur_weapon_value = npc_ai::weapon_value(p, p.primary_weapon(), our_ammo);
    add_msg(m_debug, "NPC evaluates own %s (%d ammo): %0.1f", p.primary_weapon().typeId().str(),
            our_ammo, cur_weapon_value);
    add_msg(m_debug, "NPC evaluates your %s (%d ammo): %0.1f", given.typeId().str(), new_ammo,
            new_weapon_value);
    if (allow_use) {
        // Eating first, to avoid evaluating bread as a weapon
        const auto consume_res = try_consume(p, given, reason);
        if (consume_res != REFUSED) {
            if (consume_res == CONSUMED_ALL) { given.detach(); }
            you.moves -= 100;
            if (given.is_container()) { given.on_contents_changed(); }
        } // wield it if its a weapon
        else if (new_weapon_value > cur_weapon_value) {
            p.wield(given);
            reason = _("Thanks, I'll wield that now.");
        } // HACK: is_gun here is a hack to prevent NPCs wearing guns if they don't want to use them
        else if (!given.is_gun() && given.is_armor()) {
            // if it is impossible to wear return why
            ret_val<bool> can_wear = p.can_wear(given, true);
            if (!can_wear.success()) {
                reason = can_wear.str();
            } else {
                // if we can wear it with equip changes prompt first
                can_wear = p.can_wear(given);
                if ((can_wear.success()
                     || query_yn(can_wear.str() + _(" Should I take something off?")))
                    && given.attempt_detach([&](detached_ptr<item>&& it) {
                           return p.wear_if_wanted(std::move(it), reason);
                       })) {
                    taken = true;
                } else {
                    reason = can_wear.str();
                }
            }
        } else {
            reason += string_format(
                _("My current weapon is better than this.\n(new weapon value: %.1f vs %.1f)."),
                new_weapon_value, cur_weapon_value);
        }
    } else { // allow_use is false so try to carry instead
        if (p.can_pick_volume(given) && p.can_pick_weight(given)) {
            reason = _("Thanks, I'll carry that now.");
            taken = true;
            p.i_add(given.detach());
        } else {
            if (!p.can_pick_volume(given)) {
                const units::volume free_space = p.volume_capacity() - p.volume_carried();
                reason += "\n" + std::string(_("I have no space to store it.")) + "\n";
                if (free_space > 0_ml) {
                    reason += string_format(
                        _("I can only store %s %s more."), format_volume(free_space),
                        volume_units_long());
                } else {
                    reason += _("…or to store anything else for that matter.");
                }
            }
            if (!p.can_pick_weight(given)) {
                reason += std::string("\n") + _("It is too heavy for me to carry.");
            }
        }
    }

    if (taken) {
        you.moves -= 100;
        p.has_new_items = true;
    }

    return reason;
}

bool npc::has_item_whitelist() const {
    return is_player_ally() && !rules.pickup_whitelist->empty();
}

bool npc::item_name_whitelisted(const std::string& to_match) {
    if (!has_item_whitelist()) { return true; }

    auto& wlist = *rules.pickup_whitelist;
    const auto rule = wlist.check_item(to_match);
    if (rule == RULE_WHITELISTED) { return true; }

    if (rule == RULE_BLACKLISTED) { return false; }

    wlist.create_rule(to_match);
    return wlist.check_item(to_match) == RULE_WHITELISTED;
}

bool npc::item_whitelisted(const item& it) {
    if (!has_item_whitelist()) { return true; }

    const auto to_match = it.tname(1, false);
    return item_name_whitelisted(to_match);
}
