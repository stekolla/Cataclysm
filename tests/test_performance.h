#pragma once

#include <chrono>
#include <iosfwd>
#include <string_view>

namespace test_performance {

enum class operation {
    total,
    initialization,
    data_load,
    world_creation,
    initial_map,
    execution,
    cleanup,
    clear_all_state,
    clear_states,
    clear_map,
    wipe_map_terrain,
    clear_fields,
    clear_items,
    clear_avatar,
    map_cache,
    world_deletion,
    filesystem_setup,
    count
};

extern bool enabled;

class scope {
public:
    explicit scope(operation kind): kind(kind) {
        if (enabled) { start(); }
    }
    ~scope() {
        if (enabled) { finish(); }
    }

    scope(const scope&) = delete;
    auto operator=(const scope&) -> scope& = delete;

private:
    void start();
    void finish();

    operation kind;
    scope* parent;
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::duration child_time;
};

void start_memory_profile(std::ostream& report, bool detailed);
void sample_memory(std::string_view event, std::string_view test = {});

void write_summary(std::ostream* report);

} // namespace test_performance
