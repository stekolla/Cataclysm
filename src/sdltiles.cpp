#if defined(TILES)

#    include "sdltiles.h" // IWYU pragma: associated

#    include "avatar.h"
#    include "cata_tiles.h"
#    include "cata_utility.h"
#    include "catacharset.h"
#    include "color.h"
#    include "color_loader.h"
#    include "creature.h"
#    include "cuboid_rectangle.h"
#    include "debug.h"
#    include "dynamic_atlas.h"
#    include "enums.h"
#    include "filesystem.h"
#    include "font_loader.h"
#    include "game.h"
#    include "game/player_visibility.h"
#    include "game_constants.h"
#    include "game_ui.h"
#    include "get_version.h"
#    include "hash_utils.h"
#    include "input.h"
#    include "json.h"
#    include "make_static.h"
#    include "map/mapbuffer.h"
#    include "mapgen/map_extras.h"
#    include "mission.h"
#    include "mongroup.h"
#    include "npc.h"
#    include "options.h"
#    include "output.h"
#    include "overlay_ordering.h"
#    include "overmap/note_label_utils.h"
#    include "overmap/om_direction.h"
#    include "overmap/overmap.h"
#    include "overmap/overmap_label.h"
#    include "overmap/overmap_label_note.h"
#    include "overmap/overmap_location.h"
#    include "overmap/overmap_special.h"
#    include "overmap/overmap_ui.h"
#    include "overmap/overmapbuffer.h"
#    include "overmap/road_profile.h"
#    include "path_info.h"
#    include "point.h"
#    include "profile.h"
#    include "rng.h"
#    include "runtime_handlers.h"
#    include "sdl_font.h"
#    include "sdl_geometry.h"
#    include "sdl_utils.h"
#    include "sdl_wrappers.h"
#    include "sdlsound.h"
#    include "string_formatter.h"
#    include "tileset_loading.h"
#    include "ui/grid_overlay.h"
#    include "ui/grid_renderer.h"
#    include "ui/grid_storage.h"
#    include "ui/hybrid_hud.h"
#    include "ui/map_viewport.h"
#    include "ui/text_grid.h" // IWYU pragma: associated
#    include "ui_manager.h"
#    include "uistate.h"
#    include "wcwidth.h"
#    include "weather/weather_assessment.h"
#    include "worldfactory.h"

#    include <algorithm>
#    include <array>
#    include <cassert>
#    include <climits>
#    include <cmath>
#    include <cstdint>
#    include <cstring>
#    include <exception>
#    include <fstream>
#    include <iterator>
#    include <limits>
#    include <map>
#    include <memory>
#    include <optional>
#    include <ranges>
#    include <set>
#    include <stack>
#    include <stdexcept>
#    include <string_view>
#    include <type_traits>
#    include <unordered_map>
#    include <vector>

#    if defined(__linux__)
#        include <cstdlib> // getenv()/setenv()
#    endif

#    if defined(__EMSCRIPTEN__)
#        include <emscripten.h>

namespace {
EM_JS(void, browser_startup_error, (const char* message), {
    Module.onAbort(UTF8ToString(message));
});

EM_JS(bool, browser_fullscreen, (), { return Boolean(document.fullscreenElement); });

auto browser_canvas_size() -> point {
    return point(EM_ASM_INT({ return Module.canvas.clientWidth; }),
                 EM_ASM_INT({ return Module.canvas.clientHeight; }));
}

EM_JS(void, set_browser_canvas_minimum_size, (int width, int height), {
    const canvas = Module.canvas;
    canvas.style.removeProperty("width");
    canvas.style.removeProperty("height");
    canvas.style.setProperty("--game-min-width", width + "px");
    canvas.style.setProperty("--game-min-height", height + "px");
});
} // namespace
#    endif

#    if defined(_WIN32)
#        if 1 // HACK: Hack to prevent reordering of #include "platform_win.h" by IWYU
#            include "platform_win.h"
#        endif
#        include <shlwapi.h>
#    endif

#    if defined(__ANDROID__)
#        include "action.h"
#        include "inventory.h"
#        include "map/map.h"
#        include "vehicle/vehicle.h"
#        include "vehicle/vehicle_part.h"
#        include "vehicle/vpart_position.h"
#        include "worldfactory.h"

#        include <jni.h>
#    endif

#    define dbg(x) DebugLogFL((x), DC::SDL)

//***********************************
// Globals                           *
//***********************************

std::shared_ptr<cata_tiles> tilecontext;
std::shared_ptr<cata_tiles> overmap_tilecontext;
static Uint64 lastupdate = 0;
static uint32_t interval = 25;
static bool needupdate = false;
static bool clear_display_buffer_before_redraw = false;
static const std::string empty_string;

palette_array windowsPalette;

static Font_Ptr font;
static Font_Ptr map_font;

static SDL_Window_Ptr window;
static SDL_Renderer_Ptr renderer;
static SDL_PixelFormat format = SDL_PIXELFORMAT_UNKNOWN;
static SDL_Texture_Ptr display_buffer;
static GeometryRenderer_Ptr geometry;
#    if defined(__ANDROID__)
static SDL_Texture_Ptr touch_joystick;
#    endif
static int WindowWidth;  // Width in window pixels
static int WindowHeight; // Height in window pixels
// input from various input sources. Each input source sets the type and
// the actual input value (key pressed, mouse button clicked, ...)
// This value is finally returned by input_manager::get_input_event.
static input_event last_input;

static constexpr int ERR = -1;
static int inputdelay; // How long getch will wait for a character to be typed
static Uint64 delaydpad = std::numeric_limits<Uint64>::max(); // Used for entering diagonal
                                                              // directions with d-pad.
static Uint64 dpad_delay = 100;      // Delay in milliseconds between registering a d-pad event and
                                     // processing it.
static bool dpad_continuous = false; // Whether we're currently moving continuously with the dpad.
static int lastdpad = ERR;           // Keeps track of the last dpad press.
static int queued_dpad = ERR;        // Queued dpad press, for individual button presses.
int fontwidth;                       // the width of the font, background is always this size
int fontheight;                      // the height of the font, background is always this size
static int TERMINAL_WIDTH;
static int TERMINAL_HEIGHT;
bool fullscreen;
int scaling_factor;

static SDL_Joystick* joystick; // Only one joystick for now.

static std::vector<text_row> terminal_framebuffer;

//***********************************
// Window functions      *
//***********************************

static void ClearScreen() {
    const auto& background = windowsPalette[game_ui::black];
    SetRenderDrawColor(renderer, background.r, background.g, background.b, 255);
    RenderClear(renderer);
}

static void InitSDL() {
    SDL_InitFlags init_flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO;

    throwErrorIf(!SDL_Init(init_flags), "SDL_Init failed");
    throwErrorIf(!TTF_Init(), "TTF_Init failed");
    printErrorIf(!SDL_InitSubSystem(SDL_INIT_JOYSTICK), "Initializing joystick subsystem failed");

    // SDL uses the OS's input delay; there is no API to query or set INPUT_DELAY directly.

    atexit(TTF_Quit);
    atexit(SDL_Quit);
}

static bool SetupRenderTarget() {
    SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    display_buffer.reset(SDL_CreateTexture(
        renderer.get(), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
        WindowWidth / scaling_factor, WindowHeight / scaling_factor));
    SDL_SetTextureScaleMode(display_buffer.get(), SDL_SCALEMODE_NEAREST);
    if (printErrorIf(!display_buffer, "Failed to create window buffer")) { return false; }
    if (printErrorIf(!SDL_SetRenderTarget(renderer.get(), display_buffer.get()),
                     "SDL_SetRenderTarget failed")) {
        return false;
    }
    ClearScreen();

    return true;
}

// Registers, creates, and shows the Window!!
static void WinCreate() {
    const auto version = string_format("Cataclysm: Fault Lines - %s", getVersionString());

    // Common flags used for fulscreen and for windowed
    int window_flags = 0;
    WindowWidth = TERMINAL_WIDTH * fontwidth * scaling_factor;
    WindowHeight = TERMINAL_HEIGHT * fontheight * scaling_factor;
    window_flags |= SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;

#    if !defined(__ANDROID__)
    const auto screen_mode = get_option<std::string>("FULLSCREEN");
    const auto minimize = get_option<bool>("MINIMIZE_ON_FOCUS_LOSS");

    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, minimize ? "1" : "0");

    if (screen_mode == "fullscreen") {
        window_flags |= SDL_WINDOW_FULLSCREEN;
        fullscreen = true;
    } else if (screen_mode == "windowedbl") {
        window_flags |= SDL_WINDOW_FULLSCREEN;
        fullscreen = true;
    } else if (screen_mode == "maximized") {
        window_flags |= SDL_WINDOW_MAXIMIZED;
    }
#    endif

    int display = std::stoi(get_option<std::string>("DISPLAY"));
    {
        int display_count = 0;
        SDL_DisplayID* displays = SDL_GetDisplays(&display_count);
        if (display < 0 || display >= display_count || !displays) { display = 0; }
        SDL_free(displays);
    }

#    if defined(__ANDROID__)
    // Bugfix for red screen on Samsung S3/Mali
    // https://forums.libsdl.org/viewtopic.php?t=11445
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 5);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 6);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 5);

    // Fix Back button crash on Android 9
#        if defined(SDL_HINT_ANDROID_TRAP_BACK_BUTTON)
    const bool trap_back_button = get_option<bool>("ANDROID_TRAP_BACK_BUTTON");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, trap_back_button ? "1" : "0");
#        endif

    // Prevent mouse|touch input confusion
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#    endif

#    if defined(__EMSCRIPTEN__)
    set_browser_canvas_minimum_size(
        fontwidth * FULL_SCREEN_WIDTH * scaling_factor,
        fontheight * FULL_SCREEN_HEIGHT * scaling_factor);
    // Play may already have entered fullscreen during the user's click. Creating a
    // windowed SDL window would ask the browser to leave it again. SDL ignores
    // subsequent window size requests in fullscreen, so start at the canvas size.
    if (browser_fullscreen()) {
        const auto size = browser_canvas_size();
        WindowWidth = size.x;
        WindowHeight = size.y;
        window_flags &= ~SDL_WINDOW_MAXIMIZED;
        window_flags |= SDL_WINDOW_FULLSCREEN;
        fullscreen = true;
    }
#    endif
    ::window.reset(SDL_CreateWindow(version.c_str(), WindowWidth, WindowHeight, window_flags));
    throwErrorIf(!::window, "SDL_CreateWindow failed");
#    if defined(__EMSCRIPTEN__)
    throwErrorIf(!SDL_GetWindowSize(::window.get(), &WindowWidth, &WindowHeight),
                 "SDL_GetWindowSize failed");
    throwErrorIf(!SDL_SetWindowSize(::window.get(), WindowWidth, WindowHeight),
                 "SDL_SetWindowSize failed");
    TERMINAL_WIDTH = WindowWidth / fontwidth / scaling_factor;
    TERMINAL_HEIGHT = WindowHeight / fontheight / scaling_factor;
#    endif
    SDL_SetWindowPosition(
        ::window.get(), SDL_WINDOWPOS_CENTERED_DISPLAY(display),
        SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    SDL_StartTextInput(::window.get());

#    if !defined(__ANDROID__)
    // On Android SDL seems janky in windowed mode so we're fullscreen all the time.
    // Fullscreen mode is now modified so it obeys terminal width/height, rather than
    // overwriting it with this calculation.
    if (fullscreen || (window_flags & SDL_WINDOW_MAXIMIZED)) {
        SDL_GetWindowSize(::window.get(), &WindowWidth, &WindowHeight);
        // Ignore previous values, use the whole window, but nothing more.
        TERMINAL_WIDTH = WindowWidth / fontwidth / scaling_factor;
        TERMINAL_HEIGHT = WindowHeight / fontheight / scaling_factor;
    }
#    endif
    // Initialize framebuffer caches
    reinitialize_framebuffer();

    format = SDL_GetWindowPixelFormat(::window.get());
    throwErrorIf(format == SDL_PIXELFORMAT_UNKNOWN, "SDL_GetWindowPixelFormat failed");

    int renderer_id = -1;
#    if !defined(__ANDROID__)
    bool software_renderer = get_option<std::string>("RENDERER").empty();
    std::string renderer_name;
    if (software_renderer) {
        renderer_name = "software";
    } else {
        renderer_name = get_option<std::string>("RENDERER");
    }

    const int numRenderDrivers = SDL_GetNumRenderDrivers();
    for (int i = 0; i < numRenderDrivers; i++) {
        const char* name = SDL_GetRenderDriver(i);
        if (name && renderer_name == name) {
            renderer_id = i;
            DebugLog(DL::Info, DC::Main) << "Active renderer: " << i << "/" << name;
            break;
        }
    }
#    else
    bool software_renderer = get_option<bool>("SOFTWARE_RENDERING");
#    endif

    if (!software_renderer) {
        dbg(DL::Info) << "Attempting to initialize accelerated SDL renderer.";

        const char* renderer_driver = renderer_id >= 0 ? SDL_GetRenderDriver(renderer_id) : nullptr;
        renderer.reset(SDL_CreateRenderer(::window.get(), renderer_driver));
        if (printErrorIf(
                !renderer,
                "Failed to initialize accelerated renderer, falling back to software rendering")) {
            software_renderer = true;
        } else {
            dbg(DL::Info) << "Initialized SDL with Renderer: "
                          << SDL_GetRendererName(renderer.get());
            if (get_option<bool>("VSYNC")) { SDL_SetRenderVSync(renderer.get(), 1); }
            if (!SetupRenderTarget()) {
                dbg(DL::Error) << "Failed to initialize display buffer under accelerated rendering, "
                                  "falling back to software rendering.";
                software_renderer = true;
                display_buffer.reset();
                renderer.reset();
            }
        }
    }

    if (software_renderer) {
        renderer.reset(SDL_CreateRenderer(::window.get(), "software"));
        throwErrorIf(!renderer, "Failed to initialize software renderer");
        throwErrorIf(
            !SetupRenderTarget(),
            "Failed to initialize display buffer under software rendering, unable to continue.");
    }

    SDL_SetWindowMinimumSize(
        ::window.get(), fontwidth * FULL_SCREEN_WIDTH * scaling_factor,
        fontheight * FULL_SCREEN_HEIGHT * scaling_factor);

#    if defined(__ANDROID__)
    // TODO: Not too sure why this works to make fullscreen on Android behave. :/
    if (fullscreen || (window_flags & SDL_WINDOW_MAXIMIZED)) {
        SDL_GetWindowSize(::window.get(), &WindowWidth, &WindowHeight);
    }

    // Load virtual joystick texture
    touch_joystick = CreateTextureFromSurface(renderer, load_image("android/joystick.png"));
#    endif

    ClearScreen();

    // Errors here are ignored, worst case: the option does not work as expected,
    // but that won't crash
    if (get_option<std::string>("HIDE_CURSOR") != "show" && SDL_CursorVisible()) {
        SDL_HideCursor();
    } else {
        SDL_ShowCursor();
    }

    // Initialize joysticks.
    int numjoy = 0;
    SDL_JoystickID* joystick_ids = SDL_GetJoysticks(&numjoy);

    if (get_option<bool>("ENABLE_JOYSTICK") && numjoy >= 1) {
        if (numjoy > 1) {
            dbg(DL::Warn) << "You have more than one gamepads/joysticks plugged in, "
                             "only the first will be used.";
        }
        joystick = SDL_OpenJoystick(joystick_ids[0]);
        printErrorIf(joystick == nullptr, "SDL_OpenJoystick failed");
        if (joystick) { SDL_SetJoystickEventsEnabled(true); }
    } else {
        joystick = nullptr;
    }
    SDL_free(joystick_ids);

    // Set up audio mixer.
    init_sound();

    dbg(DL::Info) << "USE_COLOR_MODULATED_TEXTURES is set to "
                  << get_option<bool>("USE_COLOR_MODULATED_TEXTURES");
    // initialize the alternate rectangle texture for replacing SDL_RenderFillRect
    if (get_option<bool>("USE_COLOR_MODULATED_TEXTURES") && !software_renderer) {
        geometry = std::make_unique<ColorModulatedGeometryRenderer>(renderer);
    } else {
        geometry = std::make_unique<DefaultGeometryRenderer>();
    }
}

static void WinDestroy() {
#    if defined(__ANDROID__)
    touch_joystick.reset();
#    endif

    shutdown_sound();
    tilecontext.reset();

    if (joystick) {
        SDL_CloseJoystick(joystick);

        joystick = nullptr;
    }
    geometry.reset();
    format = SDL_PIXELFORMAT_UNKNOWN;
    display_buffer.reset();
    renderer.reset();
    ::window.reset();
}

/// Converts a color from colorscheme to SDL_Color.
inline const SDL_Color& color_as_sdl(const unsigned char color) { return windowsPalette[color]; }

#    if defined(__ANDROID__)
void draw_terminal_size_preview();
void draw_quick_shortcuts();
void draw_virtual_joystick();

static bool quick_shortcuts_enabled = true;

// For previewing the terminal size with a transparent rectangle overlay when user is adjusting it
// in the settings
static int preview_terminal_width = -1;
static int preview_terminal_height = -1;
static Uint64 preview_terminal_change_time = 0;

extern "C" {

static bool visible_display_frame_dirty = false;
static bool has_visible_display_frame = false;
static SDL_Rect visible_display_frame;

JNIEXPORT void JNICALL Java_org_libsdl_app_SDLActivity_onNativeVisibleDisplayFrameChanged(
    JNIEnv* env, jclass jcls, jint left, jint top, jint right, jint bottom) {
    (void)env;  // unused
    (void)jcls; // unused
    has_visible_display_frame = true;
    visible_display_frame_dirty = true;
    visible_display_frame.x = left;
    visible_display_frame.y = top;
    visible_display_frame.w = right - left;
    visible_display_frame.h = bottom - top;
}

} // "C"

SDL_FRect get_android_render_rect(float DisplayBufferWidth, float DisplayBufferHeight) {
    // If the display buffer aspect ratio is wider than the display,
    // draw it at the top of the screen so it doesn't get covered up
    // by the virtual keyboard. Otherwise just center it.
    SDL_FRect dstrect;
    float DisplayBufferAspect = DisplayBufferWidth / static_cast<float>(DisplayBufferHeight);
    float WindowHeightLessShortcuts = static_cast<float>(WindowHeight);
    if (!get_option<bool>("ANDROID_SHORTCUT_OVERLAP") && quick_shortcuts_enabled) {
        WindowHeightLessShortcuts -= get_option<int>("ANDROID_SHORTCUT_HEIGHT");
    }
    float WindowAspect = WindowWidth / static_cast<float>(WindowHeightLessShortcuts);
    if (WindowAspect < DisplayBufferAspect) {
        dstrect.x = 0;
        dstrect.y = 0;
        dstrect.w = WindowWidth;
        dstrect.h = WindowWidth / DisplayBufferAspect;
    } else {
        dstrect.x = 0.5f * (WindowWidth - (WindowHeightLessShortcuts * DisplayBufferAspect));
        dstrect.y = 0;
        dstrect.w = WindowHeightLessShortcuts * DisplayBufferAspect;
        dstrect.h = WindowHeightLessShortcuts;
    }

    // Make sure the destination rectangle fits within the visible area
    if (get_option<bool>("ANDROID_KEYBOARD_SCREEN_SCALE") && has_visible_display_frame) {
        int vdf_right = visible_display_frame.x + visible_display_frame.w;
        int vdf_bottom = visible_display_frame.y + visible_display_frame.h;
        if (vdf_right < dstrect.x + dstrect.w) { dstrect.w = vdf_right - dstrect.x; }
        if (vdf_bottom < dstrect.y + dstrect.h) { dstrect.h = vdf_bottom - dstrect.y; }
    }
    return dstrect;
}

#    endif

#    if defined(__EMSCRIPTEN__) && defined(CATA_BROWSER_GAMEPLAY)
// Capture the first SDL presentation after a timed browser input. The harness
// also measures the browser animation frame independently.
// clang-format off
EM_JS(void, browser_input_frame_presented, (), {
    const timing = globalThis.__cataBrowserInputTiming;
    if (timing && timing.inputAt !== null && timing.sdlPresentMs == null) {
        timing.sdlPresentMs = performance.now() - timing.inputAt;
    }
});
// clang-format on
#    endif

void refresh_display() {
    needupdate = false;
    lastupdate = SDL_GetTicks();

    if (test_mode) { return; }

    // Select default target (the window), copy rendered buffer
    // there, present it, select the buffer as target again.
    SetRenderTarget(renderer, nullptr);
    ClearScreen();
#    if defined(__ANDROID__)
    SDL_FRect dstrect =
        get_android_render_rect(TERMINAL_WIDTH * fontwidth, TERMINAL_HEIGHT * fontheight);
    RenderCopy(renderer, display_buffer, nullptr, &dstrect);
#    else
    RenderCopy(renderer, display_buffer, nullptr, nullptr);
#    endif
#    if defined(__ANDROID__)
    draw_terminal_size_preview();
    draw_quick_shortcuts();
    draw_virtual_joystick();
#    endif
    SDL_RenderPresent(renderer.get());
#    if defined(__EMSCRIPTEN__) && defined(CATA_BROWSER_GAMEPLAY)
    browser_input_frame_presented();
#    endif
    SetRenderTarget(renderer, display_buffer);
}

// only update if the set interval has elapsed
static void try_sdl_update() {
    Uint64 now = SDL_GetTicks();
    if (now - lastupdate >= interval) {
        refresh_display();
    } else {
        needupdate = true;
    }
}

// for resetting the render target after updating texture caches in cata_tiles.cpp
void set_displaybuffer_rendertarget() { SetRenderTarget(renderer, display_buffer); }

static void invalidate_framebuffer(
    std::vector<text_row>& framebuffer, point p, int width, int height) {
    for (int j = 0, fby = p.y; j < height; j++, fby++) {
        std::fill_n(framebuffer[fby].chars.begin() + p.x, width, text_cell(""));
    }
}

static void invalidate_framebuffer(std::vector<text_row>& framebuffer) {
    for (text_row& i : framebuffer) { std::fill_n(i.chars.begin(), i.chars.size(), text_cell("")); }
}

grid_overlay::grid_overlay(point origin, point size)
    : grid_overlay(origin, size,
                   SDL_Rect{origin.x * fontwidth, origin.y * fontheight, size.x * fontwidth,
                            size.y * fontheight}) {}

grid_overlay::grid_overlay(const text_grid& grid)
    : grid_overlay(grid.origin(), point(grid.width(), grid.height())) {}

grid_overlay grid_overlay::full_display() {
    const auto pixels = get_sdl_display_buffer_size();
    return grid_overlay(
        point_zero, point(TERMINAL_WIDTH, TERMINAL_HEIGHT), SDL_Rect{0, 0, pixels.x, pixels.y});
}

grid_overlay::grid_overlay(point origin, point size, SDL_Rect bounds): origin(origin), size(size) {
    if (!renderer || SDL_RectEmpty(&bounds)) { return; }
    clipped = SDL_RenderClipEnabled(renderer.get());
    if (clipped) {
        if (!SDL_GetRenderClipRect(renderer.get(), &previous)) {
            printErrorIf(true, "SDL_GetRenderClipRect failed");
            return;
        }
        SDL_Rect intersection{};
        if (!SDL_GetRectIntersection(&previous, &bounds, &intersection)) { return; }
        bounds = intersection;
    }
    active = SDL_SetRenderClipRect(renderer.get(), &bounds);
    printErrorIf(!active, "SDL_SetRenderClipRect failed");
}

grid_overlay::~grid_overlay() {
    if (!active) { return; }
    printErrorIf(!SDL_SetRenderClipRect(renderer.get(), clipped ? &previous : nullptr),
                 "SDL_SetRenderClipRect failed");
    needupdate = true;
    if (terminal_framebuffer.empty()) { return; }
    const int width = terminal_framebuffer.front().chars.size();
    const int height = terminal_framebuffer.size();
    const auto end = origin + size;
    origin = point(std::max(origin.x, 0), std::max(origin.y, 0));
    size = point(std::min(end.x, width), std::min(end.y, height)) - origin;
    if (size.x > 0 && size.y > 0) {
        invalidate_framebuffer(terminal_framebuffer, origin, size.x, size.y);
    }
}

