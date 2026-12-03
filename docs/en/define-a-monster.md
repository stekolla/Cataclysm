# Define a monster

Start from a comparable [`MONSTER`](../../data/json/monsters). Changing an ID does not change
which locations select it; use [monster groups](control-monster-spawns.md) for that.

## Attacks, effects, and attitudes

Choose a real attack definition or a configured actor in
[monster special attacks](../../data/json/monster_special_attacks). An attack actor can have
its own cooldown, targeting, and applied effects. Check the caller rather than assuming a
basic melee behavior applies to an actor. A spell attack uses [`spell_data`](add-a-spell.md).

For basic melee `attack_effs`, trace the [damage handler](../../src/monster.cpp) and verify
the effect on a successful damaging hit. Entries roll independently. Effect duration,
chance, and the part targeted are separate choices; see [status effects](apply-a-status-effect.md).

Use [monster factions](../../data/json/monster_factions.json) to establish attitudes.
Check the pair in the direction the acting monster uses, and test actual behavior. NPC faction
relations are [defined separately](define-an-npc.md#faction-membership-and-relations).

Verify the attack can be selected and that it fails where it should, including cooldown,
distance, immunity, or obstruction if those are relevant.
