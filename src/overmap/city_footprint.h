#pragma once

#include "coordinates.h"
#include "cuboid_rectangle.h"

#include <array>
#include <span>

struct city;

namespace citygen {

class development_footprint {
public:
    development_footprint(const city& town, point_abs_om area);

    auto bounds() const -> half_open_rectangle<point_om_omt> { return bounds_; }
    auto contains(point_om_omt p) const -> bool;
    auto distance_to(point_om_omt p) const -> int;
    auto within_gap(const development_footprint& other, int gap) const -> bool;
    auto owns(std::span<const city> towns, point_om_omt p) const -> bool;

private:
    point_om_omt center_;
    point_abs_om area_;
    std::array<half_open_rectangle<point_om_omt>, 3> rectangles_{};
    half_open_rectangle<point_om_omt> bounds_;
};

} // namespace citygen
