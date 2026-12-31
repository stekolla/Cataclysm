#include "coordinates.h"
#include "game_constants.h"
#include "overmap/overmap_noise.h"

#include <array>
#include <emscripten.h>

// A small Wasm module that needs neither the game runtime nor packaged data.
// The main browser thread and every worker call the same noise functions.
namespace {
constexpr int channels = 3;
std::array<float, OMAPX * OMAPY * channels> samples;
} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE auto cataclysm_overmap_noise_sample_count() -> int {
    return static_cast<int>(samples.size());
}

extern "C" EMSCRIPTEN_KEEPALIVE auto cataclysm_sample_overmap_noise(
    unsigned int seed, int area_x, int area_y) -> const float* {
    const auto origin = project_to<coords::omt>(point_abs_om(area_x, area_y));
    const auto forest = om_noise::om_noise_layer_forest(origin, seed);
    const auto floodplain = om_noise::om_noise_layer_floodplain(origin, seed);
    const auto lake = om_noise::om_noise_layer_lake(origin, seed);
    auto write = samples.begin();
    for (int y = 0; y < OMAPY; ++y) {
        for (int x = 0; x < OMAPX; ++x) {
            const auto tile = point_om_omt(x, y);
            *write++ = forest.noise_at(tile);
            *write++ = floodplain.noise_at(tile);
            *write++ = lake.noise_at(tile);
        }
    }
    return samples.data();
}
