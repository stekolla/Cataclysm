#pragma once

#include <string>

class avatar;

namespace weather {
struct assessment {
    std::string conditions;
    std::string observation;
    std::string outlook;
    std::string details;
    std::string broadcast_age;
    std::string broadcast;
};

auto can_observe_sky(const avatar& observer) -> bool;
auto rain_exposure(const avatar& observer) -> std::string;
auto assess_local_weather(const avatar& observer) -> assessment;
} // namespace weather
