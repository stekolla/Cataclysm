# Scripts

Run repository scripts with Python 3.11 or later. The tileset pack and unpack command needs Pillow.
Install it in a virtual environment.

```sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r scripts/requirements.txt
python3 -m unittest discover -s scripts
```

Run any script with `--help` for its command-line options.

- `python3 scripts/tileset.py --pack SOURCE [OUTPUT]` composes a tileset atlas.
- `python3 scripts/tileset.py --unpack TILESET` extracts sprites and tile definitions.
- `python3 scripts/tileset_missing_items.py` reports item and creature lookups.
- `python3 -B scripts/check_dusk.py --base main` checks the bundled artwork and location
  reviews. See [Dusk validation](../docs/en/dusk-validation.md) for dependencies and individual
  checks.
- `python3 scripts/affected_files.py -o affected_files.txt` lists files for clang-tidy.
- `python3 scripts/migrations/3312.migrate_legacy_unit.py --paths data/json data/mods`
  converts legacy unit fields in place.

The Wasm test image installs Chromium and the Python WebSocket client for `./test wasm`.

The JSON formatter and custom clang-tidy plugin are built through CMake. See
[format and lint](../build-scripts/README.md#format-and-lint) for the wrapper commands.

## Find definitions by ID

Use `python3 scripts/data_query.py get --id ID` for a structured lookup. See the
[game data query reference](../docs/en/data-query.md) for filtering, reference searches, and
inheritance tracing.

To add definitions to a tags file, run `ctags -R .` then `python3 scripts/json_tools/cddatags.py`
from the repository root.
The second command adds JSON definitions to `tags` without removing the source tags.

## C++ analysis

Use the compilation database for the relevant build. Review diagnostics before applying fixes.

```sh
clang-tidy -p "$build_dir" src/item.cpp
iwyu_tool.py -p "$build_dir" src/item.cpp -- -Xiwyu --mapping_file="$PWD/scripts/iwyu/cata.imp"
```

`build_dir` is the directory containing `compile_commands.json`. The IWYU mapping accounts for
project wrappers such as SDL. Check template and source/header uses before removing an include.

When moving older C++ files into a formatted subdirectory, run
`scripts/format-trailing-return.sh <paths>` and
`TIDY_CHECK=modernize-use-auto scripts/format-trailing-return.sh <paths>` on those paths.
