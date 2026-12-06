#include "avatar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "dialogue.h"
#include "faction.h"
#include "item.h"
#include "npc.h"
#include "npctalk.h"
#include "type_id.h"

#include <algorithm>
#include <utility>

/// Use existing delivery topics to test confirmation, fractional credit, and replay protection.
TEST_CASE(
    "dialogue_bulk_trade_confirms_payment_and_cannot_replay_a_sale",
    "[integration][npc_talk][trade]") {
    const auto food = itype_id(GENERATE("jerky", "flour", "vinegar"));
    CAPTURE(food.str());
    get_faction_manager().create_if_needed();
    auto buyer = npc();
    buyer.set_fac(faction_id("free_merchants"));
    const auto cleanup = on_out_of_scope([&] {
        buyer.get_faction()->remove_member(buyer.getID());
    });
    auto u = avatar();
    auto d = dialogue();
    d.alpha = &u;
    d.beta = &buyer;
    const auto merch = itype_id("FMCNote");
    const auto currency_value = static_cast<int>(item::spawn_temporary(merch)->price(true));
    buyer.op_of_u.owed = GENERATE(0, 225);

    for (auto sale = 0; sale < 2; ++sale) {
        auto stock = item::spawn(food);
        const auto value = static_cast<int>(stock->price(true));
        const auto by_charges = stock->count_by_charges();
        const auto quantity = by_charges ? stock->charges : 1;
        const auto carried = [&](const auto& actor) {
            return by_charges ? actor.charges_of(food) : actor.amount_of(food);
        };
        if (stock->made_of(LIQUID)) {
            auto container = item::spawn(itype_id("jug_plastic"));
            container->put_in(std::move(stock));
            stock = std::move(container);
        }
        u.i_add(std::move(stock));
        REQUIRE(carried(u) == quantity);

        d.gen_responses(talk_topic("TALK_FREE_MERCHANT_STOCKS_DELIVER"));
        const auto option = std::ranges::find_if(d.responses, [&](const auto& response) {
            return response.success.next_topic.item_type == food;
        });
        REQUIRE(option != d.responses.end());
        const auto topic = option->success.next_topic;
        // Rendering the confirmation topic sets the item used by the trade effects.
        d.dynamic_line(topic);
        const auto before_credit = buyer.op_of_u.owed;
        const auto before_currency = u.charges_of(merch);
        const auto before_stock = carried(buyer);
        const auto payment = (value + before_credit) / currency_value;
        const auto remaining = (value + before_credit) % currency_value;
        d.gen_responses(topic);
        REQUIRE(d.responses.size() == 2);
        CHECK(d.responses[1].success.apply(d).id == "TALK_NONE");
        CHECK(carried(u) == quantity);
        CHECK(carried(buyer) == before_stock);
        CHECK(buyer.op_of_u.owed == before_credit);

        CHECK(d.responses[0].success.apply(d).id == "TALK_NONE");
        CHECK(carried(u) == 0);
        CHECK(carried(buyer) == before_stock + quantity);
        CHECK(u.charges_of(merch) == before_currency + payment);
        CHECK(buyer.op_of_u.owed == remaining);
        d.responses[0].success.apply(d);
        CHECK(carried(buyer) == before_stock + quantity);
        CHECK(u.charges_of(merch) == before_currency + payment);
        CHECK(buyer.op_of_u.owed == remaining);
    }
}
