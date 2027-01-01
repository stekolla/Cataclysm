#include "main_menu.h"

#include "auto_pickup.h"
#include "avatar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "catalua.h"
#include "character_id.h"
#include "color.h"
#include "debug.h"
#include "distraction_manager.h"
#include "enums.h"
#include "filesystem.h"
#include "fstream_utils.h"
#include "game.h"
#include "game/active_world.h"
#include "game/save_load.h"
#include "game_info.h"
#include "get_version.h"
#include "help.h"
#include "loading_ui.h"
#include "map/mapbuffer.h"
#include "mapsharing.h"
#include "messages.h"
#include "newcharacter.h"
#include "options.h"
#include "output.h"
#include "overmap/overmapbuffer.h"
#include "overmap/overmapbuffer_registry.h"
#include "overmap/planning_timer.h"
#include "overmap/regional_plan.h"
#include "path_info.h"
#include "platform/browser_storage.h"
#include "platform/lifecycle_timing.h"
#include "pldata.h"
#include "popup.h"
#include "safemode_ui.h"
#include "scenario.h"
#include "sdlsound.h"
#include "sounds.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translations.h"
#include "ui.h"
#include "ui/action_hints.h"
#if defined(CATA_DEVELOPMENT_BUILD)
#    include "ui/component_gallery.h"
#endif
#include "ui_manager.h"
#if defined(__EMSCRIPTEN__)
#    include "sdltiles.h"
#    include "ui/grid_overlay.h"

#    include <emscripten.h>
#endif
#include "worldfactory.h"
#if defined(CATA_BROWSER_GAMEPLAY)
#    include "json.h"
#    include "platform/browser_gameplay.h"
#    include "rng.h"

#    include <sstream>
#endif

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <functional>
#include <istream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
enum class main_menu_opts : int { NEWCHAR = 0, LOADCHAR, SETTINGS, HELP, QUIT };
static constexpr auto max_menu_opts = static_cast<int>(main_menu_opts::QUIT);

static int getopt(main_menu_opts o) { return static_cast<int>(o); }

namespace {
#if defined(__EMSCRIPTEN__)
// The shell draws the same glyphs for the homepage and an offscreen RGBA surface.
// Only the artwork crosses this boundary. SDL owns composition, focus and input.
EM_JS(bool, copy_title_art, (int width, int height, void* pixels), {
    if (!Module["titleArt"]) { return false; }
    HEAPU8.set(Module["titleArt"](width, height), pixels);
    return true;
});

auto prepare_title(point size) -> SDL_Texture_Ptr {
    auto surface = CreateSurface(SDL_PIXELFORMAT_RGBA32, size.x, size.y);
    if (!copy_title_art(size.x, size.y, surface->pixels)) { return {}; }
    return CreateTextureFromSurface(get_sdl_renderer(), surface);
}
#endif

auto quit_to_home() -> bool {
#if defined(__EMSCRIPTEN__)
    if (!browser_storage::flush_with_feedback()) { return false; }
    EM_ASM({ window.location.replace("./"); });
#endif
    return true;
}


bool start_new_character(
    WORLDINFO& world, const std::function<bool()>& initialize_game, bool save_session = true) {
    const auto world_name = world.world_name;
    const auto last_world = world_generator->last_world_name;
    const auto last_character = world_generator->last_character_name;
    on_out_of_scope cleanup([&]() {
        if (get_active_world()) { g->discard_game_session(); }
        if (!world_generator->delete_world(world_name)) {
            popup(_("Could not remove the incomplete saved game."));
        }
        if (world_generator->last_world_name == world_name) {
            world_generator->last_world_name = last_world;
            world_generator->last_character_name = last_character;
            world_generator->save_last_world_info();
        }
        browser_storage::flush_with_feedback();
    });

    world_generator->set_active_world(&world);
#ifdef CATA_BROWSER_GAMEPLAY
    regional_plan::phase_timer::begin();
#endif
    regional_plan::phase_timer timer;
    g->setup();
    timer.mark("setup");
    regional_plan::prepare(get_primary_overmapbuffer());
    timer.mark("planning");
    if (!get_avatar().create() || !initialize_game()) { return false; }
    timer.mark("start");
    if (save_session && (!world.save() || !g->save(false))) {
        throw std::runtime_error(_("Could not create the starting save. No new game was started."));
    }
    timer.mark("save");
#ifdef CATA_BROWSER_GAMEPLAY
    timer.report();
#endif
    cleanup.cancel();
    return true;
}
} // namespace

