# Change a menu

Cataclysm: Fault Lines is a keyboard-first game. Its browser build uses a tiles implementation of
the curses-style user interface. The browser is the delivery platform, not a reason to adopt web
application interaction patterns.

This guide defines the interaction and implementation standards for new interfaces and substantive
changes to existing interfaces. Reuse established components and conventions. Do not redesign
unrelated interfaces merely to bring them into alignment with this guide.
Follow the [UI development workflow](../../.agents/skills/ui-development/SKILL.md) and consult
the [UI component inventory](ui-components.md) when choosing an implementation.

## Interaction requirements

- Every supported UI operation must have an accessible default binding on a compact laptop
  keyboard. Extended navigation keys, function keys, numeric keypad keys, and mouse input may
  provide optional shortcuts but must not be required.
- Make ordinary navigation sufficient to operate a screen. Preserve contextual hotkeys and direct
  selection; do not force players to navigate through a menu when a shortcut is available.
- Use the existing interface most similar to the feature as the implementation model. Do not invent
  controls, layouts, or interaction conventions when established ones suffice.
- Do not add clickable buttons, pointer handlers, hover-dependent information, mouse-only controls,
  browser overlays, or DOM-based gameplay widgets as part of ordinary game UI development.
- Existing optional mouse support is not a reason to introduce more mouse support, nor should it be
  removed as unrelated cleanup. It must never be a prerequisite for play.

## Keyboard and navigation standards

Use the appropriate existing input context and action bindings. The keys in this table are default
bindings or conventions, not hardcoded requirements. Register only actions that make sense for the
screen.

Use a conventional US compact laptop keyboard as the baseline: letters, numbers, punctuation,
arrows, Enter, Escape, Tab, Shift+Tab, Backspace, Space, and ordinary Shift-modified characters.
Prefer an unmodified key when it won't conflict. Page Up, Page Down, Home, End, Insert, forward
Delete, F1–F12, and the number pad are optional. Don't assume an OS-specific or Fn shortcut
will deliver the intended key to the browser or SDL.

| Operation                                    | Default key               | Action ID                                 |
| -------------------------------------------- | ------------------------- | ----------------------------------------- |
| Move to previous or next row                 | Up / Down                 | `UP` / `DOWN`                             |
| Move horizontally or change a selected value | Left / Right              | `LEFT` / `RIGHT`                          |
| Confirm or activate                          | Enter                     | `CONFIRM`                                 |
| Cancel, close, or return                     | Escape                    | `QUIT`                                    |
| Next / previous tab or panel                 | Tab / Shift+Tab           | `NEXT_TAB` / `PREV_TAB`                   |
| Scroll standalone text                       | Up / Down                 | `UP` / `DOWN`                             |
| Scroll a separate detail panel               | `[` / `]`                 | Context-specific scroll actions           |
| Page through a list                          | `<` / `>` where available | `PAGE_UP` / `PAGE_DOWN`                   |
| First / last list entry, where supported     | `{` / `}` where available | `HOME` / `END`                            |
| Filter a list, where supported               | `/`                       | `FILTER`                                  |
| Display keybinding help                      | `?`                       | `HELP_KEYBINDINGS`                        |
| Direct selection or contextual command       | Contextual hotkey         | Existing menu hotkey or contextual action |

### Directional navigation

- In a vertical list, Up and Down move the selection. Left and Right operate on the selected
  control or switch categories when the interface explicitly uses them for that purpose.
- In a horizontal list, Left and Right move the selection.
- Preserve additional directional bindings supported by the input context, including numpad and
  vi-style keys where applicable. Do not hardcode arrow keys as the only way to navigate.
- Use Tab and Shift+Tab for actual tabs or panels, not as a substitute for Enter or as a second
  mandatory way to navigate ordinary rows. Preserve established screen-specific panel bindings.
- Use existing scrolling and paging behavior. Keep the selected entry visible as the list moves.
  Blank lines, static labels, and separators must not receive selection.
- Page Up and Page Down can remain accelerated alternatives. For long lists that support
  paging or jumping to either endpoint, provide compact equivalents as well as ordinary Up and
  Down. Resolve conflicts in the affected context, not by reserving punctuation globally.
- Brackets scroll secondary information without moving the selection. If brackets already
  perform an important contextual action, keep that action and choose a local alternative.