void reinitialize_framebuffer(const bool force_invalidate) {
    static int prev_height = -1;
    static int prev_width = -1;
    const auto new_height = TERMINAL_HEIGHT;
    const auto new_width = TERMINAL_WIDTH;
    if (new_height != prev_height || new_width != prev_width) {
        prev_height = new_height;
        prev_width = new_width;
        terminal_framebuffer.resize(new_height);
        for (int i = 0; i < new_height; i++) {
            terminal_framebuffer[i].chars.assign(new_width, text_cell(""));
        }
    } else if (force_invalidate) {
        invalidate_framebuffer(terminal_framebuffer);
    }
}

void clear_window_area(const text_grid& grid) {
    const grid_overlay overlay(grid);
    if (!overlay) { return; }
    const auto area = get_window_dimensions(grid);
    geometry->rect(renderer, area.window_pos_pixel, area.window_size_pixel.x,
                   area.window_size_pixel.y, color_as_sdl(game_ui::black));
}

static std::optional<std::pair<tripoint_abs_omt, std::string>> get_mission_arrow(
    const inclusive_cuboid<tripoint_abs_omt>& overmap_area, const tripoint_abs_omt& center) {
    const auto& player = get_avatar();
    const auto waypoint = player.get_custom_mission_target();
    const auto mission_target =
        waypoint != overmap::invalid_tripoint ? waypoint : player.get_active_mission_target();
    if (mission_target == overmap::invalid_tripoint) { return std::nullopt; }

    std::string mission_arrow_variant;
    if (overmap_area.contains(mission_target)) {
        mission_arrow_variant = "mission_cursor";
        return std::make_pair(mission_target, mission_arrow_variant);
    }

    inclusive_rectangle<point_abs_omt> area_flat(overmap_area.p_min.xy(), overmap_area.p_max.xy());
    if (area_flat.contains(mission_target.xy())) {
        int area_z = center.z();
        if (mission_target.z() > area_z) {
            mission_arrow_variant = "mission_arrow_up";
        } else {
            mission_arrow_variant = "mission_arrow_down";
        }
        return std::make_pair(tripoint_abs_omt(mission_target.xy(), area_z), mission_arrow_variant);
    }

    const std::vector<tripoint_abs_omt> traj =
        line_to(center, tripoint_abs_omt(mission_target.xy(), center.z()));

    if (traj.empty()) {
        debugmsg("Failed to gen overmap mission trajectory %s %s", center.to_string(),
                 mission_target.to_string());
        return std::nullopt;
    }

    tripoint_abs_omt arr_pos = traj[0];
    for (auto it = traj.rbegin(); it != traj.rend(); it++) {
        if (overmap_area.contains(*it)) {
            arr_pos = *it;
            break;
        }
    }

    const int north_border_y = (overmap_area.p_max.y() - overmap_area.p_min.y()) / 3;
    const int south_border_y = north_border_y * 2;
    const int west_border_x = (overmap_area.p_max.x() - overmap_area.p_min.x()) / 3;
    const int east_border_x = west_border_x * 2;

    tripoint_abs_omt north_pmax(overmap_area.p_max);
    north_pmax.y() = overmap_area.p_min.y() + north_border_y;
    tripoint_abs_omt south_pmin(overmap_area.p_min);
    south_pmin.y() += south_border_y;
    tripoint_abs_omt west_pmax(overmap_area.p_max);
    west_pmax.x() = overmap_area.p_min.x() + west_border_x;
    tripoint_abs_omt east_pmin(overmap_area.p_min);
    east_pmin.x() += east_border_x;

    const inclusive_cuboid<tripoint_abs_omt> north_sector(overmap_area.p_min, north_pmax);
    const inclusive_cuboid<tripoint_abs_omt> south_sector(south_pmin, overmap_area.p_max);
    const inclusive_cuboid<tripoint_abs_omt> west_sector(overmap_area.p_min, west_pmax);
    const inclusive_cuboid<tripoint_abs_omt> east_sector(east_pmin, overmap_area.p_max);

    mission_arrow_variant = "mission_arrow_";
    if (north_sector.contains(arr_pos)) {
        mission_arrow_variant += 'n';
    } else if (south_sector.contains(arr_pos)) {
        mission_arrow_variant += 's';
    }
    if (west_sector.contains(arr_pos)) {
        mission_arrow_variant += 'w';
    } else if (east_sector.contains(arr_pos)) {
        mission_arrow_variant += 'e';
    }

    return std::make_pair(tripoint_abs_omt(arr_pos), mission_arrow_variant);
}

static auto dirt_track_opens_toward(const oter_t& terrain, om_direction::type side) -> bool {
    const auto& type = terrain.get_type_id().str();
    const auto facing = terrain.get_dir();
    if (type == "dirtroad" || type == "dirt_road" || type == "dirt_road_forest"
        || type == "agricultural_track") {
        return om_direction::are_parallel(facing, side);
    }
    if (type == "dirt_road_3way" || type == "dirt_road_3way_forest"
        || type == "agricultural_track_tee") {
        return side != facing;
    }
    if (type == "dirt_road_turn" || type == "dirt_road_turn_forest") {
        return side == om_direction::turn_left(facing) || side == om_direction::opposite(facing);
    }
    return type == "dirt_road_4way";
}

// Use the displayed road, including private approaches that can turn a straight
// into a T. The unrotated T runs east-west, while straights and ends run north-south.
static auto road_note_rotation(std::string_view id, int rotation, int subtile) -> int {
    if (id == "hiway_ew") { return 1; }
    if (id == "road" || id == "road_nesw_manhole" || id.starts_with("om_rural_road_")) {
        return (rotation + (subtile == t_connection ? 1 : 0)) % 2;
    }
    if (id.starts_with("dirt_road_3way") || id == "agricultural_track_tee") {
        return (rotation + 1) % 2;
    }
    if (id.starts_with("rural_road") || id.starts_with("dirt_road") || id == "dirtroad"
        || id == "agricultural_track" || id == "bridge" || id == "bridge_road"
        || id == "bridgehead_ground" || id == "bridgehead_ramp" || id == "dam_road"
        || id == "railroad_level_crossing") {
        return rotation % 2;
    }
    return 0;
}

std::string cata_tiles::get_omt_id_rotation_and_subtile(
    const tripoint_abs_omt& omp, int& rota, int& subtile) {
    auto oter_at = [](const tripoint_abs_omt& p) {
        const oter_id cur_ter = ACTIVE_OVERMAP_BUFFER.ter_for_display(p);

        if (!uistate.overmap_show_forest_trails
            && is_ot_match("forest_trail", cur_ter, ot_match_type::type)) {
            return oter_id("forest");
        }

        return cur_ter;
    };

    oter_id ot_id = oter_at(omp);
    const oter_t& ot = *ot_id;
    oter_type_id ot_type_id = ot.get_type_id();
    const oter_type_t& ot_type = *ot_type_id;

    if (tileset_ptr->find_tile_type("om_rural_road_small")
        || tileset_ptr->find_tile_type("om_rural_road_major")) {
        const auto road = road_profile::resolve(ACTIVE_OVERMAP_BUFFER, omp, ot, false);
        if (road.location != road_profile::setting::legacy) {
            unsigned connections = 0;
            for (const auto dir : om_direction::all) {
                const auto i = static_cast<unsigned>(dir);
                // Private tracks can meet pavement without a link in the public road network.
                if (road.edges[i].width() != 0
                    || dirt_track_opens_toward(
                        *ACTIVE_OVERMAP_BUFFER.ter_for_display(omp + om_direction::displace(dir)),
                        om_direction::opposite(dir))) {
                    connections |= 1U << i;
                }
            }
            if (connections != 0) {
                const auto id = road.sprite();
                const bool styled = !id.empty() && tileset_ptr->find_tile_type(id);
                if (ot.is_linear() || styled) {
                    // Manhole terrain has road connections but no line-drawing variants.
                    const auto& line_type = ot.is_linear() ? ot_type : *oter_type_id("road");
                    line_type.get_linear(connections)->get_rotation_and_subtile(rota, subtile);
                    return styled ? id : ot_type_id.id().str();
                }
            }
        }
    }

    if (ot_type.has_connections()) {
        // This would be for connected terrain

        // get terrain neighborhood
        const oter_type_id neighborhood[4] =
            {oter_at(omp + point_south)->get_type_id(), oter_at(omp + point_east)->get_type_id(),
             oter_at(omp + point_west)->get_type_id(), oter_at(omp + point_north)->get_type_id()};

        char val = 0;

        // populate connection information
        for (int i = 0; i < 4; ++i) {
            if (ot_type.connects_to(neighborhood[i])) { val += 1 << i; }
        }

        get_rotation_and_subtile(val, rota, subtile);
    } else {
        // 'Regular', nonlinear terrain only needs to worry about rotation, not
        // subtile
        ot.get_rotation_and_subtile(rota, subtile);
    }

    return ot_type_id.id().str();
}

static point draw_string(
    Font& font, const SDL_Renderer_Ptr& renderer, const GeometryRenderer_Ptr& geometry,
    const std::string& str, point p, const unsigned char color) {
    const char* cstr = str.c_str();
    int len = str.length();
    while (len > 0) {
        const uint32_t ch32 = UTF8_getch(&cstr, &len);
        const std::string ch = utf32_to_utf8(ch32);
        font.OutputChar(renderer, geometry, ch, p, color);
        p.x += mk_wcwidth(ch32) * font.width;
    }
    return p;
}

void draw_sdl_text_outlined(const sdl_text_outline_options& opts) {
    if (!font || !renderer || opts.text.empty()) { return; }

    const auto outline_thickness = std::max(0, opts.outline_thickness);
    for (auto y = -outline_thickness; y <= outline_thickness; ++y) {
        for (auto x = -outline_thickness; x <= outline_thickness; ++x) {
            if (x != 0 || y != 0) {
                draw_string(*font, renderer, geometry, opts.text, opts.pos_pixel + point(x, y),
                            static_cast<unsigned char>(opts.outline_color));
            }
        }
    }
    draw_string(*font, renderer, geometry, opts.text, opts.pos_pixel,
                static_cast<unsigned char>(opts.text_color));
}

using overmap_special_instance = const std::optional<mapgen_arguments>*;

struct overmap_column_height {
    int top = 0;
    overmap_special_instance instance = nullptr;
};

static auto known_overmap_column_height(
    overmap& om, const tripoint_om_omt& ground, bool debug_vision) -> overmap_column_height {
    overmap_column_height result;
    // A special shares one mapgen argument slot across its pieces, even before those
    // arguments are initialized. Use the address as a per-draw identity without reading it.
    result.instance = om.mapgen_args(ground);
    for (int z = OVERMAP_HEIGHT; z > 0; --z) {
        const tripoint_om_omt upper(ground.xy(), z);
        if ((debug_vision || om.seen(upper)) && om.mapgen_args(upper) == result.instance) {
            const oter_id& terrain = om.ter(upper);
            if (terrain && terrain->get_type_id().str() != "open_air") {
                result.top = z;
                break;
            }
        }
    }
    return result;
}

static auto known_overmap_special_height(
    overmap& om, const tripoint_om_omt& ground, overmap_special_instance instance,
    bool debug_vision) -> int {
    const auto id = om.overmap_special_at(ground);
    if (!id || !id->is_valid() || (*id)->get_subtype() != overmap_special_subtype::fixed) {
        return 0;
    }

    // Use the placement definition to locate possible upper pieces, then verify the actual
    // instance and that the player has seen each piece before using it as height evidence.
    const overmap_special& special = id->obj();
    const auto& footprint = special.required_locations();
    if (std::ranges::none_of(footprint, [](const auto& piece) { return piece.p.z() > 0; })) {
        return 0;
    }
    int top = 0;
    for (const auto& part : footprint) {
        if (part.p.z() != 0) { continue; }
        for (const auto dir : om_direction::all) {
            if (dir != om_direction::type::north && !special.is_rotatable()) { break; }
            if (!special.matches_terrain_at(part.p, om.ter(ground), dir)) { continue; }
            const auto origin = ground - om_direction::rotate(part.p, dir);
            for (const auto& other : footprint) {
                if (other.p.z() <= top) { continue; }
                const auto upper = origin + om_direction::rotate(other.p, dir);
                if ((debug_vision || om.seen(upper)) && om.mapgen_args(upper) == instance) {
                    const oter_id& terrain = om.ter(upper);
                    if (terrain && terrain->get_type_id().str() != "open_air") { top = upper.z(); }
                }
            }
        }
    }
    return top;
}

namespace {
// Only plain terrain participates. A site with a similar name or a hidden
// location's real identity must never replace its public map artwork.
auto is_river_barge(std::string_view id) -> bool {
    return id == "Cargoshipu_0_0" || id == "Cargoshipu_1_0";
}

auto landscape_group(std::string_view id) -> std::string_view {
    if (id == "field" || id == "special_field" || id == "island_field" || id == "refctr_field"
        || id == "triffid_field") {
        return "field";
    }
    if (id == "forest" || id == "special_forest" || id == "island_forest" || id == "forest_trail"
        || id == "central_lab_entrance" || id == "lab_subway_vent_shaft_surface"
        || id == "lumbermill_dforest" || id == "forest_aban1") {
        return "wood";
    }
    if (id == "lake_water_cube" || id == "lake_underwater_shore" || id == "lake_bed") {
        return "submerged";
    }
    if (id == "forest_thick" || id == "special_forest_thick" || id == "island_forest_thick") {
        return "dense";
    }
    if (id == "forest_water" || id == "island_forest_water") { return "bog"; }
    if (is_river_barge(id) || id == "lake_surface" || id == "lake_shore" || id == "river"
        || id == "river_center" || id == "river_shore" || id == "river_ne" || id == "river_nw"
        || id == "river_se" || id == "river_sw" || id.starts_with("river_c_not_")) {
        return "water";
    }
    // A water-backed site keeps its own art but must not grow a ring of dry
    // shoreline on neighboring water. The first two marina rows are afloat.
    if (id == "island_sand_column" || id == "island_sand_lakebed"
        || id == "lake_bed_lab_entrance_roof" || id.starts_with("sealab_small_-")
        || id.starts_with("cargo_ship_") || id.starts_with("wooden_shipwreck_")) {
        return "span";
    }
    if (id == "bridge" || id == "bridge_under" || id == "bridge_road" || id == "railroad_bridge"
        || id == "bridgehead_ground" || id == "bridgehead_ramp" || id == "dam" || id == "dam_road"
        || id == "lake_dock_small" || id == "lake_shore_dock_small" || id == "sealab_small_surface"
        || id == "island_sand" || id == "lighthouse_ground" || id == "lake_cabin_boathouse"
        || id == "kraken_lair" || id == "cove_shoal" || id == "Cargoshipu_0_0"
        || id == "Cargoshipu_1_0" || id.starts_with("aircraft_carrier_")
        || id.starts_with("oil_platform_") || id.starts_with("prison_alcatraz_")
        || (id.starts_with("marina_")
            && (id.size() == std::string_view("marina_1").size() || id == "marina_10"))) {
        return "span";
    }
    if (id == "fungal_bloom" || id == "fungal_flowers" || id == "fungal_buds"
        || id == "fungal_tower") {
        return "fungal";
    }
    if (id == "triffid_grove" || id == "triffid_sprout") { return "triffid"; }
    if (id == "mi-go_camp1" || id == "mi-go_camp2" || id == "mi-go_forward_camp_1"
        || id == "mi-go_scout_tower_1") {
        return "migo";
    }
    if (id == "slimepit" || id == "slimepit_down") { return "slime"; }
    if (id == "cavern" || id == "cave_underground" || id == "cave_rat_underground"
        || id == "cave_rat" || id == "spider_pit_under") {
        return "cavern";
    }
    if (id == "mine" || id == "mine_down" || id == "mine_finale" || id.starts_with("mine_amigara_")
        || id.starts_with("mine_spiral_") || id.starts_with("mine_wyrms_")) {
        return "drift";
    }
    if (id == "lab" || id == "lab_core" || id == "lab_stairs" || id == "lab_finale"
        || id == "ice_lab" || id == "ice_lab_core" || id == "ice_lab_stairs"
        || id == "ice_lab_finale" || id == "central_lab" || id == "central_lab_stairs"
        || id == "central_lab_core" || id == "central_lab_finale") {
        return "research";
    }
    if (id == "hive") { return "hive"; }
    if (id.starts_with("farmland_")) { return "crop"; }
    if (id.starts_with("hayfield_")) { return "hay"; }
    return {};
}

auto landscape_sprite(
    std::string_view id, const tripoint_abs_omt& pos, std::string& overlay, const auto& neighbor)
    -> std::string {
    if (pos.z() < 0 && (id == "rock" || id == "empty_rock")) { return "om_strata"; }
    if (pos.z() < 0 && id == "temple_stairs") { return "om_depth_temple_stairs"; }
    const auto group = landscape_group(id);
    const bool underground =
        group == "cavern" || group == "drift" || group == "submerged" || group == "research";
    if (pos.z() < 0 && !underground && group != "slime") { return {}; }
    if (pos.z() == 0 && underground) { return {}; }
    if (group.empty() || group == "span") { return {}; }
    const auto vegetation = [](std::string_view terrain) {
        return terrain == "field" || terrain == "wood" || terrain == "dense";
    };
    const auto blocked_edges = [&](std::string_view colony) {
        unsigned blocked = 0;
        for (unsigned i = 0; i < 4; ++i) {
            const auto other = neighbor(four_adjacent_offsets[i]);
            if (other != colony && !vegetation(other)) { blocked |= 1U << i; }
        }
        return blocked;
    };
    const auto colony_center = [](std::string_view terrain) {
        return terrain == "migo" || terrain == "fungal" || terrain == "triffid";
    };
    if (colony_center(group) || (pos.z() == 0 && group == "slime")) {
        const auto blocked = blocked_edges(group);
        if (blocked) { overlay = "om_colony_edge_" + std::to_string(blocked); }
        return {};
    }
    const bool woods = group == "wood" || group == "dense";
    const auto joins = [&](point offset) {
        const auto other = neighbor(offset);
        if (woods || group == "field") { return other == "wood" || other == "dense"; }
        return other == group || ((group == "water" || group == "submerged") && other == "span");
    };
    // Match scripts/dusk_overmap/landscape.js. N/E/S/W in the low
    // nibble, NE/SE/SW/NW above. Only enclosed corners need diagonals.
    unsigned mask = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (joins(four_adjacent_offsets[i])) { mask |= 1U << i; }
    }
    if (is_river_barge(id)) { overlay = "om_hull_" + std::string(id); }
    if (woods || group == "field") {
        const auto fringe = [&](std::string_view colony, int slice) {
            return "om_fringe_" + std::string(colony) + "_" + std::to_string(slice) + "_"
                 + std::to_string(blocked_edges(colony));
        };
        // Draw growth over the actual canopy or meadow, under trails and markers.
        // A nearer landmark takes priority over a diagonal or distant one.
        for (unsigned i = 0; i < 8; ++i) {
            const auto other = neighbor(
                i < 4 ? four_adjacent_offsets[i] : four_diagonal_offsets[i - 4]);
            if (colony_center(other) || other == "slime") {
                // A diagonal must have a visible path around the corner.
                if (i >= 4 && !vegetation(neighbor(four_adjacent_offsets[i - 4]))
                    && !vegetation(neighbor(four_adjacent_offsets[(i - 3) % 4]))) {
                    continue;
                }
                overlay = fringe(other, i);
                break;
            }
        }
        // The outer lobes reach one cell farther east and west. Require
        // visible vegetation between the site and the outer column.
        for (const int side : {-1, 1}) {
            if (!overlay.empty()) { break; }
            if (!vegetation(neighbor(point(side, 0)))) { continue; }
            for (const int dy : {0, -1, 1}) {
                const auto other = neighbor(point(2 * side, dy));
                if (colony_center(other)) {
                    if (dy && !vegetation(neighbor(point(side, dy)))
                        && !vegetation(neighbor(point(2 * side, 0)))) {
                        continue;
                    }
                    const int slice = (side < 0 ? 9 : 12) - dy;
                    overlay = fringe(other, slice);
                    break;
                }
            }
        }
        if (!woods && !mask) { return {}; }
    }
    if (woods || (underground && group != "research") || group == "water" || group == "bog") {
        for (unsigned i = 0; i < 4; ++i) {
            const auto pair = (1U << i) | (1U << ((i + 1) % 4));
            if ((mask & pair) == pair && joins(four_diagonal_offsets[i])) { mask |= 16U << i; }
        }
    }
    if (woods) {
        // Vary the crossing trees without splitting a crown. Both cells use
        // the same absolute edge midpoint in half-cell coordinates.
        for (unsigned i = 0; i < 4; ++i) {
            if (!(mask & (1U << i))) { continue; }
            const auto offset = four_adjacent_offsets[i];
            const uint32_t x = 2U * pos.x() + offset.x;
            const uint32_t y = 2U * pos.y() + offset.y;
            const uint32_t hash = (x * 0x9e3779b9U) ^ (y * 0x85ebca6bU);
            if (((hash ^ (hash >> 16)) * 0x7feb352dU) >> 31) { mask |= 256U << i; }
        }
    }
    if (group == "research") {
        if (id.ends_with("_stairs")) { overlay = "om_research_stairs"; }
    } else if (group == "submerged") {
        if (id == "lake_bed") { overlay = "om_lake_silt"; }
    } else if (underground) {
        if (id == "mine_down" || id == "mine_finale" || id == "spider_pit_under" || id == "cave_rat"
            || id == "cave_rat_underground" || id == "cave_underground") {
            overlay = "om_depth_" + std::string(id);
        }
    } else if (pos.z() < 0) {
        if (id == "slimepit_down") { overlay = "om_blob_sink"; }
        return "om_pool_" + std::to_string(mask);
    }
    return "om_" + std::string(group) + "_" + std::to_string(mask);
}
} // namespace

