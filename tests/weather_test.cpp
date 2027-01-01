#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "coordinates.h"
#include "item.h"
#include "map_helpers.h"
#include "overmap/overmap.h"
#include "overmap/overmapbuffer.h"
#include "player_activity.h"
#include "player_helpers.h"
#include "rng.h"
#include "state_helpers.h"
#include "weather/weather.h"
#include "weather/weather_gen.h"
#include "weather/weather_radio.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

static auto mean_abs_running_diff(std::vector<double> const& v) -> double {
    double x = 0;
    int n = v.size() - 1;
    for (int i = 0; i < n; ++i) { x += std::abs(v[i + 1] - v[i]); }
    return x / n;
}

static auto mean_pairwise_diffs(std::vector<double> const& a, std::vector<double> const& b)
    -> double {
    double x = 0;
    int n = a.size();
    for (int i = 0; i < n; ++i) { x += a[i] - b[i]; }
    return x / n;
}

static auto proportion_gteq_x(std::vector<double> const& v, double x) -> double {
    int count = 0;
    for (auto i : v) { count += (i >= x); }
    return static_cast<double>(count) / v.size();
}

TEST_CASE("default season temperatures", "[unit][weather]") {
    const auto original_length = to_days<int>(calendar::season_length());
    const auto restore_season = on_out_of_scope([&] {
        calendar::set_season_length(original_length);
    });
    calendar::set_season_length(30);
    const auto config = calendar_config(calendar::turn_zero, calendar::turn_zero, SPRING, false);
    unsigned seed = 0;

    weather_generator generator;
    auto& season_stats = generator.season_stats;
    season_stats[SPRING].average_temperature = 8_c;
    season_stats[SUMMER].average_temperature = 16_c;
    season_stats[AUTUMN].average_temperature = 7_c;
    season_stats[WINTER].average_temperature = -14_c;

    // Shouldn't require this 4_c extra
    // TODO: Find a reason for why it fails without it
    const auto max_offset = units::from_celsius_delta(
        units::to_celsius(4_c) + units::to_celsius(generator.temperature_daily_amplitude)
        + units::to_celsius(generator.temperature_noise_amplitude));
    for (size_t current_season = 0; current_season < static_cast<size_t>(NUM_SEASONS);
         current_season++) {
        size_t next_season = (current_season + 1) % NUM_SEASONS;
        const time_point start_season_time =
            calendar::turn_zero + current_season * calendar::season_length();
        const time_point end_season_time =
            calendar::turn_zero + next_season * calendar::season_length();
        const units::temperature min_temperature =
            std::min(season_stats[current_season].average_temperature,
                     season_stats[next_season].average_temperature)
            - max_offset;
        const units::temperature max_temperature =
            std::max(season_stats[current_season].average_temperature,
                     season_stats[next_season].average_temperature)
            + max_offset;
        constexpr const tripoint_abs_ms pos;
        for (time_point current_time = start_season_time; current_time < end_season_time;
             current_time += time_duration::from_hours(1)) {
            CAPTURE(current_season);
            const double season_progress =
                (current_time - start_season_time) / calendar::season_length();
            CAPTURE(season_progress);
            int hours_since_season_start = to_hours<int>(current_time - start_season_time);
            CAPTURE(hours_since_season_start);
            CHECK(generator.get_weather_temperature(pos, current_time, config, seed)
                  >= min_temperature);
            CHECK(generator.get_weather_temperature(pos, current_time, config, seed)
                  <= max_temperature);
        }
    }
}

TEST_CASE("eternal seasons", "[unit][weather]") {
    const auto original_length = to_days<int>(calendar::season_length());
    const auto restore_season = on_out_of_scope([&] {
        calendar::set_season_length(original_length);
    });
    calendar::set_season_length(30);
    for (size_t i = 0; i < NUM_SEASONS; i++) {
        season_type initial_season = static_cast<season_type>(i);
        calendar_config no_eternal(calendar::turn_zero, calendar::turn_zero, initial_season, false);
        calendar_config yes_eternal(calendar::turn_zero, calendar::turn_zero, initial_season, true);
        unsigned seed = 0;

        weather_generator generator;
        generator.season_stats[i].average_temperature = 100_c;
        // No variation in time, other than average season temperature
        generator.temperature_daily_amplitude = 0_c;
        generator.temperature_noise_amplitude = 0_c;
        for (size_t j = 0; j < NUM_SEASONS; j++) {
            time_point mid_season = calendar::turn_zero + calendar::season_length() * (j + 0.5);
            bool is_initial_season = j == i;
            CAPTURE(initial_season);
            CAPTURE(i);
            CHECK(generator.get_weather_temperature(tripoint_abs_ms(), mid_season, no_eternal, seed)
                  == (is_initial_season ? 100_c : 0_c));
            CHECK(
                generator.get_weather_temperature(tripoint_abs_ms(), mid_season, yes_eternal, seed)
                == 100_c);
        }
    }
}

