#pragma once

class game;

namespace zone_editor {

auto show(game& session) -> void;
auto is_open(const game& session) -> bool;
auto overlay_enabled(const game& session) -> bool;
auto toggle_overlay(game& session) -> void;
auto submap_grid_enabled(const game& session) -> bool;

} // namespace zone_editor
