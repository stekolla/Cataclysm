#include "tiles/character_motion.h"

#if defined(TILES)

#    include "character.h"
#    include "character_id.h"
#    include "line.h"
#    include "options.h"
#    include "point.h"

#    include <chrono>
#    include <unordered_map>

namespace {
using animation_clock = std::chrono::steady_clock;
constexpr std::chrono::milliseconds step_duration(120);
constexpr std::chrono::milliseconds attack_duration(170);

struct motion_record {
    int direction = 4;
    animation_clock::time_point stride_until{};
    animation_clock::time_point attack_until{};
    bool aiming = false;
};

// Character IDs stay valid across map shifts and NPC unloads. Session setup and
// save restoration clear the records before IDs can refer to different actors.
std::unordered_map<int, motion_record> motion_by_character;

auto get_record(const Character& who) -> motion_record* {
    const auto id = who.getID();
    if (!id.is_valid()) { return nullptr; }
    const auto it = motion_by_character.find(id.get_value());
    return it == motion_by_character.end() ? nullptr : &it->second;
}

auto record_direction(const Character& who, int dx, int dy) -> motion_record* {
    const auto id = who.getID();
    if (!id.is_valid() || who.is_fake() || (dx == 0 && dy == 0)) { return nullptr; }
    motion_record& record = motion_by_character[id.get_value()];
    switch (direction_from(point(dx, dy))) {
        case direction::NORTH:
            record.direction = 0;
            break;
        case direction::NORTHEAST:
            record.direction = 1;
            break;
        case direction::EAST:
            record.direction = 2;
            break;
        case direction::SOUTHEAST:
            record.direction = 3;
            break;
        case direction::SOUTH:
            record.direction = 4;
            break;
        case direction::SOUTHWEST:
            record.direction = 5;
            break;
        case direction::WEST:
            record.direction = 6;
            break;
        case direction::NORTHWEST:
            record.direction = 7;
            break;
        default:
            break;
    }
    return &record;
}
} // namespace

namespace character_motion {

auto get(const Character& who) -> pose {
    pose result;
    const auto* record = get_record(who);
    bool striding = false;
    if (record) {
        result.direction = record->direction;
        result.attacking = record->aiming;
        if (get_option<bool>("ANIMATIONS")) {
            const auto now = animation_clock::now();
            striding = now < record->stride_until && !who.is_mounted();
            const bool attacking = now < record->attack_until;
            result.attacking |= attacking;
            result.transient = attacking;
        }
    }

    if (who.movement_mode_is(CMM_PRONE)) {
        result.stance = stance::prone;
    } else if (who.movement_mode_is(CMM_CROUCH)) {
        result.stance = stance::crouch;
    } else if (striding && !result.attacking) {
        result.stance = stance::stride;
        result.transient = true;
    }
    return result;
}

void step(const Character& who, const int dx, const int dy) {
    if (auto* record = record_direction(who, dx, dy)) {
        record->attack_until = {};
        record->stride_until = animation_clock::now() + step_duration;
    }
}

void attack(const Character& who, const int dx, const int dy) {
    if (auto* record = record_direction(who, dx, dy)) {
        record->stride_until = {};
        record->attack_until = animation_clock::now() + attack_duration;
    }
}

void aim(const Character& who, const int dx, const int dy) {
    if (auto* record = record_direction(who, dx, dy)) {
        record->aiming = true;
    } else {
        clear_aim(who);
    }
}

void clear_aim(const Character& who) {
    if (auto* record = get_record(who)) { record->aiming = false; }
}

void reset() { motion_by_character.clear(); }

} // namespace character_motion

#endif
