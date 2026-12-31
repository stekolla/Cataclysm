#pragma once

#include "coordinates.h"
#include "int_id.h"
#include "string_id.h"
#include "type_id.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

class JsonIn;
class JsonOut;
class overmapbuffer;

class overmap;
struct planned_special_geometry;
class JsonObject;
// Primary world only. Publish the region before character selection, then read it
// without touching the live overmap buffer or player discovery state.
namespace regional_plan {
inline constexpr int radius = 2;
struct placement_failure: std::runtime_error {
    using std::runtime_error::runtime_error;
    placement_failure(const std::string& message, const overmap_special_id& site)
        : std::runtime_error(message),
          failed_site(site) {}
    std::optional<overmap_special_id> failed_site;
};
auto placement_revision() -> int;
// A start supplied by the fallback pass must replay its exact footprint.
// A fresh search can choose another valid candidate when the map is visited.
struct start_reservation {
    overmap_special_id id;
    tripoint_om_omt origin;
    int rotation = 0;
    unsigned int seed = 0;
    point_om_omt town;
    int size = -1;
    std::vector<std::pair<tripoint_om_omt, oter_id>> preparation;
    std::shared_ptr<const planned_special_geometry> geometry;
    void serialize(JsonOut& out) const;
    void deserialize(const JsonObject& obj);
    void apply(overmap& area) const;
};
void reserve_starts(
    overmap& area, tripoint_abs_omt center, std::map<start_location_id, tripoint_abs_omt>& starts,
    std::vector<start_reservation>& placements);
void record_prepared_start(start_reservation placement);
void apply_start_reservations(overmap& area);
void prepare(overmapbuffer& buffer);
auto prepare_nearby_area(point_abs_om pos) -> bool;

void prepare_reveal(point_abs_om pos);
void reset();
auto ready() -> bool;
auto terrain(tripoint_abs_omt p) -> std::optional<oter_id>;
auto origin(const overmap_special_id& id) -> std::optional<tripoint_abs_omt>;
auto special_at(tripoint_abs_omt p) -> std::optional<overmap_special_id>;
auto start(const start_location_id& id) -> std::optional<tripoint_abs_omt>;
void visit_special_tiles(const std::function<void(tripoint_abs_omt, oter_id)>& visit);
auto tiles(const overmap_special_id& id) -> std::vector<tripoint_abs_omt>;
void serialize(JsonOut& out);
void deserialize(JsonIn& in);
} // namespace regional_plan
