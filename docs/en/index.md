# Cataclysm: Fault Lines documentation

For contributors and agents working on the game and its bundled content. Follow the
[repository instructions](../../AGENTS.md), then start with the question you need to answer.
If you already know the symbol, data ID, or entity name, search for it in the source and docs.

| What you want to do                                               | Start here                                                                                                                                                                                                                                                                                 |
| ----------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Build, run, or verify the browser game                            | [Build and serve](../../build-scripts/README.md), [choose a focused check](../../tests/README.md#choose-validation-by-change), [capture gameplay state](browser-state.md), [save a development snapshot](browser-snapshots.md)                                                             |
| Decide where and how to implement functionality                   | [Architecture guidance](architecture.md), [architecture skill](../../.agents/skills/architecture/SKILL.md)                                                                                                                                                                                 |
| Write C++ or edit data                                            | [C++ conventions](cpp-conventions.md), [JSON inheritance and loading](inherit-json-definitions.md), [Game data queries](data-query.md)                                                                                                                                                     |
| Place, design, or verify a location                               | [Overmap placement](place-a-location-on-the-overmap.md), [map design skill](../../.agents/skills/map-design/SKILL.md), [building layouts](add-a-building-layout.md), [generated location checks](game-inspect.md), [lab room connectors](extend-a-lab-layout.md)                           |
| Change a tile or the world baseline                               | [Terrain and furniture](define-interactive-terrain.md), [fields](add-a-field.md), [traps](add-a-trap.md), [electric grids](wire-a-building.md), [map generation baseline](tune-regional-generation.md), [weather and world conditions](change-weather-and-world-conditions.md)             |
| Convert a map position or keep work running after an interruption | [Coordinates](convert-map-coordinates.md), [activities and save/resume](add-a-character-activity.md), [live items and safe references](work-with-live-items.md)                                                                                                                            |
| Define an item, recipe, reward, or merchant                       | [Items](define-an-item.md), [recipes and qualities](write-a-crafting-recipe.md), [loot groups](make-a-loot-group.md), [merchant stock and prices](balance-merchant-prices.md), [digital media](add-digital-media.md), [relics](define-a-relic.md)                                          |
| Change a fight or encounter                                       | [Combat balance](balance-combat.md), [damage and ammo effects](define-damage-and-projectile-effects.md), [monster definitions](define-a-monster.md), [spawn groups](control-monster-spawns.md)                                                                                             |
| Populate a location with robots                                   | [Robotics](robotics.md)                                                                                                                                                                                                                                                                    |
| Change character creation or capabilities                         | [Character starts](define-a-character-start.md), [traits and mutations](change-a-trait-or-mutation.md), [bionics](add-a-bionic.md), [status effects](apply-a-status-effect.md), [enchantments](attach-an-enchantment.md), [spells](add-a-spell.md)                                         |
| Change a vehicle or how it spawns                                 | [Vehicle parts](make-a-vehicle-part.md), [stock vehicles](define-a-stock-vehicle.md)                                                                                                                                                                                                       |
| Change the interface or add art                                   | [Menus and input](change-a-menu.md), [UI patterns](ui-patterns.md), [UI components](ui-components.md), [persistent options](change-a-game-option.md), [Dusk and ASCII art](dusk-ascii-art.md), [sprites](add-game-sprites.md), [tileset composition](change-the-bundled-tileset.md)        |
| Review Dusk tile art, lighting and visibility                     | [Dusk style guide](change-the-bundled-tileset.md#dusk-style-guide), [tile rendering](tile-rendering.md), [Dusk validation](dusk-validation.md)                                                                                                                                             |
| Script bundled behavior or expose a C++ API                       | [Lua lifecycle and hooks](write-bundled-lua.md), [C++ bindings](expose-cpp-to-lua.md)                                                                                                                                                                                                      |
| Add a person, a conversation, or a quest                          | [NPC setup](define-an-npc.md), [dialogue](add-npc-dialogue.md), [quest state and rewards](implement-a-quest.md)                                                                                                                                                                            |
| Plan a late-game storyline or expedition                          | [Late-game progression and expeditions](late-game-progression-and-expeditions.md)                                                                                                                                                                                                          |
| Decide what a change should achieve                               | [Gameplay tradeoffs](design-gameplay-tradeoffs.md), [survival pressure](design-survival-pressure.md), [quest design](design-a-quest.md), [factions and settlements](design-a-faction-or-settlement.md)                                                                                     |
| Check what is established in the world                            | [Timeline](cataclysm-timeline.md), [Free Merchants](free-merchants.md), [Hub 01](hub-01.md), [Old Guard](old-guard.md), [Tacoma Commune](tacoma-commune.md), [Mi-go](mi-go.md), [Mycus](mycus.md), [triffids](triffids.md), [XEDRA](xedra.md), [the Nether and XE037](nether-and-xe037.md) |

For the current flow and its validation checklist, see [character creation](character-creation.md).
For the overmap pipeline, road hierarchy, and saved neighborhood context, see
[how settlements and roads generate](settlement-generation.md).

For the map editor's autonomous designer, see
[location coverage and remaining physical gaps](location-design-coverage.md#remaining-physical-gaps)
and the [location design experiment history](location-design-history.md).

## Maintain a page

Read the current owner and check the claim against code, data, tests, or an established design
decision before changing it. Keep one answer in one place. Write the heading in the terms an
agent will search for. Separate shipped behavior, in-world claims, and design direction. Link
to maintained examples instead of copying field inventories. Before handing a change back,
verify its claims, formatting, and links, including inbound links to moved pages.
