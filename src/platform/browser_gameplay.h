#pragma once

#include <functional>
#include <span>
#include <string>

namespace browser_gameplay {
enum class title_result { idle, created, restored };
bool enabled();
auto title(const std::function<std::string(const std::string&)>& new_game) -> title_result;
void gameplay();
void dialogue(const std::string& topic, std::span<const std::string> responses);
bool create_character();
bool mission_setup_active();
} // namespace browser_gameplay
