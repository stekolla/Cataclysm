#include "animation.h"

#include "avatar.h"
#include "cached_options.h"
#include "character.h"
#include "coordinates.h"
#include "enums.h"
#include "game.h"
#include "game/player_visibility.h"
#include "game_ui.h"
#include "line.h"
#include "map/map.h"
#include "map/mapdata.h"
#include "map_memory.h"
#include "monster.h"
#include "mtype.h"
#include "options.h"
#include "output.h"
#include "point.h"
#include "popup.h"
#include "posix_time.h"
#include "ranged.h"
#include "translations.h"
#include "travel/travel_destination.h"
#include "type_id.h"
#include "ui_manager.h"
#include "weather/weather.h"

#if defined(TILES)
#    include "cata_tiles.h" // all animation functions will be pushed out to a cata_tiles function in some manner
#    include "sdltiles.h"

#    include <memory>
#endif

#include <algorithm>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if defined(TILES)
namespace {

constexpr int EXPLOSION_MULTIPLIER = 7;

auto has_memorized_terrain_at(avatar& you, map& /*here*/, const tripoint_bub_ms& target) -> bool {
    if (!you.should_show_map_memory()) { return false; }

    const auto abs_target = bub_to_abs(target);
    return ter_str_id(you.get_terrain_tile(abs_target).tile).is_valid()
        || ter_str_id(you.get_memorized_tile(abs_target).tile).is_valid();
}

class basic_animation {
public:
    explicit basic_animation(const int scale)
        : delay(static_cast<size_t>(get_option<int>("ANIMATION_DELAY")) * scale * 1000000L) {}

    void popup() const {
        static_popup popup;
        popup.wait_message("%s", _("Hang on a bit…")).on_top(true);
    }
    void draw() const {
        ::game_ui::invalidate_main_ui_adaptor();
        ui_manager::redraw_invalidated();
        refresh_display();
    }
    void progress(bool draw_popup = true) const {
        if (draw_popup) { popup(); }
        draw();

        // NOLINTNEXTLINE(cata-no-long): timespec uses long int
        long int remain = delay;
        while (remain > 0) {
            // NOLINTNEXTLINE(cata-no-long): timespec uses long int
            long int do_sleep = std::min(remain, 100'000'000L);
            timespec to_sleep = timespec{0, do_sleep};
            nanosleep(&to_sleep, nullptr);
            inp_mngr.pump_events();
            remain -= do_sleep;
        }
    }

private:
    // NOLINTNEXTLINE(cata-no-long): timespec uses long int
    long int delay;
};

class explosion_animation: public basic_animation {
public:
    explosion_animation(): basic_animation(EXPLOSION_MULTIPLIER) {}
};

class bullet_animation: public basic_animation {
public:
    bullet_animation(): basic_animation(1) {}
};

class wave_animation: public basic_animation {
public:
    wave_animation(): basic_animation(1) {}
};

bool is_point_visible(const tripoint_bub_ms& p, int margin = 0) {
    return g->is_in_viewport(p, margin) && ::get_avatar().sees(p);
}

bool is_radius_visible(const tripoint_bub_ms& center, int radius) {
    return is_point_visible(center, -radius);
}

bool is_layer_visible(const std::map<tripoint_bub_ms, explosion_tile>& layer) {
    return std::ranges::any_of(layer, [](const std::pair<tripoint_bub_ms, explosion_tile>& element) {
        return is_point_visible(element.first);
    });
}

constexpr explosion_neighbors operator|(explosion_neighbors lhs, explosion_neighbors rhs) {
    return static_cast<explosion_neighbors>(static_cast<int>(lhs) | static_cast<int>(rhs));
}

constexpr explosion_neighbors operator^(explosion_neighbors lhs, explosion_neighbors rhs) {
    return static_cast<explosion_neighbors>(static_cast<int>(lhs) ^ static_cast<int>(rhs));
}

auto get_bullet_dir(const std::vector<tripoint_bub_ms>& trajectory, size_t i) -> direction {
    return i == 0 && trajectory.size() > 1 ? direction_from(trajectory[i], trajectory[i + 1])
         : (i >= 1 && i < trajectory.size())
             ? direction_from(trajectory[i - 1], trajectory[i])
             : direction::NORTH;
}

auto get_bullet_rotation(direction dir) -> int {
    switch (dir) {
        case direction::NORTH:
            return 0;
        case direction::NORTHEAST:
            return 5;
        case direction::EAST:
            return 3;
        case direction::SOUTHEAST:
            return 8;
        case direction::SOUTH:
            return 2;
        case direction::SOUTHWEST:
            return 7;
        case direction::WEST:
            return 1;
        case direction::NORTHWEST:
            return 6;
        default:
            return 0;
    }
}

} // namespace

