#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

mkdir -p out/build out/docker-build
host_dir="$(mktemp -d "$repo_root/out/build/docker-isolation.XXXXXX")"
docker_dir="$repo_root/out/docker-build/$(basename "$host_dir")"
docker_created=0
cleanup() {
    rm -f -- "$host_dir/result"
    rmdir -- "$host_dir"
    if (( docker_created )); then
        rm -f -- "$docker_dir/result"
        rmdir -- "$docker_dir"
    fi
}
trap cleanup EXIT

printf 'host\n' > "$host_dir/result"
bash build-scripts/run-docker.sh bash -c '
    set -euo pipefail
    test "$(id -u)" != 0
    test "$(id -u)" = "$2"
    test "$(id -g)" = "$3"

    sdk_cache=/emsdk/upstream/emscripten/cache
    test -w "$sdk_cache"
    test -w "$EM_CACHE"
    sentinel="$(mktemp "$EM_CACHE/.cata-write-test.XXXXXX")"
    trap '\''rm -f -- "$sentinel"'\'' EXIT
    printf "cache probe\n" > "$sentinel"
    test "$(cat "$sdk_cache/${sentinel##*/}")" = "cache probe"
    rm -- "$sentinel"
    test ! -e "$sdk_cache/${sentinel##*/}"

    mkdir "$1"
    trap '\''rm -f -- "$1/result"; rmdir -- "$1"'\'' ERR
    printf "container\n" > "$1/result"
' _ "out/build/$(basename "$host_dir")" "$(id -u)" "$(id -g)"
docker_created=1

test -d out/docker-cache/emscripten
test "$(cat "$host_dir/result")" = "host"
test "$(cat "$docker_dir/result")" = "container"
echo "Docker and host build directories are isolated"
echo "Emscripten cache mounts share a writable directory"
