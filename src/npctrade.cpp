#include "npctrade.h"

#include "avatar.h"
#include "faction.h"
#include "item.h"
#include "item_category.h"
#include "itype.h"
#include "map/map_selector.h"
#include "npc.h"
#include "npc/merchant.h"
#include "player.h"
#include "skill.h"
#include "string_utils.h"
#include "trade_win.h"
#include "type_id.h"
#include "vehicle/vehicle_selector.h"
#include "visitable.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <vector>

static const skill_id skill_barter("barter");
static const flag_id json_flag_NO_UNWIELD("NO_UNWIELD");

namespace {

const auto bomb_flag = flag_id("BOMB");

auto merchandise_type(const item& it) -> const item& {
    const auto& contents = it.contents.all_items_top();
    if (it.is_container() && contents.size() == 1
        && contents.front()->type->default_container == it.typeId()) {
        return *contents.front();
    }
    return it;
}

auto merchant_percent(const merchant_pricing& profile, const item& it, bool npc_sells) -> int {
    const auto field =
        npc_sells ? &merchant_price_rule::retail_percent : &merchant_price_rule::purchase_percent;
    const auto& merchandise = merchandise_type(it);
    if (const auto found = profile.items.find(merchandise.typeId());
        found != profile.items.end() && found->second.*field) {
        return *(found->second.*field);
    }
    if (const auto found = profile.categories.find(merchandise.get_category().get_id());
        found != profile.categories.end() && found->second.*field) {
        return *(found->second.*field);
    }
    return npc_sells ? profile.retail_percent : profile.purchase_percent;
}

auto commercial_quote(
    const merchant_definition& def, const itype_id& currency, const item& it, bool npc_sells,
    double adjust) -> std::optional<float> {
    if (it.made_of(LIQUID) || it.is_dangerous() || it.has_item_with([&](const auto& part) {
            return (!npc_sells && part.has_flag(bomb_flag))
                || (part.typeId() != currency
                    && std::ranges::find(def.refused_currencies, part.typeId())
                           != def.refused_currencies.end());
        })) {
        return std::nullopt;
    }
    if (it.typeId() == currency) {
        const auto stack_size = it.count_by_charges() ? std::max(it.type->stack_size, 1) : 1;
        const auto face =
            static_cast<float>(units::to_cent(it.type->price_post)) * it.count() / stack_size;
        return face > 0 ? std::optional{face} : std::nullopt;
    }
    const auto reference = it.price(true);
    if (reference <= 0) { return std::nullopt; }
    if (it.has_item_with([&](const auto& part) {
            return (!npc_sells && merchant_percent(def.pricing, part, false) == 0)
                || part.typeId() == currency;
        })) {
        return std::nullopt;
    }
    return reference * (merchant_percent(def.pricing, it, npc_sells) / 100.0f)
         * std::min(adjust, 1.2);
}

auto valid_selection(
    const std::vector<item_pricing>& offers, const Character& owner, bool npc_gives,
    const npc* merchant, std::set<const item*>& seen) -> bool {
    const auto stock = merchant && npc_gives ? merchant->commercial_items() : std::vector<item*>{};
    const auto available = [&](const auto* it) {
        return it && seen.insert(it).second
            && (merchant && npc_gives
                    ? std::ranges::find(stock, it) != stock.end()
                    : it->has_position() && it->is_owned_by(owner));
    };
    for (const auto& offer : offers) {
        if (!offer.selected) { continue; }
        if (offer.charges > 0) {
            const auto charges = npc_gives ? offer.u_charges : offer.npc_charges;
            if (offer.locs.size() != 1 || !available(offer.locs.front()) || charges <= 0
                || charges > offer.locs.front()->charges) {
                return false;
            }
        } else {
            const auto count = npc_gives ? offer.u_has : offer.npc_has;
            if (count <= 0 || static_cast<size_t>(count) > offer.locs.size()
                || !std::ranges::all_of(offer.locs | std::views::take(count), available)) {
                return false;
            }
        }
    }
    return true;
}

auto take_trade_items(
    const std::vector<item_pricing>& offers, bool npc_gives, npc* commercial_seller)
    -> std::vector<detached_ptr<item>> {
    auto items = std::vector<detached_ptr<item>>{};
    const auto take = [&](item& it, int charges) {
        if (commercial_seller) {
            items.push_back(commercial_seller->remove_commercial_item(it, charges));
        } else {
            items.push_back(charges > 0 ? it.split(charges) : it.detach());
        }
    };
    for (const auto& offer : offers) {
        if (!offer.selected) { continue; }
        if (offer.charges > 0) {
            take(*offer.locs.front(), npc_gives ? offer.u_charges : offer.npc_charges);
        } else {
            const auto count = npc_gives ? offer.u_has : offer.npc_has;
            for (auto* it : offer.locs | std::views::take(count)) { take(*it, 0); }
        }
    }
    return items;
}

void receive_trade_items(
    std::vector<detached_ptr<item>> items, Character& receiver, npc* merchant) {
    if (merchant == &receiver) {
        const auto currency = merchant->merchant_currency();
        for (auto& it : items) {
            if (it->typeId() == currency) {
                it->set_owner(receiver);
                merchant->receive_commercial_currency(std::move(it));
            }
        }
        return;
    }
    for (auto& it : items) {
        if (merchant) {
            it->visit_items([&](item* part) {
                part->set_owner(receiver);
                return VisitResponse::NEXT;
            });
        } else {
            it->set_owner(receiver);
        }
        receiver.i_add(std::move(it));
    }
}

} // namespace

