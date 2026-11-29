#include "reload_selection.h"

#include "ammo_order.h"
#include "item.h"
#include "player.h"

#include <utility>

namespace reload_selection {
auto order_ammo(std::vector<item_reload_option>& options) -> void {
    stable_order_by_ammo_rank(options, [](const auto& option) -> ammo_rank {
        return {.rounds = option.ammo->ammo_remaining(), .moves = option.moves()};
    });
}

auto prepare(const player& who, item& base, selection_options options) -> selection_result {
    auto discovery = reload::discover_ammo(who, base, options.discovery);
    if (discovery.options.empty() && !base.is_holster()) {
        if (!base.is_magazine() && !base.magazine_integral() && !base.magazine_current()) {
            return {.outcome = selection_outcome::missing_magazine};
        }
        if (discovery.ammo_match_found) {
            return {.outcome = selection_outcome::nothing_to_reload};
        }
        return {.outcome = selection_outcome::missing_ammunition};
    }

    order_ammo(discovery.options);
    if (!options.prompt && discovery.options.size() == 1) {
        return {.outcome = selection_outcome::automatic, .selected = discovery.options.front()};
    }

    return prepare(who, std::move(discovery.options));
}

auto prepare(const player& who, std::vector<item_reload_option> options) -> selection_result {
    if (options.empty()) { return {.outcome = selection_outcome::empty_supplied}; }
    if (who.is_npc()) {
        return {.outcome = selection_outcome::automatic, .selected = options.front()};
    }
    return {.outcome = selection_outcome::interaction_required, .options = std::move(options)};
}
} // namespace reload_selection
