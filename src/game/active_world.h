#pragma once

class world;

/// Return the active world, or nullptr when no world is active.
auto get_active_world() -> world*;
