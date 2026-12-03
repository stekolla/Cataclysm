# Inherit JSON definitions

Start with a shipped definition of the same `type`. That field selects the loader. Do not
assume two loaders accept the same units, flags, or inheritance operations.

## `copy-from` and resolution

Use `copy-from` only where the loader supports it. An `abstract` can provide inherited values
but is not a concrete ID to place in game data. Omitted values ordinarily come from the parent;
setting a member may replace the inherited value. Where supported, `extend` and `delete` modify
an inherited collection without replacing it. `relative` and `proportional` work only for
members whose loaders implement those operations.

[Generic factories](../../src/generic_factory.h) defer a child when its parent is not yet
loaded. Do not use file naming to impose a general load order. Check type-specific exceptions:
[NPC class variants](define-an-npc.md#classes-and-templates) need their base first, and
[vehicle prototypes](define-a-stock-vehicle.md#vehicle-prototypes) use a different append rule.

## Check what the loader kept

Locate the loader and a sibling definition, then change the smallest set of members. A duration
can combine units such as `"1 day 2 hours"` where the loader accepts a duration string; do not
infer the unit of a bare number from another type. Format the file and run the
[data-load check](../../tests/README.md#choose-validation-by-change). Verify the resolved
definition or observable behavior, not just syntax.
