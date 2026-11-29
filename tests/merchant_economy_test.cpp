#include "avatar.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "faction.h"
#include "game.h"
#include "item.h"
#include "npc.h"
#include "npctrade.h"
#include "options.h"
#include "state_helpers.h"

#include <algorithm>

namespace {

const auto barter = skill_id("barter");

struct merchant_test {
    npc merchant;
    avatar& player = get_avatar();

    explicit merchant_test(const char* template_id = "evac_merchant") {
        clear_all_state();
        g->faction_manager_ptr->create_if_needed();
        merchant.load_npc_template(string_id<npc_template>(template_id));
        merchant.remove_primary_weapon();
        merchant.clear_skills();
        merchant.str_cur = merchant.dex_cur = merchant.int_cur = merchant.per_cur = 8;
        merchant.set_stored_kcal(merchant.max_stored_kcal());
        merchant.set_thirst(0);
        merchant.set_skill_level(barter, 4);
        player.int_cur = 8;
        player.set_skill_level(barter, 4);
    }

    ~merchant_test() {
        merchant.get_faction()->remove_member(merchant.getID());
        clear_all_state();
    }

    auto quotes() -> npc_trading::trade_state {
        auto state = npc_trading::trade_state{};
        npc_trading::setup_trade_state(state, 0, merchant);
        return state;
    }
};

auto give(Character& owner, detached_ptr<item> object) -> item& {
    object->set_owner(owner);
    return owner.i_add(std::move(object), false);
}

auto line_for(auto& quotes, const char* type) -> decltype(quotes.begin()) {
    return std::ranges::find_if(quotes, [id = itype_id(type)](const auto& line) {
        return line.locs.front()->typeId() == id;
    });
}

auto quote_for(const auto& quotes, const char* type, int quantity = 1) -> int {
    CAPTURE(type, quantity);
    const auto line = line_for(quotes, type);
    REQUIRE(line != quotes.end());
    REQUIRE(std::max(line->count, line->charges) >= quantity);
    return static_cast<int>(line->price * quantity);
}

} // namespace

/// Check that both trade lists exclude foreign currency, even inside a container.
TEST_CASE("hub_currency_stays_in_hub_trade", "[npc][trade][merchant]") {
    for (const auto* trader :
         {"evac_merchant", "roabofac_free_merchant", "robofac_intercom", "robofac_merc_1"}) {
        CAPTURE(trader);
        auto fixture = merchant_test(trader);
        auto& [merchant, player] = fixture;
        merchant.inv_clear();

        const auto hub = merchant.get_faction()->currency == itype_id("RobofacCoin");
        const auto* accepted = hub ? "RobofacCoin" : "FMCNote";
        const auto* refused = hub ? "FMCNote" : "RobofacCoin";
        for (auto* owner : {static_cast<Character*>(&merchant), static_cast<Character*>(&player)}) {
            give(*owner, item::spawn(accepted));
            give(*owner, item::spawn(refused));
            auto box = item::spawn("box_small");
            box->put_in(item::spawn(refused));
            give(*owner, std::move(box));
        }

        const auto state = fixture.quotes();
        for (const auto* quotes : {&state.yours, &state.theirs}) {
            CHECK(quote_for(*quotes, accepted) == (hub ? 5000 : 250));
            CHECK(line_for(*quotes, refused) == quotes->end());
            CHECK(line_for(*quotes, "box_small") == quotes->end());
        }
    }
}

/// Bulk shelf stock should not slow the manager down, but heavy personal gear still should.
TEST_CASE("curated_stock_does_not_slow_shopkeepers", "[npc][trade][merchant]") {
    auto fixture = merchant_test("NPC_lumbermill_merchant");
    auto& manager = fixture.merchant;
    REQUIRE(manager.weight_carried() > manager.weight_capacity());
    manager.reset_stats();
    const auto stocked_speed = manager.get_speed();

    manager.inv_clear();
    manager.reset_stats();
    CHECK(manager.get_speed() == stocked_speed);

    while (manager.weight_carried() < manager.weight_capacity() * 2) {
        give(manager, item::spawn("anvil"));
    }
    manager.reset_stats();
    CHECK(manager.get_speed() < stocked_speed);
}

