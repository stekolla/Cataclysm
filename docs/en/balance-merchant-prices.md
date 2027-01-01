# Set merchant stock and prices

Give an NPC template a `merchant` ID to assign a shop. An NPC class can also supply a merchant ID
as a default for that class. Use a template override for a fixed shop and a class default when
generated NPCs or dialogue-driven class changes should select the shop. Each NPC keeps its own stock,
even when multiple NPCs use the same definition.

## Define the merchandise

This example uses the existing lumbermill group and shows how to add explicit item and charge
quantities. The [shipped lumbermill](../../data/json/npcs/lumberyard/lumbermill_employees.json)
defines its current quantities in the stock group.

```json
{
  "type": "merchant",
  "id": "merchant_example",
  "restock_interval": "3 days",
  "regular_stock": [
    { "group": "lumbermill_shop_stock" },
    { "item": "nail", "charges": 500 }
  ],
  "variable_stock": [ { "group": "scrap_trader_stock" } ],
  "pricing": {
    "retail_percent": 140,
    "purchase_percent": 0,
    "categories": { "tools": { "purchase_percent": 40 } },
    "items": { "hammer": { "purchase_percent": 60 } }
  },
  "currency": { "item": "FMCNote", "count": 20, "refuse": [ "RobofacCoin" ] }
}
```

Only `id` is required beyond the object type. For regular stock, give each entry an `item` or a
deterministic collection `group`. The optional positive `count` defaults to one and repeats the
item or group. A positive `charges` sets the quantity per item for a charge-counted item.
A regular collection must guarantee selection and fixed quantities throughout its nested groups.
Use [variable groups](make-a-loot-group.md) for rolls with probabilities or quantity ranges.
Variable stock accepts a group and an optional repeat count.

The first trade interaction initializes stock. The restock interval defaults to three in-game days
and scales with the merchant restock interval option. At restock the shop replaces remaining merchandise
and replenishes currency. Between restocks purchases reduce stock. Player sales are absorbed by the
business, and currency received goes into the till.

## Add mission stock

Add `unlockable_stock` entries with a unique `id` and their own `regular_stock` or `variable_stock`. Use
`completed_mission` to unlock after completion. Add `"include_active": true` to offer the same stock
during the mission as well. Use `active_mission` when the stock should disappear after the mission.
Eligibility is checked on each trade interaction. Newly eligible stock appears even if the rest of
the shop is still waiting for restock. See the Hub clinic and workshop definitions in
[NPC classes and merchant data](../../data/json/npcs/classes.json).

## Set prices and currency

`price_postapoc` is the shared reference value. The [item loader](../../src/item_factory.cpp) falls
back to `price` when no `price_postapoc` is set or inherited. For charge-counted items the JSON price
is for `stack_size`. Compare actual offered quantities, packaging, and condition.

Set retail and purchase percentages independently. Each direction checks item overrides before
category overrides, then uses the merchant default. Defaults are 140% retail and 40% purchase.
Retail percentages can be 100–1000. Purchase percentages can be 0–80, and zero refuses the item.
Commercial barter adjustments use the existing 1.0–1.2 multiplier. After multiplying by the
selected quantity, asks round up and bids round down to whole cents.

The merchant uses its faction currency when `currency.item` is omitted. It trades its own currency
at face value. Set `currency.count` to a fixed restock quantity, including zero. Merchant definitions
without a quantity still use faction wealth to determine only the cash in the till.
`currency.refuse` lists specific items the merchant excludes from trade. Other currency items can
trade as commodities under ordinary purchase and retail rules.

## Verify trade and rewards

Use `npc_trading::setup_trade_state` to check the offered stock and quotes. Compare both sides
at matched skill and another Barter level. Check bulk amounts, refused items, reopening before
a restock and replenishment after the interval.

For a quest reward, price a useful basket at actual quotes and compare it with ordinary scavenged
sales. Verify the amount delivered through [quest completion](implement-a-quest.md#rewards-and-completion).

See the [merchant migration inventory](merchant-migration.md) for the converted shops and balance changes.

## Move a shop between contacts

For a permanent handoff, gate the original trade and shipment responses and use
`{ "npc_take_over_shop": "merchant_robofac_intercom", "from_npc": "robofac_intercom" }`
on the [new contact's greeting](../../data/json/npcs/robofac/NPC_Rachel_Bennett.json).
The recipient must start without a shop. The effect looks for a matching NPC template
and merchant within four overmap tiles across floors. It transfers commercial stock,
restock time and outstanding credit once. Personal inventories stay with their owners.
If the predecessor is absent the new contact starts a fresh shop. Avoid ambiguous
sources and keep the old trade routes closed after the handoff.
