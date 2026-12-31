#include "../src/map/map.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "coordinates.h"
#include "item.h"
#include "map_helpers.h"
#include "monster.h"
#include "player_helpers.h"
#include "state_helpers.h"
#include "type_id.h"

#include <memory>

namespace {

const auto effect_downed = efftype_id("downed");

} // namespace

TEST_CASE("creature_in_field", "[integration][monster],[field]") {
    clear_all_state();
    static const tripoint_bub_ms target_location{5, 5, 0};
    map& here = get_map();
    GIVEN("An acid field") {
        here.add_field(target_location, field_type_id("fd_acid"));
        WHEN("a monster stands on it") {
            monster& test_monster = spawn_test_monster("mon_zombie", target_location);
            REQUIRE(test_monster.get_hp() == test_monster.get_hp_max());
            THEN("the monster takes damage") {
                here.creature_in_field(test_monster);
                CHECK(test_monster.get_hp() < test_monster.get_hp_max());
            }
        }
        WHEN("A monster in a vehicle stands in it") {
            here.add_vehicle(vproto_id("handjack"), target_location, 0_degrees);
            monster& test_monster = spawn_test_monster("mon_zombie", target_location);
            REQUIRE(test_monster.get_hp() == test_monster.get_hp_max());
            THEN("the monster doesn't take damage") {
                here.creature_in_field(test_monster);
                CHECK(test_monster.get_hp() == test_monster.get_hp_max());
            }
        }
    }
}

// Field application needs a live map and registered occupants to exercise both contact paths.
TEST_CASE("spore_contact_is_counted_once_per_turn", "[integration][field]") {
    clear_all_state();
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto& here = get_map();
    const auto live = field_type_id("fd_fungal_burst");
    const auto dust = field_type_id("fd_fungal_dust");

    SECTION("overlapping fields and repeated field processing share one survivor dose") {
        auto& you = get_avatar();
        const auto dose = efftype_id("fungal_burst_exposure");
        REQUIRE(here.add_field(you.bub_pos(), live, 1));
        REQUIRE(here.add_field(you.bub_pos(), dust, 1));
        here.creature_in_field(you);
        REQUIRE(you.get_effect_int(dose) == 1);
        calendar::turn += 1_turns;
        here.creature_in_field(you);
        CHECK(you.get_effect_int(dose) == 2);
    }

    SECTION("only consecutive turns in live spores transform a host") {
        const auto pos = tripoint_bub_ms(5, 5, 0);
        auto& host = spawn_test_monster("mon_zombie", pos);
        const auto original = host.type;
        REQUIRE(here.add_field(pos, live, 1));
        here.creature_in_field(host);
        here.creature_in_field(host);
        REQUIRE(host.type == original);
        here.remove_field(pos, live);
        REQUIRE(here.add_field(pos, dust, 1));
        calendar::turn += 1_turns;
        here.creature_in_field(host);
        REQUIRE(host.type == original);
        calendar::turn += 1_turns;
        REQUIRE(here.add_field(pos, live, 1));
        here.creature_in_field(host);
        REQUIRE(host.type == original);
        calendar::turn += 1_turns;
        here.creature_in_field(host);
        CHECK(host.type != original);
    }
}

TEST_CASE("noslip clothing prevents field-based slipping", "[integration][avatar],[field]") {
    clear_all_state();

    auto& here = get_map();
    auto& you = get_avatar();
    const auto field_test_fd_slip = field_type_id("test_fd_slip");
    you.setpos(tripoint_bub_ms(5, 5, 0));
    // Moving the avatar recenters the map, so read its local position afterward.
    const auto target_location = you.bub_pos();

    SECTION("slippery fields down the avatar without noslip footwear") {
        REQUIRE(here.add_field(target_location, field_test_fd_slip));

        here.creature_in_field(you, /*movement_only=*/true);

        CHECK(you.has_effect(effect_downed));
    }

    SECTION("noslip footwear blocks the downed effect from slippery fields") {
        REQUIRE_FALSE(you.wear_item(item::spawn("test_noslip_boots"), false));
        REQUIRE(here.add_field(target_location, field_test_fd_slip));

        here.creature_in_field(you, /*movement_only=*/true);

        CHECK_FALSE(you.has_effect(effect_downed));
    }

    SECTION("noslip enchantments block the downed effect from slippery fields") {
        REQUIRE_FALSE(you.wear_item(item::spawn("test_socks_of_noslip"), false));
        REQUIRE(here.add_field(target_location, field_test_fd_slip));

        here.creature_in_field(you, /*movement_only=*/true);

        CHECK_FALSE(you.has_effect(effect_downed));
    }
}

TEST_CASE(
    "waiting in slippery fields does not knock characters down", "[integration][avatar],[field]") {
    clear_all_state();
    auto& here = get_map();
    auto& you = get_avatar();
    you.setpos(tripoint_bub_ms(5, 5, 0));
    const auto origin = you.abs_pos();
    const auto destination = origin + tripoint_rel_ms(1, 0, 0);
    REQUIRE(
        here.add_field(you.bub_pos() + tripoint_rel_ms(1, 0, 0), field_type_id("test_fd_slip")));
    CHECK_FALSE(you.has_effect(effect_downed));

    place_player_for_test(abs_to_bub(destination));
    REQUIRE(you.has_effect(effect_downed));
    you.remove_effect(effect_downed);

    for (const auto turn : {1, 2, 3}) {
        INFO("Waiting turn " << turn);
        here.creature_in_field(you);
        CHECK_FALSE(you.has_effect(effect_downed));
    }

    place_player_for_test(abs_to_bub(origin));
    place_player_for_test(abs_to_bub(destination));
    CHECK(you.has_effect(effect_downed));
}
