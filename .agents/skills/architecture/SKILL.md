---
name: architecture
description: >-
  Decide where and how to implement substantive changes in Cataclysm: Fault Lines.
  Use for gameplay mechanics, specialized gameplay interactions, engine capabilities,
  persistent state, subsystem interfaces, Lua bindings, cross-subsystem changes, and
  significant refactoring.
---

# Architecture

Use the [architecture guidance](../../../docs/en/architecture.md) to make the decisions below
before editing. Scale the investigation to the change.

| Use this skill                                                      | Usually skip this skill                                         |
| ------------------------------------------------------------------- | --------------------------------------------------------------- |
| New monster ability or specialized facility interaction             | Item definition using existing JSON mechanics or balance tweak  |
| Mission engine extension or new Lua binding                         | Straightforward fix that leaves ownership and interfaces intact |
| Persistent character state, foundational refactor, or new subsystem | Routine content edits that use an established pattern           |

These are examples, not rigid classifications. Use the workflow when a change raises a
meaningful implementation decision.

## Decide before editing

1. **Identify the requirement.** State the observable behavior or structural problem.
   Distinguish new content, specialized behavior, a missing reusable capability, and a
   change to an existing mechanic. A new feature does not imply a new system.
2. **Inspect what's already available.** Search the relevant code, definitions, bindings,
   documentation, and tests. Check whether existing capabilities compose to meet the
   requirement. Use a similar implementation as evidence, not as proof that its design fits.
3. **Choose the layer.** Start with existing JSON. If a declarative primitive falls short,
   compare a coherent extension with targeted Lua. If a script lacks an engine guarantee
   or query, identify the smallest useful C++ operation to bind. Change the core only
   when the fundamental engine behavior must change.
4. **Choose the owner.** Locate the source of truth for behavior and state. Prefer the
   owner's interface to exposing internals, expanding a foundational class, duplicating
   state, adding a global manager, or embedding content policy in a generic mechanic.
5. **Choose how much to generalize.** Reuse first, then extend within the owner's remit.
   Add a narrow primitive for a genuine engine gap or keep specialized behavior local.
   Only add an abstraction or subsystem when the simpler choices cannot meet the requirement
   cleanly; do not make an existing abstraction less coherent just to reuse it.
6. **Check the implications that apply.** Identify state ownership and save/load behavior,
   new dependencies, execution frequency and parallel boundaries, reference lifetimes,
   composition with existing mechanics, browser compatibility, and the smallest useful
   validation.

Capture the relevant decisions in a lightweight assessment: existing capability, chosen
layer and owner, any required extension, and state or dependency implications. One or two
sentences are often enough. Explain consequential or non-obvious choices briefly; make the
assessment a separate user-facing deliverable only if the decision warrants it or the user
asks for a plan.

## Implement and validate

Use the [task index](../../../docs/en/index.md) to select the relevant authoring guidance and
implementation skills. Follow [build validation](../build-validation/SKILL.md) to choose
focused checks. Proceed directly into implementation; ordinary changes need no separate
planning phase, architecture record, or approval gate.
