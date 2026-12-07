# Write bundled Lua

Lua runs inside the game and is available to bundled content. Use the
[repository formatter](../../build-scripts/README.md#markdown-and-lua-formatting).
Use [Change Hairstyle](../../data/mods/change_hairstyle/preload.lua) as a small example of
how an existing script registers an item action. The directory and API still use `mod` in some
internal names; they do not represent a third-party authoring workflow.

## Choose the implementation layer

See the [implementation layer guidance](architecture.md#choose-the-implementation-layer)
and [Lua architecture principles](architecture.md#use-lua-to-orchestrate-engine-operations).
When authoring scripts, put cheap guards and probability checks before per-turn spatial
searches, and query wielded items directly instead of walking inventory.

## Authoring conventions

Type every parameter of a Lua function you add or change with `---@param`, including local
helpers. Use `---@class` and `---@field` for table shapes. Follow the file's annotation style
and omit a `---@return` annotation if it would only repeat an inferred return type.

Keep the [analyzer declarations](../../build-scripts/lua-api.lua) in sync with the C++
bindings they describe. Add a declaration when a changed script needs a missing signature.
These declarations are not game assets. Test binding changes with real bound objects; a
Lua-only mock does not verify the C++ contract.

## Script lifecycle

The [world data loader](../../src/init.cpp) runs the following stages for Lua-enabled
bundled content:

1. `preload.lua`: Register hooks and callbacks that must exist before definitions load. For
   example, use `game.iuse_functions` for item actions referenced by JSON.
2. Load and finalize JSON definitions, including `copy-from` inheritance.
3. `finalize.lua`: Run code that requires finalized definitions. The loader checks consistency
   after this stage.
4. `main.lua`: Set up runtime behavior. A callback registered in `preload.lua` can forward to a
   function defined here so reloads update that function without registering the callback again.

Use `game.mod_runtime[game.current_mod]` for state shared across lifecycle scripts.
Use `game.mod_storage[game.current_mod]` for state that must persist across game saves. The
[hook reference](write-bundled-lua.md#lua-hooks) covers callback order and results. Look up argument names at the
`cata::run_hooks` call site and use the [coordinate reference](convert-map-coordinates.md#lua)
when passing positions between C++ and Lua.

For item callbacks other than use actions, check the exported tables in
[the runtime setup](../../src/catalua.cpp) and the corresponding callback implementation.
For changes to C++ bindings, use the [binding workflow](expose-cpp-to-lua.md).

## Named mission and dialogue effects

Prefer a named effect over a global observer when behavior belongs to a specific quest or
response. Register the name in `game.mission_effect_functions` or
`game.dialogue_effect_functions` in `preload.lua`, and forward to runtime code loaded by
`main.lua` so **Reload Lua Code** updates the implementation. JSON loading rejects unregistered
names. Runtime Lua errors are reported without changing JSON effect order.

Both callback types receive a `params` table with `user` (the participating character) and
`npc` (the giver or listener, if available). A mission effect also receives its `mission`; a
dialogue effect receives a `mission` only when the conversation has one. Treat all these as
borrowed references for the duration of the callback. Keep only IDs or plain values for later use.
Do not invoke mission progression or start another dialogue. Leave transitions, conditions, and
standard effects in the JSON/engine lifecycle. See [mission effects](implement-a-quest.md#rewards-and-completion)
and [dialogue effects](add-npc-dialogue.md#named-lua-effects) for authoring examples.

When a stage or objective cannot be credited without a Lua effect, declare
`"end": { "lua": "effect_name", "require_lua_success": true }`. Only an explicit `true`
allows completion; a rejection or runtime error takes the ordinary stage failure path.
Validate all required inputs before making persistent changes. Use `mission:get_location(id)`
to read a registered location and its dimension ID without storing a borrowed engine object.

## Shared modules

Use `require("lib.ui")` to load the [shared UI library](../../data/lua/lib/ui.lua).
Use `require("./helper")` for a module next to the current script, or a dotted name such as
`require("helpers.actions")` to resolve a module from the current content directory.
The loader checks for a `.lua` file or an `init.lua` in the named directory.

### Standard settings and detail menus

Use these synchronous menus from an interactive flow, not a draw callback or a headless script.
C++ owns input and rendering. The declarations are read before the menu opens; invalid definitions
raise Lua errors. No Lua callbacks run while a menu is open. Handle returned action IDs after the
menu closes, including when another menu needs to open.

Paste either example into the debug Lua console to try it. The settings menu accepts `rows` instead
of `pages` for a single untabbed list.

```lua
local ui = require("lib.ui")
local result = ui.settings({
  title = "Power controller",
  pages = {
    { id = "power", label = "Power", rows = {
      { id = "enabled", type = "boolean", label = "Enabled", value = false },
      { id = "mode", type = "enum", label = "Mode", value = "Normal",
        values = { "Standby", "Normal" }, enabled_if = "enabled" },
      { id = "limits", type = "category", label = "Limits", expanded = true },
      { id = "limit", parent = "limits", type = "number", label = "Limit",
        value = 50, min = 0, max = 100, step = 5 },
      { id = "ratio", parent = "limits", type = "decimal", label = "Ratio",
        value = 1.25, min = 0.5, max = 2, step = 0.25 },
    } },
    { id = "info", label = "Info", rows = {
      { id = "notes", type = "text", label = "Notes", value = "", max_length = 80 },
      { id = "status", type = "read_only", label = "Status", value = "Ready" },
      { id = "help", type = "action", label = "More information", shortcut = 1 },
    } },
  },
})
if result.outcome == "accepted" and result.values then
  print(result.values.enabled, result.values.limit, result.values.ratio)
elseif result.outcome == "action" then
  print("Requested action:", result.action)
else
  print("Canceled")
end
```

Apply (`!` by default) returns `outcome = "accepted"` and the editable `values` by row ID.
Escape returns only `outcome = "canceled"`. Action rows close the menu and return
`outcome = "action"` and the row ID as `action`, without applying the draft. Use unique row
IDs across pages. `parent` names an earlier category on the same page. `enabled = false`
disables a control; `enabled_if` ties availability to the current draft of a boolean row.
Descriptions remain inspectable for disabled controls. Whole-number steps default to 1;
decimal controls require a positive step and use a period for direct input.

```lua
local ui = require("lib.ui")
local result = ui.detail_list({
  title = "Research projects",
  summary = "One project ready",
  tabs = {
    { id = "projects", label = "Projects", entries = {
      { id = "notes", label = "Lab notes", details = "Read-only background information." },
      { id = "robotics", label = "Robotics", details = "Research advanced robotics.",
        actions = { "select", "bookmark" } },
      { id = "power", label = "Energy storage", enabled = false,
        details = "Requires additional lab equipment." },
    } },
    { id = "archive", label = "Archive", entries = {}, empty_text = "No archived projects." },
  },
  actions = {
    { id = "select", label = "Select project" },
    { id = "bookmark", label = "Bookmark project", shortcut = 2 },
  },
})
if result.outcome == "action" then print(result.action, result.entry, result.tab) end
```

Use `entries` and optional `empty_text` at the top level for a single list. Entry IDs are
unique across tabs. Entries without actions are browse-only; disabled entries remain
readable and cannot invoke actions. An entry can override `detail_title`; descriptions
support the usual color markup. One action can use Enter by omitting `shortcut`. On
Escape, no action, entry, or tab is returned.

Both menus accept shortcut slots `1`, `2`, and `3` (default keys `a`, `s`, and `d`).
Each slot can be assigned once per menu. The player can rebind them in the menu's binding
screen; declarations cannot remap input or replace Escape.

## Lua hooks

Hooks live in `game.hooks` and are lists of callbacks.

### Registering hooks

Use `game.add_hook` to register a hook:

```lua
game.add_hook("on_game_save", function(params)
  -- ...
end)
```

Registration automatically captures the current content ID from `game.current_mod`.

You can also pass a table to set priority:

```lua
game.add_hook("on_game_save", {
  priority = 10,        -- optional (higher runs first, default 0)
  fn = function(params)
    -- ...
  end
})
```

### Execution order

Hooks are executed in descending `priority` order. For equal priorities, insertion order is preserved (stable).

### Chaining and results

When a hook runs, it receives a `params` table.

- `params.results`: shared results table for this `cata.run_hooks` call. Hooks may freely read and modify it.
- `params.prev`: the previous hook's return value (or `nil` for the first hook).

`cata.run_hooks( name )` returns the same `params.results` table.

If any hook returns boolean `false`, the results table will contain:

```lua
results.allowed = false
```

Hooks may return boolean `true` or `false` to indicate success or failure of an operation. Call sites may also request early exit using `{ .exit_early = true }` on the first `false` for performance.

## Validate without the browser

1. Format with `build-scripts/fmt.sh lua` and run `bash build-scripts/lint-lua.sh` using the
   [pinned EmmyLua checker](../../build-scripts/README.md#lua-static-checks). It checks Lua 5.3
   source for errors such as unknown globals and wrong argument types for annotated calls.
   Binding declarations are partial, so unknown members are editor warnings rather than CI
   failures. The `tests/lua` scripts use injected globals and intentional failures; run them
   through their C++ tests instead of the static gate. Test data preload scripts are checked.
2. Run the smallest [headless test](../../tests/README.md#lua-behavior) that proves the change.
   For Lua-only edits, use `--no-build` with an up-to-date Linux test executable; it reads
   scripts directly from the checkout. Use a unit test for logic that needs neither game data
   nor a world, a data test for definition loading, and a focused integration test for hooks
   or callbacks that need live game state.
3. Use a [browser check](#check-browser-specific-behavior) only when the change depends on
   browser behavior or the headless test cannot cover what changed.

## Check browser-specific behavior

Rebuild the [browser asset package](../../build-scripts/README.md#refresh-browser-assets) after
editing Lua source if you need to test it in the browser, then reload the page. The in-game
**Lua Console** is available from the debug menu and can run snippets and show script logs.
**Reload Lua Code** reruns
`main.lua` from the files already available to the game. It does not import host edits or
repeat preload, JSON loading, or finalization.
