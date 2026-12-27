#include "overmap_noise.h"

#include "math/simplexnoise.h"

#include <algorithm>
#include <cmath>

namespace om_noise {

auto om_noise_layer_forest::noise_at(const point_om_omt& local_omt_pos) const -> float {
    const point_abs_omt p = global_omt_pos(local_omt_pos);
    float r = scaled_octave_noise_3d(8, 0.5, 0.03, 0, 1, p.x(), p.y(), get_seed());
    r = std::pow(r, 2.0f);

    float d = scaled_octave_noise_3d(12, 0.5, 0.07, 0, 1, p.x(), p.y(), get_seed());
    d = std::pow(d, 3.0f);

    return std::max(0.0f, r - d * 0.5f);
}

auto om_noise_layer_floodplain::noise_at(const point_om_omt& local_omt_pos) const -> float {
    const point_abs_omt p = global_omt_pos(local_omt_pos);
    float r = scaled_octave_noise_3d(8, 0.5, 0.05, 0, 1, p.x(), p.y(), get_seed());
    r = std::pow(r, 2.0f);
    return r;
}

auto om_noise_layer_lake::noise_at(const point_om_omt& local_omt_pos) const -> float {
    const point_abs_omt p = global_omt_pos(local_omt_pos);
    float r = scaled_octave_noise_3d(16, 0.5, 0.002, 0, 1, p.x(), p.y(), get_seed());
    r = std::pow(r, 4.0f);
    return r;
}

auto om_noise_layer_lake::above(const point_om_omt& local_omt_pos, double threshold) const -> bool {
    const auto p = global_omt_pos(local_omt_pos);
    constexpr float amplitude_sum = 2 - 1.0f / 32768;
    float total = 0;
    float frequency = 0.002f;
    float amplitude = 1;
    for (int octave = 0; octave < 16; ++octave) {
        total +=
            raw_noise_3d(p.x() * frequency, p.y() * frequency, get_seed() * frequency) * amplitude;
        frequency *= 2;
        amplitude *= .5f;
        if (octave >= 3 && octave < 15) {
            // Four corners contribute 32 * sqrt(2) * r * (0.6 - r*r)^4 each;
            // their combined absolute bound is below 4. Allow for float rounding too.
            const auto upper =
                std::abs(.5 + (.5 / amplitude_sum) * total) + 4 * amplitude / amplitude_sum + 1e-5;
            const auto squared = upper * upper;
            if (squared * squared < threshold) { return false; }
        }
    }
    const float scaled = total / amplitude_sum / 2 + .5f;
    return std::pow(scaled, 4.0f) > threshold;
}

} // namespace om_noise