void npc_trading::transfer_items(
    std::vector<item_pricing>& stuff, Character& giver, Character& receiver, bool npc_gives) {
    auto* trader = npc_gives ? giver.as_npc() : receiver.as_npc();
    auto* merchant =
        trader && trader->is_shopkeeper() && !trader->will_exchange_items_freely()
            ? trader
            : nullptr;
    auto seen = std::set<const item*>{};
    if (!valid_selection(stuff, giver, npc_gives, merchant, seen)) { return; }
    receive_trade_items(
        take_trade_items(stuff, npc_gives, npc_gives ? merchant : nullptr), receiver, merchant);
}

std::vector<item_pricing> npc_trading::init_selling(npc& np) {
    auto result = std::vector<item_pricing>{};
    const auto slice = np.inv_const_slice();
    std::ranges::for_each(slice, [&](const auto& i) {
        auto& it = *i->front();

        const auto price = it.price(true);
        auto val = np.value(it);
        if (np.wants_to_sell(it, val, price)) {
            result.emplace_back(*i, val, static_cast<int>(i->size()));
        }
    });

    if (np.will_exchange_items_freely()) {
        std::ranges::for_each(np.wielded_items(), [&](auto* weapon) {
            if (!weapon->has_flag(json_flag_NO_UNWIELD)) {
                result.emplace_back(std::vector<item*>{weapon}, np.value(*weapon), 0);
            }
        });
    }

    return result;
}

double npc_trading::net_price_adjustment(const Character& buyer, const Character& seller) {
    // Adjust the prices based on your barter skill.
    // cap adjustment so nothing is ever sold below value
    ///\EFFECT_INT_NPC slightly increases bartering price changes, relative to your INT

    ///\EFFECT_BARTER_NPC increases bartering price changes, relative to your BARTER

    ///\EFFECT_INT slightly increases bartering price changes, relative to NPC INT

    ///\EFFECT_BARTER increases bartering price changes, relative to NPC BARTER
    double adjust =
        0.05 * (seller.int_cur - buyer.int_cur)
        + price_adjustment(
            seller.get_skill_level(skill_barter) - buyer.get_skill_level(skill_barter));
    return (std::max(adjust, 1.0));
}

