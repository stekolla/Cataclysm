#pragma once

#include "coordinates.h"

#include <array>
#include <string>

class overmapbuffer;
struct oter_t;

namespace road_profile {

enum class paint { none, dashed_yellow, solid_yellow, bridge };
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

    constexpr auto width() const -> int { return last - first; }
};

struct layout {
    layout() = default;
    explicit layout(std::array<edge, 4> connections);

    // North, east, south, west. Offsets increase eastward or southward on both sides of a seam.
    const std::array<edge, 4> edges{};
    const bool rural = false;

    // NESW bitmask of a through route that outranks every other arm at a junction.
    auto priority_connections() const -> unsigned { return priority; }
    auto at(point local, point absolute_origin) const -> surface;
    auto name() const -> std::string;
    auto sprite() const -> std::string;

private:
    int arms = 0;
    int highest_rank = 0;
    unsigned priority = 0;
    unsigned solid_bend = 0;
    bool bend_centerline = false;
};

auto in_settlement(overmapbuffer& buffer, const tripoint_abs_omt& p) -> bool;
auto resolve(overmapbuffer& buffer, const tripoint_abs_omt& p, const oter_t& terrain) -> layout;

} // namespace road_profile