#if !defined(TILES)
auto main_menu::start_playtest(WORLDINFO& world) -> bool {
    return start_new_character(world, [] { return g->start_game(); }, false);
}
#endif

void main_menu::on_move() const { sfx::play_variant_sound("menu_move", "default", 100); }

void main_menu::on_error() { sfx::play_variant_sound("menu_error", "default", 100); }

class sound_on_move_uilist_callback: public uilist_callback {
private:
    main_menu* mmenu;
    bool first = true;

public:
    sound_on_move_uilist_callback(main_menu* mmenu): mmenu(mmenu) {}

    void select(uilist*) override {
        if (first) {
            // Don't emit sound when menu is opened
            first = false;
            return;
        }
        mmenu->on_move();
    }
};

auto main_menu::print_menu_items(int row, int width) -> int {
    main_menu_button_map.clear();
    auto labels = std::vector<std::string>{};
    int used = 0;
    for (const auto& item : vMenuItems) {
        labels.push_back("[" + shortcut_text(c_yellow, item) + "]");
        used += utf8_width(labels.back(), true);
    }

    const int spacing = (width - used) / static_cast<int>(labels.size());
    int x = (w_open.width() - used - spacing * (static_cast<int>(labels.size()) - 1)) / 2;
    int selected_x = x;
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        const auto& label = labels[i];
        const int length = utf8_width(label, true);
        if (i == sel1) {
            selected_x = x;
            mvwprintz(w_open, point(x, row), i_yellow, remove_color_tags(label));
        } else {
            trim_and_print(w_open, point(x, row), length, c_white, label);
        }
        main_menu_button_map
            .emplace_back(inclusive_rectangle<point>{point(x, row), point(x + length - 1, row)}, i);
        x += length + spacing;
    }
    return selected_x;
}

void main_menu::display_sub_menu(int sel, const point& bottom_left) {
    main_menu_sub_button_map.clear();
    std::vector<std::string> sub_opts;
    int xlen = 0;
    main_menu_opts sel_o = static_cast<main_menu_opts>(sel);
    switch (sel_o) {
        case main_menu_opts::SETTINGS:
            for (int i = 0; static_cast<size_t>(i) < vSettingsSubItems.size(); ++i) {
                nc_color clr = i == sel2 ? hilite(c_yellow) : c_yellow;
                sub_opts.push_back(shortcut_text(clr, vSettingsSubItems[i]));
                int len = utf8_width(shortcut_text(clr, vSettingsSubItems[i]), true);
                if (len > xlen) { xlen = len; }
            }
            break;
        case main_menu_opts::NEWCHAR:
        case main_menu_opts::LOADCHAR:
        case main_menu_opts::HELP:
        case main_menu_opts::QUIT:
        default:
            return;
    }

    if (sub_opts.empty()) { return; }

    const auto max_visible = std::max(0, bottom_left.y - 1);
    if (max_visible == 0) { return; }

    const auto visible_count = std::min<int>(static_cast<int>(sub_opts.size()), max_visible);

    const auto start = std::clamp(
        std::max(0, sel2 - visible_count + 1), 0,
        static_cast<int>(sub_opts.size()) - visible_count);
    const auto win_width = std::min(xlen + 4, TERMX);
    const auto content_width = win_width - 2;

    auto top_left = bottom_left + point(0, -(visible_count + 1));
    top_left.x = clamp(top_left.x, 0, TERMX - win_width);

    auto w_sub = text_grid(top_left, point(win_width, visible_count + 2));
    w_sub.clear();
    draw_border(w_sub, c_light_gray);

    for (int y = 0; y < visible_count; y++) {
        const auto opt_index = start + y;
        auto opt = (sel2 == opt_index ? "» " : "  ") + sub_opts[opt_index];
        const auto padding = content_width - utf8_width(opt, true);
        if (padding > 0) { opt.append(padding, ' '); }
        const auto color = sel2 == opt_index ? hilite(c_light_gray) : c_light_gray;
        trim_and_print(w_sub, point(1, y + 1), content_width, color, opt);
        auto rec = inclusive_rectangle<
            point>{top_left + point(1, y + 1), top_left + point(content_width, y + 1)};
        main_menu_sub_button_map.emplace_back(rec, std::pair<int, int>{sel, opt_index});
    }
    w_sub.present();
}

