#pragma once

#include "mapgen/map_extras.h"
#include "string_id.h"

#include <unordered_set>

namespace auto_notes {
// Encounter discovery and individual note preferences belong to the character.
class auto_note_settings {
public:
    bool has_auto_note_enabled(const string_id<map_extra>& mapExtId) const;

    void set_discovered(const string_id<map_extra>& mapExtId);

    bool was_discovered(const string_id<map_extra>& mapExtId) const;

public:
    void load();

    bool save();

    void clear();

    void show_gui();

    /// Perform default initialization. This will use the auto note property of
    /// registered map extras in order to determine their enable status.
    void default_initialize();

private:
    /// This set contains the ID strings of all map extras that have auto note enabled.
    std::unordered_set<string_id<map_extra>> autoNoteEnabled;

    /// This set contains the ID strings of all map extras that were already encountered by the
    /// player. This is used in order to avoid spoilers in the GUI.
    std::unordered_set<string_id<map_extra>> discovered;
};
} // namespace auto_notes

auto_notes::auto_note_settings& get_auto_notes_settings();