void cata_tiles::draw_om(point dest, point size, const overmap_ui::tiles_redraw_info& view) {
    const auto& center_abs_omt = view.center;
    const bool blink = view.blink;
    if (!g) { return; }

#    if defined(__ANDROID__)
    // Attempted bugfix for Google Play crash - prevent divide-by-zero if no tile
    // width/height specified
    if (tile_width == 0 || tile_height == 0) { return; }
#    endif

    const int width = size.x;
    const int height = size.y;

    geometry->rect(renderer, dest, width, height, SDL_Color());

    point s;
    get_window_tile_counts(width, height, s.x, s.y);

    op = dest;
    // Rounding up to include incomplete tiles at the bottom/right edges
    screentile_width = divide_round_up(width, tile_width);
    screentile_height = divide_round_up(height, tile_height);

    const int min_col = 0;
    const int max_col = s.x;
    const int min_row = 0;
    const int max_row = s.y;
    int height_3d = 0;
    avatar& you = get_avatar();
    const tripoint_abs_omt avatar_pos = you.abs_omt_pos();
    const tripoint_abs_omt corner_NW = center_abs_omt - point(max_col / 2, max_row / 2);
    const tripoint_abs_omt corner_SE = corner_NW + point(max_col - 1, max_row - 1);
    const inclusive_cuboid<tripoint_abs_omt> overmap_area(corner_NW, corner_SE);
    // Debug vision allows seeing everything
    const bool has_debug_vision = you.has_trait(trait_id("DEBUG_NIGHTVISION"));
    // sight_points is hoisted for speed reasons.
    const int sight_points =
        !has_debug_vision
            ? you.overmap_sight_range(::player_map_light_level(you.bub_pos().z()))
            : 100;
    const bool viewing_weather =
        !view.terrain_only
        && ((uistate.overmap_debug_weather
             || (uistate.overmap_visible_weather && weather::can_observe_sky(you)))
            && center_abs_omt.z() >= 0);
    o = corner_NW.xy().reinterpret_as<point_bub_ms>();

    const auto global_omt_to_draw_position = [](const tripoint_abs_omt& omp) {
        // z position is hardcoded to 0 because the things this will be used to draw should not be
        // skipped
        return tripoint_bub_ms(omp.x(), omp.y(), 0);
    };
    const auto annotate =
        [&](const tripoint_abs_omt& pos, const std::string& text, nc_color color) {
            const auto pixel = player_to_screen(global_omt_to_draw_position(pos).xy());
            const auto fg = game_ui::color_pairs[color.to_color_pair_index()].FG;
            draw_sdl_text_outlined({
                .text = text,
                .pos_pixel =
                    pixel
                    + point((tile_width - fontwidth * utf8_width(text)) / 2,
                            (tile_height - fontheight) / 2),
                .text_color = static_cast<game_ui::base_color>(fg + (color.is_bold() ? 8 : 0)),
                .outline_color = color == c_black ? game_ui::white : game_ui::black,
            });
        };
    const auto highlight = [&](const tripoint_abs_omt& pos, nc_color color) {
        if (tile_iso) {
            const tile_search_params tile{"highlight", C_NONE, empty_string, 0, 0};
            draw_from_id_string(
                tile, global_omt_to_draw_position(pos), std::nullopt, std::nullopt, lit_level::LIT,
                false, 0, false);
        } else {
            SDL_Color c = color_to_sdl(color);
            c.a /= 2;
            const auto pixel = player_to_screen(global_omt_to_draw_position(pos).xy());
            draw_color_at(c, point_bub_ms(pixel), SDL_BLENDMODE_BLEND);
        }
    };
    const auto has_player_label = [&](const tripoint_abs_omt& pos) -> bool {
        const auto player_label = overmap_label_note::extract_label(
            ACTIVE_OVERMAP_BUFFER.note(pos));
        return player_label.has_value() && !player_label->empty();
    };
    const auto has_map_label = [&](const tripoint_abs_omt& pos) -> bool {
        if (const auto player_label = overmap_label_note::extract_label(
                ACTIVE_OVERMAP_BUFFER.note(pos));
            player_label.has_value() && !player_label->empty()) {
            return true;
        }

        const auto terrain = ACTIVE_OVERMAP_BUFFER.ter_for_display(pos);
        if (const auto static_label = overmap_labels::get_label(terrain->get_type_id());
            static_label.has_value() && !static_label->empty()) {
            return true;
        }

        return false;
    };

    const bool show_surface_heights =
        center_abs_omt.z() > 0 && overmap_transparency && !tile_iso
        && tileset_ptr->find_tile_type("overmap_height_enabled");
    std::unordered_map<overmap_special_instance, int> special_heights;
    std::unordered_map<tripoint_abs_omt, overmap_column_height> column_heights;
    const auto dim_below = [&](point pixel, int depth) {
        const uint8_t opacity = std::min(198, 116 + (depth - 1) * 22);
        draw_color_at({9, 26, 46, opacity}, point_bub_ms(pixel), SDL_BLENDMODE_BLEND);
    };
    // Cache only for this view, including two extra columns on each side so panning never
    // changes a shoreline. Don't look up terrain behind fog of war.
    const int stride = max_col + 4;
    std::vector<std::optional<std::string_view>> groups;
    const auto terrain_sprite =
        [&](const tripoint_abs_omt& pos, int& rotation, int& subtile, std::string& overlay) {
            overlay.clear();
            if (pos.z() <= 0) {
                const auto terrain = ACTIVE_OVERMAP_BUFFER.ter_for_display(pos);
                const auto& id = terrain->get_type_id().str();
                if (pos.z() < 0 && id.starts_with("omt_ore_vein_")) {
                    const auto vein = "om_depth_" + id;
                    if (tileset_ptr->find_tile_type(vein)) {
                        terrain->get_rotation_and_subtile(rotation, subtile);
                        return vein;
                    }
                }
                if (pos.z() < 0
                    && (id == "underground_sub_station" || id == "urban_subway"
                        || id == "mine_shaft_lower_sub_station" || id == "microlab_sub_station"
                        || id == "underground_lab_cargo_stationA_sub_station")) {
                    // Station terrain has a facing but no linear mask. Only connect tracks
                    // that visibly enter the platform. routeBand uses S/E/W/N bit order.
                    constexpr std::array<unsigned, 4> ports = {8, 2, 1, 4};
                    unsigned mask = 0;
                    for (const auto dir : om_direction::all) {
                        const auto near = pos + om_direction::displace(dir);
                        if (!has_debug_vision && !ACTIVE_OVERMAP_BUFFER.seen(near)) { continue; }
                        const auto track = ACTIVE_OVERMAP_BUFFER.ter_for_display(near);
                        if (track->get_type_id().str() == "subway"
                            && track->has_connection(om_direction::opposite(dir))) {
                            mask |= ports[static_cast<unsigned>(dir)];
                        }
                    }
                    const auto platform = "om_subway_station_" + std::to_string(mask);
                    if (mask && tileset_ptr->find_tile_type(platform)) {
                        rotation = 0;
                        subtile = -1;
                        return platform;
                    }
                }
                auto sprite = landscape_sprite(id, pos, overlay, [&](point offset) {
                    const auto near = pos + offset;
                    const auto visible_group = [&]() -> std::string_view {
                        if (!has_debug_vision && !ACTIVE_OVERMAP_BUFFER.seen(near)) { return {}; }
                        return landscape_group(
                            ACTIVE_OVERMAP_BUFFER.ter_for_display(near)->get_type_id().str());
                    };
                    // An open column can show a different depth from the next one.
                    // Only the surface shares a single two-dimensional cache.
                    if (near.z() != 0) { return visible_group(); }
                    if (groups.empty()) { groups.resize(stride * (max_row + 2)); }
                    const auto delta = near - corner_NW;
                    auto& cached = groups[(delta.y() + 1) * stride + delta.x() + 2];
                    if (!cached) { cached = visible_group(); }
                    return *cached;
                });
                if (!overlay.empty() && !tileset_ptr->find_tile_type(overlay)) {
                    overlay.clear();
                    if (is_river_barge(id)) {
                        return get_omt_id_rotation_and_subtile(pos, rotation, subtile);
                    }
                }
                if (!sprite.empty() && tileset_ptr->find_tile_type(sprite)) {
                    rotation = 0;
                    subtile = -1;
                    return sprite;
                }
            }
            return get_omt_id_rotation_and_subtile(pos, rotation, subtile);
        };
    const auto draw_details =
        [&](const tripoint_abs_omt& pos, const std::string& id, const std::string& overlay) {
            const auto draw = [&](const std::string& key, bool rotate) {
                int rotation = 0;
                int subtile = -1;
                if (rotate) {
                    ACTIVE_OVERMAP_BUFFER.ter_for_display(pos)
                        ->get_rotation_and_subtile(rotation, subtile);
                }
                const tile_search_params
                    tile{key, C_OVERMAP_TERRAIN, empty_string, subtile, rotation};
                const auto light =
                    ACTIVE_OVERMAP_BUFFER.is_explored(pos) ? lit_level::LOW : lit_level::LIT;
                draw_from_id_string(
                    tile, global_omt_to_draw_position(pos), std::nullopt, std::nullopt, light,
                    false, 0, false);
            };
            if (!overlay.empty()) { draw(overlay, overlay.starts_with("om_hull_")); }
            if (uistate.overmap_show_forest_trails && id.starts_with("om_wood_")
                && ACTIVE_OVERMAP_BUFFER.ter_for_display(pos)->get_type_id().str()
                       == "forest_trail") {
                static const std::string trail = "om_trail";
                draw(trail, true);
            }
        };
    const auto draw_surface =
        [&](const tripoint_abs_omt& pos, const std::string& upper_id) -> bool {
        const tripoint_abs_omt ground(pos.xy(), 0);
        const auto local = ACTIVE_OVERMAP_BUFFER.get_existing_om_global(ground);
        if (!local || (!has_debug_vision && !local.om->seen(local.local))) { return false; }
        const auto column = [&]() {
            const auto [it, inserted] = column_heights.try_emplace(ground);
            if (inserted) {
                it->second = known_overmap_column_height(*local.om, local.local, has_debug_vision);
            }
            return it->second;
        }();
        int rotation = 0;
        int subtile = -1;
        std::string ground_detail;
        const std::string id = terrain_sprite(ground, rotation, subtile, ground_detail);
        const std::string structure = id + "_overmap_height_structure";
        const bool has_structure = tileset_ptr->find_tile_type(structure);
        const bool ground_only = tileset_ptr->find_tile_type(id + "_overmap_height_ground");
        if (upper_id != "open_air") {
            const tripoint_om_omt upper(local.local.xy(), pos.z());
            if ((!column.instance && !has_structure)
                || local.om->mapgen_args(upper) != column.instance) {
                return false;
            }
        } else if (!column.instance && !has_structure && column.top > 0) {
            // Keep the existing transparent view above standalone elevated terrain,
            // such as a bridge over water.
            return false;
        }

        int top = ground_only ? 0 : column.top;
        if (has_structure && !ground_only && column.instance) {
            const auto [it, inserted] = special_heights.try_emplace(column.instance);
            if (inserted) {
                it->second = known_overmap_special_height(
                    *local.om, local.local, column.instance, has_debug_vision);
            }
            top = std::max(top, it->second);
        }
        const int level = pos.z();
        const auto draw_pos = global_omt_to_draw_position(pos);
        const auto pixel = player_to_screen(draw_pos.xy());
        const auto [bg_tint, fg_tint] = get_overmap_color(ACTIVE_OVERMAP_BUFFER, ground);
        const lit_level light =
            ACTIVE_OVERMAP_BUFFER.is_explored(ground) ? lit_level::LOW : lit_level::LIT;
        const tile_search_params
            surface{id, C_OVERMAP_TERRAIN, "overmap_terrain", subtile, rotation};
        draw_from_id_string(surface, draw_pos, bg_tint, fg_tint, light, false, 0, false);
        draw_details(ground, id, ground_detail);
        if (level > top || has_structure) {
            const int depth = level > top ? level - top : level;
            dim_below(pixel, depth);
        }
        if (level > top) { return true; }

        const auto overlay = [&](const std::string& overlay_id, int facing, lit_level lighting) {
            if (!tileset_ptr->find_tile_type(overlay_id)) { return; }
            const tile_search_params tile{overlay_id, C_OVERMAP_TERRAIN, empty_string, -1, facing};
            draw_from_id_string(
                tile, draw_pos, std::nullopt, std::nullopt, lighting, false, 0, false);
        };
        if (has_structure) {
            overlay(structure, rotation, light);
            overlay(id + "_overmap_height_outline", rotation, lit_level::LIT);
            if (level < top) { overlay(id + "_overmap_height_chevron", rotation, lit_level::LIT); }
        } else {
            // Unillustrated buildings use the perimeter of their known occupied columns.
            const int thickness = std::max(1, std::min(tile_width, tile_height) / 32);
            constexpr SDL_Color amber = {255, 192, 82, 255};
            for (const auto dir : om_direction::all) {
                const point offset = om_direction::displace(dir);
                const auto near = local.local + offset;
                const tripoint_om_omt near_level(near.xy(), level);
                if (column.instance && overmap::inbounds(near)
                    && (has_debug_vision || (local.om->seen(near) && local.om->seen(near_level)))) {
                    const auto [it, inserted] = column_heights.try_emplace(ground + offset);
                    if (inserted) {
                        it->second = known_overmap_column_height(*local.om, near, has_debug_vision);
                    }
                    if (it->second.instance == column.instance && it->second.top >= level) {
                        continue;
                    }
                }
                const point
                    inset(offset.x > 0 ? tile_width - thickness : 0,
                          offset.y > 0 ? tile_height - thickness : 0);
                geometry->rect(renderer, pixel + inset, offset.x == 0 ? tile_width : thickness,
                               offset.y == 0 ? tile_height : thickness, amber);
            }
            if (level < top) { overlay("overmap_height_chevron", 0, lit_level::LIT); }
        }
        return true;
    };

    for (int row = min_row; row < max_row; row++) {
        for (int col = min_col; col < max_col; col++) {
            const tripoint_abs_omt omp = corner_NW + point(col, row);

            const bool see = has_debug_vision || ACTIVE_OVERMAP_BUFFER.seen(omp);
            // the full string from the ter_id including _north etc.
            TILE_CATEGORY category = TILE_CATEGORY::C_OVERMAP_TERRAIN;
            std::string id;
            std::string overlay;
            int rotation = 0;
            int subtile = -1;

            if (viewing_weather) {
                const tripoint_abs_omt omp_sky(omp.xy(), OVERMAP_HEIGHT);
                if (uistate.overmap_debug_weather || you.overmap_los(omp_sky, sight_points * 2)) {
                    id = overmap_ui::get_weather_at_point(omp_sky.xy()).c_str();
                    category = TILE_CATEGORY::C_OVERMAP_WEATHER;
                }
            }
            if (id.empty()) {
                if (see) {
                    if (has_debug_vision && !ACTIVE_OVERMAP_BUFFER.seen(omp)) {
                        ACTIVE_OVERMAP_BUFFER.ter(omp);
                    }
                    id = terrain_sprite(omp, rotation, subtile, overlay);
                } else {
                    id = "unknown_terrain";
                }
            }

            const bool drew_surface =
                show_surface_heights && see && category == TILE_CATEGORY::C_OVERMAP_TERRAIN
                && draw_surface(omp, id);
            if (!drew_surface && overmap_transparency
                && category != TILE_CATEGORY::C_OVERMAP_WEATHER) {
                int z_offset = 0;
                while (id == "open_air") {
                    z_offset++;
                    const tripoint_abs_omt lower_omp = omp + tripoint(0, 0, -z_offset);
                    const bool lower_see =
                        has_debug_vision || ACTIVE_OVERMAP_BUFFER.seen(lower_omp);
                    if (!lower_see) {
                        // actually really strange situation when above overmap is explored, but
                        // below one isn't so let's account for this just in case, drawing highest
                        // seen tile
                        z_offset--;
                        break;
                    }
                    id = terrain_sprite(lower_omp, rotation, subtile, overlay);
                }
                draw_om_tile_recursively(
                    omp + tripoint(0, 0, -z_offset), id, rotation, subtile,
                    show_surface_heights ? 0 : z_offset);
                draw_details(omp + tripoint(0, 0, -z_offset), id, overlay);
                if (show_surface_heights && z_offset > 0) {
                    dim_below(player_to_screen(global_omt_to_draw_position(omp).xy()), z_offset);
                }
            } else if (!drew_surface) {
                const lit_level ll =
                    ACTIVE_OVERMAP_BUFFER.is_explored(omp) ? lit_level::LOW : lit_level::LIT;

                auto [bgCol, fgCol] = get_overmap_color(ACTIVE_OVERMAP_BUFFER, omp);

                // light level is now used for choosing between grayscale filter and normal lit
                // tiles.
                const tile_search_params tile{id, category, "overmap_terrain", subtile, rotation};
                draw_from_id_string(
                    tile, omp.reinterpret_as<tripoint_bub_ms>(), bgCol, fgCol, ll, false, 0, false,
                    height_3d);
                draw_details(omp, id, overlay);
            }

            if (view.terrain_only) { continue; }
            if (blink && uistate.overmap_highlighted_omts.contains(omp)) {
                highlight(omp, c_pink);
            } else if (blink && ACTIVE_OVERMAP_BUFFER.is_path(omp)) {
                highlight(omp, c_light_blue);
            }
            if (view.zone && view.zone->xy() == omp.xy()) { highlight(omp, c_yellow); }
            if (view.debug_scent) {
                const auto scent = ACTIVE_OVERMAP_BUFFER.scent_at(omp);
                if (scent.creation_time != calendar::before_time_starts) {
                    auto age = calendar::turn - scent.creation_time;
                    int index = 0;
                    while (age > 0_turns && index < num_colors - 1) {
                        age /= 10;
                        ++index;
                    }
                    int strength = 0;
                    for (int n = scent.initial_strength; n > 0; n /= 10) { ++strength; }
                    annotate(omp, std::to_string(strength),
                             get_all_colors().get(static_cast<color_id>(index)));
                }
            } else if (view.grids && blink) {
                if (const auto grid = view.grids->at(omp)) {
                    highlight(omp, grid->active ? c_yellow : c_blue);
                    annotate(omp, std::to_string(grid->number), c_white);
                }
            } else if (see && uistate.overmap_show_land_use && !viewing_weather) {
                const auto& terrain = ACTIVE_OVERMAP_BUFFER.ter_for_display(omp).obj();
                if (terrain.get_type_id()->land_use != oter_land_use::none) {
                    annotate(omp, terrain.get_symbol(true), terrain.get_color(true));
                }
            }

            if (see) {
                if (blink && uistate.overmap_debug_mongroup) {
                    const std::vector<mongroup*> mgroups = ACTIVE_OVERMAP_BUFFER.monsters_at(omp);
                    if (!mgroups.empty()) {
                        const auto nemesis = std::ranges::find_if(mgroups, [](const mongroup* mgp) {
                            return mgp != nullptr && mgp->is_nemesis();
                        });
                        const mongroup* chosen =
                            nemesis != mgroups.end() ? *nemesis : mgroups.front();
                        if (chosen != nullptr) {
                            const tile_search_params tile{
                                chosen->type->defaultMonster.str(), C_NONE, empty_string, 0, 0};
                            draw_from_id_string(
                                tile, omp.reinterpret_as<tripoint_bub_ms>(), std::nullopt,
                                std::nullopt, lit_level::LIT, false, 0, false);
                        }
                    }
                }
            }

            if (uistate.place_terrain || uistate.place_special) {
                // Highlight areas that already have been generated
                // TODO: fix point types
                if (ACTIVE_MAPBUFFER.lookup_submap(project_to<coords::sm>(omp))) {
                    const tile_search_params tile{"highlight", C_NONE, empty_string, 0, 0};
                    draw_from_id_string(
                        tile, omp.reinterpret_as<tripoint_bub_ms>(), std::nullopt, std::nullopt,
                        lit_level::LIT, false, 0, false);
                }
            }

            if (blink && ACTIVE_OVERMAP_BUFFER.has_vehicle(omp)) {
                const std::string tile_id =
                    find_tile_looks_like("overmap_remembered_vehicle", C_OVERMAP_NOTE)
                        ? "overmap_remembered_vehicle"
                        : "note_c_cyan";
                const tile_search_params tile{tile_id, C_OVERMAP_NOTE, "overmap_note", 0, 0};
                draw_from_id_string(
                    tile, omp.reinterpret_as<tripoint_bub_ms>(), std::nullopt, std::nullopt,
                    lit_level::LIT, false, 0, false);
            }

            if (blink && uistate.overmap_show_map_notes && ACTIVE_OVERMAP_BUFFER.has_note(omp)
                && !has_map_label(omp)) {

                nc_color ter_color = c_black;
                std::string ter_sym = " ";
                // Display notes in all situations, even when not seen
                std::tie(ter_sym, ter_color, std::ignore) = overmap_ui::get_note_display_info(
                    ACTIVE_OVERMAP_BUFFER.note(omp));

                bool drew_note_sprite = false;
                auto note_sprite = overmap_ui::get_note_sprite_id(ACTIVE_OVERMAP_BUFFER.note(omp));
                // Auto-notes store the fallback sprite, which can be shared by several
                // discoveries. Prefer the actual extra only while that sprite is unchanged.
                if (note_sprite) {
                    const auto extra = ACTIVE_OVERMAP_BUFFER.extra(omp);
                    if (!extra.is_empty() && extra.is_valid() && extra->looks_like == note_sprite
                        && find_tile_with_season(extra.str())) {
                        note_sprite = extra.str();
                    }
                }
                if (auto sprite =
                        note_sprite ? find_tile_with_season(*note_sprite) : std::nullopt) {
                    const int facing =
                        sprite->tile().rotates && note_sprite->starts_with("mx_")
                            ? road_note_rotation(id, rotation, subtile)
                            : 0;
                    const tile_search_params
                        sprite_tile{*note_sprite, C_NONE, empty_string, 0, facing};
                    drew_note_sprite = draw_from_id_string(
                        sprite_tile, omp.reinterpret_as<tripoint_bub_ms>(), std::nullopt,
                        std::nullopt, lit_level::LIT, false, 0, false);
                }
                if (!drew_note_sprite) {
                    std::string note_name = "note_" + ter_sym + "_" + string_from_color(ter_color);
                    if (find_tile_with_season(note_name)) {
                        const tile_search_params
                            tile{note_name, C_OVERMAP_NOTE, "overmap_note", 0, 0};
                        draw_from_id_string(
                            tile, omp.reinterpret_as<tripoint_bub_ms>(), std::nullopt, std::nullopt,
                            lit_level::LIT, false, 0, false);
                    } else {
                        // User annotations remain text when the tileset lacks this symbol/color.
                        annotate(omp, ter_sym, ter_color);
                    }
                }
            }
        }
    }

    if (view.terrain_only) { return; }
    if (uistate.place_terrain) {
        const oter_str_id& terrain_id = uistate.place_terrain->id;
        const oter_t& terrain = *terrain_id;
        std::string id = terrain.get_type_id().str();
        int rotation;
        int subtile;
        terrain.get_rotation_and_subtile(rotation, subtile);
        const tile_search_params tile{id, C_NONE, empty_string, subtile, rotation};
        draw_from_id_string(
            tile, global_omt_to_draw_position(center_abs_omt), std::nullopt, std::nullopt,
            lit_level::LOW, true, 0, false);
    }
    if (uistate.place_special) {
        for (const overmap_special_terrain& s_ter : uistate.place_special->preview_terrains()) {
            if (s_ter.p.z() == 0) {
                const point_rel_omt rp(om_direction::rotate(s_ter.p.xy(), uistate.omedit_rotation));
                oter_id rotated_id = s_ter.terrain->get_rotated(uistate.omedit_rotation);
                const oter_t& terrain = *rotated_id;
                std::string id = terrain.get_type_id().str();
                int rotation;
                int subtile;
                terrain.get_rotation_and_subtile(rotation, subtile);

                const tile_search_params
                    tile{id, C_OVERMAP_TERRAIN, "overmap_terrain", 0, rotation};
                draw_from_id_string(
                    tile, global_omt_to_draw_position(center_abs_omt + rp), std::nullopt,
                    std::nullopt, lit_level::LOW, true, 0, false);
            }
        }
    }

    auto npcs_near_player = ACTIVE_OVERMAP_BUFFER.get_npcs_near_player(sight_points);

    if (blink && g->debug_pathfinding) {
        for (const auto& guy : ACTIVE_OVERMAP_BUFFER.get_npcs_near_player(200)) {
            if (!guy || guy->mission != NPC_MISSION_TRAVELLING) { continue; }
            for (const auto& pos : guy->omt_path) {
                if (overmap_area.contains(pos)) { highlight(pos, c_red); }
            }
        }
    }

    // draw nearby seen npcs
    for (const shared_ptr_fast<npc>& guy : npcs_near_player) {
        const tripoint_abs_omt& guy_loc = guy->abs_omt_pos();
        if (guy_loc.z() == center_abs_omt.z()
            && (has_debug_vision || ACTIVE_OVERMAP_BUFFER.seen(guy_loc))) {
            draw_entity_with_overlays(
                *guy, global_omt_to_draw_position(guy_loc), lit_level::LIT, height_3d);
        }
    }

    if (you.abs_omt_pos().z() == center_abs_omt.z()) {
        draw_entity_with_overlays(
            you, global_omt_to_draw_position(avatar_pos), lit_level::LIT, height_3d);
    }

    {
        const tile_search_params tile{"cursor", C_NONE, empty_string, 0, 0};
        draw_from_id_string(
            tile, global_omt_to_draw_position(center_abs_omt), std::nullopt, std::nullopt,
            lit_level::LIT, false, 0, false);
    }

    if (blink) {
        // Draw path for auto-travel
        for (const tripoint_abs_omt& pos : you.omt_path) {
            const char* id;
            if (pos.z() == center_abs_omt.z()) {
                id = "overmap_path";
            } else if (pos.z() > center_abs_omt.z()) {
                id = "overmap_path_above";
            } else {
                id = "overmap_path_below";
            }
            const tile_search_params tile{id, C_NONE, empty_string, 0, 0};
            draw_from_id_string(
                tile, global_omt_to_draw_position(pos), std::nullopt, std::nullopt, lit_level::LIT,
                false, 0, false);
        }

        // reduce the area where the map cursor is drawn so it doesn't get cut off
        inclusive_cuboid<tripoint_abs_omt> map_cursor_area = overmap_area;
        map_cursor_area.p_max.y()--;
        const std::optional<std::pair<tripoint_abs_omt, std::string>> mission_arrow =
            get_mission_arrow(map_cursor_area, center_abs_omt);
        if (mission_arrow) {
            const tile_search_params tile{mission_arrow->second, C_NONE, empty_string, 0, 0};
            draw_from_id_string(
                tile, global_omt_to_draw_position(mission_arrow->first), std::nullopt, std::nullopt,
                lit_level::LIT, false, 0, false);
        }
    }

    if (!viewing_weather && uistate.overmap_show_city_labels) {
        const auto abs_sm_to_draw_label =
            [&](const tripoint_abs_sm& city_pos, const int label_length) {
                const auto tile_draw_pos =
                    global_omt_to_draw_position(project_to<coords::omt>(city_pos)) - o;
                point draw_point(tile_draw_pos.x() * tile_width + dest.x,
                                 tile_draw_pos.y() * tile_height + dest.y);
                // center text on the tile
                draw_point += point(
                    (tile_width - label_length * fontwidth) / 2, (tile_height - fontheight) / 2);
                return draw_point;
            };

        // draws a black rectangle behind a label for visibility and legibility
        const auto label_bg = [&](const tripoint_abs_sm& pos, const std::string& name) {
            const int name_length = utf8_width(name);
            const point draw_pos = abs_sm_to_draw_label(pos, name_length);
            const SDL_Rect clipRect = {draw_pos.x, draw_pos.y, name_length * fontwidth, fontheight};

            geometry->rect(
                renderer, point{clipRect.x, clipRect.y}, clipRect.w, clipRect.h, SDL_Color());

            draw_string(*font, renderer, geometry, name, draw_pos, 11);
        };

        const auto abs_omt_to_draw_label =
            [&](const tripoint_abs_omt& omt_pos, const int label_length) {
                const auto tile_draw_pos = global_omt_to_draw_position(omt_pos) - o;
                auto draw_point =
                    point(tile_draw_pos.x() * tile_width + dest.x,
                          tile_draw_pos.y() * tile_height + dest.y);
                draw_point += point(
                    (tile_width - label_length * fontwidth) / 2, (tile_height - fontheight) / 2);
                return draw_point;
            };

        const auto label_bg_omt = [&](const tripoint_abs_omt& pos, const std::string& name) {
            const auto name_length = utf8_width(name);
            const auto draw_pos = abs_omt_to_draw_label(pos, name_length);
            const auto clip_rect = SDL_Rect{
                .x = draw_pos.x, .y = draw_pos.y, .w = name_length * fontwidth, .h = fontheight};

            geometry->rect(
                renderer, point{clip_rect.x, clip_rect.y}, clip_rect.w, clip_rect.h, SDL_Color());

            draw_string(*font, renderer, geometry, name, draw_pos, 11);
        };

        // the tiles on the overmap are overmap tiles, so we need to use
        // coordinate conversions to make sure we're in the right place.
        const int radius =
            coords::project_to<coords::sm>(tripoint_abs_omt(std::min(max_col, max_row), 0, 0)).x()
            / 2;

        for (const city_reference& city :
             ACTIVE_OVERMAP_BUFFER
                 .get_cities_near(coords::project_to<coords::sm>(center_abs_omt), radius)) {
            const tripoint_abs_omt city_center = coords::project_to<coords::omt>(city.abs_sm_pos);
            if (ACTIVE_OVERMAP_BUFFER.seen(city_center) && overmap_area.contains(city_center)
                && !has_player_label(city_center)) {
                label_bg(city.abs_sm_pos, city.city->name);
            }
        }

        for (int row = min_row; row < max_row; row++) {
            for (int col = min_col; col < max_col; col++) {
                const tripoint_abs_omt omt_pos = corner_NW + point(col, row);
                if (!ACTIVE_OVERMAP_BUFFER.seen(omt_pos)) { continue; }
                auto label_text = std::optional<std::string>{};
                if (const auto player_label = overmap_label_note::extract_label(
                        ACTIVE_OVERMAP_BUFFER.note(omt_pos));
                    player_label.has_value()) {
                    label_text = *player_label;
                } else {
                    const auto terrain = ACTIVE_OVERMAP_BUFFER.ter_for_display(omt_pos);
                    if (const auto static_label = overmap_labels::get_label(terrain->get_type_id());
                        static_label.has_value()) {
                        label_text = _(*static_label);
                    }
                }
                if (!label_text.has_value() || label_text->empty()) { continue; }
                if (overmap_area.contains(omt_pos)) { label_bg_omt(omt_pos, *label_text); }
            }
        }
    }

    std::vector<std::pair<nc_color, std::string>> notes_window_text;

    if (view.zone && view.zone->xy() == center_abs_omt.xy()) {
        notes_window_text.emplace_back(c_yellow, string_format(_("Zone: %s"), view.zone_name));
    }
    if (uistate.overmap_show_map_notes) {
        const std::string& note_text = ACTIVE_OVERMAP_BUFFER.note(center_abs_omt);
        if (!note_text.empty() && !overmap_label_note::is_label_only(note_text)) {
            const std::tuple<char, nc_color, size_t> note_info = overmap_ui::get_note_display_info(
                note_text);
            const size_t pos = std::get<2>(note_info);
            if (pos != std::string::npos) {
                const auto display_note_text = note_label_utils::strip_label_commands(
                    note_text.substr(pos));
                if (!display_note_text.empty()) {
                    notes_window_text.emplace_back(std::get<1>(note_info), display_note_text);
                }
            }
            if (ACTIVE_OVERMAP_BUFFER.is_marked_dangerous(center_abs_omt)) {
                notes_window_text.emplace_back(c_red, _("DANGEROUS AREA!"));
            }
        }
    }

    if (has_debug_vision || ACTIVE_OVERMAP_BUFFER.seen(center_abs_omt)) {
        for (const auto& npc : npcs_near_player) {
            if (!npc->marked_for_death && npc->abs_omt_pos() == center_abs_omt) {
                notes_window_text.emplace_back(npc->basic_symbol_color(), npc->name);
            }
        }
    }

    for (auto& v : ACTIVE_OVERMAP_BUFFER.get_vehicle(center_abs_omt)) {
        notes_window_text.emplace_back(c_white, v.name);
    }

    if (!notes_window_text.empty()) {
        constexpr int padding = 2;

        const auto draw_note_text = [&](point draw_pos, const std::string& name, nc_color& color) {
            char note_fg_color =
                color == c_yellow ? 11 : game_ui::color_pairs[color.to_color_pair_index()].FG;
            return draw_string(*font, renderer, geometry, name, draw_pos, note_fg_color);
        };

        // Find screen coordinates to the right of the center tile
        auto center_sm = coords::project_to<coords::sm>(
            tripoint_abs_omt(center_abs_omt.x() + 1, center_abs_omt.y(), center_abs_omt.z()));
        const auto tile_draw_pos =
            global_omt_to_draw_position(project_to<coords::omt>(center_sm)) - o;
        point draw_point(
            tile_draw_pos.x() * tile_width + dest.x, tile_draw_pos.y() * tile_height + dest.y);
        draw_point += point(padding, padding);

        // Draw notes header. Very simple label at the moment
        nc_color header_color = c_white;
        const std::string header_string = _("-- Notes: --");
        SDL_Rect header_background_rect =
            {draw_point.x - padding, draw_point.y - padding,
             fontwidth * utf8_width(header_string) + padding * 2, fontheight + padding * 2};
        geometry->rect(renderer, point{header_background_rect.x, header_background_rect.y},
                       header_background_rect.w, header_background_rect.h, SDL_Color{0, 0, 0, 175});
        draw_note_text(draw_point, header_string, header_color);
        draw_point.y += fontheight + padding * 2;

        const int starting_x = draw_point.x;

        for (auto& line : notes_window_text) {
            const auto color_segments = split_by_color(line.second);
            std::stack<nc_color> color_stack;
            nc_color default_color = std::get<0>(line);
            color_stack.push(default_color);
            std::vector<std::tuple<nc_color, std::string>> colored_lines;

            draw_point.x = starting_x;

            int line_length = 0;
            for (auto seg : color_segments) {
                if (seg.empty()) { continue; }

                if (seg[0] == '<') {
                    const color_tag_parse_result::tag_type type =
                        update_color_stack(color_stack, seg, report_color_error::no);
                    if (type != color_tag_parse_result::non_color_tag) { seg = rm_prefix(seg); }
                }

                nc_color& color = color_stack.empty() ? default_color : color_stack.top();
                colored_lines.emplace_back(color, seg);
                line_length += utf8_width(seg);
            }

            // Draw background first for the whole line
            SDL_Rect background_rect =
                {draw_point.x - padding, draw_point.y - padding,
                 fontwidth * line_length + padding * 2, fontheight + padding * 2};
            geometry->rect(renderer, point{background_rect.x, background_rect.y}, background_rect.w,
                           background_rect.h, SDL_Color{0, 0, 0, 175});

            // Draw colored text segments
            for (auto& colored_line : colored_lines) {
                std::string& text = std::get<1>(colored_line);
                draw_point.x = draw_note_text(draw_point, text, std::get<0>(colored_line)).x;
            }

            draw_point.y += fontheight + padding;
        }
    }
}