void explosion_handler::draw_explosion(
    const tripoint_bub_ms& p, const int r, const nc_color&, const std::string& exp_name) {
    if (test_mode || !tilecontext) { return; }

    if (!is_radius_visible(p, r)) { return; }

    explosion_animation anim;

    int i = 1;
    shared_ptr_fast<game::draw_callback_t> explosion_cb = make_shared_fast<
        game::draw_callback_t>([&]() {
        // TODO: not xpos ypos?
        tilecontext->init_explosion(p, i, exp_name);
    });
    g->add_draw_callback(explosion_cb);

    const bool visible = is_radius_visible(p, r);
    for (i = 1; i <= r; i++) {
        if (visible) { anim.progress(); }
    }

    if (r > 0) { tilecontext->void_explosion(); }
}

void explosion_handler::draw_custom_explosion(
    const tripoint_bub_ms&, const std::map<tripoint_bub_ms, nc_color>& all_area,
    const std::string& exp_name) {
    if (test_mode || !tilecontext) { return; }

    constexpr explosion_neighbors all_neighbors = N_NORTH | N_SOUTH | N_WEST | N_EAST;
    // We will "shell" the explosion area
    // Each phase will strip a single layer of points
    // A layer contains all points that have less than 4 neighbors in cardinal directions
    // Layers will first be generated, then drawn in inverse order

    // Start by getting rid of everything except current z-level
    std::map<tripoint_bub_ms, explosion_tile> neighbors;
    const int z = get_avatar().bub_pos().z();
    for (const auto& [pos, color] : all_area) {
        if (pos.z() == z) { neighbors[pos] = explosion_tile{N_NO_NEIGHBORS, color}; }
    }

    // Searches for a neighbor, sets the neighborhood flag on current point and on the neighbor
    const auto set_neighbors =
        [&](const tripoint_bub_ms& pos, explosion_neighbors& ngh, explosion_neighbors here,
            explosion_neighbors there) {
            if ((ngh & here) == N_NO_NEIGHBORS) {
                auto other = neighbors.find(pos);
                if (other != neighbors.end()) {
                    ngh = ngh | here;
                    other->second.neighborhood = other->second.neighborhood | there;
                }
            }
        };

    // If the point we are about to remove has a neighbor in a given direction
    // unset that neighbor's flag that our current point is its neighbor
    const auto unset_neighbor =
        [&](const tripoint_bub_ms& pos, const explosion_neighbors ngh, explosion_neighbors here,
            explosion_neighbors there) {
            if ((ngh & here) != N_NO_NEIGHBORS) {
                auto other = neighbors.find(pos);
                if (other != neighbors.end()) {
                    other->second.neighborhood = (other->second.neighborhood | there) ^ there;
                }
            }
        };

    // Find all neighborhoods
    for (auto& pr : neighbors) {
        const tripoint_bub_ms& pt = pr.first;
        explosion_neighbors& ngh = pr.second.neighborhood;

        set_neighbors(pt + point_west, ngh, N_WEST, N_EAST);
        set_neighbors(pt + point_east, ngh, N_EAST, N_WEST);
        set_neighbors(pt + point_north, ngh, N_NORTH, N_SOUTH);
        set_neighbors(pt + point_south, ngh, N_SOUTH, N_NORTH);
    }

    // We need to save the layers because we will draw them in reverse order
    std::list<std::map<tripoint_bub_ms, explosion_tile>> layers;
    while (!neighbors.empty()) {
        std::map<tripoint_bub_ms, explosion_tile> layer;
        bool changed = false;
        // Find a layer that can be drawn
        for (const auto& pr : neighbors) {
            if (pr.second.neighborhood != all_neighbors) {
                changed = true;
                layer.insert(pr);
            }
        }
        if (!changed) {
            // An error, but a minor one - let it slide
            return;
        }
        // Remove the layer from the area to process
        for (const auto& pr : layer) {
            const tripoint_bub_ms& pt = pr.first;
            const explosion_neighbors ngh = pr.second.neighborhood;

            unset_neighbor(pt + point_west, ngh, N_WEST, N_EAST);
            unset_neighbor(pt + point_east, ngh, N_EAST, N_WEST);
            unset_neighbor(pt + point_north, ngh, N_NORTH, N_SOUTH);
            unset_neighbor(pt + point_south, ngh, N_SOUTH, N_NORTH);
            neighbors.erase(pr.first);
        }

        layers.push_front(std::move(layer));
    }

    explosion_animation anim;
    // We need to draw all explosions up to now
    std::map<tripoint_bub_ms, explosion_tile> combined_layer;

    shared_ptr_fast<game::draw_callback_t> explosion_cb = make_shared_fast<game::draw_callback_t>(
        [&]() { tilecontext->init_custom_explosion_layer(combined_layer, exp_name); });
    g->add_draw_callback(explosion_cb);

    for (const auto& layer : layers) {
        combined_layer.insert(layer.begin(), layer.end());
        if (is_layer_visible(layer)) { anim.progress(); }
    }

    tilecontext->void_custom_explosion();
}

