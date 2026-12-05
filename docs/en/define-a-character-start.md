# Define a character start

A [scenario](../../data/json/scenarios.json) makes options available, a
[profession](../../data/json/professions.json) grants the starting package, and a
[start location](../../data/json/start_locations.json) describes where placement may occur.
[Backgrounds](../../data/json/backgrounds.json) are optional experiences that can add skills,
traits, or addictions without replacing the profession.
Change the definition that owns the constraint rather than compensating in another one.

Use `creation_category` on scenarios and professions to group player-facing choices.
Backgrounds use `category`. The character creator defines the category order; optional
`creation_order` values determine the order within each group (lower values first,
with ties alphabetized). For professions, the default priority presents ordinary starts
before more prepared and powerful ones, and the compatible default is presented first.
`creation_difficulty` on a scenario is `Easy`, `Moderate`, `Hard`, or `Extreme`.
`creation_advantage` on a profession is `disadvantaged`, `ordinary`, `prepared`, `powerful`,
or `exceptional`. `SCEN_ONLY` keeps a profession out of the general roster without removing
it from scenarios that explicitly list it. `forced_bionics` and `forced_spells` grant starting
capabilities; the scenario's `bionics` and `spells` lists do not.

For backgrounds, use existing skill and trait IDs. Only the highest starting level per
skill is applied. Optional compatibility fields are `conflicts`, `allowed_scenarios`,
`forbidden_scenarios`, and `forbidden_professions`. Backgrounds cannot bypass scenario
or profession trait restrictions. Use the existing trait-based item substitutions and style
grants rather than introducing new starting equipment or style fields.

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
