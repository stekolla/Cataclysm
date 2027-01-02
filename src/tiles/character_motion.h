#pragma once

class Character;

namespace character_motion {

enum class stance {
    stand,
    stride,
    crouch,
    prone,
};

struct pose {
    // Atlas directions run clockwise from north.
    int direction = 4;
    character_motion::stance stance = character_motion::stance::stand;
    bool attacking = false;
    // The map should keep refreshing until a brief stride or attack expires.
    bool transient = false;
};

#if defined(TILES)
auto get(const Character& who) -> pose;
void step(const Character& who, int dx, int dy);
void attack(const Character& who, int dx, int dy);
void aim(const Character& who, int dx, int dy);
void clear_aim(const Character& who);
void reset();
#else
inline void step(const Character&, int, int) {}
inline void attack(const Character&, int, int) {}
inline void aim(const Character&, int, int) {}
inline void clear_aim(const Character&) {}
inline void reset() {}
#endif

} // namespace character_motion