namespace {

auto get_bullet_sprite(const char bullet, const std::string& custom_sprite) -> std::string {
    if (!custom_sprite.empty()) { return custom_sprite; }
    if (bullet == '*') { return "animation_bullet_normal_0deg"; }
    if (bullet == '#') { return "animation_bullet_flame"; }
    if (bullet == '`') { return "animation_bullet_shrapnel"; }
    return {};
}
} // namespace

void game::draw_bullet(
    const tripoint_bub_ms& t, const int i, const std::vector<tripoint_bub_ms>& trajectory,
    const char bullet, const std::string& custom_sprite) {
    refresh_player_visibility_cache_if_needed();

    if (test_mode || !tilecontext) { return; }

    if (!is_point_visible(t)) { return; }

    const auto sprite = get_bullet_sprite(bullet, custom_sprite);

    const auto rotation = get_bullet_rotation(get_bullet_dir(trajectory, static_cast<size_t>(i)));
    auto bullet_cb = make_shared_fast<draw_callback_t>([&]() {
        tilecontext->init_draw_bullet(t, sprite, rotation);
    });
    add_draw_callback(bullet_cb);

    bullet_animation().progress();
    tilecontext->void_bullet();
}

namespace {

auto get_longest_trajectory_size(const std::vector<std::vector<tripoint_bub_ms>>& trajectories)
    -> size_t {
    auto longest_trajectory_size = size_t{0};
    for (const auto& trajectory : trajectories) {
        longest_trajectory_size = std::max(longest_trajectory_size, trajectory.size());
    }
    return longest_trajectory_size;
}

auto append_line_points(
    const draw_bullet_trajectories_options& options, std::vector<tripoint_bub_ms>& points,
    std::vector<std::string>& sprites, std::vector<int>& rotations) -> void {
    const auto sprite = get_bullet_sprite(options.bullet, options.custom_sprite);
    for (const auto& trajectory : options.trajectories) {
        if (trajectory.size() < 2) { continue; }

        auto line_points = std::vector<tripoint_bub_ms>(trajectory.begin() + 1, trajectory.end());
        for (size_t point_index = 0; point_index < line_points.size(); point_index++) {
            if (!is_point_visible(line_points[point_index])) { continue; }

            points.push_back(line_points[point_index]);
            sprites.push_back(sprite);
            rotations.push_back(get_bullet_rotation(get_bullet_dir(line_points, point_index)));
        }
    }
}
} // namespace

void draw_bullet_trajectories(const draw_bullet_trajectories_options& options) {
    if (options.trajectories.empty()) { return; }

    ::refresh_player_visibility_cache_if_needed();

    if (test_mode || !tilecontext) { return; }

    const auto sprite = get_bullet_sprite(options.bullet, options.custom_sprite);
    if (options.draw_as_line) {
        auto points = std::vector<tripoint_bub_ms>{};
        auto sprites = std::vector<std::string>{};
        auto rotations = std::vector<int>{};
        append_line_points(options, points, sprites, rotations);
        if (points.empty()) { return; }

        auto bullets_cb = make_shared_fast<game::draw_callback_t>([&] {
            tilecontext->init_draw_bullets(points, sprites, rotations);
        });
        g->add_draw_callback(bullets_cb);
        bullet_animation().progress(false);
        tilecontext->void_bullet();
        return;
    }

    const auto longest_trajectory_size = get_longest_trajectory_size(options.trajectories);
    for (size_t step = 1; step < longest_trajectory_size; step++) {
        auto points = std::vector<tripoint_bub_ms>{};
        auto sprites = std::vector<std::string>{};
        auto rotations = std::vector<int>{};
        for (const auto& trajectory : options.trajectories) {
            if (step >= trajectory.size() || !is_point_visible(trajectory[step])) { continue; }

            points.push_back(trajectory[step]);
            sprites.push_back(sprite);
            rotations.push_back(get_bullet_rotation(get_bullet_dir(trajectory, step)));
        }
        if (points.empty()) { continue; }

        auto bullets_cb = make_shared_fast<game::draw_callback_t>([&] {
            tilecontext->init_draw_bullets(points, sprites, rotations);
        });
        g->add_draw_callback(bullets_cb);
        bullet_animation().progress();
        tilecontext->void_bullet();
    }
}

