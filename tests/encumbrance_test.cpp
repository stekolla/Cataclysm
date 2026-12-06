#include "avatar.h"
#include "bodypart.h"
#include "catch/catch.hpp"
#include "item.h"
#include "npc.h"
#include "type_id.h"

#include <algorithm>
#include <utility>

TEST_CASE("clothing layers add encumbrance penalties", "[data][encumbrance]") {
    avatar wearer;
    auto vest = item::spawn("vest");
    auto coat = item::spawn("greatcoat");
    const auto torso = body_part_torso.id();
    const auto vest_enc = vest->get_encumber(wearer, torso);
    const auto coat_enc = coat->get_encumber(wearer, torso);
    REQUIRE(vest->get_layer() < coat->get_layer());

    auto expected = vest_enc + coat_enc;
    SECTION("separate layers in order") {
        wearer.worn.push_back(std::move(vest));
        wearer.worn.push_back(std::move(coat));
    }
    SECTION("an inner layer put on last incurs a penalty") {
        wearer.worn.push_back(std::move(coat));
        wearer.worn.push_back(std::move(vest));
        expected += std::clamp(vest_enc, 2, 10);
    }
    SECTION("an additional item on the same layer incurs a bounded penalty") {
        const auto garment = GENERATE("karate_gi", "vest", "greatcoat");
        auto first = item::spawn(garment);
        const auto enc = first->get_encumber(wearer, torso);
        wearer.worn.push_back(std::move(first));
        wearer.worn.push_back(item::spawn(garment));
        expected = 2 * enc + std::clamp(enc, 2, 10);
    }
    wearer.reset_encumbrance();
    CHECK(wearer.encumb(body_part_torso) == expected);
}

TEST_CASE("clothing size is relative to the wearer", "[data][encumbrance]") {
    npc wearer;
    auto vest = item::spawn("vest");
    const auto normal = vest->get_encumber(wearer, body_part_torso.id());
    REQUIRE(normal > 0);
    auto expected = normal;
    SECTION("undersized clothing on a normal wearer") {
        vest->set_flag(flag_id("UNDERSIZE"));
        expected *= 3;
    }
    SECTION("a small wearer in normal clothing") {
        wearer.toggle_trait(trait_id("SMALL2"));
        expected *= 2;
    }
    SECTION("a small wearer in appropriately sized clothing") {
        wearer.toggle_trait(trait_id("SMALL2"));
        vest->set_flag(flag_id("UNDERSIZE"));
    }
    wearer.worn.push_back(std::move(vest));
    wearer.reset_encumbrance();
    CHECK(wearer.encumb(body_part_torso) == expected);
}
