# Write bundled Lua

Lua runs inside the game and is available to bundled content. Use the
[repository formatter](../../build-scripts/README.md#markdown-and-lua-formatting).
Use [Change Hairstyle](../../data/mods/change_hairstyle/preload.lua) as a small example of
how an existing script registers an item action. The directory and API still use `mod` in some
internal names; they do not represent a third-party authoring workflow.

## Choose the implementation layer

| Responsibility                                                                                   | Preferred layer                     |
| ------------------------------------------------------------------------------------------------ | ----------------------------------- |
| Static definitions and balance parameters                                                        | JSON                                |
| Specialized gameplay orchestration and content-specific effects                                  | Lua                                 |
| Canonical queries, resource ownership and consumption guarantees, frequent simulation algorithms | C++                                 |
| Reusable engine operations                                                                       | C++, with Lua bindings where useful |

Use an existing JSON primitive before adding a script. If JSON is insufficient, look for an
existing Lua capability before hardcoding specialized gameplay in C++. Don't recreate an engine
rule in Lua. Base classification on semantic properties, not identifier substrings. Put cheap
guards and probability checks before per-turn spatial searches; query wielded items directly
instead of walking inventory. Don't migrate working code between layers without a concrete reason.

## Authoring conventions

Type every parameter of a Lua function you add or change with `---@param`, including local
helpers. Use `---@class` and `---@field` for table shapes. Follow the file's annotation style
and omit a `---@return` annotation if it would only repeat an inferred return type.

Fix missing binding types at the binding or documentation-generation source. Test changes to
bindings with real bound objects; a Lua-only mock does not verify the C++ contract.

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

## Shared modules

Use `require("lib.ui")` to load the [shared UI library](../../data/lua/lib/ui.lua).
Use `require("./helper")` for a module next to the current script, or a dotted name such as
`require("helpers.actions")` to resolve a module from the current content directory.
The loader checks for a `.lua` file or an `init.lua` in the named directory.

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

## Check changes in the browser

Rebuild the [browser asset package](../../build-scripts/README.md#refresh-browser-assets) after
editing Lua source, then reload the browser page. The in-game **Lua Console** is available
from the debug menu and can run snippets and show script logs. **Reload Lua Code** reruns
`main.lua` from the files already available to the game. It does not import host edits or
repeat preload, JSON loading, or finalization.
