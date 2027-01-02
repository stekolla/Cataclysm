#pragma once

#include <string_view>

class Character;

// Each field names a Dusk paper doll variant. An empty field omits its layer.
struct character_appearance {
    std::string_view skin = "medium";
    std::string_view eyes = "brown";
    std::string_view hair = "short";
    std::string_view hair_color = "brown";
    std::string_view facial_hair;
    std::string_view clothing = "bare";
    std::string_view pack;
    std::string_view headgear;
    std::string_view weapon;

    auto operator==(const character_appearance&) const -> bool = default;
};

auto get_character_appearance(const Character& who) -> character_appearance;
