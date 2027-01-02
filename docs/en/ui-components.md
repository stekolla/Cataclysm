# UI components

Use the smallest existing component that fits the interaction. Compose with the game's
character-cell UI and follow the [keyboard and menu standards](change-a-menu.md). The browser
build uses these same components; do not add a separate browser-native UI.

## Development component gallery

In the development browser build, press `Ctrl+G` at the title screen to open the
**UI Component Gallery**. This debug shortcut is not shown in Settings or anywhere else on
the title screen. The gallery is not available in distribution builds. It does not create
or load a world, and edits are discarded when you leave a demonstration.

The gallery exercises selection menus (paging, filtering, categories, and secondary columns),
every settings-list control, modal dialogs, single-line and multiline editors, scrolling
text, and presentation primitives. In **Long searchable grouped browser**, use Tab and Shift+Tab
to switch between the populated Samples tab and the empty History tab. Use `/` on Samples and
enter an unmatched filter to compare the no-results message. **Layout stress** collects narrow layouts, wide characters,
long labels and descriptions, wrapped hints, and empty or unavailable entries. For a truly
empty list, `uilist::query()` returns `UILIST_ERROR` before opening a window; the demonstration
reports that result. To inspect an open menu with no matches, enter an unmatched filter in
**Searchable selection menu**.

