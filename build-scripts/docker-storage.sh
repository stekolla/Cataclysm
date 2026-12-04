#!/usr/bin/env bash
set -euo pipefail

migrate="$1"
owner="$2:$3"
sdk_version="$4"
build_source=/workspace/out/docker-build
marker=.cataclysm-migration-incomplete

fail() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

if [[ "$(cat /emsdk/upstream/emscripten/emscripten-version.txt)" != "\"$sdk_version\"" ]]; then
    fail "volume mode requires Emscripten $sdk_version"
fi

# Exclude Docker's mount point for the shared SDK volume from the cache's contents.
shopt -s dotglob nullglob
cache_contents=()
for path in /storage/cache/*; do
    [[ "$path" == /storage/cache/emscripten && -d "$path" && ! -L "$path" \
        && -z "$(find "$path" -mindepth 1 -maxdepth 1 -print -quit)" ]] && continue
    cache_contents+=("$path")
done
build_contents=(/storage/build/*)
sdk_contents=(/storage/sdk/*)
for path in /storage/{build,cache,sdk}; do
    [[ ! -e "$path/$marker" ]] || fail "previous migration did not complete: $path"
done

if (( migrate )); then
    [[ -d "$build_source" && -n "$(find "$build_source" -mindepth 1 -maxdepth 1 -print -quit)" ]] \
        || fail "no existing build data in $build_source"
    (( ${#build_contents[@]} == 0 )) || fail "the build volume is populated; refusing to overwrite it"
    sources=("$build_source")
    cache_sources=()
    if (( ${#cache_contents[@]} == 0 )); then
        for path in /source-cache/*; do
            [[ "$path" == /source-cache/emscripten ]] || cache_sources+=("$path")
        done
        sources+=("${cache_sources[@]}")
    else
        printf 'Reusing the populated compiler cache volume without copying into it.\n'
    fi
    if (( ${#sdk_contents[@]} == 0 )) && [[ -d /source-cache/emscripten ]]; then
        sources+=(/source-cache/emscripten)
        copy_sdk=1
    else
        copy_sdk=0
        if (( ${#sdk_contents[@]} != 0 )); then
            printf 'Reusing the populated Emscripten cache volume without copying into it.\n'
        fi
    fi

    data_total=$(du -skc --apparent-size --count-links -- "${sources[@]}" | tail -n 1)
    inode_total=$(du -sc --inodes --count-links -- "${sources[@]}" | tail -n 1)
    read -r data_kib _ <<< "$data_total"
    read -r inodes _ <<< "$inode_total"
    # Budget up to one extra block per entry for rounding and leave working space.
    estimate_kib=$((data_kib + 4 * inodes))
    available_kib=$(df -k --output=avail /storage/build | tail -n 1)
    available_inodes=$(df --output=iavail /storage/build | tail -n 1)
    printf 'Migration estimate: %s MiB to copy; %s MiB free in Docker (1024 MiB reserved).\n' \
        "$(((estimate_kib + 1023) / 1024))" "$((available_kib / 1024))"
    (( available_kib >= estimate_kib + 1024 * 1024 && available_inodes > inodes )) \
        || fail "not enough free Docker volume storage; no files copied"
fi

if (( ${#build_contents[@]} == 0 )); then chown "$owner" /storage/build; fi
if (( ${#cache_contents[@]} == 0 )); then chown "$owner" /storage/cache; fi
if (( ${#sdk_contents[@]} == 0 )); then chown "$owner" /storage/sdk; fi
mkdir -p /storage/cache/emscripten

if (( migrate )); then
    as_builder=(setpriv --reuid "$2" --regid "$3" --clear-groups)
    for path in /storage/{build,cache,sdk}; do
        "${as_builder[@]}" test -w "$path" || fail "the build user cannot write $path"
    done
    touch "/storage/build/$marker"
    if (( ${#cache_sources[@]} != 0 )); then touch "/storage/cache/$marker"; fi
    if (( copy_sdk )); then touch "/storage/sdk/$marker"; fi
    "${as_builder[@]}" cp -aT --no-preserve=ownership -- "$build_source" /storage/build
    if (( ${#cache_sources[@]} != 0 )); then
        "${as_builder[@]}" cp -a --no-preserve=ownership -- "${cache_sources[@]}" /storage/cache/
    fi
    if (( copy_sdk )); then
        "${as_builder[@]}" cp -aT --no-preserve=ownership -- /source-cache/emscripten /storage/sdk
    fi
    if (( copy_sdk )); then rm -- "/storage/sdk/$marker"; fi
    if (( ${#cache_sources[@]} != 0 )); then rm -- "/storage/cache/$marker"; fi
    rm -- "/storage/build/$marker"
    printf 'Migration complete. The original bind-mounted data was not changed.\n'
fi
