#pragma once

#include "cuboid_rectangle.h"
#include "enums.h"
#include "input.h"
#include "point.h"
#include "ui/text_grid.h"
#include "worldfactory.h"
#if defined(__EMSCRIPTEN__)
#    include "sdl_wrappers.h"
#endif

#include <cstddef>
#include <string>
#include <vector>

class main_menu {
    friend class sound_on_move_uilist_callback;

public:
    main_menu(): ctxt("MAIN_MENU") {}
    // Shows the main menu and returns whether a game was started or not
    bool opening_screen();
#if !defined(TILES)
    static auto start_playtest(WORLDINFO& world) -> bool;
#endif

private:
#if defined(__EMSCRIPTEN__)
    bool dusk_title = false;
    SDL_Texture_Ptr title_texture;
#endif
    // Alternate titles and the text fallback for the default title.
    std::vector<std::string> mmenu_title;
    std::vector<std::string> vMenuItems;
    std::vector<std::string> vSettingsSubItems;
    std::vector<std::vector<std::string>> vSettingsHotkeys;
    std::vector<std::vector<std::string>> vMenuHotkeys; // hotkeys for the vMenuItems
    std::string vdaytip;                                // tip of the day

    /**
     * Does what it sounds like, but this function also exists in order to gracefully handle
     * the case where the player goes to the 'Settings' tab and changes the language.
     */
    void init_strings();
    /** Helper function for @ref init_strings */
    std::vector<std::string> load_file(const std::string& path, const std::string& alt_text) const;

    // Play a sound whenever the user moves left or right in the main menu or its tabs
    void on_move() const;

    // Play a sound *once* when an error occurs in the main menu or its tabs; sets errflag
    void on_error();

    // Tab functions. They return whether a game was started or not. The ones that can never
    // start a game have a void return type.
    bool new_character_tab();
    auto load_character_tab() -> bool;

    // These variables are shared between @opening_screen and the tab functions.
    // TODO: But this is an ugly short-term solution.
    input_context ctxt;
    int sel1 = 0;
    int sel2 = 1;
    text_grid w_open;
    std::vector<std::pair<inclusive_rectangle<point>, std::pair<int, int>>>
        main_menu_sub_button_map;
    std::vector<std::pair<inclusive_rectangle<point>, int>> main_menu_button_map;

    auto print_menu_items(int row, int width) -> int;
    auto print_menu() -> void;
    auto print_text_title(int rows) -> void;

    void display_sub_menu(int sel, const point& bottom_left);

    holiday get_holiday_from_time();

    holiday current_holiday = holiday::none;

    static std::string halloween_spider();
    std::string halloween_graves();
};
