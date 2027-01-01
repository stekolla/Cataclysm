#include "regional_plan.h"

#include "cata_utility.h"
#include "debug.h"
#include "game.h"
#include "game/active_world.h"
#include "game_constants.h"
#include "json.h"
#include "mission_plan.h"
#include "options.h"
#include "overmap.h"
#include "overmap_generation_plan.h"
#include "overmap_special.h"
#include "overmapbuffer.h"
#include "overmapbuffer_registry.h"
#include "planning_job.h"
#include "planning_timer.h"
#include "popup.h"
#include "start_location.h"
#include "translations.h"
#include "unique_site_batch.h"
#include "worldfactory.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <utility>

namespace regional_plan {
namespace {
using starts = std::map<start_location_id, tripoint_abs_omt>;
constexpr int plane = OMAPX * OMAPY;
constexpr int volume = plane * OVERMAP_LAYERS;
auto index_of(tripoint_om_omt p) -> int {
    return (p.z() + OVERMAP_DEPTH) * plane + p.y() * OMAPX + p.x();
}
auto local_point(int i) -> tripoint_om_omt {
    return {i % OMAPX, i / OMAPX % OMAPY, i / plane - OVERMAP_DEPTH};
}
// Store exclusive run ends. A uniform layer costs one run regardless of its size.
// Keep hot surface lookups independent of the number of runs underground.
struct area_plan {
    std::vector<std::pair<int, oter_id>> runs;
    std::vector<oter_id> surface;
    std::vector<std::pair<tripoint_om_omt, overmap_special_id>> specials;
    std::vector<start_reservation> reservations;