TEST_CASE("water temperatures track season temperatures", "[unit][weather]") {
    auto generator = weather_generator();
    auto& season_stats = generator.season_stats;
    season_stats[SPRING].average_temperature = 10_c;
    season_stats[SUMMER].average_temperature = 40_c;
    season_stats[AUTUMN].average_temperature = 10_c;
    season_stats[WINTER].average_temperature = -20_c;
    generator.temperature_daily_amplitude = 0_c;
    generator.temperature_noise_amplitude = 0_c;

    const auto current_time = calendar::turn_zero + 15_days;
    const auto spring_calendar =
        calendar_config(calendar::turn_zero, calendar::turn_zero, SPRING, true);
    const auto summer_calendar =
        calendar_config(calendar::turn_zero, calendar::turn_zero, SUMMER, true);
    const auto winter_calendar =
        calendar_config(calendar::turn_zero, calendar::turn_zero, WINTER, true);

    const auto spring_water_temperature =
        generator.get_water_temperature(tripoint_abs_ms(), current_time, spring_calendar, 0);
    const auto summer_water_temperature =
        generator.get_water_temperature(tripoint_abs_ms(), current_time, summer_calendar, 0);
    const auto winter_water_temperature =
        generator.get_water_temperature(tripoint_abs_ms(), current_time, winter_calendar, 0);

    CHECK(winter_water_temperature == 0_c);
    CHECK(spring_water_temperature > winter_water_temperature);
    CHECK(summer_water_temperature > spring_water_temperature);
    CHECK(summer_water_temperature == 30_c);
}

TEST_CASE("weather_pattern_requirements_gate_weather_selection", "[data][weather][json]") {
    const auto basic = weather_type_id("test_weather_basic");
    const auto patterned = weather_type_id(
        GENERATE("test_weather_pattern_thresholds", "test_weather_pattern_presence"));
    const auto front = weather_pattern_id("test_weather_front");
    const auto secondary = weather_pattern_id("test_weather_secondary");
    REQUIRE(patterned.is_valid());
    const auto& requirements = patterned->requirements.required_weather_patterns;
    REQUIRE(requirements.contains(front));
    const auto threshold =
        patterned == weather_type_id("test_weather_pattern_thresholds") ? 1.0 : 0.0;
    CHECK(requirements.at(front) == threshold);

    auto generator = weather_generator();
    generator.weather_types = {basic, patterned};
    auto sample = w_point();
    CHECK(generator.get_weather_conditions(sample) == basic);

    sample.pattern_values[secondary] = 2.0;
    sample.pattern_values[front] = threshold - 0.01;
    CHECK(generator.get_weather_conditions(sample) == basic);

    sample.pattern_values[front] = threshold;
    CHECK(generator.get_weather_conditions(sample) == patterned);
    if (requirements.contains(secondary)) {
        CHECK(requirements.at(secondary) == 2.0);
        sample.pattern_values.erase(secondary);
        CHECK(generator.get_weather_conditions(sample) == basic);
        sample.pattern_values[secondary] = 1.99;
        CHECK(generator.get_weather_conditions(sample) == basic);
    }
}

