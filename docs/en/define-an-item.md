# Define an item

Follow a [shipped item](../../data/json/items) of the same kind and its
[loader](../../src/item_factory.cpp). A definition controls the item type; an item group
controls where it can be found. Use [loot groups](make-a-loot-group.md) for availability and
[live item handling](work-with-live-items.md) for moving or processing instances.

## Item data conventions

Put new food and drink beside comparable definitions in
[comestibles](../../data/json/items/comestibles). Choose a specific group before a broad
one: for example, put soup in `soup.json`, not `drink.json`, and table spices in `spice.json`,
not `other.json`. Keep recipe definitions with related [recipes](write-a-crafting-recipe.md).

For comestibles, `healthy` grants general health immediately when positive. Ordinary food has no
health penalty. A comestible with `health_supplement` shares the once-per-day supplement cooldown.

Use `meal_calorie_multiplier` only for selected prepared foods. It defaults to `1.0` and applies
after calculating the calories contributed by ingredients. The bonus appears in inspection and
applies when eating the finished dish, but does not transfer when the dish is used as an ingredient.

Use `str_sp` for translatable names with identical singular and plural forms.

Use [existing counter IDs](../../data/json/vitamin.json) for food and drug counters, not to
introduce dietary micronutrient requirements. Follow the
[consumption code](../../src/consumption.cpp) for allergies.

## Material, armor, and storage

Follow an existing [material](../../data/json/materials.json) and comparable armor or
container. Check the relationship between the material and the armor portion rather than
inferring protection from the item name. Material repair items, resistance, coverage, and the
container's usable capacity are different properties. Exercise the intended armor coverage
or actual fit into the container.

Define Repair & Modify operations in [clothing modifications](../../data/json/clothing_mods.json).
Armor, lining, treatment, and utility each have one slot. Native properties leave the slots free.
The [compatibility checks](../../src/repair_menu.cpp) use the garment's layer, coverage, and
materials. Only resizing consults `valid_mods`. Check [support and size](../../src/item/clothing_mod.cpp)
when estimating costs and [effective item stats](../../src/item.cpp) for gameplay effects.

## Use actions

Find an item with the action you want and follow its entry in the
[action registry](../../src/item_factory.cpp) and, for configured actions,
the [actor loader](../../src/iuse_actor.cpp). Start with a shipped definition
such as the transform actions in [lighting tools](../../data/json/items/tool/lighting.json)
or the repair actions in [tailoring tools](../../data/json/items/tool/tailoring.json).

`use_action` takes a registered name, an object with `type`, or an array of names
and objects. Specifying `use_action` replaces inherited actions; use
`extend.use_action` to add new actions without replacing the existing ones.
Actions are keyed by name, so set a different `internal_name` when attaching two
instances of the same configured action. For `repair_item`, the key is instead
`item_action_type`. `menu_text` changes the visible label, not the action key.

Check the action where the item is actually used. For a transform action, verify
the target item, the charges that change, and what happens when activation fails.
For an active item, also check processing after activation.

## Inventory categories and sorting zones

Reuse a [shipped category](../../data/json/item_category.json) before adding one.
Lower `sort_rank` displays first. When adding a `priority_zones` rule, the first entry
with **any** matching flag is the candidate. If that zone is not nearby, sorting tries
the category's `zone`, not the next matching entry. Check both cases; inventory display
order does not determine the [zone routing](../../src/clzones.cpp).
