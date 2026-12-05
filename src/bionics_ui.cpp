#include "bionics_ui.h"

#include "bionics.h"
#include "bodypart.h"
#include "character.h"
#include "color.h"
#include "enum_conversions.h"
#include "game_ui.h"
#include "input.h"
#include "inventory.h"
#include "item.h"
#include "itype.h"
#include "make_static.h"
#include "map/map.h"
#include "options.h"
#include "output.h"
#include "string_formatter.h"
#include "translations.h"
#include "ui.h"
#include "ui/detail_list.h"
#include "uistate.h"
#include "units.h"
#include "weather/weather.h"

#include <algorithm>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
const std::string flag_SAFE_FUEL_OFF("SAFE_FUEL_OFF");
const invlet_wrapper bionic_chars(
    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\"#&()*+./:;@[\\]^_{|}");

enum bionic_tab : int { activatable, passive };

auto uses_fuel(const bionic_data& data) -> bool {
    return !data.fuel_opts.empty() || data.is_remote_fueled;
}

auto sort_power(const bionic_data& data) -> units::energy {
    return uses_fuel(data)
             ? units::energy(-1_kJ * data.fuel_efficiency)
             : data.power_activate + data.power_over_time;
}

void choose_sort_mode() {
    uilist menu;
    menu.text = _("Sort bionics by:");
    using mode = bionic_ui_sort_mode;
    menu.addentry(static_cast<int>(mode::POWER), true, 'p', _("Power usage"));
    menu.addentry(static_cast<int>(mode::NAME), true, 'n', _("Name"));
    menu.addentry(static_cast<int>(mode::INVLET), true, 'i', _("Manual (shortcut)"));
    menu.addentry(static_cast<int>(mode::NONE), true, 'o', _("Installation order"));
    menu.query();
    if (menu.ret >= 0 && menu.ret < static_cast<int>(mode::nsort)) {
        uistate.bionic_sort_mode = static_cast<mode>(menu.ret);
    }
}

auto bionic_by_invlet(bionic_collection& bionics, int key) -> bionic_collection::iterator {
    return key == ' ' ? bionics.end() : std::ranges::find(bionics, key, &bionic::invlet);
}

void reassign_shortcut(bionic_collection& bionics, bionic& bio) {
    const int key =
        popup_getkey(_("%s; enter new letter.  Space to clear.  Esc to cancel."), bio.info().name);
    if (key == KEY_ESCAPE || key == bio.invlet) { return; }
    if (key == ' ') {
        bio.invlet = ' ';
    } else if (!bionic_chars.valid(key)) {
        popup(_("Invalid bionic letter.  Only those characters are valid:\n\n%s"),
              bionic_chars.get_allowed_chars());
    } else if (const auto other = bionic_by_invlet(bionics, key); other != bionics.end()) {
        std::swap(bio.invlet, other->invlet);
    } else {
        bio.invlet = key;
    }
}

auto bionic_state(const bionic& bio) -> const char* {
    if (bio.incapacitated_time > 0_turns) { return _("Incapacitated"); }
    if (!bio.info().activated) { return _("Passive"); }
    return bio.powered ? _("Active") : _("Inactive");
}

auto slot_usage(const Character& who, const bodypart_id& part, int selected_slots = 0)
    -> std::string {
    const auto name = body_part_name_as_heading(part->token, 1);
    const int used = who.get_used_bionics_slots(part);
    const int total = who.get_total_bionics_slots(part);
    return selected_slots > 0
             ? string_format(_("%1$s: %2$d for this bionic; %3$d / %4$d used"), name,
                             selected_slots, used, total)
             : string_format(_("%1$s: %2$d / %3$d used"), name, used, total);
}

void append_fuel_details(std::string& text, const bionic& bio, Character& who) {
    const auto& data = bio.info();
    if (!uses_fuel(data)) { return; }
    text += "\n\n";
    text += _("Fuel");
    for (const auto& fuel : data.fuel_opts) {
        const auto name = item::nname(fuel);
        if (fuel->has_flag(STATIC(flag_id("PERPETUAL")))) {
            const bool available =
                fuel != STATIC(itype_id("sunlight"))
                || weather::
                    is_in_sunlight(get_player_map(), who.bub_pos(), get_weather().weather_id);
            text +=
                "\n" + string_format(available ? _("%s: Available") : _("%s: Unavailable"), name);
        } else {
            text +=
                "\n"
                + string_format(
                    _("%1$s: %2$d / %3$d stored"), name, who.get_fuel_type_available(fuel),
                    who.get_total_fuel_capacity(fuel));
        }
    }
    if (data.is_remote_fueled) {
        text += "\n";
        text += _("Can draw power through a cable.");
        if (bio.powered) {
            const auto fuel = who.find_remote_fuel(true);
            if (fuel.is_empty()) {
                text += "\n";
                text += _("No remote fuel available.");
            } else if (fuel->has_flag(STATIC(flag_id("PERPETUAL")))) {
                text += "\n" + string_format(_("Remote fuel: %s"), item::nname(fuel));
            } else {
                text += "\n"
                      + string_format(_("Remote fuel: %1$s (%2$s)"), item::nname(fuel),
                                      who.get_value("rem_" + fuel.str()));
            }
        }
    }
    text += "\n";
    text += bio.has_flag(flag_SAFE_FUEL_OFF) ? _("Fuel saving: Off") : _("Fuel saving: On");
    text += "\n";
    if (bio.is_auto_start_keep_full()) {
        text += _("Automatic startup: Keep full");
    } else if (!bio.is_auto_start_on()) {
        text += _("Automatic startup: Off");
    } else if (bio.get_auto_start_thresh() == 0.0f) {
        text += _("Automatic startup: When empty");
    } else {
        text += string_format(
            _("Automatic startup: Below %d%%"),
            static_cast<int>(bio.get_auto_start_thresh() * 100));
    }
}

