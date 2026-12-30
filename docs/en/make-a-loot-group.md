# Make a loot group

Choose a **collection** when entries should have independent chances and several can appear.
Choose a **distribution** when each draw selects one entry with probability proportional to
weight. A number in a collection is a chance; the same number in a distribution is not an
absolute probability. Check the subtype at the nesting point, not just the top-level group.

Follow a comparable [shipped item group](../../data/json/itemgroups). A compact `[ "item_id", weight ]`
entry means something different in a collection than in a distribution. Use a group reference
when the selection should be shared. Use item/count/charges controls where the caller and entry
need them; count and charges are not interchangeable.

## Repeat a collection entry

A collection entry can specify `repeat` as a nonnegative integer or an inclusive
`[minimum, maximum]` range. It defaults to one. Draw the number of attempts once, then
roll `prob` independently on each attempt. Each success rolls its own `count`.
For example, `{ "item": "rock", "repeat": 3, "prob": 50, "count": [1, 2] }` makes three
independent attempts to add one or two rocks. A zero draw skips the entry. A nested
group can repeat when its parent is a collection. Distribution entries use weights and
reject `repeat`. Single-item consumers still request at most one result.

## Account for world loot availability

Ordinary map loot, vehicle cargo and monster drops use the world's `ITEM_SPAWNRATE`
once per placement at each target. At 1× the authored results stand. Below 1× the game
rounds the scaled total stochastically and samples that many top-level objects uniformly
without replacement. Two shirts at 0.5× give one shirt. A loaded gun or filled container
stays together. Above 1× the game keeps the first roll and independently rolls the loot
again, even if the first roll was empty. At 1.25× it samples a quarter of the second
batch on average. At 2× it keeps all ordinary results from both batches.

Bulk fuel and loose liquids scale by charges up to capacity. Mission-flagged drops are
protected. Individual carried weapons and unique artifacts get no extra roll. Calling
an item group directly applies its authored rules only. Crafting, salvage and existing
inventories are unaffected.

## Verify possible results

Use `item_group::every_possible_item_from` from [the item group implementation](../../src/item_group.h)
to check membership through nested groups. Membership does not prove quantity, frequency,
or how a consumer packages the result. Check those at the actual spawn or reward site. For
mapgen, follow [local placement](add-a-building-layout.md#place-items-monsters-and-vehicles).
