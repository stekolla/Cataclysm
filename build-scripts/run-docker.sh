#!/usr/bin/env bash
set -euo pipefail

started=$(date +%s)

cata_repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
cd "${cata_repo_root}"

browser_session=
if [[ "${1:-}" == "--browser-session" ]]; then
    browser_session="${2:-}"
    if [[ ! "$browser_session" =~ ^cataclysm-browser-[a-f0-9]{40}$ || $# != 2 ]]; then
        printf 'error: expected --browser-session with a checkout-specific container name.\n' >&2
        exit 2
    fi
    shift 2
    if [[ -n "${CATA_BROWSER_DRAFT:-}" ]]; then
        if [[ ! "$CATA_BROWSER_DRAFT" =~ ^out/location-validation/[a-zA-Z0-9_-]+$ ||
              ! -d "$CATA_BROWSER_DRAFT/data" ]]; then
            printf 'error: expected a staged location data directory.\n' >&2
            exit 2
        fi
        # Package the isolated data tree in this disposable container only.
        set -- bash -ec '
            mkdir /tmp/candidate
            cd /tmp/candidate
            python3 /emsdk/upstream/emscripten/tools/file_packager.py cataclysm-data.data \
                --preload "/workspace/$1/data@/data" --js-output=cataclysm-data.js \
                --no-node --exclude "*.md" "*/.*"
            cd /workspace
            exec node scripts/browser-harness.mjs --candidate
        ' _ "$CATA_BROWSER_DRAFT"
    else
        set -- node scripts/browser-harness.mjs
    fi
fi

storage="${CATA_DOCKER_STORAGE:-volume}"
case "$storage" in
    bind|volume) ;;
    *) printf 'error: CATA_DOCKER_STORAGE must be bind or volume, got: %s\n' "$storage" >&2; exit 1 ;;
esac

