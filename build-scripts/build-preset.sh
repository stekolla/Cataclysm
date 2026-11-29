#!/usr/bin/env bash
set -euo pipefail

preset=$1
shift
if [[ ! -f "out/build/$preset/build.ninja" ]]; then
    SECONDS=0
    cmake --preset "$preset"
    printf 'Configure: %ss\n' "$SECONDS"
fi
log="out/build/$preset/.ninja_log"
before=$(mktemp)
trap 'rm -f "$before"' EXIT
if [[ -f "$log" ]]; then cp "$log" "$before"; fi
SECONDS=0
cmake --build --preset "$preset" "$@"
printf 'Incremental build: %ss\n' "$SECONDS"
if [[ -f "$log" ]]; then
    awk -F '\t' '
        FILENAME == ARGV[1] { existing[$0] = 1; next }
        !($0 in existing) && $4 ~ /(^|\/)(cata_test|cata_test-tiles\.html|cataclysm-tiles\.html)$/ {
            printf "Link %s: %.3fs\n", $4, ($2 - $1) / 1000
        }
    ' "$before" "$log"
fi
