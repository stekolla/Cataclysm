#pragma once

#include "type_id.h"

#include <string>
#include <vector>

class loading_ui;
class mod_manager;

namespace init {
/// Called once after paths are set. Only the test runner supplies a fixture directory.
void initialize_content_catalog(const std::string& fixture_dir = {});
/// Definitions are also available to tools that never create a world factory.
auto content_catalog() -> const mod_manager&;
/// Share the directory traversal with gameplay data without loading definitions.
auto content_title_files(const std::string& root) -> const std::vector<std::string>&;
/// Load and finalize content packs in dependency order without loading a world.
void load_content_packs(loading_ui& ui, const std::vector<mod_id>& packs);
} // namespace init
