#pragma once

#include "json.h"
#include "sdl_utils.h"

#include <SDL3/SDL.h>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Resolve the finite set of authored variants directly into existing atlas slots.
// Only bases needed by a later sheet survive beyond the current upload.
class sprite_layers {
    using palette = std::unordered_map<int, SDL_Color>;
    std::unordered_map<int, SDL_Surface_Ptr> shared;

    static int rgb(const SDL_Color c) { return c.r << 16 | c.g << 8 | c.b; }

    static palette colors(JsonArray& pairs) {
        if (pairs.size() % 2) { pairs.throw_error("Incomplete sprite palette"); }
        palette result;
        for (size_t i = 0; i < pairs.size(); i += 2) {
            const int from = pairs.get_int(i);
            const int to = pairs.get_int(i + 1);
            if (from < 0 || from > 0xffffff || to < 0 || to > 0xffffff
                || !result.emplace(from, SDL_Color{Uint8(to >> 16), Uint8(to >> 8), Uint8(to), 255})
                        .second) {
                pairs.throw_error("Invalid sprite palette");
            }
        }
        return result;
    }

    // Transparent pixels inherit the base. Opaque magenta cuts out a pixel.
    // Other pixels replace it exactly, including the authored alpha.
    static void overlay(
        SDL_Surface& dst, SDL_Rect out, SDL_Surface& src, SDL_Rect in, const palette& paint) {
        for (int y = 0; y < out.h; ++y) {
            auto* row =
                static_cast<SDL_Color*>(dst.pixels) + (out.y + y) * (dst.pitch / sizeof(SDL_Color))
                + out.x;
            const auto* base =
                static_cast<const SDL_Color*>(src.pixels)
                + (in.y + y) * (src.pitch / sizeof(SDL_Color)) + in.x;
            for (int x = 0; x < out.w; ++x) {
                auto& pixel = row[x];
                if (!pixel.a) {
                    pixel = base[x];
                    if (pixel.a == 255 && !paint.empty()) {
                        const auto it = paint.find(rgb(pixel));
                        if (it != paint.end()) { pixel = it->second; }
                    }
                } else if (pixel.a == 255 && rgb(pixel) == 0xff00ff) {
                    pixel = {};
                }
            }
        }
    }

public:
    void apply(SDL_Surface& sheet, const JsonObject& def, int offset, int w, int h) {
        if (sheet.format != sdl_color_pixel_format || sheet.w % w || sheet.h % h) {
            def.throw_error("Invalid sprite layer sheet");
        }
        const int columns = sheet.w / w;
        const auto region = [&](int index) {
            if (index < offset || (index - offset) / columns >= sheet.h / h) {
                def.throw_error("Sprite layer outside sheet");
            }
            const int local = index - offset;
            return SDL_Rect{local % columns * w, local / columns * h, w, h};
        };
        std::vector<palette> palettes;
        for (JsonArray pairs : def.get_array("palettes")) { palettes.push_back(colors(pairs)); }
        const auto variants = def.get_array("variants");
        std::unordered_set<int> targets;
        for (JsonArray recipe : variants) {
            if (recipe.size() != 3 || !targets.insert(recipe.get_int(1)).second) {
                recipe.throw_error("Invalid or duplicate sprite layer");
            }
        }
        for (JsonArray recipe : variants) {
            const int id = recipe.get_int(0);
            const auto out = region(recipe.get_int(1));
            const size_t paint = recipe.get_int(2);
            if (targets.contains(id) || paint >= palettes.size()) {
                recipe.throw_error("Invalid sprite base or palette");
            }
            if (id >= offset) {
                overlay(sheet, out, sheet, region(id), palettes[paint]);
            } else {
                const auto it = shared.find(id);
                if (it == shared.end() || it->second->w != w || it->second->h != h) {
                    recipe.throw_error("Missing or incompatible shared sprite");
                }
                overlay(sheet, out, *it->second, SDL_Rect{0, 0, w, h}, palettes[paint]);
            }
        }
        for (const int id : def.get_array("exports")) {
            const auto rect = region(id);
            if (targets.contains(id) || shared.contains(id)) {
                def.throw_error("Invalid shared sprite");
            }
            auto copy = create_surface_32(w, h);
            SDL_SetSurfaceBlendMode(&sheet, SDL_BLENDMODE_NONE);
            if (!SDL_BlitSurface(&sheet, &rect, copy.get(), nullptr)) {
                throw std::runtime_error(SDL_GetError());
            }
            shared.emplace(id, std::move(copy));
        }
    }
};
