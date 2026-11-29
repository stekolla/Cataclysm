#!/usr/bin/env bash
set -euo pipefail

paths=$(mktemp)
trap 'rm -f -- "$paths"' EXIT

base=${BASE:-}
wasm=false
linux=false
mode=changed

# A shallow push checkout only needs the other endpoint of the tree diff.
if [[ "$GITHUB_EVENT_NAME" == push && -n "$base" && "$base" != 0000000000000000000000000000000000000000 ]] &&
    ! git rev-parse --quiet --verify "$base^{commit}" >/dev/null &&
    ! git fetch --no-tags --depth=1 origin "$base"; then
    echo '::warning::Could not fetch the push base.'
fi

# Pull requests build GitHub's merge commit. Compare it to the base it actually used.
if [[ "$GITHUB_EVENT_NAME" == workflow_dispatch ]]; then
    echo 'Manual dispatch: running all checks.'
    mode=all
elif { [[ "$GITHUB_EVENT_NAME" == pull_request ]] && ! base=$(git rev-parse --verify HEAD^1); } ||
    [[ -z "$base" ]] || ! git diff --no-renames --name-only -z "$base" HEAD -- > "$paths"; then
    echo '::warning::Could not compare revisions; running all checks.'
    mode=all
else
    while IFS= read -r -d '' path; do
        case "$path" in
            src/*|data/*)
                wasm=true
                linux=true
                ;;
            build-data/*|gfx/*|play)
                wasm=true
                ;;
            tests/*|test)
                linux=true
                ;;
            .github/*.md|build-scripts/*.md|build-scripts/fmt.sh|build-scripts/format-*.sh)
                ;;
            .github/actions/*|.github/workflows/*|build-scripts/*|docker/*|CMakeLists.txt|CMakePresets.json|CMakeModules/*)
                mode=all
                break
                ;;
        esac
    done < "$paths"
fi

if [[ "$mode" == all ]]; then
    wasm=true
    linux=true
    base=--all
fi

{
    printf 'base=%s\nwasm=%s\nlinux=%s\n' "$base" "$wasm" "$linux"
    bash build-scripts/fmt.sh --ci-plan "$base"
} | tee -a "$GITHUB_OUTPUT"
