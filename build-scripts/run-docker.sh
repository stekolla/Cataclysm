#!/usr/bin/env bash
set -euo pipefail

started=$(date +%s)

cata_repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${cata_repo_root}"

cache_root="${CATA_DOCKER_CACHE_DIR:-${cata_repo_root}/out/docker-cache}"
if [[ "$cache_root" != /* ]]; then
    cache_root="${cata_repo_root}/${cache_root}"
fi
emscripten_cache="${cache_root}/emscripten"
mkdir -p out/docker-build "${emscripten_cache}"

if [[ ! -w "${emscripten_cache}" ]]; then
    printf 'error: Emscripten cache is not writable: %s\n' "${emscripten_cache}" >&2
    printf 'Check directory ownership and permissions.\n' >&2
    exit 1
fi

export CATA_UID="$(id -u)"
export CATA_GID="$(id -g)"

cata_image="${CATA_DOCKER_IMAGE:-cataclysm-build-env:emsdk-6.0.8-python-ccache}"
if ! docker image inspect "${cata_image}" >/dev/null 2>&1; then
    docker build --tag "${cata_image}" --file docker/Dockerfile docker/
fi

cata_docker_args=(
    run
    --rm
    --init
    --user "${CATA_UID}:${CATA_GID}"
    --volume "${cata_repo_root}:/workspace"
    --volume "${cata_repo_root}/out/docker-build:/workspace/out/build"
    --volume "${cache_root}:/tmp/cata-cache"
    --volume "${emscripten_cache}:/emsdk/upstream/emscripten/cache"
    --workdir /workspace
    --env HOME=/tmp
    --env CATA_BUILD_JOBS
    --env CATA_LINK_JOBS
    --env "CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-8G}"
    --env CHROME_BIN=/usr/local/bin/cata-chromium
    # Forward interrupts to build subprocesses as well as their parent shell.
    --env TINI_KILL_PROCESS_GROUP=1
)

if [[ "${CATA_DOCKER_PUBLISH:-}" == "1" ]]; then
    cata_docker_args+=(--publish 8000:8000)
fi

if [[ "${CATA_DOCKER_INTERACTIVE:-}" == "1" ]]; then
    cata_docker_args+=(--interactive --tty)
fi

# The SDK entrypoint clears EM_CACHE when it activates Emscripten.
exec docker "${cata_docker_args[@]}" "${cata_image}" env EM_CACHE=/tmp/cata-cache/emscripten \
    bash -c '
        printf "Docker startup: %ss\n" "$(( $(date +%s) - $1 ))" >&2
        shift
        exec "$@"
    ' _ "$started" "$@"
