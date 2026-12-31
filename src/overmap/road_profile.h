#pragma once

#include "coordinates.h"

#include <array>
#include <optional>
#include <string>

class overmapbuffer;
class overmap;
struct oter_t;

namespace property_access {
struct opening;
}

namespace road_network {
enum class road_class;
}

namespace road_profile {

enum class paint { none, dashed_yellow, solid_yellow, bridge };
enum class setting { legacy, rural, urban };
enum class surface {
    roadside,
    pavement,
    yellow,
    solid_ns,
    solid_ew,
    solid_ne,
    solid_es,
    solid_sw,
    solid_wn,
    white_ns,
    white_ew
};

struct edge {
    int first = 0;
    int last = 0;
    paint markings = paint::none;
    bool major = false;
    bool fixed = false;
    road_network::road_class kind{};

    constexpr auto width() const -> int { return last - first; }
};

struct layout {
    layout() = default;
    explicit layout(
        std::array<edge, 4> connections, unsigned diagonal_seams = 0,
        std::array<int, 4> cardinal_bevels = {}, setting location = setting::rural);

    // NESW road edges before diagonal projection or beveling, measured eastward or southward.
    const std::array<edge, 4> edges{};
    const setting location = setting::legacy;

    // NESW bitmask of a through route that outranks every other arm at a junction.
    auto priority_connections() const -> unsigned { return priority; }
    auto is_diagonal() const -> bool { return diagonal != 0; }
    auto at(point local, point absolute_origin) const -> surface;
    auto name() const -> std::string;
    auto sprite() const -> std::string;

private:
    auto diagonal_at(point local, point absolute_origin) const -> surface;

    unsigned diagonal = 0;
    std::array<int, 4> bevels{};
    int arms = 0;
    road_network::road_class strongest{};
    unsigned priority = 0;
    unsigned solid_bend = 0;
    bool bend_centerline = false;
};

auto in_settlement(overmapbuffer& buffer, const tripoint_abs_omt& p) -> bool;
// Check a detached settlement's proposed opening against its built carriageway.
auto serves_vehicle_opening(
    const overmap& om, tripoint_om_omt lot, const property_access::opening& opening) -> bool;
auto vehicle_landing_depth(const layout& profile, const property_access::opening& opening)
    -> std::optional<int>;
auto resolve(
    overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain,
    bool include_diagonal_geometry = true) -> layout;

} // namespace road_profile
