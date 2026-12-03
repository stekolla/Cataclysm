# Define a character start

A [scenario](../../data/json/scenarios.json) makes options available, a
[profession](../../data/json/professions.json) grants the starting package, and a
[start location](../../data/json/start_locations.json) describes where placement may occur.
Change the definition that owns the constraint rather than compensating in another one.

## Profession perks

Use the profession's `perks` list to grant IDs from the [perk definitions](../../data/json/perks.json).
A `perk` definition describes the perk but does not grant it by itself. Use an existing or
inline [enchantment](attach-an-enchantment.md) for what the perk does. Follow `PROF_DICEMASTER`
across the profession and perk data.

## Check the full start

Check scenario and profession trait restrictions together. When an item needs a trait-based
substitution, follow a shipped profession and its current substitution definitions rather than
adding both items to the starting package. Starting locations match overmap terrain; follow
[the overmap matching rules](place-a-location-on-the-overmap.md#match-an-overmap-terrain).

After a data-load check, start an eligible character, inspect the actual grants, and verify
that a disallowed profession or location cannot be selected. A visible menu entry alone is
not proof that placement or the grant succeeds.
