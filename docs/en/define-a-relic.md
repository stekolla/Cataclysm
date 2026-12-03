# Define a relic

`relic_data` is attached to an item type and copied to each spawned instance. Test with a
fresh item after changing the template. Follow an example in the
[relic fixtures](../../tests/data/TEST_DATA/relics.json) and check the
[relic implementation](../../src/relic.cpp).

Use [spell entries](attach-an-enchantment.md#hit_you_effect) for `active_effects` and
[enchantments](attach-an-enchantment.md) for `passive_effects`. Activation uses the relic's
charges. Recharge behavior is separate: check the trigger and the location or equipment
requirements together. A valid effect does not guarantee that the item can activate or recharge.

Verify the starting charges, a successful activation, and recharge both when its conditions
hold and when they do not.