    auto at(tripoint_om_omt p) const -> oter_id {
        if (p.z() == 0) { return surface[p.y() * OMAPX + p.x()]; }
        return std::upper_bound(runs.begin(), runs.end(), index_of(p),
                                [](int i, const auto& run) { return i < run.first; })
            ->second;
    }
    void restore_surface() {
        surface.clear();
        surface.reserve(plane);
        for (auto [end, id] : runs) {
            if (end > OVERMAP_DEPTH * plane) {
                surface.resize(std::min(plane, end - OVERMAP_DEPTH * plane), id);
                if (surface.size() == plane) { break; }
            }
        }
    }
};
struct region {
    unsigned int seed = 0;
    std::map<point_abs_om, area_plan> areas;
    std::map<overmap_special_id, tripoint_abs_omt> origins;
    starts choices;
    town_plan towns;
    overmap_generation::inputs inputs{};
    // Detached maps are an expendable acceleration cache. Only a completed
    // job can be promoted, and a disk save always takes precedence.
    std::map<point_abs_om, std::unique_ptr<area_job>> prepared;
};
std::unique_ptr<region> current;
thread_local int revision = 0;
thread_local std::optional<std::pair<overmap_special_id, tripoint_abs_omt>> rejected;
thread_local const town_plan* survey = nullptr;

template <typename Map>
auto lookup(const Map& values, const typename Map::key_type& key)
    -> std::optional<typename Map::mapped_type> {
    const auto it = values.find(key);
    if (it == values.end()) { return std::nullopt; }
    return it->second;
}
auto center() -> tripoint_abs_omt { return current->origins.at(overmap_special_id("evac_center")); }
} // namespace

auto towns_at(point_abs_om pos) -> const town_sites* {
    const auto* plan = survey ? survey : (current ? &current->towns : nullptr);
    if (!plan) { return nullptr; }
    const auto it = plan->find(pos);
    return it == plan->end() ? nullptr : &it->second;
}
auto rejected_origin(const overmap_special_id& site) -> std::optional<tripoint_abs_omt> {
    if (rejected && rejected->first == site) { return rejected->second; }
    return std::nullopt;
}
auto placement_revision() -> int { return revision; }
void reset() {
    current.reset();
    mission_plan::reset();
}
auto ready() -> bool { return current != nullptr; }
auto terrain(tripoint_abs_omt p) -> std::optional<oter_id> {
    if (!current || p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT) { return std::nullopt; }
    const auto pos = project_remain<coords::om>(p);
    const auto it = current->areas.find(pos.quotient);
    if (it == current->areas.end() || it->second.runs.empty()) { return std::nullopt; }
    return it->second.at(pos.remainder_tripoint);
}
auto origin(const overmap_special_id& id) -> std::optional<tripoint_abs_omt> {
    return current ? lookup(current->origins, id) : std::nullopt;
}
auto start(const start_location_id& id) -> std::optional<tripoint_abs_omt> {
    return current ? lookup(current->choices, id) : std::nullopt;
}
auto special_at(tripoint_abs_omt p) -> std::optional<overmap_special_id> {
    if (!current) { return std::nullopt; }
    const auto pos = project_remain<coords::om>(p);
    const auto it = current->areas.find(pos.quotient);
    if (it == current->areas.end()) { return std::nullopt; }
    const auto& items = it->second.specials;
    const auto found = std::lower_bound(
        items.begin(), items.end(), pos.remainder_tripoint,
        [](const auto& item, tripoint_om_omt local) { return item.first < local; });
    if (found == items.end() || found->first != pos.remainder_tripoint) { return std::nullopt; }
    return found->second;
}
auto tiles(const overmap_special_id& id) -> std::vector<tripoint_abs_omt> {
    std::vector<tripoint_abs_omt> result;
    if (current) {
        for (const auto& [pos, area] : current->areas) {
            for (const auto& [tile, special] : area.specials) {
                if (special == id) { result.push_back(project_combine(pos, tile)); }
            }
        }
    }
    return result;
}
void visit_special_tiles(const std::function<void(tripoint_abs_omt, oter_id)>& visit) {
    if (!current) { return; }
    const auto rock = oter_id("empty_rock");
    const auto air = oter_id("open_air");
    for (const auto& [pos, area] : current->areas) {
        for (const auto& [tile, id] : area.specials) {
            visit(project_combine(pos, tile), area.at(tile));
        }
        if (std::abs(pos.x()) > 1 || std::abs(pos.y()) > 1) { continue; }
        int begin = 0;
        for (const auto& [end, id] : area.runs) {
            if (id != rock && id != air) {
                for (int i = begin; i < end; ++i) {
                    const auto tile = local_point(i);
                    if (tile.z() != 0) { visit(project_combine(pos, tile), id); }
                }
            }
            begin = end;
        }
    }
}

void apply_start_reservations(overmap& area) {
    if (!current) { return; }
    const auto it = current->areas.find(area.pos());
    if (it == current->areas.end()) { return; }
    for (const auto& site : it->second.reservations) { site.apply(area); }
}

namespace {
void capture(const area_job& job, area_plan& area) {
    phase_timer timer;
    area.runs.clear();
    for (int i = 0; i < volume; ++i) {
        const auto id = job.map->ter(local_point(i));
        if (area.runs.empty() || area.runs.back().second != id) {
            area.runs.emplace_back(i + 1, id);
        } else {
            area.runs.back().first = i + 1;
        }
    }
    area.restore_surface();
    area.specials.assign(job.placements().begin(), job.placements().end());
    std::sort(area.specials.begin(), area.specials.end());
    timer.mark("capture");
}

auto finish(point_abs_om pos, const overmap_generation::inputs& inputs)
    -> std::unique_ptr<area_job> {
    auto job = std::make_unique<area_job>(pos, inputs);
    while (!job->step()) {}
    return job;
}
} // namespace

auto prepare_nearby_area(point_abs_om pos) -> bool {
    if (!current || !get_active_world() || get_active_world()->overmap_exists("", pos)
        || get_primary_overmapbuffer().has(pos)) {
        return true;
    }
    auto& cache = current->prepared;
    auto it = cache.find(pos);
    if (it == cache.end()) {
        // At a corner there are at most three useful neighbors.
        if (cache.size() >= 3) {
            const auto victim = std::ranges::max_element(cache, {}, [&](const auto& pair) {
                return square_dist(pair.first, pos);
            });
            cache.erase(victim);
        }
        cache.emplace(pos, std::make_unique<area_job>(pos, current->inputs));
        return false;
    }
    auto& job = *it->second;
    if (job.phase == area_job::stage::complete) { return true; }
    if (!job.step()) { return false; }
    const auto area = current->areas.find(pos);
    if (area != current->areas.end()) { job.replay(area->second.reservations); }
    if (area == current->areas.end() || area->second.runs.empty()) {
        capture(job, current->areas[pos]);
    }
    return true;
}

auto take_prepared(point_abs_om pos) -> std::unique_ptr<area_job> {
    if (!current) { return {}; }
    if (!get_active_world() || get_active_world()->overmap_exists("", pos)) {
        current->prepared.erase(pos);
        return {};
    }
    auto entry = current->prepared.extract(pos);
    auto job =
        entry.empty() ? std::make_unique<area_job>(pos, current->inputs) : std::move(entry.mapped());
    if (job->phase != area_job::stage::complete) {
        while (!job->step()) {}
        const auto area = current->areas.find(pos);
        if (area != current->areas.end()) { job->replay(area->second.reservations); }
    }
    // Reaching a new area can leave one unvisited overmap between the
    // player and the surveyed road network (for example after a long jump).
    // Fill just that gap on entry so the first route query can traverse it.
    // Normal overland travel already has the intervening area on disk.
    const auto distance = std::max(std::abs(pos.x()), std::abs(pos.y()));
    if (distance > radius) {
        const auto inward =
            std::abs(pos.x()) > std::abs(pos.y())
                ? point{pos.x() > 0 ? -1 : 1, 0}
                : point{0, pos.y() > 0 ? -1 : 1};
        const auto gap = pos + inward;
        const auto known = [&](point_abs_om p) {
            const auto it = current->areas.find(p);
            return (it != current->areas.end() && !it->second.runs.empty())
                || get_active_world()->overmap_exists("", p) || get_primary_overmapbuffer().has(p);
        };
        if (!known(gap) && known(gap + inward)) { prepare_reveal(gap); }
    }
    return job;
}

void prepare_reveal(point_abs_om pos) {
    if (!current) { return; }
    auto& area = current->areas[pos];
    if (!area.runs.empty()) { return; }
    auto job = finish(pos, current->inputs);
    job->replay(area.reservations);
    capture(*job, area);
}

void prepare(overmapbuffer& buffer) {
    if (&buffer != &get_primary_overmapbuffer()) { return; }
    const auto inputs = overmap_generation::
        inputs{g->get_seed(), get_option<int>("CITY_SIZE"), get_option<int>("CITY_SPACING")};
    throbber_popup progress(_("Planning roads and starting locations…"));
    const auto towns = survey_towns(inputs);
    const auto restore_towns = restore_on_out_of_scope(survey);
    survey = &towns;
    vegetation_cache vegetation;
    const auto restore_cache = restore_on_out_of_scope(vegetation_cache::active);
    vegetation_cache::active = &vegetation;
    overmap_unique_sites::reset_world_cache();
    int rebuilt = 0;
    const auto attempt = [&] {
        reset();
        auto plan = std::make_unique<region>();
        plan->seed = inputs.world_seed;
        plan->inputs = inputs;
        plan->towns = towns;
        // The seed and global reservations define unqueried areas. Expand
        // exact tiles for start candidates, constrained sites and their routes.
        for (int y = -radius; y <= radius; ++y) {
            for (int x = -radius; x <= radius; ++x) { plan->areas.try_emplace(point_abs_om{x, y}); }
        }
        const point_abs_om zero{};
        progress.refresh();
        const auto layout = [&](point_abs_om pos) {
            auto job = std::make_unique<area_job>(pos, inputs);
            ++rebuilt;
            while (job->phase != area_job::stage::properties && !job->step()) {}
            plan->prepared.emplace(pos, std::move(job));
        };
        layout(zero);
        plan->origins = overmap_unique_sites::primary_origins(plan->seed);
        if (!plan->origins.contains(overmap_special_id("evac_center"))) {
            throw placement_failure(
                "Missing Refugee Center reservation for seed " + std::to_string(plan->seed));
        }
        const auto refuge = plan->origins.at(overmap_special_id("evac_center")).xy();
        for (auto& [pos, area] : plan->areas) {
            if (pos == zero) { continue; }
            // Complete the four direct road corridors and all possible start
            // areas. A diagonal beyond the start circle only needs its towns
            // until a specific reservation or a route reaches it.
            const auto corner = project_to<coords::omt>(pos);
            const auto dx = std::max(
                {0, corner.x() - refuge.x(), refuge.x() - corner.x() - OMAPX + 1});
            const auto dy = std::max(
                {0, corner.y() - refuge.y(), refuge.y() - corner.y() - OMAPY + 1});
            constexpr auto reach = start_locations::start_radius;
            if (std::abs(pos.x()) + std::abs(pos.y()) > 1 && dx * dx + dy * dy > reach * reach
                && std::ranges::none_of(plan->origins, [&](const auto& site) {
                       return project_to<coords::om>(site.second.xy()) == pos;
                   })) {
                continue;
            }
            progress.refresh();
            layout(pos);
        }
        // A failed road connection invalidates this placement revision. Only
        // choose independent properties after every required approach passes.
        for (auto& [pos, job] : plan->prepared) {
            while (!job->step()) {}
            capture(*job, plan->areas.at(pos));
        }
        current = std::move(plan);
        try {
            phase_timer timer;
            current->choices = start_locations::plan(center());
            bool changed = false;
            for (auto& [pos, job] : current->prepared) {
                if (start_locations::covered(current->choices)) { break; }
                auto& area = current->areas.at(pos);
                job->reserve(area.reservations, false, center(), current->choices);
                if (!area.reservations.empty()) {
                    capture(*job, area);
                    changed = true;
                }
            }
            if (changed) { current->choices = start_locations::plan(center()); }
            start_locations::check_coverage(current->choices);
            timer.mark("starts");
            mission_plan::prepare();
            auto tried = std::set<point_abs_om>();
            while (!mission_plan::covered()) {
                const auto candidates = mission_plan::fallback_areas();
                auto chosen = std::ranges::find_if(candidates, [&](auto p) {
                    return !tried.contains(p) && current->prepared.contains(p);
                });
                if (chosen == candidates.end()) {
                    chosen = std::ranges::find_if(candidates, [&](auto p) {
                        return !tried.contains(p);
                    });
                }
                if (chosen == candidates.end()) { break; }
                const auto pos = *chosen;
                tried.insert(pos);
                auto& area = current->areas.at(pos);
                auto& job = current->prepared[pos];
                if (!job) {
                    ++rebuilt;
                    job = finish(pos, inputs);
                }
                const auto count = area.reservations.size();
                job->reserve(area.reservations, true, center(), current->choices);
                if (count != area.reservations.size() || area.runs.empty()) { capture(*job, area); }
            }
            if (!mission_plan::covered()) {
                throw placement_failure(
                    "Unresolved planned mission " + mission_plan::missing().front());
            }
            timer.mark("missions");
            // Retain the most common starting area and release scratch jobs.
            std::erase_if(current->prepared, [&](const auto& pair) {
                return pair.first != zero
                    && std::ranges::none_of(current->choices, [&](const auto& choice) {
                           return choice.first.str() == "sloc_shelter"
                               && project_to<coords::om>(choice.second.xy()) == pair.first;
                       });
            });
        } catch (...) {
            reset();
            throw;
        }
    };
    // A candidate can pass the road preview and still be cut off by the
    // finalized settlements. Retry site placement only, keeping the world seed.
    const auto guard = restore_on_out_of_scope(revision);
    const auto restore_rejected = restore_on_out_of_scope(rejected);
    constexpr int maximum_attempts = 8;
    revision = 0;
    rejected.reset();
    for (int i = 0;; ++i) {
        phase_timer attempt_timer;
        rebuilt = 0;
        try {
            attempt();
            return;
        } catch (const placement_failure& error) {
            attempt_timer.discarded(i + 1, rebuilt, error.what());
            if (i + 1 == maximum_attempts) { throw; }
            // Exclude just the failed origin before changing any random
            // streams. Recheck all dependent spacing and border constraints.
            if (error.failed_site && !rejected) {
                const auto origins = overmap_unique_sites::primary_origins(inputs.world_seed);
                if (auto origin = lookup(origins, *error.failed_site)) {
                    rejected.emplace(*error.failed_site, *origin);
                }
            } else {
                rejected.reset();
            }
            if (!rejected) { revision += 2; }
            overmap_unique_sites::retry_placements();
        }
    }
}

void serialize(JsonOut& out) {
    out.start_object();
    out.member("seed", current->seed);
    out.member("city_size", current->inputs.city_size);
    out.member("city_spacing", current->inputs.city_spacing);
    out.member("mission_targets");
    mission_plan::serialize(out);
    out.member("sites");
    overmap_unique_sites::serialize_primary(out, current->seed);
    out.member("starts", current->choices);
    // Runtime terrain indices change on data reload. Share a string palette across areas.
    std::map<oter_id, int> codes;
    std::vector<oter_id> palette;
    for (const auto& entry : current->areas) {
        for (const auto& run : entry.second.runs) {
            if (codes.try_emplace(run.second, static_cast<int>(palette.size())).second) {
                palette.push_back(run.second);
            }
        }
    }
    out.member("palette", palette);
    out.member("areas");
    out.start_array();
    for (const auto& [pos, area] : current->areas) {
        out.start_object();
        out.member("pos", pos);
        if (auto it = current->towns.find(pos); it != current->towns.end()) {
            out.member("towns", it->second);
        }
        std::vector<int> runs;
        runs.reserve(area.runs.size() * 2);
        int last = 0;
        for (auto [end, id] : area.runs) {
            runs.push_back(end - last);
            runs.push_back(codes.at(id));
            last = end;
        }

        out.member("runs", runs);
        // Store tile indices once per special ID rather than repeating strings per tile.
        std::map<overmap_special_id, std::vector<int>> footprints;
        for (const auto& [tile, id] : area.specials) { footprints[id].push_back(index_of(tile)); }
        out.member("footprints", footprints);
        if (!area.reservations.empty()) { out.member("reservations", area.reservations); }
        out.end_object();
    }
    out.end_array();
    out.end_object();
}
void deserialize(JsonIn& in) {
    auto plan = std::make_unique<region>();
    std::vector<oter_id> palette;
    in.start_object();
    while (!in.end_object()) {
        const auto key = in.get_member_name();
        if (key == "seed") {
            plan->seed = in.get_uint();
            plan->inputs.world_seed = plan->seed;
        } else if (key == "city_size") {
            plan->inputs.city_size = in.get_int();
        } else if (key == "city_spacing") {
            plan->inputs.city_spacing = in.get_int();
        } else if (key == "mission_targets") {
            mission_plan::deserialize(in);
        } else if (key == "sites") {
            overmap_unique_sites::deserialize_primary(in);
        } else if (key == "starts") {
            in.read(plan->choices, true);
        } else if (key == "palette") {
            in.read(palette, true);
        } else if (key == "areas") {
            in.start_array();
            while (!in.end_array()) {
                auto item = in.get_object();
                point_abs_om pos;
                item.read("pos", pos, true);
                if (plan->areas.contains(pos)) { item.throw_error("Invalid regional area", "pos"); }
                auto& area = plan->areas[pos];
                if (item.has_member("towns")) {
                    auto& sites = plan->towns[pos];
                    item.read("towns", sites, true);
                    for (const auto& [center, size] : sites) {
                        if (!overmap::inbounds(center) || size < 0 || size >= OMAPX) {
                            item.throw_error("Invalid town site", "towns");
                        }
                    }
                }
                std::vector<int> runs;
                item.read("runs", runs, true);
                int end = 0;
                for (size_t i = 0; i + 1 < runs.size(); i += 2) {
                    if (runs[i] <= 0 || runs[i] > volume - end || runs[i + 1] < 0
                        || static_cast<size_t>(runs[i + 1]) >= palette.size()) {
                        item.throw_error("Invalid regional terrain run", "runs");
                    }
                    end += runs[i];
                    area.runs.emplace_back(end, palette[runs[i + 1]]);
                }
                if ((!runs.empty() && end != volume) || runs.size() % 2) {
                    item.throw_error("Incomplete regional terrain", "runs");
                }
                area.restore_surface();
                std::map<overmap_special_id, std::vector<int>> footprints;
                item.read("footprints", footprints, true);
                for (const auto& [id, tiles] : footprints) {
                    for (int index : tiles) {
                        if (index < 0 || index >= volume || area.runs.empty()) {
                            item.throw_error("Invalid special tile", "footprints");
                        }
                        area.specials.emplace_back(local_point(index), id);
                    }
                }
                std::sort(area.specials.begin(), area.specials.end());
                if (item.has_member("reservations")) {
                    for (JsonObject site : item.get_array("reservations")) {
                        area.reservations.emplace_back().deserialize(site);
                    }
                }
            }
        } else {
            in.skip_value();
        }
    }
    plan->origins = overmap_unique_sites::primary_origins(plan->seed);
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            if (!plan->towns.contains(point_abs_om{x, y})) {
                in.error("Missing regional settlements");
            }
        }
    }
    if (!plan->origins.contains(overmap_special_id("evac_center"))) {
        in.error("Incomplete regional plan");
    }
    current = std::move(plan);
}
} // namespace regional_plan