auto main_menu::print_text_title(int rows) -> void {
    if (current_holiday == holiday::halloween) {
        fold_and_print_from(w_open, point_zero, 30, 0, c_white, halloween_spider());
        fold_and_print_from(
            w_open, point(w_open.width() - 25, rows - 7), 25, 0, c_white, halloween_graves());
    }
    int y = std::max(0, (rows - static_cast<int>(mmenu_title.size())) / 2);
    if (mmenu_title.size() == 1) {
        center_print(w_open, y, c_light_cyan, mmenu_title.front());
        return;
    }
    const int x = (w_open.width() - FULL_SCREEN_WIDTH) / 2;
    for (const auto& line : mmenu_title) {
        if (y >= rows) { break; }
        auto color = c_white;
        print_colored_text(w_open, point(x, y++), color, c_white, line);
    }
}

auto main_menu::print_menu() -> void {
    w_open.clear();
    const int height = w_open.height();
    const int width = w_open.width();
    const int footer = std::clamp(height / 5, 6, 11);
    const int divider = height - footer;
    const int menu_row = divider + (footer >= 8 ? 2 : 1);
    const int hint_row = menu_row + (footer >= 7 ? 2 : 1);
    const int version_row = height - (footer >= 8 ? 2 : 1);
    const int menu_width = std::clamp(width * 6 / 7, FULL_SCREEN_WIDTH - 2, 152);

#if defined(__EMSCRIPTEN__)
    const point size(get_sdl_display_buffer_size().x, divider * get_sdl_font_size().y);
    if (dusk_title && !title_texture) { title_texture = prepare_title(size); }
    if (!title_texture)
#endif
    {
        print_text_title(divider);
    }

    const int left = (width - menu_width) / 2;
    for (int x = left; x < left + menu_width; ++x) {
        mvwputch(w_open, point(x, divider), c_dark_gray, LINE_OXOX);
    }
    const int selected_x = print_menu_items(menu_row, menu_width);
    const auto hint =
        sel1 == getopt(main_menu_opts::NEWCHAR)
            ? _("Choose your starting scenario, profession, backgrounds, traits, and identity.")
            : string_format(_("Tip of the day: %s"), vdaytip);
    int y = hint_row;
    for (const auto& line : foldstring(hint, menu_width)) {
        if (y >= version_row) { break; }
        center_print(w_open, y++, c_light_gray, line);
    }
    center_print(w_open, version_row, c_dark_gray,
                 string_format(_("Version: %s"), getVersionString()));
    w_open.present();

#if defined(__EMSCRIPTEN__)
    if (title_texture) {
        const SDL_FRect target{0, 0, static_cast<float>(size.x), static_cast<float>(size.y)};
        if (const grid_overlay overlay{point_zero, point(width, divider)}) {
            SDL_RenderTexture(get_sdl_renderer().get(), title_texture.get(), nullptr, &target);
        }
    }
#endif
    display_sub_menu(sel1, point(selected_x, divider - 1));
}

std::vector<std::string> main_menu::load_file(
    const std::string& path, const std::string& alt_text) const {
    std::vector<std::string> result;
    read_from_file(
        path,
        [&result](std::istream& fin) {
            std::string line;
            while (std::getline(fin, line)) {
                if (!line.empty() && line[0] == '#') { continue; }
                result.push_back(line);
            }
        },
        true);
    if (result.empty()) { result.push_back(alt_text); }
    return result;
}

holiday main_menu::get_holiday_from_time() { return ::get_holiday_from_time(0, true); }