/// Quote the chemist's staple stock and specialty purchases before and after depletion.
TEST_CASE("cabin_chemist_specialty_trade_and_restock", "[npc][trade][pricing][merchant]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto fixture = merchant_test("NPC_cabin_chemist");
    auto& [chemist, player] = fixture;
    calendar::turn += 1_days;
    give(player, item::spawn("analytical_set_basic"));
    give(player, item::spawn("9mm"));

    const auto check_stock = [&] {
        const auto state = fixture.quotes();
        CHECK(quote_for(state.theirs, "bandages", 4) > 0);
        CHECK(quote_for(state.yours, "analytical_set_basic") == 600);
        CHECK(line_for(state.yours, "9mm") == state.yours.end());
        CHECK(line_for(state.theirs, "iv_mutagen_alpha") == state.theirs.end());
    };
    check_stock();
    for (auto cycle = 0; cycle < 2; ++cycle) {
        chemist.shop_restock();
        chemist.inv_clear();
        auto depleted = fixture.quotes();
        CHECK(line_for(depleted.theirs, "bandages") == depleted.theirs.end());
        calendar::turn += 3_days * get_option<float>("RESTOCK_DELAY_MULT");
        chemist.shop_restock();
        check_stock();
    }
}

/// Check that the scrapper buys salvage and restocks basic goods without selling the quest reward.
TEST_CASE("scrap_trader_salvage_stock", "[npc][trade][pricing][merchant]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto fixture = merchant_test("NPC_scrap_trader");
    auto& [trader, player] = fixture;
    calendar::turn += 1_days;
    give(player, item::spawn("scrap"));
    const auto check_stock = [&] {
        const auto state = fixture.quotes();
        CHECK(quote_for(state.theirs, "scrap", 60) > 0);
        CHECK(quote_for(state.theirs, "motor_small") > 0);
        CHECK(quote_for(state.theirs, "circuit") > 0);
        CHECK(quote_for(state.theirs, "wrench") > 0);
        CHECK(quote_for(state.yours, "scrap") < quote_for(state.theirs, "scrap"));
        CHECK(line_for(state.theirs, "rebar_railgun") == state.theirs.end());
    };
    check_stock();
    trader.shop_restock();
    trader.inv_clear();
    calendar::turn += 3_days * get_option<float>("RESTOCK_DELAY_MULT");
    trader.shop_restock();
    check_stock();
}

/// Check that a new manager can supply Tacoma's full lumber order, and that normal restocking
/// replenishes the shop only after the cooldown.
TEST_CASE("lumbermill_bulk_stock_and_restock", "[npc][trade][pricing][merchant]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto fixture = merchant_test("NPC_lumbermill_merchant");
    auto& [manager, player] = fixture;
    calendar::turn += 1_days;
    REQUIRE(manager.is_shopkeeper());
    give(player, item::spawn("2x4"));

    const auto check_stock = [&] {
        const auto state = fixture.quotes();
        const auto planks = quote_for(state.theirs, "2x4", 200);
        CHECK(planks <= 50 * 250);
        CHECK(quote_for(state.yours, "2x4") < planks / 200);
        CHECK(quote_for(state.theirs, "log") > 0);
        CHECK(quote_for(state.theirs, "wood_beam") > 0);
        CHECK(quote_for(state.theirs, "wood_panel") > 0);
        CHECK(quote_for(state.theirs, "wood_sheet") > 0);
    };

    check_stock();
    manager.shop_restock();
    manager.inv_clear();
    manager.shop_restock();
    auto empty = fixture.quotes();
    CHECK(line_for(empty.theirs, "2x4") == empty.theirs.end());

    calendar::turn += 3_days * get_option<float>("RESTOCK_DELAY_MULT");
    manager.shop_restock();
    check_stock();
}

/// A player can buy enough seed for a small field after each restock, but cannot resell it
/// to the Overseer for a profit even with better Barter.
TEST_CASE("tacoma_crop_overseer_seed_stock", "[npc][trade][pricing][merchant]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto fixture = merchant_test("ranch_crop_overseer");
    auto& [overseer, player] = fixture;
    REQUIRE(overseer.is_shopkeeper());
    give(player, item::spawn("seed_wheat", calendar::turn, 24));

    const auto check_stock = [&] {
        const auto state = fixture.quotes();
        const auto retail = quote_for(state.theirs, "seed_wheat", 24);
        CHECK(quote_for(state.theirs, "seed_corn", 24) > 0);
        CHECK(quote_for(state.theirs, "hoe") > 0);
        const auto buyback = quote_for(state.yours, "seed_wheat", 24);
        CHECK(buyback > 0);
        CHECK(buyback < retail);
    };

    check_stock();
    player.set_skill_level(barter, 8);
    for (auto cycle = 0; cycle < 2; ++cycle) {
        calendar::turn += 3_days * get_option<float>("RESTOCK_DELAY_MULT");
        overseer.shop_restock();
        check_stock();
    }
}