template <typename T, typename Callback> void buy_helper(T& src, Callback cb) {
    src.visit_items([&cb](item* node) {
        cb(node, 1);

        return VisitResponse::SKIP;
    });
}

std::vector<item_pricing> npc_trading::init_buying(
    Character& buyer, Character& seller, bool is_npc) {
    std::vector<item_pricing> result;
    npc* np_p = dynamic_cast<npc*>(&buyer);
    if (is_npc) { np_p = dynamic_cast<npc*>(&seller); }
    npc& np = *np_p;
    faction* fac = np.get_faction();

    double adjust = net_price_adjustment(buyer, seller);

    const auto merchant = np.merchant_type();
    const auto commercial = merchant.is_valid() && !np.will_exchange_items_freely();
    const auto currency = commercial ? np.merchant_currency() : itype_id{};
    const auto check_item = [&](const std::vector<item*>& locs, int count = 1) {
        auto* it_ptr = locs.front();
        if (!it_ptr || it_ptr->is_null()) { return; }
        auto& it = *it_ptr;
        if (!(commercial && is_npc) && !it.is_owned_by(seller)) { return; }

        if (commercial) {
            if (const auto quote = commercial_quote(merchant.obj(), currency, it, is_npc, adjust)) {
                if (is_npc && !it.count_by_charges()) {
                    const auto stack = std::ranges::find_if(result, [&](const auto& offer) {
                        return offer.price == *quote && it.stacks_with(*offer.locs.front());
                    });
                    if (stack != result.end()) {
                        stack->locs.push_back(&it);
                        ++stack->count;
                        return;
                    }
                }
                result.emplace_back(locs, *quote, count);
                result.back().face_value = it.typeId() == currency;
            }
            return;
        }

        const auto market_price = it.price(true);
        const auto val = np.value(it, market_price);
        if ((is_npc && np.wants_to_sell(it, val, market_price))
            || np.wants_to_buy(it, val, market_price)) {
            result.emplace_back(locs, val, count);
            result.back().adjust_values(adjust, fac);
        }
    };

    if (commercial && is_npc) {
        for (auto* it : np.commercial_items()) { check_item({it}); }
    } else {
        const auto slice = seller.inv_const_slice();
        for (const auto* stack : slice) { check_item(*stack, stack->size()); }

        if (!seller.primary_weapon().has_flag(json_flag_NO_UNWIELD)) {
            check_item({&seller.primary_weapon()});
        }

        if (commercial) {
            for (auto& cursor : map_selector(seller.bub_pos(), PICKUP_RANGE)) {
                buy_helper(cursor, [&](item* node, int count) { check_item({node}, count); });
            }
        }
        for (auto& cursor : vehicle_selector(seller.bub_pos(), 1)) {
            buy_helper(cursor, [&](item* node, int count) { check_item({node}, count); });
        }
    }

    const auto cmp = [](const item_pricing& a, const item_pricing& b) {
        // Sort items by category first, then name.
        return localized_compare(
            std::make_pair(a.locs.front()->get_category(), a.locs.front()->display_name()),
            std::make_pair(b.locs.front()->get_category(), b.locs.front()->display_name()));
    };

    std::ranges::sort(result, cmp);

    return result;
}

void item_pricing::set_values(int ip_count) {
    const item* i_p = locs.front();
    is_container = i_p->is_container() || i_p->is_ammo_container();
    vol = i_p->volume();
    weight = i_p->weight();
    if (is_container || i_p->count() <= 1) {
        count = ip_count;
    } else {
        charges = i_p->count();
        price /= charges;
        vol /= charges;
        weight /= charges;
    }
}

// Adjusts the pricing of an item, *unless* it is the currency of the
// faction we're trading with, as that should always be worth face value.
void item_pricing::adjust_values(const double adjust, const faction* fac) {
    if (!fac || fac->currency != locs.front()->typeId()) { price *= adjust; }
}

