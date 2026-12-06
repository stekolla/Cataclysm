#include "catch/catch.hpp"
#include "item.h"
#include "npc.h"
#include "ranged.h"
#include "type_id.h"

TEST_CASE("unskilled_burst_no_mods", "[integration][ranged][balance]") {
    auto shooter = npc{};
    auto gun = item::spawn("m249");
    gun->ammo_set(gun->ammo_default(), -1);
    const auto recoil = gun->gun_recoil(false);
    const auto unskilled = ranged::burst_penalty(shooter, *gun, recoil);
    REQUIRE(unskilled > 0);
    CHECK(ranged::burst_penalty(shooter, *gun, 0) == 0);

    shooter.set_skill_level(gun->gun_skill(), 5);
    CHECK(ranged::burst_penalty(shooter, *gun, recoil) < unskilled);
}

TEST_CASE("average_burst_bipod", "[integration][ranged][balance]") {
    auto shooter = npc{};
    auto gun = item::spawn("m249");
    gun->ammo_set(gun->ammo_default(), -1);
    CHECK(ranged::burst_penalty(shooter, *gun, gun->gun_recoil(true))
          < ranged::burst_penalty(shooter, *gun, gun->gun_recoil(false)));
}

TEST_CASE("average_burst_modded", "[integration][ranged][balance]") {
    auto shooter = npc{};
    auto gun = item::spawn("m249");
    gun->ammo_set(gun->ammo_default(), -1);
    const auto unmodified = ranged::burst_penalty(shooter, *gun, gun->gun_recoil(false));
    auto mod = item::spawn("suppressor");
    REQUIRE(gun->is_gunmod_compatible(*mod).success());
    gun->put_in(std::move(mod));
    CHECK(ranged::burst_penalty(shooter, *gun, gun->gun_recoil(false)) < unmodified);
}