/// Check the live quote in each direction and immediately resell an actual purchase.
TEST_CASE("owen_merchandise_spread_and_currency", "[npc][trade][pricing][merchant]") {
    auto fixture = merchant_test();
    auto& [owen, player] = fixture;
    owen.inv_clear();
    give(owen, item::spawn("hammer"));
    give(owen, item::spawn("FMCNote"));
    give(player, item::spawn("FMCNote"));
    give(player, item::spawn("bat"));
    auto state = fixture.quotes();
    const auto purchase = line_for(state.theirs, "hammer");
    REQUIRE(purchase != state.theirs.end());
    purchase->selected = true;
    purchase->u_has = 1;
    npc_trading::transfer_items(state.theirs, owen, player, true);
    give(owen, item::spawn("hammer"));
    give(owen, item::spawn("wrench"));

    state = fixture.quotes();
    CHECK(quote_for(state.theirs, "hammer") == 1050);
    CHECK(quote_for(state.yours, "hammer") == 450);
    CHECK(quote_for(state.theirs, "wrench") == 650);
    CHECK(quote_for(state.yours, "bat") == 300);
    for (const auto skill : {0, 4, 20}) {
        for (const auto intelligence : {1, 8, 20}) {
            CAPTURE(skill, intelligence);
            player.set_skill_level(barter, skill);
            player.int_cur = intelligence;
            state = fixture.quotes();
            const auto ask = quote_for(state.theirs, "hammer");
            const auto bid = quote_for(state.yours, "hammer");
            CHECK(ask >= 1050);
            CHECK(ask <= 1260);
            CHECK(bid >= 450);
            CHECK(bid <= 540);
            CHECK(bid < ask);
            if (skill == 0 && intelligence == 1) { CHECK(ask == 1260); }
            if (skill == 20 && intelligence == 20) { CHECK(bid == 540); }
            CHECK(quote_for(state.theirs, "FMCNote") == 250);
            CHECK(quote_for(state.yours, "FMCNote") == 250);
        }
    }
}

/// Compare worn tools, partial stacks, and default packaging against their normal quotes.
TEST_CASE("owen_quotes_preserve_item_condition_and_quantity", "[npc][trade][pricing][merchant]") {
    auto fixture = merchant_test();
    auto& [owen, player] = fixture;
    owen.inv_clear();
    auto& hammer = give(owen, item::spawn("hammer"));
    give(owen, item::spawn("nail", calendar::turn, 200));
    give(player, item::spawn("nail", calendar::turn, 50));
    give(owen, item::in_its_container(item::spawn("superglue")));
    auto state = fixture.quotes();
    const auto fresh = quote_for(state.theirs, "hammer");
    CHECK(quote_for(state.theirs, "nail", 100) == 350);
    CHECK(quote_for(state.yours, "nail", 50) == 75);
    CHECK(quote_for(state.theirs, "squeeze_tube") == 1000);
    hammer.set_damage(hammer.max_damage() / 2);
    CHECK(quote_for(fixture.quotes().theirs, "hammer") < fresh);
}

/// Ensure two common guns and other out-of-specialty items stay out of both trade lists.
TEST_CASE("owen_restricts_trade_to_hardware", "[npc][trade][pricing][merchant]") {
    auto fixture = merchant_test();
    auto& [owen, player] = fixture;
    owen.inv_clear();
    for (const auto* id : {"m9", "glock_19", "9mm", "glockmag", "laser_sight", "jerky"}) {
        CAPTURE(id);
        give(owen, item::spawn(id));
        give(player, item::spawn(id));
        const auto state = fixture.quotes();
        CHECK(line_for(state.theirs, id) == state.theirs.end());
        CHECK(line_for(state.yours, id) == state.yours.end());
    }
    auto carton = item::spawn("box_small");
    carton->put_in(item::spawn("glock_19"));
    give(player, std::move(carton));
    const auto boxed = fixture.quotes();
    CHECK(line_for(boxed.yours, "box_small") == boxed.yours.end());

    give(player, item::spawn("kevlar"));
    const auto before = fixture.quotes();
    auto sale = line_for(before.yours, "kevlar");
    REQUIRE(sale != before.yours.end());
    give(owen, item::spawn(*sale->locs.front()));
    give(owen, item::spawn("improvised_pipebomb"));
    const auto after = fixture.quotes();
    CHECK(line_for(after.theirs, "kevlar") == after.theirs.end());
    CHECK(line_for(after.theirs, "improvised_pipebomb") == after.theirs.end());
}

