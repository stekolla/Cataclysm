#pragma once

#include "units.h"

// Temperature constants.
namespace temperatures {

/// Average annual temperature used for climate, weather and temperature calculation.
constexpr units::temperature annual_average = 6_c;

// temperature at which something starts is considered HOT.
constexpr units::temperature hot = 38_c;

// the "normal" temperature midpoint between cold and hot.
constexpr units::temperature normal = 21_c;

// Temperature inside an active fridge
constexpr units::temperature fridge = 2_c;

// Temperature at which things are considered "cold".
constexpr units::temperature cold = 5_c;

// Temperature inside an active freezer.
constexpr units::temperature freezer = -5_c;

// Temperature in which water freezes.
constexpr units::temperature freezing = 0_c;

// Arbitrary constant for root cellar temperature
constexpr units::temperature root_cellar = annual_average;
} // namespace temperatures