auto bionic_details(const bionic& bio, Character& who, bool slots_enabled) -> std::string {
    const auto& data = bio.info();
    std::string text = string_format(_("State: %s"), bionic_state(bio));
    text += "\n";
    text += bio.show_sprite ? _("Sprite: Visible") : _("Sprite: Hidden");
    if (data.activated) {
        text += "\n" + string_format(_("Activation cost: %s"), units::display(data.power_activate));
        if (data.has_flag(STATIC(flag_id("BIONIC_TOGGLED"))) || data.charge_time > 0
            || data.power_deactivate > 0_kJ) {
            text +=
                "\n"
                + string_format(_("Deactivation cost: %s"), units::display(data.power_deactivate));
        }
    }
    if (data.charge_time > 0 && data.power_over_time > 0_kJ) {
        text +=
            "\n"
            + string_format(
                vgettext("Operating cost: %1$s per turn", "Operating cost: %1$s per %2$d turns",
                         data.charge_time),
                units::display(data.power_over_time), data.charge_time);
    }
    if (data.power_trigger > 0_kJ) {
        text += "\n" + string_format(_("Trigger cost: %s"), units::display(data.power_trigger));
    }
    if (data.kcal_trigger > 0) {
        text += "\n" + string_format(_("Food energy per trigger: %d kcal"), data.kcal_trigger);
    }
    text += "\n\n" + data.description.translated();
    append_fuel_details(text, bio, who);
    if (slots_enabled && !data.occupied_bodyparts.empty()) {
        text += "\n\n";
        text += _("Installation");
        for (const auto& [part, slots] : data.occupied_bodyparts) {
            text += "\n" + slot_usage(who, part.id(), slots);
        }
    }
    return text;
}
} // namespace

bool bionic_sort_less::operator()(const bionic& lhs, const bionic& rhs) const {
    switch (mode) {
        case bionic_ui_sort_mode::nsort:
        case bionic_ui_sort_mode::NONE:
            return false;
        case bionic_ui_sort_mode::INVLET:
            return lhs.invlet < rhs.invlet;
        case bionic_ui_sort_mode::POWER: {
            const auto left = sort_power(lhs.info());
            const auto right = sort_power(rhs.info());
            if (left != right) { return left < right; }
            [[fallthrough]];
        }
        case bionic_ui_sort_mode::NAME:
            return localized_compare(lhs.info().name.translated(), rhs.info().name.translated());
    }
    return false;
}

namespace io {
template <> std::string enum_to_string<bionic_ui_sort_mode>(bionic_ui_sort_mode mode) {
    switch (mode) {
        case bionic_ui_sort_mode::nsort:
        case bionic_ui_sort_mode::NONE:
            return "none";
        case bionic_ui_sort_mode::POWER:
            return "power";
        case bionic_ui_sort_mode::NAME:
            return "name";
        case bionic_ui_sort_mode::INVLET:
            return "invlet";
    }
    return "error";
}
} // namespace io

char get_free_invlet(bionic_collection& bionics) {
    for (const char key : bionic_chars) {
        if (bionic_by_invlet(bionics, key) == bionics.end()) { return key; }
    }
    return ' ';
}

nc_color get_bionic_text_color(const bionic& bio, bool highlighted) {
    const bool source = bio.info().has_flag(STATIC(flag_id("BIONIC_POWER_SOURCE")));
    if (highlighted && !source) {
        return bio.info().activated ? (bio.powered ? h_red : h_light_red) : h_cyan;
    }
    const auto color =
        bio.info().activated
            ? (source ? (bio.powered ? c_light_green : c_light_cyan)
                      : (bio.powered ? c_red : c_light_red))
            : (source ? c_light_cyan : c_cyan);
    return highlighted ? hilite(color) : color;
}

