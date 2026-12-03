# Make a loot group

Choose a **collection** when entries should have independent chances and several can appear.
Choose a **distribution** when each draw selects one entry with probability proportional to
weight. A number in a collection is a chance; the same number in a distribution is not an
absolute probability. Check the subtype at the nesting point, not just the top-level group.

Follow a comparable [shipped item group](../../data/json/itemgroups). A compact `[ "item_id", weight ]`
entry means something different in a collection than in a distribution. Use a group reference
when the selection should be shared. Use item/count/charges controls where the caller and entry
need them; count and charges are not interchangeable.

## Verify possible results

Use `item_group::every_possible_item_from` from [the item group implementation](../../src/item_group.h)
to check membership through nested groups. Membership does not prove quantity, frequency,
or how a consumer packages the result. Check those at the actual spawn or reward site. For
mapgen, follow [local placement](add-a-building-layout.md#place-items-monsters-and-vehicles).
