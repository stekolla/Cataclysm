#pragma once

#include "json.h"
#include "path_info.h"

#include <array>
#include <fstream>
#include <string>

template <typename ColorType> class color_loader {
public:
    static constexpr size_t COLOR_NAMES_COUNT = 16;

private:
    static ColorType from_rgb(int r, int g, int b);

    // color names as read from the json file
    static const std::array<std::string, COLOR_NAMES_COUNT>& main_color_names() {
        static const std::array<std::string, COLOR_NAMES_COUNT> names{
            {"BLACK", "RED", "GREEN", "BROWN", "BLUE", "MAGENTA", "CYAN", "GRAY", "DGRAY", "LRED",
             "LGREEN", "YELLOW", "LBLUE", "LMAGENTA", "LCYAN", "WHITE"}};
        return names;
    }

public:
    auto load(std::array<ColorType, COLOR_NAMES_COUNT>& colors) -> void {
        std::ifstream colorfile(PATH_INFO::colors(), std::ifstream::in | std::ifstream::binary);
        JsonIn jsin(colorfile);
        jsin.start_array();
        if (jsin.end_array()) { jsin.error("Expected a color definition"); }
        do {
            auto definition = jsin.get_object();
            definition.get_string("type");
            for (size_t c = 0; c < colors.size(); ++c) {
                auto rgb = definition.get_array(main_color_names()[c]);
                colors[c] = from_rgb(rgb.get_int(0), rgb.get_int(1), rgb.get_int(2));
            }
            definition.finish();
        } while (!jsin.end_array());
    }
};
