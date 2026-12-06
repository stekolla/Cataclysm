#include "test_performance.h"

#include "json.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#include "output.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>

#if defined(__linux__) && defined(__GLIBC__)
#    include <malloc.h>
#endif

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
std::ostream* memory_report = nullptr;
bool detailed_memory = false;
std::chrono::steady_clock::time_point memory_started;

#if defined(__linux__)
void read_memory_fields(JsonOut& json, const char* path) {
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);) {
        const auto key = line.substr(0, line.find(':'));
        if (key != "VmRSS" && key != "VmHWM" && key != "VmSize" && key != "Pss"
            && key != "Private_Dirty") {
            continue;
        }
        std::istringstream value(line.substr(key.size() + 1));
        unsigned long long kib;
        if (value >> kib) { json.member(key + "_bytes", kib * 1024); }
    }
}
#endif

auto seconds(duration elapsed) -> double { return std::chrono::duration<double>(elapsed).count(); }

} // namespace

void start_memory_profile(std::ostream& report, bool detailed) {
    memory_report = &report;
    detailed_memory = detailed;
    memory_started = std::chrono::steady_clock::now();
    sample_memory("process_start");
}

void sample_memory(std::string_view event, std::string_view test) {
    if (!memory_report) { return; }
    JsonOut json(*memory_report);
    json.start_object();
    json.member("memory_event", std::string(event));
    json.member("elapsed_seconds", seconds(std::chrono::steady_clock::now() - memory_started));
    if (!test.empty()) { json.member("test", std::string(test)); }
#if defined(__linux__)
    read_memory_fields(json, "/proc/self/status");
    if (detailed_memory) {
        read_memory_fields(json, "/proc/self/smaps_rollup");
#    if defined(__GLIBC_PREREQ)
#        if __GLIBC_PREREQ(2, 33)
        const auto heap = mallinfo2();
        json.member("allocator_arena_in_use_bytes", heap.uordblks);
        json.member("allocator_arena_free_bytes", heap.fordblks);
        json.member("allocator_mmap_bytes", heap.hblkhd);
#        endif
#    endif
    }
#endif
    std::size_t submaps = 0;
    MAPBUFFER_REGISTRY.for_each([&](const dimension_id&, const mapbuffer& buffer) {
        submaps += buffer.loaded_submap_count();
    });
    json.member("loaded_submaps", submaps);
    json.end_object();
    *memory_report << std::endl;
}

void scope::start() {
    if (kind == operation::clear_states && detailed_memory) { sample_memory("before_state_reset"); }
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
    if (kind == operation::clear_states && detailed_memory) { sample_memory("after_state_reset"); }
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
