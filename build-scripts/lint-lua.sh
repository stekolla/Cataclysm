#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
required='emmylua_check 0.25.1'
if ! command -v emmylua_check >/dev/null; then
    printf 'error: install %s and add it to PATH (see build-scripts/README.md).\n' "$required" >&2
    exit 1
fi
version=$(emmylua_check --version)
if [[ "$version" != "$required" ]]; then
    printf 'error: expected %s; found %s.\n' "$required" "$version" >&2
    exit 1
fi

cd "$repo_root"
exec emmylua_check . --severity error
