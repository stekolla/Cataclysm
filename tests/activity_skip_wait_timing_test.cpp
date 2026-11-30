#include "../src/map/map.h"
#include "../src/map/mapbuffer.h"
#include "../src/map/submap.h"
#include "../src/map/submap_fields.h"
#include "action_time_scale.h"
#include "activity_skip_wait_helpers.h"
#include "avatar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "clzones.h"
#include "game.h"
#include "options.h"
#include "state_helpers.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

auto env_or(const char* name, const std::string& fallback) -> std::string {
    const auto* value = std::getenv(name);
    return value ? value : fallback;
}

/// Parses "NAME=value,NAME=value" into option overrides.
auto override_options(const std::string& list) -> std::vector<std::unique_ptr<override_option>> {
    auto overrides = std::vector<std::unique_ptr<override_option>>{};
    for (auto pos = std::size_t{0}; pos < list.size();) {
        const auto end = std::min(list.find(',', pos), list.size());
        const auto pair = list.substr(pos, end - pos);
        const auto eq = pair.find('=');
        REQUIRE(eq != std::string::npos);
        overrides.push_back(
            std::make_unique<override_option>(pair.substr(0, eq), pair.substr(eq + 1)));
        pos = end + 1;
    }
    return overrides;
}

constexpr auto fire_width = 24;
constexpr auto fire_origin = point{48, 48};

auto setup_fire(const point origin) -> void {
    auto& here = get_map();
    const auto pavement = ter_id("t_pavement");
    for (auto x = -1; x <= fire_width; ++x) {
        for (auto y = -1; y <= fire_width; ++y) {
            const auto p = tripoint_bub_ms(origin.x + x, origin.y + y, 0);
            here.ter_set(p, pavement);
            if (x >= 0 && x < fire_width && y >= 0 && y < fire_width) {
                REQUIRE(here.add_field(p, fd_fire, 3, -20_minutes));
            }
        }
    }
}

auto profile_fire_phases() -> void {
    auto& here = get_map();
    auto& mb = here.get_mapbuffer();
    const auto tick = action_time_scale::scoped_calendar_turns_this_tick{1};
    using clock = std::chrono::steady_clock;
    auto fields = clock::duration{};
    auto caches = clock::duration{};
    constexpr auto turns = 60;
    const auto source = tripoint_bub_ms(fire_origin.x, fire_origin.y, 0);
    here.build_map_cache(0);
    for (auto turn = 0; turn < turns; ++turn) {
        calendar::turn += 1_turns;
        // Model one changing light source per tick while keeping the ground fires lit.
        here.set_field_intensity(source, fd_fire, 2 + turn % 2);
        const auto start = clock::now();
        mb.for_each_simulated_submap([&](const tripoint_abs_sm& pos, submap& sm) {
            if (sm.field_count > 0) { process_fields_in_submap(dimension_id{}, sm, pos, mb); }
        });
        const auto after_fields = clock::now();
        here.build_map_cache(0);
        fields += after_fields - start;
        caches += clock::now() - after_fields;
    }
    for (auto x = 0; x < fire_width; ++x) {
        for (auto y = 0; y < fire_width; ++y) {
            REQUIRE(
                here.get_field_intensity(
                    tripoint_bub_ms(fire_origin.x + x, fire_origin.y + y, 0), fd_fire)
                > 0);
        }
    }
    using milliseconds = std::chrono::duration<double, std::milli>;
    auto airborne_tiles = 0;
    mb.for_each_simulated_submap([&](const tripoint_abs_sm& pos, submap& sm) {
        if (pos.z() <= 0) { return; }
        for (const auto local : sm.field_cache) {
            if (sm.get_field(local).find_field(fd_fire)) { ++airborne_tiles; }
        }
    });
    std::printf(
        "PROFILE fire phases ground_tiles=%d airborne_tiles=%d turns=%d fields_ms_per_turn=%.4f "
        "caches_ms_per_turn=%.4f\n",
        fire_width * fire_width, airborne_tiles, turns, milliseconds(fields).count() / turns,
        milliseconds(caches).count() / turns);
}

} // namespace

/// Waits PROFILE_WAIT_MINUTES (default 60) in the field and town scenes through the wait activity
/// on a map of production size. Prints one line per scene with milliseconds per calendar turn.
/// PROFILE_WAIT_SCENE=field|town|fireplace|hay_fire|fire runs one scene. The dense fire scene
/// defaults to a one-minute wait and
/// separately times field processing and map-cache work on a fixed ground-fire footprint.
/// PROFILE_OPTS="NAME=value,..." overrides options.
/// A scene where the avatar dies or the wait ends early fails and prints no result line.
TEST_CASE("activity skip wait timing", "[.][benchmark][activity]") {
    const auto only_scene = env_or("PROFILE_WAIT_SCENE", "");
    const auto minutes = std::stoi(
        env_or("PROFILE_WAIT_MINUTES", only_scene == "fire" ? "1" : "60"));
    const auto cleanup = on_out_of_scope([] {
        zone_manager::reset_manager();
        clear_all_state();
    });
    const auto skip_options = skip_window_options{};
    // Restore the globals cached from options and the map size after the overrides below are
    // undone.
    const auto recache = on_out_of_scope([] {
        get_options().cache_to_globals();
        g->resize_reality_bubble_to(get_option<int>("REALITY_BUBBLE_SIZE"));
    });
    const auto extra_options = override_options(env_or("PROFILE_OPTS", ""));
    get_options().cache_to_globals();
    // Test processes start with a map of MAPSIZE; the game sizes the map to the bubble.
    g->resize_reality_bubble_to(get_option<int>("REALITY_BUBBLE_SIZE"));

    if (only_scene == "fire") {
        setup_wait_scene(wait_scene::field);
        setup_fire(fire_origin);
        profile_fire_phases();
    }

    for (const auto& [scene, name] :
         {std::pair{wait_scene::field, "field"}, std::pair{wait_scene::town, "town"},
          std::pair{wait_scene::fireplace, "fireplace"},
          std::pair{wait_scene::hay_fire, "hay_fire"}, std::pair{wait_scene::field, "fire"}}) {
        if (only_scene.empty() && std::string_view{name} == "fire") { continue; }
        if (!only_scene.empty() && only_scene != name) { continue; }
        setup_wait_scene(scene);
        if (only_scene == "fire") {
            const auto player_pos = ::get_avatar().bub_pos();
            setup_fire({player_pos.x() - SEEX, player_pos.y() - fire_width - SEEY});
        }
        REQUIRE(get_map().getmapsize() == g_mapsize);
        const auto start_turn = calendar::turn;

        const auto start = std::chrono::steady_clock::now();
        const auto state = wait_through_activity(time_duration::from_minutes(minutes));
        const auto ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count();
        if (!state) {
            FAIL_CHECK(name << ": " << state.error());
            continue;
        }

        const auto turns = to_turns<int>(state->turn - start_turn);
        std::printf("PROFILE wait scene=%s turns=%d calls=%d total_ms=%.1f per_turn_ms=%.4f\n",
                    name, turns, state->do_turn_calls, ms, ms / turns);
    }
}