Use the [browser harness](../../build-scripts/README.md#interactive-browser-testing) to
exercise the real controls and inspect screenshots at different canvas sizes. Escape backs
out of the current screen; the gallery remembers which demonstration you opened. Most
demonstrations reopen with fresh values; Hierarchical catalogue restores its browsing state.

**Shared menu layout** toggles one, two, or three panes with Left and Right, summary and
headings with Up and Down, and tabs with Enter. Use `<` for full height, `>` for narrow width,
and `/` to hide or show the wrapped footer. With tabs on and the layout narrow, cycle through the
whole strip with Tab and Shift+Tab. The active label stays visible even when other tabs are
off-screen. The third pane uses the real borderless item renderer.
Use **Grouped settings with details** and **Read-only review** to check hosted components and
unframed summary columns respectively.

### Compact-keyboard acceptance

Use the existing demonstrations with a fresh harness profile on a conventional US layout. Don't
use a mouse, Page Up/Down, Home/End, function keys, Insert, forward Delete, or the number pad for
the compact pass.

| Demonstration                                      | Verify                                                                                                                           |
| -------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------- |
| Long selection menu                                | Arrow through rows, page in both directions, and jump to both ends.                                                              |
| Searchable selection menu                          | Open, edit, and clear the filter; confirm selection and verify entry hotkeys still work.                                         |
| Categorized selection menu                         | Switch categories and select without using an entry hotkey.                                                                      |
| All settings controls / Long settings list         | Navigate, edit each control type, and scroll a long description without moving selection.                                        |
| Grouped settings                                   | Expand and collapse a group; enter and leave a nested editor.                                                                    |
| Tabbed settings                                    | Switch among General, Advanced, Additional, and Empty. Check restored selection, expansion, and scroll; edit values and resize.  |
| Modal dialogs                                      | Confirm and cancel; verify focus returns to the caller.                                                                          |
| Long searchable grouped browser                    | Page down to the footer, scroll details independently, and toggle the optional summary with Enter before and after resizing.     |
| Hierarchical catalogue                             | Open a group, search for Rope in collapsed Supplies, clear the search, and reopen the demo. Scroll details without moving focus. |
| Grouped single selection / Grouped multi-selection | Move focus independently of committed choices and retain choices through filtering.                                              |
| Grouped settings with details                      | Change a value, scroll the full-height controls, and scroll a long description independently.                                    |
| Compact customization with picker                  | Cycle with Left/Right, open the full picker with Enter, and verify the preview and value stay unchanged on cancellation.         |
| Read-only review                                   | View multiple sections, resize to stack them, and scroll without hiding the commit action.                                       |
| Compact report                                     | Verify that a single column fills the available width and the summary remains visible while scrolling.                           |
| Read-only character inspection                     | Resize to stack the sections below the borderless sprite. Shrink the height until the preview is omitted.                        |
| Single-line and multiline editors                  | Type punctuation, move the caret, delete, confirm, and cancel.                                                                   |
| Scrollable text                                    | Scroll with arrows and exercise the compact page shortcuts.                                                                      |

Verify that hints show the configured bindings, including after rebinding. Test extended
alternatives separately. The [browser testing workflow](../../.agents/skills/browser-testing/SKILL.md)
also covers gameplay interfaces and reporting unverified cases.

When introducing or materially changing a reusable UI component, add or update an appropriate
gallery demonstration so its appearance and interaction behavior can be evaluated independently
of gameplay. Individual gameplay screens do not need their own demonstration. Add a function
and a menu entry in [the gallery implementation](../../src/ui/component_gallery.cpp). use the
production component, fixed sample data, and local state. Leave limitations visible and
document how to reproduce them rather than working around them in the gallery.

### Known component limitations

Outside the gallery, some legacy debug pickers with custom input contexts still have extended-only fast paging,
although their rows remain reachable with ordinary navigation.

In custom selection menus, a conflicting action or entry hotkey takes precedence over the
default text-scroll binding. Provide a local alternative if the menu has substantial descriptions.

## Foundational infrastructure

| Infrastructure                                                                         | Use                                                                 | Limits                                                                                       |
| -------------------------------------------------------------------------------------- | ------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| [`text_grid`](../../src/ui/text_grid.h) and the [SDL renderer](../../src/sdltiles.cpp) | Draw text and borders in character cells.                           | The grid owns presentation data. Keep selection and gameplay state in the caller.            |
| [`ui_adaptor`](../../src/ui_manager.h)                                                 | Register resize and redraw callbacks, including for nested screens. | Own the adaptor for the screen's lifetime. Redraw should reflect state, not change gameplay. |
| [`input_context`](../../src/input.h)                                                   | Register actions, handle input, and look up live keybindings.       | Register only relevant actions; avoid physical key checks for ordinary navigation.           |
| [Colors](../../src/color.h)                                                            | Use the existing palette and highlight helpers.                     | Color alone should not convey important state.                                               |

### Draw a component on the text grid

Use the existing menu component when it fits. A custom view can bind a grid to an
[`ui_adaptor`](../../src/ui_manager.cpp) as in this example. The owner keeps both objects
alive for the duration of the screen.

```cpp
text_grid panel;
ui_adaptor ui;
ui.on_screen_resize([&](ui_adaptor& view) {
    panel = text_grid(point_zero, point(TERMX, TERMY));
    view.position_from_window(panel);
});
ui.on_redraw([&](ui_adaptor&) {
    panel.clear();
    draw_border(panel);
    panel.print(point(2, 1), c_white, _("Inventory"));
    panel.present();
});
ui.mark_resize();
```

The constructor takes the origin and size in cells, with width before height. Copies share the
same storage. Replacing a grid during resize leaves existing copies attached to the old storage,
so redraw callbacks should read the current grid. Use [formatted output](../../src/output.h)
for color tags, wrapping and truncation. Present the finished grid in the redraw callback.
The renderer publishes only changed rows. When a dialog closes, the UI manager invalidates the underlying views so their callbacks can redraw the covered cells.

For direct SDL drawing over text, create a [grid_overlay](../../src/ui/grid_overlay.h)
after presenting the grid. Pass the grid or a cell origin and size. Skip drawing if the
scope evaluates to false. Keep all sprites, highlights and labels inside the scope.
It clips to the intersection with the parent clip, restores that clip on exit and
invalidates the covered cells for the next grid redraw. Use `grid_overlay::full_display()`
for a splash image in physical display pixels.

See the [auto pickup editor](../../src/auto_pickup.cpp) for an example with several grids.
World maps use [tile viewports](tile-rendering.md#other-views-to-check).

## Presentation primitives

| Primitive                                        | Use                                                                                                                                           | Limits                                                                                                            |
| ------------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| [Menu geometry](../../src/ui/pane_layout.h)      | Calculate the frame, optional global regions, padding, panes, scrollbars, and footer.                                                         | The caller selects the responsive arrangement.                                                                    |
| [Borders and titles](../../src/ui/menu_style.h)  | Draw the shared frame, centered title, dividers, and pane headings.                                                                           | Do not draw another outer border when hosted.                                                                     |
| [Primary tabs](../../src/ui/menu_style.h)        | Use `draw_menu_tabs` with `tab_navigation` and the shared menu layout.                                                                        | For distinct functional views, not categories in one collection.                                                  |
| [Scrollbar and wrapped text](../../src/output.h) | Show overflow and current position with `scrollbar`; use `foldstring` and text-width helpers for translated copy.                             | A scrollbar does not own scroll position. Bound the text by its region.                                           |
| [Status and progress popups](../../src/popup.h)  | Use `static_popup` for short status messages and `throbber_popup` for indeterminate work.                                                     | Neither measures progress or replaces a confirmation dialog.                                                      |
| [Action hints](../../src/ui/action_hints.h)      | Format an ordered list of relevant actions with active keyboard bindings. Use the wrapped line count for layout and draw in a dedicated area. | Presentation only; the screen registers and handles actions. Budget space for longer translations and rebindings. |

### Framed menus

Gameplay screens own content and interactions. Shared presentation primitives own screen
geometry, titles, borders, dividers, padding, and footer placement. Do not reconstruct geometry
or draw the same frame cells again in individual screens.

Use the existing rows for emphasis. For a custom list, call `menu_style::draw_selection` before
printing the focused row with `menu_style::selected()`. Pass the content origin and width. The
marker uses a blank cell immediately to the left when available. Keep status symbols and
keybindings visible. Use `menu_style::draw_section` for an inline section label or wrap the
label with `text_viewport::section_heading` before folding it for `text_viewport::draw`.
Keep that markup local to the viewport. These treatments need no extra padding or rows.

1. Measure wrapped hints with `format_action_hints` and `menu_text_width`. Reserve the maximum
   across normal focus states so changing the selected entry does not move the footer. The
   formatter uses the input context's localized display names; don't substitute key names in
   individual screens.
2. Pass the available dimensions and pane weights to `calculate_menu_layout`. One pane is the
   default; specify a minimum drawable width and whether to reserve a scrollbar per pane. Set
   unused summary, lower content, and footer to zero rows. Set `primary_tabs` to reserve the
   canonical strip; use `top = 0` when the tabs themselves top the frame, as in character creation.
   Enable `pane_headings` to put labels in a dedicated pane border below any tabs or summary.
   For a standalone frame without tabs or a summary, use `pane_headings_on_frame` instead to
   replace the global title with pane headings in the outer top border. In the gallery's framed
   layout demo, hide the summary and tabs while leaving headings enabled to see this mode.
   Set `max_content_rows`
   for a compact standalone window. If the layout does not fit, try a smaller arrangement (for
   example, Crafting omits Result) or show the shared insufficient-space message.
3. Draw with `menu_style::draw_menu`, then overlay labels with `draw_heading` and draw tabs with
   `menu_style::draw_menu_tabs` as needed. The renderer connects the tabs to the frame, trims
   labels by display width, and keeps the active tab in view without changing navigation state.
   Use the returned regions for list viewports, `text_viewport`, and
   the footer. Coordinates are window-local;
   widths and heights are exclusive extents. `pane_layout::left` and `right` are boundary cells,
   not text columns. Use `pane_dividers = false` for unframed columns.
4. In a hosted component, let the parent draw the outer frame and global navigation. Set `top`
   to the first available row and `pane_width` to leave space for a side preview. Draw only the
   internal structure and regions the host delegated; reserve no second global footer. A
   specialized renderer that needs a subwindow should use the calculated pane `interior` if it
   already applies padding and draws a scrollbar, or `content` if it does not. Refresh the parent
   first, then draw the embedded window without its own frame.

See [Construction](../../src/construction.cpp) for a two-pane screen and
[Crafting](../../src/crafting_gui.cpp) for an embedded renderer and two-pane fallback. Keep custom
rendering limited to content or interfaces where ordinary menu structure does not fit, such as
map overlays and independently focused trade panes. Record deviations in the
[presentation audit](ui-navigation-inventory.md#framed-menu-presentation-audit).

[NPC dialogue](../../src/dialogue_win.cpp) is a specialized two-pane screen, not a detail list.
Its centered modal gives the larger pane to a top-aligned transcript that follows the latest
exchange on overflow. Store the speaker and speech separately from narrative actions; append to
the transcript only when something happens in the conversation. The response pane and transcript
scroll independently.
For a [remote NPC](define-an-npc.md#classes-and-templates), omit the character preview and
inspection action so the responses start at the top of the right pane.

### Existing-character previews

Use [the existing-character preview](../../src/character_preview.h) for actual equipment and
appearance, not the prospective profession outfit used in character creation. Pass the
character by reference during the owning UI's redraw, after refreshing the text window.
Reserve an empty region from the shared layout. At short heights, prefer readable content
over the sprite. This preview does not own a window or a character and does not use character
creation's message or zoom cleanup.

For a read-only inspection, [`sectioned_summary`](../../src/ui/sectioned_summary.h) can pin a
preview above the right-hand column, or above stacked sections at narrow widths. Set `compact`
on a standalone page to center it and fit its wrapped sections without exceeding the viewport.
Put the relationship section first and mark it `right` to keep it directly below the sprite in
both layouts. Show all four attributes before equipment; use “Unknown” for estimates the player
cannot make. Returning to dialogue should leave the topic, selection and transcript unchanged.

A compact report without a preview or populated right column uses the full text width.
When columns differ in length, each stops at its last visible row.
[Morale](../../src/morale.cpp) keeps totals in the subtitle while the sources scroll.

A host with its own tabs and input loop can call `sectioned_summary::fold_sections` with
its one- or two-pane menu layout. Draw the returned columns with `text_viewport` and use
the longer column to size the scrollbar. [Vehicle Statistics](../../src/vehicle/veh_interact.cpp)
uses this approach to keep vehicle gauges and action shortcuts visible while scrolling.

For standalone text, [`show_scrolling_text`](../../src/ui/scrolling_text.h) hosts
`scrolling_text_view` in a shared frame with live keyboard hints. Supply an input context
with compact paging bindings, as in [martial arts](../../src/martialarts.cpp). The view owns
the left border and leaves a blank column on each side of the text.

### Shared visual conventions

Use a neutral frame, a visible title, and one prominent highlight on the selected row. Align
settings and their values in separate columns and mark values that respond to Left and Right.
Use action-oriented labels without a value for commands. Mute disabled controls and prevent
their activation. Headings, separators, and informational values are visually distinct and not
selectable. Where a component supports categories, indent their contents consistently and show
whether the category is expanded.

Separate the selected row's description from keyboard hints; wrap both without crowding out the
list. Use the existing semantic warning and error colors for meaningful state. Keep window
dimensions stable while changing selections or values, and recalculate layout on viewport
resize. Do not introduce a theme engine, decorative controls, or mouse-dependent interactions.

## Interactive components

| Component                                                  | Prefer it for                                                                    | Limits                                                                                                                                    |
| ---------------------------------------------------------- | -------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------- |
| [`uilist`](../../src/ui.h)                                 | Selecting an item or action, with optional search, categories, and descriptions. | Use the settings list rather than encoding editable values into ordinary list strings and custom key handlers.                            |
| [`query_popup`](../../src/popup.h)                         | Confirmations, warnings, and modal decisions.                                    | For transactional changes, the caller owns the decision and applies it explicitly.                                                        |
| [`string_input_popup`](../../src/string_input_popup.h)     | Short text and numeric entry.                                                    | Single line; check whether input was confirmed and validate it before updating the value.                                                 |
| [`string_editor_window`](../../src/string_editor_window.h) | Longer, multiline text editing.                                                  | The caller provides the window and owns the edited text. Supply a title for a standalone frame; leave it empty when embedding the editor. |
| [`scrolling_text_view`](../../src/output.h)                | Read-only text that needs independent scrolling.                                 | The caller provides the window and input handling.                                                                                        |
| [`sectioned_summary`](../../src/ui/sectioned_summary.h)    | Scrollable read-only sections visible together, with fixed contextual actions.   | Wraps and stacks sections at narrow widths. The caller supplies text, optional preview, and validation.                                   |
| [`settings_list`](../../src/ui/settings_list.h)            | Editing several settings alongside related actions and read-only information.    | Standalone, tabbed, or embedded in a full-screen page with an optional caller-drawn side panel. The caller owns values and validation.    |
| [`detail_list`](../../src/ui/detail_list.h)                | Browsing entries with substantial read-only details.                             | The caller provides stable entry IDs, formatted details, and any contextual actions. Use `select_entry` to start on the current value.    |
| [`catalogue::tree`](../../src/ui/catalogue_tree.h)         | Navigating large expandable hierarchies inside a specialized browser.            | The caller owns input bindings, search, data, expansion policy, rendering, and entry activation.                                          |
| [`tab_navigation`](../../src/ui/tab_navigation.h)          | Switching between distinct functional screens.                                   | Owns tab order and active tab, not tab contents or list selection.                                                                        |

Use a detail list for a two-pane browser. Supply `page.sections` for vertical grouping
or `page.entries` for a flat list. Group headings and spacing contribute to scrolling
without taking focus. Grouped lists default to a 40 percent list pane. The layout can
override the split, and a full-screen host can reserve space for a caller-drawn preview.

`selected_id()` reports keyboard focus. For a committed choice, set `entry.committed`
from caller state and choose single or multiple selection markers in the layout.
Moving focus only updates the details. Mark unavailable entries `muted` and use each
action's availability predicate to enforce whether an entry can be used.

Use a page `describe` callback to generate details on demand. Up and Down move focus
and the description scroll actions move only the detail pane. When filtering, rebuild
with `set_sections`, retaining stable entry IDs and committed choices in the caller.
Empty groups are omitted. Provide an empty-state description and use `set_summary`
for compact information such as the active filter or number selected. It wraps to the
available width and takes no rows when empty. Embedded browsers fill the available height;
standalone browsers continue to respect their modal height.

Use multiple pages for distinct functional screens. Tab and Shift+Tab restore the
last focused entry on each page. See the [pattern guide](ui-patterns.md).
An empty page uses one padded content region and displays the supplied `empty_text`.
When a filter excludes entries from a populated collection, pass `filtered` to `set_sections`
so a page without matches displays the shared no-results message. Use action availability
predicates to hide and block entry-specific commands when there is no selection.

For large catalogues with nested categories, use `catalogue::tree` instead of static
headings. Add groups and their entries with stable IDs, and pass a separate identity for
counting entries that appear in more than one nested path. Rebuild from the complete current
view, not only visible rows; during search, retain ancestors of matches and expand them using
temporary state. Handle a leaf's Enter only when the tree does not consume it. Combine the
tree with [`text_viewport`](../../src/ui/text_viewport.h) for independently scrollable details
and [`action_hint`](../../src/ui/action_hints.h) for current bindings.

Use [`pane_layout`](../../src/ui/pane_layout.h) with the columns occupied by the frame or
dividers as its bounds. Use the resulting content origin and width for both headings and
body text, and reserve its scrollbar column separately.

The [mission interface](../../src/mission_ui.cpp) is the first production example. An asterisk
marks the tracked mission independently of the highlight. Enter tracks the selected active
mission and closes the list. Browsing, changing tabs, and leaving with Escape do not change
tracking.

The [Journal](../../src/faction.cpp) uses four tabs for followers,
known factions, discovered lore, and recorded creatures. Its follower commands check
contact and mission state before acting, then refresh the entries without closing the list.
The other tabs are browse-only.

The [mutation interface](../../src/mutation_ui.cpp) groups Passive and Activatable entries in one list. Enter uses the selected mutation where applicable; a saved shortcut
uses its mutation from either group. Saved shortcuts take precedence over conflicting
navigation bindings. If `[` or `]` is assigned to a mutation, `7` or `9` scrolls that
direction instead. Use `=` to reassign the selected shortcut and `,` to toggle its sprite.
Mutation execution happens only after the detail list closes so targeting can use the map.

The [bionics interface](../../src/bionics_ui.cpp) keeps current and maximum power in the
summary. Each installed instance has its own row with costs, fuel settings, and
installation details. When slots are enabled, `!` shows overall slot occupancy. Saved
shortcuts select and use bionics in either group. If one conflicts with a displayed
command, use its alternate binding. `7` and `9` scroll details when `[` and `]` are assigned.
Activation and deactivation happen outside the list; the menu restores selection when
the action does not return the player to the map.

For substantial contextual descriptions, enable `layout.detail_pane` to display a persistent
side pane. The full-screen host uses the available height unless a row limit is specified.
For a compact customization form, cap the controls width and reserve space for an adjacent
preview. Simple settings use the bounded description area. An enumeration's optional
`pick` callback handles Enter without changing Left/Right cycling. The caller owns
acceptance and cancellation of the picker.

For a settings list, add typed rows with accessors to the caller's draft, then select the
appropriate initial row. Associate child rows with a category row ID; they are hidden and
cannot be activated while collapsed. Use `enabled` to gate edits, and
`inspect_when_disabled` for rows whose explanations should still be selectable. Use a
read-only row for information that never needs selection. Use nonselectable headings
for grouping when expansion and collapse have no purpose.

For a single page, add rows with `add_row(row)`. For peer pages, create named tabs with
`add_page(label)` and pass the returned page ID to `add_row(page_id, row)`. Category parents
must be on the same page as their children. Tab and Shift+Tab switch pages through
`tab_navigation`; the settings list restores each page's selected row, category expansion,
and list scroll position. Row shortcuts only apply on the current page; screen-wide commands
remain available.

Left and Right adjust booleans, enumerations, and numbers; Enter activates a command, toggles
or cycles a value, or opens a nested editor. Use the bounded integer control for simple values.
When the caller owns numeric rules, supply a formatted display value, an adjustment callback,
an editable value, and a submission callback that returns validation errors. The component
does not interpret the caller's numeric format or bounds.

Use a description callback for text that changes with the selection or value. Long descriptions
scroll separately from the rows. The component registers `SETTINGS_DESCRIPTION_UP` and
`SETTINGS_DESCRIPTION_DOWN` (`[` and `]`) when descriptions exist. Existing local `SCROLL_UP`
and `SCROLL_DOWN` bindings take precedence for compatibility. Override the description actions
locally only where they conflict. Give long settings lists local compact paging and endpoint
bindings after checking their contextual commands. Use a contextual command for shortcuts that
should preserve the selection, and confirm consequential changes in the caller.

See [primary world setup](../../src/worldfactory.cpp) and
[advanced world settings](../../src/options.cpp) for draft editing without registration or
persistence. Advanced settings uses the option model for value formatting, validation, and
prerequisites, and adjusts layout preferences for its longer labels.
The [global Options interface](../../src/options.cpp) is the multi-page reference: it
uses the same option adapter, but the options subsystem owns save/discard and applies
confirmed changes.

### Modal prompts and editors

Use `query_popup` for a decision and process its returned action in the caller. Choose a
non-destructive default and provide a cancel path for consequential decisions. Long messages
scroll separately from the responses. Static and progress popups use the same frame without
response controls.

Standalone `string_input_popup` puts the title in the frame and keeps the field and its hints
visible as the prompt scrolls. Use `Ctrl+B` and `Ctrl+N` to page through a long prompt without
leaving the field. The caller supplies numeric validation and decides what to do on cancel.
Use `string_editor_window` for multiline input: Enter inserts a newline, `Ctrl+S` accepts,
and Escape leaves the decision about the draft with the caller. Embedded editors keep the
host screen's frame and layout.

### Legacy selection lists

For `uilist`, use `text` for screen-level instructions, `desc_enabled` and entry descriptions
for information about the current choice, and `set_action_hints` for persistent keyboard
commands. Hints wrap independently and use the menu's existing input context. They do not
register actions or change how actions dispatch. Pass an availability predicate if a shortcut
only applies to some choices. `footer_text` remains available for legacy fixed descriptions;
it replaces entry descriptions, not the action-hint region.
Descriptions that exceed the visible region scroll separately with `[` and `]` where those
bindings don't conflict with a contextual action or entry hotkey.

The standard `UILIST` context uses Up and Down for rows, `/` for the filter, `<` and `>` for
paging, and `{` and `}` for first and last. Categorized lists can use Left and Right to switch
categories independently of paging. Custom contexts should audit their own actions and direct
entry hotkeys before adopting these shortcuts. Don't use printable paging shortcuts while
typing in the filter. Inventory selectors use `-` and `~` for endpoints because braces can be
inventory letters; advanced inventory uses brackets for paging because `<` and `>` select levels.

[Continue Game](../../src/main_menu.cpp) shows contextual commands only on save entries.
[Map notes](../../src/overmap/overmap_ui.cpp) combines searchable entries, a secondary column,
entry descriptions, and action hints. Keep the shared menu colors by default; override them
for meaningful warnings, statuses, or specialized panels, not decoration.

## Domain-specific components

| Component                                                                                         | Use                                                               | Limits                                                                                            |
| ------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| [Inventory selectors](../../src/inventory_ui.h) and [inventory menus](../../src/game_inventory.h) | Select gameplay items and quantities, using the existing presets. | Item-specific; do not substitute a generic list that loses item eligibility or quantity behavior. |
| [Dialogue window](../../src/dialogue_win.h)                                                       | NPC conversation history and responses.                           | Use [dialogue definitions](add-npc-dialogue.md) for authored conversations.                       |
| [Trading interface](../../src/npctrade.h)                                                         | Transactions between characters.                                  | Trade rules and values belong to the trading subsystem, not generic menus.                        |
| [Overmap UI](../../src/overmap/overmap_ui.h) and [look-around UI](../../src/ui/look_around.h)     | Spatial navigation and selection.                                 | Depend on their respective map coordinates and views.                                             |
| [HUD panels](../../src/panels.h)                                                                  | Gameplay status alongside the map.                                | Not a replacement for a modal menu or a settings screen.                                          |