/// Deplete the shelves between visits and check the cadence, bulk staples and reward budgets.
TEST_CASE("owen_restocks_staples_and_reward_purchases", "[npc][trade][pricing][merchant]") {
    auto fixture = merchant_test();
    auto& [owen, player] = fixture;
    player.set_skill_level(barter, 0);
    const auto delay = 3_days * get_option<float>("RESTOCK_DELAY_MULT");
    const auto check_offerings = [&] {
        owen.drop_invalid_inventory();
        const auto retail = fixture.quotes().theirs;
        CHECK(quote_for(retail, "2x4", 10) <= 5 * 250);
        CHECK(quote_for(retail, "nail", 200) + quote_for(retail, "pipe", 3) <= 5 * 250);
        const auto medium = line_for(retail, "ax") != retail.end() ? "ax" : "machete";
        CHECK(quote_for(retail, medium) + quote_for(retail, "2x4", 5) <= 15 * 250);
        const auto major =
            line_for(retail, "toolbox") != retail.end() ? "toolbox"
            : line_for(retail, "small_repairkit") != retail.end()
                ? "small_repairkit"
                : "misc_repairkit";
        CHECK(quote_for(retail, major) + quote_for(retail, "nail", 200) <= 30 * 250);
        CHECK(
            std::ranges::count_if(
                retail,
                [](const auto& line) {
                    const auto& id = line.locs.front()->typeId();
                    return id == itype_id("welder") || id == itype_id("jack")
                        || id == itype_id("generator_7500w") || id == itype_id("alternator_truck");
                })
            <= 1);
    };
    check_offerings();
    auto state = fixture.quotes();
    const auto planks = line_for(state.theirs, "2x4");
    REQUIRE(planks != state.theirs.end());
    planks->selected = true;
    if (planks->charges) {
        planks->u_charges = 2;
    } else {
        planks->u_has = 2;
    }
    npc_trading::transfer_items(state.theirs, owen, player, true);
    const auto owned_planks = player.items_with([&](const auto& it) {
        return it.typeId() == itype_id("2x4") && it.is_owned_by(player);
    });
    CHECK(std::ranges::fold_left(
              owned_planks, 0, [](int count, const auto* it) { return count + it->count(); })
          == 2);
    calendar::turn += 1_days;
    for (auto visit = 0; visit < 3; ++visit) {
        owen.shop_restock();
        check_offerings();
        owen.inv_clear();
        owen.shop_restock();
        const auto empty = fixture.quotes();
        CHECK(line_for(empty.theirs, "2x4") == empty.theirs.end());
        calendar::turn += delay;
    }
}

/// Compare a cheap crafting recipe's real inputs with the bid, and check a legacy merchant.
TEST_CASE("owen_crafting_and_unprofiled_merchants", "[npc][trade][pricing][merchant]") {
    SECTION("A bought plank and six nails cost more than the completed nailboard") {
        auto fixture = merchant_test();
        give(fixture.player, item::spawn("nailboard"));
        const auto state = fixture.quotes();
        CHECK(quote_for(state.yours, "nailboard")
              < quote_for(state.theirs, "2x4") + quote_for(state.theirs, "nail", 6));
    }
    SECTION(
        "An unprofiled Tacoma resident still uses personal valuation and honors faction currency") {
        auto fixture = merchant_test("ranch_barber");
        auto& [trader, player] = fixture;
        trader.inv_clear();
        auto& gun = give(player, item::spawn("glock_19"));
        give(trader, item::spawn("FMCNote"));
        auto state = fixture.quotes();
        CHECK(quote_for(state.yours, "glock_19") == trader.value(gun));
        CHECK(quote_for(state.theirs, "FMCNote") == 250);
    }
}

/// Check that Tacoma's two merchants bid more on their own specialty and don't buy back stock
/// at a profit.
TEST_CASE("tacoma_commerce_specialties", "[npc][trade][pricing][merchant]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    const auto workshop = GENERATE(false, true);
    auto fixture = merchant_test(workshop ? "ranch_scrapper_1" : "ranch_scavenger_1");
    auto& [trader, player] = fixture;
    trader.shop_restock();
    const auto staple = workshop ? "light_battery_cell" : "backpack";
    give(player, item::spawn(staple));
    give(player, item::spawn("wrench"));
    give(player, item::spawn("jeans"));
    give(player, item::spawn("glock_19"));
    const auto matched = fixture.quotes();
    CHECK(quote_for(matched.yours, "wrench") == (workshop ? 60 : 40));
    CHECK(quote_for(matched.yours, "jeans") == (workshop ? 15 : 90));
    for (const auto level : {0, 4, 10}) {
        player.set_skill_level(barter, level);
        const auto state = fixture.quotes();
        CHECK(line_for(state.yours, "glock_19") == state.yours.end());
        CHECK(quote_for(state.yours, staple) < quote_for(state.theirs, staple));
    }
}