void main_menu::init_strings() {
    const auto path = PATH_INFO::title(current_holiday);
    mmenu_title = load_file(path, _("Cataclysm: Fault Lines"));
#if defined(__EMSCRIPTEN__)
    dusk_title =
        path == PATH_INFO::datadir() + "title/en.title" && current_holiday != holiday::halloween;
    title_texture.reset();
#endif

    // fill menu with translated menu items
    vMenuItems.clear();
    vMenuItems.emplace_back(pgettext("Main Menu", "<N|n>ew Game"));
    vMenuItems.emplace_back(pgettext("Main Menu", "<C|c>ontinue"));
    vMenuItems.emplace_back(pgettext("Main Menu", "Se<t|T>tings"));
    vMenuItems.emplace_back(pgettext("Main Menu", "H<e|E|?>lp"));
    vMenuItems.emplace_back(pgettext("Main Menu", "<Q|q>uit"));

    // determine hotkeys from translated menu item text
    vMenuHotkeys.clear();
    for (const std::string& item : vMenuItems) { vMenuHotkeys.push_back(get_hotkeys(item)); }

    vSettingsSubItems.clear();
    vSettingsSubItems.emplace_back(pgettext("Main Menu|Settings", "<O|o>ptions"));
    vSettingsSubItems.emplace_back(pgettext("Main Menu|Settings", "Ke<y|Y>bindings"));
    vSettingsSubItems.emplace_back(pgettext("Main Menu|Settings", "A<u|U>topickup"));
    vSettingsSubItems.emplace_back(pgettext("Main Menu|Settings", "Sa<f|F>emode"));
    vSettingsSubItems.emplace_back(pgettext("Main Menu|Settings", "<D|d>istractions"));

    vSettingsHotkeys.clear();
    for (const std::string& item : vSettingsSubItems) {
        vSettingsHotkeys.push_back(get_hotkeys(item));
    }

    vdaytip = get_random_tip_of_the_day();
}


