#pragma once

#include "coordinates.h"
#include "type_id.h"
#include "utils/scoped_rng.h"

#include <array>
#include <optional>

namespace mapgen_rng {
// Keep these domains stable. Selection can run before dispatch to a worker,
// and postprocessing can run after the constructor has been destroyed.
enum class domain : unsigned {
    selection,
    layout,
    extras,
    population,
    postprocess,
    special,
    loot,
    vehicles,
    encounters,
    count
};

auto seed(const dimension_id& dimension, const tripoint_abs_omt& position, domain category)
    -> unsigned;

// Only live initial generation installs these counters. Scratch maps and later
// gameplay updates keep the caller's random stream.
class placements {
public:
    explicit placements(unsigned seed): base(seed) {}
    auto next(domain category) -> std::optional<scoped_rng>;

private:
    unsigned base;
    std::array<unsigned, static_cast<unsigned>(domain::count)> counters{};
};
} // namespace mapgen_rng
