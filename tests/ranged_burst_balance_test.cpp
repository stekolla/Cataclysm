#include "catch/catch.hpp"
#include "item.h"
#include "npc.h"
#include "ranged.h"
#include "type_id.h"

#include <utility>

TEST_CASE("burst penalties account for skill and effective recoil", "[data][ranged]") {
    auto shooter = npc{};
    auto gun = item::spawn("m249");
    gun->ammo_set(gun->ammo_default(), -1);
    const auto recoil = gun->gun_recoil(false);
    const auto unskilled = ranged::burst_penalty(shooter, *gun, recoil);
    REQUIRE(unskilled > 0);
    CHECK(ranged::burst_penalty(shooter, *gun, 0) == 0);

    shooter.set_skill_level(gun->gun_skill(), 5);
    const auto trained = ranged::burst_penalty(shooter, *gun, recoil);
    CHECK(trained < unskilled);
    CHECK(ranged::burst_penalty(shooter, *gun, gun->gun_recoil(true)) < trained);

    auto mod = item::spawn("suppressor");
    REQUIRE(gun->is_gunmod_compatible(*mod).success());
    gun->put_in(std::move(mod));
    CHECK(ranged::burst_penalty(shooter, *gun, gun->gun_recoil(false)) < trained);
}
