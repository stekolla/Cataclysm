#include "color.h"

#include "cata_utility.h"
#include "debug.h"
#include "json.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "ui/grid_paint.h"
#include "ui/text_grid.h"

#include <algorithm> // for std::count
#include <iterator>

void nc_color::serialize(JsonOut& jsout) const { jsout.write(attribute_value); }

void nc_color::deserialize(JsonIn& jsin) {
    if (jsin.test_int()) {
        attribute_value = jsin.get_int();
    } else if (jsin.test_string()) {
        const nc_color out = color_from_string(jsin.get_string());
        if (out == c_unset) { jsin.error("invalid color name"); }
        attribute_value = out.attribute_value;
    } else {
        jsin.error("expected color string or legacy int identifier");
    }
}

color_manager& get_all_colors() {
    static color_manager single_instance;
    return single_instance;
}

std::unordered_map<std::string, note_color> color_by_string_map;

void color_manager::finalize() {
    static const std::array<std::string, NUM_HL> hilights = {
        {"", "red", "white", "green", "yellow", "magenta", "cyan"}};

    for (auto& entry : color_array) {
        entry.invert = get(entry.invert_id);

        inverted_map[entry.color] = entry.col_id;
        inverted_map[entry.invert] = entry.invert_id;
    }

    // Highlight lookup uses the completed inverse map.
    for (auto& entry : color_array) {
        const std::string my_name = get_name(entry.color);
        const std::string root = my_name.substr(2, my_name.length() - 2);
        const size_t underscore_num =
            std::count(root.begin(), root.end(), '_') - (root.find("light_") != std::string::npos)
            - (root.find("dark_") != std::string::npos);
        // do not try to highlight color pairs, highlighted, background, and invalid colors
        if (my_name.substr(0, 2) == "c_" && root != "unset" && underscore_num < 1) {
            for (size_t j = 0; j < NUM_HL; j++) {
                entry.highlight[j] = highlight_from_names(my_name, hilights[j]);
            }
        }
    }
}

nc_color color_manager::name_to_color(
    const std::string& name, const report_color_error color_error) const {
    return get(name_to_id(name, color_error));
}

color_id color_manager::name_to_id(
    const std::string& name, const report_color_error color_error) const {
    auto iter = name_map.find(name);
    if (iter == name_map.end()) {
        if (color_error == report_color_error::yes) { debugmsg("couldn't parse color: %s", name); }
        return def_c_unset;
    }

    return iter->second;
}

std::string color_manager::id_to_name(const color_id id) const { return color_array[id].name; }

color_id color_manager::color_to_id(const nc_color& color) const {
    auto iter = inverted_map.find(color);
    if (iter != inverted_map.end()) { return iter->second; }

    // Optimally this shouldn't happen, but allow for now
    for (const auto& entry : color_array) {
        if (entry.color == color) {
            debugmsg("Couldn't find color %d", color.operator int());
            return entry.col_id;
        }
    }

    debugmsg("Couldn't find color %d", color.operator int());
    return def_c_unset;
}

nc_color color_manager::get(const color_id id) const {
    if (id >= num_colors) {
        debugmsg("Invalid color index: %d. Color array size: %zd", id, color_array.size());
        return nc_color();
    }

    return color_array[id].color;
}

std::string color_manager::get_name(const nc_color& color) const {
    color_id id = color_to_id(color);
    return id_to_name(id);
}

nc_color color_manager::get_invert(const nc_color& color) const {
    return color_array[color_to_id(color)].invert;
}

nc_color color_manager::get_random() const { return random_entry(color_array).color; }

void color_manager::add_color(
    const color_id col, const std::string& name, const nc_color& color_pair,
    const color_id inv_id) {
    color_array[col] =
        {.color = color_pair,
         .invert = {},
         .highlight = {},
         .col_id = col,
         .invert_id = inv_id,
         .name = name};
    inverted_map[color_pair] = col;
    name_map[name] = col;
}

nc_color color_manager::get_highlight(const nc_color& color, const hl_enum bg) const {
    const color_id id = color_to_id(color);
    const color_struct& st = color_array[id];
    const auto& hl = st.highlight;
    return hl[bg];
}

