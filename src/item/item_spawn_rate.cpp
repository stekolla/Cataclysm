#include "item_spawn_rate.h"

#include "flag.h"
#include "options.h"
#include "rng.h"

#include <algorithm>

namespace item_spawn {
auto rate() -> float { return get_option<float>("ITEM_SPAWNRATE"); }

auto quantity(int charges, int capacity) -> int {
    return roll_remainder(std::clamp(
        static_cast<double>(charges) * rate(), 0.0, static_cast<double>(std::max(0, capacity))));
}

void sample(batch& items, float fraction, source origin, bool extra) {
    const auto protected_drop = [origin](const auto& it) {
        return origin != source::loot && it->has_item_with([](const item& part) {
            return part.has_flag(flag_MISSION_ITEM);
        });
    };
    if (extra) {
        std::erase_if(items, [&](const auto& it) {
            return protected_drop(it) || it->is_artifact() || it->is_relic();
        });
        if (fraction == 1.0f) { return; }
    }
    // At each step every remaining ordinary object has the same chance of taking
    // one of the remaining slots. Preserve the authored order of the survivors.
    int remaining = items.size();
    if (!extra && origin != source::loot) {
        remaining -= std::ranges::count_if(items, protected_drop);
    }
    int slots = roll_remainder(remaining * static_cast<double>(fraction));
    std::erase_if(items, [&](const auto& it) {
        if (!extra && protected_drop(it)) { return false; }
        const bool keep = slots == remaining || (slots > 0 && rng(1, remaining) <= slots);
        --remaining;
        if (keep) { --slots; }
        return !keep;
    });
}
} // namespace item_spawn
