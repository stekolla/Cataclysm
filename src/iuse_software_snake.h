#pragma once

class text_grid;


class snake_game {
public:
    snake_game();
    void print_score(const text_grid& w_snake, int iScore);
    void print_header(const text_grid& w_snake, bool show_shortcut = true);
    void snake_over(const text_grid& w_snake, int iScore);
    int start_game();
};
