#include "mutation_ui.h"

#include "character.h"
#include "input.h"
#include "inventory.h"
#include "mutation.h"
#include "output.h"
#include "popup.h"
#include "string_formatter.h"
#include "translations.h"
#include "ui/detail_list.h"
#include "value_ptr.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
const invlet_wrapper mutation_chars(
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\"#&()*+./:;@[\\]^_{|}");

enum mutation_tab : int { passive, activatable };

auto supports_activation(const mutation_branch& mut) -> bool {
    return mut.activated || mut.transform;
}

auto trait_by_invlet(mutation_collection& mutations, int key) -> mutation_collection::iterator {
    return std::ranges::find_if(mutations, [key](const auto& mut) {
        return mut.second.key == key;
    });
}

void assign_unset_shortcuts(mutation_collection& mutations) {
    for (auto& [id, state] : mutations) {
        if (state.key != ' ') { continue; }
        for (const auto key : mutation_chars) {
            if (trait_by_invlet(mutations, key) == mutations.end()) {
                state.key = key;
                break;
            }
        }
    }
}

auto reassign_shortcut(mutation_collection& mutations, const trait_id& id) -> bool {
    query_popup prompt;
    prompt
        .message(_("%s; enter new letter.  Space clears the shortcut; Escape cancels."), id->name())
        .context("POPUP_WAIT")
        .allow_cancel(true)
        .allow_anykey(true);
    while (true) {
        const auto result = prompt.query();
        const auto& event = result.evt;
        if (event.type == input_event_t::keyboard && event.sequence.size() == 1
            && event.modifiers.empty()) {
            const int key = event.get_first_input();
            if (key == ' ') {
                mutations.at(id).key = ' ';
                return true;
            }
            if (mutation_chars.valid(key)) {
                auto& old = mutations.at(id).key;
                const auto other = trait_by_invlet(mutations, key);
                if (other != mutations.end()) {
                    std::swap(old, other->second.key);
                } else {
                    old = key;
                }
                return true;
            }
        }
        if (result.action == "QUIT") { return false; }
        if (result.action != "HELP_KEYBINDINGS" && event.type == input_event_t::keyboard) {
            popup(_("Invalid mutation letter.  Only these characters are valid:\n\n%s"),
                  mutation_chars.get_allowed_chars());
        }
    }
}

auto mutation_details(const mutation_branch& mut, const char_trait_data& state) -> std::string {
    auto details = mut.desc() + "\n\n";
    if (supports_activation(mut)) {
        details += state.powered ? _("State: Active") : _("State: Inactive");
        if (mut.transform) { details += "\n" + std::string(_("Can transform when used.")); }
        std::vector<std::string> resources;
        if (mut.hunger) { resources.emplace_back(_("food energy")); }
        if (mut.thirst) { resources.emplace_back(_("thirst")); }
        if (mut.fatigue) { resources.emplace_back(_("fatigue")); }
        if (mut.stamina) { resources.emplace_back(_("stamina")); }
        if (mut.mana) { resources.emplace_back(_("mana")); }
        if (mut.bionic) { resources.emplace_back(_("bionic power")); }
        if (mut.health) { resources.emplace_back(_("health")); }
        if (mut.pain) { resources.emplace_back(_("pain")); }
        if (mut.cost > 0) {
            if (resources.empty()) {
                details += "\n" + string_format(_("Resource cost: %d"), mut.cost);
            } else {
                details +=
                    "\n"
                    + string_format(
                        _("Resource cost: %1$d (%2$s)"), mut.cost, enumerate_as_string(resources));
            }
        }
        if (mut.cooldown > 0) {
            details += "\n" + string_format(_("Resource interval: %d turns"), mut.cooldown);
        }
    } else {
        details += _("State: Passive");
    }
    details += '\n';
    details += state.show_sprite ? _("Sprite: Visible") : _("Sprite: Hidden");
    return details;
}

