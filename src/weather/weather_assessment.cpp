#include "weather_assessment.h"

#include "activity_time_cadence.h"
#include "avatar.h"
#include "calendar.h"
#include "flag.h"
#include "game.h"
#include "item.h"
#include "map/map.h"
#include "overmap/overmapbuffer.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "units_utility.h"
#include "weather.h"

#include <algorithm>
#include <array>

namespace weather {
namespace {
const skill_id survival("survival");

auto describe_temperature(units::temperature t) -> std::string {
    if (t <= 0_c) { return _("Freezing"); }
    if (t < 10_c) { return _("Cold"); }
    if (t < 16_c) { return _("Cool"); }
    if (t < 24_c) { return _("Mild"); }
    if (t < 30_c) { return _("Warm"); }
    return _("Hot");
}

// Follow the same five-minute boundaries as the live weather manager. Describe
// the first change, rounding its upper time bound up to the observer's precision.
void add_outlook(assessment& result, const avatar& observer, bool pressure, bool humidity) {
    const int skill = std::clamp(observer.get_skill_level(survival), 0, 10);
    if (skill == 0) { return; }
    constexpr std::array<int, 6> horizons{0, 30, 60, 120, 180, 240};
    const int tier = (skill + 1) / 2;
    const int instruments = static_cast<int>(pressure) + static_cast<int>(humidity);
    // Each instrument extends the horizon by a quarter, in complete 15-minute windows.
    const int bonus = (horizons[tier] * instruments / 60) * 15;
    const int minutes = horizons[tier] + bonus;
    const int resolution = tier + instruments >= 6 ? 15 : tier + instruments >= 3 ? 30 : 60;
    const auto now = calendar::turn;
    const auto step = activity_time_cadence::weather_refresh();
    const int step_turns = to_turns<int>(step);
    const auto first = time_point::from_turn((to_turn<int>(now) / step_turns + 1) * step_turns);
    const auto limit = now + time_duration::from_minutes(minutes);
    const auto here = observer.abs_pos();
    auto previous = get_weather().weather_id;
    const auto interval = time_duration::from_minutes(resolution);
    std::string later;
    for (auto when = first; when <= limit; when += step) {
        const auto next = current_weather(here, when);
        if (next == previous) { continue; }
        previous = next;
        const int blocks = 1 + (to_turns<int>(when - now) - 1) / to_turns<int>(interval);
        const auto until = std::min(limit - now, interval * blocks);
        const auto change =
            blocks == 1
                ? string_format(_("%1$s within %2$s."), next->name.translated(), to_string(until))
                : string_format(_("%1$s in %2$d–%3$d min."), next->name.translated(),
                                (blocks - 1) * resolution, to_minutes<int>(until));
        if (result.outlook.empty()) {
            result.outlook = change;
        } else {
            later += "\n" + change;
        }
    }
    if (result.outlook.empty()) {
        result.outlook = string_format(_("Steady for the next %s."), to_string(limit - now));
    } else if (!later.empty()) {
        result.details += "\n\n" + std::string(_("Further changes at this location")) + later;
    }
}
} // namespace

auto can_observe_sky(const avatar& observer) -> bool {
    return !observer.is_blind() && !observer.is_underwater()
        && !is_sheltered(get_map(), observer.bub_pos());
}

auto rain_exposure(const avatar& observer) -> std::string {
    if (!get_weather().weather_id->rains || observer.is_underwater()
        || is_sheltered(get_map(), observer.bub_pos())) {
        return {};
    }
    if (observer.has_trait(trait_id("FEATHERS"))) { return _("Your feathers shed the rain."); }
    if (observer.primary_weapon().has_flag(flag_RAIN_PROTECT)) {
        return _("What you're holding keeps the rain off you.");
    }
    if (observer.worn_with_flag(flag_RAINPROOF)) { return _("Your rain gear slows the soaking."); }
    return _("You could get soaked if you stay out in this rain.");
}

auto assess_local_weather(const avatar& observer) -> assessment {
    assessment result;
    if (const auto turn = observer.get_value_as_int("weather_radio_received")) {
        result.broadcast = observer.get_value("weather_radio_report");
        if (!result.broadcast.empty()) {
            const auto age = calendar::turn - time_point::from_turn(*turn);
            result.broadcast_age =
                age >= 72_hours ? _("Radio forecast expired")
                : age < 1_minutes
                    ? _("Radio forecast just received")
                    : string_format(_("Radio forecast · %s ago"), to_string_clipped(age));
        }
    }
    const auto& manager = get_weather();
    const auto& precise = manager.get_precise();
    const auto pos = observer.abs_pos();
    const auto temp = manager.get_temperature(pos);
    const bool visible = can_observe_sky(observer);
    const bool sheltered = is_sheltered(get_map(), observer.bub_pos());
    const bool pressure = observer.has_item_with_flag(flag_BAROMETER);
    const bool humidity = observer.has_item_with_flag(flag_HYGROMETER);
    const bool meter = observer.has_item_with_flag(flag_WINDMETER);
    const bool measured =
        observer.has_item_with_flag(flag_THERMOMETER)
        || observer.has_enchantment_flag(enchantment_flag_id("THERMOMETER"));
    const auto id = manager.weather_id;
    const auto label =
        visible                    ? id->name.translated()
        : pos.z() < 0              ? _("Underground")
        : observer.is_underwater() ? _("Underwater")
        : sheltered                ? _("Sheltered")
                                   : _("Sky unseen");
    result.conditions = string_format(
        _("%1$s · %2$s"), label, measured ? print_temperature(temp) : describe_temperature(temp));
    if (!sheltered && !observer.is_underwater()) {
        const auto& terrain =
            get_overmapbuffer(observer.get_dimension()).ter(observer.abs_omt_pos());
        const double wind =
            get_local_windpower(manager.windspeed, terrain, pos, manager.winddirection);
        const auto speed =
            meter ? string_format(
                        _("%.1f %s"), convert_velocity(static_cast<int>(wind * 100), VU_WIND),
                        velocity_units(VU_WIND))
                  : get_wind_desc(wind);
        result.conditions +=
            "\n"
            + (wind > 0 ? string_format(
                              _("%1$s from %2$s"), speed, get_shortdirstring(manager.winddirection))
                        : speed);
        if (meter) {
            const double air = units::to_fahrenheit(temp);
            result.details += string_format(
                _("Feels like %s\n"),
                print_temperature(air + get_local_windchill(air, precise.humidity, wind)));
        }
        if (wind < manager.windspeed) {
            result.observation = _("The wind is weaker here.");
            result.details += _("Local cover reduces wind chill.\n");
        }
    }
    if (humidity) {
        result.details += string_format(
            _("Humidity: %s\n"),
            print_humidity(get_local_humidity(precise.humidity, id, sheltered)));
    }
    if (pressure) {
        result.details += string_format(_("Pressure: %s\n"), print_pressure(precise.pressure));
    }
    if (!visible) {
        result.observation = _("You can't see the sky from here.");
        if (sheltered) {
            result.details += _("Shelter blocks the wind and keeps precipitation off you.");
        }
        return result;
    }
    if (!result.details.empty()) { result.details += "\n"; }
    if (id->sound_attn > 0) {
        if (!observer.is_deaf()) {
            result.observation =
                id->rains ? _("Rain muffles footsteps on both sides.")
                          : _("Snow muffles footsteps on both sides.");
        }
        result.details += _(
            "Quiet steps are harder for creatures to hear. Running and gunfire can still give you away.\n\n");
    }
    if (id->sight_penalty > 1.0f) {
        if (result.observation.empty()) {
            result.observation = _("Distant shapes are harder to see.");
        }
        result.details += _(
            "Precipitation cuts visibility outdoors. You may miss approaching threats.\n\n");
    }
    if (id->rains) {
        result.details += _(
            "Rain washes away scent faster outdoors and can fill exposed collectors.");
        result.details += "\n\n" + rain_exposure(observer);
    } else if (id->sun_intensity == sun_intensity_type::high) {
        if (result.observation.empty()) { result.observation = _("The sunlight is bright."); }
        result.details += _("Bright sunlight can cause glare. Sunglasses help protect your eyes.");
    }
    if (id->precip == precip_class::none && id->sun_intensity != sun_intensity_type::high) {
        result.details +=
            id->light_modifier < 0
                ? _("Clouds reduce daylight and solar output.")
                : _("There is no precipitation to obscure your view or mask sounds.");
    }
    add_outlook(result, observer, pressure, humidity);
    return result;
}
} // namespace weather
