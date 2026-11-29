# Triffids

Design a triffid site as an ecosystem the player can disrupt, not a fortress with a ruler.
[Mobile triffids and rooted growths](../../../../../data/json/monsters/triffid.json) serve
different roles. A defender with fungicidal thorns suggests a specific pressure on the ecosystem
without requiring an explanation of how it adapted.

The [Heart](../../../../../data/json/monsters/triffid.json#L290) is visibly connected to the walls
in [its lair](../../../../../data/json/mapgen/triffid/triffid_heart.json).
[Killing it makes the surrounding roots crumble](../../../../../src/mondeath.cpp#L407). Use that
dependency to make routes and objectives legible: an impassable root wall becomes a route once
the player disrupts what sustains it. The effect is local. It does not settle whether triffids
think, were engineered, or share a single intelligence.
