#include "calendar.h"
#include "catch/catch.hpp"
#include "item.h"
#include "npctrade.h"

// https://github.com/cataclysmbn/Cataclysm-BN/issues/6986
TEST_CASE("low_price_materials_not_free", "[integration][npc][trade][pricing]") {
    auto material = item{"solder_wire", calendar::turn, 200};
    const auto price = material.price(true);
    REQUIRE(price > 0);
    REQUIRE(price < material.charges);
    const auto pricing = item_pricing{{&material}, price, 1};
    CHECK(pricing.price > 0);
    CHECK(item("solder_wire", calendar::turn, 1).price(true) > 0);
}
