---
name: game-data
description: >-
  Inspect, audit, edit, and validate Cataclysm: Fault Lines JSON definitions.
  Use for structured searches, field discovery, reference checks, inheritance traces, and changes to game content.
---

# Game Data Development

Use [the repository query utility](../../../scripts/data_query.py) to inspect game JSON.
Prefer scoped queries and field projection over reading entire large files. Use Python's standard
JSON library for specialized queries the utility does not support. Avoid regular expressions for
JSON parsing and temporary readers that duplicate an existing command.

## Inspect declarations

Use `types` to discover definition types, `fields --type TYPE` to see how a type uses properties,
and `get --type TYPE --id ID` to retrieve complete definitions. Use `find` for typed raw-property
filters. For example:

```sh
python3 scripts/data_query.py find --type mutation --where 'starting_trait=true' --fields id,name
```

Trace `copy-from` with `inheritance --type TYPE --id ID` before modifying inherited definitions.
A property omitted from a raw declaration may come from a parent or the loader. Use the
[inheritance guide](../../../docs/en/inherit-json-definitions.md) for type-specific behavior
and directives.

## Check dependencies and edit

Run `refs --id ID` before removing or renaming an ID. Search the relevant C++, Lua, tests,
and documentation as well. JSON string matches cover only part of the dependency surface.
Preserve stable IDs unless the task requires a change.

Follow existing definition conventions and prefer existing game mechanics. Use targeted edits
for small changes and reuse [the shared JSON helpers](../../../scripts/cata_json.py) for bulk
transformations. Run the repository [JSON formatter](../../../build-scripts/README.md#json-formatting)
on affected files.

## Validate

For generated-map diagnosis, [inspect or compare captures](../../../docs/en/game-inspect.md)
after checking registration and artifact freshness. Use targeted provenance only when you
need to explain a generated value. Matching seeds do not imply matching native and browser
maps, and unavailable capture coverage is not an empty result.

Run `python3 scripts/data_query.py validate --path PATH` for syntax, then run the applicable
game data-load checks and focused tests. Follow [build validation](../build-validation/SKILL.md)
and [browser testing](../browser-testing/SKILL.md) where the change requires them.

For locations, start with `location validate ID` to check registration and references. For
authoring, substantial layout changes, or layout review, follow the [map-design skill](../map-design/SKILL.md)
and review both authored previews and generated maps. Use the
[location verification workflow](../../../docs/en/game-inspect.md#choose-the-cheapest-check)
to choose additional checks such as natural placement sampling or interactive playthroughs.

See the [command reference](../../../docs/en/data-query.md) for filters, projections, output
formats, and worked examples.