bool main_menu::opening_screen() {
    auto timing = lifecycle_timing::scope("title.prepare");
    // set holiday based on local system time
    current_holiday = get_holiday_from_time();

    // Play title music, whoo!
    play_music("title");

    world_generator->init();

    get_help().load();
    init_strings();

    if (!assure_dir_exist(PATH_INFO::config_dir())) {
        popup(_("Unable to make config directory.  Check permissions."));
        return false;
    }

    if (!assure_dir_exist(PATH_INFO::savedir())) {
        popup(_("Unable to make save directory.  Check permissions."));
        return false;
    }

    if (!assure_dir_exist(PATH_INFO::user_fontdir())) {
        popup(_("Unable to make fonts directory.  Check permissions."));
        return false;
    }

    if (!assure_dir_exist(PATH_INFO::user_sound())) {
        popup(_("Unable to make sound directory.  Check permissions."));
        return false;
    }

    std::optional<int> os_bitness = get_os_bitness();
    std::optional<int> game_bitness = game_info::bitness();
    if (os_bitness && *os_bitness == 64 && game_bitness && *game_bitness == 32) {
        popup(_(
            "You are running x32 build of the game on a x64 operating system.  "
            "This means the game will NOT be able to access all memory, "
            "and you may experience random out-of-memory crashes.  "
            "Consider obtaining a x64 build of the game to avoid that, "
            "but if you *really* want to be running x32 build of the game "
            "for some reason (or don't have a choice), you may want to lower "
            "your memory usage by disabling tileset, soundpack and mods "
            "and increasing autosave frequency."));
    }


    ctxt.register_cardinal();
    ctxt.register_action("NEXT_TAB");
    ctxt.register_action("PREV_TAB");
    ctxt.register_action("PAGE_UP");
    ctxt.register_action("PAGE_DOWN");
    ctxt.register_action("CONFIRM");
    ctxt.register_action("QUIT");
#if defined(CATA_DEVELOPMENT_BUILD)
    ctxt.register_action("DEBUG_UI_COMPONENT_GALLERY");
#endif

    // for the menu shortcuts
    ctxt.register_action("ANY_INPUT");
    bool start = false;

    avatar& player_character = get_avatar();
    player_character = avatar();

    // Make Continue the default cursor position if there's a saved game available
    if (!world_generator->all_worldnames().empty()) { sel1 = getopt(main_menu_opts::LOADCHAR); }

    background_pane background;

    ui_adaptor ui;
    ui.on_redraw([&](const ui_adaptor&) { print_menu(); });
    ui.on_screen_resize([this](ui_adaptor& ui) {
        w_open = text_grid(point_zero, point(TERMX, TERMY));
#if defined(__EMSCRIPTEN__)
        title_texture.reset();
#endif
        ui.position_from_window(w_open);
    });
    ui.mark_resize();

    bool start_new = false;
    while (!start) {
        ui_manager::redraw();
        timing.finish();
#if defined(CATA_BROWSER_GAMEPLAY)
        const auto harness = browser_gameplay::enabled();
        const auto harness_title =
            harness ? browser_gameplay::title([](const std::string& input) {
                std::string seed = input;
                std::optional<int> city_size;
                std::optional<int> city_spacing;
                if (input.starts_with('{')) {
                    std::istringstream stream(input);
                    JsonIn json(stream);
                    const JsonObject config = json.get_object();
                    seed = config.get_string("seed");
                    if (config.has_member("CITY_SIZE")) {
                        city_size = config.get_int("CITY_SIZE");
                        if (*city_size < 4 || *city_size > 12) {
                            config.throw_error("CITY_SIZE must be from 4 to 12", "CITY_SIZE");
                        }
                    }
                    if (config.has_member("CITY_SPACING")) {
                        city_spacing = config.get_int("CITY_SPACING");
                        if (*city_spacing < 2 || *city_spacing > 5) {
                            config.throw_error("CITY_SPACING must be from 2 to 5", "CITY_SPACING");
                        }
                    }
                }
                auto* world = world_generator->make_new_world(seed);
                if (city_size) { world->WORLD_OPTIONS.at("CITY_SIZE").setValue(*city_size); }
                if (city_spacing) {
                    world->WORLD_OPTIONS.at("CITY_SPACING").setValue(*city_spacing);
                }
                rng_get_engine().seed(*world->world_seed);
                if (!start_new_character(*world, [] { return g->start_game(); })) {
                    throw std::runtime_error("Could not initialize the harness world.");
                }
                std::ostringstream output;
                JsonOut json(output);
                json.start_object();
                json.member("runtime", "gameplay");
                json.member("world", world->world_name);
                json.member("seed", *world->world_seed);
                json.member("difficulty", world->difficulty_id());
                json.member("settings");
                json.start_object();
                json.member("CITY_SIZE", get_option<int>("CITY_SIZE"));
                json.member("CITY_SPACING", get_option<int>("CITY_SPACING"));
                json.end_object();
                json.end_object();
                return output.str();
            })
                    : browser_gameplay::title_result::idle;
        if (harness_title != browser_gameplay::title_result::idle) {
            start_new = harness_title == browser_gameplay::title_result::created;
            break;
        }
        std::string action = harness ? ctxt.handle_input(100) : ctxt.handle_input();
        if (harness && action == "TIMEOUT") { continue; }
#else
        std::string action = ctxt.handle_input();
#endif
#if defined(CATA_DEVELOPMENT_BUILD)
        if (action == "DEBUG_UI_COMPONENT_GALLERY") {
            show_ui_component_gallery();
            continue;
        }
#endif
        input_event sInput = ctxt.get_raw_input();

        // check automatic menu shortcuts
        for (int i = 0; static_cast<size_t>(i) < vMenuHotkeys.size(); ++i) {
            for (const std::string& hotkey : vMenuHotkeys[i]) {
                if (sInput.text == hotkey && sel1 != i) {
                    sel1 = i;
                    sel2 = 0;
                    if (i == getopt(main_menu_opts::HELP)) {
                        action = "CONFIRM";
                    } else if (i == getopt(main_menu_opts::QUIT)) {
                        action = "QUIT";
                    }
                }
            }
        }
        if (sel1 == getopt(main_menu_opts::SETTINGS)) {
            for (int i = 0; static_cast<size_t>(i) < vSettingsSubItems.size(); ++i) {
                for (const std::string& hotkey : vSettingsHotkeys[i]) {
                    if (sInput.text == hotkey) {
                        sel2 = i;
                        action = "CONFIRM";
                    }
                }
            }
        }

        // also check special keys
        if (action == "QUIT") {
            ui_manager::redraw();
            if (query_yn(_("Really quit?")) && quit_to_home()) { return false; }
        } else if (action == "LEFT" || action == "PREV_TAB") {
            if (sel1 > 0) {
                sel1--;
            } else {
                sel1 = max_menu_opts;
            }
            sel2 = 0;
            on_move();
        } else if (action == "RIGHT" || action == "NEXT_TAB") {
            if (sel1 < max_menu_opts) {
                sel1++;
            } else {
                sel1 = 0;
            }
            sel2 = 0;
            on_move();
        } else if (action == "UP" || action == "DOWN" || action == "PAGE_UP"
                   || action == "PAGE_DOWN" || action == "SCROLL_UP" || action == "SCROLL_DOWN") {
            int max_item_count = 0;
            int min_item_val = 0;
            main_menu_opts opt = static_cast<main_menu_opts>(sel1);
            switch (opt) {
                case main_menu_opts::SETTINGS:
                    max_item_count = vSettingsSubItems.size();
                    break;
                case main_menu_opts::HELP:
                case main_menu_opts::QUIT:
                default:
                    break;
            }
            if (max_item_count > 0) {
                if (action == "UP" || action == "PAGE_UP" || action == "SCROLL_UP") {
                    sel2--;
                    if (sel2 < min_item_val) { sel2 = max_item_count - 1; }
                } else if (action == "DOWN" || action == "PAGE_DOWN" || action == "SCROLL_DOWN") {
                    sel2++;
                    if (sel2 >= max_item_count) { sel2 = min_item_val; }
                }
                on_move();
            }
        } else if (action == "CONFIRM") {
            switch (static_cast<main_menu_opts>(sel1)) {
                case main_menu_opts::HELP:
                    get_help().display_help();
                    break;
                case main_menu_opts::QUIT:
                    if (quit_to_home()) { return false; }
                    break;
                case main_menu_opts::SETTINGS:
                    if (sel2 == 0) { /// Options
                        get_options().show(false);
                        // The language may have changed- gracefully handle this.
                        init_strings();
                    } else if (sel2 == 1) { /// Keybindings
                        input_context ctxt_default = get_default_mode_input_context();
                        ctxt_default.display_menu();
                    } else if (sel2 == 2) { /// Autopickup
                        get_auto_pickup().show();
                    } else if (sel2 == 3) { /// Safemode
                        get_safemode().show();
                    } else if (sel2 == 4) {
                        get_distraction_manager().show();
                    }
                    break;
                case main_menu_opts::LOADCHAR:
                    start = load_character_tab();
                    break;
                case main_menu_opts::NEWCHAR:
                    start = new_character_tab();
                    if (start) { start_new = true; }
                    break;
                default:
                    break;
            }
        }
    }
    if (start_new && get_scenario()) {
        add_msg(get_scenario()->description(player_character.male));
    }
    return true;
}

