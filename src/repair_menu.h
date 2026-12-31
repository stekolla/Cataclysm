#pragma once
class avatar;
struct use_function;
class player;
class item;
class player_activity;
namespace repair_menu {
bool work_action(const use_function& use);
void pick(avatar& who, item& tool);
void open(avatar& who, item& target, item* tool = nullptr);
void modify_finish(player_activity* act, player* who);
item* workstation(const player_activity& act);
void discharge(const player_activity& act, item& tool, int original);
void do_turn(player_activity* act, player* who);
} // namespace repair_menu
