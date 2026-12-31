# Inherit JSON definitions

Start with a shipped definition of the same `type`. That field selects the loader. Do not
assume two loaders accept the same units, flags, or inheritance operations.

## Register bundled content

The [catalog](../../data/mods/catalog.json) selects the mandatory `bn` core. Its
[manifest](../../data/mods/bn/modinfo.json) points to `data/json/`. Register a bundled expansion
in `expansions` with an `id` and an optional `enabled_by_default` boolean. Put one matching
`MOD_INFO` in `data/mods/<id>/modinfo.json`. Its `path` is relative to that directory and
defaults to the directory itself. Keep IDs stable because saves and Lua storage use them.

The [resolver](../../src/mod_manager.cpp) adds dependencies before their dependents and rejects
conflicts. Defaults apply to new worlds. Existing worlds require `mods.json` and keep every
resolved pack on their next save. Record intentional retirements in
[replacements.json](../../data/mods/replacements.json) as an array containing the old ID and,
if applicable, the replacement ID.

Inactive packs can supply title art. Only active packs load definitions, balance values and
[Lua scripts](write-bundled-lua.md#script-lifecycle). Put conditional JSON under
`mod_interactions/<other-id>/` in the content directory. The [loader](../../src/init.cpp)
applies matching groups after ordinary files in resolved pack order. Restart after adding,
moving or renaming files because the loader caches paths.

The [test runner](../../tests/test_main.cpp) loads the core, requested packs and their
dependencies, then the [test fixtures](../../tests/data/TEST_DATA/modinfo.json). The game's
`--check-mods` validates the default selection together without fixtures. `--check-all-mods`
also checks each registered pack with its dependencies.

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
