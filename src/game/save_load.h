#pragma once

struct WORLDINFO;
class save_t;

namespace save_load {

/// Start a session from the title screen and discard it if loading fails.
auto load_from_title(WORLDINFO& world, const save_t& save) -> bool;

/// Save the active game and return whether the save completed.
auto save_active_game(bool quitting) -> bool;

} // namespace save_load
