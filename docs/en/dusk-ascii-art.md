# Dusk and small colorized ASCII art

## Shared title

The [homepage](../../build-data/web/shell.html) and the default [game title](../../src/main_menu.cpp)
use [one drawing of a lake at dusk](../../build-data/web/dusk.js). Keep the wordmark, cabin,
low sun and their reflections in the same places. The homepage adds a short description and
two launch options, **Play fullscreen** and **Play in this tab**. The game replaces those with
the keyboard menu, a hint and the build version.
The game draws the scene as a cached SDL texture behind the menu so dialogs can cover it.

The [game palette](../../data/raw/colors.json) pairs a deep blue background with warm off-white
text. Amber picks out shortcuts and the selected title action. Muted blue-gray recedes, pale
cyan draws attention to information, green signals benefits and coral signals danger.
Keep the meaning legible from the words and shapes as well as the hue.

## Small illustrations for future use

These sketches are art direction for later work. The current change ships the shared title and
palette. Keep detailed scenery for occasional moments such as a title, loading or death screen.
Small art should leave room for the player to imagine the details.

1. **Start with the silhouette.** Sketch in one color on a monospaced grid. Most objects fit in
   12–20 columns and 5–9 rows. Give a creature another row if its posture needs it.
2. **Choose one identifying feature.** A rolled bedroll, a stinger or a leaning gait does more
   work than another row of shading. For a person, let a coat, pack or tool carry the identity.
   Leave faces abstract.
3. **Let the characters show.** Use spaces to separate limbs and open handles. Use ordinary
   punctuation for small details, `╱ ╲ ╭ ╮ ─ │` for edges, `▄ ▀ █` for weight and `░ ▒ ▓` for
   texture. Keep large areas quiet. Check that each character occupies one cell in the chosen font.
4. **Color by material.** Start with a dark and light tone for the main material. Add a second
   family when it helps separate parts. Spend the brightest accent on the detail people should
   see first. The examples use a few extra illustration shades beyond the game's 16 text colors.
5. **Check at reading size.** Hide the colors and the caption. Can you tell what the subject is
   and which way it faces? Restore the colors and check that the accent leads to the same answer.
   When a sketch needs magnification, simplify its interior or open more space around the outline.

### Items

![Firefighter’s helmet, storm lantern, hiking pack, welding goggles, first aid case and survival knife](assets/dusk-items.svg)

The helmet reads from its broad brim and numbered shield. The lantern leaves the space around
the flame open, with cool metal around warm glass. On the pack, two straps connect the bedroll
to the bag. The much simpler goggles, case and knife each keep one strong shape.

### Monsters

![Shambling zombie, giant wasp, antlered horror, giant spider, spore-shedding fungaloid and floating eye](assets/dusk-monsters.svg)

The zombie reaches past its feet, the wasp points its stinger away from the wings and the
spider's legs frame a cluster of eyes. The antlers, falling spores and trailing tendrils make
the stranger creatures recognizable without showing detailed anatomy.

Both sheets contain editable text. In the [item source](assets/dusk-items.svg) and
[monster source](assets/dusk-monsters.svg), each group is one sketch, each text element is
one row and each span colors a run of characters. Preserve the spaces when editing a row.
