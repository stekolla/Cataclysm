#pragma once

class Character;
class item;
class player;
class player_activity;

namespace weather_radio {
auto start(player& listener, item& radio) -> bool;
void restore(const player_activity& activity, const Character& listener);
} // namespace weather_radio