void game::draw_hit_mon(const tripoint_bub_ms& p, const monster& m, const bool) {
    if (test_mode || !tilecontext) { return; }

    shared_ptr_fast<draw_callback_t> hit_cb = make_shared_fast<draw_callback_t>([&]() {
        tilecontext->init_draw_hit(p, m.type->id.str());
    });
    add_draw_callback(hit_cb);

    bullet_animation().progress();
}

void game::draw_hit_player(const Character& p, const int) {
    if (test_mode || !tilecontext) { return; }

    static const std::string player_male{"player_male"};
    static const std::string player_female{"player_female"};
    static const std::string npc_male{"npc_male"};
    static const std::string npc_female{"npc_female"};

    const std::string& type =
        p.is_player() ? (p.male ? player_male : player_female)
        : p.male      ? npc_male
                      : npc_female;

    shared_ptr_fast<draw_callback_t> hit_cb = make_shared_fast<draw_callback_t>([&]() {
        tilecontext->init_draw_hit(p.bub_pos(), type);
    });
    add_draw_callback(hit_cb);

    bullet_animation().progress();
}

void game::draw_target_line(
    const tripoint_bub_ms& p, const std::vector<tripoint_bub_ms>& points, bool noreveal) {
    if (!noreveal && !avatar_knows_travel_destination(u, p)
        && !has_memorized_terrain_at(u, get_map(), p)) {
        return;
    }

    if (test_mode || !tilecontext) { return; }

    tilecontext->init_draw_line(p, points, "line_target", true);
}

void draw_line_of(const draw_sprite_line_options& options) {
    ::refresh_player_visibility_cache_if_needed();

    if (test_mode || !tilecontext) { return; }

    std::vector<tripoint_bub_ms> ps;
    std::vector<std::string> ids;
    std::vector<int> rots;

    ps.reserve(options.points.size());
    ids.reserve(options.points.size());
    rots.reserve(options.points.size());

    for (size_t i = 0; i < options.points.size(); ++i) {
        if (!is_point_visible(options.points[i])) { continue; }

        int rotation;
        if (options.rotate) {
            const int step = static_cast<int>(i % 8);
            const int cardinal_rotations[] = {0, 1, 2, 3};
            const int diagonal_rotations[] = {5, 6, 7, 8};
            rotation =
                (step % 2 == 0) ? cardinal_rotations[step / 2] : diagonal_rotations[step / 2];
        } else {
            rotation = get_bullet_rotation(get_bullet_dir(options.points, i));
        }

        ps.push_back(options.points[i]);
        ids.push_back(options.sprite);
        rots.push_back(rotation);
    }
    if (ps.empty()) { return; }

    auto bullets_cb = make_shared_fast<game::draw_callback_t>([&] {
        tilecontext->init_draw_bullets(ps, ids, rots);
    });
    g->add_draw_callback(bullets_cb);
    bullet_animation().progress(false);
    tilecontext->void_bullet();
}

void game::draw_line(const tripoint_bub_ms& p, const std::vector<tripoint_bub_ms>& points) {
    if (test_mode || !tilecontext) { return; }
    tilecontext->init_draw_line(p, points, "line_trail", false);
}

void game::draw_cursor(const tripoint_bub_ms& p) {
    if (test_mode || !tilecontext) { return; }
    tilecontext->init_draw_cursor(p);
}

void game::draw_highlight(const tripoint_bub_ms& p) {
    if (test_mode || !tilecontext) { return; }
    tilecontext->init_draw_highlight(p);
}

void game::draw_weather(const weather_printable& w) {
    if (test_mode || !tilecontext) { return; }

    tilecontext->init_draw_weather(w, w.wtype->animation.tile);
}

