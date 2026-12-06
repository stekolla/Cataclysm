#include "bodypart.h"
#include "catch/catch.hpp"
#include "monster.h"
#include "mtype.h"
#include "utils/scoped_rng.h"

TEST_CASE("relative attacker size affects melee body-part selection", "[data][melee]") {
    auto defender_type = mtype{};
    defender_type.size = creature_size::medium;
    auto defender = monster{};
    defender.type = &defender_type;
    auto attacker_type = mtype{};
    auto attacker = monster{};
    attacker.type = &attacker_type;

    const auto head_hits = [&](creature_size size) {
        attacker_type.size = size;
        const auto draws = scoped_rng(1);
        auto hits = 0;
        for (int i = 0; i < 32; ++i) {
            if (defender.select_body_part(&attacker, 100) == bodypart_str_id("head")) { ++hits; }
        }
        return hits;
    };
    const auto smaller = head_hits(creature_size::small);
    const auto equal = head_hits(creature_size::medium);
    const auto larger = head_hits(creature_size::large);
    CHECK(smaller == 0);
    CHECK(smaller < equal);
    CHECK(equal < larger);
}
