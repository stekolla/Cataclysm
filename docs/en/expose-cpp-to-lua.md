# Expose C++ to Lua

Decide what bundled Lua must do before exposing a C++ type. Prefer an existing binding, or a
small function that expresses the intended operation, over exposing mutable internals.

- Keep canonical queries, resource guarantees, and frequent simulation algorithms in C++.
  Bind a meaningful operation (such as a filtered field query or a checked grid connection)
  instead of exposing the individual state mutations a script would otherwise have to coordinate.
  See [choosing the implementation layer](write-bundled-lua.md#choose-the-implementation-layer).
- Follow the [binding reference skill](../../.agents/skills/lua-binding-reference/SKILL.md) and
  the applicable [simple](../../.agents/skills/add-lua-binding-simple/SKILL.md),
  [complex](../../.agents/skills/add-lua-binding-complex/SKILL.md), or
  [library API](../../.agents/skills/add-lua-binding-api/SKILL.md) workflow.
- Register each public type name with the appropriate Luna macro in
  [the type registry](../../src/catalua_luna_doc.h). Keep the registered name stable if Lua
  uses the type in serialized state. Follow a binding for the same kind of type.
- A value copied into Lua is not a live game object. For borrowed objects, establish how long
  the object stays valid and expose only operations safe for that lifetime.

Format and build the browser game. Exercise the binding with the real value or borrowed object,
not just module loading. Check generated API output using the same workflow as the selected
skill. For lifecycle or hook behavior, see [bundled Lua](write-bundled-lua.md).
