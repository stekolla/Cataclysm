#if defined(TILES)
#    include "weather_visuals.h"

#    include "avatar.h"
#    include "calendar.h"
#    include "game/creature_lookup.h"
#    include "map/level_cache.h"
#    include "map/map.h"
#    include "sdl_utils.h"
#    include "sdl_wrappers.h"
#    include "weather.h"
#    include "weather_type.h"

#    include <algorithm>
#    include <cmath>
#    include <cstdint>
#    include <vector>

namespace weather_visuals {
namespace {
struct appearance {
    SDL_Color daylight;
    double spacing = 0; // Tile distance between particles in each layer.
    double speed = 0;   // Tiles per second.
    int length = 0;     // Pixels at 32px zoom.
};

auto style(const weather_type_id& id) -> appearance {
    if (id->precip == precip_class::none) {
        if (id->sun_intensity == sun_intensity_type::high) { return {{255, 209, 101, 18}}; }
        if (id->light_modifier < 0) { return {{73, 91, 119, 24}}; }
        return {};
    }
    if (id->acidic) {
        if (id->precip == precip_class::heavy) { return {{97, 124, 40, 38}, 3, 8, 13}; }
        return {{157, 174, 61, 22}, 5.5, 4, 5};
    }
    if (!id->rains) {
        if (id->sound_category == weather_sound_category::snowstorm) {
            return {{191, 213, 230, 39}, 2.2, 2.4, 4};
        }
        if (id->precip == precip_class::heavy) { return {{194, 212, 233, 26}, 3.4, 1.5, 3}; }
        if (id->precip == precip_class::light) { return {{190, 209, 230, 16}, 5, 1, 2}; }
        return {{190, 209, 230, 10}, 8, 0.8, 2};
    }
    if (id->sound_category == weather_sound_category::thunder) {
        if (id.str() == "lightning") { return {{34, 34, 75, 62}, 2.2, 10, 17}; }
        return {{24, 39, 65, 54}, 2.5, 9, 15};
    }
    switch (id->precip) {
        case precip_class::very_light:
            return {{64, 92, 124, 14}, 8, 3, 3};
        case precip_class::light:
            return {{56, 85, 119, 20}, 5.5, 4, 5};
        case precip_class::medium:
            return {{45, 73, 111, 29}, 4, 6, 9};
        default:
            return {{30, 55, 90, 41}, 2.9, 8, 13};
    }
}

// Stable jitter for a moving world-space grid. Redrawing never advances the game RNG.
auto jitter(uint32_t x, uint32_t y, uint32_t salt) -> double {
    uint32_t n = x * 0x9e3779b9U + y * 0x85ebca6bU + salt;
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    return (n & 0xffffU) / 65536.0;
}

using batch = std::vector<SDL_FRect>;

void paint(SDL_Renderer* renderer, const batch& rects, SDL_Color color) {
    if (rects.empty()) { return; }
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderFillRects(renderer, rects.data(), static_cast<int>(rects.size()));
}
} // namespace

void draw(SDL_Renderer* renderer, const viewport& view) {
    const auto& weather = get_weather();
    const auto& id = weather.weather_id;
    if (view.origin.z() < 0 || id.is_null() || view.size.x <= 0 || view.size.y <= 0) { return; }
    const appearance fx = style(id);
    const bool tint = fx.daylight.a && is_day(calendar::turn);
    const bool falling = view.animate && fx.spacing > 0;
    if (!tint && !falling) { return; }

    const int cols = (view.size.x + view.tile.x - 1) / view.tile.x;
    const int rows = (view.size.y + view.tile.y - 1) / view.tile.y;
    const map& here = get_map();
    const auto& level = here.get_cache_ref(view.origin.z());
    const auto& visibility = here.get_visibility_variables_cache();
    const avatar& you = get_avatar();
    batch shade;
    std::vector<bool> exposed(cols * rows);
    bool outdoors = false;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            const auto p = view.origin + point(x, y);
            if (!here.inbounds(p)
                || here.get_visibility(level.visibility_cache[level.idx(p.x(), p.y())], visibility)
                       != VIS_CLEAR
                || weather::is_sheltered(here, p)) {
                continue;
            }
            outdoors = true;
            if (tint) {
                const int left = x * view.tile.x;
                const int top = y * view.tile.y;
                shade.push_back(
                    {float(view.dest.x + left), float(view.dest.y + top),
                     float(std::min(view.tile.x, view.size.x - left)),
                     float(std::min(view.tile.y, view.size.y - top))});
            }
            if (falling) {
                const auto* actor = critter_at(p, true);
                exposed[y * cols + x] = !actor || (actor != &you && !you.sees(*actor));
            }
        }
    }
    if (!outdoors) { return; }
    constexpr auto flags = sdl_render_state_flags::draw_color | sdl_render_state_flags::blend_mode;
    const auto state = sdl_save_render_state<flags>(renderer);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    paint(renderer, shade, fx.daylight);
    if (falling) {
        batch trails;
        batch tips;
        const int pixel = std::max(1, view.tile.x / 32);
        const auto mark = [&](batch& target, int x, int y) {
            if (x < 0 || y < 0 || x >= view.size.x || y >= view.size.y
                || !exposed[y / view.tile.y * cols + x / view.tile.x]) {
                return;
            }
            target.push_back(
                {float(view.dest.x + x), float(view.dest.y + y),
                 float(std::min({pixel, view.size.x - x, view.tile.x - x % view.tile.x})),
                 float(std::min({pixel, view.size.y - y, view.tile.y - y % view.tile.y}))});
        };
        const bool snow = !id->rains;
        const auto origin = bub_to_abs(view.origin);
        const double t = SDL_GetTicks() * 0.001;
        const double angle = weather.winddirection * 0.017453292519943295;
        const double wind = std::clamp(weather.windspeed / 30.0, 0.0, 1.0);
        const double vx = -std::sin(angle) * wind * (snow ? 3.5 : fx.speed * 0.8);
        const double vy = fx.speed * (1 + 0.25 * wind * std::cos(angle));
        const int length = std::max(2, fx.length * view.tile.y / 32);
        for (int layer = 0; layer < 2; ++layer) {
            const double time = t * (layer ? 1.0 : 0.78);
            const double dx = vx * time - origin.x();
            const double dy = vy * time - origin.y();
            const unsigned salt = layer * 5371U;
            for (int j = std::floor((-1 - dy) / fx.spacing); j * fx.spacing + dy < rows + 1; ++j) {
                for (int i = std::floor((-1 - dx) / fx.spacing); i * fx.spacing + dx < cols + 1;
                     ++i) {
                    const double phase = jitter(i, j, salt + 3);
                    const double sway = snow ? 0.33 * std::sin(t * 1.8 + phase * 6.28) : 0;
                    const int x = std::floor(
                        ((i + jitter(i, j, salt + 1)) * fx.spacing + dx + sway) * view.tile.x);
                    const int y = std::floor(
                        ((j + jitter(i, j, salt + 2)) * fx.spacing + dy) * view.tile.y);
                    mark(tips, x, y);
                    if (snow) {
                        if (phase * fx.length > 1) {
                            mark(trails, x - pixel, y);
                            mark(trails, x + pixel, y);
                            mark(trails, x, y - pixel);
                            mark(trails, x, y + pixel);
                        }
                    } else {
                        for (int k = pixel; k < length; k += pixel) {
                            mark(trails, x - std::lround(k * vx / vy), y - k);
                        }
                        if (id->acidic) { mark(tips, x + pixel, y); }
                    }
                }
            }
        }
        paint(renderer, trails,
              id->acidic ? SDL_Color{176, 239, 70, 146}
              : snow     ? SDL_Color{220, 236, 255, 157}
                         : SDL_Color{137, 202, 255, 126});
        paint(renderer, tips,
              id->acidic ? SDL_Color{224, 255, 97, 232} : SDL_Color{231, 248, 255, 220});
    }
    sdl_restore_render_state(renderer, state);
}
} // namespace weather_visuals
#endif
