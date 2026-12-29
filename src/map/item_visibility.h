#pragma once

// The same container rules apply to player sight and world-free previews.
enum class item_visibility { exposed, adjacent, sealed };

constexpr auto item_visibility_for(bool container, bool sealed) -> item_visibility {
    return !container ? item_visibility::exposed
         : sealed     ? item_visibility::sealed
                      : item_visibility::adjacent;
}
