#pragma once

#include "type_id.h"

/// Check the game's current dimension, independently of any map's bound dimension.
/// Returns false when no game exists.
auto is_current_dimension(const dimension_id& id) -> bool;
