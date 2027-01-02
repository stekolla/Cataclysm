#include "tiles/paper_doll.h"

#if defined(TILES)

#    include "json.h"
#    include "sdltiles.h"

#    include <algorithm>
#    include <stdexcept>
#    include <utility>

namespace {
constexpr int tile_size = 32;
constexpr size_t cache_capacity = 128;

auto row(const SDL_Surface& surface, int y) -> const SDL_Color* {
    return reinterpret_cast<const SDL_Color*>(
        static_cast<const Uint8*>(surface.pixels) + y * surface.pitch);
}
} // namespace

paper_doll::paper_doll(const JsonObject& config, std::vector<SDL_Surface_Ptr> sources)
    : sheets(std::move(sources)) {
    const auto palettes = config.get_object("palettes");
    auto read = [&](const std::string& group, palette_map& out, size_t count) {
        for (const JsonMember& member : palettes.get_object(group)) {
            const auto values = member.get_array();
            if (values.size() != count) { member.throw_error("Incorrect paper doll palette size"); }
            auto& colors = out[member.name()];
            for (size_t i = 0; i < count; ++i) {
                const int rgb = values.get_int(i);
                if (rgb < 0 || rgb > 0xffffff) { member.throw_error("Invalid RGB color"); }
                colors[i] =
                    {static_cast<Uint8>(rgb >> 16), static_cast<Uint8>(rgb >> 8),
                     static_cast<Uint8>(rgb), 255};
            }
        }
    };
    read("skin", skin, 3);
    read("eyes", eyes, 1);
    read("hair", hair, 3);
    std::vector<int> sizes;
    for (const JsonObject& source : config.get_array("sheets")) {
        source.allow_omitted_members();
        const int size = source.get_int("size");
        const auto& sheet = sheets.at(sizes.size());
        if ((size != tile_size && size != 2 * tile_size) || !sheet
            || sheet->format != sdl_color_pixel_format || sheet->w % size || sheet->h % size) {
            source.throw_error("Invalid character sheet");
        }
        sizes.push_back(size);
    }
    for (const JsonMember& member : config.get_object("grips")) {
        const auto coords = member.get_array();
        grips.emplace(member.name(), point(coords.get_int(0), coords.get_int(1)));
    }
    for (const JsonMember& member : config.get_object("frames")) {
        const auto v = member.get_array();
        const bool weapon = member.name().starts_with("paper_weapon_");
        if (v.size() != (weapon ? 4 : 2)) { member.throw_error("Invalid character frame"); }
        const int page = v.get_int(0);
        const int index = v.get_int(1);
        if (page < 0 || static_cast<size_t>(page) >= sizes.size()) {
            member.throw_error("Invalid character sheet index");
        }
        const auto* sheet = sheets[page].get();
        const int size = sizes[page];
        const int columns = sheet->w / size;
        if (index < 0 || index >= columns * (sheet->h / size)) {
            member.throw_error("Invalid character sprite index");
        }
        const SDL_Rect rect{index % columns * size, index / columns * size, size, size};
        const auto pivot = weapon ? point(v.get_int(2), v.get_int(3)) : point_zero;
        frames.emplace(member.name(), frame{sheet, rect, pivot});
    }
}

auto paper_doll::resolve(const appearance& key) -> const composite& {
    const auto hit = std::ranges::find(recent, key, &entry::key);
    if (hit != recent.end()) {
        recent.splice(recent.begin(), recent, hit);
    } else {
        recent.push_front({key, compose(key)});
        if (recent.size() > cache_capacity) { recent.pop_back(); }
    }
    return recent.front().sprite;
}

auto paper_doll::compose(const appearance& key) const -> composite {
    using character_motion::stance;
    static constexpr std::array directions{"n", "ne", "e", "se", "s", "sw", "w", "nw"};
    const std::string_view facing = directions.at(key.direction);
    std::string pose(facing);
    switch (key.stance) {
        case stance::stand:
            pose += key.attacking ? "_attack" : "_idle";
            break;
        case stance::stride:
            pose += "_stride";
            break;
        case stance::prone:
            pose += "_prone";
            break;
        case stance::crouch:
            pose += "_crouch";
            break;
    }
    const auto& look = key.look;
    const int pad = key.attacking && !look.weapon.empty() ? tile_size / 2 : 0;
    const int width = tile_size + 2 * pad;
    auto target = CreateSurface(sdl_color_pixel_format, width, width);
    SDL_ClearSurface(target.get(), 0, 0, 0, 0);
    auto paint = [&](const frame& part, point origin, const palette* colors) {
        const auto& r = part.rect;
        for (int y = 0; y < r.h; ++y) {
            const int ty = y + origin.y + pad;
            if (ty < 0 || ty >= width) { continue; }
            const auto* src = row(*part.sheet, r.y + y) + r.x;
            auto* dest = reinterpret_cast<SDL_Color*>(
                static_cast<Uint8*>(target->pixels) + ty * target->pitch);
            for (int x = 0; x < r.w; ++x) {
                const int tx = x + origin.x + pad;
                if (!src[x].a || tx < 0 || tx >= width) { continue; }
                SDL_Color pixel = src[x];
                // Opaque palette slots are reserved only on recolorable layers.
                if (colors && pixel.r == 255 && pixel.g == 0 && pixel.b >= 1 && pixel.b <= 3) {
                    pixel = (*colors)[pixel.b - 1];
                }
                // Only the bottom layer's contact shadow is translucent.
                dest[tx] = key.filter ? key.filter(pixel) : pixel;
            }
        }
    };
    const auto layer = [&](std::string name, const palette* colors = nullptr) {
        const auto it = frames.find("paper_" + name + "_" + pose);
        // Invisible features, such as eyes in the rear view, have no frame.
        if (it != frames.end()) { paint(it->second, point_zero, colors); }
    };
    bool drew_weapon = false;
    const auto weapon = [&] {
        if (look.weapon.empty()) { return; }
        std::string grip = pose;
        if (key.attacking && (key.stance == stance::crouch || key.stance == stance::prone)) {
            grip += "_attack";
        }
        const auto it = frames.find("paper_weapon_" + std::string(look.weapon) + "_" + grip);
        if (it == frames.end()) { return; }
        paint(it->second, grips.at(grip) - it->second.pivot, nullptr);
        drew_weapon = true;
    };
    layer("base_default");
    if (facing.starts_with('n')) { weapon(); }
    layer("clothes_" + std::string(look.clothing));
    if (!look.pack.empty()) { layer("pack_" + std::string(look.pack)); }
    if (!facing.starts_with('n')) { weapon(); }
    layer("head", &skin.at(std::string(look.skin)));
    if (!look.eyes.empty()) { layer("eyes", &eyes.at(std::string(look.eyes))); }
    const auto& hair_colors = hair.at(std::string(look.hair_color));
    if (!look.hair.empty()) { layer("hair_" + std::string(look.hair), &hair_colors); }
    if (!look.facial_hair.empty()) {
        layer("beard_" + std::string(look.facial_hair), &hair_colors);
    }
    if (!look.headgear.empty()) { layer("headgear_" + std::string(look.headgear)); }
    if (key.marker) { paint(frames.at("paper_player_marker"), point_zero, nullptr); }
    auto image = CreateTextureFromSurface(get_sdl_renderer(), target);
    if (!image) { throw std::runtime_error("Failed to upload character texture"); }
    return {texture(std::move(image), SDL_Rect{0, 0, width, width}), -pad, drew_weapon};
}
#endif
