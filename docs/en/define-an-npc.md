# Define an NPC

## Classes and templates

An NPC template's `class` identifies its `npc_class` defaults; `chat` points to the initial
talk topic. Changing a class does not replace that entry topic. Follow the shipped
[Owen Fletcher template](../../data/json/npcs/robofac/NPC_Owen_Fletcher.json).

`dialogue_presentation` is optional and defaults to `"character"`. Use `"remote"` for an
intercom, radio, or similar device. Give the device a `name_unique`, as in the
[Hub 01 Intercom template](../../data/json/npcs/robofac/NPC_ROBOFAC_INTERCOM.json).
Remote dialogue uses that name without a suffix or class title, shows no portrait, and
does not offer Inspect NPC. This setting does not change the NPC's behavior or dialogue effects.

Put each `npc_class` variant after its base class in the same file. Forward `copy-from`
can leave the variant undefined at template validation. In `npc_class.skills`, write a fixed
base level as `"level": { "constant": 7 }`. A bare number is accepted for `bonus`, not for `level`.

## Faction membership and relations

Use the existing [NPC faction definitions](../../data/json/npcs/factions.json). Relations are
directional: what one faction does for another does not imply the reverse. Check the rule
from the acting faction's perspective. Use [merchant stock and prices](balance-merchant-prices.md)
when the change is about merchant supplies or currency rather than an NPC's identity.

Connect the template to [placement](add-a-building-layout.md) and [dialogue](add-npc-dialogue.md),
then load the data and verify the actual NPC appears with the intended class, faction, and
entry topic.
