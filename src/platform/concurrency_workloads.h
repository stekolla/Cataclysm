#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace concurrency {

enum class workload : std::uint32_t {
    terrain = 0,
    simulation = 1,
    visibility = 2,
    data = 3,
};

auto workload_input_words(workload kind) -> std::size_t;
auto workload_output_words(workload kind) -> std::size_t;

// Each task reads an immutable input buffer and writes a separate output buffer.
// Both spans must have the size returned by the corresponding size function.
auto run_workload(
    workload kind, std::span<const std::uint32_t> input, std::span<std::uint32_t> output,
    std::uint32_t seed, std::uint32_t task_index) -> bool;

} // namespace concurrency
