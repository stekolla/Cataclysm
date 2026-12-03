# Write a crafting recipe

Start with a comparable [recipe](../../data/json/recipes). Choose the output and how it is
made before adding a menu entry. Use `reversible` only when the generated disassembly behavior
is what you want; use a separate `uncraft` definition when it needs different requirements or
results. Check both consumers in [the recipe loader](../../src/recipe.cpp).

## Requirements and tool qualities

Reuse shared [requirements](../../data/json/requirements) for recurring component, tool, or
quality alternatives. Components are consumed; a tool or quality requirement describes access
to a capability, with tool charge use where specified. A quality is not an item ID. Check
the required tier and any speed effect in [the quality data](../../data/json/tool_qualities.json).

## Organize the crafting menu

Follow [nested categories](../../data/json/recipes/nested_categories.json) when several recipes
should be shown under one collapsible entry. A nested category does not make an item; its list
contains existing recipes or nested categories. It is not an inventory sorting category.

Load the data and craft the result with a sufficient and an insufficient set of supplies.
Check actual quantities, disassembly if enabled, and visibility if grouping changed.
