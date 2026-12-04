# Architecture

Choose the smallest implementation that delivers the intended behavior while keeping
engine rules and state with their owners. Use the [architecture skill](../../.agents/skills/architecture/SKILL.md)
to apply this guidance. For the intended result in play, start with
[gameplay tradeoffs](design-gameplay-tradeoffs.md).

## Choose the implementation layer

| Layer          | Preferred responsibilities                                                                  |
| -------------- | ------------------------------------------------------------------------------------------- |
| JSON           | Content definitions, configuration, balance, declarative conditions and effects             |
| Bundled Lua    | Specialized gameplay behavior, scripted interactions, event-driven orchestration            |
| C++ subsystems | Reusable mechanics, algorithms, authoritative state, resource management                    |
| C++ core       | Fundamental simulation, entity lifecycle, persistence infrastructure, scheduling, rendering |

These are preferences, not absolute restrictions. Compose existing declarative capabilities
when they suffice. Use Lua for specialized behavior when it can work through existing engine
operations. Implement missing engine capabilities in C++ and bind them when scripts need them.
Do not use Lua merely to avoid C++, or hardcode content policy in C++ merely because the
mechanic it uses is implemented there. Move working behavior across layers only for a
concrete benefit.

## Keep behavior and state with their owners

Put behavior in the subsystem responsible for its rules. Keep authoritative state there or
on the entity whose lifecycle owns it. Use the owner's interface rather than reaching into
its internals. Prefer subsystem-local helpers to expanding a foundational class, and avoid
introducing dependencies between otherwise independent systems. Extend an existing subsystem
when the responsibility fits.

| Behavior                          | Where to start                                                                                                                                                                                            |
| --------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Merchant stock and pricing        | [Merchant definitions](balance-merchant-prices.md) configure the policy; [NPC restocking](../../src/npc.cpp) and [trade pricing](../../src/npctrade.cpp) implement it.                                    |
| Mission progression               | The [mission implementation](../../src/game/mission.cpp) owns progression and completion.                                                                                                                 |
| Quest-specific consequences       | [Mission effects](implement-a-quest.md#rewards-and-completion) and [named dialogue effects](add-npc-dialogue.md#named-lua-effects) configure consequences without owning progression.                     |
| Monster detection                 | [Creature visibility](../../src/creature.cpp) and [monster planning](../../src/monmove.cpp) own perception and how monsters act on it.                                                                    |
| Item-specific activation          | [Item definitions](define-an-item.md) and existing use actions, including [Lua item callbacks](../../src/catalua/catalua_icallback_actor.cpp).                                                            |
| Utility grid connectivity         | The [electric grid connection interface](../../src/overmap/electric_grid_connection.h) checks connections; the [overmap buffer](../../src/overmap/overmapbuffer.cpp) stores connectivity.                 |
| Location-specific security policy | The [Hub 01 authorization script](../../data/json/lua/robofac.lua) handles local policy; the [named mission effect](../../data/json/npcs/robofac/NPC_ROBOFAC_INTERCOM.json) shows a targeted entry point. |
| Map passability                   | The [map implementation](../../src/map/map.cpp) owns passability. Call it instead of reconstructing the rule from terrain and furniture in another layer.                                                 |

Examples show where a responsibility belongs; they do not imply that every detail of a
shipped implementation should be copied.

## Favor reuse over new abstractions

1. Reuse an existing capability if it satisfies the requirement.
2. Extend it if the new behavior fits its current responsibility.
3. Add a narrow reusable primitive if the engine lacks an operation it should guarantee.
4. Keep specialized behavior local when it does not warrant generalization.
5. Introduce a new abstraction or subsystem only when the simpler approaches are inadequate.

A reusable primitive only needs to meet the real requirement without baking in the first
caller's content policy. Avoid speculative frameworks, parallel implementations of existing
mechanics, location-specific substitutes for standard systems, generic managers without a
clear responsibility, and abstractions that obscure straightforward code. A small feature
does not justify unrelated refactoring. Structural changes are warranted when the current
boundary prevents coherent ownership, forces duplicated rules or state, or cannot support
the requested behavior without exposing internals.

## Keep C++ dependencies local

Keep foundational headers stable. Avoid adding feature-specific state or methods to
`Character`, `Creature`, `item`, `monster`, `npc`, `map`, or `game` when a narrower owner can
provide the operation. Prefer implementation-local dependencies, forward declarations, and
narrow interfaces. Keep Lua implementation dependencies out of foundational headers.

Use [C++ conventions](cpp-conventions.md) for implementation details. Consider
[PIMPL](cpp-conventions.md#pimpl-for-private-subsystem-state) only when ownership, lifetime,
performance, and dependency costs justify it. Do not add runtime indirection or allocations
solely to reduce compilation costs.

## Use Lua to orchestrate engine operations

Use semantic object properties instead of inferring behavior from identifier strings.
Prefer a targeted callback for content-specific behavior over a global hook. For example,
the [plumbing callback registrations](../../data/json/preload.lua) pair furniture examination
with a named activity completion callback. The Hub 01 mission effect above shows how to
trigger a quest-specific consequence directly; it is not a reason to copy the script's
separate lifecycle hooks into unrelated quests.

Do not reimplement canonical engine algorithms or resource guarantees in scripts. Expose a
meaningful C++ operation rather than making Lua coordinate low-level state mutations. For
queries, reuse the canonical engine API and batch repeated calls where useful; the
[filtered field binding](../../src/catalua_bindings_map.cpp) uses existing map traversal and
field lookup in one call. Avoid unnecessary per-turn queries and boundary crossings.
Keep expensive inner loops and parallel simulation work in C++, and respect engine
ownership and reference lifetimes when passing objects into Lua.

See [bundled Lua authoring](write-bundled-lua.md) for lifecycle and storage details and
[exposing C++ to Lua](expose-cpp-to-lua.md) for binding workflows.

## Decide how state lives and persists

Before adding state, check whether an existing representation is sufficient. Identify
its owner, how it is initialized, updated, and removed, and whether it is derived,
transient, or persistent. Decide what must be serialized and what can be rebuilt on load.
For a cache, identify what invalidates it and when it is refreshed.

Do not mirror authoritative state across JSON definitions, live C++ objects, and Lua
storage. Keep engine state with its owner; use Lua persistence for script-specific state
that needs to survive saves. Do not persist borrowed engine references.

## Account for platform and execution cost

- The game runs in browsers; preserve [browser storage and build conventions](../../build-scripts/README.md)
  and [keyboard-only interaction](change-a-menu.md). Linux builds are for tests.
- Creature populations can be large. For frequently executed paths, identify how often
  the work runs, how many actors or tiles it visits, and what it allocates or calls. Respect
  existing parallel boundaries: [monster planning](../../src/game.cpp) computes plans in a
  parallel phase and applies them separately. Do not introduce side effects or Lua calls
  into that parallel phase.
- Local compilation resources are limited. Keep checks focused using the
  [build-validation skill](../../.agents/skills/build-validation/SKILL.md) and
  [test guidance](../../tests/README.md).

Use these constraints to evaluate actual costs, not to justify premature optimization.