bool main_menu::new_character_tab() {
    try {
        auto* world = world_generator->make_new_world();
        if (world == nullptr) { return false; }
        return start_new_character(*world, [] { return g->start_game(); });
    } catch (const std::exception& err) {
        popup(_("Could not start the new game: %s"), err.what());
        return false;
    }
}

auto main_menu::load_character_tab() -> bool {
    namespace ranges = std::ranges;

    struct continue_entry {
        WORLDINFO* world;
        save_t save;
        std::string character_name;
        std::string label;
        int copy_number = 0;
    };

    auto saves = std::vector<continue_entry>{};
    for (const auto& world_name : world_generator->all_worldnames()) {
        auto* world = world_generator->get_world(world_name);
        for (const auto& save : world->world_saves) {
            const auto name = save.decoded_name();
            if (!MAP_SHARING::isSharing() || name == MAP_SHARING::getUsername()) {
                //~ Character name, original world seed, and difficulty.
                auto label = string_format(
                    _("%1$s (%2$s | %3$s)"), name, world->seed_label(), world->difficulty_name());
                saves.push_back(
                    {.world = world,
                     .save = save,
                     .character_name = name,
                     .label = std::move(label)});
            }
        }
    }

    if (saves.empty()) {
        on_error();
        popup(_("No saved characters to continue."));
        return false;
    }

    ranges::sort(saves, [](const auto& lhs, const auto& rhs) {
        return lhs.character_name == rhs.character_name
                 ? lhs.world->world_name < rhs.world->world_name
                 : lhs.character_name < rhs.character_name;
    });

    auto label_counts = std::map<std::string, int>{};
    auto label_ordinals = std::map<std::string, int>{};
    for (const auto& entry : saves) { ++label_counts[entry.label]; }
    for (auto& entry : saves) {
        if (label_counts[entry.label] > 1) {
            entry.copy_number = ++label_ordinals[entry.label];
            entry.label = string_format(_("%1$s [Save %2$d]"), entry.label, entry.copy_number);
        }
    }

    auto selected = 0;
    for (auto index = 0; index < static_cast<int>(saves.size()); ++index) {
        const auto& entry = saves[index];
        if (entry.world->world_name == world_generator->last_world_name
            && entry.character_name == world_generator->last_character_name) {
            selected = index;
            break;
        }
    }
    while (!saves.empty()) {
        auto mmenu = uilist{};
        mmenu.title = _("Continue Game");
        mmenu.input_category = "CONTINUE_SAVES";
        mmenu.additional_actions = {{"SAVE_INFO", translation()}, {"DELETE_SAVE", translation()}};
        mmenu.allow_additional = true;
        auto cb = sound_on_move_uilist_callback(this);
        mmenu.callback = &cb;
        mmenu.selected = selected;
        auto index = 0;
        for (const auto& entry : saves) {
            mmenu.entries.emplace_back(index++, true, 0, entry.label);
        }
        mmenu.entries.emplace_back(index, true, 0, _("<= Return"));
        mmenu.set_action_hints(
            {{"QUIT", to_translation("Back")},
             {"CONFIRM", to_translation("Select")},
             {"SAVE_INFO", to_translation("Game information")},
             {"DELETE_SAVE", to_translation("Delete saved game")}},
            [&mmenu, index](const std::string& action) {
                return (action != "SAVE_INFO" && action != "DELETE_SAVE")
                    || (mmenu.selected >= 0 && mmenu.selected < index);
            });
        const auto saves_ui = mmenu.create_or_get_ui_adaptor();
        do {
            mmenu.query(false);
        } while (mmenu.ret == UILIST_WAIT_INPUT && mmenu.ret_act != "HELP_KEYBINDINGS");
        if (mmenu.ret_act == "HELP_KEYBINDINGS") {
            selected = mmenu.selected;
            continue;
        }
        if (mmenu.ret >= 0 && mmenu.ret < index) {
            selected = mmenu.ret;
            break;
        }
        if (mmenu.ret != UILIST_ADDITIONAL) { return false; }
        selected = mmenu.selected;
        if (selected < 0 || selected >= index) {
            selected = index;
            continue;
        }
        const auto& entry = saves[selected];
        auto details = string_format(
            _("Character: %s\nWorld seed: %s\nDifficulty: %s"), entry.character_name,
            entry.world->seed_label(), entry.world->difficulty_name());
        if (entry.copy_number > 0) { details += string_format(_("\nSave %d"), entry.copy_number); }
        if (mmenu.ret_act == "SAVE_INFO") {
            popup("%s", details);
        } else if (query_yn(_("Delete this saved game permanently?\n\n%s"), details)) {
            const auto was_last =
                entry.world->world_name == world_generator->last_world_name
                && entry.character_name == world_generator->last_character_name;
            if (!world_generator->delete_save(*entry.world, entry.save)) {
                popup(_("Could not delete the saved game."));
                continue;
            }
            saves.erase(saves.begin() + selected);
            if (was_last) {
                world_generator->last_world_name.clear();
                world_generator->last_character_name.clear();
                world_generator->save_last_world_info();
            }
            browser_storage::flush_with_feedback();
        }
    }
    if (saves.empty()) { return false; }
    const auto& entry = saves[selected];

    try {
        if (save_load::load_from_title(*entry.world, entry.save)) {
            world_generator->last_world_name = entry.world->world_name;
            world_generator->last_character_name = entry.character_name;
            world_generator->save_last_world_info();
            return true;
        }
    } catch (const std::exception& err) {
        popup(_("Could not load %s: %s"), entry.world->world_name, err.what());
        return false;
    }

    return false;
}


std::string main_menu::halloween_spider() {
    static const std::string spider =
        "\\ \\ \\/ / / / / / / /\n"
        " \\ \\/\\/ / / / / / /\n"
        "\\ \\/__\\/ / / / / /\n"
        " \\/____\\/ / / / /\n"
        "\\/______\\/ / / /\n"
        "/________\\/ / /\n"
        "__________\\/ /\n"
        "___________\\/\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "  , .   |  . ,\n" // NOLINT(cata-text-style)
        "  { | ,--, | }\n" // NOLINT(cata-text-style)
        "   \\\\{~~~~}//\n"
        "  /_/ {<color_c_red>..</color>} \\_\\\n"
        "  { {      } }\n"
        "  , ,      , ."; // NOLINT(cata-text-style)

    return spider;
}

std::string main_menu::halloween_graves() {
    static const std::string graves =
        "                    _\n"
        "        -q       __(\")_\n"
        "         (\\      \\_  _/\n"
        " .-.   .-''\"'.     |/\n" // NOLINT(cata-text-style)
        "|RIP|  | RIP |   .-.\n"
        "|   |  |     |  |RIP|\n"
        ";   ;  |     | ,'---',"; // NOLINT(cata-text-style)

    return graves;
}