nc_color color_manager::highlight_from_names(
    const std::string& name, const std::string& bg_name) const {
    /*
    //             Base Name      Highlight      Red BG              White BG            Green BG
    Yellow BG add_hightlight("c_black",     "h_black",     "",                 "c_black_white",
    "c_black_green",    "c_black_yellow",   "c_black_magenta",      "c_black_cyan");
    add_hightlight("c_white",     "h_white",     "c_white_red",      "c_white_white",
    "c_white_green",    "c_white_yellow",   "c_white_magenta",      "c_white_cyan"); etc.
    */

    std::string hi_name;

    if (bg_name.empty()) { // c_black -> h_black
        hi_name = "h_" + name.substr(2, name.length() - 2);
    } else {
        hi_name = name + "_" + bg_name;
    }

    color_id id = name_to_id(hi_name);
    return color_array[id].color;
}

void color_manager::load_default() {
    static const auto color_pair = [](const int n) { return nc_color::from_color_pair_index(n); };
    //        Color         Name      Color Pair      Invert
    add_color(def_c_black, "c_black", color_pair(30), def_i_black);
    add_color(def_c_white, "c_white", color_pair(1).bold(), def_i_white);
    add_color(def_c_light_gray, "c_light_gray", color_pair(1), def_i_light_gray);
    add_color(def_c_dark_gray, "c_dark_gray", color_pair(30).bold(), def_i_dark_gray);
    add_color(def_c_red, "c_red", color_pair(2), def_i_red);
    add_color(def_c_green, "c_green", color_pair(3), def_i_green);
    add_color(def_c_blue, "c_blue", color_pair(4), def_i_blue);
    add_color(def_c_cyan, "c_cyan", color_pair(5), def_i_cyan);
    add_color(def_c_magenta, "c_magenta", color_pair(6), def_i_magenta);
    add_color(def_c_brown, "c_brown", color_pair(7), def_i_brown);
    add_color(def_c_light_red, "c_light_red", color_pair(2).bold(), def_i_light_red);
    add_color(def_c_light_green, "c_light_green", color_pair(3).bold(), def_i_light_green);
    add_color(def_c_light_blue, "c_light_blue", color_pair(4).bold(), def_i_light_blue);
    add_color(def_c_light_cyan, "c_light_cyan", color_pair(5).bold(), def_i_light_cyan);
    add_color(def_c_pink, "c_pink", color_pair(6).bold(), def_i_pink);
    add_color(def_c_yellow, "c_yellow", color_pair(7).bold(), def_i_yellow);

    add_color(def_h_black, "h_black", color_pair(20), def_c_blue);
    add_color(def_h_white, "h_white", color_pair(15).bold(), def_c_light_blue_white);
    add_color(def_h_light_gray, "h_light_gray", color_pair(15), def_c_blue_white);
    add_color(def_h_dark_gray, "h_dark_gray", color_pair(20).bold(), def_c_light_blue);
    add_color(def_h_red, "h_red", color_pair(16), def_c_blue_red);
    add_color(def_h_green, "h_green", color_pair(17), def_c_blue_green);
    add_color(def_h_blue, "h_blue", color_pair(20), def_h_blue);
    add_color(def_h_cyan, "h_cyan", color_pair(19), def_c_blue_cyan);
    add_color(def_h_magenta, "h_magenta", color_pair(21), def_c_blue_magenta);
    add_color(def_h_brown, "h_brown", color_pair(22), def_c_blue_yellow);
    add_color(def_h_light_red, "h_light_red", color_pair(16).bold(), def_c_light_blue_red);
    add_color(def_h_light_green, "h_light_green", color_pair(17).bold(), def_c_light_blue_green);
    add_color(def_h_light_blue, "h_light_blue", color_pair(18).bold(), def_h_light_blue);
    add_color(def_h_light_cyan, "h_light_cyan", color_pair(19).bold(), def_c_light_blue_cyan);
    add_color(def_h_pink, "h_pink", color_pair(21).bold(), def_c_light_blue_magenta);
    add_color(def_h_yellow, "h_yellow", color_pair(22).bold(), def_c_light_blue_yellow);

    add_color(def_i_black, "i_black", color_pair(32), def_c_black);
    add_color(def_i_white, "i_white", color_pair(8).blink(), def_c_white);
    add_color(def_i_light_gray, "i_light_gray", color_pair(8), def_c_light_gray);
    add_color(def_i_dark_gray, "i_dark_gray", color_pair(32).blink(), def_c_dark_gray);
    add_color(def_i_red, "i_red", color_pair(9), def_c_red);
    add_color(def_i_green, "i_green", color_pair(10), def_c_green);
    add_color(def_i_blue, "i_blue", color_pair(11), def_c_blue);
    add_color(def_i_cyan, "i_cyan", color_pair(12), def_c_cyan);
    add_color(def_i_magenta, "i_magenta", color_pair(13), def_c_magenta);
    add_color(def_i_brown, "i_brown", color_pair(14), def_c_brown);
    add_color(def_i_light_red, "i_light_red", color_pair(9).blink(), def_c_light_red);
    add_color(def_i_light_green, "i_light_green", color_pair(10).blink(), def_c_light_green);
    add_color(def_i_light_blue, "i_light_blue", color_pair(11).blink(), def_c_light_blue);
    add_color(def_i_light_cyan, "i_light_cyan", color_pair(12).blink(), def_c_light_cyan);
    add_color(def_i_pink, "i_pink", color_pair(13).blink(), def_c_pink);
    add_color(def_i_yellow, "i_yellow", color_pair(14).blink(), def_c_yellow);

    add_color(def_c_black_red, "c_black_red", color_pair(9).bold(), def_c_red);
    add_color(def_c_white_red, "c_white_red", color_pair(23).bold(), def_c_red_white);
    add_color(def_c_light_gray_red, "c_light_gray_red", color_pair(23), def_c_light_red_white);
    add_color(def_c_dark_gray_red, "c_dark_gray_red", color_pair(9), def_c_dark_gray_red);
    add_color(def_c_red_red, "c_red_red", color_pair(9), def_c_red_red);
    add_color(def_c_green_red, "c_green_red", color_pair(25), def_c_red_green);
    add_color(def_c_blue_red, "c_blue_red", color_pair(26), def_h_red);
    add_color(def_c_cyan_red, "c_cyan_red", color_pair(27), def_c_red_cyan);
    add_color(def_c_magenta_red, "c_magenta_red", color_pair(28), def_c_red_magenta);
    add_color(def_c_brown_red, "c_brown_red", color_pair(29), def_c_red_yellow);
    add_color(def_c_light_red_red, "c_light_red_red", color_pair(24).bold(), def_c_red_red);
    add_color(def_c_light_green_red, "c_light_green_red", color_pair(25).bold(),
              def_c_light_red_green);
    add_color(def_c_light_blue_red, "c_light_blue_red", color_pair(26).bold(), def_h_light_red);
    add_color(def_c_light_cyan_red, "c_light_cyan_red", color_pair(27).bold(), def_c_light_red_cyan);
    add_color(def_c_pink_red, "c_pink_red", color_pair(28).bold(), def_c_light_red_magenta);
    add_color(def_c_yellow_red, "c_yellow_red", color_pair(29).bold(), def_c_red_yellow);

    add_color(def_c_unset, "c_unset", color_pair(31), def_c_unset);

    add_color(def_c_black_white, "c_black_white", color_pair(32), def_c_light_gray);
    add_color(def_c_dark_gray_white, "c_dark_gray_white", color_pair(32).bold(), def_c_white);
    add_color(def_c_light_gray_white, "c_light_gray_white", color_pair(33), def_c_light_gray_white);
    add_color(def_c_white_white, "c_white_white", color_pair(33).bold(), def_c_white_white);
    add_color(def_c_red_white, "c_red_white", color_pair(34), def_c_white_red);
    add_color(def_c_light_red_white, "c_light_red_white", color_pair(34).bold(),
              def_c_light_gray_red);
    add_color(def_c_green_white, "c_green_white", color_pair(35), def_c_light_gray_green);
    add_color(def_c_light_green_white, "c_light_green_white", color_pair(35).bold(),
              def_c_white_green);
    add_color(def_c_brown_white, "c_brown_white", color_pair(36), def_c_light_gray_yellow);
    add_color(def_c_yellow_white, "c_yellow_white", color_pair(36).bold(), def_c_white_yellow);
    add_color(def_c_blue_white, "c_blue_white", color_pair(37), def_h_light_gray);
    add_color(def_c_light_blue_white, "c_light_blue_white", color_pair(37).bold(), def_h_white);
    add_color(def_c_magenta_white, "c_magenta_white", color_pair(38), def_c_light_gray_magenta);
    add_color(def_c_pink_white, "c_pink_white", color_pair(38).bold(), def_c_white_magenta);
    add_color(def_c_cyan_white, "c_cyan_white", color_pair(39), def_c_light_gray_cyan);
    add_color(def_c_light_cyan_white, "c_light_cyan_white", color_pair(39).bold(), def_c_white_cyan);

    add_color(def_c_black_green, "c_black_green", color_pair(40), def_c_green);
    add_color(def_c_dark_gray_green, "c_dark_gray_green", color_pair(40).bold(), def_c_light_green);
    add_color(def_c_light_gray_green, "c_light_gray_green", color_pair(41), def_c_green_white);
    add_color(def_c_white_green, "c_white_green", color_pair(41).bold(), def_c_light_green_white);
    add_color(def_c_red_green, "c_red_green", color_pair(42), def_c_green_red);
    add_color(def_c_light_red_green, "c_light_red_green", color_pair(42).bold(),
              def_c_light_green_red);
    add_color(def_c_green_green, "c_green_green", color_pair(43), def_c_green_green);
    add_color(def_c_light_green_green, "c_light_green_green", color_pair(43).bold(),
              def_c_light_green_green);
    add_color(def_c_brown_green, "c_brown_green", color_pair(44), def_c_green_yellow);
    add_color(def_c_yellow_green, "c_yellow_green", color_pair(44).bold(), def_c_light_green_yellow);
    add_color(def_c_blue_green, "c_blue_green", color_pair(45), def_h_green);
    add_color(def_c_light_blue_green, "c_light_blue_green", color_pair(45).bold(),
              def_h_light_green);
    add_color(def_c_magenta_green, "c_magenta_green", color_pair(46), def_c_green_magenta);
    add_color(def_c_pink_green, "c_pink_green", color_pair(46).bold(), def_c_light_green_magenta);
    add_color(def_c_cyan_green, "c_cyan_green", color_pair(47), def_c_green_cyan);
    add_color(def_c_light_cyan_green, "c_light_cyan_green", color_pair(47).bold(),
              def_c_light_green_cyan);

    add_color(def_c_black_yellow, "c_black_yellow", color_pair(48), def_c_brown);
    add_color(def_c_dark_gray_yellow, "c_dark_gray_yellow", color_pair(48).bold(), def_c_yellow);
    add_color(def_c_light_gray_yellow, "c_light_gray_yellow", color_pair(49), def_c_brown_white);
    add_color(def_c_white_yellow, "c_white_yellow", color_pair(49).bold(), def_c_yellow_white);
    add_color(def_c_red_yellow, "c_red_yellow", color_pair(50), def_c_yellow_red);
    add_color(def_c_light_red_yellow, "c_light_red_yellow", color_pair(50).bold(), def_c_yellow_red);
    add_color(def_c_green_yellow, "c_green_yellow", color_pair(51), def_c_brown_green);
    add_color(def_c_light_green_yellow, "c_light_green_yellow", color_pair(51).bold(),
              def_c_yellow_green);
    add_color(def_c_brown_yellow, "c_brown_yellow", color_pair(52), def_c_brown_yellow);
    add_color(def_c_yellow_yellow, "c_yellow_yellow", color_pair(52).bold(), def_c_yellow_yellow);
    add_color(def_c_blue_yellow, "c_blue_yellow", color_pair(53), def_h_brown);
    add_color(def_c_light_blue_yellow, "c_light_blue_yellow", color_pair(53).bold(), def_h_yellow);
    add_color(def_c_magenta_yellow, "c_magenta_yellow", color_pair(54), def_c_brown_magenta);
    add_color(def_c_pink_yellow, "c_pink_yellow", color_pair(54).bold(), def_c_yellow_magenta);
    add_color(def_c_cyan_yellow, "c_cyan_yellow", color_pair(55), def_c_brown_cyan);
    add_color(def_c_light_cyan_yellow, "c_light_cyan_yellow", color_pair(55).bold(),
              def_c_yellow_cyan);

    add_color(def_c_black_magenta, "c_black_magenta", color_pair(56), def_c_magenta);
    add_color(def_c_dark_gray_magenta, "c_dark_gray_magenta", color_pair(56).bold(), def_c_pink);
    add_color(def_c_light_gray_magenta, "c_light_gray_magenta", color_pair(57), def_c_magenta_white);
    add_color(def_c_white_magenta, "c_white_magenta", color_pair(57).bold(), def_c_pink_white);
    add_color(def_c_red_magenta, "c_red_magenta", color_pair(58), def_c_magenta_red);
    add_color(def_c_light_red_magenta, "c_light_red_magenta", color_pair(58).bold(), def_c_pink_red);
    add_color(def_c_green_magenta, "c_green_magenta", color_pair(59), def_c_magenta_green);
    add_color(def_c_light_green_magenta, "c_light_green_magenta", color_pair(59).bold(),
              def_c_pink_green);
    add_color(def_c_brown_magenta, "c_brown_magenta", color_pair(60), def_c_magenta_yellow);
    add_color(def_c_yellow_magenta, "c_yellow_magenta", color_pair(60).bold(), def_c_pink_yellow);
    add_color(def_c_blue_magenta, "c_blue_magenta", color_pair(61), def_h_magenta);
    add_color(def_c_light_blue_magenta, "c_light_blue_magenta", color_pair(61).bold(), def_h_pink);
    add_color(def_c_magenta_magenta, "c_magenta_magenta", color_pair(62), def_c_magenta_magenta);
    add_color(def_c_pink_magenta, "c_pink_magenta", color_pair(62).bold(), def_c_pink_magenta);
    add_color(def_c_cyan_magenta, "c_cyan_magenta", color_pair(63), def_c_magenta_cyan);
    add_color(def_c_light_cyan_magenta, "c_light_cyan_magenta", color_pair(63).bold(),
              def_c_pink_cyan);

    add_color(def_c_black_cyan, "c_black_cyan", color_pair(64), def_c_cyan);
    add_color(def_c_dark_gray_cyan, "c_dark_gray_cyan", color_pair(64).bold(), def_c_light_cyan);
    add_color(def_c_light_gray_cyan, "c_light_gray_cyan", color_pair(65), def_c_cyan_white);
    add_color(def_c_white_cyan, "c_white_cyan", color_pair(65).bold(), def_c_light_cyan_white);
    add_color(def_c_red_cyan, "c_red_cyan", color_pair(66), def_c_cyan_red);
    add_color(def_c_light_red_cyan, "c_light_red_cyan", color_pair(66).bold(), def_c_light_cyan_red);
    add_color(def_c_green_cyan, "c_green_cyan", color_pair(67), def_c_cyan_green);
    add_color(def_c_light_green_cyan, "c_light_green_cyan", color_pair(67).bold(),
              def_c_light_cyan_green);
    add_color(def_c_brown_cyan, "c_brown_cyan", color_pair(68), def_c_cyan_yellow);
    add_color(def_c_yellow_cyan, "c_yellow_cyan", color_pair(68).bold(), def_c_light_cyan_yellow);
    add_color(def_c_blue_cyan, "c_blue_cyan", color_pair(69), def_h_cyan);
    add_color(def_c_light_blue_cyan, "c_light_blue_cyan", color_pair(69).bold(), def_h_light_cyan);
    add_color(def_c_magenta_cyan, "c_magenta_cyan", color_pair(70), def_c_cyan_magenta);
    add_color(def_c_pink_cyan, "c_pink_cyan", color_pair(70).bold(), def_c_light_cyan_magenta);
    add_color(def_c_cyan_cyan, "c_cyan_cyan", color_pair(71), def_c_cyan_cyan);
    add_color(def_c_light_cyan_cyan, "c_light_cyan_cyan", color_pair(71).bold(),
              def_c_light_cyan_cyan);
    finalize();
}

