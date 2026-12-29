#pragma once

#include "type_id.h"

#include <vector>

class loading_ui;
class mod_manager;

namespace init {
/// Definitions are also available to tools that never create a world factory.
auto content_catalog() -> const mod_manager&;
/// Load and finalize content packs in dependency order without loading a world.
void load_content_packs(loading_ui& ui, const std::vector<mod_id>& packs);
} // namespace init
