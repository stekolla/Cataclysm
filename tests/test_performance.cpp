#include "test_performance.h"

#include "json.h"
#include "output.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <ostream>

namespace test_performance {

bool enabled = false;

namespace {

using duration = std::chrono::steady_clock::duration;

struct timings {
    unsigned calls = 0;
    duration inclusive{};
    duration exclusive{};
    duration maximum{};
};

constexpr std::array names{
    "total",           "initialization", "data_load",        "world_creation",
    "initial_map",     "execution",      "cleanup",          "clear_all_state",
    "clear_states",    "clear_map",      "wipe_map_terrain", "clear_fields",
    "clear_items",     "clear_avatar",   "map_cache",        "world_deletion",
    "filesystem_setup"};
static_assert(names.size() == static_cast<std::size_t>(operation::count));
std::array<timings, names.size()> statistics;
scope* active = nullptr;

auto seconds(duration elapsed) -> double { return std::chrono::duration<double>(elapsed).count(); }

} // namespace

void scope::start() {
    started = std::chrono::steady_clock::now();
    child_time = duration::zero();
    parent = active;
    active = this;
}

void scope::finish() {
    const auto elapsed = std::chrono::steady_clock::now() - started;
    auto& stats = statistics[static_cast<std::size_t>(kind)];
    ++stats.calls;
    stats.inclusive += elapsed;
    stats.exclusive += elapsed - child_time;
    stats.maximum = std::max(stats.maximum, elapsed);
    active = parent;
    if (parent) { parent->child_time += elapsed; }
}

void write_summary(std::ostream* report) {
    const auto total = seconds(statistics[0].inclusive);
    cata_printf("\nTest performance summary (seconds)\n");
    cata_printf("%-22s %8s %11s %11s %11s %11s %10s\n", "Operation", "Calls", "Inclusive",
                "Exclusive", "Average", "Maximum", "Own %");
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto& stats = statistics[i];
        if (stats.calls == 0) { continue; }
        const auto own_percent = total > 0 ? 100 * seconds(stats.exclusive) / total : 0;
        if (report) {
            JsonOut json(*report);
            json.start_object();
            json.member("operation", names[i]);
            json.member("calls", stats.calls);
            json.member("inclusive_seconds", seconds(stats.inclusive));
            json.member("exclusive_seconds", seconds(stats.exclusive));
            json.member("average_seconds", seconds(stats.inclusive) / stats.calls);
            json.member("maximum_seconds", seconds(stats.maximum));
            json.member("exclusive_percent", own_percent);
            json.end_object();
            *report << '\n';
        }
        cata_printf(
            "%-22s %8u %11.6f %11.6f %11.6f %11.6f %9.2f%%\n", names[i], stats.calls,
            seconds(stats.inclusive), seconds(stats.exclusive),
            seconds(stats.inclusive) / stats.calls, seconds(stats.maximum), own_percent);
    }
}

} // namespace test_performance
