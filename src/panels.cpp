#include "panels.h"

#include "action.h"
#include "avatar.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "catalua_impl.h"
#include "catalua_sol.h"
#include "character.h"
#include "character_functions.h"
#include "color.h"
#include "debug.h"
#include "effect.h"
#include "game.h"
#include "game/player_visibility.h"
#include "game_constants.h"
#include "game_ui.h"
#include "input.h"
#include "item.h"
#include "line.h"
#include "lua_sidebar_widgets.h"
#include "magic/magic.h"
#include "map/map.h"
#include "messages.h"
#include "monster.h"
#include "options.h"
#include "output.h"
#include "overmap/omdata.h"
#include "overmap/overmap.h"
#include "overmap/overmap_ui.h"
#include "overmap/overmapbuffer.h"
#include "player.h"
#include "pldata.h"
#include "point.h"
#include "sounds.h"
#include "string_formatter.h"
#include "string_id.h"
#include "string_utils.h"
#include "tileray.h"
#include "translations.h"
#include "type_id.h"
#include "ui/hybrid_hud.h"
#include "ui/menu_style.h"
#include "ui/text_grid.h"
#include "units.h"
#include "units_utility.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"
#include "vehicle/vpart_position.h"
#include "weather/weather.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
static const trait_id trait_THRESH_FELINE("THRESH_FELINE");
static const efftype_id effect_got_checked("got_checked");
static const flag_id json_flag_THERMOMETER("THERMOMETER");
static const flag_id json_flag_SPLINT("SPLINT");

struct lua_widget_line {
    std::string text;
    nc_color color = c_light_gray;
};

auto split_widget_lines(const std::string& text, const nc_color color)
    -> std::vector<lua_widget_line> {
    auto parts =
        text | std::views::split('\n') | std::views::transform([color](const auto& part) {
            return lua_widget_line{
                .text = std::ranges::to<std::string>(part),
                .color = color,
            };
        });
    return std::ranges::to<std::vector<lua_widget_line>>(parts);
}

auto append_widget_lines(std::vector<lua_widget_line>& out, std::vector<lua_widget_line>&& more)
    -> void {
    std::ranges::move(more, std::back_inserter(out));
}

auto resolve_widget_color(const sol::object& obj) -> std::optional<nc_color> {
    if (!obj.valid() || obj == sol::lua_nil) { return std::nullopt; }
    if (obj.is<color_id>()) { return get_all_colors().get(obj.as<color_id>()); }
    if (obj.is<std::string>()) {
        const auto id = get_all_colors().name_to_id(obj.as<std::string>(), report_color_error::no);
        return get_all_colors().get(id);
    }
    return std::nullopt;
}

auto to_widget_lines(const sol::object& value) -> std::vector<lua_widget_line> {
    if (!value.valid() || value == sol::lua_nil) { return {}; }
    if (value.is<std::string>()) {
        return split_widget_lines(value.as<std::string>(), c_light_gray);
    }
    if (!value.is<sol::table>()) { return {}; }

    auto lines = std::vector<lua_widget_line>{};
    auto table = value.as<sol::table>();
    const auto count = static_cast<size_t>(table.size());
    auto indices = std::views::iota(size_t{1}, count + 1);
    std::ranges::for_each(indices, [&](const size_t idx) {
        auto entry = table.get<sol::object>(idx);
        if (!entry.valid() || entry == sol::lua_nil) { return; }
        if (entry.is<std::string>()) {
            append_widget_lines(lines, split_widget_lines(entry.as<std::string>(), c_light_gray));
            return;
        }
        if (!entry.is<sol::table>()) { return; }
        auto entry_tbl = entry.as<sol::table>();
        auto text = entry_tbl.get_or<std::string>("text", "");
        if (text.empty()) { return; }
        auto color_obj = entry_tbl.get<sol::object>("color");
        auto color = resolve_widget_color(color_obj).value_or(c_light_gray);
        append_widget_lines(lines, split_widget_lines(text, color));
    });
    return lines;
}

auto get_lua_widget_lines(
    const cata::lua_sidebar_widgets::widget_entry& widget, const int width, const int height)
    -> std::vector<lua_widget_line> {
    try {
        auto res = widget.draw(width, height);
        check_func_result(res);
        const auto return_count = res.return_count();
        if (return_count == 0) { return {}; }
        auto lines = std::vector<lua_widget_line>{};
        auto indices = std::views::iota(0, return_count);
        std::ranges::for_each(indices, [&](const int idx) {
            auto value = res.get<sol::object>(idx);
            append_widget_lines(lines, to_widget_lines(value));
        });
        return lines;
    } catch (const std::runtime_error& err) {
        debugmsg("Failed to draw Lua sidebar widget '%s': %s", widget.id, err.what());
    }
    return {};
}

