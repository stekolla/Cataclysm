#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"

TEST_CASE("time_duration_to_string", "[unit][calendar]") {
    const auto original_length = to_days<int>(calendar::season_length());
    const auto original_config = calendar::config;
    const auto restore_calendar = on_out_of_scope([&] {
        calendar::set_season_length(original_length);
        calendar::set_calendar_config(original_config);
    });
    calendar::set_season_length(91);
    calendar::set_eternal_season(false);
    CHECK(to_string(10_seconds) == "10 seconds");
    CHECK(to_string(60_seconds) == "1 minute");
    CHECK(to_string(70_seconds) == "1 minute and 10 seconds");
    CHECK(to_string(60_minutes) == "1 hour");
    CHECK(to_string(70_minutes) == "1 hour and 10 minutes");
    CHECK(to_string(24_hours) == "1 day");
    CHECK(to_string(24_hours + 1_seconds) == "1 day and 1 second");
    CHECK(to_string(25_hours) == "1 day and 1 hour");
    CHECK(to_string(25_hours + 1_seconds) == "1 day and 1 hour");
    CHECK(to_string(7_days) == "1 week");
    CHECK(to_string(8_days) == "1 week and 1 day");
}

TEST_CASE("time_duration_to_string_eternal_season", "[unit][calendar]") {
    const auto original_config = calendar::config;
    const auto restore_calendar = on_out_of_scope([&] {
        calendar::set_calendar_config(original_config);
    });
    calendar::set_eternal_season(true);
    CHECK(to_string(7_days) == "1 week");
    CHECK(to_string(8_days) == "1 week and 1 day");
    CHECK(to_string(91_days) == "13 weeks");
    CHECK(to_string(92_days) == "13 weeks and 1 day");
    CHECK(to_string(99_days) == "14 weeks and 1 day");
    CHECK(to_string(364_days) == "52 weeks");
    CHECK(to_string(365_days) == "52 weeks and 1 day");
    CHECK(to_string(465_days) == "66 weeks and 3 days");
    CHECK(to_string(3650_days) == "521 weeks and 3 days");
}

TEST_CASE("time_point_to_string", "[integration][calendar]") {
    CHECK(to_string(calendar::turn_zero) == "Year 1, Spring, day 1 12:00:00AM");
}
