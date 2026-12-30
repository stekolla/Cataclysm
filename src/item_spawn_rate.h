#pragma once

#include "detached_ptr.h"
#include "item.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <vector>

namespace item_spawn {
using batch = std::vector<detached_ptr<item>>;

auto rate() -> float;
auto quantity(int charges, int capacity = std::numeric_limits<int>::max()) -> int;

enum class source { loot, death_drop, carried_weapon };
void sample(batch& items, float fraction, source origin, bool extra);

// Roll only the contents. The caller owns the target and any surrounding world effects.
template <typename Roll> auto generate(Roll roll, source origin = source::loot) -> batch {
    const auto multiplier = rate();
    auto items = roll();
    if (multiplier < 1.0f) {
        sample(items, multiplier, origin, false);
    } else if (multiplier > 1.0f && origin != source::carried_weapon) {
        auto extra = roll();
        sample(extra, multiplier - 1.0f, origin, true);
        std::ranges::move(extra, std::back_inserter(items));
    }
    return items;
}
} // namespace item_spawn
