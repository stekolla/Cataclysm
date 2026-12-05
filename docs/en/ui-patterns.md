# Choose a UI pattern

Start with what the player needs to do. Use the [component gallery](ui-components.md#development-component-gallery)
to inspect the interaction and the [menu standards](change-a-menu.md) to choose its bindings.

| Player task                                   | Pattern and behavior                                                                                               | Component and gallery example                             |
| --------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ | --------------------------------------------------------- |
| Select a simple action                        | Move through a vertical list and activate with Enter.                                                              | `uilist` · Basic selection menu                           |
| Select from a categorized collection          | Browse all groups in one vertical list. Headings provide context and never take focus.                             | Grouped `uilist` · Categorized selection menu             |
| Browse entries with substantial information   | Keep the list and wrapped details visible together. Scroll either independently.                                   | `detail_list` · Long searchable grouped browser           |
| Select multiple entries                       | Enter toggles a checkbox. Keep selections when search hides them and show a total.                                 | `detail_list` · Grouped multi-selection                   |
| Edit properties or configuration              | Align labels and values. Left and Right adjust values. Enter toggles, cycles, activates, or opens an editor.       | `settings_list` · All settings controls                   |
| Edit properties with substantial descriptions | Keep a contextual detail pane visible and refresh the description as values change.                                | `settings_list` · Grouped settings with details           |
| Switch between distinct functional screens    | Tab and Shift+Tab switch tasks and restore the state of each screen.                                               | `tab_navigation` · Tabbed settings                        |
| Browse exceptionally large collections        | Search within the grouped collection. Omit empty groups and keep focus by entry ID when possible.                  | `detail_list` · Long searchable grouped browser           |
| Review information before committing          | Present read-only sections in a scrollable summary or a vertical index. Provide a separate explicit commit action. | `scrolling_text_view` or `detail_list` · Read-only review |
| Confirm a consequential action                | Explain the consequence and allow the player to cancel.                                                            | `query_popup` · Modal dialogs                             |
| Enter a short value                           | Open a focused editor. Enter accepts and Escape cancels.                                                           | `string_input_popup` · Single-line editor                 |
| Read substantial text                         | Wrap the body and make it scrollable while keeping essential controls visible.                                     | `scrolling_text_view` · Scrollable text                   |

## Grouping and tabs

Ask whether moving to another tab changes the player's task or only changes which entries are
visible. Character creation stages, distinct character information panels, and separate
configuration scopes can use tabs. Profession, background, trait, item, recipe, and skill
categories describe entries in collections and belong in vertically grouped lists.

Show all groups initially, indent entries below neutral headings, and let Up and Down cross
group boundaries continuously. Omit empty groups. Use collapsible groups when expansion is a
meaningful interaction. For large collections, add search and filtering before considering a
separate category pane. Keep list and details visible together.

## Focus, activation, and layout

Use one primary highlight for focus. Show a committed single choice with a radio marker or
multiple choices with checkboxes. Focus movement only changes what the player is inspecting.
Enter commits or toggles when the focused entry is available. A muted entry can remain
inspectable if its details explain the restriction. Keep eligibility and committed choices in
the caller. Reserve a footer for hints from active bindings and allow details to scroll
independently with the compact-keyboard bindings.

See the [migration inventory](ui-navigation-inventory.md) for production examples.