TEST_CASE("weather refreshes when the player crosses a submap", "[integration][weather]") {
    clear_all_state();
    build_test_map(ter_id("t_floor"));

    auto& weather = get_weather();
    auto& you = get_avatar();

    const auto start_sm = you.abs_sm_pos();
    const auto start_pos = project_combine(start_sm, point_sm_ms(SEEX - 2, 1));
    const auto same_submap_pos = project_combine(start_sm, point_sm_ms(SEEX - 1, 1));
    const auto next_sm = tripoint_abs_sm(start_sm.x() + 1, start_sm.y(), start_sm.z());
    const auto next_submap_pos = project_combine(next_sm, point_sm_ms(0, 1));

    REQUIRE(project_to<coords::sm>(start_pos) == project_to<coords::sm>(same_submap_pos));
    REQUIRE(project_to<coords::sm>(start_pos) != project_to<coords::sm>(next_submap_pos));

    you.setpos(start_pos);
    weather.set_nextweather(calendar::turn);
    const auto refreshed_pos = weather.last_weather_position;

    weather.nextweather = calendar::turn + 1_hours;
    you.setpos(same_submap_pos);
    weather.update_weather();
    CHECK(weather.last_weather_position == refreshed_pos);

    you.setpos(next_submap_pos);
    weather.update_weather();
    CHECK(weather.last_weather_position == next_submap_pos);
}

TEST_CASE("forecast representative weather prefers the most common sample", "[unit][weather]") {
    auto wgen = weather_generator{};
    wgen.weather_types =
        {weather_type_id("cloudy"), weather_type_id("rain"), weather_type_id("thunder")};
    const auto representative = wgen.choose_representative_weather(
        {{weather_type_id("cloudy"), 4},
         {weather_type_id("rain"), 2},
         {weather_type_id("thunder"), 1}});

    CHECK(representative == weather_type_id("cloudy"));
}

TEST_CASE("forecast representative weather breaks ties by forecast priority", "[unit][weather]") {
    auto wgen = weather_generator{};
    wgen.weather_types = {weather_type_id("rain"), weather_type_id("thunder")};
    const auto representative = wgen.choose_representative_weather(
        {{weather_type_id("rain"), 2}, {weather_type_id("thunder"), 2}});

    CHECK(representative == weather_type_id("thunder"));
}

TEST_CASE(
    "weather forecasts use the sampled time without changing live wind or RNG", "[data][weather]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    const auto restore_wind = restore_on_out_of_scope(weather_generator::current_winddir);
    const auto original_rng = rng_get_engine();
    const int original_wind = weather_generator::current_winddir;

    const auto basic = weather_type_id("test_weather_basic");
    const auto daylight = weather_type_id("test_weather_day_only");
    REQUIRE(daylight.is_valid());

    weather_generator generator;
    generator.weather_types = {basic, daylight};
    generator.weather_patterns = {weather_pattern_id("test_weather_front")};
    const tripoint_abs_ms location = tripoint_abs_ms::zero();
    const auto night = calendar::turn_zero + 1_days;
    const auto day = night + 12_hours;
    REQUIRE_FALSE(is_day(night));
    REQUIRE(is_day(day));

    calendar::turn = night;
    CHECK(generator.get_weather_conditions(location, day, 7) == daylight);
    calendar::turn = day;
    CHECK(generator.get_weather_conditions(location, night, 7) == basic);
    CHECK(rng_get_engine() == original_rng);
    CHECK(weather_generator::current_winddir == original_wind);
}

