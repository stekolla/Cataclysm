#pragma once

class item;
namespace item_spawn {
// Mapgen applies fractional rates itself. Map and vehicle rolls round excess copies.
auto category_multiplier(const item& itm) -> float;
auto category_rate(const item& itm) -> float;
} // namespace item_spawn
