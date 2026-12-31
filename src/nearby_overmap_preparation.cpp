#include "nearby_overmap_preparation.h"

#include "debug.h"
#include "game_constants.h"
#include "profile.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <optional>

namespace nearby_overmap_preparation {
namespace {

constexpr int edge_distance = 15;
constexpr auto step_interval = std::chrono::milliseconds(50);
constexpr auto frame_budget = std::chrono::milliseconds(16);
using clock = std::chrono::steady_clock;

struct preparation_state {
    std::optional<point_abs_om> player_area;
    // One flag for each area in the surrounding 3 x 3 square.
    std::array<bool, 9> complete{};
    clock::time_point next_step{};
};
preparation_state state;

} // namespace

void reset() { state = {}; }

void update(const tripoint_abs_omt& player, bool (*prepare)(point_abs_om)) {
    const auto [area, local] = project_remain<coords::om>(player.xy());
    if (state.player_area != area) {
        state.player_area = area;
        state.complete.fill(false);
    }
    const bool west = local.x() < OMAPX / 2;
    const bool north = local.y() < OMAPY / 2;
    const int x_distance = west ? local.x() : OMAPX - 1 - local.x();
    const int y_distance = north ? local.y() : OMAPY - 1 - local.y();
    if (std::min(x_distance, y_distance) >= edge_distance) { return; }
    const auto begin = clock::now();
    if (begin < state.next_step) { return; }

    const point x_offset(west ? -1 : 1, 0);
    const point y_offset(0, north ? -1 : 1);
    const auto step = [&](point offset, int distance) {
        auto& complete = state.complete[(offset.y + 1) * 3 + offset.x + 1];
        if (complete || distance >= edge_distance) { return false; }
        ZoneScopedN("nearby_overmap_preparation");
        const auto candidate = area + offset;
        try {
            complete = prepare(candidate);
        } catch (const std::exception& error) {
            complete = true;
            DebugLogFL(DL::Warn, DC::Game)
                << "Could not prepare neighboring overmap " << candidate.to_string() << ": "
                << error.what();
        }
        const auto end = clock::now();
        const auto elapsed = end - begin;
        state.next_step = end + step_interval;
        TracyPlot("Nearby overmap preparation (ms)",
                  (std::chrono::duration<double, std::milli>(elapsed).count()));
        if (elapsed >= frame_budget) {
            DebugLogFL(DL::Info, DC::Game)
                << "Nearby overmap preparation blocked for "
                << std::chrono::duration<double, std::milli>(elapsed).count() << " ms at "
                << candidate.to_string();
        }
        return true;
    };
    if (x_distance <= y_distance) {
        if (step(x_offset, x_distance) || step(y_offset, y_distance)) { return; }
    } else {
        if (step(y_offset, y_distance) || step(x_offset, x_distance)) { return; }
    }
    step(x_offset + y_offset, std::max(x_distance, y_distance));
}

} // namespace nearby_overmap_preparation