static auto band_color(game_ui::grid_paint paint) -> SDL_Color {
    return paint == game_ui::grid_paint::title
             ? SDL_Color{16, 43, 57, 255}
             : SDL_Color{21, 49, 65, 255};
}

static bool draw_grid(Font_Ptr& font, const std::shared_ptr<grid_storage>& grid) {
    auto* win = grid.get();
    const point offset(win->pos.x * fontwidth, win->pos.y * fontheight);
    auto& framebuffer = terminal_framebuffer;

    // TODO: Get this from UTF system to make sure it is exactly the kind of space we need
    static const std::string space_string = " ";

    using game_ui::grid_paint;
    // Embedded grids may have dividers at their edges without an outer frame.
    const auto framed_row = [&](int row) {
        const auto& cells = win->line[row].chars;
        return cells.front().paint == grid_paint::frame && cells.back().paint == grid_paint::frame;
    };
    // Full-screen menus cover the scene, including the margins outside their strokes.
    const bool full_screen =
        win->pos == point_zero && win->width == TERMINAL_WIDTH && win->height == TERMINAL_HEIGHT;
    const bool floating_frame =
        !full_screen && win->width > 1 && win->height > 1 && framed_row(win->height - 1);
    // A strip of tabs above the frame has its own internal borders.
    const bool framed_top = floating_frame && framed_row(0);

    bool update = false;
    for (int j = 0; j < win->height; j++) {
        // A frame can update its scrollbar after a child grid drew the header.
        // Only publish rows the owner wrote since the last presentation.
        if (!win->line[j].touched) { continue; }

        const int fby = win->pos.y + j;
        if (fby >= static_cast<int>(framebuffer.size())) {
            // prevent indexing outside the frame buffer. This might happen for some parts of the
            // window. FIX #28953.
            break;
        }

        update = true;
        win->line[j].touched = false;
        for (int i = 0; i < win->width; i++) {
            const int fbx = win->pos.x + i;
            if (fbx >= static_cast<int>(framebuffer[fby].chars.size())) {
                // prevent indexing outside the frame buffer. This might happen for some parts of
                // the window.
                break;
            }

            const text_cell& cell = win->line[j].chars[i];

            const int drawx = offset.x + i * font->width;
            const int drawy = offset.y + j * font->height;
            if (drawx + font->width > WindowWidth || drawy + font->height > WindowHeight) {
                // Outside of the display area, would not render anyway
                continue;
            }

            // Avoid redrawing an unchanged tile by checking the framebuffer cache
            // TODO: handle caching when drawing normal windows over graphical tiles
            text_cell& oldcell = framebuffer[fby].chars[fbx];

            const bool left = i == 0;
            const bool right = i == win->width - 1;
            const bool top = j == 0 && framed_top;
            const bool bottom = j == win->height - 1;
            const bool edge =
                floating_frame
                && ((cell.paint == grid_paint::frame && (left || right || top || bottom))
                    || ((left || right) && cell.ch == space_string));
            // A partially painted edge cannot stand in for an opaque cell in another grid.
            if (edge) {
                oldcell = text_cell("");
            } else {
                if (cell == oldcell) { continue; }
                oldcell = cell;
            }

            if (cell.ch.empty()) {
                continue; // second cell of a multi-cell character
            }

            // Blue serves as both ink and selection fill. Keep the full blue for
            // inverse text, and tint the dark canvas for colored text on blue.
            auto background =
                cell.BG == game_ui::blue && cell.FG != game_ui::black
                    ? mix_colors(color_as_sdl(game_ui::black), color_as_sdl(game_ui::blue), 25)
                    : color_as_sdl(cell.BG);

            switch (cell.paint) {
                case grid_paint::title:
                case grid_paint::heading:
                    background = band_color(cell.paint);
                    break;
                case grid_paint::section:
                    background = {16, 41, 53, 255};
                    break;
                case grid_paint::marker:
                    geometry->rect(
                        renderer, point(drawx, drawy), font->width, font->height, background);
                    geometry->rect(
                        renderer, point(drawx + font->width - std::max(1, font->width / 3), drawy),
                        std::max(1, font->width / 3), font->height, color_as_sdl(cell.FG));
                    continue;
                default:
                    break;
            }
            const int x = edge && left ? font->width / 2 : 0;
            const int end_x = edge && right ? font->width / 2 + 1 : font->width;
            // Spaces are used a lot, so this does help noticeably
            if (cell.ch == space_string) {
                geometry
                    ->rect(renderer, point(drawx + x, drawy), end_x - x, font->height, background);
                continue;
            }
            const int codepoint = UTF8_getch(cell.ch);
            const game_ui::base_color FG = cell.FG;
            int cw = (codepoint == UNKNOWN_UNICODE) ? 1 : utf8_width(cell.ch);
            if (cw < 1) {
                // utf8_width() may return a negative width
                continue;
            }
            bool use_draw_ascii_lines_routine = get_option<bool>("USE_DRAW_ASCII_LINES_ROUTINE");
            unsigned char uc = static_cast<unsigned char>(cell.ch[0]);
            switch (codepoint) {
                case LINE_XOXO_UNICODE:
                    uc = LINE_XOXO_C;
                    break;
                case LINE_OXOX_UNICODE:
                    uc = LINE_OXOX_C;
                    break;
                case LINE_XXOO_UNICODE:
                    uc = LINE_XXOO_C;
                    break;
                case LINE_OXXO_UNICODE:
                    uc = LINE_OXXO_C;
                    break;
                case LINE_OOXX_UNICODE:
                    uc = LINE_OOXX_C;
                    break;
                case LINE_XOOX_UNICODE:
                    uc = LINE_XOOX_C;
                    break;
                case LINE_XXXO_UNICODE:
                    uc = LINE_XXXO_C;
                    break;
                case LINE_XXOX_UNICODE:
                    uc = LINE_XXOX_C;
                    break;
                case LINE_XOXX_UNICODE:
                    uc = LINE_XOXX_C;
                    break;
                case LINE_OXXX_UNICODE:
                    uc = LINE_OXXX_C;
                    break;
                case LINE_XXXX_UNICODE:
                    uc = LINE_XXXX_C;
                    break;
                case LINE_XDXO_UNICODE:
                    uc = LINE_XDXO_C;
                    break;
                case LINE_DXOX_UNICODE:
                    uc = LINE_DXOX_C;
                    break;
                case LINE_XOXD_UNICODE:
                    uc = LINE_XOXD_C;
                    break;
                case LINE_OXDX_UNICODE:
                    uc = LINE_OXDX_C;
                    break;
                case UNKNOWN_UNICODE:
                    use_draw_ascii_lines_routine = true;
                    break;
                default:
                    use_draw_ascii_lines_routine = false;
                    break;
            }
            if (edge && use_draw_ascii_lines_routine) {
                // Leave the underlying scene visible outside the one-pixel frame.
                int y = top ? font->height / 2 : 0;
                const int end_y = bottom ? font->height / 2 + 1 : font->height;
                if (top && (left || right)) {
                    const auto adjacent = win->line[j].chars[left ? 1 : i - 1].paint;
                    if (adjacent == grid_paint::title || adjacent == grid_paint::heading) {
                        // Continue the full-height title band up to the side strokes.
                        background = band_color(adjacent);
                        y = 0;
                        uc = LINE_XOXO_C;
                    }
                }
                geometry
                    ->rect(renderer, point(drawx + x, drawy + y), end_x - x, end_y - y, background);
            } else {
                geometry->rect(
                    renderer, point(drawx, drawy), font->width * cw, font->height, background);
            }
            if (cell.paint == grid_paint::frame && use_draw_ascii_lines_routine) {
                font->draw_grid_lines(
                    renderer, geometry, uc, point(drawx, drawy), SDL_Color{54, 85, 96, 255}, 1);
            } else if (use_draw_ascii_lines_routine) {
                font->draw_ascii_lines(renderer, geometry, uc, point(drawx, drawy), FG);
            } else {
                font->OutputChar(renderer, geometry, cell.ch, point(drawx, drawy), FG);
            }
        }
    }
    return update;
}

static void prepare_draw() {
    if (clear_display_buffer_before_redraw) {
        clear_display_buffer_before_redraw = false;
        SetRenderTarget(renderer, display_buffer);
        ClearScreen();
    }

    if (scaling_factor > 1) {
        SDL_SetRenderLogicalPresentation(
            renderer.get(), WindowWidth / scaling_factor, WindowHeight / scaling_factor,
            SDL_LOGICAL_PRESENTATION_STRETCH);
    }
}

static auto local_viewport() -> map_viewport {
    return {
        point(g->terrain_origin->x * fontwidth, g->terrain_origin->y * fontheight),
        point(TERRAIN_WINDOW_TERM_WIDTH * fontwidth, TERRAIN_WINDOW_TERM_HEIGHT * fontheight),
        point(tilecontext->get_tile_width(), tilecontext->get_tile_height()),
        point(POSX, POSY),
        get_scaling_factor(),
        tilecontext->tile_iso};
}

void draw_local_map() {
    if (!tilecontext || !g->terrain_origin) { return; }
    prepare_draw();
    const auto view = local_viewport();
    // Keep the clip through the color blocks and outlined labels at the map edges.
    const grid_overlay
        overlay(*g->terrain_origin, point(TERRAIN_WINDOW_TERM_WIDTH, TERRAIN_WINDOW_TERM_HEIGHT));
    if (!overlay) { return; }
    // color blocks overlay; drawn on top of tiles and on top of overlay strings (if any).
    color_block_overlay_container color_blocks;

    // The map font draws text overlays above the tiles.
    std::multimap<point, formatted_text> overlay_strings;

    tilecontext
        ->draw(view.origin, g->ter_view_p, view.size.x, view.size.y, overlay_strings, color_blocks);

    // color blocks overlay
    if (!color_blocks.second.empty()) {
        SDL_BlendMode blend_mode;
        GetRenderDrawBlendMode(renderer, blend_mode);         // save the current blend mode
        SetRenderDrawBlendMode(renderer, color_blocks.first); // set the new blend mode
        for (const auto& e : color_blocks.second) {
            geometry->rect(renderer, e.first, tilecontext->get_tile_width(),
                           tilecontext->get_tile_height(), e.second);
        }
        SetRenderDrawBlendMode(renderer, blend_mode); // set the old blend mode
    }

    // overlay strings
    point prev_coord;
    int x_offset = 0;
    int alignment_offset = 0;
    for (const auto& iter : overlay_strings) {
        const point coord = iter.first;
        const formatted_text ft = iter.second;
        const utf8_wrapper text(ft.text);

        // Strings at equal coords are displayed sequentially.
        if (coord != prev_coord) { x_offset = 0; }

        // Calculate length of all strings in sequence to align them.
        if (x_offset == 0) {
            int full_text_length = 0;
            const auto range = overlay_strings.equal_range(coord);
            for (auto ri = range.first; ri != range.second; ++ri) {
                utf8_wrapper rt(ri->second.text);
                full_text_length += rt.display_width();
            }

            alignment_offset = 0;
            if (ft.alignment == text_alignment::center) {
                alignment_offset = full_text_length / 2;
            } else if (ft.alignment == text_alignment::right) {
                alignment_offset = full_text_length - 1;
            }
        }

        int width = 0;
        for (size_t i = 0; i < text.size(); ++i) {
            const int x0 = view.origin.x;
            const int y0 = view.origin.y;
            const int x = x0 + (x_offset - alignment_offset + width) * map_font->width + coord.x;
            const int y = y0 + coord.y;

            // Clip to window bounds.
            if (x < x0 || x > x0 + (TERRAIN_WINDOW_TERM_WIDTH - 1) * font->width || y < y0
                || y > y0 + (TERRAIN_WINDOW_TERM_HEIGHT - 1) * font->height) {
                continue;
            }

            const uint32_t ch = text.at(i);
            const auto glyph = utf32_to_utf8(ch);
            const bool outlined_white =
                ft.color == game_ui::white || ft.color == game_ui::white + 8;

            if (outlined_white) {
                static constexpr std::array<point, 4> outline_offsets = {
                    point_east,
                    point_north,
                    point_west,
                    point_south,
                };
                for (const point& offset : outline_offsets) {
                    map_font->OutputChar(
                        renderer, geometry, glyph, point(x + offset.x, y + offset.y),
                        game_ui::black);
                }
            }

            map_font->OutputChar(renderer, geometry, glyph, point(x, y), ft.color);
            width += mk_wcwidth(ch);
        }

        prev_coord = coord;
        x_offset = width;
    }
}

static auto overmap_viewport() -> map_viewport {
    const point
        extent(OVERMAP_WINDOW_TERM_WIDTH * fontwidth, OVERMAP_WINDOW_TERM_HEIGHT * fontheight);
    const point tile(overmap_tilecontext->get_tile_width(), overmap_tilecontext->get_tile_height());
    // draw_om includes partially visible tiles when centering the cursor.
    const point
        center(divide_round_up(extent.x, tile.x) / 2, divide_round_up(extent.y, tile.y) / 2);
    return {point_zero, extent, tile, center, get_scaling_factor(), overmap_tilecontext->tile_iso};
}

void draw_overmap() {
    if (!overmap_tilecontext) { return; }
    prepare_draw();
    const auto viewport = overmap_viewport();
    const grid_overlay
        overlay(point_zero, point(OVERMAP_WINDOW_TERM_WIDTH, OVERMAP_WINDOW_TERM_HEIGHT));
    if (!overlay) { return; }
    overmap_tilecontext->draw_om(viewport.origin, viewport.size, overmap_ui::redraw_info);
}

void hybrid_hud::draw_meter(point origin, const meter& bar, nc_color color) {
    const grid_overlay clip(origin, point(bar.columns, 1));
    if (!clip) { return; }
    const auto length = bar.columns * fontwidth;
    const auto filled = std::clamp(bar.value, 0, bar.maximum) * length / std::max(1, bar.maximum);
    const auto inset = fontheight / 5;
    const auto ink = color_to_sdl(color);
    const auto track = mix_colors(color_as_sdl(game_ui::black), ink, 25);
    for (int i = 0; i < bar.segments; ++i) {
        const auto start = i * length / bar.segments;
        const auto width = (i + 1) * length / bar.segments - start - 1;
        const point pos(origin.x * fontwidth + start, origin.y * fontheight + inset);
        geometry->rect(renderer, pos, width, fontheight - 2 * inset, track);
        if (filled > start) {
            geometry
                ->rect(renderer, pos, std::min(width, filled - start), fontheight - 2 * inset, ink);
        }
    }
}

void hybrid_hud::draw_threat_icon(const Creature& subject, point origin) {
    if (!tilecontext || !tilecontext->current_tileset()) { return; }
    const grid_overlay clip(origin, point(3, 1));
    if (!clip) { return; }
    const point
        center(origin.x * fontwidth + 3 * fontwidth / 2, origin.y * fontheight + fontheight / 2);
    tilecontext->draw_creature_icon(subject, center, std::min(fontheight, 3 * fontwidth));
}