auto should_render_lua_widget(const cata::lua_sidebar_widgets::widget_entry& widget) -> bool {
    if (widget.panel_visible_fn) {
        try {
            auto res = (*widget.panel_visible_fn)();
            check_func_result(res);
            if (res.return_count() == 0) { return true; }
            auto obj = res.get<sol::object>();
            if (!obj.valid() || obj == sol::lua_nil) { return true; }
            if (obj.is<bool>()) { return obj.as<bool>(); }
        } catch (const std::runtime_error& err) {
            debugmsg("Failed to get Lua sidebar widget '%s' visibility: %s", widget.id, err.what());
        }
        return true;
    }
    if (widget.panel_visible_value.has_value() && !*widget.panel_visible_value) { return false; }
    if (!widget.render) { return true; }
    try {
        auto res = (*widget.render)();
        check_func_result(res);
        if (res.return_count() == 0) { return true; }
        auto obj = res.get<sol::object>();
        if (!obj.valid() || obj == sol::lua_nil) { return true; }
        if (obj.is<bool>()) { return obj.as<bool>(); }
        return true;
    } catch (const std::runtime_error& err) {
        debugmsg("Failed to render-check Lua sidebar widget '%s': %s", widget.id, err.what());
    }
    return true;
}

auto draw_lua_widget_panel(
    const cata::lua_sidebar_widgets::widget_entry& widget, const text_grid& w) -> void {
    w.clear();
    const auto window_height = w.height();
    const auto window_width = w.width();
    const auto lines = get_lua_widget_lines(widget, window_width, window_height);
    const auto max_lines = static_cast<size_t>(window_height);
    const auto count = std::min(lines.size(), max_lines);
    auto indices = std::views::iota(size_t{0}, count);
    std::ranges::for_each(indices, [&](const size_t idx) {
        const auto& line = lines[idx];
        auto cur_color = line.color;

        print_colored_text(
            w, point(0, static_cast<int>(idx)), cur_color, line.color, line.text,
            report_color_error::no);
    });
    w.present();
}

} // namespace
void overmap_ui::draw_overmap_chunk(
    const text_grid& w_minimap, const avatar& you, const tripoint_abs_omt& global_omt,
    point start_input, const int width, const int height) {
    auto& player_character = get_avatar();
    const point_abs_omt curs = global_omt.xy();
    const auto custom_targ = player_character.get_custom_mission_target();
    const auto mission_targ = you.get_active_mission_target();
    const auto targ = custom_targ != overmap::invalid_tripoint ? custom_targ : mission_targ;
    auto drew_mission = targ == overmap::invalid_tripoint;
    const int start_y = start_input.y + (height / 2) - 2;
    const int start_x = start_input.x + (width / 2) - 2;

    for (int i = -(width / 2); i <= width - (width / 2) - 1; i++) {
        for (int j = -(height / 2); j <= height - (height / 2) - 1; j++) {
            const tripoint_abs_omt omp(curs + point(i, j), ::get_avatar().abs_pos().z());
            nc_color ter_color;
            std::string ter_sym;
            const bool seen = ACTIVE_OVERMAP_BUFFER.seen(omp);
            const bool vehicle_here = ACTIVE_OVERMAP_BUFFER.has_vehicle(omp);
            if (ACTIVE_OVERMAP_BUFFER.has_note(omp)) {

                const std::string& note_text = ACTIVE_OVERMAP_BUFFER.note(omp);

                const auto note_info = overmap_ui::get_note_display_info(note_text);
                ter_color = std::get<1>(note_info);
                ter_sym = std::string(1, std::get<0>(note_info));
            } else if (!seen) {
                ter_sym = " ";
                ter_color = c_black;
            } else if (vehicle_here) {
                ter_color = c_cyan;
                ter_sym = "c";
            } else {
                const oter_id cur_ter = ACTIVE_OVERMAP_BUFFER.ter_for_display(omp);
                ter_sym = cur_ter->get_symbol();
                if (ACTIVE_OVERMAP_BUFFER.is_explored(omp)) {
                    ter_color = c_dark_gray;
                } else {
                    ter_color = cur_ter->get_color();
                }
            }
            if (!drew_mission && targ.xy() == omp.xy()) {
                // If there is a mission target, and it's not on the same
                // overmap terrain as the player character, mark it.
                // TODO: Inform player if the mission is above or below
                drew_mission = true;
                if (i != 0 || j != 0) { ter_color = red_background(ter_color); }
            }
            if (i == 0 && j == 0) {
                mvwputch_hi(w_minimap, point(3 + start_x, 3 + start_y), ter_color, ter_sym);
            } else {
                mvwputch(w_minimap, point(3 + i + start_x, 3 + j + start_y), ter_color, ter_sym);
            }
        }
    }

    // Print arrow to mission if we have one!
    if (!drew_mission) {
        double slope =
            curs.x() != targ.x()
                ? static_cast<double>(targ.y() - curs.y()) / (targ.x() - curs.x())
                : 4;

        if (curs.x() == targ.x() || std::fabs(slope) > 3.5) { // Vertical slope
            const int arrowy = targ.y() > curs.y() ? 6 : 0;

            mvwputch(w_minimap, point(3 + start_x, arrowy + start_y), c_red, '*');
        } else {
            int arrowx = -1;
            int arrowy = -1;
            if (std::fabs(slope) >= 1.0) { // y diff is bigger!
                arrowy = (targ.y() > curs.y() ? 6 : 0);
                arrowx = static_cast<int>(3 + 3 * (targ.y() > curs.y() ? slope : (0 - slope)));
                arrowx = clamp(arrowx, 0, 6);
            } else {
                arrowx = (targ.x() > curs.x() ? 6 : 0);
                arrowy = static_cast<int>(3 + 3 * (targ.x() > curs.x() ? slope : (0 - slope)));
                arrowy = clamp(arrowy, 0, 6);
            }
            char glyph = '*';
            if (targ.z() > you.bub_pos().z()) {
                glyph = '^';
            } else if (targ.z() < you.bub_pos().z()) {
                glyph = 'v';
            }

            mvwputch(w_minimap, point(arrowx + start_x, arrowy + start_y), c_red, glyph);
        }
    }
}


