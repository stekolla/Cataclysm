# Character creation migration

This inventory records the existing behavior to preserve as each page moves to shared UI
components. Page navigation is sequential: Tab moves forward and Shift+Tab goes back.
Advancing from Overview is a finish request, not a wrap to Points.

| Page       | Current responsibilities and rules to preserve                                                                                                                                                                                                                          |
| ---------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Points     | Select multiple pools, one pool, or Freeform. `points_left` owns initial budgets, cross-pool spending, and validity. Going back from this first page asks whether to leave creation.                                                                                    |
| Scenario   | Browse descriptions, costs, start locations, and restrictions; sort and filter. City availability restricts selection. Changing scenario resets stats, skills, bionics, and traits, picks a permitted default profession, and preserves or defaults hair where allowed. |
| Profession | Browse professions and preview starting equipment, skills, and other benefits. Choosing a permitted profession adjusts points, replaces profession-locked traits, adds perks, and rerolls age within its bounds.                                                        |
| Stats      | Adjust the four base attributes and preview derived effects. The creation rules own minimums, maximums, and the increased cost above the high-stat threshold.                                                                                                           |
| Traits     | Browse and toggle multiple traits and choose cosmetics. Keep cursor position separate from trait membership. Preserve conflicts, point caps and refunds, scenario/profession restrictions, locked traits, mandatory appearance choices, and the character preview.      |
| Bionics    | Browse starting CBMs, costs, and compatibility. Preserve point adjustments, conflicts, and locked or forbidden CBMs. The page is omitted if either the scenario or profession forbids bionics.                                                                          |
| Magic      | Browse and choose starting spells and levels. The page requires an available starting spell and is omitted if the scenario or profession forbids spells.                                                                                                                |
| Skills     | Adjust purchased levels, showing the next cost and profession-provided levels. Preserve the existing increment, refund, and level rules; profession bonuses are applied at finalization.                                                                                |
| Overview   | Edit name, gender, age, height, location, and appearance. Review starting benefits and equipment without changing the draft. Retain field limits, profession age limits, name-edit restrictions, and rerolls with either the current or a random scenario.              |

## State and completion

- [Character creation](../../src/newcharacter.cpp) edits the existing avatar and `points_left`.
  [Scenarios](../../src/scenario.h) and [professions](../../src/profession.h) define restrictions
  and starting content. Shared UI components display these values but do not own them.
- Page-local randomization is separate from the full-character reroll. The current New Game
  path does not offer a character template or preset picker; world difficulty presets belong
  to world setup. Continue loads an existing save rather than creating a character from it.
- Overview checks the point pools, asks before discarding spare points, and confirms finishing.
  An empty name can be generated at that point. The creation controller checks for an existing
  save name before finalizing; declining returns to Overview.
- Finalization applies profession skill bonuses, recipes, equipment, money, pets, vehicles,
  addictions, CBMs, martial arts, spells, and starting effects. The
  [New Game flow](../../src/main_menu.cpp) starts and saves the character after creation succeeds.
  Leaving creation cancels the pending game and cleans up its provisional world.

## Page layout and controls

The controller uses one ordered page list for both dispatch and the shared tab header.
Points, Bionics, and Magic retain their specialized editors and use that same header and
navigation. Bionics and Magic are included only when their starting-content rules allow them.
Each page keeps its input context and directional entry behavior.

Stats and Skills use the [shared settings list](ui-components.md) within the creation frame.
Left and Right change values a step at a time; Enter does not spend points. The header shows
remaining points, and the selected row describes the next cost and its effects. Skills shows
purchased levels separately from profession bonuses; brackets scroll recipe details independently
of the selection.

Overview uses the same settings layout. Appearance pickers use the same trait rules as the
Traits page, including point refunds when replacing a choice. **Review starting character**
opens a scrollable summary without changing the draft. Escape cancels nested editors and
pickers; Tab still requests finish and runs the creation checks.

Scenario uses a shared detail list. Browsing, sorting, or filtering does not change the draft.
City-dependent scenarios remain visible when cities are disabled, with an explanation in their
details. Choosing a different scenario prompts before resetting dependent choices; confirming
the current scenario is a no-op.

Profession uses a shared detail list with a tile preview of the highlighted profession.
Scenario-restricted professions remain inspectable but cannot be chosen. Point affordability
is advisory on this page and enforced at finish. Sort, filter, and random browsing do not
change the active profession. Changing professions requires confirmation; confirming the
current profession does not reroll age or alter points.

Traits uses the shared detail list and the same trait rules as the appearance pickers. Left and
Right switch between advantages, disadvantages, and neutral traits; Tab and Shift+Tab still move
between creation pages. Enter toggles the highlighted trait when allowed. Browsing does not
change the `[x]` selections. The details explain why a trait cannot be changed or which
appearance trait it replaces.

To validate the flow, use the [browser harness](../../build-scripts/README.md#interactive-browser-testing)
at normal and minimum sizes. Cover a default start, custom point spending and refunds, a
scenario and profession change, blocked trait changes, an over-budget finish, a reroll, and
cancellation before saving. Use ordinary laptop keys for at least one complete run.
