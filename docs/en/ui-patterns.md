# Choose a UI pattern

Start with what the player needs to do. Use the [component gallery](ui-components.md#development-component-gallery)
to inspect the interaction and the [menu standards](change-a-menu.md) to choose its bindings.

| Player task                                   | Pattern and behavior                                                                                         | Component and gallery example                   |
| --------------------------------------------- | ------------------------------------------------------------------------------------------------------------ | ----------------------------------------------- |
| Select a simple action                        | Move through a vertical list and activate with Enter.                                                        | `uilist` · Basic selection menu                 |
| Select from a modest categorized collection   | Browse all groups in one vertical list. Static headings provide context and never take focus.                | Grouped `uilist` · Categorized selection menu   |
| Browse entries with substantial information   | Keep the list and wrapped details visible together. Scroll either independently.                             | `detail_list` · Long searchable grouped browser |
| Select multiple entries                       | Enter toggles a checkbox. Keep selections when search hides them and show a total.                           | `detail_list` · Grouped multi-selection         |
| Edit properties or configuration              | Align labels and values. Left and Right adjust values. Enter toggles, cycles, activates, or opens an editor. | `settings_list` · All settings controls         |
| Edit properties with substantial descriptions | Keep a contextual detail pane visible and refresh the description as values change.                          | `settings_list` · Grouped settings with details |
| Switch between distinct functional screens    | Tab and Shift+Tab switch tasks and restore the state of each screen.                                         | `tab_navigation` · Tabbed settings              |
| Browse a large hierarchical collection        | Expand groups in the list, or search across the whole current view.                                          | `catalogue::tree` · Hierarchical catalogue      |
| Review information before committing          | Present related sections simultaneously in a scrollable summary. Keep the explicit commit action visible.    | `sectioned_summary` · Read-only review          |
| Confirm a consequential action                | Explain the consequence and allow the player to cancel.                                                      | `query_popup` · Modal dialogs                   |
| Enter a short value                           | Open a focused editor. Enter accepts and Escape cancels.                                                     | `string_input_popup` · Single-line editor       |
| Read substantial text                         | Wrap the body and make it scrollable while keeping essential controls visible.                               | `scrolling_text_view` · Scrollable text         |

## Grouping and tabs

Ask whether moving to another tab changes the player's task or only changes which entries are
visible. Character creation stages, Journal views, and separate configuration scopes can use
primary tabs. Use `tab_navigation` and the [shared tab renderer](ui-components.md#framed-menus).
Profession, background, trait, item, recipe, and skill
categories describe entries in collections. They don't inherently need tabs or a separate
navigation pane.

Use a simple vertical list for small collections and static headings for modest categorized
collections. Use an expandable vertical tree when scrolling past unrelated entries makes a
large catalogue hard to browse. Always omit empty groups. In a tree, Up and Down move through
visible rows, Right opens a group or moves to its first child, Left closes a group or moves to
its parent, and Enter on a group toggles it without activating an entry. Search must find
entries inside collapsed groups; reveal the matches without replacing the normal expansion
state. Restore focus and expansion by stable IDs.

[Crafting](../../src/crafting_gui.cpp) and [Construction](../../src/construction.cpp) are
specialized catalogue browsers. Crafting keeps requirements and the item preview visible
alongside the recipe tree; Construction keeps one pane for project details. Add information
panes only when seeing that information simultaneously helps the player decide. Scroll each
pane independently without moving list focus.

Use [`menu_style::pane_layout`](../../src/ui/pane_layout.h) for multi-pane layouts. Center pane
headings in the top border, between junctions. Keep a blank column beside the content on both
sides and reserve a separate trailing column for scrollbars, even when the pane does not overflow.

Crafting lists only recipes the character has learned or can access through references or
nearby helpers. Recipes remain visible when their ingredients, tools, or other crafting
requirements are missing. Press `;` to show only recipes the character can make now, or
press it again to restore the full known list. The filter applies to searches and recipe views.
When speed differs from normal, the Requirements pane shows the base time, effective crafting
speed, and non-neutral modifiers beneath the estimate. Focus is not a crafting speed modifier.

In Crafting, `[` and `]` scroll Requirements, `(` and `)` scroll Result, and `a` switches
between summarized and complete alternative requirements. Construction uses `[` and `]`
to scroll Details. The menus show the active bindings; the defaults don't require a keypad.

## Match the layout to the task

| Player activity | Layout objective                                            |
| --------------- | ----------------------------------------------------------- |
| Browsing        | Maximize useful visible entries and descriptions.           |
| Editing         | Present compact, aligned controls and their current values. |
| Customizing     | Keep editable properties next to their visual result.       |
| Reviewing       | Present important information simultaneously.               |
| Confirming      | Explain the consequence with minimal interaction.           |

Order content by player relevance, frequency, complexity, and natural progression. Put
ordinary or recommended options first. Use explicit category or workflow order, and sort
equally relevant alternatives alphabetically. Do not let translated labels, IDs, or data
load order determine semantic order.

Size panes to their content and the available viewport. In a full-screen browser, scrollable
lists and details should reach the footer after accounting for navigation and actual header
content. Keep short editing forms compact; an empty summary should not occupy space or
have a divider. On narrow displays, stack summary sections instead of forcing narrow
columns. Use headings, aligned values, and spacing to distinguish information from actions.

Select the interactive component separately from the presentation. For example, a
`catalogue::tree` owns expandable navigation, while the [shared framed-menu primitives](ui-components.md#framed-menus)
own its panes, headings, and footer. A preview can render specialized content inside a pane;
it does not need another outer frame.

Show the actual current value next to its label. Use descriptions to explain gameplay
results and restrictions, including what ordinary values do; do not expose internal flags
or IDs. In a summary, omit empty sections and repeated information. Keep the main action
visible when the summary scrolls.

## Focus, activation, and layout

Use one primary highlight for focus. Show a committed single choice with a radio marker or
multiple choices with checkboxes. Focus movement only changes what the player is inspecting.
Enter commits or toggles when the focused entry is available. A muted entry can remain
inspectable if its details explain the restriction. Keep eligibility and committed choices in
the caller. Reserve a footer for hints from active bindings and allow details to scroll
independently with the compact-keyboard bindings.

Do not confirm routine, reversible draft edits or changes to automatic defaults.
Confirm loss of deliberate customization or consequential operations, naming the actual
losses and leaving the draft unchanged on cancellation. Use stronger warnings only for
consequences such as overwriting a save.

See the [migration inventory](ui-navigation-inventory.md) for production examples.