### Confirmation and cancellation

Enter activates the selected control. Moving the selection must not activate an action, accept a
quest, purchase an item, delete a save, or otherwise commit a consequential operation. Changing a
setting with Left or Right is an intentional value edit, not merely moving the selection.

Escape must provide a predictable way to leave the current interface. In a nested interface it
normally dismisses the innermost modal first, returning to its caller without abandoning the
entire flow. Do not require Backspace or a context-specific letter shortcut to leave a screen.

Distinguish between canceling an operation and returning from a screen that edits an existing draft:

- Canceling text entry or a confirmation prompt leaves the previously accepted value unchanged.
- Returning from a settings subpage may preserve edits in the parent draft. Label the action
  `Back` or `Return` rather than `Cancel` when edits are preserved.
- Canceling an entire setup or transaction discards its uncommitted changes.
- Don't interrupt routine, reversible edits or replacement of automatic defaults with a
  confirmation. If a change would remove deliberately chosen values, list only the choices
  that will be lost and apply the change only after acceptance. Reserve stronger styling or
  case-sensitive confirmation for consequential actions such as overwriting saves.
- Where a settings screen requires an explicit save decision, use the existing save confirmation
  mechanism. Do not silently persist changes that the player has canceled.
- Leaving a screen does not undo effects that have already been committed. If a mechanic imposes
  consequences or limits cancellation, preserve it and communicate those consequences clearly.

Do not repurpose Backspace as a universal navigation key. It deletes characters in text fields
and may serve other established context-specific purposes only where explicitly designed and free
of collisions.

### Contextual shortcuts and key conflicts

Use direct hotkeys for list entries and frequently used actions where useful. A hotkey for a menu
entry selects and activates that entry, consistent with `uilist`. Do not require an extra Enter
press unless the action itself opens a confirmation or editor.

- Preserve established contextual shortcuts, including inventory letters.
- Prefer recognizable mnemonic keys for new contextual actions when available. There is no global
  requirement that every edit, reset, or delete action use the same letter.
- Check conflicts against all registered actions and entry hotkeys, including alternate movement
  keys, filtering, help, and quit bindings. Use `input_context::get_available_single_char_hotkeys()`
  where appropriate.
- A key cannot perform two unrelated actions in the same context. Scope new actions to the screens
  that use them rather than overriding global bindings unnecessarily.
- Make shortcuts discoverable through the visible entry or keybinding hints. Keep ordinary
  navigation available for essential actions.

The global `QUIT` binding includes `q`, `Q`, and Space as well as Escape. These additional bindings
are not appropriate for every context. For example, `UILIST` overrides `QUIT` to Escape so that
letters remain available for direct selection. A text editor must allow ordinary characters to be
entered without triggering unrelated screen actions.

Saved binding entries replace the corresponding defaults rather than merging with them. Don't
reset a profile to pick up a new binding: use keybinding help to add the shortcut if a saved
entry masks it. A context-specific binding takes precedence over a global one.

### Input handling

Prefer `input_context`, existing action IDs, `handle_input()`, and the bindings in
`data/raw/keybindings/keybindings.json` for new or substantially revised input handling. Define
new contextual actions only when existing actions do not describe the operation adequately.