auto npc_trading::setup_trade_state(trade_state& state, int cost, npc& np) -> void {
    np.shop_restock();
    // Populate the list of what the NPC is willing to buy, and the prices they pay
    // Note that the NPC's barter skill is factored into these prices.
    // TODO: Recalc item values every time a new item is selected
    // Trading is not linear - starving NPC may pay $100 for 3 jerky, but not $100000 for 300 jerky
    state.theirs = npc_trading::init_buying(get_avatar(), np, true);
    state.yours = npc_trading::init_buying(np, get_avatar(), false);

    if (np.will_exchange_items_freely()) {
        state.your_balance = 0;
    } else {
        state.your_balance = np.op_of_u.owed - cost;
    }
}

auto npc_trading::npc_will_accept_trade(const trade_state& state, const npc& np) -> bool {
    return np.will_exchange_items_freely() || state.your_balance + np.max_credit_extended() >= 0;
}

auto npc_trading::calc_npc_owes_you(const trade_state& state, const npc& np) -> int {
    // Friends don't hold debts against friends.
    if (np.will_exchange_items_freely()) { return 0; }

    // If they're going to owe you more than before, and it's more than they're willing
    // to owe, then cap the amount owed at the present level or their willingness to owe
    // (whichever is bigger).
    //
    // When could they owe you more than max_willing_to_owe? It could be from quest rewards,
    // when they were less angry, or from when you were better friends.
    if (state.your_balance > np.op_of_u.owed && state.your_balance > np.max_willing_to_owe()) {
        return std::max(np.op_of_u.owed, np.max_willing_to_owe());
    }

    // Fair's fair. NPC will remember this debt (or credit they've extended)
    return state.your_balance;
}

auto npc_trading::update_npc_owed(const trade_state& state, npc& np) -> void {
    np.op_of_u.owed = calc_npc_owes_you(state, np);
}

// Oh my aching head
// op_of_u.owed is the positive when the NPC owes the player, and negative if the player owes the
// NPC
// cost is positive when the player owes the NPC money for a service to be performed
auto npc_trading::trade(npc& np, int cost, const std::string& deal) -> bool {
    return trade(np, {.cost = cost, .title = deal});
}

auto npc_trading::trade(npc& np, const trade_request& request) -> bool {
    auto state = trade_state{};
    npc_trading::setup_trade_state(state, request.cost, np);
    if (request.reserved) {
        const auto reserved_offer = [&](const auto* offered) {
            return offered == request.reserved || offered->has_item(*request.reserved);
        };
        for (auto& offer : state.yours) {
            const auto removed = std::erase_if(offer.locs, reserved_offer);
            if (offer.count > 0) { offer.count -= static_cast<int>(removed); }
        }
        std::erase_if(state.yours, [](const auto& offer) { return offer.locs.empty(); });
    }
    auto trade_win = trading_window(state);

    return trade_win.perform_trade(np, request.title) && commit_trade(state, np);
}

auto npc_trading::commit_trade(trade_state& state, npc& np) -> bool {
    auto& customer = get_avatar();
    auto* merchant = np.is_shopkeeper() && !np.will_exchange_items_freely() ? &np : nullptr;
    auto seen = std::set<const item*>{};
    if (!npc_will_accept_trade(state, np)
        || !valid_selection(state.yours, customer, false, merchant, seen)
        || !valid_selection(state.theirs, np, true, merchant, seen)) {
        return false;
    }

    // Detach both sides before inventory stacking and pickup effects run.
    auto from_customer = take_trade_items(state.yours, false, nullptr);
    auto from_trader = take_trade_items(state.theirs, true, merchant);
    receive_trade_items(std::move(from_customer), np, merchant);
    receive_trade_items(std::move(from_trader), customer, merchant);
    if (!np.will_exchange_items_freely()) { update_npc_owed(state, np); }
    return true;
}
