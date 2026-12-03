#pragma once

#include "coordinates.h"
#include "type_id.h"

template <typename T> class detached_ptr;
class item;
class map;

namespace map_mutation_hooks {

struct furniture_changed_options {
    const tripoint_abs_ms& p;
    const furn_id& old_furniture;
    const furn_id& new_furniture;
};

auto on_furniture_changed(const furniture_changed_options& options) -> void;

struct item_placement_options {
    map& here;
    const tripoint_abs_ms& p;
    const tripoint_bub_ms& local;
    detached_ptr<item>& item_to_place;
};

auto prepare_item_for_placement(const item_placement_options& options) -> bool;

} // namespace map_mutation_hooks