void init_colors() {
    using namespace game_ui; // to get the base_color enumeration
    set_color_pair(1, white, black);
    set_color_pair(2, red, black);
    set_color_pair(3, green, black);
    set_color_pair(4, blue, black);
    set_color_pair(5, cyan, black);
    set_color_pair(6, magenta, black);
    set_color_pair(7, yellow, black);

    // Inverted Colors
    set_color_pair(8, black, white);
    set_color_pair(9, black, red);
    set_color_pair(10, black, green);
    set_color_pair(11, black, blue);
    set_color_pair(12, black, cyan);
    set_color_pair(13, black, magenta);
    set_color_pair(14, black, yellow);

    // Highlighted - blue background
    set_color_pair(15, white, blue);
    set_color_pair(16, red, blue);
    set_color_pair(17, green, blue);
    set_color_pair(18, blue, blue);
    set_color_pair(19, cyan, blue);
    set_color_pair(20, black, blue);
    set_color_pair(21, magenta, blue);
    set_color_pair(22, yellow, blue);

    // Red background - for monsters on fire
    set_color_pair(23, white, red);
    set_color_pair(24, red, red);
    set_color_pair(25, green, red);
    set_color_pair(26, blue, red);
    set_color_pair(27, cyan, red);
    set_color_pair(28, magenta, red);
    set_color_pair(29, yellow, red);

    set_color_pair(30, black, black);
    set_color_pair(31, white, black);

    set_color_pair(32, black, white);
    set_color_pair(33, white, white);
    set_color_pair(34, red, white);
    set_color_pair(35, green, white);
    set_color_pair(36, yellow, white);
    set_color_pair(37, blue, white);
    set_color_pair(38, magenta, white);
    set_color_pair(39, cyan, white);

    set_color_pair(40, black, green);
    set_color_pair(41, white, green);
    set_color_pair(42, red, green);
    set_color_pair(43, green, green);
    set_color_pair(44, yellow, green);
    set_color_pair(45, blue, green);
    set_color_pair(46, magenta, green);
    set_color_pair(47, cyan, green);

    set_color_pair(48, black, yellow);
    set_color_pair(49, white, yellow);
    set_color_pair(50, red, yellow);
    set_color_pair(51, green, yellow);
    set_color_pair(52, yellow, yellow);
    set_color_pair(53, blue, yellow);
    set_color_pair(54, magenta, yellow);
    set_color_pair(55, cyan, yellow);

    set_color_pair(56, black, magenta);
    set_color_pair(57, white, magenta);
    set_color_pair(58, red, magenta);
    set_color_pair(59, green, magenta);
    set_color_pair(60, yellow, magenta);
    set_color_pair(61, blue, magenta);
    set_color_pair(62, magenta, magenta);
    set_color_pair(63, cyan, magenta);

    set_color_pair(64, black, cyan);
    set_color_pair(65, white, cyan);
    set_color_pair(66, red, cyan);
    set_color_pair(67, green, cyan);
    set_color_pair(68, yellow, cyan);
    set_color_pair(69, blue, cyan);
    set_color_pair(70, magenta, cyan);
    set_color_pair(71, cyan, cyan);
    set_color_pair(static_cast<short>(grid_paint::frame), white, black);
    set_color_pair(static_cast<short>(grid_paint::title), white, black);
    set_color_pair(static_cast<short>(grid_paint::heading), cyan, black);
    set_color_pair(static_cast<short>(grid_paint::section), cyan, black);
    set_color_pair(static_cast<short>(grid_paint::marker), yellow, black);

    all_colors.load_default();

    // The short color codes (e.g. "br") are intentionally untranslatable.
    color_by_string_map = {
        {"br", {c_brown, translate_marker("brown")}},
        {"lg", {c_light_gray, translate_marker("light gray")}},
        {"dg", {c_dark_gray, translate_marker("dark gray")}},
        {"r", {c_light_red, translate_marker("light red")}},
        {"R", {c_red, translate_marker("red")}},
        {"g", {c_light_green, translate_marker("light green")}},
        {"G", {c_green, translate_marker("green")}},
        {"b", {c_light_blue, translate_marker("light blue")}},
        {"B", {c_blue, translate_marker("blue")}},
        {"W", {c_white, translate_marker("white")}},
        {"C", {c_cyan, translate_marker("cyan")}},
        {"c", {c_light_cyan, translate_marker("light cyan")}},
        {"P", {c_pink, translate_marker("pink")}},
        {"m", {c_magenta, translate_marker("magenta")}}};
}