void show_bionics_ui(Character& who) {
    auto& bionics = who.get_bionic_collection();
    const bool slots_enabled = get_option<bool>("CBM_SLOTS_ENABLED");
    detail_list menu(
        _("Bionics"), "BIONICS",
        {{{activatable, _("Activatable")}, _("No activatable bionics installed."), {}},
         {{passive, _("Passive")}, _("No passive bionics installed."), {}}},
        {.list_percent = 40, .local_shortcuts = true});

    const auto refresh = [&] {
        menu.set_summary(string_format(
            _("Bionic power: %1$s / %2$s"), units::display(who.get_power_level()),
            units::display(who.get_max_power_level())));
        // The collection has no instance UID. Use installation indices, not the sorted position
        // or shortcut; these stay stable while browsing and across ordinary activation.
        std::vector<int> order(bionics.size());
        std::iota(order.begin(), order.end(), 0);
        const bionic_sort_less less{uistate.bionic_sort_mode};
        if (less.mode != bionic_ui_sort_mode::NONE && less.mode != bionic_ui_sort_mode::nsort) {
            std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
                return less(bionics[a], bionics[b]);
            });
        }
        std::vector<detail_list::entry> active_entries;
        std::vector<detail_list::entry> passive_entries;
        for (const int index : order) {
            const auto& bio = bionics[index];
            const auto name = bio.info().name.translated();
            const auto shortcut = bio.invlet == ' ' ? std::nullopt : std::optional<int>{bio.invlet};
            auto label = name;
            if (bio.incapacitated_time > 0_turns) {
                label = string_format(_("Fault: %s"), name);
            } else if (bio.info().activated) {
                label = string_format(bio.powered ? _("On: %s") : _("Off: %s"), name);
            }
            if (shortcut) { label = string_format("[%c] %s", *shortcut, label); }
            auto& entries = bio.info().activated ? active_entries : passive_entries;
            entries.push_back(
                {.id = index,
                 .label = std::move(label),
                 .detail_title = name,
                 .details = bionic_details(bio, who, slots_enabled),
                 .color = get_bionic_text_color(bio, false),
                 .shortcut = shortcut});
        }
        menu.set_entries(activatable, std::move(active_entries));
        menu.set_entries(passive, std::move(passive_entries));
    };

    const auto selected = [](std::optional<int> index) { return index.has_value(); };
    const auto fueled = [&](std::optional<int> index) {
        return index && uses_fuel(bionics[*index].info());
    };
    menu.add_action(
        {"CONFIRM", to_translation("Activate or deactivate"),
         [](std::optional<int>) { return true; },
         [&](std::optional<int> index) { return index && bionics[*index].info().activated; }});
    menu.add_action(
        {"REASSIGN", to_translation("Reassign shortcut"),
         [&](std::optional<int> index) {
             reassign_shortcut(bionics, bionics[*index]);
             refresh();
             return false;
         },
         selected});
    menu.add_action(
        {"SORT", to_translation("Sort"),
         [&](std::optional<int>) {
             choose_sort_mode();
             refresh();
             return false;
         },
         [&](std::optional<int>) { return !bionics.empty(); }});
    menu.add_action(
        {"TOGGLE_SAFE_FUEL", to_translation("Toggle fuel saving"),
         [&](std::optional<int> index) {
             bionics[*index].toggle_safe_fuel_mod();
             refresh();
             return false;
         },
         fueled});
    menu.add_action(
        {"TOGGLE_AUTO_START", to_translation("Automatic startup"),
         [&](std::optional<int> index) {
             bionics[*index].toggle_auto_start_mod();
             refresh();
             return false;
         },
         fueled});
    menu.add_action(
        {"TOGGLE_SPRITE", to_translation("Toggle sprite"),
         [&](std::optional<int> index) {
             auto& visible = bionics[*index].show_sprite;
             visible = !visible;
             game_ui::invalidate_main_ui_adaptor();
             refresh();
             return false;
         },
         selected});
    if (slots_enabled) {
        menu.add_action(
            {"BIONIC_SLOTS", to_translation("Body slots"), [&](std::optional<int>) {
                 std::string text = _("Total bionic slot usage");
                 for (const auto& part : who.get_all_body_parts()) {
                     text += "\n" + slot_usage(who, part);
                 }
                 popup("%s", text);
                 return false;
             }});
    }

    refresh();
    while (true) {
        const auto choice = menu.run();
        if (choice.action != "CONFIRM" || !choice.entry_id) { return; }

        // Keep the controller, but destroy the visible window before gameplay opens a prompt.
        const int index = *choice.entry_id;
        auto& bio = bionics[index];
        bool close = false;
        if (bio.powered) {
            who.deactivate_bionic(bio);
        } else {
            who.activate_bionic(bio, false, &close);
            close = close
                 || (index < static_cast<int>(bionics.size()) && bionics[index].ammo_count > 0);
        }
        game_ui::invalidate_main_ui_adaptor();
        if (close || who.moves < 0) { return; }
        refresh();
    }
}