void hybrid_hud::draw_map(avatar& player, const text_grid& window) {
    if (!overmap_tilecontext || !overmap_tilecontext->current_tileset()) { return; }
    prepare_draw();
    const grid_overlay clip(window);
    if (!clip) { return; }
    const auto area =
        get_window_dimensions(window.origin(), point(window.width(), window.height()));
    const auto size = area.window_size_pixel;
    const auto origin = area.window_pos_pixel;
    const auto center = origin + size / 2;
    auto& tiles = *overmap_tilecontext;
    tiles.set_draw_scale(get_option<std::string>("HYBRID_MINIMAP_ZOOM") == "16" ? 8 : 16);
    const int tw = tiles.get_tile_width();
    const int th = tiles.get_tile_height();
    // Keep an extra tile around the clipped window for smooth movement within an OMT.
    const auto local = project_remain<coords::omt>(player.abs_pos()).remainder;
    const point
        offset((2 * local.x() + 1) * tw / (4 * SEEX), (2 * local.y() + 1) * th / (4 * SEEY));
    const point margin(divide_round_up(size.x / 2, tw) * tw, divide_round_up(size.y / 2, th) * th);
    tiles.draw_om(
        center - margin - offset, margin * 2 + point(tw, th),
        {.center = player.abs_omt_pos(), .zone = {}, .zone_name = {}, .terrain_only = true});
    if (tilecontext == overmap_tilecontext) {
        g->reapply_zoom();
    } else {
        g->reapply_overmap_zoom();
    }

    SDL_BlendMode previous;
    GetRenderDrawBlendMode(renderer, previous);
    SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SetRenderDrawColor(renderer, 4, 19, 29, 50);
    const SDL_FRect shade{float(origin.x), float(origin.y), float(size.x), float(size.y)};
    RenderFillRect(renderer, &shade);
    SetRenderDrawBlendMode(renderer, previous);
    const auto glyph = [](point pos, const std::string& text, game_ui::base_color color) {
        draw_sdl_text_outlined(
            {.text = text,
             .pos_pixel = pos - point(utf8_width(text) * fontwidth / 2, fontheight / 2),
             .text_color = color,
             .outline_color = game_ui::black});
    };
    // One marker per cell, reserving space for a count and the centered player.
    struct cluster {
        Attitude attitude = Attitude::A_ANY;
        int count = 0;
    };
    std::map<point, cluster> contacts;
    const int icon_size = 2 * fontheight;
    const int radius = std::max(3, fontheight / 3);
    const int pitch = std::max(2 * radius + fontwidth + 4, icon_size / 2 + radius + 3);
    const point cell(pitch, std::max(fontheight + 2, icon_size / 2 + radius + 2));
    for (const auto& sighting : player.get_mon_visible().contacts) {
        const auto other = sighting.subject.lock();
        if (!other || other->is_dead_state()) { continue; }
        const auto delta = other->bub_pos() - player.bub_pos();
        if (delta.z() != 0) { continue; }
        const auto x = static_cast<double>(delta.x()) * tw / (2 * SEEX * cell.x);
        const auto y = static_cast<double>(delta.y()) * th / (2 * SEEY * cell.y);
        const auto scale = std::max(std::abs(x), std::abs(y));
        if (scale == 0) { continue; }
        const auto step = std::min(1.0, scale);
        const point
            pos(static_cast<int>(std::round(x / step)) * cell.x,
                static_cast<int>(std::round(y / step)) * cell.y);
        if (std::abs(pos.x) + cell.x / 2 > size.x / 2
            || std::abs(pos.y) + cell.y / 2 > size.y / 2) {
            continue;
        }
        auto& group = contacts[pos];
        // A hostile always takes precedence over neutral and friendly contacts.
        if (group.count == 0 || sighting.attitude == Attitude::A_HOSTILE
            || (sighting.attitude == Attitude::A_NEUTRAL
                && group.attitude == Attitude::A_FRIENDLY)) {
            group.attitude = sighting.attitude;
        }
        ++group.count;
    }
    const auto outline = color_as_sdl(game_ui::black);
    for (const auto& [pos, group] : contacts) {
        const bool hostile = group.attitude == Attitude::A_HOSTILE;
        const bool friendly = group.attitude == Attitude::A_FRIENDLY;
        const auto ink = color_to_sdl(
            hostile    ? c_light_red
            : friendly ? c_light_green
                       : c_light_cyan);
        const auto marker = center + pos - point(group.count > 1 ? fontwidth / 2 : 0, 0);
        // Filled diamond for threats, disc for friends, hollow diamond for neutrals.
        for (int y = -radius - 1; y <= radius + 1; ++y) {
            const int width = radius - std::abs(y);
            const int half =
                friendly && width >= 0
                    ? static_cast<int>(std::sqrt(radius * radius - y * y))
                    : width;
            geometry->rect(renderer, marker + point(-half - 2, y), 2 * half + 5, 1, outline);
            if (half < 0) { continue; }
            geometry->rect(renderer, marker + point(-half, y), 2 * half + 1, 1, ink);
            if (!hostile && !friendly && half >= 2) {
                geometry->rect(renderer, marker + point(2 - half, y), 2 * half - 3, 1, outline);
            }
        }
        if (group.count > 1) {
            glyph(marker + point(radius + 2 + fontwidth / 2, 0),
                  group.count > 9 ? "+" : std::to_string(group.count), game_ui::white);
        }
    }
    tiles.draw_creature_icon(player, center, icon_size);
    glyph(origin + point(size.x - fontwidth - 3, fontheight / 2 + 3), _("N"), game_ui::white);
    const auto scale_pos = origin + point(8, size.y - 8);
    geometry->rect(renderer, scale_pos, 32, 2, color_as_sdl(game_ui::white));
    glyph(scale_pos + point(16, -fontheight / 2), std::to_string(32 * 2 * SEEX / tw),
          game_ui::white);
}

void game_ui::present_grid(const std::shared_ptr<grid_storage>& grid) {
    prepare_draw();
    if (draw_grid(font, grid)) { needupdate = true; }
}

static int alt_buffer = 0;
static bool alt_down = false;

static void begin_alt_code() {
    alt_buffer = 0;
    alt_down = true;
}

static bool add_alt_code(char c) {
    if (alt_down) {
        if (c >= '0' && c <= '9') { alt_buffer = alt_buffer * 10 + (c - '0'); }

        // Hardcoded alt-tab check. TODO: Handle alt keys properly
        if (c == '\t') { return true; }
    }
    return false;
}

static int end_alt_code() {
    alt_down = false;
    return alt_buffer;
}

static int HandleDPad() {
    // Check if we have a gamepad d-pad event.
    if (SDL_GetJoystickHat(joystick, 0) != SDL_HAT_CENTERED) {
        // When someone tries to press a diagonal, they likely will
        // press a single direction first. Wait a few milliseconds to
        // give them time to press both of the buttons for the diagonal.
        int button = SDL_GetJoystickHat(joystick, 0);
        int lc = ERR;
        if (button == SDL_HAT_LEFT) {
            lc = JOY_LEFT;
        } else if (button == SDL_HAT_DOWN) {
            lc = JOY_DOWN;
        } else if (button == SDL_HAT_RIGHT) {
            lc = JOY_RIGHT;
        } else if (button == SDL_HAT_UP) {
            lc = JOY_UP;
        } else if (button == SDL_HAT_LEFTUP) {
            lc = JOY_LEFTUP;
        } else if (button == SDL_HAT_LEFTDOWN) {
            lc = JOY_LEFTDOWN;
        } else if (button == SDL_HAT_RIGHTUP) {
            lc = JOY_RIGHTUP;
        } else if (button == SDL_HAT_RIGHTDOWN) {
            lc = JOY_RIGHTDOWN;
        }

        if (delaydpad == std::numeric_limits<Uint64>::max()) {
            delaydpad = SDL_GetTicks() + dpad_delay;
            queued_dpad = lc;
        }

        // Okay it seems we're ready to process.
        if (SDL_GetTicks() > delaydpad) {

            if (lc != ERR) {
                if (dpad_continuous && (lc & lastdpad) == 0) {
                    // Continuous movement should only work in the same or similar directions.
                    dpad_continuous = false;
                    lastdpad = lc;
                    return 0;
                }

                last_input = input_event(lc, input_event_t::gamepad);
                lastdpad = lc;
                queued_dpad = ERR;

                if (!dpad_continuous) {
                    delaydpad = SDL_GetTicks() + 200;
                    dpad_continuous = true;
                } else {
                    delaydpad = SDL_GetTicks() + 60;
                }
                return 1;
            }
        }
    } else {
        dpad_continuous = false;
        delaydpad = std::numeric_limits<Uint64>::max();

        // If we didn't hold it down for a while, just
        // fire the last registered press.
        if (queued_dpad != ERR) {
            last_input = input_event(queued_dpad, input_event_t::gamepad);
            queued_dpad = ERR;
            return 1;
        }
    }

    return 0;
}

static SDL_Keycode sdl_keycode_opposite_arrow(SDL_Keycode key) {
    switch (key) {
        case SDLK_UP:
            return SDLK_DOWN;
        case SDLK_DOWN:
            return SDLK_UP;
        case SDLK_LEFT:
            return SDLK_RIGHT;
        case SDLK_RIGHT:
            return SDLK_LEFT;
    }
    return 0;
}

static bool sdl_keycode_is_arrow(SDL_Keycode key) {
    return static_cast<bool>(sdl_keycode_opposite_arrow(key));
}

static int arrow_combo_to_numpad(SDL_Keycode mod, SDL_Keycode key) {
    if ((mod == SDLK_UP && key == SDLK_RIGHT) || (mod == SDLK_RIGHT && key == SDLK_UP)) {
        return KEY_NUM(9);
    }
    if ((mod == SDLK_UP && key == SDLK_UP)) { return KEY_NUM(8); }
    if ((mod == SDLK_UP && key == SDLK_LEFT) || (mod == SDLK_LEFT && key == SDLK_UP)) {
        return KEY_NUM(7);
    }
    if ((mod == SDLK_RIGHT && key == SDLK_RIGHT)) { return KEY_NUM(6); }
    if (mod == sdl_keycode_opposite_arrow(key)) { return KEY_NUM(5); }
    if ((mod == SDLK_LEFT && key == SDLK_LEFT)) { return KEY_NUM(4); }
    if ((mod == SDLK_DOWN && key == SDLK_RIGHT) || (mod == SDLK_RIGHT && key == SDLK_DOWN)) {
        return KEY_NUM(3);
    }
    if ((mod == SDLK_DOWN && key == SDLK_DOWN)) { return KEY_NUM(2); }
    if ((mod == SDLK_DOWN && key == SDLK_LEFT) || (mod == SDLK_LEFT && key == SDLK_DOWN)) {
        return KEY_NUM(1);
    }
    return 0;
}

static int arrow_combo_modifier = 0;

static int handle_arrow_combo(SDL_Keycode key) {
    if (!arrow_combo_modifier) {
        arrow_combo_modifier = key;
        return 0;
    }
    return arrow_combo_to_numpad(arrow_combo_modifier, key);
}

static void end_arrow_combo() { arrow_combo_modifier = 0; }

// Return the input code, zero for unknown keys or -1 when an Alt sequence starts.
static int sdl_keysym_to_keycode(const SDL_Keycode sym, const SDL_Keymod mod) {
    if (sym >= SDLK_KP_1 && sym <= SDLK_KP_0) { return 0; }

    const std::string diag_mode = get_option<std::string>("DIAG_MOVE_WITH_MODIFIERS_MODE");

    if (diag_mode == "mode1") {
        if (mod & SDL_KMOD_CTRL && sdl_keycode_is_arrow(sym)) {
            return handle_arrow_combo(sym);
        } else {
            end_arrow_combo();
        }
    }

    if (diag_mode == "mode2") {
        // Shift + Cursor Arrow (diagonal clockwise)
        if (mod & SDL_KMOD_SHIFT) {
            switch (sym) {
                case SDLK_LEFT:
                    return inp_mngr.get_first_char_for_action("LEFTUP");
                case SDLK_RIGHT:
                    return inp_mngr.get_first_char_for_action("RIGHTDOWN");
                case SDLK_UP:
                    return inp_mngr.get_first_char_for_action("RIGHTUP");
                case SDLK_DOWN:
                    return inp_mngr.get_first_char_for_action("LEFTDOWN");
            }
        }
        // Ctrl + Cursor Arrow (diagonal counter-clockwise)
        if (mod & SDL_KMOD_CTRL) {
            switch (sym) {
                case SDLK_LEFT:
                    return inp_mngr.get_first_char_for_action("LEFTDOWN");
                case SDLK_RIGHT:
                    return inp_mngr.get_first_char_for_action("RIGHTUP");
                case SDLK_UP:
                    return inp_mngr.get_first_char_for_action("LEFTUP");
                case SDLK_DOWN:
                    return inp_mngr.get_first_char_for_action("RIGHTDOWN");
            }
        }
    }

    if (diag_mode == "mode3") {
        // Shift + Cursor Left/RightArrow
        if (mod & SDL_KMOD_SHIFT) {
            switch (sym) {
                case SDLK_LEFT:
                    return inp_mngr.get_first_char_for_action("LEFTUP");
                case SDLK_RIGHT:
                    return inp_mngr.get_first_char_for_action("RIGHTUP");
            }
        }
        // Ctrl + Cursor Left/Right Arrow
        if (mod & SDL_KMOD_CTRL) {
            switch (sym) {
                case SDLK_LEFT:
                    return inp_mngr.get_first_char_for_action("LEFTDOWN");
                case SDLK_RIGHT:
                    return inp_mngr.get_first_char_for_action("RIGHTDOWN");
            }
        }
    }

    if (mod & SDL_KMOD_CTRL && sym >= 'a' && sym <= 'z') {
        // ASCII ctrl codes, ^A through ^Z.
        return sym - 'a' + '\1';
    }
    switch (sym) {
        // This is special: allow entering a Unicode character with ALT+number
        case SDLK_RALT:
        case SDLK_LALT:
            begin_alt_code();
            return -1;
        // The following are simple translations:
        case SDLK_KP_ENTER:
        case SDLK_RETURN:
        case SDLK_RETURN2:
            return '\n';
        case SDLK_BACKSPACE:
        case SDLK_KP_BACKSPACE:
            return KEY_BACKSPACE;
        case SDLK_DELETE:
            return KEY_DC;
        case SDLK_ESCAPE:
            return KEY_ESCAPE;
        case SDLK_TAB:
            if (mod & SDL_KMOD_SHIFT) { return KEY_BTAB; }
            return '\t';
        case SDLK_LEFT:
            return KEY_LEFT;
        case SDLK_RIGHT:
            return KEY_RIGHT;
        case SDLK_UP:
            return KEY_UP;
        case SDLK_DOWN:
            return KEY_DOWN;
        case SDLK_PAGEUP:
            return KEY_PPAGE;
        case SDLK_PAGEDOWN:
            return KEY_NPAGE;
        case SDLK_HOME:
            return KEY_HOME;
        case SDLK_END:
            return KEY_END;
        case SDLK_F1:
            return KEY_F(1);
        case SDLK_F2:
            return KEY_F(2);
        case SDLK_F3:
            return KEY_F(3);
        case SDLK_F4:
            return KEY_F(4);
        case SDLK_F5:
            return KEY_F(5);
        case SDLK_F6:
            return KEY_F(6);
        case SDLK_F7:
            return KEY_F(7);
        case SDLK_F8:
            return KEY_F(8);
        case SDLK_F9:
            return KEY_F(9);
        case SDLK_F10:
            return KEY_F(10);
        case SDLK_F11:
            return KEY_F(11);
        case SDLK_F12:
            return KEY_F(12);
        case SDLK_F13:
            return KEY_F(13);
        case SDLK_F14:
            return KEY_F(14);
        case SDLK_F15:
            return KEY_F(15);
        // Ignore keys without a matching input code.
        // TODO: add more if you find more.
        default:
            return 0;
    }
}

bool handle_resize(int w, int h) {
    if ((w != WindowWidth) || (h != WindowHeight)) {
        WindowWidth = w;
        WindowHeight = h;
        TERMINAL_WIDTH = WindowWidth / fontwidth / scaling_factor;
        TERMINAL_HEIGHT = WindowHeight / fontheight / scaling_factor;
        reinitialize_framebuffer(true);
        game_ui::screen = text_grid(point_zero, point(TERMINAL_WIDTH, TERMINAL_HEIGHT));
        throwErrorIf(!SetupRenderTarget(), "SetupRenderTarget failed");
        game_ui::init_ui();
        ui_manager::screen_resized();
        return true;
    }
    return false;
}

void resize_term(const int cell_w, const int cell_h) {
    int w = cell_w * fontwidth * scaling_factor;
    int h = cell_h * fontheight * scaling_factor;
    SDL_SetWindowSize(window.get(), w, h);
    SDL_GetWindowSize(window.get(), &w, &h);
    handle_resize(w, h);
}

void toggle_fullscreen_window() {
    static int restore_win_w = get_option<int>("TERMINAL_X") * fontwidth * scaling_factor;
    static int restore_win_h = get_option<int>("TERMINAL_Y") * fontheight * scaling_factor;

#    if defined(__EMSCRIPTEN__)
    // The browser can also leave fullscreen independently, e.g. via Escape.
    fullscreen = browser_fullscreen();
#    endif
    if (fullscreen) {
        if (printErrorIf(!SDL_SetWindowFullscreen(window.get(), false),
                         "SDL_SetWindowFullscreen failed")) {
            return;
        }
        SDL_RestoreWindow(window.get());
        SDL_SetWindowSize(window.get(), restore_win_w, restore_win_h);
        SDL_SetWindowMinimumSize(
            window.get(), fontwidth * FULL_SCREEN_WIDTH * scaling_factor,
            fontheight * FULL_SCREEN_HEIGHT * scaling_factor);
    } else {
        restore_win_w = WindowWidth;
        restore_win_h = WindowHeight;
        SDL_SetWindowFullscreenMode(window.get(), nullptr);
        if (printErrorIf(!SDL_SetWindowFullscreen(window.get(), true),
                         "SDL_SetWindowFullscreen failed")) {
            return;
        }
    }
    int nw = 0;
    int nh = 0;
    SDL_GetWindowSize(window.get(), &nw, &nh);
    handle_resize(nw, nh);
    fullscreen = !fullscreen;
}

#    if defined(__ANDROID__)
static float finger_down_x = -1.0f;        // in pixels
static float finger_down_y = -1.0f;        // in pixels
static float finger_curr_x = -1.0f;        // in pixels
static float finger_curr_y = -1.0f;        // in pixels
static float second_finger_down_x = -1.0f; // in pixels
static float second_finger_down_y = -1.0f; // in pixels
static float second_finger_curr_x = -1.0f; // in pixels
static float second_finger_curr_y = -1.0f; // in pixels
// when did the first finger start touching the screen? 0 if not touching, otherwise the time in
// milliseconds.
static Uint64 finger_down_time = 0;
// the last time we repeated input for a finger hold, 0 if not touching, otherwise the time in
// milliseconds.
static Uint64 finger_repeat_time = 0;
// the last time a single tap was detected. used for double-tap detection.
static Uint64 last_tap_time = 0;
// when did the hardware back button start being pressed? 0 if not touching, otherwise the time in
// milliseconds.
static Uint64 ac_back_down_time = 0;
// has a second finger touched the screen while the first was touching?
static bool is_two_finger_touch = false;
// did this touch start on a quick shortcut?
static bool is_quick_shortcut_touch = false;
static bool quick_shortcuts_toggle_handled = false;
// the current finger repeat delay - will be somewhere between the min/max values depending on user
// input
Uint64 finger_repeat_delay = 500;
// should we make sure the sdl surface is visible? set to true whenever the SDL window is shown.
static bool needs_sdl_surface_visibility_refresh = true;

// Quick shortcuts container: maps the touch input context category (std::string) to a std::list of
// input_events.
using quick_shortcuts_t = std::list<input_event>;
std::map<std::string, quick_shortcuts_t> quick_shortcuts_map;

// A copy of the last known input_context from the input manager. It's important this is a copy, as
// there are times the input manager has an empty input_context (eg. when player is moving over slow
// objects) and we don't want our quick shortcuts to disappear momentarily.
input_context touch_input_context;

std::string get_quick_shortcut_name(const std::string& category) {
    if (category == "DEFAULTMODE"
        && g->check_zone(zone_type_id("NO_AUTO_PICKUP"), ::get_avatar().bub_pos())
        && get_option<bool>("ANDROID_SHORTCUT_ZONE")) {
        return "DEFAULTMODE____SHORTCUTS";
    }
    return category;
}

float android_get_display_density() {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    jclass clazz(env->GetObjectClass(activity));
    jmethodID method_id = env->GetMethodID(clazz, "getDisplayDensity", "()F");
    jfloat ans = env->CallFloatMethod(activity, method_id);
    env->DeleteLocalRef(activity);
    env->DeleteLocalRef(clazz);
    return ans;
}

// given the active quick shortcuts, returns the dimensions of each quick shortcut button.
void get_quick_shortcut_dimensions(
    quick_shortcuts_t& qsl, float& border, float& width, float& height) {
    const float shortcut_dimensions_authored_density = 3.0f; // 480p xxhdpi
    float screen_density_scale =
        android_get_display_density() / shortcut_dimensions_authored_density;
    border = std::floor(screen_density_scale * get_option<int>("ANDROID_SHORTCUT_BORDER"));
    width = std::floor(screen_density_scale * get_option<int>("ANDROID_SHORTCUT_WIDTH_MAX"));
    float min_width = std::floor(
        screen_density_scale
        * std::min(get_option<int>("ANDROID_SHORTCUT_WIDTH_MIN"),
                   get_option<int>("ANDROID_SHORTCUT_WIDTH_MAX")));
    float usable_window_width =
        WindowWidth * get_option<int>("ANDROID_SHORTCUT_SCREEN_PERCENTAGE") * 0.01f;
    if (width * qsl.size() > usable_window_width) {
        width *= usable_window_width / (width * qsl.size());
        if (width < min_width) { width = min_width; }
    }
    width = std::floor(width);
    height = std::floor(screen_density_scale * get_option<int>("ANDROID_SHORTCUT_HEIGHT"));
}

// Returns the quick shortcut (if any) under the finger's current position, or finger down position
// if down == true
input_event* get_quick_shortcut_under_finger(bool down = false) {

    if (!quick_shortcuts_enabled) { return nullptr; }

    quick_shortcuts_t& qsl =
        quick_shortcuts_map[get_quick_shortcut_name(touch_input_context.get_category())];

    float border, width, height;
    get_quick_shortcut_dimensions(qsl, border, width, height);

    float finger_y = down ? finger_down_y : finger_curr_y;
    if (finger_y < WindowHeight - height) { return nullptr; }

    int i = 0;
    bool shortcut_right = get_option<std::string>("ANDROID_SHORTCUT_POSITION") == "right";
    float finger_x = down ? finger_down_x : finger_curr_x;
    for (std::list<input_event>::iterator it = qsl.begin(); it != qsl.end(); ++it) {
        if ((i + 1) * width
            > WindowWidth * get_option<int>("ANDROID_SHORTCUT_SCREEN_PERCENTAGE") * 0.01f) {
            continue;
        }
        i++;
        if (shortcut_right) {
            if (finger_x > WindowWidth - (i * width)) { return &(*it); }
        } else {
            if (finger_x < i * width) { return &(*it); }
        }
    }

    return nullptr;
}

// when pre-populating a quick shortcut list with defaults, ignore these actions (since they're all
// handleable by native touch operations)
bool ignore_action_for_quick_shortcuts(const std::string& action) {
    return (
        action == "UP" || action == "DOWN" || action == "LEFT" || action == "RIGHT"
        || action == "LEFTUP" || action == "LEFTDOWN" || action == "RIGHTUP"
        || action == "RIGHTDOWN" || action == "QUIT" || action == "CONFIRM"
        || action == "MOVE_SINGLE_ITEM" // maps to ENTER
        || action == "MOVE_ARMOR"       // maps to ENTER
        || action == "ANY_INPUT");
}

// Adds a quick shortcut to a quick_shortcut list, setting shortcut_last_used_action_counter
// accordingly.
void add_quick_shortcut(
    quick_shortcuts_t& qsl, input_event& event, bool back,
    bool reset_shortcut_last_used_action_counter) {
    if (reset_shortcut_last_used_action_counter) {
        event.shortcut_last_used_action_counter = g->get_user_action_counter(); // only used for
                                                                                // DEFAULTMODE
    }
    if (back) {
        qsl.push_back(event);
    } else {
        qsl.push_front(event);
    }
}