nc_color invert_color(const nc_color& c) {
    const nc_color color = all_colors.get_invert(c);
    return static_cast<int>(color) > 0 ? color : c_pink;
}

nc_color hilite(const nc_color& c) {
    const nc_color color = all_colors.get_highlight(c, HL_BLUE);
    return static_cast<int>(color) > 0 ? color : h_white;
}

nc_color red_background(const nc_color& c) {
    const nc_color color = all_colors.get_highlight(c, HL_RED);
    return static_cast<int>(color) > 0 ? color : c_white_red;
}

nc_color white_background(const nc_color& c) {
    const nc_color color = all_colors.get_highlight(c, HL_WHITE);
    return static_cast<int>(color) > 0 ? color : c_black_white;
}

nc_color green_background(const nc_color& c) {
    const nc_color color = all_colors.get_highlight(c, HL_GREEN);
    return static_cast<int>(color) > 0 ? color : c_black_green;
}

nc_color yellow_background(const nc_color& c) {
    const nc_color color = all_colors.get_highlight(c, HL_YELLOW);
    return static_cast<int>(color) > 0 ? color : c_black_yellow;
}

nc_color magenta_background(const nc_color& c) {
    const nc_color color = all_colors.get_highlight(c, HL_MAGENTA);
    return static_cast<int>(color) > 0 ? color : c_black_magenta;
}

