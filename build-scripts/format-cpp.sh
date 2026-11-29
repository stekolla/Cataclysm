#!/usr/bin/env bash
set -euo pipefail

repo_root="$(git rev-parse --show-toplevel)"
cd "$repo_root"

clang_format_sources=()
plan=false
if [[ "${1:-}" == --ci-plan ]]; then
    plan=true
    shift
fi

append_source() {
    local file="${1#"$repo_root/"}"
    file="${file#./}"
    if [[ ! -f "$file" ]]; then
        return
    fi

    case "$file" in
        src/fmtlib_*|src/lua/*|src/sol/*|src/third-party/*|tests/catch/*|scripts/clang-tidy-plugin/test/*)
            return
            ;;
    esac

    if [[ "$file" == src/* || "$file" == tests/* || "$file" == scripts/format/* || "$file" == scripts/clang-tidy-plugin/* ]]; then
        case "$file" in
            *.cpp|*.h|*.hpp)
                clang_format_sources+=( "$file" )
                ;;
        esac
    fi
}

if (( $# > 0 )); then
    for file in "$@"; do
        append_source "$file"
    done
else
    while IFS= read -r -d '' file; do
        append_source "$file"
    done < <(
        find src tests scripts/format scripts/clang-tidy-plugin \
            \( -path 'src/lua' -o -path 'src/sol' -o -path 'src/third-party' \
               -o -path 'tests/catch' -o -path 'scripts/clang-tidy-plugin/test' \) -prune -o \
            -type f \( -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) -print0
    )
fi

if [[ "$plan" == true ]]; then
    clang_format=false
    if [[ ${clang_format_sources[0]+set} ]]; then clang_format=true; fi
    printf 'clang_format=%s\n' "$clang_format"
    exit 0
fi

source build-scripts/formatter-versions.sh
if (( ${#clang_format_sources[@]} > 0 )); then
    if ! version=$(clang-format --version 2>&1) || [[ "$version" != "clang-format version $CLANG_FORMAT_VERSION" ]]; then
        printf 'error: CI requires clang-format %s; found: %s\n' "$CLANG_FORMAT_VERSION" "$version" >&2
        exit 1
    fi
    printf '%s\0' "${clang_format_sources[@]}" | xargs -0 -n 100 clang-format --fail-on-incomplete-format -i --
elif (( $# == 0 )); then
    echo "warning: no clang-format C++ files available" >&2
else
    echo "warning: no supported C++ files were provided" >&2
fi
