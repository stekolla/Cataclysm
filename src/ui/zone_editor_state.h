#pragma once

#include "ui/zone_editor.h"

class zone_editor_state {
public:
    bool overlay_enabled = false;
    bool open = false;
    bool submap_grid_enabled = false;

    auto show(game& session) -> void;
};