// Given a quick shortcut list and a specific key, move that key to the front or back of the list.
void reorder_quick_shortcut(quick_shortcuts_t& qsl, int key, bool back) {
    for (const auto& event : qsl) {
        if (event.get_first_input() == key) {
            input_event event_copy = event;
            qsl.remove(event);
            add_quick_shortcut(qsl, event_copy, back, false);
            break;
        }
    }
}

void reorder_quick_shortcuts(quick_shortcuts_t& qsl) {
    // Do some manual reordering to make transitions between input contexts more consistent
    // Desired order of keys: < > BACKTAB TAB PPAGE NPAGE . . . . ?
    bool shortcut_right = get_option<std::string>("ANDROID_SHORTCUT_POSITION") == "right";
    if (shortcut_right) {
        reorder_quick_shortcut(qsl, KEY_PPAGE, false); // paging control
        reorder_quick_shortcut(qsl, KEY_NPAGE, false);
        reorder_quick_shortcut(qsl, KEY_BTAB, false); // secondary tabs after that
        reorder_quick_shortcut(qsl, '\t', false);
        reorder_quick_shortcut(qsl, '<', false); // tabs next
        reorder_quick_shortcut(qsl, '>', false);
        reorder_quick_shortcut(qsl, '?', false); // help at the start
    } else {
        reorder_quick_shortcut(qsl, KEY_NPAGE, false);
        reorder_quick_shortcut(qsl, KEY_PPAGE, false); // paging control
        reorder_quick_shortcut(qsl, '\t', false);
        reorder_quick_shortcut(qsl, KEY_BTAB, false); // secondary tabs after that
        reorder_quick_shortcut(qsl, '>', false);
        reorder_quick_shortcut(qsl, '<', false); // tabs next
        reorder_quick_shortcut(qsl, '?', false); // help at the start
    }
}

int choose_best_key_for_action(const std::string& action, const std::string& category) {
    const std::vector<input_event>& events = inp_mngr.get_input_for_action(action, category);
    int best_key = -1;
    for (const auto& events_event : events) {
        if (events_event.type == input_event_t::keyboard && events_event.sequence.size() == 1) {
            bool is_ascii_char =
                isprint(events_event.sequence.front()) && events_event.sequence.front() < 0xFF;
            bool is_best_ascii_char = best_key >= 0 && isprint(best_key) && best_key < 0xFF;
            if (best_key < 0 || (is_ascii_char && !is_best_ascii_char)) {
                best_key = events_event.sequence.front();
            }
        }
    }
    return best_key;
}

bool add_key_to_quick_shortcuts(int key, const std::string& category, bool back) {
    if (key > 0) {
        quick_shortcuts_t& qsl = quick_shortcuts_map[get_quick_shortcut_name(category)];
        input_event event = input_event(key, input_event_t::keyboard);
        quick_shortcuts_t::iterator it = std::find(qsl.begin(), qsl.end(), event);
        if (it != qsl.end()) { // already exists
            (*it).shortcut_last_used_action_counter = g->get_user_action_counter(); // make sure we
                                                                                    // refresh
                                                                                    // shortcut
                                                                                    // usage
        } else {
            add_quick_shortcut(
                qsl, event, back,
                true); // doesn't exist, add it to the shortcuts and refresh shortcut usage
            return true;
        }
    }
    return false;
}
bool add_best_key_for_action_to_quick_shortcuts(
    std::string action_str, const std::string& category, bool back) {
    int best_key = choose_best_key_for_action(action_str, category);
    return add_key_to_quick_shortcuts(best_key, category, back);
}

bool add_best_key_for_action_to_quick_shortcuts(
    action_id action, const std::string& category, bool back) {
    return add_best_key_for_action_to_quick_shortcuts(action_ident(action), category, back);
}

void remove_action_from_quick_shortcuts(std::string action_str, const std::string& category) {
    quick_shortcuts_t& qsl = quick_shortcuts_map[get_quick_shortcut_name(category)];
    const std::vector<input_event>& events = inp_mngr.get_input_for_action(action_str, category);
    for (const auto& event : events) { qsl.remove(event); }
}

void remove_action_from_quick_shortcuts(action_id action, const std::string& category) {
    remove_action_from_quick_shortcuts(action_ident(action), category);
}

// Returns true if an expired action was removed
bool remove_expired_actions_from_quick_shortcuts(const std::string& category) {
    int remove_turns = get_option<int>("ANDROID_SHORTCUT_REMOVE_TURNS");
    if (remove_turns <= 0) { return false; }

    // This should only ever be used on "DEFAULTMODE" category for gameplay shortcuts
    if (category != "DEFAULTMODE") { return false; }

    bool ret = false;
    quick_shortcuts_t& qsl = quick_shortcuts_map[get_quick_shortcut_name(category)];
    quick_shortcuts_t::iterator it = qsl.begin();
    while (it != qsl.end()) {
        if (g->get_user_action_counter() - (*it).shortcut_last_used_action_counter > remove_turns) {
            it = qsl.erase(it);
            ret = true;
        } else {
            ++it;
        }
    }
    return ret;
}

void remove_stale_inventory_quick_shortcuts() {
    if (get_option<bool>("ANDROID_INVENTORY_AUTOADD")) {
        quick_shortcuts_t& qsl = quick_shortcuts_map["INVENTORY"];
        quick_shortcuts_t::iterator it = qsl.begin();
        bool in_inventory;
        int key;
        bool valid;
        while (it != qsl.end()) {
            key = (*it).get_first_input();
            valid = inv_chars.valid(key);
            in_inventory = false;
            if (valid) {
                in_inventory = ::get_avatar().inv_invlet_to_position(key) != INT_MIN;
                if (!in_inventory) {
                    // We couldn't find this item in the inventory, let's check worn items
                    for (const auto& item : ::get_avatar().worn) {
                        if (item->invlet == key) {
                            in_inventory = true;
                            break;
                        }
                    }
                }
                if (!in_inventory) {
                    // We couldn't find it in worn items either, check weapon held
                    if (::get_avatar().primary_weapon().invlet == key) { in_inventory = true; }
                }
            }
            if (valid && !in_inventory) {
                it = qsl.erase(it);
            } else {
                ++it;
            }
        }
    }
}

// Draw preview of terminal size when adjusting values
void draw_terminal_size_preview() {
    bool preview_terminal_dirty =
        preview_terminal_width != get_option<int>("TERMINAL_X") * fontwidth
        || preview_terminal_height != get_option<int>("TERMINAL_Y") * fontheight;
    if (preview_terminal_dirty
        || (preview_terminal_change_time > 0
            && SDL_GetTicks() - preview_terminal_change_time < 1000)) {
        if (preview_terminal_dirty) {
            preview_terminal_width = get_option<int>("TERMINAL_X") * fontwidth;
            preview_terminal_height = get_option<int>("TERMINAL_Y") * fontheight;
            preview_terminal_change_time = SDL_GetTicks();
        }
        SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_FRect previewrect =
            get_android_render_rect(preview_terminal_width, preview_terminal_height);
        SDL_RenderRect(renderer.get(), &previewrect);
        SetRenderDrawColor(renderer, 0, 0, 0, 255);
    }
}

// Draw quick shortcuts on top of the game view
void draw_quick_shortcuts() {

    if (!quick_shortcuts_enabled || SDL_TextInputActive(::window.get())
        || (get_option<bool>("ANDROID_HIDE_HOLDS") && !is_quick_shortcut_touch
            && finger_down_time > 0
            && SDL_GetTicks() - finger_down_time >= static_cast<Uint64>(get_option<int>(
                   "ANDROID_INITIAL_DELAY")))) { // player is swipe + holding in a direction
        return;
    }

    bool shortcut_right = get_option<std::string>("ANDROID_SHORTCUT_POSITION") == "right";
    std::string& category = touch_input_context.get_category();
    bool is_default_mode = category == "DEFAULTMODE";
    quick_shortcuts_t& qsl = quick_shortcuts_map[get_quick_shortcut_name(category)];
    if (qsl.empty() || !touch_input_context.get_registered_manual_keys().empty()) {
        if (category == "DEFAULTMODE") {
            const std::string default_gameplay_shortcuts = get_option<std::string>(
                "ANDROID_SHORTCUT_DEFAULTS");
            for (const auto& c : default_gameplay_shortcuts) {
                add_key_to_quick_shortcuts(c, category, true);
            }
        } else {
            // This is an empty quick-shortcuts list, let's pre-populate it as best we can from the
            // input context

            // For manual key lists, force-clear them each time since there's no point allowing
            // custom bindings anyway
            if (!touch_input_context.get_registered_manual_keys().empty()) { qsl.clear(); }

            // First process registered actions
            std::vector<std::string>& registered_actions =
                touch_input_context.get_registered_actions();
            for (std::vector<std::string>::iterator it = registered_actions.begin();
                 it != registered_actions.end(); ++it) {
                std::string& action = *it;
                if (ignore_action_for_quick_shortcuts(action)) { continue; }

                add_best_key_for_action_to_quick_shortcuts(action, category, !shortcut_right);
            }

            // Then process manual keys
            std::vector<input_context::manual_key>& registered_manual_keys =
                touch_input_context.get_registered_manual_keys();
            for (const auto& manual_key : registered_manual_keys) {
                input_event event(manual_key.key, input_event_t::keyboard);
                add_quick_shortcut(qsl, event, !shortcut_right, true);
            }
        }
    }

    // Only reorder quick shortcuts for non-gameplay lists that are likely to have navigational menu
    // stuff
    if (!is_default_mode) { reorder_quick_shortcuts(qsl); }

    float border, width, height;
    get_quick_shortcut_dimensions(qsl, border, width, height);
    input_event* hovered_quick_shortcut = get_quick_shortcut_under_finger();
    SDL_FRect rect;
    bool hovered, show_hint;
    int i = 0;
    for (std::list<input_event>::iterator it = qsl.begin(); it != qsl.end(); ++it) {
        if ((i + 1) * width
            > WindowWidth * get_option<int>("ANDROID_SHORTCUT_SCREEN_PERCENTAGE") * 0.01f) {
            continue;
        }
        input_event& event = *it;
        std::string text = event.text;
        int key = event.get_first_input();
        float default_text_scale = std::floor(0.75f * (height / font->height)); // default for
                                                                                // single character
                                                                                // strings
        float text_scale = default_text_scale;
        if (text.empty() || text == " ") {
            text = inp_mngr.get_keyname(key, event.type);
            text_scale = std::min(text_scale, 0.75f * (width / (font->width * utf8_width(text))));
        }
        hovered = is_quick_shortcut_touch && hovered_quick_shortcut == &event;
        show_hint =
            hovered
            && SDL_GetTicks() - finger_down_time
                   > static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"));
        std::string hint_text;
        if (show_hint) {
            if (touch_input_context.get_category() == "INVENTORY" && inv_chars.valid(key)) {
                // Special case for inventory items - show the inventory item name as help text
                hint_text =
                    ::get_avatar()
                        .inv_find_item(::get_avatar().inv_invlet_to_position(key))
                        .display_name();
                if (hint_text == "none") {
                    // We couldn't find this item in the inventory, let's check worn items
                    for (const auto& item : ::get_avatar().worn) {
                        if (item->invlet == key) {
                            hint_text = item->display_name();
                            break;
                        }
                    }
                }
                if (hint_text == "none") {
                    // We couldn't find it in worn items either, must be weapon held
                    if (::get_avatar().primary_weapon().invlet == key) {
                        hint_text = ::get_avatar().primary_weapon().display_name();
                    }
                }
            } else {
                // All other screens - try and show the action name, either from registered actions
                // or manually registered keys
                hint_text = touch_input_context.get_action_name(
                    touch_input_context.input_to_action(event));
                if (hint_text == "ERROR") {
                    hint_text = touch_input_context.get_action_name_for_manual_key(key);
                }
            }
            if (hint_text == "ERROR" || hint_text == "none" || hint_text.empty()) {
                show_hint = false;
            }
        }
        if (shortcut_right) {
            rect = {WindowWidth - ((i + 1) * width + border), (WindowHeight - height),
                    (width - border * 2), (height)};
        } else {
            rect = {(i * width + border), (WindowHeight - height), (width - border * 2), (height)};
        }
        if (hovered) {
            SetRenderDrawColor(renderer, 0, 0, 0, 255);
        } else {
            SetRenderDrawColor(
                renderer, 0, 0, 0, get_option<int>("ANDROID_SHORTCUT_OPACITY_BG") * 0.01f * 255.0f);
        }
        SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        RenderFillRect(renderer, &rect);
        if (hovered) {
            // draw a second button hovering above the first one
            if (shortcut_right) {
                rect = {WindowWidth - ((i + 1) * width + border), (WindowHeight - height * 2.2f),
                        (width - border * 2), (height)};
            } else {
                rect = {(i * width + border), (WindowHeight - height * 2.2f), (width - border * 2),
                        (height)};
            }
            SetRenderDrawColor(renderer, 0, 0, 196, 255);
            RenderFillRect(renderer, &rect);

            if (show_hint) {
                // draw a backdrop for the hint text
                rect = {0, ((WindowHeight - height) * 0.5f), static_cast<float>(WindowWidth),
                        (height)};
                SetRenderDrawColor(
                    renderer, 0, 0, 0,
                    get_option<int>("ANDROID_SHORTCUT_OPACITY_BG") * 0.01f * 255.0f);
                RenderFillRect(renderer, &rect);
            }
        }
        SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetRenderScale(renderer.get(), text_scale, text_scale);
        int text_x, text_y;
        if (shortcut_right) {
            text_x =
                (WindowWidth - (i + 0.5f) * width
                 - (font->width * utf8_width(text)) * text_scale * 0.5f)
                / text_scale;
        } else {
            text_x = ((i + 0.5f) * width - (font->width * utf8_width(text)) * text_scale * 0.5f)
                   / text_scale;
        }
        // TODO use draw_string instead
        text_y = (WindowHeight - (height + font->height * text_scale) * 0.5f) / text_scale;
        font->OutputChar(renderer, geometry, text, point(text_x + 1, text_y + 1), 0,
                         get_option<int>("ANDROID_SHORTCUT_OPACITY_SHADOW") * 0.01f);
        font->OutputChar(
            renderer, geometry, text, point(text_x, text_y),
            get_option<int>("ANDROID_SHORTCUT_COLOR"),
            get_option<int>("ANDROID_SHORTCUT_OPACITY_FG") * 0.01f);
        if (hovered) {
            // draw a second button hovering above the first one
            font->OutputChar(
                renderer, geometry, text, point(text_x, text_y - (height * 1.2f / text_scale)),
                get_option<int>("ANDROID_SHORTCUT_COLOR"));
            if (show_hint) {
                // draw hint text
                text_scale = default_text_scale;
                hint_text = text + " " + hint_text;
                hint_text = remove_color_tags(hint_text);
                const float safe_margin = 0.9f;
                int hint_length = utf8_width(hint_text);
                if (WindowWidth * safe_margin < font->width * text_scale * hint_length) {
                    text_scale *=
                        (WindowWidth * safe_margin)
                        / (font->width * text_scale * hint_length); // scale to fit comfortably
                }
                SDL_SetRenderScale(renderer.get(), text_scale, text_scale);
                text_x =
                    (WindowWidth - ((font->width * hint_length) * text_scale)) * 0.5f / text_scale;
                text_y = (WindowHeight - font->height * text_scale) * 0.5f / text_scale;
                font->OutputChar(renderer, geometry, hint_text, point(text_x + 1, text_y + 1), 0,
                                 get_option<int>("ANDROID_SHORTCUT_OPACITY_SHADOW") * 0.01f);
                font->OutputChar(
                    renderer, geometry, hint_text, point(text_x, text_y),
                    get_option<int>("ANDROID_SHORTCUT_COLOR"),
                    get_option<int>("ANDROID_SHORTCUT_OPACITY_FG") * 0.01f);
            }
        }
        SDL_SetRenderScale(renderer.get(), 1.0f, 1.0f);
        i++;
        if ((i + 1) * width > WindowWidth) { break; }
    }
}

void draw_virtual_joystick() {

    // Bail out if we don't need to draw the joystick
    if (!get_option<bool>("ANDROID_SHOW_VIRTUAL_JOYSTICK") || finger_down_time <= 0
        || SDL_GetTicks() - finger_down_time
               <= static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"))
        || is_quick_shortcut_touch || is_two_finger_touch) {
        return;
    }

    SDL_SetTextureAlphaMod(
        touch_joystick.get(), get_option<int>("ANDROID_VIRTUAL_JOYSTICK_OPACITY") * 0.01f * 255.0f);

    float longest_window_edge = std::max(WindowWidth, WindowHeight);

    SDL_FRect dstrect;

    // Draw deadzone range
    dstrect.w = dstrect.h = (get_option<float>("ANDROID_DEADZONE_RANGE")) * longest_window_edge * 2;
    dstrect.x = finger_down_x - dstrect.w / 2;
    dstrect.y = finger_down_y - dstrect.h / 2;
    RenderCopy(renderer, touch_joystick, nullptr, &dstrect);

    // Draw repeat delay range
    dstrect.w = dstrect.h =
        (get_option<float>("ANDROID_DEADZONE_RANGE")
         + get_option<float>("ANDROID_REPEAT_DELAY_RANGE"))
        * longest_window_edge * 2;
    dstrect.x = finger_down_x - dstrect.w / 2;
    dstrect.y = finger_down_y - dstrect.h / 2;
    RenderCopy(renderer, touch_joystick, nullptr, &dstrect);

    // Draw current touch position (50% size of repeat delay range)
    dstrect.w = dstrect.h = dstrect.w / 2;
    dstrect.x = finger_down_x + (finger_curr_x - finger_down_x) / 2 - dstrect.w / 2;
    dstrect.y = finger_down_y + (finger_curr_y - finger_down_y) / 2 - dstrect.h / 2;
    RenderCopy(renderer, touch_joystick, nullptr, &dstrect);
}

float clmp(float value, float low, float high) {
    return (value < low) ? low : ((value > high) ? high : value);
}
float lerp(float t, float a, float b) { return (1.0f - t) * a + t * b; }

void update_finger_repeat_delay() {
    float delta_x = finger_curr_x - finger_down_x;
    float delta_y = finger_curr_y - finger_down_y;
    float dist = std::sqrt(delta_x * delta_x + delta_y * delta_y);
    float longest_window_edge = std::max(WindowWidth, WindowHeight);
    float t = clmp(
        (dist - (get_option<float>("ANDROID_DEADZONE_RANGE") * longest_window_edge))
            / std::
                max(0.01f, (get_option<float>("ANDROID_REPEAT_DELAY_RANGE")) * longest_window_edge),
        0.0f, 1.0f);
    finger_repeat_delay = lerp(
        std::pow(t, get_option<float>("ANDROID_SENSITIVITY_POWER")),
        static_cast<Uint64>(
            std::max(get_option<int>("ANDROID_REPEAT_DELAY_MIN"),
                     get_option<int>("ANDROID_REPEAT_DELAY_MAX"))),
        static_cast<Uint64>(
            std::min(get_option<int>("ANDROID_REPEAT_DELAY_MIN"),
                     get_option<int>("ANDROID_REPEAT_DELAY_MAX"))));
}

// TODO: Is there a better way to detect when string entry is allowed?
// ANY_INPUT seems close but is abused by code everywhere.
// Had a look through and think I've got all the cases but can't be 100% sure.
bool is_string_input(input_context& ctx) {
    std::string& category = ctx.get_category();
    return category == "STRING_INPUT" || category == "HELP_KEYBINDINGS"
        || category == "NEW_CHAR_DESCRIPTION" || category == "WORLDGEN_CONFIRM_DIALOG";
}

int get_key_event_from_string(const std::string& str) {
    if (!str.empty()) { return str[0]; }
    return -1;
}
// This function is triggered on finger up events, OR by a repeating timer for touch hold events.
void handle_finger_input(Uint64 ticks) {

    float delta_x = finger_curr_x - finger_down_x;
    float delta_y = finger_curr_y - finger_down_y;
    float dist = std::sqrt(delta_x * delta_x + delta_y * delta_y); // in pixel space
    bool handle_diagonals = touch_input_context.is_action_registered("LEFTUP");
    bool is_default_mode = touch_input_context.get_category() == "DEFAULTMODE";
    if (dist
        > (get_option<float>("ANDROID_DEADZONE_RANGE") * std::max(WindowWidth, WindowHeight))) {
        if (!handle_diagonals) {
            if (delta_x >= 0 && delta_y >= 0) {
                last_input =
                    input_event(delta_x > delta_y ? KEY_RIGHT : KEY_DOWN, input_event_t::keyboard);
            } else if (delta_x < 0 && delta_y >= 0) {
                last_input =
                    input_event(-delta_x > delta_y ? KEY_LEFT : KEY_DOWN, input_event_t::keyboard);
            } else if (delta_x >= 0 && delta_y < 0) {
                last_input =
                    input_event(delta_x > -delta_y ? KEY_RIGHT : KEY_UP, input_event_t::keyboard);
            } else if (delta_x < 0 && delta_y < 0) {
                last_input =
                    input_event(-delta_x > -delta_y ? KEY_LEFT : KEY_UP, input_event_t::keyboard);
            }
        } else {
            if (delta_x > 0) {
                if (std::abs(delta_y) < delta_x * 0.5f) {
                    // swipe right
                    last_input = input_event(KEY_RIGHT, input_event_t::keyboard);
                } else if (std::abs(delta_y) < delta_x * 2.0f) {
                    if (delta_y < 0) {
                        // swipe up-right
                        last_input = input_event(JOY_RIGHTUP, input_event_t::gamepad);
                    } else {
                        // swipe down-right
                        last_input = input_event(JOY_RIGHTDOWN, input_event_t::gamepad);
                    }
                } else {
                    if (delta_y < 0) {
                        // swipe up
                        last_input = input_event(KEY_UP, input_event_t::keyboard);
                    } else {
                        // swipe down
                        last_input = input_event(KEY_DOWN, input_event_t::keyboard);
                    }
                }
            } else {
                if (std::abs(delta_y) < -delta_x * 0.5f) {
                    // swipe left
                    last_input = input_event(KEY_LEFT, input_event_t::keyboard);
                } else if (std::abs(delta_y) < -delta_x * 2.0f) {
                    if (delta_y < 0) {
                        // swipe up-left
                        last_input = input_event(JOY_LEFTUP, input_event_t::gamepad);

                    } else {
                        // swipe down-left
                        last_input = input_event(JOY_LEFTDOWN, input_event_t::gamepad);
                    }
                } else {
                    if (delta_y < 0) {
                        // swipe up
                        last_input = input_event(KEY_UP, input_event_t::keyboard);
                    } else {
                        // swipe down
                        last_input = input_event(KEY_DOWN, input_event_t::keyboard);
                    }
                }
            }
        }
    } else {
        if (ticks - finger_down_time
            >= static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"))) {
            // Single tap (repeat) - held, so always treat this as a tap
            // We only allow repeats for waiting, not confirming in menus as that's a bit silly
            if (is_default_mode) {
                last_input = input_event(
                    get_key_event_from_string(get_option<std::string>("ANDROID_TAP_KEY")),
                    input_event_t::keyboard);
            }
        } else {
            if (last_tap_time > 0
                && ticks - last_tap_time
                       < static_cast<Uint64>(get_option<int>("ANDROID_INITIAL_DELAY"))) {
                // Double tap
                last_input =
                    input_event(is_default_mode ? KEY_ESCAPE : KEY_ESCAPE, input_event_t::keyboard);
                last_tap_time = 0;
            } else {
                // First tap detected, waiting to decide whether it's a single or a double tap input
                last_tap_time = ticks;
            }
        }
    }
}

bool android_is_hardware_keyboard_available() {
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    jclass clazz(env->GetObjectClass(activity));
    jmethodID method_id = env->GetMethodID(clazz, "isHardwareKeyboardAvailable", "()Z");
    jboolean ans = env->CallBooleanMethod(activity, method_id);
    env->DeleteLocalRef(activity);
    env->DeleteLocalRef(clazz);
    return ans;
}

