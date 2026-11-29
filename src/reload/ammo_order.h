#pragma once

#include <algorithm>

namespace reload_selection {

struct ammo_rank {
    int rounds;
    int moves;
};

inline auto ammo_precedes(const ammo_rank& lhs, const ammo_rank& rhs) -> bool {
    if ((lhs.rounds != 0) != (rhs.rounds != 0)) { return lhs.rounds != 0; }
    if (lhs.moves != rhs.moves) { return lhs.moves < rhs.moves; }
    return lhs.rounds > rhs.rounds;
}

template <typename Range, typename Projection>
auto stable_order_by_ammo_rank(Range& options, Projection rank) -> void {
    std::ranges::stable_sort(options, ammo_precedes, rank);
}

} // namespace reload_selection
