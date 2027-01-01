#include "auto_note.h"

#include "color.h"
#include "game/active_world.h"
#include "generic_factory.h"
#include "json.h"
#include "mapgen/map_extras.h"
#include "options.h"
#include "output.h"
#include "translations.h"
#include "ui/settings_list.h"
#include "world.h"

#include <algorithm>
#include <map>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace auto_notes {
void auto_note_settings::clear() { autoNoteEnabled.clear(); }

bool auto_note_settings::save() {
    world* world = get_active_world();
    if (!world->player_file_exist(".sav")) { return true; }

    return world->write_to_player_file(
        ".ano.json",
        [&](std::ostream& fstr) {
            JsonOut jout{fstr, true};

            jout.start_object();

            jout.member("enabled");

            jout.start_array();
            for (const string_id<map_extra>& entry : autoNoteEnabled) { jout.write(entry.str()); }
            jout.end_array();

            jout.member("discovered");

            jout.start_array();
            for (const string_id<map_extra>& entry : discovered) { jout.write(entry.str()); }
            jout.end_array();

            jout.end_object();
        },
        _("auto notes configuration"));
}

void auto_note_settings::load() {
    clear();

    const auto parseJson = [&](JsonIn& jin) {
        jin.start_object();

        while (!jin.end_object()) {
            const std::string name = jin.get_member_name();

            if (name == "enabled") {
                jin.start_array();
                while (!jin.end_array()) {
                    const std::string entry = jin.get_string();
                    autoNoteEnabled.insert(string_id<map_extra>{entry});
                }
            } else if (name == "discovered") {
                jin.start_array();
                while (!jin.end_array()) {
                    const std::string entry = jin.get_string();
                    discovered.insert(string_id<map_extra>{entry});
                }
            } else {
                jin.skip_value();
            }
        }
    };

    if (!get_active_world()->read_from_player_file_json(".ano.json", parseJson, true)) {
        default_initialize();
        save();
    }
}

void auto_note_settings::default_initialize() {
    clear();

    for (auto& extra : MapExtras::mapExtraFactory().get_all()) {
        if (extra.autonote) { autoNoteEnabled.insert(extra.id); }
    }
}

void auto_note_settings::set_discovered(const string_id<map_extra>& mapExtId) {
    discovered.insert(mapExtId);
}

bool auto_note_settings::was_discovered(const string_id<map_extra>& mapExtId) const {
    return discovered.contains(mapExtId);
}

void auto_note_settings::show_gui() {
    auto menu =
        settings_list(_("Auto Notes"), "AUTO_NOTES", {.max_width = 76, .label_percent = 68});
    auto enabled = get_option<bool>("AUTO_NOTES");
    auto map_extras = get_option<bool>("AUTO_NOTES_MAP_EXTRAS");
    const auto set_enabled = [&](bool value) {
        if (value && !enabled) { map_extras = true; }
        enabled = value;
    };
    menu.add_row({_("Global settings"), settings_list::heading{}});
    const auto master = menu.add_row(
        {_("Automatic notes"), settings_list::boolean{[&] { return enabled; }, set_enabled}, [] {
             return _(
                 "Add notes to the map as you explore. Turning this on also enables notes for special encounters.");
         }});
    const auto encounters = menu.add_row(
        {_("Special encounters"),
         settings_list::boolean{[&] { return map_extras; }, [&](bool value) { map_extras = value; }},
         [] {
             return _(
                 "Mark newly discovered encounters when automatic notes are on. Choose which ones to mark for this character below.");
         }});

    auto extras = std::vector<const map_extra*>{};
    for (const auto& extra : MapExtras::mapExtraFactory().get_all()) {
        if (extra.autonote && was_discovered(extra.id)) { extras.push_back(&extra); }
    }
    std::ranges::sort(extras, localized_compare, &map_extra::name);
    auto choices = std::map<int, const map_extra*>{};
    auto draft = autoNoteEnabled;
    const auto set_note = [&](const map_extra& extra, bool value) {
        if (value) {
            draft.insert(extra.id);
        } else {
            draft.erase(extra.id);
        }
    };
    menu.add_row({_("Discovered by this character"), settings_list::heading{}});
    if (extras.empty()) {
        menu.add_row(
            {_("Discover special encounters to list them here."), settings_list::heading{}});
    }
    for (const auto* extra : extras) {
        const auto row = menu.add_row(
            {extra->get_symbol() + "  " + extra->name(),
             settings_list::boolean{[&, extra] { return draft.contains(extra->id); },
                                    [&, extra](bool value) { set_note(*extra, value); }},
             [&, extra] {
                 auto text =
                     colorize(extra->get_symbol(), extra->color) + "  " + extra->description();
                 if (!enabled || !map_extras) {
                     text +=
                         "\n" + std::string(_("Automatic notes for special encounters are off."));
                 }
                 return text;
             }});
        choices.emplace(row, extra);
    }
    const auto set_selected = [&](bool value) {
        const auto row = menu.selection();
        if (row == master) {
            set_enabled(value);
        } else if (row == encounters) {
            map_extras = value;
        } else {
            set_note(*choices.at(row), value);
        }
    };
    menu.add_shortcut({"SWITCH_AUTO_NOTE_OPTION", to_translation("Toggle automatic notes")}, [&] {
        set_enabled(!enabled);
    });
    menu.add_shortcut({"ENABLE_MAPEXTRA_NOTE", to_translation("Enable")}, [&] {
        set_selected(true);
    });
    menu.add_shortcut({"DISABLE_MAPEXTRA_NOTE", to_translation("Disable")}, [&] {
        set_selected(false);
    });
    menu.run();

    const auto global_changed = enabled != get_option<bool>("AUTO_NOTES");
    const auto extras_changed = map_extras != get_option<bool>("AUTO_NOTES_MAP_EXTRAS");
    const auto character_changed = draft != autoNoteEnabled;
    if (!global_changed && !extras_changed && !character_changed) { return; }
    if (!query_yn(_("Save changes to automatic notes?"))) { return; }
    if (global_changed || extras_changed) {
        if (global_changed) { get_options().get_option("AUTO_NOTES").setNext(); }
        if (extras_changed) { get_options().get_option("AUTO_NOTES_MAP_EXTRAS").setNext(); }
        get_options().save();
    }
    if (character_changed) {
        autoNoteEnabled = std::move(draft);
        save();
    }
}

bool auto_note_settings::has_auto_note_enabled(const string_id<map_extra>& mapExtId) const {
    return autoNoteEnabled.contains(mapExtId);
}

} // namespace auto_notes

auto_notes::auto_note_settings& get_auto_notes_settings() {
    static auto_notes::auto_note_settings staticSettings;
    return staticSettings;
}