nc_color cyan_background(const nc_color& c) {
    const nc_color color = all_colors.get_highlight(c, HL_CYAN);
    return static_cast<int>(color) > 0 ? color : c_black_cyan;
}

/**
 * Given the name of a foreground color, returns the nc_color value that matches. If
 * no match is found, c_unset is returned.
 * Special cases:
 * {"black"           , c_black}, // missing default prefix c_
 * {"<c|h|i>_black"   , h_black}, // has prefix c_ or h_ or i_
 * {"dark_gray_red"   , c_dark_gray_red}, // use dark_ instead of dk as the latter is being
 * deprecated
 * {"light_blue_red"  , c_light_blue_red}, // use light_ instead of lt as the latter is being
 * deprecated
 * @param color The color to get, as a std::string.
 * @return The nc_color constant that matches the input.
 */
nc_color color_from_string(const std::string& color, const report_color_error color_error) {
    if (color.empty()) { return c_unset; }
    std::string new_color = color;
    if (new_color.substr(1, 1) != "_") { // c_  //i_  //h_
        new_color = "c_" + new_color;
    }

    const std::pair<std::string, std::string> pSearch[2] = {{"light_", "lt"}, {"dark_", "dk"}};
    for (const auto& i : pSearch) {
        size_t pos = 0;
        while ((pos = new_color.find(i.second, pos)) != std::string::npos) {
            new_color.replace(pos, i.second.length(), i.first);
            pos += i.first.length();
            if (color_error == report_color_error::yes) {
                debugmsg(
                    "Deprecated foreground color suffix was used: (%s) in (%s).  Please update mod that uses that.",
                    i.second, color);
            }
        }
    }

    const nc_color col = all_colors.name_to_color(new_color, color_error);
    if (col > 0) { return col; }

    return c_unset;
}