void android_vibrate() {
    int vibration_ms = get_option<int>("ANDROID_VIBRATION");
    if (vibration_ms > 0 && !android_is_hardware_keyboard_available()) {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
        jclass clazz(env->GetObjectClass(activity));
        jmethodID method_id = env->GetMethodID(clazz, "vibrate", "(I)V");
        env->CallVoidMethod(activity, method_id, vibration_ms);
        env->DeleteLocalRef(activity);
        env->DeleteLocalRef(clazz);
    }
}
#    endif

// Check for any window messages (keypress, paint, mousemove, etc)
static void CheckMessages() {
    SDL_Event ev;
    bool quit = false;
    bool text_refresh = false;
    bool is_repeat = false;
    if (HandleDPad()) { return; }

#    if defined(__ANDROID__)
    if (visible_display_frame_dirty) {
        needupdate = true;
        visible_display_frame_dirty = false;
    }

    Uint64 ticks = SDL_GetTicks();

    // Force text input mode if hardware keyboard is available.
    if (android_is_hardware_keyboard_available() && !SDL_TextInputActive(::window.get())) {
        SDL_StartTextInput(::window.get());
    }

    // Make sure the SDL surface view is visible, otherwise the "Z" loading screen is visible.
    if (needs_sdl_surface_visibility_refresh) {
        needs_sdl_surface_visibility_refresh = false;

        // Call Java show_sdl_surface()
        JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
        jclass clazz(env->GetObjectClass(activity));
        jmethodID method_id = env->GetMethodID(clazz, "show_sdl_surface", "()V");
        env->CallVoidMethod(activity, method_id);
        env->DeleteLocalRef(activity);
        env->DeleteLocalRef(clazz);
    }

    // Copy the current input context
    if (!input_context::input_context_stack.empty()) {
        input_context* new_input_context = *--input_context::input_context_stack.end();
        if (new_input_context && *new_input_context != touch_input_context) {

            // If we were in an allow_text_entry input context, and text input is still active, and
            // we're auto-managing keyboard, hide it.
            if (touch_input_context.allow_text_entry && !new_input_context->allow_text_entry
                && !is_string_input(*new_input_context) && SDL_TextInputActive(::window.get())
                && get_option<bool>("ANDROID_AUTO_KEYBOARD")) {
                SDL_StopTextInput(::window.get());
            }

            touch_input_context = *new_input_context;
            needupdate = true;
        }
    }

    bool is_default_mode = touch_input_context.get_category() == "DEFAULTMODE";
    quick_shortcuts_t& qsl =
        quick_shortcuts_map[get_quick_shortcut_name(touch_input_context.get_category())];

    // Don't do this logic if we already need an update, otherwise we're likely to overload the game
    // with too much input on hold repeat events
    if (!needupdate) {

        // Check action weightings and auto-add any immediate-surrounding actions as quick shortcuts
        // This code is based heavily off action.cpp handle_action_menu() which puts common
        // shortcuts at the top
        if (is_default_mode && get_option<bool>("ANDROID_SHORTCUT_AUTOADD")) {
            static int last_moves_since_last_save = -1;
            if (last_moves_since_last_save != g->get_moves_since_last_save()) {
                last_moves_since_last_save = g->get_moves_since_last_save();

                // Actions to add
                std::set<action_id> actions;

                // Actions to remove - we only want to remove things that we're 100% sure won't be
                // useful to players otherwise
                std::set<action_id> actions_remove;

                // Check if we're in a potential combat situation, if so, sort a few actions to the
                // top.
                if (!::get_avatar().get_hostile_creatures(g_max_view_distance).empty()) {
                    // Only prioritize movement options if we're not driving.
                    if (!::get_avatar().controlling_vehicle) { actions.insert(ACTION_CYCLE_MOVE); }
                    // Only prioritize fire weapon options if we're wielding a ranged weapon.
                    if (::get_avatar().primary_weapon().is_gun()
                        || ::get_avatar().primary_weapon().has_flag(
                            STATIC(flag_id("REACH_ATTACK")))) {
                        actions.insert(ACTION_FIRE);
                    }
                }

                // If we're already running, make it simple to toggle running to off.
                if (::get_avatar().movement_mode_is(CMM_RUN)) { actions.insert(ACTION_TOGGLE_RUN); }
                // If we're already crouching, make it simple to toggle crouching to off.
                if (::get_avatar().movement_mode_is(CMM_CROUCH)) {
                    actions.insert(ACTION_TOGGLE_CROUCH);
                }
                // If we're already prone, make it simple to toggle prone to off.
                if (::get_avatar().movement_mode_is(CMM_PRONE)) {
                    actions.insert(ACTION_TOGGLE_PRONE);
                }

                // We're not already running or in combat, so remove cycle walk/run
                if (std::find(actions.begin(), actions.end(), ACTION_CYCLE_MOVE) == actions.end()) {
                    actions_remove.insert(ACTION_CYCLE_MOVE);
                }

                map& here = get_map();
                // Check if we can perform one of our actions on nearby terrain. If so,
                // display that action at the top of the list.
                for (int dx = -1; dx <= 1; dx++) {
                    for (int dy = -1; dy <= 1; dy++) {
                        int x = ::get_avatar().bub_pos().x() + dx;
                        int y = ::get_avatar().bub_pos().y() + dy;
                        int z = ::get_avatar().bub_pos().z();
                        const tripoint_bub_ms pos(x, y, z);

                        // Check if we're near a vehicle, if so, vehicle controls should be top.
                        {
                            const optional_vpart_position vp = here.veh_at(pos);
                            vehicle* const veh = veh_pointer_or_null(vp);
                            if (veh) {
                                const int veh_part = vp ? vp->part_index() : -1;
                                if (veh->part_with_feature(veh_part, "CONTROLS", true) >= 0) {
                                    actions.insert(ACTION_CONTROL_VEHICLE);
                                }
                                const int openablepart =
                                    veh->part_with_feature(veh_part, "OPENABLE", true);
                                if (openablepart >= 0 && veh->is_open(openablepart)
                                    && (dx != 0 || dy != 0)) { // an open door adjacent to us
                                    actions.insert(ACTION_CLOSE);
                                }
                                const int curtainpart =
                                    veh->part_with_feature(veh_part, "CURTAIN", true);
                                if (curtainpart >= 0 && veh->is_open(curtainpart)
                                    && (dx != 0 || dy != 0)) {
                                    actions.insert(ACTION_CLOSE);
                                }
                                const int cargopart =
                                    veh->part_with_feature(veh_part, "CARGO", true);
                                if (cargopart >= 0 && (!veh->get_items(cargopart).empty())) {
                                    actions.insert(ACTION_PICKUP);
                                }
                                if (::get_avatar().controlling_vehicle
                                    && veh->has_sufficient_lift()) {
                                    actions.insert(ACTION_MOVE_UP);
                                    actions.insert(ACTION_MOVE_DOWN);
                                }
                            }
                        }

                        if (dx != 0 || dy != 0) {
                            // Check for actions that work on nearby tiles
                            // if( can_interact_at( ACTION_OPEN, pos ) ) {
                            // don't bother with open since user can just walk into target
                            //}
                            if (can_interact_at(ACTION_CLOSE, pos)) {
                                actions.insert(ACTION_CLOSE);
                            }
                            if (can_interact_at(ACTION_EXAMINE, pos)) {
                                actions.insert(ACTION_EXAMINE);
                            }
                        } else {
                            // Check for actions that work on own tile only
                            if (can_interact_at(ACTION_BUTCHER, pos)) {
                                actions.insert(ACTION_BUTCHER);
                            } else {
                                actions_remove.insert(ACTION_BUTCHER);
                            }

                            if (can_interact_at(ACTION_MOVE_UP, pos)) {
                                actions.insert(ACTION_MOVE_UP);
                            } else {
                                actions_remove.insert(ACTION_MOVE_UP);
                            }

                            if (can_interact_at(ACTION_MOVE_DOWN, pos)) {
                                actions.insert(ACTION_MOVE_DOWN);
                            } else {
                                actions_remove.insert(ACTION_MOVE_DOWN);
                            }
                        }

                        // Check for actions that work on nearby tiles and own tile
                        if (can_interact_at(ACTION_PICKUP, pos)) { actions.insert(ACTION_PICKUP); }
                    }
                }

                // We're not near a vehicle, so remove control vehicle
                if (std::find(actions.begin(), actions.end(), ACTION_CONTROL_VEHICLE)
                    == actions.end()) {
                    actions_remove.insert(ACTION_CONTROL_VEHICLE);
                }

                // We're not able to close anything nearby, so remove it
                if (std::find(actions.begin(), actions.end(), ACTION_CLOSE) == actions.end()) {
                    actions_remove.insert(ACTION_CLOSE);
                }

                // We're not able to examine anything nearby, so remove it
                if (std::find(actions.begin(), actions.end(), ACTION_EXAMINE) == actions.end()) {
                    actions_remove.insert(ACTION_EXAMINE);
                }

                // We're not able to pickup anything nearby, so remove it
                if (std::find(actions.begin(), actions.end(), ACTION_PICKUP) == actions.end()) {
                    actions_remove.insert(ACTION_PICKUP);
                }

                // Check if we can't move because of safe mode - if so, add ability to ignore
                if (g && !g->check_safe_mode_allowed(false)) {
                    actions.insert(ACTION_IGNORE_ENEMY);
                    actions.insert(ACTION_TOGGLE_SAFEMODE);
                } else {
                    actions_remove.insert(ACTION_IGNORE_ENEMY);
                    actions_remove.insert(ACTION_TOGGLE_SAFEMODE);
                }

                // Check if we're significantly hungry or thirsty - if so, add eat
                if (::get_avatar().max_stored_kcal() - ::get_avatar().get_stored_kcal() > 1000
                    || ::get_avatar().get_thirst() > thirst_levels::thirsty) {
                    actions.insert(ACTION_EAT);
                }

                // Check if we're dead tired - if so, add sleep
                if (::get_avatar().get_effective_fatigue() >= fatigue_levels::dead_tired) {
                    actions.insert(ACTION_SLEEP);
                }

                for (const auto& action : actions) {
                    if (add_best_key_for_action_to_quick_shortcuts(
                            action, touch_input_context.get_category(),
                            !get_option<bool>("ANDROID_SHORTCUT_AUTOADD_FRONT"))) {
                        needupdate = true;
                    }
                }

                size_t old_size = qsl.size();
                for (const auto& action_remove : actions_remove) {
                    remove_action_from_quick_shortcuts(
                        action_remove, touch_input_context.get_category());
                }
                if (qsl.size() != old_size) { needupdate = true; }
            }
        }

        if (remove_expired_actions_from_quick_shortcuts(touch_input_context.get_category())) {
            needupdate = true;
        }

        // Toggle quick shortcuts on/off
        if (ac_back_down_time > 0
            && ticks - ac_back_down_time
                   > static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"))) {
            if (!quick_shortcuts_toggle_handled) {
                quick_shortcuts_enabled = !quick_shortcuts_enabled;
                quick_shortcuts_toggle_handled = true;
                refresh_display();

                // Display an Android toast message
                {
                    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
                    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
                    jclass clazz(env->GetObjectClass(activity));
                    jstring toast_message = env->NewStringUTF(
                        quick_shortcuts_enabled ? "Shortcuts visible" : "Shortcuts hidden");
                    jmethodID method_id = env->GetMethodID(clazz, "toast", "(Ljava/lang/String;)V");
                    env->CallVoidMethod(activity, method_id, toast_message);
                    env->DeleteLocalRef(activity);
                    env->DeleteLocalRef(clazz);
                }
            }
        }

        // Handle repeating inputs from touch + holds
        if (!is_quick_shortcut_touch && !is_two_finger_touch && finger_down_time > 0
            && ticks - finger_down_time
                   > static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"))) {
            if (ticks - finger_repeat_time > finger_repeat_delay) {
                handle_finger_input(ticks);
                finger_repeat_time = ticks;
                // Prevent repeating inputs on the next call to this function if there is a fingerup
                // event
                while (SDL_PollEvent(&ev)) {
                    if (ev.type == SDL_EVENT_FINGER_UP) {
                        second_finger_down_x = second_finger_curr_x = finger_down_x =
                            finger_curr_x = -1.0f;
                        second_finger_down_y = second_finger_curr_y = finger_down_y =
                            finger_curr_y = -1.0f;
                        is_two_finger_touch = false;
                        finger_down_time = 0;
                        finger_repeat_time = 0;
                        // let the next call decide if needupdate should be true
                        break;
                    }
                }
                return;
            }
        }

        // If we received a first tap and not another one within a certain period, this was a single
        // tap, so trigger the input event
        if (!is_quick_shortcut_touch && !is_two_finger_touch && last_tap_time > 0
            && ticks - last_tap_time
                   >= static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"))) {
            // Single tap
            last_tap_time = ticks;
            last_input = input_event(
                is_default_mode
                    ? get_key_event_from_string(get_option<std::string>("ANDROID_TAP_KEY"))
                    : '\n',
                input_event_t::keyboard);
            last_tap_time = 0;
            return;
        }

        // ensure hint text pops up even if player doesn't move finger to trigger a FINGERMOTION
        // event
        if (is_quick_shortcut_touch && finger_down_time > 0
            && ticks - finger_down_time
                   > static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"))) {
            needupdate = true;
        }
    }
#    endif

    last_input = input_event();

    std::optional<point> resize_dims;
    bool render_target_reset = false;

    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
#    if defined(__ANDROID__)
            // SDL will send a focus lost event whenever the app loses focus (eg. lock screen,
            // switch app focus etc.) If we detect it and the game seems in a saveable state, try
            // and do a quicksave. This is a bit dodgy as the player could be ANYWHERE doing
            // ANYTHING (a sub-menu, interacting with an NPC/computer etc.) but it seems to work so
            // far, and the alternative is the player losing their progress as the app is likely to
            // be destroyed pretty quickly when it goes out of focus due to memory usage.
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                if (world_generator && world_generator->active_world && g && g->uquit == QUIT_NO
                    && get_option<bool>("ANDROID_QUICKSAVE") && !std::uncaught_exceptions()) {
                    g->quicksave();
                }
                break;
            // SDL sends a pixel size changed event whenever the screen rotates orientation
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                WindowWidth = ev.window.data1;
                WindowHeight = ev.window.data2;
                SDL_Delay(500);
                SDL_GetWindowSurface(window.get());
                refresh_display();
                needupdate = true;
                break;
#    endif
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_MINIMIZED:
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                break;
            case SDL_EVENT_WINDOW_EXPOSED:
                needupdate = true;
                break;
            case SDL_EVENT_WINDOW_RESTORED:
#    if defined(__ANDROID__)
                needs_sdl_surface_visibility_refresh = true;
                if (android_is_hardware_keyboard_available()) {
                    SDL_StopTextInput(::window.get());
                    SDL_StartTextInput(::window.get());
                }
#    endif
                break;
            case SDL_EVENT_WINDOW_RESIZED:
                resize_dims = point(ev.window.data1, ev.window.data2);
                break;
            case SDL_EVENT_RENDER_TARGETS_RESET:
                render_target_reset = true;
                break;
            case SDL_EVENT_KEY_DOWN: {
#    if defined(__ANDROID__)
                // Toggle virtual keyboard with Android back button. For some reason I get double
                // inputs, so ignore everything once it's already down.
                if (ev.key.key == SDLK_AC_BACK && ac_back_down_time == 0) {
                    ac_back_down_time = ticks;
                    quick_shortcuts_toggle_handled = false;
                }
#    endif
                is_repeat = ev.key.repeat;
                // hide mouse cursor on keyboard input
                if (get_option<std::string>("HIDE_CURSOR") != "show" && SDL_CursorVisible()) {
                    SDL_HideCursor();
                }
                const int lc = sdl_keysym_to_keycode(ev.key.key, ev.key.mod);
                if (lc <= 0) {
                    if (ev.key.key >= SDLK_KP_1 && ev.key.key <= SDLK_KP_0) {
                        last_input =
                            input_event(ev.key.key - SDLK_KP_1 + NUMPAD_1, input_event_t::keyboard);
                    } else {
                        // an unrecognized key.
                        break;
                    }
                } else if (add_alt_code(lc)) {
                    // key was handled
                } else {
                    last_input = input_event(lc, input_event_t::keyboard);
#    if defined(__ANDROID__)
                    if (!android_is_hardware_keyboard_available()) {
                        if (!is_string_input(touch_input_context)
                            && !touch_input_context.allow_text_entry) {
                            if (get_option<bool>("ANDROID_AUTO_KEYBOARD")) {
                                SDL_StopTextInput(::window.get());
                            }

                            // add a quick shortcut
                            if (!last_input.text.empty()
                                || !inp_mngr.get_keyname(lc, input_event_t::keyboard).empty()) {
                                qsl.remove(last_input);
                                add_quick_shortcut(qsl, last_input, false, true);
                                refresh_display();
                            }
                        } else if (lc == '\n' || lc == KEY_ESCAPE) {
                            if (get_option<bool>("ANDROID_AUTO_KEYBOARD")) {
                                SDL_StopTextInput(::window.get());
                            }
                        }
                    }
#    endif
                }
            } break;
            case SDL_EVENT_KEY_UP: {
#    if defined(__ANDROID__)
                // Toggle virtual keyboard with Android back button
                if (ev.key.key == SDLK_AC_BACK) {
                    if (ticks - ac_back_down_time
                        <= static_cast<uint32_t>(get_option<int>("ANDROID_INITIAL_DELAY"))) {
                        if (SDL_TextInputActive(::window.get())) {
                            SDL_StopTextInput(::window.get());
                        } else {
                            SDL_StartTextInput(::window.get());
                        }
                    }
                    ac_back_down_time = 0;
                }
#    endif
                is_repeat = ev.key.repeat;
                if (ev.key.key == SDLK_LALT || ev.key.key == SDLK_RALT) {
                    int code = end_alt_code();
                    if (code) {
                        last_input = input_event(code, input_event_t::keyboard);
                        last_input.text = utf32_to_utf8(code);
                    }
                }
            } break;
            case SDL_EVENT_TEXT_INPUT:
                if (!add_alt_code(*ev.text.text)) {
                    if (strlen(ev.text.text) > 0) {
                        const unsigned lc = UTF8_getch(ev.text.text);
                        last_input = input_event(lc, input_event_t::keyboard);
#    if defined(SDL_PLATFORM_ANDROID)
                        if (!android_is_hardware_keyboard_available()) {
                            if (!is_string_input(touch_input_context)
                                && !touch_input_context.allow_text_entry) {
                                if (get_option<bool>("ANDROID_AUTO_KEYBOARD")) {
                                    SDL_StopTextInput(::window.get());
                                }

                                quick_shortcuts_t& qsl = quick_shortcuts_map
                                    [get_quick_shortcut_name(touch_input_context.get_category())];
                                qsl.remove(last_input);
                                add_quick_shortcut(qsl, last_input, false, true);
                                refresh_display();
                            } else if (lc == '\n' || lc == KEY_ESCAPE) {
                                if (get_option<bool>("ANDROID_AUTO_KEYBOARD")) {
                                    SDL_StopTextInput(::window.get());
                                }
                            }
                        }
#    endif
                    } else {
                        // no key pressed in this event
                        last_input = input_event();
                        last_input.type = input_event_t::keyboard;
                    }
                    last_input.text = ev.text.text;
                    text_refresh = true;
                }
                break;
            case SDL_EVENT_TEXT_EDITING: {
                if (strlen(ev.edit.text) > 0) {
                    const unsigned lc = UTF8_getch(ev.edit.text);
                    last_input = input_event(lc, input_event_t::keyboard);
                } else {
                    // no key pressed in this event
                    last_input = input_event();
                    last_input.type = input_event_t::keyboard;
                }
                last_input.edit = ev.edit.text;
                last_input.edit_refresh = true;
                text_refresh = true;
            } break;
            case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
                last_input = input_event(ev.jbutton.button, input_event_t::keyboard);
                break;
            case SDL_EVENT_JOYSTICK_AXIS_MOTION:
                // on gamepads, the axes are the analog sticks
                // TODO: somehow get the "digipad" values from the axes
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (get_option<std::string>("HIDE_CURSOR") == "show"
                    || get_option<std::string>("HIDE_CURSOR") == "hidekb") {
                    if (!SDL_CursorVisible()) { SDL_ShowCursor(); }

                    // Only monitor motion when cursor is visible
                    last_input = input_event(MOUSE_MOVE, input_event_t::mouse);
                }
                break;

            case SDL_EVENT_MOUSE_BUTTON_UP:
                switch (ev.button.button) {
                    case SDL_BUTTON_LEFT:
                        last_input = input_event(MOUSE_BUTTON_LEFT, input_event_t::mouse);
                        break;
                    case SDL_BUTTON_RIGHT:
                        last_input = input_event(MOUSE_BUTTON_RIGHT, input_event_t::mouse);
                        break;
                }
                break;

            case SDL_EVENT_MOUSE_WHEEL:
                if (ev.wheel.y > 0) {
                    last_input = input_event(SCROLLWHEEL_UP, input_event_t::mouse);
                } else if (ev.wheel.y < 0) {
                    last_input = input_event(SCROLLWHEEL_DOWN, input_event_t::mouse);
                }
                break;

#    if defined(__ANDROID__)
            case SDL_EVENT_FINGER_MOTION:
                if (ev.tfinger.fingerID == 1) {
                    if (!is_quick_shortcut_touch) { update_finger_repeat_delay(); }
                    needupdate = true; // ensure virtual joystick and quick shortcuts redraw as we
                                       // interact
                    finger_curr_x = ev.tfinger.x * WindowWidth;
                    finger_curr_y = ev.tfinger.y * WindowHeight;

                    if (get_option<bool>("ANDROID_VIRTUAL_JOYSTICK_FOLLOW")
                        && !is_two_finger_touch) {
                        // If we've moved too far from joystick center, offset joystick center
                        // automatically
                        float delta_x = finger_curr_x - finger_down_x;
                        float delta_y = finger_curr_y - finger_down_y;
                        float dist = std::sqrt(delta_x * delta_x + delta_y * delta_y);
                        float max_dist =
                            (get_option<float>("ANDROID_DEADZONE_RANGE")
                             + get_option<float>("ANDROID_REPEAT_DELAY_RANGE"))
                            * std::max(WindowWidth, WindowHeight);
                        if (dist > max_dist) {
                            float delta_ratio = (dist / max_dist) - 1.0f;
                            finger_down_x += delta_x * delta_ratio;
                            finger_down_y += delta_y * delta_ratio;
                        }
                    }

                } else if (ev.tfinger.fingerID == 2) {
                    second_finger_curr_x = ev.tfinger.x * WindowWidth;
                    second_finger_curr_y = ev.tfinger.y * WindowHeight;
                }
                break;
            case SDL_EVENT_FINGER_DOWN:
                if (ev.tfinger.fingerID == 1) {
                    finger_down_x = finger_curr_x = ev.tfinger.x * WindowWidth;
                    finger_down_y = finger_curr_y = ev.tfinger.y * WindowHeight;
                    finger_down_time = ticks;
                    finger_repeat_time = 0;
                    is_quick_shortcut_touch = get_quick_shortcut_under_finger() != nullptr;
                    if (!is_quick_shortcut_touch) { update_finger_repeat_delay(); }
                    needupdate = true; // ensure virtual joystick and quick shortcuts redraw as we
                                       // interact
                } else if (ev.tfinger.fingerID == 2) {
                    if (!is_quick_shortcut_touch) {
                        second_finger_down_x = second_finger_curr_x = ev.tfinger.x * WindowWidth;
                        second_finger_down_y = second_finger_curr_y = ev.tfinger.y * WindowHeight;
                        is_two_finger_touch = true;
                    }
                }
                break;
            case SDL_EVENT_FINGER_UP:
                if (ev.tfinger.fingerID == 1) {
                    finger_curr_x = ev.tfinger.x * WindowWidth;
                    finger_curr_y = ev.tfinger.y * WindowHeight;
                    if (is_quick_shortcut_touch) {
                        input_event* quick_shortcut = get_quick_shortcut_under_finger();
                        if (quick_shortcut) {
                            last_input = *quick_shortcut;
                            if (get_option<bool>("ANDROID_SHORTCUT_MOVE_FRONT")) {
                                quick_shortcuts_t& qsl = quick_shortcuts_map
                                    [get_quick_shortcut_name(touch_input_context.get_category())];
                                reorder_quick_shortcut(
                                    qsl, quick_shortcut->get_first_input(), false);
                            }
                            quick_shortcut->shortcut_last_used_action_counter =
                                g->get_user_action_counter();
                        } else {
                            // Get the quick shortcut that was originally touched
                            quick_shortcut = get_quick_shortcut_under_finger(true);
                            if (quick_shortcut
                                && ticks - finger_down_time <= static_cast<Uint64>(
                                       get_option<int>("ANDROID_INITIAL_DELAY"))
                                && finger_curr_y < finger_down_y
                                && finger_down_y - finger_curr_y
                                       > std::abs(finger_down_x - finger_curr_x)) {
                                // a flick up was detected, remove the quick shortcut!
                                quick_shortcuts_t& qsl = quick_shortcuts_map
                                    [get_quick_shortcut_name(touch_input_context.get_category())];
                                qsl.remove(*quick_shortcut);
                            }
                        }
                    } else {
                        if (is_two_finger_touch) {
                            // handle zoom in/out
                            if (is_default_mode) {
                                float x1 = (finger_curr_x - finger_down_x);
                                float y1 = (finger_curr_y - finger_down_y);
                                float d1 = std::sqrt(x1 * x1 + y1 * y1);

                                float x2 = (second_finger_curr_x - second_finger_down_x);
                                float y2 = (second_finger_curr_y - second_finger_down_y);
                                float d2 = std::sqrt(x2 * x2 + y2 * y2);

                                float longest_window_edge = std::max(WindowWidth, WindowHeight);

                                if (std::max(d1, d2)
                                    < get_option<float>("ANDROID_DEADZONE_RANGE")
                                          * longest_window_edge) {
                                    last_input = input_event(
                                        get_key_event_from_string(
                                            get_option<std::string>("ANDROID_2_TAP_KEY")),
                                        input_event_t::keyboard);
                                } else {
                                    float dot = (x1 * x2 + y1 * y2) / (d1 * d2); // dot product of
                                                                                 // two finger
                                                                                 // vectors, -1 to
                                                                                 // +1
                                    if (dot > 0.0f) { // both fingers mostly heading in same
                                                      // direction, check for double-finger swipe
                                                      // gesture
                                        float dratio = d1 / d2;
                                        const float dist_ratio = 0.3f;
                                        if (dratio > dist_ratio
                                            && dratio < (1.0f / dist_ratio)) { // both fingers moved
                                                                               // roughly the same
                                                                               // distance, so it's
                                                                               // a double-finger
                                                                               // swipe!
                                            float xavg = 0.5f * (x1 + x2);
                                            float yavg = 0.5f * (y1 + y2);
                                            if (xavg > 0 && xavg > std::abs(yavg)) {
                                                last_input = input_event(
                                                    get_key_event_from_string(
                                                        get_option<std::string>(
                                                            "ANDROID_2_SWIPE_LEFT_KEY")),
                                                    input_event_t::keyboard);
                                            } else if (xavg < 0 && -xavg > std::abs(yavg)) {
                                                last_input = input_event(
                                                    get_key_event_from_string(
                                                        get_option<std::string>(
                                                            "ANDROID_2_SWIPE_RIGHT_KEY")),
                                                    input_event_t::keyboard);
                                            } else if (yavg > 0 && yavg > std::abs(xavg)) {
                                                last_input = input_event(
                                                    get_key_event_from_string(
                                                        get_option<std::string>(
                                                            "ANDROID_2_SWIPE_DOWN_KEY")),
                                                    input_event_t::keyboard);
                                            } else {
                                                last_input = input_event(
                                                    get_key_event_from_string(
                                                        get_option<std::string>(
                                                            "ANDROID_2_SWIPE_UP_KEY")),
                                                    input_event_t::keyboard);
                                            }
                                        }
                                    } else {
                                        // both fingers heading in opposite direction, check for
                                        // zoom gesture
                                        float down_x = finger_down_x - second_finger_down_x;
                                        float down_y = finger_down_y - second_finger_down_y;
                                        float down_dist = std::sqrt(
                                            down_x * down_x + down_y * down_y);

                                        float curr_x = finger_curr_x - second_finger_curr_x;
                                        float curr_y = finger_curr_y - second_finger_curr_y;
                                        float curr_dist = std::sqrt(
                                            curr_x * curr_x + curr_y * curr_y);

                                        const float zoom_ratio = 0.9f;
                                        if (curr_dist < down_dist * zoom_ratio) {
                                            last_input = input_event(
                                                get_key_event_from_string(get_option<std::string>(
                                                    "ANDROID_PINCH_IN_KEY")),
                                                input_event_t::keyboard);
                                        } else if (curr_dist > down_dist / zoom_ratio) {
                                            last_input = input_event(
                                                get_key_event_from_string(get_option<std::string>(
                                                    "ANDROID_PINCH_OUT_KEY")),
                                                input_event_t::keyboard);
                                        }
                                    }
                                }
                            }
                        } else if (ticks - finger_down_time <= static_cast<Uint64>(
                                       get_option<int>("ANDROID_INITIAL_DELAY"))) {
                            handle_finger_input(ticks);
                        }
                    }
                    second_finger_down_x = second_finger_curr_x = finger_down_x = finger_curr_x =
                        -1.0f;
                    second_finger_down_y = second_finger_curr_y = finger_down_y = finger_curr_y =
                        -1.0f;
                    is_two_finger_touch = false;
                    finger_down_time = 0;
                    finger_repeat_time = 0;
                    needupdate = true; // ensure virtual joystick and quick shortcuts are updated
                                       // properly
                    refresh_display(); // as above, but actually redraw it now as well
                } else if (ev.tfinger.fingerID == 2) {
                    if (is_two_finger_touch) {
                        // on second finger release, just remember the x/y position so we can
                        // calculate delta once first finger is done is_two_finger_touch will be
                        // reset when first finger lifts (see above)
                        second_finger_curr_x = ev.tfinger.x * WindowWidth;
                        second_finger_curr_y = ev.tfinger.y * WindowHeight;
                    }
                }

                break;
#    endif

            case SDL_EVENT_QUIT:
                quit = true;
                break;
        }
        if (text_refresh && !is_repeat) { break; }
    }
    bool resized = false;
    if (resize_dims.has_value()) {
#    if defined(__EMSCRIPTEN__)
        // Play makes the entire document fullscreen. SDL only receives exit events
        // for its own canvas, so reconcile on resize before applying the CSS minimum.
        if (fullscreen && !browser_fullscreen()) {
            fullscreen = false;
            SDL_SetWindowFullscreen(window.get(), false);
            resize_dims = browser_canvas_size();
            SDL_SetWindowSize(window.get(), resize_dims->x, resize_dims->y);
        }
#    endif
        restore_on_out_of_scope<input_event> prev_last_input(last_input);
        needupdate = resized = handle_resize(resize_dims.value().x, resize_dims.value().y);
    }
    // resizing already reinitializes the render target
    if (!resized && render_target_reset) {
        throwErrorIf(!SetupRenderTarget(), "SetupRenderTarget failed");
        reinitialize_framebuffer(true);
        needupdate = true;
        restore_on_out_of_scope<input_event> prev_last_input(last_input);
        // FIXME: SDL_RENDER_TARGETS_RESET only seems to be fired after the first redraw
        // when restoring the window after system sleep, rather than immediately
        // on focus gain. This seems to mess up the first redraw and
        // causes black screen that lasts ~0.5 seconds before the screen
        // contents are redrawn in the following code.
        ui_manager::
            invalidate(rectangle<point>(point_zero, point(WindowWidth, WindowHeight)), false);
        ui_manager::redraw_invalidated();
    }
    if (needupdate) { try_sdl_update(); }
    if (quit) { exit_handler(0); }
}

