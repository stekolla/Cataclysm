#pragma once

#include <functional>
#include <span>
#include <string>

namespace browser_gameplay {
bool enabled();
bool title(const std::function<std::string(const std::string&)>& new_game);
void gameplay();
void dialogue(const std::string& topic, std::span<const std::string> responses);
bool create_character();
bool mission_setup_active();
} // namespace browser_gameplay
