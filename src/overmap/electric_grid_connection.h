#pragma once

#include "coordinates.h"
#include "ret_val.h"

#include <string>

class Character;
class overmapbuffer;

namespace electric_grid {

struct connection_preview {
    bool valid = false;
    bool same_grid = false;
    unsigned cost_multiplier = 0;
    std::string summary;
    std::string requirements;
    std::string error;
};

auto evaluate_connection(
    overmapbuffer& buffer, Character& who, const tripoint_abs_omt& lhs, const tripoint_abs_omt& rhs)
    -> connection_preview;
auto establish_connection(
    overmapbuffer& buffer, Character& who, const tripoint_abs_omt& lhs, const tripoint_abs_omt& rhs)
    -> ret_val<bool>;

} // namespace electric_grid