namespace {
static std::string get_temp(const avatar& u) {
    std::string temp;
    if (u.has_item_with_flag(json_flag_THERMOMETER)
        || u.has_enchantment_flag(enchantment_flag_id("THERMOMETER"))) {
        temp = print_temperature(get_weather().get_temperature(u.abs_pos()));
    }
    if (temp.empty()) { return "-"; }
    return temp;
}

static std::string time_approx() {
    const int iHour = hour_of_day<int>(calendar::turn);
    if (iHour >= 23 || iHour <= 1) {
        return _("Around midnight");
    } else if (iHour <= 4) {
        return _("Dead of night");
    } else if (iHour <= 6) {
        return _("Around dawn");
    } else if (iHour <= 8) {
        return _("Early morning");
    } else if (iHour <= 10) {
        return _("Morning");
    } else if (iHour <= 13) {
        return _("Around noon");
    } else if (iHour <= 16) {
        return _("Afternoon");
    } else if (iHour <= 18) {
        return _("Early evening");
    } else if (iHour <= 20) {
        return _("Around dusk");
    }
    return _("Night");
}

static std::pair<nc_color, std::string> temp_stat(const avatar& u) {
    /// Find hottest/coldest bodypart
    // Calculate the most extreme body temperatures
    auto extreme_cur_temp = BODYTEMP_NORM;
    for (const auto& [id, part] : u.get_body()) {
        const auto temperature = part.get_temp_cur();
        if (units::abs(temperature - BODYTEMP_NORM)
            > units::abs(extreme_cur_temp - BODYTEMP_NORM)) {
            extreme_cur_temp = temperature;
        }
    }

    // printCur the hottest/coldest bodypart
    std::string temp_string;
    nc_color temp_color = c_yellow;
    if (extreme_cur_temp > BODYTEMP_SCORCHING) {
        temp_color = c_red;
        temp_string = _("Scorching!");
    } else if (extreme_cur_temp > BODYTEMP_VERY_HOT) {
        temp_color = c_light_red;
        temp_string = _("Very hot!");
    } else if (extreme_cur_temp > BODYTEMP_HOT) {
        temp_color = c_yellow;
        temp_string = _("Warm");
    } else if (extreme_cur_temp > BODYTEMP_COLD) {
        temp_color = c_green;
        temp_string = _("Comfortable");
    } else if (extreme_cur_temp > BODYTEMP_VERY_COLD) {
        temp_color = c_light_blue;
        temp_string = _("Chilly");
    } else if (extreme_cur_temp > BODYTEMP_FREEZING) {
        temp_color = c_cyan;
        temp_string = _("Very cold!");
    } else if (extreme_cur_temp <= BODYTEMP_FREEZING) {
        temp_color = c_blue;
        temp_string = _("Freezing!");
    }
    return std::make_pair(temp_color, temp_string);
}

auto morale_emotion(const avatar& u) -> std::string {
    const auto morale_cur = u.get_morale_level();
    if (morale_cur >= 100) {
        return "8D";
    } else if (morale_cur >= 50) {
        return ":D";
    } else if (morale_cur >= 10 && u.has_trait(trait_THRESH_FELINE)) {
        return ":3";
    } else if (morale_cur >= 10) {
        return ":)";
    } else if (morale_cur >= -10) {
        return ":|";
    } else if (morale_cur >= -50) {
        return "):";
    } else if (morale_cur >= -100) {
        return "D:";
    } else {
        return "D8";
    }
}

static std::pair<nc_color, std::string> power_stat(const avatar& u) {
    nc_color c_pwr = c_red;
    std::string s_pwr;
    if (!u.has_max_power()) {
        s_pwr = "--";
        c_pwr = c_light_gray;
    } else {
        if (u.get_power_level() >= u.get_max_power_level() / 2) {
            c_pwr = c_light_blue;
        } else if (u.get_power_level() >= u.get_max_power_level() / 3) {
            c_pwr = c_yellow;
        } else if (u.get_power_level() >= u.get_max_power_level() / 4) {
            c_pwr = c_red;
        }

        if (u.get_power_level() < 1_kJ) {
            s_pwr = std::to_string(units::to_joule(u.get_power_level()))
                  + pgettext("energy unit: joule", "J");
        } else {
            s_pwr = std::to_string(units::to_kilojoule(u.get_power_level()))
                  + pgettext("energy unit: kilojoule", "kJ");
        }
    }
    return std::make_pair(c_pwr, s_pwr);
}

static std::pair<nc_color, std::string> mana_stat(const player& u) {
    nc_color c_mana = c_red;
    std::string s_mana;
    if (u.magic->max_mana(u) <= 0) {
        s_mana = "--";
        c_mana = c_light_gray;
    } else {
        if (u.magic->available_mana() >= u.magic->max_mana(u) / 2) {
            c_mana = c_light_blue;
        } else if (u.magic->available_mana() >= u.magic->max_mana(u) / 3) {
            c_mana = c_yellow;
        }
        s_mana = std::to_string(u.magic->available_mana());
    }
    return std::make_pair(c_mana, s_mana);
}

static nc_color safe_color() {
    nc_color s_color = g->safe_mode ? c_green : c_red;
    if (g->safe_mode == SAFE_MODE_OFF && get_option<bool>("AUTOSAFEMODE")) {
        int s_return = get_option<int>("AUTOSAFEMODETURNS");
        int iPercent = g->turnssincelastmon * 100 / s_return;
        if (iPercent >= 100) {
            s_color = c_green;
        } else if (iPercent >= 75) {
            s_color = c_yellow;
        } else if (iPercent >= 50) {
            s_color = c_light_red;
        } else if (iPercent >= 25) {
            s_color = c_red;
        }
    }
    return s_color;
}

static int get_int_digits(const int& digits) {
    int temp = std::abs(digits);
    if (digits > 0) {
        return static_cast<int>(std::log10(static_cast<double>(temp))) + 1;
    } else if (digits < 0) {
        return static_cast<int>(std::log10(static_cast<double>(temp))) + 2;
    }
    return 1;
}

// ===============================
// panels code
// ===============================

static void draw_limb_health(avatar& u, const text_grid& w, const bodypart_str_id& bp) {
    static auto print_symbol_num =
        [](const text_grid& w, int num, const std::string& sym, const nc_color& color) {
            while (num-- > 0) { wprintz(w, color, sym); }
        };

    const int hp_cur = u.get_part_hp_cur(bp);
    const int hp_max = u.get_part_hp_max(bp);

    std::optional<nc_color> color_override;

    if (u.is_limb_broken(bp.id()) && !bp->essential) {
        // Limb is broken
        const int mend_perc = 100 * hp_cur / hp_max;
        bool splinted =
            u.worn_with_flag(json_flag_SPLINT, bp)
            || (u.mutation_value("mending_modifier") >= 1.0f);
        nc_color color = splinted ? c_blue : c_dark_gray;

        if (get_option<std::string>("HEALTH_STYLE") == "number"
            || u.has_effect(effect_got_checked)) {
            color_override = color;
        } else {
            const int num = mend_perc / 20;
            print_symbol_num(w, num, "#", color);
            print_symbol_num(w, 5 - num, "=", color);
            return;
        }
    }


    std::pair<std::string, nc_color> hp = get_hp_bar(hp_cur, hp_max);
    if (color_override) { hp.second = *color_override; }

    if (get_option<std::string>("HEALTH_STYLE") == "number" || u.has_effect(effect_got_checked)) {
        wprintz(w, hp.second, "%3d  ", hp_cur);
    } else {
        wprintz(w, hp.second, hp.first);

        // Add the trailing symbols for a not-quite-full health bar
        print_symbol_num(w, 5 - utf8_width(hp.first), ".", c_white);
    }
}

static std::string get_sound(const avatar& u) {
    std::string snd;
    const std::string sound_option = get_option<std::string>("SOUND_DISPLAY_TYPE");
    if (sound_option == "decibels") {
        snd = std::to_string(u.volume);
    } else if (sound_option == "relative_decibels") {
        // Stolen from sounds::process_sounds
        const weather_manager& weather = get_weather();
        // Weather sound attenuation * 2, which we add to ambient noise. sound_attn ranges from 0-8
        const short weather_vol = (weather.weather_id->sound_attn);
        const short wind_volume = (std::min(150, weather.windspeed));
        const short INDOOR_AMBIENT =
            (AMBIENT_VOLUME_ABOVEGROUND + dBspl_to_mdBspl(2 * weather_vol)) / 100;
        const short OUTDOOR_AMBIENT =
            (AMBIENT_VOLUME_ABOVEGROUND + dBspl_to_mdBspl(wind_volume + weather_vol)) / 100;
        snd = std::to_string(
            u.volume - (!get_map().is_outside(u.bub_pos()) ? INDOOR_AMBIENT : OUTDOOR_AMBIENT));
    } else if (sound_option == "tiles") {
        // Stolen from sounds::process_sounds
        const weather_manager& weather = get_weather();
        // Weather sound attenuation * 2, which we add to ambient noise. sound_attn ranges from 0-8
        const int weather_vol = (weather.weather_id->sound_attn);
        const int wind_volume = (std::min(150, weather.windspeed));
        const int INDOOR_AMBIENT =
            (AMBIENT_VOLUME_ABOVEGROUND + dBspl_to_mdBspl(2 * weather_vol)) / 100;
        const int OUTDOOR_AMBIENT =
            (AMBIENT_VOLUME_ABOVEGROUND + dBspl_to_mdBspl(wind_volume + weather_vol)) / 100;
        const int AMBIENT = get_map().is_outside(u.bub_pos()) ? OUTDOOR_AMBIENT : INDOOR_AMBIENT;
        const int dist_to_ambient = average_minvol_distance(0, (u.volume - AMBIENT) * 100, 0, 0);
        snd = std::to_string(dist_to_ambient);
    }
    return snd;
}
static void draw_veh_compact(const avatar& u, const text_grid& w) {
    w.clear();

    // vehicle display
    vehicle* veh = g->remoteveh();
    if (veh == nullptr && u.in_vehicle) {
        veh = veh_pointer_or_null(get_map().veh_at(u.bub_pos()));
    }
    if (veh) {
        const std::string fuel_label = _("fuel: ");
        mvwprintz(w, point(0, 1), c_light_gray, fuel_label);
        veh->print_fuel_indicators(w, point(utf8_width(fuel_label), 1));
        mvwprintz(w, point(0, 0), c_light_gray, veh->face.to_string_azimuth_from_north());
        // target speed > current speed
        const float strain = veh->strain();
        nc_color col_vel =
            strain <= 0 ? c_light_blue
                        : (strain <= 0.2 ? c_yellow : (strain <= 0.4 ? c_light_red : c_red));
        int t_speed = static_cast<int>(convert_velocity(veh->cruise_velocity, VU_VEHICLE));
        int c_speed = static_cast<int>(convert_velocity(veh->velocity, VU_VEHICLE));
        int offset = get_int_digits(c_speed);
        const std::string type = velocity_units(VU_VEHICLE);
        mvwprintz(w, point(6, 0), c_light_gray, "%s :", type);
        mvwprintz(w, point(13, 0), col_vel, "%d", c_speed);
        if (veh->cruise_on) {
            mvwprintz(w, point(14 + offset, 0), c_light_gray, "%s", ">");
            mvwprintz(w, point(16 + offset, 0), c_light_green, "%d", t_speed);
        }
        if (veh->has_part("WING")) {
            int start = 14 + offset;
            if (veh->cruise_on) { start = 16 + offset + get_int_digits(t_speed) + 2; }
            int needed_speed = veh->get_takeoff_speed();
            mvwprintz(w, point(start, 0), c_light_gray, "flight: ");
            nc_color lift_color = c_speed > needed_speed ? c_light_green : c_light_red;
            mvwprintz(w, point(start + 8, 0), lift_color, "%d", needed_speed);
        }
    }

    w.present();
}

auto show_mana(const avatar& u) -> bool {
    if (get_option<bool>("ALWAYS_SHOW_MANA") || u.magic->available_mana() < u.magic->max_mana(u)) {
        return true;
    }
    return std::ranges::any_of(u.magic->spells(), [&](const spell_id& id) {
        return u.magic->get_spell(id).energy_source() == mana_energy;
    });
}

void hud_heading(const text_grid& w, const std::string& title, const std::string& detail = {}) {
    const auto color = menu_style::heading_color();
    menu_style::fill_row(w, point_zero, w.width(), color);
    const auto right = w.width() - 1 - utf8_width(detail);
    trim_and_print(w, point_east, right - 2, color, title);
    if (!detail.empty()) { w.print(point(right, 0), color, detail); }
}

void hud_health(avatar& u, const text_grid& w) {
    const auto face = morale_emotion(u);
    hud_heading(w, _("Health"), string_format(_("Morale %s"), face));
    const auto y = w.height() - 1;
    w.print(point(1, y), c_light_gray, _("Stamina"));
    const auto parts = u.get_all_body_parts(true);
    const auto bar_style = get_option<std::string>("HEALTH_STYLE");
    const auto blocks = bar_style == "bar" && !u.has_effect(effect_got_checked);
    const auto bar_x = w.width() == 24 ? 5 : 6;
    int i = 0;
    for (const auto& bp : parts) {
        const point label(1 + (i % 2) * w.width() / 2, 1 + i / 2);
        if (label.y >= y) { break; }
        trim_and_print(
            w, label, 5, u.limb_color(bp.id(), true, true, true), body_part_hp_bar_ui_text(bp));
        if (!blocks || u.is_limb_broken(bp)) {
            w.set_cursor(label + point(bar_x, 0));
            draw_limb_health(u, w, bp.id());
        }
        ++i;
    }
    const auto current = u.get_stamina();
    const auto maximum = std::max(1, u.get_stamina_max());
    const auto color = get_hp_bar(current, maximum).second;
    if (bar_style == "number") { w.print(point(9, y), color, std::to_string(current)); }
    w.present();
#if defined(TILES)
    if (blocks) {
        for (int n = 0; n < i; ++n) {
            const auto& bp = parts[n];
            if (u.is_limb_broken(bp)) { continue; }
            const auto hp = u.get_part_hp_cur(bp);
            const auto max_hp = u.get_part_hp_max(bp);
            const point start(1 + (n % 2) * w.width() / 2 + bar_x, 1 + n / 2);
            hybrid_hud::
                draw_meter(w.origin() + start, {5, 5, hp, max_hp}, get_hp_bar(hp, max_hp).second);
        }
    }
    if (bar_style != "number") {
        hybrid_hud::
            draw_meter(w.origin() + point(9, y), {w.width() - 10, 10, current, maximum}, color);
    }
#endif
}

void hud_condition(avatar& u, const text_grid& w) {
    hud_heading(w, _("Condition"));
    const auto field =
        [&](int y, const std::string& label, const std::pair<std::string, nc_color>& value) {
            w.print(point(1, y), c_light_gray, label);
            const int x = w.width() == 24 ? 9 : 14;
            trim_and_print(w, point(x, y), w.width() - x - 1, value.second, value.first);
        };
    auto pain = u.get_pain_description();
    if (pain.first.empty()) { pain = {_("None"), c_light_gray}; }
    field(1, _("Pain"), pain);
    auto thirst = u.get_thirst_description();
    if (thirst.first.empty()) { thirst = {_("Normal"), c_light_gray}; }
    field(2, _("Thirst"), thirst);
    auto rest = u.get_fatigue_description();
    if (rest.first.empty()) { rest = {_("Rested"), c_light_gray}; }
    field(3, _("Rest"), rest);
    field(4, _("Hunger"), u.get_hunger_description());
    const auto [color, heat] = temp_stat(u);
    field(5, _("Heat"), {heat, color});
    w.present();
}

struct threat_group {
    shared_ptr_fast<Creature> nearest;
    int distance;
    int count;
};

struct threat_summary {
    std::vector<threat_group> groups;
    int total = 0;
};

auto visible_threats(avatar& u) -> threat_summary {
    threat_summary result;
    std::unordered_map<const mtype*, size_t> by_type;
    for (const auto& contact : u.get_mon_visible().contacts) {
        if (contact.attitude != Attitude::A_HOSTILE) { continue; }
        const auto target = contact.subject.lock();
        if (!target || target->is_dead_state()) { continue; }
        ++result.total;
        const int distance = rl_dist(u.bub_pos(), target->bub_pos());
        // NPCs keep their individual names. Each monster type uses its nearest member.
        if (const auto* mon = dynamic_cast<const monster*>(target.get())) {
            const auto [it, added] = by_type.try_emplace(mon->type, result.groups.size());
            if (!added) {
                auto& group = result.groups[it->second];
                ++group.count;
                if (distance < group.distance) {
                    group.nearest = target;
                    group.distance = distance;
                }
                continue;
            }
        }
        result.groups.push_back({target, distance, 1});
    }
    std::ranges::stable_sort(result.groups, {}, &threat_group::distance);
    return result;
}

void hud_threats(const avatar& u, const threat_summary& threats, const text_grid& w) {
    hud_heading(w, _("Threats"), string_format(_("%d visible"), threats.total));
    const int capacity = w.height() - 1;
    const int groups = static_cast<int>(threats.groups.size());
    const int shown = groups > capacity && capacity > 1 ? capacity - 1 : std::min(groups, capacity);
    int remaining = threats.total;
    for (int i = 0; i < shown; ++i) {
        const auto& group = threats.groups[i];
        remaining -= group.count;
        const int y = i + 1;
        const auto dir = trim(
            direction_name_short(direction_from(u.bub_pos(), group.nearest->bub_pos())));
        const auto count = group.count > 1 ? string_format("×%d", group.count) : std::string();
        const int distance_end = w.width() - 4;
        const int count_x = distance_end - 4 - utf8_width(count);
        trim_and_print(w, point(3, y), count_x - 4, c_light_gray, group.nearest->get_name());
        w.print(point(count_x, y), c_light_blue, count);
        const auto color =
            group.distance <= 5 ? c_light_red
            : group.distance <= 10
                ? c_yellow
                : c_light_gray;
        w.print(point(distance_end - 3, y), color, string_format("%3d", group.distance));
        trim_and_print(w, point(distance_end + 1, y), 2, c_light_cyan, dir);
    }
    if (remaining && shown < capacity) {
        trim_and_print(
            w, point(1, shown + 1), w.width() - 2, c_light_blue, _("+%d more"), remaining);
    }
    w.present();
#if defined(TILES)
    for (int i = 0; i < shown; ++i) {
        hybrid_hud::draw_threat_icon(*threats.groups[i].nearest, w.origin() + point(0, i + 1));
    }
#endif
}

void hud_messages(avatar&, const text_grid& w) {
    hud_heading(w, _("Messages"));
    if (w.height() > 1) { Messages::display_messages(w, 1, 1, w.width() - 1, w.height() - 1); }
    w.present();
}

void hud_vehicle(avatar& u, const text_grid& w) {
    hud_heading(w, _("Vehicle"));
    w.present();
    draw_veh_compact(u, text_grid(w.origin() + point_south, point(w.width(), 2)));
}

void draw_bands(avatar& u) {
    using hybrid_hud::bottom_rows;
    using hybrid_hud::top_rows;
    const text_grid top(point_zero, point(TERMX, top_rows));
    const text_grid bottom(point(0, TERMY - bottom_rows), point(TERMX, bottom_rows));
    const auto band = menu_style::section_color();
    menu_style::fill_row(top, point_zero, TERMX, band);
    menu_style::fill_row(bottom, point_zero, TERMX, band);
    const auto underground = u.abs_pos().z() < 0;
    const auto& weather = get_weather();
    const auto clock =
        u.has_watch() ? to_string_time_of_day(calendar::turn)
        : underground
            ? _("???")
            : time_approx();
    const auto wind = get_local_windpower(
        weather.windspeed, ACTIVE_OVERMAP_BUFFER.ter(u.abs_omt_pos()), u.abs_pos(),
        weather.winddirection, g->is_sheltered(u.bub_pos()));
    const auto light = get_light_level(character_funcs::fine_detail_vision_mod(u));
    const auto narrow = TERMX < 100;
    const int sky = utf8_width(clock) + 4;
    const int wind_x = narrow ? 25 : 32;
    const int light_x = narrow ? 46 : 57;
    trim_and_print(top, point_east, sky - 2, band, clock);
    const auto temp = get_temp(u);
    const auto temp_x = wind_x - 2 - utf8_width(temp);
    trim_and_print(top, point(sky, 0), std::max(1, temp_x - sky - 1), band,
                   underground ? _("Underground") : weather.weather_id->name.translated());
    top.print(point(temp_x, 0), band, temp);
    trim_and_print(top, point(wind_x, 0), light_x - wind_x - 3, band,
                   narrow ? get_wind_desc(wind) : string_format(_("Wind %s"), get_wind_desc(wind)));
    top.print(point(light_x - 2, 0), band, get_wind_arrow(weather.winddirection));
    const auto safe =
        g->safe_mode == SAFE_MODE_STOP ? _("Stop")
        : g->safe_mode == SAFE_MODE_ON
            ? _("On")
            : _("Off");
    const auto safe_x = TERMX - 10;
    const auto power_x = u.has_max_power() ? safe_x - 12 : safe_x;
    trim_and_print(top, point(light_x, 0), power_x - light_x - 1, band,
                   string_format(_("Light %s"), light.first));
    if (u.has_max_power()) {
        trim_and_print(
            top, point(power_x, 0), 11, band, string_format(_("PWR %s"), power_stat(u).second));
    }
    top.print(point(safe_x, 0), band, _("Safe"));
    top.print(point(safe_x + 5, 0), g->safe_mode == SAFE_MODE_STOP ? c_light_red : safe_color(),
              safe);
    top.present();

    const auto move =
        u.movement_mode_is(CMM_RUN)      ? _("Run")
        : u.movement_mode_is(CMM_CROUCH) ? _("Crouch")
        : u.movement_mode_is(CMM_PRONE)
            ? _("Prone")
            : _("Walk");
    const auto start = TERMX - (narrow ? 41 : 47);
    bottom.print(point_east, band, _("Wield"));
    trim_and_print(bottom, point(7, 0), start - 9, c_white, character_funcs::fmt_wielded_weapon(u));
    trim_and_print(bottom, point(start, 0), 13, band, string_format(_("Move %s"), move));
    trim_and_print(
        bottom, point(start + 14, 0), 12, band, string_format(_("Speed %d"), u.get_speed()));
    trim_and_print(bottom, point(start + 27, 0), TERMX - start - 28, band,
                   string_format(_("Sound %s"), get_sound(u)));

    const input_context ctxt("DEFAULTMODE");
    int x = 1;
    const auto hint = [&](action_id act, const std::string& label) {
        const auto key = ctxt.key_bound_to(action_ident(act));
        if (key.empty()) { return; }
        const auto end = x + utf8_width(key) + 3 + utf8_width(label);
        if (end > TERMX) { return; }
        bottom.print(point(x, 1), c_light_cyan, "[" + key + "]");
        bottom.print(point(x + utf8_width(key) + 3, 1), c_light_gray, label);
        x = end + (narrow ? 2 : 4);
    };
    if (u.controlling_vehicle || g->remoteveh()) {
        hint(ACTION_CONTROL_VEHICLE, _("Controls"));
    } else if (u.primary_weapon().is_gun()) {
        hint(ACTION_FIRE, _("Fire"));
        hint(ACTION_RELOAD_ITEM, _("Reload"));
        hint(ACTION_WIELD, _("Wield"));
    } else {
        hint(ACTION_EXAMINE, _("Examine"));
        hint(ACTION_PICKUP, _("Pick up"));
        hint(ACTION_OPEN, _("Open"));
    }
    hint(ACTION_INVENTORY, _("Inventory"));
    hint(ACTION_MAP, _("Map"));
    hint(ACTION_HELP, _("Help"));
    bottom.present();
}

} // namespace

