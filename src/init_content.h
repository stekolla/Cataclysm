#pragma once

#include "type_id.h"

#include <vector>

class loading_ui;

namespace init {
/// Load and finalize content packs in dependency order without loading a world.
void load_content_packs(loading_ui& ui, const std::vector<mod_id>& packs);
} // namespace init