//***********************************
// Display sizing           *
//***********************************

// Calculates the new width of the window
int projected_window_width() { return get_option<int>("TERMINAL_X") * fontwidth; }

// Calculates the new height of the window
int projected_window_height() { return get_option<int>("TERMINAL_Y") * fontheight; }

#    if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
// Measures scaling factor for high-dpi displays
static std::pair<float, float> get_display_scale(int display_index) {
    SDL_Window* w =
        SDL_CreateWindow("probe", 16, 16, SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!w) { return std::make_pair(1.0f, 1.0f); }
    SDL_SetWindowPosition(
        w, SDL_WINDOWPOS_CENTERED_DISPLAY(display_index),
        SDL_WINDOWPOS_CENTERED_DISPLAY(display_index));

    int lw, lh;
    SDL_GetWindowSize(w, &lw, &lh);
    int pw, ph;
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    SDL_DestroyWindow(w);

    float scale_w = lw ? static_cast<float>(pw) / static_cast<float>(lw) : 1.0f;
    float scale_h = lh ? static_cast<float>(ph) / static_cast<float>(lh) : 1.0f;
    return std::make_pair(scale_w, scale_h);
}
#    endif

static void init_term_size_and_scaling_factor() {
    scaling_factor = 1;
    point terminal(get_option<int>("TERMINAL_X"), get_option<int>("TERMINAL_Y"));

#    if !defined(__ANDROID__)

    if (get_option<std::string>("SCALING_FACTOR") == "2") {
        scaling_factor = 2;
    } else if (get_option<std::string>("SCALING_FACTOR") == "4") {
        scaling_factor = 4;
    }

    if (scaling_factor > 1) {

        int max_width, max_height;

        const int current_display_idx = std::stoi(get_option<std::string>("DISPLAY"));
        int display_count = 0;
        SDL_DisplayID* display_list = SDL_GetDisplays(&display_count);
        const SDL_DisplayID current_display_id =
            (display_list && current_display_idx < display_count)
                ? display_list[current_display_idx]
                : SDL_GetPrimaryDisplay();
        SDL_free(display_list);

        const SDL_DisplayMode* current_display = SDL_GetDesktopDisplayMode(current_display_id);

        if (current_display) {
#        if defined(__EMSCRIPTEN__)
            // A temporary SDL window would take over the page's only game canvas.
            max_width = current_display->w;
            max_height = current_display->h;
#        else
            if (get_option<std::string>("FULLSCREEN") == "no") {

                // Make a maximized test window to determine maximum windowed size
                SDL_Window_Ptr test_window;
                test_window.reset(SDL_CreateWindow(
                    "test_window", FULL_SCREEN_WIDTH * fontwidth, FULL_SCREEN_HEIGHT * fontheight,
                    SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_MAXIMIZED));
                SDL_SetWindowPosition(
                    test_window.get(), SDL_WINDOWPOS_CENTERED_DISPLAY(current_display_idx),
                    SDL_WINDOWPOS_CENTERED_DISPLAY(current_display_idx));

                SDL_GetWindowSizeInPixels(test_window.get(), &max_width, &max_height);

                // If the video subsystem isn't reset the test window messes things up later
                test_window.reset();
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
                SDL_InitSubSystem(SDL_INIT_VIDEO);

            } else {
                // For fullscreen or window borderless maximum size is the display size
                auto [dpi_scale_w, dpi_scale_h] = get_display_scale(current_display_idx);
                max_width = static_cast<int>(dpi_scale_w * current_display->w);
                max_height = static_cast<int>(dpi_scale_h * current_display->h);
            }
#        endif
        } else {
            dbg(DL::Warn) << "Failed to get current Display Mode, assuming infinite display size.";
            max_width = INT_MAX;
            max_height = INT_MAX;
        }

        if (terminal.x * fontwidth > max_width
            || FULL_SCREEN_WIDTH * fontwidth * scaling_factor > max_width) {
            if (FULL_SCREEN_WIDTH * fontwidth * scaling_factor > max_width) {
                dbg(DL::Warn) << "SCALING_FACTOR set too high for display size, resetting to 1";
                scaling_factor = 1;
                terminal.x = max_width / fontwidth;
                terminal.y = max_height / fontheight;
                get_options().get_option("SCALING_FACTOR").setValue("1");
            } else {
                terminal.x = max_width / fontwidth;
            }
        }

        if (terminal.y * fontheight > max_height
            || FULL_SCREEN_HEIGHT * fontheight * scaling_factor > max_height) {
            if (FULL_SCREEN_HEIGHT * fontheight * scaling_factor > max_height) {
                dbg(DL::Warn) << "SCALING_FACTOR set too high for display size, resetting to 1";
                scaling_factor = 1;
                terminal.x = max_width / fontwidth;
                terminal.y = max_height / fontheight;
                get_options().get_option("SCALING_FACTOR").setValue("1");
            } else {
                terminal.y = max_height / fontheight;
            }
        }

        terminal.x -= terminal.x % scaling_factor;
        terminal.y -= terminal.y % scaling_factor;

        terminal.x = std::max(FULL_SCREEN_WIDTH * scaling_factor, terminal.x);
        terminal.y = std::max(FULL_SCREEN_HEIGHT * scaling_factor, terminal.y);

        get_options()
            .get_option("TERMINAL_X")
            .setValue(std::max(FULL_SCREEN_WIDTH * scaling_factor, terminal.x));
        get_options()
            .get_option("TERMINAL_Y")
            .setValue(std::max(FULL_SCREEN_HEIGHT * scaling_factor, terminal.y));

        get_options().save();
    }

#    endif //__ANDROID__

    TERMINAL_WIDTH = terminal.x / scaling_factor;
    TERMINAL_HEIGHT = terminal.y / scaling_factor;
}

// Basic Init, create the font, backbuffer, etc
void game_ui::initialize() {
    last_input = input_event();
    inputdelay = -1;

    InitSDL();

    get_options().init();
    get_options().load();
    get_options().save();

    font_loader fl;
    fl.load();
    fl.fontwidth = get_option<int>("FONT_WIDTH");
    fl.fontheight = get_option<int>("FONT_HEIGHT");
    fl.fontsize = get_option<int>("FONT_SIZE");
    fl.fontblending = get_option<bool>("FONT_BLENDING");
    fl.map_fontsize = get_option<int>("MAP_FONT_SIZE");
    fl.map_fontwidth = get_option<int>("MAP_FONT_WIDTH");
    fl.map_fontheight = get_option<int>("MAP_FONT_HEIGHT");
    ::fontwidth = fl.fontwidth;
    ::fontheight = fl.fontheight;

    init_term_size_and_scaling_factor();

    WinCreate();

    dbg(DL::Info) << "Initializing SDL Tiles context";
    try {
        tileset_loading::load_pair(tileset_loading::load_mode::precheck);
    } catch (const std::exception& err) {
#    if defined(__EMSCRIPTEN__)
        browser_startup_error(err.what());
#    endif
        throw;
    }
    color_loader<SDL_Color>().load(windowsPalette);
    init_colors();

    // initialize sound set
    load_soundset();

    try {
        font = std::make_unique<FontFallbackList>(
            renderer, format, fl.fontwidth, fl.fontheight, windowsPalette, fl.typeface, fl.fontsize,
            fl.fontblending);
        map_font = std::make_unique<FontFallbackList>(
            renderer, format, fl.map_fontwidth, fl.map_fontheight, windowsPalette, fl.map_typeface,
            fl.map_fontsize, fl.fontblending);
    } catch (std::exception& e) {
        font.reset();
        map_font.reset();
        throw;
    }

    screen = text_grid(point_zero, point(get_terminal_width(), get_terminal_height()));

#    if defined(__ANDROID__)
    // Make sure we initialize preview_terminal_width/height to sensible values
    preview_terminal_width = TERMINAL_WIDTH * fontwidth;
    preview_terminal_height = TERMINAL_HEIGHT * fontheight;
#    endif
}

void tileset_loading::load_pair(load_mode mode) {
    const bool precheck = mode == load_mode::precheck;
    const bool force = mode == load_mode::reload || get_option<bool>("FORCE_TILESET_RELOAD");
    // Keep the active pair available to resize and redraw handlers while decoding.
    const auto prepare =
        [&](const std::shared_ptr<cata_tiles>& current, const std::string& directory) {
            if (!force && !precheck && current && current->has_loaded_tileset(directory)) {
                return current;
            }
            auto candidate = std::make_shared<cata_tiles>(renderer, geometry);
            try {
                candidate->load_tileset(directory, precheck, force, /*pump_events=*/!precheck);
            } catch (const std::exception& err) {
                throw std::runtime_error(
                    string_format(_("Could not load Dusk atlas '%s': %s"), directory, err.what()));
            }
            return candidate;
        };

    auto local = prepare(tilecontext, local_map_path());
    auto overmap = prepare(overmap_tilecontext, overmap_path());
    tileset_mutation_overlay_ordering = local->current_tileset()->get_overlay_ordering();
    tilecontext = std::move(local);
    overmap_tilecontext = std::move(overmap);
}

void tileset_loading::report_loaded_tilesets() {
    if (!tilecontext) { return; }
    const auto report = [](const std::string& str) { DebugLog(DL::Info, DC::Main) << str; };
    tilecontext->do_tile_loading_report(report);
    if (overmap_tilecontext != tilecontext) { overmap_tilecontext->do_tile_loading_report(report); }
}

// Ends the terminal, destroy everything
void game_ui::shutdown() {
    tilecontext.reset();
    overmap_tilecontext.reset();
    font.reset();
    map_font.reset();
    WinDestroy();
}

template <> SDL_Color color_loader<SDL_Color>::from_rgb(const int r, const int g, const int b) {
    SDL_Color result;
    result.b = b;    // Blue
    result.g = g;    // Green
    result.r = r;    // Red
    result.a = 0xFF; // Opaque
    return result;
}

void input_manager::set_timeout(const int t) {
    input_timeout = t;
    inputdelay = t;
}

void input_manager::pump_events() {
    if (test_mode) { return; }

    // Handle all events, but ignore any keypress
    CheckMessages();

    last_input = input_event();
    previously_pressed_key = 0;
}

// This is how we're actually going to handle input events, SDL getch
// is simply a wrapper around this.
input_event input_manager::get_input_event() {
    ZoneScopedN("sdl_input_get_input_event");
    previously_pressed_key = 0;

    // The UI has already composed the frame. Repainting the root grid here would
    // cover dialogs and any tiles drawn over it.
    if (needupdate) { refresh_display(); }

    if (inputdelay < 0) {
        ZoneScopedN("sdl_input_wait_blocking");
        do {
            CheckMessages();
            if (last_input.type != input_event_t::error) { break; }
            SDL_Delay(1);
        } while (last_input.type == input_event_t::error);
    } else if (inputdelay > 0) {
        ZoneScopedN("sdl_input_wait_timed");
        Uint64 starttime = SDL_GetTicks();
        Uint64 endtime = 0;
        bool timedout = false;
        do {
            CheckMessages();
            endtime = SDL_GetTicks();
            if (last_input.type != input_event_t::error) { break; }
            SDL_Delay(1);
            timedout = endtime >= starttime + inputdelay;
            if (timedout) { last_input.type = input_event_t::timeout; }
        } while (!timedout);
    } else {
        ZoneScopedN("sdl_input_poll_once");
        CheckMessages();
    }

    if (last_input.type == input_event_t::mouse) {
        float mx, my;
        SDL_GetMouseState(&mx, &my);
        last_input.mouse_pos.x = static_cast<int>(mx);
        last_input.mouse_pos.y = static_cast<int>(my);
    } else if (last_input.type == input_event_t::keyboard) {
        previously_pressed_key = last_input.get_first_input();
#    if defined(__ANDROID__)
        android_vibrate();
#    endif
    }
#    if defined(__ANDROID__)
    else if (last_input.type == input_event_t::gamepad) {
        android_vibrate();
    }
#    endif

    return last_input;
}

bool gamepad_available() { return joystick != nullptr; }

void rescale_tileset(float size) { tilecontext->set_draw_scale(size); }

window_dimensions get_window_dimensions(const text_grid& win) {
    return get_window_dimensions(win.origin(), point(win.width(), win.height()));
}

window_dimensions get_window_dimensions(point pos, point size) {
    return {point(pos.x * fontwidth, pos.y * fontheight),
            point(size.x * fontwidth, size.y * fontheight)};
}

auto get_sdl_display_buffer_size() -> point {
    if (!display_buffer) { return point_zero; }

    auto width = 0.0f;
    auto height = 0.0f;

    if (!SDL_GetTextureSize(display_buffer.get(), &width, &height)) { return point_zero; }
    return point(width, height);
}

auto get_sdl_window_size() -> point {
    return point(std::max(1, WindowWidth / scaling_factor),
                 std::max(1, WindowHeight / scaling_factor));
}

auto get_sdl_font_size() -> point { return point(fontwidth, fontheight); }

void clear_sdl_display_buffer() {
    if (!renderer || !display_buffer) { return; }

    SetRenderTarget(renderer, display_buffer);
    ClearScreen();
}

void clear_sdl_display_buffer_before_redraw() {
    clear_display_buffer_before_redraw = true;
    reinitialize_framebuffer(true);
}

std::optional<tripoint_bub_ms> input_context::get_coordinates() {
    if (!coordinate_input_received || !tilecontext || !g || !g->terrain_origin) {
        return std::nullopt;
    }
    const auto offset = local_viewport().offset_at(coordinate);
    if (!offset) { return std::nullopt; }
    return tripoint_bub_ms(g->ter_view_p.xy() + *offset, get_avatar().abs_pos().z());
}

std::optional<point_rel_omt> input_context::get_overmap_offset() {
    if (!coordinate_input_received || !overmap_tilecontext) { return std::nullopt; }
    const auto offset = overmap_viewport().offset_at(coordinate);
    if (!offset) { return std::nullopt; }
    return point_rel_omt(*offset);
}

int get_terminal_width() { return TERMINAL_WIDTH; }

int get_terminal_height() { return TERMINAL_HEIGHT; }

int get_scaling_factor() { return scaling_factor; }

static int map_font_width() {
    if (tilecontext) { return tilecontext->get_tile_width(); }
    return (map_font ? map_font.get() : font.get())->width;
}

static int map_font_height() {
    if (tilecontext) { return tilecontext->get_tile_height(); }
    return (map_font ? map_font.get() : font.get())->height;
}

static int overmap_font_width() {
    if (overmap_tilecontext) { return overmap_tilecontext->get_tile_width(); }
    return fontwidth;
}

static int overmap_font_height() {
    if (overmap_tilecontext) { return overmap_tilecontext->get_tile_height(); }
    return fontheight;
}

void to_map_font_dim_width(int& w) { w = (w * fontwidth) / map_font_width(); }

void to_map_font_dim_height(int& h) { h = (h * fontheight) / map_font_height(); }

void to_map_font_dimension(int& w, int& h) {
    to_map_font_dim_width(w);
    to_map_font_dim_height(h);
}

void from_map_font_dimension(int& w, int& h) {
    w = (w * map_font_width() + fontwidth - 1) / fontwidth;
    h = (h * map_font_height() + fontheight - 1) / fontheight;
}

void to_overmap_font_dimension(int& w, int& h) {
    w = (w * fontwidth) / overmap_font_width();
    h = (h * fontheight) / overmap_font_height();
}

auto game_ui::isometric_map() -> bool { return tilecontext && tilecontext->tile_iso; }

/** Saves a screenshot of the current viewport, as a PNG file, to the given location.
 * @param file_path: A full path to the file where the screenshot should be saved.
 * @returns `true` if the screenshot generation was successful, `false` otherwise.
 */
bool save_screenshot(const std::string& file_path) {
    // SDL3: SDL_RenderReadPixels returns a new SDL_Surface* owned by caller.
    auto readback = SDL_Surface_Ptr(SDL_RenderReadPixels(renderer.get(), nullptr));
    if (printErrorIf(!readback, "save_screenshot: cannot read data from SDL_Renderer.")) {
        return false;
    }

    // Save screenshot as PNG file
    const bool ok = !printErrorIf(
        !IMG_SavePNG(readback.get(), file_path.c_str()),
        std::string("save_screenshot: cannot save screenshot file: " + file_path).c_str());
    return ok;
}

#    ifdef _WIN32
HWND getWindowHandle() {
    return static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(::window.get()), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}
#    endif

const SDL_Renderer_Ptr& get_sdl_renderer() { return renderer; }

auto set_sdl_renderer(SDL_Renderer_Ptr r) -> void { renderer = std::move(r); }

const SDL_Window_Ptr& get_sdl_window() { return window; }


#endif // TILES
