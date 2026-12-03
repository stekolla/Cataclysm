# Balance merchant prices

Trade should save time and make rewards worth spending without displacing scavenging or crafting.
Favor predictable prices and stock that reflects what a merchant can supply.

## Set the reference value first

`price_postapoc` is a shared reference value, not what a merchant charges or pays. The
[item loader](../../src/item_factory.cpp) falls back to `price` when no `price_postapoc` is set
or inherited. Compare the item to practical substitutes in use, availability, and condition.
Change the shared reference only if it is out of scale across merchants and other systems.

For charge-counted items the JSON price is for `stack_size`, not necessarily the quantity
offered. Use actual quantities and compare like packaging with like. The trade window
truncates fractional cents after multiplying by the selected quantity.

## Price buying and selling separately

Use `trade_pricing` on the NPC class; see the
[Owen Mercer definition](../../data/json/npcs/refugee_center/surface_staff/NPC_Owen_Mercer.json).
Keep item and category exceptions local to the merchant. The ask is what a player pays;
the bid is what the player receives. The spread should make buying convenient and scavenging
worthwhile without making a buy-and-resell loop profitable at any Barter level. A specialty
can justify a higher bid; unwanted goods can receive a lower bid or be refused. An
unprofiled NPC's personal valuation is not a curated merchant price.

## Curate stock and currency

Separate reliable staples from rotating tools and uncommon equipment. Configure the
[stock group](make-a-loot-group.md) with the NPC class. Curated stock rolls once per restock;
budget-sampled stock can change in quantity or variety when reference prices change. Check
timing and currency stock separately. Test the offered list after cleanup and check that
old stock and earlier player sales do not bypass restrictions.

Merch is the default currency for commercial transactions and monetary quest rewards;
accepting it does not imply affiliation with the Free Merchants. Use a separate currency
only when both earning and spending it serve a distinct progression path. [Hub 01](hub-01.md)
is an established exception. Keep denominations stable and trade a merchant's own currency
at face value.

## Verify the trade and reward

Use the actual trade-window path (`npc_trading::setup_trade_state`), not a price hand
calculation. Check both sides at matched skill and another Barter level, bulk quantities,
and items the merchant refuses. Where stock changes, compare several restocks and revisit
before the timer expires. If the change affects a shared reference, exercise an unprofiled
merchant too.

For a quest reward, price a useful basket at actual quotes and compare it with ordinary
scavenged sales. A delivery reward should normally exceed the resale value of the goods;
routine sales should not trivialize a dangerous quest. Verify the amount actually delivered
through [quest completion](implement-a-quest.md#rewards-and-completion).
