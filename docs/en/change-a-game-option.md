# Add or change a game option

Start with a comparable [option definition](../../data/json/options). An `OPTION`
uses `name` for the persistent key and `menu_text` for the visible label. Keep the key
when editing the label or moving an option definition from C++ to JSON; otherwise existing
settings cannot be recovered under the old key without a migration. A string selector's
stored choice is its `value`, not its `label`.

- Decide who owns the value. The [loader](../../src/options.cpp) requires
  `scope: "world"` on the `world_default` page and forbids global options on that page.
  Test both a new world and an existing save when changing world defaults.
- `OPTION_GROUP` has an `id`; use it in the option's `group`. `OPTION_SPACE` only
  separates entries. For dependent controls, follow `MERGE_COMESTIBLES_THRESHOLD` in
  [general options](../../data/json/options/general.json) for `deps` syntax.
- Check the consumer as well as the menu: registering a key does not make the game use it.
  For interaction and accessibility, follow the [UI settings conventions](change-a-menu.md#settings-and-value-selection).

Use the [option data tests](../../tests/options_json_test.cpp) to check registration,
allowed values, and existing saved values. For visible changes, exercise the browser
menu with the keyboard.
