# Developer tooling

## Jump to JSON definitions with ctags

From the repository root, build a source tags file and add JSON definitions to it:

```sh
ctags -R .
python3 scripts/json_tools/cddatags.py
```

The Python script updates `tags` without removing the source tags. An editor with ctags support
can then jump from a JSON ID to its definition.

## Run clang-tidy on a file

Use the repository's `.clang-tidy` configuration and an existing compilation database that
matches the build you want to analyze. Set `build_dir` to the directory containing
`compile_commands.json`:

```sh
clang-tidy -p "$build_dir" src/item.cpp
```

Run without `-fix` first so you can review the diagnostics before changing code.

## Inspect include-what-you-use suggestions

With IWYU installed, use the same compilation database and the project's mapping file:

```sh
iwyu_tool.py -p "$build_dir" src/item.cpp -- -Xiwyu --mapping_file="$PWD/scripts/iwyu/cata.imp"
```

Run this from the repository root. The mapping file accounts for project conventions such as
including SDL through its wrappers. Review the suggested changes before applying them: IWYU can
miss uses in template instantiations and may not recognize every header associated with a source
file. Build after changing includes.