void game::draw_sct() {
    if (tilecontext) { tilecontext->init_draw_sct(); }
}

void game::draw_zones(const zone_draw_options& options) {
    if (tilecontext) { tilecontext->init_draw_zones(options); }
}
#else
// The headless test backend has no world renderer.
void explosion_handler::draw_explosion(
    const tripoint_bub_ms&, int, const nc_color&, const std::string&) {}

void explosion_handler::draw_custom_explosion(
    const tripoint_bub_ms&, const std::map<tripoint_bub_ms, nc_color>&, const std::string&) {}

void game::draw_bullet(
    const tripoint_bub_ms&, int, const std::vector<tripoint_bub_ms>&, char, const std::string&) {}

void draw_bullet_trajectories(const draw_bullet_trajectories_options&) {}

void game::draw_hit_mon(const tripoint_bub_ms&, const monster&, bool) {}

void game::draw_hit_player(const Character&, int) {}

void game::draw_target_line(const tripoint_bub_ms&, const std::vector<tripoint_bub_ms>&, bool) {}

void draw_line_of(const draw_sprite_line_options&) {}

void game::draw_line(const tripoint_bub_ms&, const std::vector<tripoint_bub_ms>&) {}

void game::draw_cursor(const tripoint_bub_ms&) {}

void game::draw_highlight(const tripoint_bub_ms&) {}

void game::draw_weather(const weather_printable&) {}

void game::draw_sct() {}

void game::draw_zones(const zone_draw_options&) {}
#endif

#if defined(TILES)
void game::draw_radiation_override(const tripoint_bub_ms& p, const int rad) {
    if (use_tiles) { tilecontext->init_draw_radiation_override(p, rad); }
}
#else
void game::draw_radiation_override(const tripoint_bub_ms&, const int) {}
#endif

#if defined(TILES)
void game::draw_terrain_override(const tripoint_bub_ms& p, const ter_id& id) {
    if (use_tiles) { tilecontext->init_draw_terrain_override(p, id); }
}
#else
void game::draw_terrain_override(const tripoint_bub_ms&, const ter_id&) {}
#endif

#if defined(TILES)
void game::draw_furniture_override(const tripoint_bub_ms& p, const furn_id& id) {
    if (use_tiles) { tilecontext->init_draw_furniture_override(p, id); }
}
#else
void game::draw_furniture_override(const tripoint_bub_ms&, const furn_id&) {}
#endif

#if defined(TILES)
void game::draw_graffiti_override(const tripoint_bub_ms& p, const bool has) {
    if (use_tiles) { tilecontext->init_draw_graffiti_override(p, has); }
}
#else
void game::draw_graffiti_override(const tripoint_bub_ms&, const bool) {}
#endif

#if defined(TILES)
void game::draw_trap_override(const tripoint_bub_ms& p, const trap_id& id) {
    if (use_tiles) { tilecontext->init_draw_trap_override(p, id); }
}
#else
void game::draw_trap_override(const tripoint_bub_ms&, const trap_id&) {}
#endif

#if defined(TILES)
void game::draw_field_override(const tripoint_bub_ms& p, const field_type_id& id) {
    if (use_tiles) { tilecontext->init_draw_field_override(p, id); }
}
#else
void game::draw_field_override(const tripoint_bub_ms&, const field_type_id&) {}
#endif

#if defined(TILES)
void game::draw_item_override(
    const tripoint_bub_ms& p, const itype_id& id, const mtype_id& mid, const bool hilite) {
    if (use_tiles) { tilecontext->init_draw_item_override(p, id, mid, hilite); }
}
#else
void game::draw_item_override(
    const tripoint_bub_ms&, const itype_id&, const mtype_id&, const bool) {}
#endif

#if defined(TILES)
void game::draw_vpart_override(
    const tripoint_bub_ms& p, const vpart_id& id, const int part_mod, const units::angle veh_dir,
    const bool hilite, tripoint_mnt_veh mount) {
    if (use_tiles) {
        // TRIPOINT MIGRATION FIXME
        tilecontext->init_draw_vpart_override(p, id, part_mod, veh_dir, hilite, mount.xy().raw());
    }
}
#else
void game::draw_vpart_override(
    const tripoint_bub_ms&, const vpart_id&, const int, const units::angle, const bool,
    tripoint_mnt_veh) {}
#endif