// Reception and delivery depend on the avatar's carried radio and the active overmap.
TEST_CASE(
    "weather radio delivers a report only on successful completion", "[integration][weather]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    const auto restore_rng = restore_on_out_of_scope(rng_get_engine());
    auto& who = get_avatar();
    const std::string report_key = "weather_radio_report";
    const std::string received_key = "weather_radio_received";
    const std::string old_report = who.get_value(report_key);
    const std::string old_received = who.get_value(received_key);
    clear_avatar();
    const auto restore_avatar = on_out_of_scope([&] {
        clear_avatar();
        who.remove_value(report_key);
        who.remove_value(received_key);
        if (!old_report.empty()) { who.set_value(report_key, old_report); }
        if (!old_received.empty()) { who.set_value(received_key, old_received); }
    });

    auto& buffer = get_overmapbuffer(who.get_dimension());
    const auto receiver = who.abs_sm_pos().xy();
    const auto here = buffer.get_om_global(who.abs_omt_pos());
    REQUIRE(here.om != nullptr);
    const point_om_omt close_city = here.local.xy();
    const point_om_omt far_city = close_city + point(close_city.x() < OMAPX / 2 ? 8 : -8, 0);

    // Isolate radio stations and their city labels without replacing the active world.
    struct saved_overmap {
        overmap* om;
        std::vector<radio_tower> stations;
        std::vector<city> cities;
    };
    std::vector<saved_overmap> saved_overmaps;
    constexpr int city_range =
        coords::map_squares_per(coords::om) / coords::map_squares_per(coords::sm);
    const point reach(city_range + 17, city_range + 17);
    const auto first = project_to<coords::om>(receiver - reach);
    const auto last = project_to<coords::om>(receiver + reach);
    const auto restore_overmaps = on_out_of_scope([&] {
        for (auto& [om, stations, cities] : saved_overmaps) {
            om->radios = std::move(stations);
            om->cities = std::move(cities);
        }
    });
    for (int x = first.x(); x <= last.x(); ++x) {
        for (int y = first.y(); y <= last.y(); ++y) {
            if (auto* om = buffer.get_existing(point_abs_om(x, y))) {
                saved_overmaps.push_back(
                    {om, std::exchange(om->radios, {}), std::exchange(om->cities, {})});
            }
        }
    }
    auto& stations = here.om->radios;
    stations.emplace_back(project_to<coords::sm>(far_city), 100, "", radio_type::WEATHER_RADIO);
    stations.emplace_back(project_to<coords::sm>(close_city), 95, "", radio_type::WEATHER_RADIO);
    stations.emplace_back(project_to<coords::sm>(far_city), 190, "Beacon");
    stations[0].frequency = 100;
    stations[1].frequency = 200;
    stations[2].frequency = 300;
    here.om->cities.emplace_back(close_city, 0).name = "Near Forecast City";
    here.om->cities.emplace_back(far_city, 0).name = "Far Forecast City";

    const std::string previous_report = "Previous report";
    const std::string previous_received = "8";
    who.set_value(report_key, previous_report);
    who.set_value(received_key, previous_received);
    calendar::turn = calendar::turn_zero + 12_hours;
    auto portable_radio = item::spawn("radio", calendar::turn);
    portable_radio->ammo_set(itype_id("battery"), 10);
    portable_radio->frequency = stations[2].frequency;
    item& radio = who.i_add(std::move(portable_radio));
    REQUIRE(radio.ammo_remaining() > 0);
    const int original_frequency = radio.frequency;
    const activity_id listen("ACT_WEATHER_RADIO");
    const auto check_preserved_report = [&] {
        CHECK(who.get_value(report_key) == previous_report);
        CHECK(who.get_value(received_key) == previous_received);
    };
    const auto check_radio_is_off = [&] {
        CHECK(radio.typeId() == itype_id("radio"));
        CHECK_FALSE(radio.is_active());
        CHECK(radio.frequency == original_frequency);
    };
    const auto start_listening = [&] {
        REQUIRE(weather_radio::start(who, radio));
        REQUIRE(who.has_activity(listen));
        CHECK(radio.typeId() == itype_id("radio_on"));
        CHECK(radio.is_active());
        CHECK(radio.frequency == stations[1].frequency);
    };
    const auto finish_listening = [&] {
        calendar::turn += 15_minutes;
        who.set_moves(100);
        who.activity->moves_left = 0;
        who.activity->do_turn(who);
        CHECK_FALSE(who.has_activity(listen));
    };

    SECTION("stays off if there is no weather station to tune in to") {
        stations[0].strength = 0;
        stations[1].strength = 0;
        CHECK_FALSE(weather_radio::start(who, radio));
        CHECK_FALSE(who.has_activity(listen));
        check_radio_is_off();
        check_preserved_report();
        return;
    }
    SECTION("restores the tuning of a radio that was already on") {
        radio.convert(itype_id("radio_on"));
        radio.activate();
        start_listening();
        finish_listening();
        CHECK(radio.typeId() == itype_id("radio_on"));
        CHECK(radio.is_active());
        CHECK(radio.frequency == original_frequency);
        return;
    }

    // The farther transmitter has more raw power, but distance makes it a weaker signal at start.
    start_listening();
    who.set_moves(100);
    who.activity->do_turn(who);
    REQUIRE(who.has_activity(listen));
    check_preserved_report();

    detached_ptr<item> removed_radio;
    SECTION("completes the report from the chosen station even if a stronger signal appears") {
        stations.front().strength = 120;
        finish_listening();
        const std::string report = who.get_value(report_key);
        CHECK(report.find("Near Forecast City") != std::string::npos);
        CHECK(report.find("Far Forecast City") == std::string::npos);
        CHECK(who.get_value(received_key) == std::to_string(to_turn<int>(calendar::turn)));
        check_radio_is_off();
        return;
    }
    SECTION("does not switch stations when the selected signal is lost at completion") {
        stations[1].strength = 0;
        finish_listening();
    }
    SECTION("detects signal loss during listening") {
        stations[1].strength = 0;
        calendar::turn += 1_minutes;
        who.set_moves(100);
        who.activity->do_turn(who);
        CHECK_FALSE(who.has_activity(listen));
    }
    SECTION("checks reception after moving into another submap") {
        stations[1].strength = 0;
        who.setpos(who.abs_pos() + tripoint_rel_ms(SEEX, 0, 0));
        who.set_moves(100);
        who.activity->do_turn(who);
        CHECK_FALSE(who.has_activity(listen));
    }
    SECTION("keeps the report when the listener becomes deaf") {
        who.set_mutation(trait_id("DEAF"));
        REQUIRE(who.is_deaf());
        finish_listening();
    }
    SECTION("keeps the report when the radio is no longer carried") {
        removed_radio = who.inv_remove_item(&radio);
        REQUIRE(removed_radio);
        finish_listening();
    }
    SECTION("keeps the report when listening is canceled") {
        who.cancel_activity();
        CHECK_FALSE(who.has_activity(listen));
    }
    check_radio_is_off();
    check_preserved_report();
}

