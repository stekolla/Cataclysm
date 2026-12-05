# Choose a UI pattern

Start with what the player needs to do. Use the [component gallery](ui-components.md#development-component-gallery)
to inspect the interaction and the [menu standards](change-a-menu.md) to choose its bindings.

| Player task                                   | Pattern and behavior                                                                                         | Component and gallery example                   |
| --------------------------------------------- | ------------------------------------------------------------------------------------------------------------ | ----------------------------------------------- |
| Select a simple action                        | Move through a vertical list and activate with Enter.                                                        | `uilist` · Basic selection menu                 |
| Select from a categorized collection          | Browse all groups in one vertical list. Headings provide context and never take focus.                       | Grouped `uilist` · Categorized selection menu   |
| Browse entries with substantial information   | Keep the list and wrapped details visible together. Scroll either independently.                             | `detail_list` · Long searchable grouped browser |
| Select multiple entries                       | Enter toggles a checkbox. Keep selections when search hides them and show a total.                           | `detail_list` · Grouped multi-selection         |
| Edit properties or configuration              | Align labels and values. Left and Right adjust values. Enter toggles, cycles, activates, or opens an editor. | `settings_list` · All settings controls         |
| Edit properties with substantial descriptions | Keep a contextual detail pane visible and refresh the description as values change.                          | `settings_list` · Grouped settings with details |
| Switch between distinct functional screens    | Tab and Shift+Tab switch tasks and restore the state of each screen.                                         | `tab_navigation` · Tabbed settings              |
| Browse exceptionally large collections        | Search within the grouped collection. Omit empty groups and keep focus by entry ID when possible.            | `detail_list` · Long searchable grouped browser |
| Review information before committing          | Present related sections simultaneously in a scrollable summary. Keep the explicit commit action visible.    | `sectioned_summary` · Read-only review          |
| Confirm a consequential action                | Explain the consequence and allow the player to cancel.                                                      | `query_popup` · Modal dialogs                   |
| Enter a short value                           | Open a focused editor. Enter accepts and Escape cancels.                                                     | `string_input_popup` · Single-line editor       |
| Read substantial text                         | Wrap the body and make it scrollable while keeping essential controls visible.                               | `scrolling_text_view` · Scrollable text         |

## Grouping and tabs

Ask whether moving to another tab changes the player's task or only changes which entries are
visible. Character creation stages, distinct character information panels, and separate
configuration scopes can use tabs. Profession, background, trait, item, recipe, and skill
categories describe entries in collections and belong in vertically grouped lists.

Show all groups initially, indent entries below neutral headings, and let Up and Down cross
group boundaries continuously. Omit empty groups. Use collapsible groups when expansion is a
meaningful interaction. For large collections, add search and filtering before considering a
separate category pane. Keep list and details visible together.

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
