#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

mkdir -p out/build
host_dir="$(mktemp -d "$repo_root/out/build/docker-isolation.XXXXXX")"
docker_dir="$repo_root/out/docker-build/$(basename "$host_dir")"
container_dir="out/build/$(basename "$host_dir")"
storage="${CATA_DOCKER_STORAGE:-volume}"
docker_created=0
cleanup() {
    rm -f -- "$host_dir/result"
    rmdir -- "$host_dir"
    if (( docker_created )); then
        if [[ "$storage" == volume ]]; then
            bash build-scripts/run-docker.sh bash -ec 'rm -- "$1/result"; rmdir -- "$1"' _ "$container_dir"
        else
            rm -f -- "$docker_dir/result"
            rmdir -- "$docker_dir"
        fi
    fi
}
trap cleanup EXIT

printf 'host\n' > "$host_dir/result"
bash build-scripts/run-docker.sh bash -c '
    set -euo pipefail
    test "$(id -u)" != 0
    test "$(id -u)" = "$2"
    test "$(id -g)" = "$3"
    test "$(ccache --get-config max_size)" = "32.0 GB"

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
' _ "$container_dir" "$(id -u)" "$(id -g)"
docker_created=1

test "$(cat "$host_dir/result")" = "host"
if [[ "$storage" == volume ]]; then
    test ! -e "$docker_dir"
    result="$(bash build-scripts/run-docker.sh cat "$container_dir/result")"
    test "$result" = "container"
    echo "Volume build files persist across containers"
else
    test "$(cat "$docker_dir/result")" = "container"
fi
echo "Docker and host build directories are isolated"
echo "Emscripten cache mounts share a writable directory"