/**
 * The reverse of color_from_string.
 */
std::string string_from_color(const nc_color& color) {
    std::string sColor = all_colors.get_name(color);

    if (sColor != "c_unset") { return sColor; }

    return "c_white";
}

/**
 * Given the name of a background color (that is, one of the i_xxxxx colors),
 * returns the nc_color constant that matches. If no match is found, i_white is
 * returned.
 * @param color The color to get, as a std::string.
 * @return The nc_color constant that matches the input.
 */
nc_color bgcolor_from_string(const std::string& color) {

    std::string new_color = "i_" + color;

    const std::pair<std::string, std::string> pSearch[2] = {{"light_", "lt"}, {"dark_", "dk"}};
    for (const auto& i : pSearch) {
        size_t pos = 0;
        while ((pos = new_color.find(i.second, pos)) != std::string::npos) {
            new_color.replace(pos, i.second.length(), i.first);
            pos += i.first.length();
            debugmsg(
                "Deprecated background color suffix was used: (%s) in (%s).  Please update mod that uses that.",
                i.second, color);
        }
    }

    const nc_color col = all_colors.name_to_color(new_color);
    if (col > 0) { return col; }

    return i_white;
}

color_tag_parse_result get_color_from_tag(
    const std::string& s, const report_color_error color_error) {
    if (s.empty() || s[0] != '<') { return {color_tag_parse_result::non_color_tag, {}}; }
    if (s.substr(0, 8) == "</color>") { return {color_tag_parse_result::close_color_tag, {}}; }
    if (s.substr(0, 7) != "<color_") { return {color_tag_parse_result::non_color_tag, {}}; }
    size_t tag_close = s.find('>');
    if (tag_close == std::string::npos) { return {color_tag_parse_result::non_color_tag, {}}; }
    std::string color_name = s.substr(7, tag_close - 7);
    const nc_color color = color_from_string(color_name, color_error);
    if (color != c_unset) {
        return {color_tag_parse_result::open_color_tag, color};
    } else {
        return {color_tag_parse_result::non_color_tag, color};
    }
}

