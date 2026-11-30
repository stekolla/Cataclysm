#pragma once

namespace save_load {

/// Save the active game and return whether the save completed.
auto save_active_game(bool quitting) -> bool;

} // namespace save_load