#if defined(TILES)
void game::draw_below_override(const tripoint_bub_ms& p, const bool draw) {
    if (use_tiles) { tilecontext->init_draw_below_override(p, draw); }
}
#else
void game::draw_below_override(const tripoint_bub_ms&, const bool) {}
#endif

#if defined(TILES)
void game::draw_monster_override(
    const tripoint_bub_ms& p, const mtype_id& id, const int count, const bool more,
    const Attitude att) {
    if (use_tiles) { tilecontext->init_draw_monster_override(p, id, count, more, att); }
}
#else
void game::draw_monster_override(
    const tripoint_bub_ms&, const mtype_id&, const int, const bool, const Attitude) {}
#endif

bucketed_points bucket_by_distance(
    const tripoint_bub_ms& origin, const std::map<tripoint_bub_ms, double>& to_bucket) {
    std::map<int, one_bucket> by_distance;
    for (const auto& [pt, val] : to_bucket) {
        int dist = trig_dist_squared(origin, pt);
        by_distance[dist].emplace_back(point_with_value{pt.raw(), val});
    }
    bucketed_points buckets;
    for (const auto& [_, bucket] : by_distance) { buckets.emplace_back(bucket); }
    return buckets;
}

bucketed_points optimal_bucketing(const bucketed_points& buckets, size_t max_buckets) {
    if (buckets.size() <= max_buckets) { return buckets; }
    assert(max_buckets > 1);

    std::vector<size_t> sizes = {};
    for (const one_bucket& bc : buckets) { sizes.emplace_back(bc.size()); }

    bucketed_points optimal = buckets;
    // TODO: Good algorithm here, this one is a greedy finder of smallest adjacent size sums
    for (size_t i = 0; i < buckets.size() - max_buckets; i++) {
        auto smallest = sizes.begin();
        size_t smallest_sum = *smallest + *(smallest + 1);
        for (auto iter = sizes.begin() + 1; (iter + 1) != sizes.end(); iter++) {
            size_t sum = *iter + *(iter + 1);
            if (sum < smallest_sum) {
                smallest = iter;
                smallest_sum = sum;
            }
        }

        size_t distance = std::distance(sizes.begin(), smallest);
        sizes[distance] += sizes[distance + 1];
        sizes.erase(smallest + 1);
        auto left_bucket = std::next(optimal.begin(), distance);
        auto right_bucket = std::next(left_bucket);
        left_bucket->insert(left_bucket->end(), right_bucket->begin(), right_bucket->end());
        optimal.erase(right_bucket);
    }

    return optimal;
}

namespace ranged {
#if defined(TILES)
void draw_cone_aoe(const tripoint_bub_ms& origin, const std::map<tripoint_bub_ms, double>& aoe) {
    if (test_mode || !tilecontext) { return; }

    bucketed_points buckets = bucket_by_distance(origin, aoe);
    // That hardcoded value could be improved... Not sure about the name
    size_t max_bucket_count = std::min<size_t>(10, aoe.size());
    bucketed_points waves = optimal_bucketing(buckets, max_bucket_count);

    // This is copied from explosion code
    // Not sure if it couldn't be cleaner, without that lambda capture thing
    one_bucket combined_layer;
    combined_layer.reserve(aoe.size());

    wave_animation anim;

    shared_ptr_fast<game::draw_callback_t> wave_cb = make_shared_fast<game::draw_callback_t>([&]() {
        tilecontext->init_draw_cone_aoe(origin, combined_layer);
    });
    g->add_draw_callback(wave_cb);

    for (const one_bucket& layer : waves) {
        // Older layers get a fade effect
        for (point_with_value& pv : combined_layer) { pv.val *= 1.0 - (2.0 / max_bucket_count); }
        combined_layer.insert(combined_layer.end(), layer.begin(), layer.end());
        if (std::ranges::any_of(combined_layer, [](const point_with_value& element) {
                return is_point_visible(tripoint_bub_ms(element.pt));
            })) {
            anim.progress();
        }
    }

    tilecontext->void_cone_aoe();
}
#else
void draw_cone_aoe(const tripoint_bub_ms&, const std::map<tripoint_bub_ms, double>&) {}
#endif
} // namespace ranged

bool minimap_requires_animation() {
#if defined(TILES)
    return tilecontext->minimap_requires_animation();
#else
    return false;
#endif // TILES
}

bool terrain_requires_animation() {
#if defined(TILES)
    return tilecontext->terrain_requires_animation();
#else
    return false;
#endif // TILES
}
