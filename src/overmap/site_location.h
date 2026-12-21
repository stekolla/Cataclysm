#pragma once

#include "coordinates.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

class overmap_special;
class overmapbuffer;

namespace overmap_site {

struct anchor {
    std::string id;
    tripoint_rel_omt tile;
    std::optional<point_omt_ms> square;
    std::string role;
};

struct instance {
    const overmap_special& definition;
    tripoint_abs_omt origin;
    int turns;
    std::vector<tripoint_abs_omt> tiles;

    auto find_anchor(std::string_view id) const -> const anchor*;
    auto tile_at(const anchor& landmark) const -> tripoint_abs_omt;
    auto square_at(const anchor& landmark) const -> std::optional<tripoint_abs_ms>;
};

// Reads existing overmaps only. Ambiguous and non-fixed footprints have no exact transform.
auto find_fixed(overmapbuffer& buffer, const tripoint_abs_omt& tile) -> std::optional<instance>;
auto special_at_existing(overmapbuffer& buffer, const tripoint_abs_omt& tile)
    -> const overmap_special*;

} // namespace overmap_site