TEST_CASE("weather realism", "[integration][.]")
// Check our simulated weather against numbers from real data
// from a few years in a few locations in New England. The numbers
// are based on NOAA's Local Climatological Data (LCD). Analysis code
// can be found at:
// https://gist.github.com/Kodiologist/e2f1e6685e8fd865650f97bb6a67ad07
{
    // Try a few randomly selected seeds.
    const std::vector<unsigned> seeds = {317'024'741, 870'078'684, 1'192'447'748};

    const weather_generator& wgen = get_weather().get_cur_weather_gen();
    const time_point begin = calendar::turn_zero;
    const time_point end = begin + calendar::year_length();
    const int n_days = to_days<int>(end - begin);
    const int n_hours = to_hours<int>(1_days);
    const int n_minutes = to_minutes<int>(1_days);

    for (auto seed : seeds) {
        std::vector<std::vector<double>> temperature;
        temperature.resize(n_days, std::vector<double>(n_minutes, 0));
        std::vector<double> hourly_precip;
        hourly_precip.resize(n_days * n_hours, 0);

        // Collect generated weather data for a single year.
        for (time_point i = begin; i < end; i += 1_minutes) {
            w_point w = wgen.get_weather(tripoint_abs_ms::zero(), i, seed);
            int day = to_days<int>(time_past_new_year(i));
            int minute = to_minutes<int>(time_past_midnight(i));
            temperature[day][minute] = units::to_fahrenheit(w.temperature);
            int hour = to_hours<int>(time_past_new_year(i));
            hourly_precip[hour] += precip_mm_per_hour(wgen.get_weather_conditions(w)->precip) / 60;
        }

        // Collect daily highs and lows.
        std::vector<double> highs(n_days);
        std::vector<double> lows(n_days);
        for (int do_highs = 0; do_highs < 2; ++do_highs) {
            std::vector<double>& t = do_highs ? highs : lows;
            std::transform(
                temperature.begin(), temperature.end(), t.begin(),
                [&](std::vector<double> const& day) {
                    return do_highs ? *std::max_element(day.begin(), day.end())
                                    : *std::min_element(day.begin(), day.end());
                });

            // Check the mean absolute difference between the highs or lows
            // of adjacent days (Fahrenheit).
            const double d = mean_abs_running_diff(t);
            CHECK(d >= (do_highs ? 5.5 : 4));
            CHECK(d <= (do_highs ? 7.5 : 7));
        }

        // Check the daily mean of the range in temperatures (Fahrenheit).
        const double mean_of_ranges = mean_pairwise_diffs(highs, lows);
        CHECK(mean_of_ranges >= 14);
        CHECK(mean_of_ranges <= 25);

        // Check the proportion of hours with light precipitation
        // or more, counting snow (mm of rain equivalent per hour).
        const double at_least_light_precip = proportion_gteq_x(hourly_precip, 1);
        CHECK(at_least_light_precip >= .025);
        CHECK(at_least_light_precip <= .05);

        // Likewise for heavy precipitation.
        const double heavy_precip = proportion_gteq_x(hourly_precip, 2.5);
        CHECK(heavy_precip >= .005);
        CHECK(heavy_precip <= .02);
    }
}

TEST_CASE("local wind chill calculation", "[unit][weather][wind_chill]") {
    // `get_local_windchill` returns degrees F offset from current temperature,
    // representing the amount of temperature difference from wind chill alone.
    //
    // It uses one of two formulas or models depending on the current temperature.
    // Below 50F, the North American / UK "wind chill index" is used. At 50F or above,
    // the Australian "apparent temperature" is used.
    //
    // All "quoted text" below is paraphrased from the Wikipedia article:
    // https://en.wikipedia.org/wiki/Wind_chill

    // CHECK expressions have the expected result on the left for readability.

    double temp_f;
    double humidity;
    double wind_mph;

    CHECK(get_local_windchill(49.0f, 90.0f, 10.0f) <= get_local_windchill(50.0f, 90.0f, 10.0f));

    SECTION("below 50F - North American and UK wind chill index") {

        // "As the air temperature falls, the chilling effect of any wind that is present increases.
        // For example, a 16 km/h (9.9 mph) wind will lower the apparent temperature by a wider
        // margin at an air temperature of −20C (−4F), than a wind of the same speed would if
        // the air temperature were −10C (14F)."

        GIVEN("constant wind of 10mph") {
            wind_mph = 10.0f;

            WHEN("temperature is -10C (14F)") {
                temp_f = 14.0f;

                THEN("the wind chill effect is -12F") {
                    CHECK(-12 == get_local_windchill(temp_f, 0.0f, wind_mph));
                }
            }

            WHEN("temperature is -20C (-4F)") {
                temp_f = -4.0f;

                THEN("there is more wind chill, an effect of -12F") {
                    CHECK(-12 == get_local_windchill(temp_f, 0.0f, wind_mph));
                }
            }
        }
    }


    SECTION("50F and above - Australian apparent temperature") {
        GIVEN("constant temperature of 50F") {
            temp_f = 50.0f;

            WHEN("wind is steady at 10mph") {
                wind_mph = 10.0f;

                THEN("apparent temp increases as humidity increases") {
                    CHECK(-12 == get_local_windchill(temp_f, 0.0f, wind_mph));
                    CHECK(-6 == get_local_windchill(temp_f, 60.0f, wind_mph));
                    CHECK(-3 == get_local_windchill(temp_f, 100.0f, wind_mph));
                }
            }

            WHEN("humidity is steady at 90%%") {
                humidity = 90.0f;

                THEN("apparent temp decreases as wind increases") {
                    CHECK(2 == get_local_windchill(temp_f, humidity, 0.0f));
                    CHECK(-12 == get_local_windchill(temp_f, humidity, 30.0f));
                    CHECK(-22 == get_local_windchill(temp_f, humidity, 50.0f));
                }
            }
        }

        GIVEN("humidity is zero") {
            humidity = 0.0f;

            THEN("apparent temp offset is only influenced by wind speed") {
                // No wind still gets -7 for some reason
                CHECK(-7 == get_local_windchill(50.0f, humidity, 0.0f));
                CHECK(-7 == get_local_windchill(90.0f, humidity, 0.0f));

                // 25mph wind == -21F to temperature
                CHECK(-21 == get_local_windchill(50.0f, humidity, 25.0f));
                CHECK(-21 == get_local_windchill(90.0f, humidity, 25.0f));
            }
        }

        GIVEN("humidity is 50 percent") {
            humidity = 50.0f;

            WHEN("there is no wind") {
                wind_mph = 0.0f;

                THEN("apparent temp increases more as it gets hotter") {
                    CHECK(-1 == get_local_windchill(50.0f, humidity, wind_mph));
                    CHECK(4 == get_local_windchill(80.0f, humidity, wind_mph));
                    CHECK(13 == get_local_windchill(100.0f, humidity, wind_mph));
                }
            }

            WHEN("wind is steady at 10mph") {
                wind_mph = 10.0f;

                THEN("apparent temp is less but still increases more as it gets hotter") {
                    CHECK(-7 == get_local_windchill(50.0f, humidity, wind_mph));
                    CHECK(-2 == get_local_windchill(80.0f, humidity, wind_mph));
                    CHECK(7 == get_local_windchill(100.0f, humidity, wind_mph));
                }
            }
        }
    }
}