auto hybrid_hud::sidebar_width() -> int { return TERMX < 100 ? 24 : width; }
auto hybrid_hud::left_width() -> int {
    return get_option<std::string>("SIDEBAR_POSITION") == "left" ? sidebar_width() : 0;
}
auto hybrid_hud::right_width() -> int { return sidebar_width() - left_width(); }

namespace {
constexpr int health_rows = 5;
constexpr int condition_rows = 6;
constexpr int vehicle_rows = 3;
constexpr int min_threat_rows = 4;
constexpr int min_messages = 3;

auto available_rows() -> int {
    return TERMY - hybrid_hud::top_rows - hybrid_hud::bottom_rows - health_rows - condition_rows;
}

auto max_threat_rows() -> int { return std::clamp(available_rows() - 13, min_threat_rows, 11); }

} // namespace

auto hybrid_hud::map_rows() -> int {
    // Keep a minimum of six message lines on foot at standard sizes.
    const int remaining = available_rows() - max_threat_rows() - 7;
    return minimap_visible && remaining >= 6 ? std::min(remaining, 13) : 0;
}

void hybrid_hud::draw(avatar& u) {
    draw_bands(u);
    const auto columns = sidebar_width();
    const auto x = left_width() == 0 ? TERMX - columns : 0;
    int y = top_rows;
    const auto take = [&](int rows) {
        const text_grid w(point(x, y), point(columns, rows));
        y += rows;
        return w;
    };

    const auto vehicle = u.in_vehicle || g->remoteveh();
    const auto mana = show_mana(u);
    int space = available_rows() - (vehicle ? vehicle_rows : 0) - (mana ? 1 : 0);
    const auto threats = visible_threats(u);
    const int threat_rows = std::min(
        {1 + static_cast<int>(threats.groups.size()), max_threat_rows(),
         std::max(1, space - min_messages)});
    space -= threat_rows;
    // Built-in panels keep their order. Content can insert contextual widgets,
    // sharing the spare rows with the message log.
    struct widget_slot {
        std::string id;
        int order;
        int rows;
    };
    std::vector<widget_slot> widgets;
    int fixed_rows = 0;
    int flexible = 1;
    for (const auto& widget : cata::lua_sidebar_widgets::get_widgets()) {
        if (!widget.default_toggle || !should_render_lua_widget(widget)) { continue; }
        if (widget.height == -2) {
            ++flexible;
        } else {
            fixed_rows += widget.height;
        }
        widgets.push_back({widget.id, widget.order.value_or(5), widget.height});
    }
    if (widgets.size() > 1) { std::ranges::stable_sort(widgets, {}, &widget_slot::order); }
    int map = map_rows();
    if (space < map + min_messages + fixed_rows) { map = 0; }
    int spare = std::max(0, space - map - min_messages);
    const auto share = std::max(0, spare - fixed_rows) / flexible;
    for (auto& slot : widgets) {
        slot.rows = std::min(spare, slot.rows == -2 ? share : slot.rows);
        spare -= slot.rows;
    }
    const auto messages = std::min(min_messages, space) + spare;
    auto it = widgets.begin();
    const auto insert_widgets = [&](int before) {
        while (it != widgets.end() && it->order <= before) {
            const auto& slot = *it++;
            if (slot.rows <= 0) { continue; }
            const auto* widget = cata::lua_sidebar_widgets::find_widget(slot.id);
            if (widget) { draw_lua_widget_panel(*widget, take(slot.rows)); }
        }
    };
    insert_widgets(1);
    hud_health(u, take(health_rows));
    if (mana) {
        const auto w = take(1);
        const auto [color, value] = mana_stat(u);
        w.print(point_east, c_light_gray, _("Mana"));
        w.print(point(9, 0), color, value);
        w.present();
    }
    insert_widgets(2);
    hud_condition(u, take(condition_rows));
    insert_widgets(3);
    if (vehicle) { hud_vehicle(u, take(vehicle_rows)); }
    insert_widgets(4);
    hud_threats(u, threats, take(threat_rows));
    insert_widgets(5);
    hud_messages(u, take(messages));
    insert_widgets(std::numeric_limits<int>::max());
#if defined(TILES)
    if (map > 0) { draw_map(u, take(map)); }
#endif
}
