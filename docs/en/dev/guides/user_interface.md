# User Interface

Cataclysm: Fault Lines is a keyboard-first game. Its browser build uses a tiles implementation of the curses-style user interface. The browser is the delivery platform, not a reason to adopt web application interaction patterns.

This guide applies to new interfaces and changes to existing interfaces. Preserve established gameplay and interaction conventions unless a change to them is explicitly in scope.

## 1. Interaction requirements

- Every gameplay action, menu, prompt, and navigation operation must be fully usable with the keyboard alone. No mouse interaction may be required to discover, access, execute, confirm, cancel, or leave an operation.
- Preserve existing contextual hotkeys and direct selection. Do not require a player to move a selection cursor through a menu when an existing direct shortcut can perform the same action.
- Use the existing interface most similar to the feature as the implementation model. Do not invent new controls, layouts, or interaction conventions when established ones suffice.
- Do not add clickable buttons, pointer handlers, hover-dependent information, mouse-only controls, browser overlays, or DOM-based gameplay widgets as part of ordinary game UI development.
- Existing optional mouse support is not a reason to introduce more mouse support, nor should it be removed as an unrelated cleanup. It must never be a prerequisite for play.

## 2. Keyboard input and navigation

Use the appropriate existing input context and action bindings. The following are established patterns, not a mandatory set of bindings for every screen.

| Operation                   | Existing convention                                                                                |
| --------------------------- | -------------------------------------------------------------------------------------------------- |
| Direct selection            | Contextual letter shortcuts or inventory letters where applicable.                                 |
| Move selection              | Directional keys; preserve additional direction bindings supported by the screen.                  |
| Confirm                     | Enter (`CONFIRM`).                                                                                 |
| Cancel or leave             | Escape (`QUIT`), with other quit keys only where compatible with the input context.                |
| Move between tabs or panels | Existing directional, `NEXT_TAB` / `PREV_TAB`, or panel-switch bindings appropriate to the screen. |
| Scroll or page              | Directional keys and `PAGE_UP` / `PAGE_DOWN` as appropriate.                                       |
| Filter                      | Existing `FILTER` or screen-specific filtering action where applicable.                            |
| Keybinding help             | `HELP_KEYBINDINGS` (normally `?`) where supported by the input context.                            |

Prefer `input_context`, existing action IDs, `handle_input()`, and the bindings in `data/raw/keybindings/keybindings.json` for new or substantially revised input handling. Use `get_desc()` and existing keybinding formatting helpers to display the active bindings rather than hardcoding labels that can become inaccurate after rebinding. Existing specialized input loops may be extended narrowly when migrating them is unnecessary; do not turn a small UI change into an unrelated input-system rewrite.

Check the screen's actual input context before assigning a key. Global bindings are not universally appropriate: for example, the global `QUIT` binding includes `q`, `Q`, and Space as well as Escape, but a letter-selection menu must not lose its `q` response. Scope new actions locally when required, preserve existing shortcuts, and verify that the displayed key is the one that actually works.

Escape must provide a predictable way to leave or cancel a screen. In a nested modal interface it normally dismisses the active modal first. Cancellation must not implicitly confirm, purchase, spend resources, accept a quest, or undo effects that have already been committed. If a game mechanic intentionally imposes consequences or limits cancellation, preserve it and make those consequences clear rather than inventing a UI restriction.

There is no universal Backspace-to-go-back convention. Backspace is currently used for text editing and may be used for context-specific navigation only where explicitly designed and free of collisions. Do not add it to unrelated screens.

## 3. Presentation and layout

Render gameplay interfaces within the established game window system. Use existing borders, text formatting, colors, selection highlights, list rows, tabs, panels, and pagination. Maintain the visual conventions of the screen being changed.

- Represent available commands as textual keybinding hints using the screen's existing style. A hint such as `[Esc] Leave` describes a keyboard action; it is not a button and needs no hit target.
- Use compact layouts that prioritize game information and available choices. Avoid decorative controls, redundant labels, and additional panels that do not improve gameplay.
- Keep selected entries visible. Use existing scrolling, wrapping, and pagination mechanisms for long content rather than requiring a larger viewport or mouse scrolling.
- Make disabled options and state changes understandable using established text and highlighting conventions. Information needed to make a decision must not depend on hovering or color alone.
- Preserve translated text and use the existing translation and text-width utilities for new labels and layout calculations. Do not assume every label fits its English width.
- Do not redesign the surrounding screen merely because a new action or a small amount of information must be added.

