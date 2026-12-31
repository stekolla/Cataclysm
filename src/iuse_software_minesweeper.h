#pragma once

#include "point.h"

#include <map>

class text_grid;


class minesweeper_game {
private:
    bool check_win();
    void new_level();
    point max;
    point min;
    point level;
    point offset;
    int iBombs = 0;

    std::map<int, std::map<int, int>> mLevel;
    static constexpr int bomb = -1;

    enum reveal { unknown, flag, seen };

    std::map<int, std::map<int, reveal>> mLevelReveal;

public:
    int start_game();
    minesweeper_game();
};