Use the [shared action hints](ui-components.md#presentation-primitives) for a dedicated shortcut
area. In other layouts, use `get_desc()` and existing keybinding formatting helpers rather than
hardcoding labels that become inaccurate after rebinding. Use the existing menu hotkey facilities
for direct selection. Preserve existing specialized input loops when migration would be unrelated
to the task. Put the compact default first for hints that show one binding, keep optional
alternatives in keybinding help, and verify that long labels can wrap without hiding essential
commands.

## UI element interaction standards

Use the following conventions for common controls in new interfaces. They are based on existing
menu, options, and text-input components. Prefer those components over creating replacements.

| Element               | Up / Down        | Left / Right                                   | Enter                                        |
| --------------------- | ---------------- | ---------------------------------------------- | -------------------------------------------- |
| Menu or action row    | Move selection   | No action unless horizontal navigation applies | Activate selected entry                      |
| Boolean setting       | Move selection   | Toggle value                                   | Toggle value                                 |
| Enumerated setting    | Move selection   | Previous / next value                          | Cycle to next value, consistent with options |
| Numeric setting       | Move selection   | Decrease / increase by the configured step     | Open numeric input                           |
| Editable text field   | Move selection   | No action outside text editing                 | Open text input                              |
| Collapsible category  | Move selection   | Collapse / expand                              | Toggle expansion                             |
| Unavailable setting   | Inspect          | No edits                                       | No edits                                     |
| Read-only information | Skip static text | No action                                      | No action                                    |

### Selection menus and action rows

Use `uilist` for ordinary selection menus. Each row represents a choice or an action, and its
current selection must be visually apparent.

- Enter activates the selected row. Direct hotkeys may activate rows immediately.
- Use concise, action-oriented labels such as `Continue`, `Advanced settings`, or `Delete saved
  game`. Do not make a row look like an editable field when it is an action.
- A disabled action must not execute. Explain why it is unavailable when the reason is not obvious.
- Static headings and explanatory text are not selectable rows.
- Select a sensible initial entry. For a setup flow with usable defaults, prefer the ordinary
  continuation action so that accepting defaults requires only Enter. Never preselect a destructive
  action just to reduce keystrokes.
- Use the existing filter, paging, and category facilities for long lists where useful. Retain a
  visible selection and handle empty lists gracefully.
- Keep keyboard hints in the action-hint region instead of the header or description. Advertise
  only available actions, and put essential actions first. Preserve semantic color overrides,
  such as warnings or item usability, without restyling the entire window.

### Browsing entries with details

Use the [detail list](ui-components.md#interactive-components) when a short selection-menu
description is not enough. Keep the detail title visible while the body scrolls independently.
Distinguish a selected entry from an applied state such as the currently tracked mission.
Use Enter only for an available action and Escape to leave without applying another action.
Use vertical headings for categories and restore focus by stable entry ID. Up and Down cross
headings continuously. Use explicit markers for committed selections. Keep Left and Right
available for value adjustment, and scroll details independently.

### Settings and value selection

Use the [settings list](ui-components.md#interactive-components) for screens that edit a collection
of settings. Do not build these screens out of `uilist` entry strings and custom handlers when the
settings list supports the required controls. Keep the configuration and its save or cancel logic
in the caller. Display setting names and current values in distinct, aligned columns.

- Boolean settings should clearly communicate their state using text such as `On` / `Off` or
  `Yes` / `No`. Do not rely solely on color.
- Enumerated settings with a small number of values should support Left and Right to cycle through
  them. Show the available direction of adjustment and update any relevant description immediately.
  Enter cycles the value in the existing options interface; use the same behavior for new simple
  setting rows.
- Numeric settings should support incremental adjustment with Left and Right and direct numeric
  entry with Enter where useful. Show units and meaningful bounds. Respect the option's actual
  precision and accepted range.
- Use labels that describe what a value does, not the internal variable name. For example, use
  `Crafting time` if 50% means crafting takes half as long; `Crafting speed` would imply the opposite.
- Group related settings. Keep less frequently used or development-only settings out of the primary
  player-facing interface.

- Keep settings with unmet prerequisites selectable so players can inspect the reason, but do not
  let navigation or shortcuts edit them. Read-only information is not a disabled control.
- Keep description scrolling independent from list navigation (for example `[` and `]` in world
  setup), and show the active bindings when a description overflows.

In tabbed settings, use Tab and Shift+Tab to switch pages. Left and Right still adjust the
selected setting or collapse and expand its category; they do not switch pages. Keep the
player's selection and expansion state when they return to a page.

### Text entry

Use `string_input_popup` or the existing text editor appropriate to the amount and type of text.
Open the editor explicitly rather than interpreting ordinary navigation keys as text on the
surrounding screen.

Inside a text editor, Left and Right move the caret and Backspace removes the previous character.
Use text-editing actions for forward delete and line boundaries: `Ctrl+D`, `Ctrl+A`, and `Ctrl+E`
supplement Delete, Home, and End. Don't reserve letters or punctuation for navigation in an
active editor or filter. Preserve standard paste and existing editing shortcuts where supported.

For ordinary single-line input, Enter accepts the value and Escape cancels the edit. A multiline
editor may use Enter for a newline and its existing separate confirmation binding. Do not override
text-entry actions with unrelated menu commands. Validate input and provide a clear error or allow
correction without losing the player's existing accepted value.

### Categories, tabs, and panels

Use nonselectable headings to group equivalent entries in one vertical list. Use collapsible
groups only when expansion and collapse help navigation. Use horizontal tabs for genuinely
distinct functional screens. See the [pattern guide](ui-patterns.md).

- Enter expands or collapses a selected category header. Preserve Left and Right support where the
  existing component provides it.
- Tab and Shift+Tab move between actual tabs or panels where these actions are registered. Up and Down cross vertical category headings. Left and Right adjust settings.
- Make the current tab, active panel, and selection clear. Changing tabs must not accidentally
  activate the selected row or discard edits.

### Confirmation prompts

Use the existing confirmation and popup components for confirmation, warnings, and errors.

Require explicit confirmation for destructive or consequential operations such as deleting a saved
game, discarding substantial customized settings, or committing a transaction where the player
cannot readily undo it. Describe the affected object and consequence. Escape cancels where
cancellation is possible. Do not let dismissal of a prompt count as acceptance.

Do not add confirmation prompts for routine navigation, opening a screen, or accepting harmless
setup defaults. Respect existing gameplay-specific confirmation behavior and settings.

## Presentation and layout

Render gameplay interfaces within the established game window system. Use existing borders, text
formatting, colors, selection highlights, list rows, tabs, panels, and pagination. Maintain the
visual conventions of the screen being changed.

- For framed menus, start with [shared geometry and frame rendering](ui-components.md#framed-menus).
  Apply a common fix there instead of adjusting offsets in individual consumers.
- In hosted screens, identify which regions the parent already owns before reserving or drawing
  them in the component. Document necessary exceptions to the common presentation.
- Give each screen a clear purpose. Prioritize the choices and information relevant to that purpose.
- Use consistent alignment for rows, labels, values, and action entries. Place descriptions near
  the associated selection or in the existing description area.
- Represent available commands as textual keybinding hints using the screen's existing style. A
  hint such as `[Esc] Back` describes a keyboard action; it is not a button and needs no hit target.
- Show relevant key hints together in a consistent location. Use the existing help mechanism for
  less common bindings rather than displaying every alternative key at once.
- Use visible selection highlights, not color alone, to distinguish meaningful states. Do not use
  decorative color coding or invent new semantic color schemes for individual screens.
- Keep layouts compact. Avoid decorative controls, redundant labels, and panels that do not improve
  understanding or gameplay.
- Keep selected entries and essential actions visible. Use existing scrolling, wrapping, and
  pagination mechanisms for long content rather than requiring a larger viewport or mouse scrolling.
- Preserve translated text and use existing translation and text-width utilities for new labels
  and layout calculations. Do not assume every label fits its English width.
- Do not redesign the surrounding screen merely because an action or a small amount of information
  must be added.

The following is an illustrative settings-and-action layout, not a new widget or a requirement to
copy its visual appearance into every screen:

```text
  Setting A          < Normal >
  Setting B            On
  Editable name        Example
  Advanced settings
> Continue

  [Up/Down] Navigate  [Left/Right] Change
  [Enter] Select      [Esc] Back
```

The value rows are editable, while `Advanced settings` and `Continue` are action rows. The initial
selection is on `Continue` because all required values have defaults. Actual key hints must be
rendered from the configured bindings.

The dialogue interface already has a bordered window, conversation history, response choices,
keybinding hints, and paginated responses. Additions to dialogue navigation should use those
existing facilities rather than introducing a toolbar, button row, or browser-specific controls.

## Implementation conventions

Window management is achieved by `ui_adaptor`, which requires resizing and redrawing callbacks for
each UI to handle resizing and redrawing. See `src/ui_manager.h` for implementation details.

Use existing components where they fit:

| Need                          | Implementation reference                                                                           |
| ----------------------------- | -------------------------------------------------------------------------------------------------- |
| Ordinary selection menu       | `src/ui.h`, `src/ui.cpp`: `uilist`, direct hotkeys, scrolling, filtering, cancellation             |
| Settings and grouped options  | `src/options.cpp`: `options_manager`, option values and group headers                              |
| Text input                    | `string_input_popup` and the existing text editor                                                  |
| Confirmation or message       | `src/popup.h`, `src/popup.cpp`, `Messages::dialog` in `src/messages.cpp`                           |
| Item selection                | `src/inventory_ui.cpp`: inventory selectors and inventory letters                                  |
| Trade                         | `src/trade_win.cpp`: item selection, panel switching, action hints and confirmation                |
| Tabbed list with details      | `src/mission_ui.cpp`: tabs, selection, paging, detail panel                                        |
| Crafting and searchable lists | `src/crafting_gui.cpp`: contextual actions, filtering, paging and keybinding help                  |
| Dialogue                      | `src/dialogue_win.cpp`, `src/npctalk.cpp`: history, responses, pagination, dialogue-specific input |
| Map navigation                | `src/overmap/overmap_ui.cpp`: contextual controls and keybinding hints                             |
| Input handling                | `src/input.h`, `src/input.cpp`, `data/raw/keybindings/keybindings.json`                            |

Do not build a custom UI component if an existing component handles the same interaction adequately.
For a new screen, inspect the closest existing screen before selecting an implementation approach.
For an existing screen, extend its current components unless there is an explicit requirement to
replace them.

Keep rendering separate from game-state changes. Redraw, resize, selection movement, and cancellation
must not repeat transaction effects, mission rewards, or other committed actions. State changes
belong to the appropriate input action or game logic. A draft may be edited as the player changes
values, but merely rendering that draft must not apply its effects or persist it.

## Browser-specific requirements

Use the [interactive browser harness](../../build-scripts/README.md#interactive-browser-testing)
to verify keyboard navigation and inspect the rendered menu before and after changing viewport size.
Capture and inspect the actual interface at normal and narrow supported sizes (and wide when
placement depends on width). Check title and divider junctions, clipped labels, scrollbars, wrapped
footers, and embedded windows in addition to keyboard behavior.

The game is rendered inside the canvas defined in `build-data/web/shell.html`. The shell focuses
that canvas when the runtime initializes. Keep gameplay input and rendering inside the existing game
interface.

- No browser-native controls, CSS/HTML gameplay overlays, web UI framework, or JavaScript input
  interception layer should be introduced for an ordinary in-game feature.
- Preserve keyboard focus and keyboard-only access to the game. Test that the game accepts input
  after entering and leaving the affected screen and after resize. Do not require clicking the
  canvas or another element to complete an in-game flow.
- Where browser behavior or SDL/WASM key handling differs, fix the relevant existing input path
  rather than creating a separate browser-only gameplay interaction paradigm.
- Test the actual browser build. A native build or an engine-level unit test does not establish that
  browser key delivery, focus, or rendering works correctly.

## Review checklist

Before modifying an interface:

- Identify the closest existing UI and input conventions, and reuse them.
- Identify existing actions, bindings, selection behavior, and cancellation behavior that must
  remain unchanged.
- Identify the types of controls needed and apply the corresponding interaction standards.
- Limit changes to the requested feature. Do not invent additional interaction requirements or
  redesign adjacent features.

Before considering the work complete:

- Complete the affected flow in the browser using only the keyboard, from entry through selection,
  confirmation or cancellation, and return to the calling screen or gameplay.
- Verify directional navigation, Enter, Escape, contextual shortcuts, and applicable paging, tab,
  panel, and value-adjustment actions. Check for conflicts, including alternate directional keys
  and global quit bindings.
- Verify that keybinding hints match actual behavior, including relevant supported rebinding.
- Verify that each essential action is discoverable without knowing an undocumented shortcut.
- Verify appropriate initial selection, disabled actions, long content, empty lists, and supported
  smaller viewport sizes without clipping essential options or losing selection.
- Verify that text editing accepts ordinary characters without invoking unrelated actions.
- Verify that nested cancellation returns to the appropriate screen and that draft changes are
  retained or discarded according to the displayed action.
- Verify that cancellation, redraw, resize, and reopening do not unintentionally apply or duplicate
  effects.
- Confirm that no new mouse-dependent operation, clickable control, unrelated layout change, or
  browser-specific gameplay widget has been introduced.

If a required feature cannot fit the existing conventions, document the specific limitation and
obtain a design decision rather than independently introducing a different UI paradigm.

## Color in text

Use existing color names and inline color tags for text, and keep selected, disabled, and warning states distinguishable without color alone.
