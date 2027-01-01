#pragma once

#include "mapgen/mapgen_functions.h"
#include "type_id.h"

class mission;

namespace mission_util {
// Recheck a recovery site without replaying assignment effects or replacing the job.
auto recover_item(mission& job, const itype_id& item_id, const mapgen_update_func& update) -> bool;
} // namespace mission_util
