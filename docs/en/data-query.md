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

All commands accept `--path PATH`, `--format table|json|jsonl`, and `--help`. For `location`,
pass these options after `trace` or `validate`. Use `python3 scripts/data_query.py COMMAND --help`
for its arguments.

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
| `location`    | Trace location dependencies or audit static natural placement and required references.                |
| `nested`      | Find cataloged layouts and validate optional placement contracts against selectable variants.         |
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

## Search and validate reusable nests

```sh
python3 scripts/data_query.py nested --kind room --activity break_room
python3 scripts/data_query.py nested --kind connector --format json
python3 scripts/data_query.py nested --check
```

The query searches [cataloged layouts](add-a-building-layout.md#catalog-a-layout), not
all nested recipes. `reference_only` means a layout is available to study or adapt, not
to place automatically. For layouts with a [placement contract](add-a-building-layout.md#declare-a-reuse-contract),
the JSON output also reports guaranteed and possible terrain and furniture writes
and possible population categories for each allowed rotation. A verified contract still
needs a host fit check. `--check` accepts reference-only layouts and fails for invalid
metadata or invalid or unsupported placement contracts.
Use the default data scope so inherited terrain, furniture, palettes, and child nests
are available for verification.

## Trace and validate locations

```sh
python3 scripts/data_query.py location trace s_robotics_showroom
python3 scripts/data_query.py location validate s_robotics_service --json
python3 scripts/data_query.py location validate robotics_manufacturing_plant
python3 scripts/data_query.py location validate --all --format jsonl
```

Start with an overmap special, city building, overmap terrain, or mapgen ID. An exact ID takes
priority; if absent, the query also tries the `s_` prefix. When a city building or special shares
an ID with a terrain, the placement definition takes priority. Starting from a tile or regular
mapgen key also traces the placements that use it. `--all` audits declared placements, city catalog
targets, and terrain or regular mapgen not covered by those placements. Nested and update mapgen
are not independent natural placement candidates.

The trace shows special constraints and tile positions (including `z`), city catalog family and effective base and urban
weights, baseline registrations, terrain variants, mapgen layouts, palettes, nested chunks, and
declared encounter, loot, and vehicle dependencies. `--json` is shorthand for `--format json`.
Each structured result has `id`, `type`, `registration`, `definitions`, `relationships`, and
`findings`. Definitions include source file and index; relationships identify the source and
target, field, and applicable details such as a weight or tile position. Text `--all` prints
registration and findings rather than repeating every dependency.

`registered` means the declarations describe at least one natural placement path in an
shared baseline, not that placement will succeed. `possible` means the inspected special
declares natural occurrences but the baseline was not included in the inspected data.
`unregistered` means no path was found in the supplied scope. A valid path can coexist with
errors in its dependencies; read the findings as well as the registration status. Quest-only,
scripted, debug, and engine-placed content need not declare one of these paths.

`location validate` exits with 1 for errors such as missing explicit dependencies or duplicate
tile coordinates. Warnings (for example, a city building without a positive catalog entry, a partial
mapgen footprint, or a gap between declared floors) and informational findings alone do not
fail validation. Missing JSON mapgen is a warning because the engine can supply mapgen itself.
`location trace` still shows findings, but does not fail for them. A missing lookup root returns
3 from either command; unreadable or malformed JSON returns 1 as with other commands.

Use the default scope, or include both the location and its dependencies with repeated `--path`
options; missing dependencies are judged within that scope. The query does not run the engine,
infer every parameterized reference, evaluate placement constraints, check stair alignment,
or prove that a palette symbol is used. Check [overmap placement](place-a-location-on-the-overmap.md)
and [building layouts](add-a-building-layout.md) for runtime verification.

## Discover location design content

Use the `design` subcommands from the repository root. Results are JSON (or
`--format jsonl`), with checkout-relative source paths and zero-based definition indexes.

```sh
python3 scripts/data_query.py design functions
python3 scripts/data_query.py design resolve grocery --difficulty low
python3 scripts/data_query.py design resolve wasp_tower --difficulty moderate --location-only
python3 scripts/data_query.py design activities
python3 scripts/data_query.py design roles
python3 scripts/data_query.py design difficulties
python3 scripts/data_query.py design assets --kind furniture --activity repair --role work_surface
python3 scripts/data_query.py design assets --kind furniture --context residential --limit 200
python3 scripts/data_query.py design assets --kind vehicle --activity medical --role patient_bed
python3 scripts/data_query.py design assets --kind terrain --context residential --search door
python3 scripts/data_query.py design assets --placement variant --search fridge
python3 scripts/data_query.py design assets --kind item_group --activity food_retail --storage-role refrigerated_display
python3 scripts/data_query.py design assets --kind item_group --role waste --terrain-role floor
python3 scripts/data_query.py design assets --kind item_group --placement component --search nested
python3 scripts/data_query.py design stock f_workbench --activity repair --role tool_stock --function equipment_workshop
python3 scripts/data_query.py design stock --terrain t_floor --activity lounging --role clutter
python3 scripts/data_query.py design monsters --use location_population --function grocery --activity food_retail --difficulty moderate
python3 scripts/data_query.py design monsters --use encounter --function outpatient_clinic --activity medical --difficulty high
python3 scripts/data_query.py design monsters --use occupant --context institutional --activity medical
python3 scripts/data_query.py nested --activity repair --format json
python3 scripts/data_query.py design validate
```

Use `--search` with a substring of an ID, native name, native description or design description.
Add `--include-unclassified` to see unclassified candidates after verified results. Those
candidates do **not** satisfy the filters. Query counts are paged with `--limit` and `--offset`.
Ordinary tile and item group discovery returns `normal` placements. Repeat
`--placement` to inspect multiple classes. Specify `--kind item_group` when inspecting
`restricted` or `internal` item groups. Furniture, vehicles and terrain also support
`variant`. Item groups also support `component` and `non_location`.
Group results include reachable group and member declarations, retaining the original
weights and conditions. Declarations include `copy-from` ancestry and native directives;
they are not a simulation of the native loader or its random selections.

Edit the `location_function`, `location_activity`, `location_role`, and `location_difficulty` declarations in
[location_design.json](../../data/json/location_design.json). Add a new function when
no existing function describes the site. Compose it from existing activities; only add an
activity if an existing one cannot express the requirement. Use the regional population
context and, for settlement sites, reference the existing catalog role. The function is not a
placement entry. Do not specify layouts here or duplicate settlement placement rules.
Check the [location coverage inventory](location-design-coverage.md) for related uses
and existing limits before introducing a new function.

`design activities` shows effective physical and stock contracts. `requirements` lists
physical roles that must all be present; each `alternative_requirements` entry lists roles
that can satisfy its minimum together. One tile counts once per requirement. Physical
requirements apply in every space performing the activity. `furniture_activity` inherits
physical requirements and extends suitable physical roles; child physical requirements replace
the parent's. Stock and encounter associations do not inherit.

Each `required_stock_roles` entry gives `any_of` stock roles and a `scope`: `space` requires
stock in each performing space, while `location` allows shared stock in a performing or
supporting space. `design resolve` includes the function's additive
`activity_stock_requirements`. `suitable_stock_roles` helps discovery; actual group
classification determines eligibility. Requirements count authored rolls, not guaranteed items.

Use optional `stocking` on a `location_activity` to order routine groups by furniture role.
For example, `"stocking": { "refrigerator": [ "SUS_fridge" ] }` gives kitchens a default
for refrigerators. Each list must contain distinct normal groups compatible with the activity
and storage role. The editor checks function permissions and actual placement flags at selection.
Keep minimum coverage in `required_stock_roles`. A group name alone grants no eligibility.

For routine fixtures, place one [named collection](../../data/json/itemgroups/SUS/standard_stock.json)
at 100% and put scarcity inside the group. Use collection-entry `repeat` for independent chances.
Keep a location-specific outer chance only for deliberate depletion. Keep region rolls on the
map when each roll must choose a new coordinate. See the
[editor workflow](../../utilities/map-editor/README.md#populate-a-furnished-draft).

Asset annotations live in `//design` on native definitions. Furniture, vehicle prototypes and terrain default
to `normal` placement, no roles and general applicability. List `contexts` only when the
setting matters, such as a domestic window or industrial machine. `--context` returns
canonical IDs in that setting and general-purpose tiles. Omit the filter to search
other settings and aliases.

Use `variant` for an alternate state, `restricted` for exceptional placements and
`internal` for implementation details. Internal tiles have no contexts or roles and
stay out of discovery.

Give a tile only roles used for physical requirements, arrangements or stock compatibility.
A variant keeps only capabilities it can still provide. Furniture and vehicles have no `activities` field.
Declare only capabilities provided by the entire vehicle prototype. Individual
parts never grant roles. Vehicles cannot serve as stock targets.
The `--activity` filter uses the activity's required, alternative and suitable roles.
`suitable_roles` helps discovery without making a fixture mandatory. Use terrain
`activities` to distinguish specialized uses of a shared role, such as detention bars
and specimen containment glass.

Items, furniture, vehicles and terrain can include a nonblank plain-text `description` in `//design`.
Describe purpose, appearance, materials or setting when native text leaves them unclear.
The editor searches both descriptions. The nearest design description along `copy-from` wins
independently of the classification fields, which inherit as a unit. A description alone
preserves inherited classification and leaves an otherwise unclassified item unclassified.
To reset inherited tile classification, use `"//design": {}` or specify `"placement": "normal"`
alongside a new description. The editor reads crafting multipliers from the native
`workbench` definition.

Generic `retail` does not match
specialized merchandise. Context-only activities may supplement concrete activities, but
cannot be required by a location function or establish additional population on their own.

Each named base-game item group declares `roles`, `activities`, and `placement`. Use
`normal` for independently selectable stock and `restricted` for stock that requires
deliberate selection. Use `component` for nested building blocks, `non_location` for
occupant gear, trades, drops, harvesting and destruction outputs, and `internal` for
implementation-only groups such as `player_crafted`. Preserve additive native declarations
and give each declaration of an ID the same classification.

Filter group purpose with `--role` and compatibility with `--storage-role` (furniture)
or `--terrain-role` (terrain). Independently selectable groups declare at least one such
target. Only incidental clutter, waste, and fixture contents can be ordinary stock
without an explicit activity. Use `design stock FURNITURE --activity ACTIVITY` or
`design stock --terrain TERRAIN --activity ACTIVITY` to verify stock against a native target.
Add `--role` to search for a particular required or suitable stock role. Restricted stock
requires both `--placement restricted` and a `--function FUNCTION` explicitly listed by
the group; construction requires the same authorization and `allow_restricted: true`.
The stock activity describes what the space performs or supplies, while the target role
describes the furniture or terrain:
a glass freezer can hold compatible stock in a space assigned an appropriate activity
without the freezer itself being tagged with that stock activity.

An optional `reward_tier` marks independently selectable groups suitable as primary
rewards. `--tier` excludes incidental and untiered groups. A tier describes intended
reward, not every possible roll or a difficulty cap on other loot. Exact items may declare
`reward_tier` where appropriate. Check inherited classifications on variants as well.

The [landscape](../../data/json/location_landscapes.json) and
[habitat](../../data/json/location_habitats.json) functions can describe sites without
room activities. Their `site_requirements` set minimum counts of terrain or furniture,
with optional floor, maximum and contiguity constraints. The editor checks the built
site. A vacant site requires undeveloped ground throughout. An ambient population
profile adds no encounters. Habitat profiles bind eligible population to features
through `near` and `radius`. They can require exact inhabitants alongside a restricted
group. This association does not make a group eligible elsewhere. Placement rules
can also require particular parcel types, perimeter terrain, a span or a connection.

Use `design resolve --location-only` to inspect the requirements used by a new editor
design. It keeps physical evidence, placement, stock, reward tiers and the habitat
features that need an accessible approach (`site_landmarks`). It omits encounter
groups, creature requirements and spawn budgets. For example, a moderate wasp tower
still needs brood cells above the tower base. Omit `--location-only` to check the
additional encounter rules as well. `design validate` continues to check the full catalog.

With `--difficulty`, `design resolve` rejects unsupported combinations before generation.
The default `reward_policy` is `required`. An `optional` reward must qualify when supplied.
A policy of `none` excludes authored loot. For a required reward,
at least one exact item or eligible group must match the required tier and an eligible
activity. By default any required or optional activity can supply the primary reward.
To limit it to particular operations, set `primary_reward_activities` on the function to
a nonempty list of distinct activities declared by that function. For example, an optional
staff kitchen at a fire station can still have ordinary supplies without qualifying the
station for a specialist cooking reward. Groups also need a compatible target whose native flags allow stock.
That target can come from any setting.
Restricted groups count only for authorized functions and still require explicit selection.
Construction checks the activities and stock surfaces actually present in the plan.

Monster groups declare `uses` and `placement` in each native definition. Selectable groups
declare matching regional `contexts` and, where specialized, `activities`. Only hostile
uses (`location_population` and `encounter`) declare a `minimum_difficulty`. A restricted
group needs an explicit `location_functions` association; scripted and internal groups are
never ordinary placement candidates. Raw queries such as `get --type monstergroup --id ID`
can inspect those definitions without making them eligible.

Resolve the function and difficulty first. Use the function's bound default group for
`population_activities`, not supporting rooms such as offices and bathrooms. Look up
supplemental encounters with the actual target space's activity. Explicit `--activity`
searches omit generic groups; omit it to browse general encounters as well. `--use` defaults
to `encounter`. `--function` supplies the context and cannot be combined with a conflicting
`--context`. Hostile queries require `--difficulty`; occupant and background queries do not.
Default-population searches prefer activity-specific groups, then vanilla groups as generic fallbacks.

Authored encounters reserve their maximum against the OMT allowance. The compiler allocates
the remainder to the default group once per eligible OMT. Discover occupants separately:
the hostile encounter path does not place functional inhabitants, and existing facility-wide
robot recipes, regional populations, evolution, and scripted spawns retain their native behavior.

`design validate` checks definitions and annotation references without a game build.
See [explicit construction](../../utilities/map-editor/README.md#explicit-construction)
to apply the contract to a plan.