migrate=0
if [[ "${1:-}" == "--migrate-storage" ]]; then
    if (( $# != 1 )); then
        printf 'usage: bash build-scripts/run-docker.sh --migrate-storage\n' >&2
        exit 1
    fi
    migrate=1
    storage=volume
    running_containers="$(docker ps -q)"
    if [[ -n "$running_containers" ]]; then
        printf 'error: stop running Docker containers before migrating build storage.\n' >&2
        exit 1
    fi
elif [[ "$storage" == volume && -n "${CATA_DOCKER_CACHE_DIR:-}" ]]; then
    printf 'error: CATA_DOCKER_CACHE_DIR applies to bind mode or as a migration source, not volume mode.\n' >&2
    exit 1
fi

cache_root="${CATA_DOCKER_CACHE_DIR:-${cata_repo_root}/out/docker-cache}"
if [[ "$cache_root" != /* ]]; then
    cache_root="${cata_repo_root}/${cache_root}"
fi
emscripten_cache="${cache_root}/emscripten"
build_root="${cata_repo_root}/out/docker-build"
if (( migrate )) && [[ ! -d "$cache_root" ]]; then
    printf 'error: no existing cache directory to migrate: %s\n' "$cache_root" >&2
    exit 1
fi

export CATA_UID="$(id -u)"
export CATA_GID="$(id -g)"

sdk_version=6.0.8
cata_image="${CATA_DOCKER_IMAGE:-cataclysm-build-env:emsdk-${sdk_version}-python-ccache-oxipng}"
if [[ "${1:-}" == "--artifact-status" ]]; then
    if [[ $# != 2 || "$storage" != volume ]]; then
        printf 'error: --artifact-status expects a preset and volume storage.\n' >&2
        exit 2
    fi
    checkout_id="$(printf '%s' "$cata_repo_root" | git hash-object --stdin)"
    build_volume="cataclysm-build-${checkout_id}"
    if ! docker volume inspect "$build_volume" >/dev/null 2>&1; then
        printf 'Cannot inspect build volume %s.\n' "$build_volume" >&2
        exit 1
    fi
    exec docker run --rm --pull=never --network none --entrypoint python3 \
        --user "${CATA_UID}:${CATA_GID}" --workdir /workspace \
        --volume "$cata_repo_root:/workspace:ro" \
        --mount "type=volume,src=$build_volume,dst=/workspace/out/build,readonly,volume-nocopy" \
        "$cata_image" scripts/artifact_identity.py \
        --build-root out/build --preset "$2" --disk-only --json
fi
if ! docker image inspect "${cata_image}" >/dev/null 2>&1; then
    if [[ -n "$browser_session" ]]; then
        printf 'error: Docker image %s is missing. Set up the browser build first (see build-scripts/README.md).\n' "$cata_image" >&2
        exit 1
    fi
    docker build --tag "${cata_image}" --file docker/Dockerfile docker/
fi

if [[ "$storage" == bind ]]; then
    mkdir -p "$build_root" "$emscripten_cache"
    if [[ ! -w "$emscripten_cache" ]]; then
        printf 'error: Emscripten cache is not writable: %s\n' "$emscripten_cache" >&2
        printf 'Check directory ownership and permissions.\n' >&2
        exit 1
    fi
    storage_mounts=(
        --volume "$build_root:/workspace/out/build"
        --volume "$cache_root:/tmp/cata-cache"
        --volume "$emscripten_cache:/emsdk/upstream/emscripten/cache"
    )
else
    checkout_id="$(printf '%s' "$cata_repo_root" | git hash-object --stdin)"
    build_volume="cataclysm-build-${checkout_id}"
    cache_volume=cataclysm-ccache
    sdk_volume="cataclysm-emscripten-${sdk_version}"
    if (( migrate )) || ! docker volume inspect "$build_volume" "$cache_volume" "$sdk_volume" >/dev/null 2>&1; then
        helper_args=(
            run --rm --entrypoint bash --user 0:0
            --volume "$cata_repo_root:/workspace:ro"
            --mount "type=volume,src=$build_volume,dst=/storage/build,volume-nocopy"
            --mount "type=volume,src=$cache_volume,dst=/storage/cache,volume-nocopy"
            --mount "type=volume,src=$sdk_volume,dst=/storage/sdk,volume-nocopy"
        )
        if (( migrate )); then
            helper_args+=(--volume "$cache_root:/source-cache:ro")
        fi
        docker "${helper_args[@]}" "$cata_image" /workspace/build-scripts/docker-storage.sh \
            "$migrate" "$CATA_UID" "$CATA_GID" "$sdk_version"
        if (( migrate )); then
            exit 0
        fi
    fi
    storage_mounts=(
        --mount "type=volume,src=$build_volume,dst=/workspace/out/build,volume-nocopy"
        --mount "type=volume,src=$cache_volume,dst=/tmp/cata-cache,volume-nocopy"
        --mount "type=volume,src=$sdk_volume,dst=/tmp/cata-cache/emscripten,volume-nocopy"
        --mount "type=volume,src=$sdk_volume,dst=/emsdk/upstream/emscripten/cache,volume-nocopy"
    )
fi

cata_docker_args=(
    run
    --init
    --user "${CATA_UID}:${CATA_GID}"
    --volume "${cata_repo_root}:/workspace"
    "${storage_mounts[@]}"
    --workdir /workspace
    --env HOME=/tmp
    # A linked worktree's .git file can point outside the container mount.
    --env "CATA_SOURCE_REVISION=$(git rev-parse --short HEAD 2>/dev/null || true)"
    --env CATA_BUILD_JOBS
    --env CATA_LINK_JOBS
    --env CCACHE_MAXSIZE=32G
    --env CHROME_BIN=/usr/local/bin/cata-chromium
    # Forward interrupts to build subprocesses as well as their parent shell.
    --env TINI_KILL_PROCESS_GROUP=1
)

if [[ -n "$browser_session" ]]; then
    cata_docker_args+=(--detach --name "$browser_session" --network none
        --log-driver local --log-opt max-size=1m --log-opt max-file=2
        --label "cataclysm.browser.checkout=$browser_session" --env "CATA_BROWSER_STORAGE=$storage"
        --env CATA_BROWSER_PTHREADS --env CATA_BROWSER_BENCHMARK)
else
    cata_docker_args+=(--rm)
    if [[ "${CATA_DOCKER_PUBLISH:-}" == "1" ]]; then
        cata_docker_args+=(--publish 8000:8000)
    fi

    if [[ "${CATA_DOCKER_INTERACTIVE:-}" == "1" ]]; then
        cata_docker_args+=(--interactive --tty)
    elif [[ "${CATA_DOCKER_STDIN:-}" == "1" ]]; then
        cata_docker_args+=(--interactive)
    fi
fi

# The SDK entrypoint clears EM_CACHE when it activates Emscripten.
exec docker "${cata_docker_args[@]}" "${cata_image}" env EM_CACHE=/tmp/cata-cache/emscripten \
    bash -c '
        set -e
        printf "Docker startup: %ss\n" "$(( $(date +%s) - $1 ))" >&2
        if [[ "$2" == volume ]]; then
            if [[ "$(cat /emsdk/upstream/emscripten/emscripten-version.txt)" != "\"$3\"" ]]; then
                printf "error: volume mode requires Emscripten %s\n" "$3" >&2
                exit 1
            fi
            for path in out/build /tmp/cata-cache "$EM_CACHE"; do
                if [[ -e "$path/.cataclysm-migration-incomplete" ]]; then
                    printf "error: volume has an incomplete migration: %s\n" "$path" >&2
                    exit 1
                fi
            done
            if [[ -d out/docker-build && -n "$(find out/docker-build -mindepth 1 -maxdepth 1 -print -quit)" \
                    && -z "$(find out/build -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
                printf "error: migrate the existing build before using volume mode (run-docker.sh --migrate-storage).\n" >&2
                exit 1
            fi
            for path in out/build /tmp/cata-cache "$EM_CACHE"; do
                if [[ ! -w "$path" ]]; then
                    printf "error: volume is not writable by the build user: %s\n" "$path" >&2
                    exit 1
                fi
            done
        fi
        shift 3
        exec "$@"
    ' _ "$started" "$storage" "$sdk_version" "$@"
