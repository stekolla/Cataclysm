#!/usr/bin/env bash
set -euo pipefail

repo_root="$(git rev-parse --show-toplevel)"
cd "$repo_root"
source build-scripts/formatter-versions.sh

run_dprint() {
    local version
    if ! version=$(dprint --version 2>&1) || [[ "$version" != "dprint $DPRINT_VERSION" ]]; then
        printf 'error: CI requires dprint %s; found: %s\n' "$DPRINT_VERSION" "$version" >&2
        return 1
    fi
    dprint "$@"
}

usage() {
    cat >&2 <<'USAGE'
usage: build-scripts/fmt.sh [--all|cpp [--all|files...]|json [--all|files...]|docs|lua]
       build-scripts/fmt.sh {--ci-plan|--ci-check} {<base-commit>|--all}
USAGE
}

mode=staged
case "${1:-}" in
    "")
        ;;
    --all)
        mode=all
        shift
        ;;
    --ci-plan|--ci-check)
        if (( $# != 2 )); then
            usage
            exit 2
        fi
        mode="$1"
        base="$2"
        shift 2
        ;;
    cpp|json|docs|lua)
        mode="$1"
        shift
        ;;
    *)
        usage
        exit 2
        ;;
esac

if (( $# > 0 )) && [[ "$mode" != cpp && "$mode" != json ]]; then
    usage
    exit 2
fi

if [[ "$mode" == cpp ]]; then
    if (( $# == 1 )) && [[ "${1:-}" == "--all" ]]; then
        shift
    fi
    build-scripts/format-cpp.sh "$@"
    exit 0
fi

if [[ "$mode" == json ]]; then
    if (( $# == 1 )) && [[ "${1:-}" == "--all" ]]; then
        shift
    fi
    build-scripts/format-json.sh "$@"
    exit 0
fi

if [[ "$mode" == docs ]]; then
    run_dprint fmt --config dprint-docs.json
    exit 0
fi

if [[ "$mode" == lua ]]; then
    run_dprint fmt
    exit 0
fi

cpp_files=()
json_files=()
format_docs=false
format_lua=false
stage_files=()

select_file() {
    local file="${1#./}"
    case "$file" in
        *.cpp|*.h|*.hpp)
            cpp_files+=( "$file" )
            ;;
        *.json)
            if [[ "$file" == data/names/* || "$file" == .vscode/* ]]; then
                return 0
            fi
            json_files+=( "$file" )
            ;;
        *.md)
            format_docs=true
            ;;
        *.lua)
            format_lua=true
            ;;
        *)
            return 0
            ;;
    esac
    if [[ "$mode" == staged ]]; then
        stage_files+=( "$file" )
    fi
}

if [[ "$mode" == --ci-* ]]; then
    all_cpp=false
    all_json=false
    if [[ "$base" == --all ]]; then
        all_cpp=true
        all_json=true
        format_docs=true
        format_lua=true
    else
        paths=$(mktemp)
        trap 'rm -f -- "$paths"' EXIT
        git diff --no-renames --name-only -z "$base" HEAD -- > "$paths"
        while IFS= read -r -d '' file; do
            case "$file" in
                .clang-format|build-scripts/format-cpp.sh)
                    all_cpp=true
                    ;;
                build-scripts/format-json.sh|scripts/format/*)
                    all_json=true
                    ;;
                dprint-docs.json)
                    format_docs=true
                    ;;
                dprint.json)
                    format_lua=true
                    ;;
                build-scripts/fmt.sh|build-scripts/formatter-versions.sh)
                    all_cpp=true
                    all_json=true
                    format_docs=true
                    format_lua=true
                    ;;
            esac
            # CI checks the same JSON tree as --all, rather than editor or tool metadata.
            if [[ -f "$file" && ! -L "$file" && ( "$file" != *.json || "$file" == data/* ) ]]; then
                select_file "$file"
            fi
        done < "$paths"
    fi

    cpp=false
    json=false
    dprint_needed=false
    if [[ "$all_cpp" == true || ${cpp_files[0]+set} ]]; then cpp=true; fi
    if [[ "$all_json" == true || ${json_files[0]+set} ]]; then json=true; fi
    if [[ "$format_docs" == true || "$format_lua" == true ]]; then dprint_needed=true; fi
    if [[ "$mode" == --ci-plan ]]; then
        printf 'json=%s\ndprint=%s\n' "$json" "$dprint_needed"
        if [[ "$all_cpp" == true ]]; then
            build-scripts/format-cpp.sh --ci-plan
        elif [[ "$cpp" == true ]]; then
            build-scripts/format-cpp.sh --ci-plan "${cpp_files[@]}"
        else
            printf 'clang_format=false\n'
        fi
        exit 0
    fi

    if [[ "$format_docs" == true ]]; then
        run_dprint check --config dprint-docs.json --allow-no-files
    fi
    if [[ "$format_lua" == true ]]; then
        run_dprint check --allow-no-files
    fi
    if [[ "$all_cpp" == true ]]; then
        build-scripts/format-cpp.sh
    elif [[ "$cpp" == true ]]; then
        build-scripts/format-cpp.sh "${cpp_files[@]}"
    fi
    if [[ "$json" == true ]]; then
        ccache --zero-stats
        if [[ "$all_json" == true ]]; then
            build-scripts/format-json.sh
        else
            build-scripts/format-json.sh "${json_files[@]}"
        fi
        ccache --show-stats
    fi
    git diff --exit-code
    exit 0
fi

if [[ "$mode" == staged ]]; then
    while IFS= read -r -d '' file; do
        select_file "$file"
    done < <(git diff --cached --name-only --diff-filter=ACMR -z)
fi

if [[ "$mode" == all ]]; then
    run_dprint fmt --config dprint-docs.json
    run_dprint fmt
    build-scripts/format-cpp.sh
    build-scripts/format-json.sh
else
    for file in "${stage_files[@]+"${stage_files[@]}"}"; do
        if ! git --literal-pathspecs diff --quiet -- "$file"; then
            printf 'error: cannot format staged file with unstaged changes: %s\n' "$file" >&2
            exit 1
        fi
    done
    if "$format_docs"; then
        run_dprint fmt --config dprint-docs.json --staged --allow-no-files
    fi
    if "$format_lua"; then
        run_dprint fmt --staged --allow-no-files
    fi
    if [[ ${cpp_files[0]+set} ]]; then
        build-scripts/format-cpp.sh "${cpp_files[@]}"
    fi
    if [[ ${json_files[0]+set} ]]; then
        build-scripts/format-json.sh "${json_files[@]}"
    fi
    if [[ ${stage_files[0]+set} ]]; then
        git --literal-pathspecs add -- "${stage_files[@]}"
    fi
fi
