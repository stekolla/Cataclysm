#pragma once

#include "coordinates.h"
#include "memory_fast.h"

#include <functional>

class game;

namespace game_ui {

class terrain_draw_callback {
public:
    terrain_draw_callback(const std::function<void()>& cb);
    ~terrain_draw_callback();
    auto operator()() -> void;

private:
    friend class ::game;
    std::function<void()> cb;
    bool added = false;
};

/// Register an overlay and keep it active for as long as its returned handle is held.
auto add_terrain_draw_callback(const std::function<void()>& cb)
    -> shared_ptr_fast<terrain_draw_callback>;

/// Draw a trail from the avatar to an offset from their position.
auto draw_trail_to_square(const tripoint_rel_ms& offset, bool draw_marker) -> void;

} // namespace game_ui
