# Formatting & Linting

This guide explains how to format and lint code in Cataclysm.

## Quick Reference

| Scope           | Tool                | Command                      |
| --------------- | ------------------- | ---------------------------- |
| Staged files    | all formatters      | `build-scripts/fmt.sh`       |
| All files       | all formatters      | `build-scripts/fmt.sh --all` |
| C++ (`.cpp/.h`) | astyle/clang-format | `build-scripts/fmt.sh cpp`   |
| JSON            | json_formatter      | `build-scripts/fmt.sh json`  |
| Markdown        | dprint              | `build-scripts/fmt.sh docs`  |
| Lua             | dprint              | `build-scripts/fmt.sh lua`   |

On pushes to `main` and pull requests, CI selects the relevant formatters from the changed files.
It checks changed C++ and game JSON files and uses the existing dprint configs for Markdown and
Lua. A formatter config or implementation change checks that formatter's full scope.

CI builds the browser game for changes to game code, data, or browser assets, and runs fast Linux
tests for changes to game code, data, or tests. Shared build and CI changes, an unavailable Git
diff, and manual dispatch run all checks. There are no scheduled runs.

## C++ Formatting

Top-level `src/*.cpp` and `src/*.h` files use [astyle](http://astyle.sourceforge.net/). Most other C++ files use [clang-format](https://clang.llvm.org/docs/ClangFormat.html). Formatter fixtures are left unchanged.

```sh
# Install formatters (Ubuntu/Debian)
sudo apt install astyle clang-format

# Install formatters (Fedora)
sudo dnf install astyle clang-tools-extra

# Install formatters (macOS)
brew install astyle clang-format
```

### Using the helper

```sh
build-scripts/fmt.sh cpp
# or, for all staged file types
build-scripts/fmt.sh
```

If you already have a CMake build tree with `bash` available, `cmake --build <build-dir> --target format` calls the same C++ helper. The style configurations are in `.astylerc` and `.clang-format` at the repository root.

## JSON Formatting

JSON files are formatted with `json_formatter`, a custom tool built from the project source.

### Using the script

```sh
build-scripts/fmt.sh json
```

The script builds `json_formatter` in `out/build/json-format` and formats JSON files. It does not
require a configured game build or a CMake preset. Override the helper build directory with
`CATA_JSON_FORMAT_BUILD_DIR` if needed.

> [!NOTE]
> The `data/names/` directory is excluded from formatting because name files have special formatting
> requirements.

### JSON Syntax Validation

Before formatting, you can validate JSON syntax:

```sh
build-scripts/lint-json.sh
```

This checks JSON syntax in tracked, non-hidden files. Use `build-scripts/lint-all.sh` to also validate
NPC dialogue.

## Markdown and Lua Formatting

Install the standalone [dprint CLI](https://dprint.dev/) at the version used by CI.

```sh
npm install --global dprint@0.47.5
build-scripts/fmt.sh docs
build-scripts/fmt.sh lua
```

## Dialogue Validation

For NPC dialogue changes, run the [recursive dialogue validator](../../mod/json/reference/creatures/npcs.md#validating-dialogues).

## Pre-commit Workflow

When migrating a script, compare its CLI output and fixtures with the original before switching
its callers. When changing the formatter wrapper, exercise staged formatting with the system Bash
on macOS. Run `./build-scripts/lint-json.sh` when JSON changes require it.

Install the optional pre-commit hook with [`prek`](https://github.com/j178/prek):

```sh
prek install
```

If you already use `pre-commit`, run `pre-commit install` instead. Both runners use the same
hook configuration.

When you commit, the hook runs `build-scripts/fmt.sh`. It formats and re-stages eligible staged
files only. When run directly, the script refuses to format a selected file with unstaged changes;
hook runners may temporarily stash those changes before invoking the script.

To run the same formatting manually against staged files:

```sh
build-scripts/fmt.sh
```

Before committing without the hook, run these checks:

```sh
# Format staged files
build-scripts/fmt.sh

# Format all formattable files
build-scripts/fmt.sh --all
```

## CI Integration

The CI pipeline runs these checks automatically:

1. **JSON syntax validation** - `build-scripts/lint-json.sh`
2. **JSON formatting** - `build-scripts/fmt.sh json`
3. **Dialogue validation** - `scripts/dialogue_validator.py`

If any check fails, the build will fail. Use the commands above to fix issues locally before
pushing.

## Editor Integration

### VS Code

Run `build-scripts/fmt.sh cpp` for C++. The dprint extension uses the repository configuration for Lua.

### Vim/Neovim

Use the helper instead of calling astyle or clang-format directly:

```vim
autocmd BufWritePre *.cpp,*.h !build-scripts/fmt.sh cpp %
autocmd BufWritePre *.md !dprint fmt --config dprint-docs.json %
```

## Troubleshooting

### "json_formatter not found"

Run the JSON formatter script. It configures and builds the formatter helper automatically:

```sh
build-scripts/format-json.sh
```

### C++ formatter not found

Make sure `astyle` and `clang-format` are installed and in your PATH:

```sh
# Check if formatters are available
which astyle
which clang-format

# Install if missing (Ubuntu/Debian)
sudo apt install astyle clang-format
```

Then rerun:

```sh
build-scripts/format-cpp.sh
```

### C++ formatters produce different results

Use the repository helper from the repository root so each file goes through the right formatter:

```sh
build-scripts/fmt.sh cpp
```