The current dialogue interface, for example, already has a bordered window, conversation history on the left, response choices on the right, keybinding hints, and paginated responses. Additions to dialogue navigation should use those existing facilities, not introduce a new toolbar, button row, or browser-specific interaction model.

## 4. Implementation conventions

Window management is achieved by `ui_adaptor`, which requires a resizing callback and a redrawing callback for each UI to handle resizing and redrawing. Details on how to use `ui_adaptor` can be found within `src/ui_manager.h`.

Use existing components where they fit:

| Need                          | Implementation reference                                                                                              |
| ----------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| Ordinary selection menu       | `src/ui.h`, `src/ui.cpp`: `uilist`, direct hotkeys, scrolling, filtering, cancellation.                               |
| Confirmation or message       | `src/popup.h`, `src/popup.cpp`, `Messages::dialog` in `src/messages.cpp`: existing popup and confirmation mechanisms. |
| Item selection                | `src/inventory_ui.cpp`: inventory selectors and inventory letters.                                                    |
| Trade                         | `src/trade_win.cpp`: item selection, panel switching, action hints and confirmation.                                  |
| Tabbed list with details      | `src/mission_ui.cpp`: tabs, selection, paging, detail panel.                                                          |
| Crafting and searchable lists | `src/crafting_gui.cpp`: contextual actions, filtering, paging and keybinding help.                                    |
| Dialogue                      | `src/dialogue_win.cpp`, `src/npctalk.cpp`: existing history, responses, pagination, dialogue-specific input.          |
| Map navigation                | `src/overmap/overmap_ui.cpp`: contextual controls and keybinding hints.                                               |
| Input handling                | `src/input.h`, `src/input.cpp`, `data/raw/keybindings/keybindings.json`.                                              |

Do not build a custom UI component if an existing component handles the same interaction adequately. For a new screen, inspect the closest existing screen before selecting an implementation approach. For an existing screen, extend its current components unless there is an explicit requirement to replace them.

Keep rendering separate from game-state changes. Redraw, resize, selection movement, and cancellation must not repeat transaction effects, mission rewards, or other committed actions. State changes belong to the appropriate confirmed action or game logic.

## 5. Browser-specific requirements

The game is rendered inside the canvas defined in `build-data/web/shell.html`. The shell focuses that canvas when the runtime initializes. Keep gameplay input and rendering inside the existing game interface.

- No browser-native controls, CSS/HTML gameplay overlays, web UI framework, or JavaScript input interception layer should be introduced for an ordinary in-game feature.
- Preserve keyboard focus and keyboard-only access to the game. Test that the game accepts input after entering and leaving the affected screen and after resize. Do not require clicking the canvas or another element to complete an in-game flow.
- Where browser behavior or SDL/WASM key handling differs, fix the relevant existing input path rather than creating a separate browser-only gameplay interaction paradigm.
- Test the actual browser build. A native build or an engine-level unit test does not establish that browser key delivery, focus, or rendering works correctly.

## 6. Review checklist

Before modifying an interface:

- Identify the closest existing UI and input conventions, and reuse them.
- Identify existing actions, bindings, selection behavior, and cancellation behavior that must remain unchanged.
- Limit changes to the requested feature. Do not invent additional interaction requirements or redesign adjacent features.

Before considering the work complete:

- Complete the affected gameplay flow in the browser using only the keyboard, from entry through selection, confirmation or cancellation, and return to gameplay.
- Verify direct hotkeys, directional selection, Enter, Escape, and any affected paging or panel navigation; check for conflicts with existing keys.
- Verify that keybinding hints match actual behavior, including relevant supported rebinding.
- Verify long content, empty lists where applicable, and supported smaller viewport sizes without clipping essential options or losing selection.
- Verify that cancellation, redraw, resize, and reopening do not unintentionally apply or duplicate effects.
- Confirm that no new mouse-dependent operation, clickable control, unrelated layout change, or browser-specific gameplay widget has been introduced.

If a required feature cannot fit the existing conventions, document the specific limitation and obtain a design decision rather than independently introducing a different UI paradigm.
