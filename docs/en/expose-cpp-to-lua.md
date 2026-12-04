# Expose C++ to Lua

Use the [architecture skill](../../.agents/skills/architecture/SKILL.md) to decide what
bundled Lua must do before exposing a C++ type. See the
[Lua architecture principles](architecture.md#use-lua-to-orchestrate-engine-operations)
for choosing the operation to expose.

- Follow the [binding reference skill](../../.agents/skills/lua-binding-reference/SKILL.md) and
  the applicable [simple](../../.agents/skills/add-lua-binding-simple/SKILL.md),
  [complex](../../.agents/skills/add-lua-binding-complex/SKILL.md), or
  [library API](../../.agents/skills/add-lua-binding-api/SKILL.md) workflow.
- Register each public type name with the appropriate Luna macro in
  [the type registry](../../src/catalua_luna_doc.h). Keep the registered name stable if Lua
  uses the type in serialized state. Follow a binding for the same kind of type.
- A value copied into Lua is not a live game object. For borrowed objects, establish how long
  the object stays valid and expose only operations safe for that lifetime.

Format the change and exercise the binding with the real value or borrowed object in a
[focused Linux test](../../tests/README.md#lua-behavior), not just module loading. Keep the
[analyzer declarations](../../build-scripts/lua-api.lua) consistent with any bindings they
cover. Use a browser check only for behavior that requires it. For lifecycle or hook
behavior, see [bundled Lua](write-bundled-lua.md).
