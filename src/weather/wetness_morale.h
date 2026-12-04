#pragma once

#include "units_temperature.h"
#include "weather.h"

#include <algorithm>
#include <cmath>

namespace wetness_morale {

inline auto temperature_modifier(const units::temperature ambient) -> double {
    const auto fahrenheit = static_cast<int>(units::to_fahrenheit(ambient));
    return -1.0 + 2.0 * std::clamp(fahrenheit, 0, 100) / 100.0;
}

inline auto body_part_contribution(
    const int morale, const units::temperature skin, const double ambient_modifier) -> int {
    const auto bounded_skin = std::clamp(skin, BODYTEMP_COLD, BODYTEMP_HOT);
    const auto skin_modifier =
        (bounded_skin - BODYTEMP_COLD) / ((BODYTEMP_HOT - BODYTEMP_COLD) * 1.0);
    const auto modifier = (ambient_modifier + skin_modifier) / 2;
    return static_cast<int>(morale * (1.0 + (morale < 0 ? std::fabs(modifier) : modifier)) / 4.0);
}

} // namespace wetness_morale
