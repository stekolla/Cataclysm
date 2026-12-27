#pragma once

#include "coordinates.h"

#include <functional>
#include <map>
#include <set>

class overmap;

namespace road_network {

enum class road_class { unclassified, local, collector, arterial };

using edge = std::pair<tripoint_om_omt, tripoint_om_omt>;
using components = std::map<tripoint_om_omt, int>;

auto canonical_edge(tripoint_om_omt a, tripoint_om_omt b) -> edge;
auto is_road(const overmap& om, tripoint_om_omt p) -> bool;
auto linked(const overmap& om, tripoint_om_omt a, tripoint_om_omt b) -> bool;
auto exits_at(const overmap& om, tripoint_om_omt p) -> bool;
auto reachable(const overmap& om, tripoint_om_omt start) -> std::set<tripoint_om_omt>;
auto label_components(const overmap& om) -> components;
auto destination_components(const overmap& om, const components& roads) -> std::set<int>;

} // namespace road_network
