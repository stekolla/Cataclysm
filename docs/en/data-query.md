# Query game JSON definitions

Run `python3 scripts/data_query.py` with Python 3.11 or later. The utility uses the standard
library and reads game data without editing it. Use it for new inspection and audit work.
Existing transformation scripts and the older JSON utilities remain available for their
established workflows.

## Search scope

The default scope is the checkout's `data/json/`, regardless of the working directory.
Pass the script's absolute path when running from elsewhere. Explicit paths are relative to
your working directory and replace the default scope. Repeat `--path` to combine scopes.
Directories are searched recursively for `.json` files, including mapgen, dialogue, and faction
data. Overlapping scopes read each file once.

```sh
python3 scripts/data_query.py types --path data/json/npcs --path data/json/professions.json
python3 scripts/data_query.py list --type scenario --path data/json/scenarios.json
```

## Commands

All commands accept `--path PATH`, `--format table|json|jsonl`, and `--help`. Use
`python3 scripts/data_query.py COMMAND --help` for its arguments.

| Command       | Arguments and behavior                                                                                |
| ------------- | ----------------------------------------------------------------------------------------------------- |
| `types`       | Count raw definitions by JSON type, including abstracts.                                              |
| `list`        | Require `--type`. Show ID, name, and source by default. Accept `--id`, `--fields`, and pagination.    |
| `get`         | Require `--id`. Optionally restrict by `--type`. Return complete definitions, including abstracts.    |
| `find`        | Require `--type` and `--where`. Accept `--id`, `--fields`, and pagination.                            |
| `count`       | Accept `--type`, `--id`, `--where`, and `--group-by FIELD`. Count matching raw definitions.           |
| `fields`      | Require `--type`. Report top-level field frequency and observed value types.                          |
| `refs`        | Require `--id`. Accept `--type` for the owning definition, `--include-primary`, and pagination.       |
| `inheritance` | Require `--type` and `--id`. Follow same-type `copy-from` declarations from child to parent.          |
| `validate`    | Parse files in the supplied scope and report syntax errors with the parser's location when available. |

Repeat `--id` to request multiple identifiers. IDs can be strings, elements of an ID array,
legacy `ident` values, or abstract names. For `get`, multiple definitions sharing a requested
ID are all returned with a duplicate diagnostic. Each matching definition is returned once,
even if it matches multiple requested IDs. With `list`, `find`, `count`, and `fields`,
pass `--include-abstract` to include abstract definitions.

## Examples

```sh
# Audit available professions.
python3 scripts/data_query.py list --type profession --fields id,name,skills --limit 0

# Find raw selectable trait declarations.
python3 scripts/data_query.py find --type mutation --where 'starting_trait=true' --fields id,name

# Compare weapon definitions.
python3 scripts/data_query.py get --type GUN --id glock_19 --id m1911

# Inspect mission properties.
python3 scripts/data_query.py fields --type mission_definition

# Find dialogue references to a topic.
python3 scripts/data_query.py refs --type talk_topic --id TALK_EVAC_MERCHANT

# Inspect the declarations behind an inherited profession.
python3 scripts/data_query.py inheritance --type profession --id bionic_labtech

# Count monster definitions.
python3 scripts/data_query.py count --type MONSTER

# Check an edited file.
python3 scripts/data_query.py validate --path data/json/professions.json
```

## Filters, projections, and grouping

Repeat `--where` for AND conditions. Dotted paths traverse nested objects. Quote each condition
to protect comparison operators from the shell. JSON primitives retain their types. Bare text
is treated as a string, and a JSON string literal can force a string comparison
(`--where 'id="true"'`).

| Operators            | Behavior                                                               |
| -------------------- | ---------------------------------------------------------------------- |
| `=`, `!=`            | Typed equality or inequality. Booleans and numbers are distinct types. |
| `>`, `>=`, `<`, `<=` | Ordered comparison between numbers or between strings.                 |
| `contains`           | Exact typed array membership or substring containment within a string. |
| `exists`, `missing`  | Check whether a property is present. Explicit JSON `null` is present.  |

Binary conditions require the property to exist. Use `field exists` and `field missing`
for presence checks.

```sh
python3 scripts/data_query.py find --type mutation --where 'starting_trait=true' \
  --where 'points<0' --fields id,name.str,points --format jsonl
python3 scripts/data_query.py count --type profession --group-by flags
```

A projection returns the requested paths as keys. Missing values appear as `null`. For
grouping, each distinct array member counts once per matching definition. An empty array
contributes no groups. Grouped results distinguish missing properties from explicit nulls
using the `missing` flag.

## Output and exit status

`table` uses compact columns and renders translation and gender variants for the `name`
column. `json` prints a formatted array and is the default for `get` and `inheritance`.
`jsonl` writes one result per line. Both structured formats preserve original name values.
Listing and retrieval results include `source.file` and `source.index`. Paths inside the
checkout are repository-relative. The index is zero-based, with index zero for a top-level
object.

Results are ordered by source path and array position unless summarized by type, field, group,
or inheritance chain. `list`, `find`, and `refs` default to 100 results.
Use `--offset N` for later pages and `--limit 0` to return all remaining matches.
Truncation and other diagnostics go to stderr.

| Exit code | Meaning                                                                        |
| --------- | ------------------------------------------------------------------------------ |
| 0         | Successful query or syntax check. General queries can succeed with no matches. |
| 1         | Syntax, loading, or validation failure.                                        |
| 2         | Invalid command arguments.                                                     |
| 3         | At least one requested definition or reference was absent from a lookup.       |

## Inheritance, dependencies, and validation

The query uses raw declarations. The inheritance trace shows fields and the values of
`extend`, `delete`, `relative`, and `proportional` at each level. It stops at missing or
ambiguous parents or at cycles and reports the issue in the result and on stderr. Consult the
[inheritance and loading guide](inherit-json-definitions.md) for runtime behavior.

To audit generally selectable professions, project `id,name,flags,copy-from` and use
`--where 'flags contains SCEN_ONLY'` with `find` to identify explicit scenario-only
declarations. Check inherited flags and the selected scenario's profession and trait
restrictions before treating a raw declaration as selectable in-game.

Reference results report the owning top-level definition, source, exact matching string, and
property path, including nested array indexes. The owner's primary identifier is excluded by
default. Use `--include-primary` to include it. Search the relevant C++, Lua, tests, and other
files before deleting or renaming an ID. The JSON query only matches string values.

Syntax validation checks whether the JSON parses. The game's loaders and relevant
[data-load checks](../../build-scripts/README.md#targeted-development-validation) remain
authoritative for schemas, references, and runtime behavior.