std::string get_tag_from_color(const nc_color& color) {
    return "<color_" + string_from_color(color) + ">";
}

std::string colorize(const std::string& text, const nc_color& color) {
    return get_tag_from_color(color) + text + "</color>";
}

std::string colorize(const translation& text, const nc_color& color) {
    return colorize(text.translated(), color);
}

std::string get_note_string_from_color(const nc_color& color) {
    for (const auto& pair : color_by_string_map) {
        if (pair.second.color == color) { return pair.first; }
    }
    // The default note string.
    return "Y";
}

nc_color get_note_color(const std::string& note_id) {
    const auto candidate_color = color_by_string_map.find(note_id);
    if (candidate_color != std::end(color_by_string_map)) { return candidate_color->second.color; }
    // The default note color.
    return c_yellow;
}

std::list<std::pair<std::string, std::string>> get_note_color_names() {
    auto color_list = std::list<std::pair<std::string, std::string>>{};
    for (const auto& color_pair : color_by_string_map) {
        color_list.emplace_back(color_pair.first, color_pair.second.name);
    }

    return color_list;
}

// Palette indices and style flags are shared by the browser and headless tests.
static constexpr int blink_mask = 0x00000800; /* Added characters are blinking. */
static constexpr int bold_mask = 0x00002000;  /* Added characters are bold. */
static constexpr int pair_mask = 0x03fe0000;  /* Color bits */

nc_color nc_color::from_color_pair_index(const int index) {
    return nc_color(index << 17 & pair_mask);
}

int nc_color::to_color_pair_index() const { return (attribute_value & pair_mask) >> 17; }

nc_color nc_color::bold() const { return nc_color(attribute_value | bold_mask); }

bool nc_color::is_bold() const { return attribute_value & bold_mask; }

nc_color nc_color::blink() const { return nc_color(attribute_value | blink_mask); }

bool nc_color::is_blink() const { return attribute_value & blink_mask; }
