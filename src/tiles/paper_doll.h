#pragma once

#if defined(TILES)
#    include "cata_tiles.h"
#    include "tiles/character_appearance.h"
#    include "tiles/character_motion.h"

#    include <array>
#    include <list>
#    include <string>
#    include <unordered_map>
#    include <vector>

class JsonObject;

// The tileset owns both the read-only source pixels and the bounded cache of
// finished sprites. No character or item pointers survive a draw.
class paper_doll {
public:
    struct appearance {
        character_appearance look;
        int direction;
        character_motion::stance stance;
        bool attacking;
        bool marker;
        color_pixel_function_pointer filter;
        auto operator==(const appearance&) const -> bool = default;
    };
    struct composite {
        texture image;
        int offset;
        bool drew_weapon;
    };

    paper_doll(const JsonObject& config, std::vector<SDL_Surface_Ptr> sources);
    auto resolve(const appearance& key) -> const composite&;

private:
    struct frame {
        const SDL_Surface* sheet;
        SDL_Rect rect;
        point pivot;
    };
    struct entry {
        appearance key;
        composite sprite;
    };
    using palette = std::array<SDL_Color, 3>;
    using palette_map = std::unordered_map<std::string, palette>;

    std::vector<SDL_Surface_Ptr> sheets;
    std::unordered_map<std::string, frame> frames;
    std::unordered_map<std::string, point> grips;
    palette_map skin, hair, eyes;
    std::list<entry> recent;

    auto compose(const appearance& key) const -> composite;
};
#endif