auto choose_mutation(Character& who) -> std::optional<trait_id> {
    auto& mutations = who.my_mutations;
    assign_unset_shortcuts(mutations);
    std::vector<trait_id> ids;
    for (const auto& mut : mutations) { ids.push_back(mut.first); }
    std::ranges::sort(ids, [](const trait_id& a, const trait_id& b) {
        if (a->name() == b->name()) { return a < b; }
        return localized_compare(a->name(), b->name());
    });

    const auto entries = [&](mutation_tab tab) {
        std::vector<detail_list::entry> result;
        for (int index = 0; index < static_cast<int>(ids.size()); ++index) {
            const auto& id = ids[index];
            const auto& mut = id.obj();
            const auto& state = mutations.at(id);
            if (supports_activation(mut) != (tab == activatable)) { continue; }
            const auto name = mut.name();
            const auto shortcut = state.key == ' ' ? std::nullopt : std::optional<int>{state.key};
            auto label = shortcut ? string_format("[%c] %s", *shortcut, name) : name;
            if (state.powered) { label += _(" (active)"); }
            result.push_back(
                {.id = index,
                 .label = std::move(label),
                 .detail_title = name,
                 .details = mutation_details(mut, state),
                 .color = state.powered ? c_light_green : c_white,
                 .shortcut = shortcut});
        }
        return result;
    };

    auto passive_entries = entries(passive);
    const bool start_on_activatable = passive_entries.empty();
    detail_list menu(
        _("Mutations"), "MUTATIONS",
        {{{passive, _("Passive")}, _("You have no passive mutations."), std::move(passive_entries)},
         {{activatable, _("Activatable")},
          _("You have no activatable mutations."),
          entries(activatable)}},
        {});
    if (start_on_activatable && !ids.empty()) { menu.dispatch("NEXT_TAB"); }
    const auto refresh = [&] {
        menu.set_entries(passive, entries(passive));
        menu.set_entries(activatable, entries(activatable));
    };
    const auto has_selection = [](std::optional<int> index) { return index.has_value(); };
    menu.add_action(
        {"CONFIRM", to_translation("Activate or deactivate"),
         [&](std::optional<int> index) {
             const auto& id = ids[*index];
             if (mutations.at(id).powered || can_use_mutation_warn(id, who)) { return true; }
             popup(_("You feel like using your %s would kill you!"), id->name());
             return false;
         },
         [&](std::optional<int> index) {
             return index && supports_activation(ids[*index].obj());
         }});
    menu.add_action(
        {"REASSIGN", to_translation("Reassign shortcut"),
         [&](std::optional<int> index) {
             if (reassign_shortcut(mutations, ids[*index])) { refresh(); }
             return false;
         },
         has_selection});
    menu.add_action(
        {"TOGGLE_SPRITE", to_translation("Toggle sprite"),
         [&](std::optional<int> index) {
             auto& visible = mutations.at(ids[*index]).show_sprite;
             visible = !visible;
             refresh();
             return false;
         },
         has_selection});
    const auto result = menu.run();
    return result.action == "CONFIRM" && result.entry_id
             ? std::optional{ids[*result.entry_id]}
             : std::nullopt;
}
} // namespace

void show_mutations_ui(Character& who) {
    if (!who.is_avatar()) { return; }
    // Some mutations open map targeting, so enact the choice only after the list closes.
    const auto id = choose_mutation(who);
    if (!id) { return; }
    const auto& mut = id->obj();
    const bool powered = who.my_mutations.at(*id).powered;
    if (mut.transform && !mut.transform->msg_transform.empty()) {
        who.add_msg_if_player(m_neutral, mut.transform->msg_transform);
    } else if (powered) {
        who.add_msg_if_player(m_neutral, _("You stop using your %s."), mut.name());
    } else {
        who.add_msg_if_player(m_neutral, _("You activate your %s."), mut.name());
    }
    if (powered) {
        who.deactivate_mutation(*id);
    } else {
        who.activate_mutation(*id);
    }
}
