#include "concurrency_workloads.h"

#include "coordinates.h"
#include "game_constants.h"
#include "overmap/overmap_noise.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <vector>
#include <zlib.h>

namespace concurrency {

namespace {

constexpr std::size_t terrain_words = OMAPX * OMAPY * 3;
constexpr int scent_width = 81;
constexpr int scent_stride = scent_width + 2;
constexpr int visibility_width = 128;
constexpr std::size_t compression_words = 65536;
constexpr std::size_t compressed_words = compression_words + 1024 + 1;

void sample_terrain(std::span<std::uint32_t> output, std::uint32_t seed, std::uint32_t task_index) {
    // Match the row-major order of the standalone 5 x 5 overmap sampler.
    const auto area_x = static_cast<int>(task_index % 5) - 2;
    const auto area_y = static_cast<int>((task_index / 5) % 5) - 2;
    const auto origin = project_to<coords::omt>(point_abs_om(area_x, area_y));
    const auto forest = om_noise::om_noise_layer_forest(origin, seed);
    const auto floodplain = om_noise::om_noise_layer_floodplain(origin, seed);
    const auto lake = om_noise::om_noise_layer_lake(origin, seed);
    auto write = output.begin();
    for (int y = 0; y < OMAPY; ++y) {
        for (int x = 0; x < OMAPX; ++x) {
            const auto tile = point_om_omt(x, y);
            *write++ = std::bit_cast<std::uint32_t>(forest.noise_at(tile));
            *write++ = std::bit_cast<std::uint32_t>(floodplain.noise_at(tile));
            *write++ = std::bit_cast<std::uint32_t>(lake.noise_at(tile));
        }
    }
}

auto scent_value(std::uint32_t tile) -> int { return static_cast<int>(tile & 0xffffu); }

auto scent_transfer(std::uint32_t tile) -> int {
    const auto sample = (tile >> 16) & 0xffu;
    if (sample < 16) { return 0; }
    if (sample < 32) { return 1; }
    return 5;
}

void diffuse_scent(std::span<const std::uint32_t> input, std::span<std::uint32_t> output) {
    // The two scent-map passes over a packed 83 x 83 snapshot, with a one-tile halo.
    // This fixture has neither vehicle diagonal obstructions nor map write-back.
    struct column_sum {
        int scent;
        int transfer;
    };
    auto columns = std::vector<column_sum>(scent_width * scent_stride);
    for (int y = 0; y < scent_width; ++y) {
        for (int x = 0; x < scent_stride; ++x) {
            auto& column = columns[y * scent_stride + x];
            for (int dy = 0; dy < 3; ++dy) {
                const auto tile = input[(y + dy) * scent_stride + x];
                const auto transfer = scent_transfer(tile);
                column.scent += scent_value(tile) * transfer;
                column.transfer += transfer;
            }
        }
    }
    for (int y = 0; y < scent_width; ++y) {
        for (int x = 0; x < scent_width; ++x) {
            const auto column = y * scent_stride + x;
            const auto neighbors =
                columns[column].transfer + columns[column + 1].transfer
                + columns[column + 2].transfer;
            const auto weighted_scent =
                columns[column].scent + columns[column + 1].scent + columns[column + 2].scent;
            const auto tile = input[column + scent_stride + 1];
            const auto original = scent_value(tile);
            const auto transfer = scent_transfer(tile);
            const auto retained =
                original * (250 - neighbors * transfer)
                - original * transfer * (45 - neighbors) / 5;
            output[y * scent_width + x] = (retained + weighted_scent * transfer) / 250;
        }
    }
}

auto light_at(std::span<const std::uint32_t> input, int target_x, int target_y) -> std::uint32_t {
    constexpr int source = visibility_width / 2;
    int x = source;
    int y = source;
    const int dx = std::abs(target_x - x);
    const int dy = std::abs(target_y - y);
    const int step_x = x < target_x ? 1 : -1;
    const int step_y = y < target_y ? 1 : -1;
    int error = dx - dy;
    int light = 255 - 2 * std::max(dx, dy);
    while (x != target_x || y != target_y) {
        if (x != source || y != source) {
            const auto transparency = input[y * visibility_width + x] & 0xffu;
            if (transparency < 16) { return 0; }
            if (transparency < 32) { light -= 8; }
            if (light <= 0) { return 0; }
        }
        const int doubled_error = 2 * error;
        if (doubled_error > -dy) {
            error -= dy;
            x += step_x;
        }
        if (doubled_error < dx) {
            error += dx;
            y += step_y;
        }
    }
    return light;
}

void prepare_visibility(std::span<const std::uint32_t> input, std::span<std::uint32_t> output) {
    // A single level with line-of-sight and attenuation over a packed transparency grid.
    // This proxy measures snapshot costs without depending on live map or lighting caches.
    for (int y = 0; y < visibility_width; ++y) {
        for (int x = 0; x < visibility_width; ++x) {
            output[y * visibility_width + x] = light_at(input, x, y);
        }
    }
}

auto compress_snapshot(std::span<const std::uint32_t> input, std::span<std::uint32_t> output)
    -> bool {
    auto payload = std::as_writable_bytes(output.subspan(1));
    const auto bytes = std::as_bytes(input);
    uLongf compressed_size = payload.size();
    const int result = compress2(
        reinterpret_cast<Bytef*>(payload.data()), &compressed_size,
        reinterpret_cast<const Bytef*>(bytes.data()), bytes.size(), Z_BEST_SPEED);
    if (result != Z_OK) { return false; }
    output.front() = static_cast<std::uint32_t>(compressed_size);
    // The comparison uses full buffers, so make unused capacity deterministic.
    std::ranges::fill(payload.subspan(compressed_size), std::byte{0});
    return true;
}

} // namespace

auto workload_input_words(workload kind) -> std::size_t {
    switch (kind) {
        case workload::terrain:
            return 0;
        case workload::simulation:
            return scent_stride * scent_stride;
        case workload::visibility:
            return visibility_width * visibility_width;
        case workload::data:
            return compression_words;
    }
    return 0;
}

auto workload_output_words(workload kind) -> std::size_t {
    switch (kind) {
        case workload::terrain:
            return terrain_words;
        case workload::simulation:
            return scent_width * scent_width;
        case workload::visibility:
            return visibility_width * visibility_width;
        case workload::data:
            return compressed_words;
    }
    return 0;
}

auto run_workload(
    workload kind, std::span<const std::uint32_t> input, std::span<std::uint32_t> output,
    std::uint32_t seed, std::uint32_t task_index) -> bool {
    if (input.size() != workload_input_words(kind)
        || output.size() != workload_output_words(kind)) {
        return false;
    }
    switch (kind) {
        case workload::terrain:
            sample_terrain(output, seed, task_index);
            return true;
        case workload::simulation:
            diffuse_scent(input, output);
            return true;
        case workload::visibility:
            prepare_visibility(input, output);
            return true;
        case workload::data:
            return compress_snapshot(input, output);
    }
    return false;
}

} // namespace concurrency
