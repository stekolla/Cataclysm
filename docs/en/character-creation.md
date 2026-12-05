# Character creation

Character creation has six fixed pages. Tab and Shift+Tab move between pages; Left and Right
move between categories on the browsing pages. Enter acts on the highlighted choice, and
brackets scroll details independently. Escape cancels a nested picker or asks before leaving
the draft.

| Page        | Responsibilities                                                                        |
| ----------- | --------------------------------------------------------------------------------------- |
| Scenario    | Choose starting circumstances and location. Search scenarios by name.                   |
| Profession  | Search compatible occupations and inspect their starting capabilities and equipment.    |
| Backgrounds | Toggle compatible experiences. The Selected category shows all active backgrounds.      |
| Traits      | Select aptitudes and other characteristics, or toggle independent mechanical traits.    |
| Identity    | Edit name, gender, age, height, and cosmetic traits, and inspect the character preview. |
| Overview    | Review starting conditions and capabilities, reroll, or select Begin Game.              |

There are no point pools. The four raw attributes start at 8; aptitude traits modify the
effective permanent values through the existing mutation enchantments. Profession and
background skills use the highest grant per skill. Scenario difficulty and profession
advantage are separate descriptions, not scores or eligibility rules.

The [creation controller](../../src/newcharacter.cpp) edits an avatar draft and tracks
background IDs and independently selected traits until the game begins. It derives active
traits from those choices plus mandatory scenario and profession grants. Changing an earlier
choice asks before dropping incompatible selections. Appearance is independent except where
a mechanical trait determines it, such as Albinism changing skin tone.

Begin Game validates the draft and retains existing name collision confirmation. It applies
starting benefits and passes control back to the existing [New Game flow](../../src/main_menu.cpp).
Randomized equipment previews are examples. Spells and bionics can be granted by authored
content but cannot be picked separately. There is no character template picker.

For in-game validation, use the [browser harness](../../build-scripts/README.md#interactive-browser-testing)
at standard and minimum sizes. Exercise all six pages using compact keyboard controls.
Check a default start, an exceptional profession, a challenging scenario, overlapping
background grants, opposing aptitude selections, cosmetic edits, incompatible-selection
confirmation and cancellation, mutant and bionic starts, both rerolls, and save and reload.
