"""Content receipts for Cataclysm's development build artifacts."""

import argparse
from datetime import datetime, timezone
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
VERSION = 1
LAYOUT = "build-data/web/assets.json"
DATA_PACKAGE = ("web/cataclysm-data.data", "web/cataclysm-data.js")
GRAPHICS_PACKAGE = ("web/cataclysm-graphics.data", "web/cataclysm-graphics.js")
FILES = {
    "native_inspector": ("tests/cata_inspect",),
    "wasm_engine": ("web/cataclysm-tiles.wasm",),
    "game_data": DATA_PACKAGE,
    "visual_assets": DATA_PACKAGE + GRAPHICS_PACKAGE,
    "browser_player": ("web/cataclysm-tiles.html", "web/cataclysm-tiles.js", "web/dusk.js"),
}
NINJA_OUTPUT = {
    "native_inspector": "tests/cata_inspect",
    "wasm_engine": "web/cataclysm-tiles.html",
    "game_data": DATA_PACKAGE[0],
    "visual_assets": GRAPHICS_PACKAGE[0],
    "browser_player": "web/cataclysm-tiles.html",
}
LABELS = {
    "native_inspector": "Native inspector",
    "wasm_engine": "WASM engine",
    "game_data": "Game data",
    "visual_assets": "Visual assets",
    "browser_player": "Browser player",
    "browser_harness": "Browser harness",
}
ACTIONS = {
    "native_inspector": "Build the native inspector (run ./game-inspect without --no-build).",
    "wasm_engine": "Build the browser player with ./play.",
    "game_data": "Refresh cataclysm-data with the documented asset refresh target.",
    "visual_assets": "Refresh cataclysm-data and cataclysm-graphics with the documented asset refresh targets.",
    "browser_player": "Build the browser player with ./play.",
    "browser_harness": "Restore the browser tooling files.",
}
ENGINE_CONFIG = (
    "CMakeLists.txt", "CMakePresets.json", "CMakeUserPresets.json", "docker/Dockerfile",
    "VERSION.txt",
)
ASSET_CONFIG = (LAYOUT, "docker/Dockerfile", "build-scripts/Emscripten.cmake",
                "build-scripts/package-release-assets.py")
HARNESS_REQUIRED = (
    "browser", "scripts/browser-client.mjs", "scripts/browser-harness.mjs",
    "scripts/browser-artifacts.mjs", "scripts/artifact_identity.py",
    "build-scripts/run-docker.sh", "docker/Dockerfile",
)
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hh", ".hpp", ".inc", ".inl", ".cmake", ".in", ".rc"}


def tree(root, relative):
    for directory, directories, files in os.walk(root / relative):
        directories[:] = [name for name in directories if not name.startswith(".")]
        for name in files:
            if not name.startswith(".") and (Path(directory) / name).is_file():
                yield (Path(directory) / name).relative_to(root).as_posix()


def asset_inputs(root):
    layout = json.loads((root / LAYOUT).read_text(encoding="utf-8"))
    groups = {"game_data": set(ASSET_CONFIG), "visual_assets": set(ASSET_CONFIG)}
    visual = tuple(layout["visual_roots"])
    for mapping in (*layout["mounts"]["data"], *layout["mounts"]["graphics"]):
        source, _ = mapping.split("@", 1)
        for name in tree(root, source):
            if name.endswith(".md"):
                continue
            kind = "visual_assets" if any(name == p or name.startswith(p + "/") for p in visual) else "game_data"
            groups[kind].add(name)
    return groups


def component_inputs(root, selected):
    result = {}
    if selected & {"native_inspector", "wasm_engine"}:
        sources = {
            name for name in tree(root, "src")
            if Path(name).suffix in SOURCE_SUFFIXES or name.endswith("/CMakeLists.txt")
        }
        common = sources | set(ENGINE_CONFIG) | {
            name for name in tree(root, "CMakeModules") if name.endswith((".cmake", ".cmake.in"))
        }
        if "native_inspector" in selected:
            native = common - {
                "src/main.cpp", "src/messages.cpp", "src/platform/browser_gameplay.cpp",
            }
            result["native_inspector"] = native | {
                "tests/CMakeLists.txt", "tests/fake_messages.cpp",
            } | {
                name for name in tree(root, "tests/tools") if Path(name).suffix in SOURCE_SUFFIXES
            }
        if "wasm_engine" in selected:
            result["wasm_engine"] = common | {"build-scripts/Emscripten.cmake"}
    if selected & {"game_data", "visual_assets"}:
        result.update(asset_inputs(root))
    if "browser_player" in selected:
        result["browser_player"] = {"build-data/web/shell.html", "build-data/web/storage.js", "build-data/web/dusk.js"}
    if "browser_harness" in selected:
        result["browser_harness"] = set(HARNESS_REQUIRED) | {
            name for name in tree(root, "scripts")
            if fnmatch.fnmatchcase(name, "scripts/browser-*.mjs")
        } | {name for name in tree(root, "tests/browser/scenarios") if name.endswith(".lua")}
    return {name: result[name] for name in selected}


def file_hash(path):
    with path.open("rb") as stream:
        before = os.fstat(stream.fileno())
        digest = hashlib.sha256()
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
        after = path.stat()
        if stat_key(before) != stat_key(after):
            raise OSError(f"{path} changed while being read")
        return digest.hexdigest()


def stat_key(info):
    return info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns


def digest_mapping(mapping):
    return hashlib.sha256(json.dumps(mapping, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def fingerprints(root, selected):
    memo = {}

    def digest(name):
        if name not in memo:
            try:
                memo[name] = file_hash(root / name)
            except FileNotFoundError:
                memo[name] = None
        return memo[name]

    return {
        component: digest_mapping({name: digest(name) for name in sorted(paths)})
        for component, paths in component_inputs(root, set(selected)).items()
    }


def revision(root):
    try:
        return subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=root, stderr=subprocess.DEVNULL, text=True
        ).strip()
    except (OSError, subprocess.CalledProcessError):
        return None


def build_context(directory):
    cache = directory / "CMakeCache.txt"
    if not cache.is_file():
        return None
    config = {}
    toolchain = {}
    for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
        match = re.fullmatch(r"([A-Z][A-Z_0-9]*):[^=]+=(.*)", line)
        if not match:
            continue
        key, value = match.groups()
        if key in {"CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER", "CMAKE_TOOLCHAIN_FILE",
                   "CMAKE_GENERATOR", "CMAKE_COMMAND"}:
            toolchain[key] = value
        elif (key in {"TILES", "SOUND", "BACKTRACE", "LIBBACKTRACE", "DYNAMIC_LINKING",
                      "DYNAMIC_ATLAS", "BUILD_SDL3", "LINKER", "CATA_SDL", "CATA_GPU_VERIFY",
                      "CATA_DEVELOPMENT_BUILD", "CATA_TESTS_ONLY", "CATA_USE_PCH", "CMAKE_BUILD_TYPE"}
              or key.startswith(("CATA_DEV_", "CMAKE_C_FLAGS", "CMAKE_CXX_FLAGS", "CMAKE_EXE_LINKER_FLAGS"))):
            config[key] = value
    for file in sorted((directory / "CMakeFiles").glob("*/CMake*Compiler.cmake"), key=lambda p: p.stat().st_mtime_ns):
        for key, value in re.findall(
            r'set\((CMAKE_(?:C|CXX)_COMPILER_(?:ID|VERSION|TARGET)) "([^"]*)"\)', file.read_text()
        ):
            toolchain[key] = value
    return {"configuration": config, "toolchain": toolchain}


def receipt_path(directory, component):
    return directory / ".artifact-identity" / f"{component}.json"


def for_preset(preset):
    if preset == "linux-tests":
        return ("native_inspector",)
    if preset in {"wasm-tiles", "wasm-release", "wasm-ci", "wasm-pthreads"}:
        return ("wasm_engine", "game_data", "visual_assets", "browser_player")
    return ()


def file_signatures(directory, selected):
    def identity(name):
        try:
            return stat_key((directory / name).stat())
        except FileNotFoundError:
            return None

    return {name: identity(name) for component in selected for name in FILES[component]}


def artifact_files(directory, component, memo):
    def digest(name):
        if name not in memo:
            path = directory / name
            if not path.is_file() or path.stat().st_size == 0:
                raise FileNotFoundError(name)
            memo[name] = file_hash(path)
        return memo[name]

    return {name: digest(name) for name in FILES[component]}


def record_build(root, directory, preset, before, previous_files, changed_outputs, git_revision):
    candidates = [
        component for component in before
        if NINJA_OUTPUT[component] in changed_outputs
        or (component == "visual_assets" and DATA_PACKAGE[0] in changed_outputs)
    ]
    if not candidates:
        return
    after = fingerprints(root, candidates)
    current_files = file_signatures(directory, candidates)
    context = build_context(directory)
    memo = {}
    for component in candidates:
        if (not context or before[component] != after[component]
                or not any(current_files[name] != previous_files[name] for name in FILES[component])):
            continue
        try:
            files = artifact_files(directory, component, memo)
        except FileNotFoundError:
            continue
        path = receipt_path(directory, component)
        path.parent.mkdir(parents=True, exist_ok=True)
        staged = path.with_suffix(".new")
        staged.write_text(json.dumps({
            "format_version": VERSION,
            "component": component,
            "preset": preset,
            **context,
            "git_revision": git_revision,
            "completed_at": datetime.now(timezone.utc).isoformat(),
            "input_fingerprint": after[component],
            "artifact_fingerprint": digest_mapping(files),
            "files": files,
        }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        staged.replace(path)


def component_status(directory, preset, component, input_fingerprint, memo):
    state = {"preset": preset, "input_fingerprint": input_fingerprint}
    try:
        files = artifact_files(directory, component, memo)
    except FileNotFoundError:
        return {**state, "status": "MISSING", "reason": "required output not found or empty"}
    except OSError as error:
        return {**state, "status": "UNKNOWN", "reason": str(error)}
    artifact = digest_mapping(files)
    state.update(artifact_fingerprint=artifact, files=files)
    try:
        record = json.loads(receipt_path(directory, component).read_text(encoding="utf-8"))
        if (not isinstance(record, dict) or record.get("format_version") != VERSION
                or record.get("component") != component or record.get("preset") != preset
                or record.get("files") != files or record.get("artifact_fingerprint") != artifact
                or not all(key in record for key in ("input_fingerprint", "configuration", "toolchain",
                                                     "completed_at", "git_revision"))):
            raise ValueError("receipt does not identify these outputs")
    except (OSError, ValueError) as error:
        return {**state, "status": "UNKNOWN", "reason": f"missing or invalid build receipt: {error}"}
    state["manifest"] = record
    if input_fingerprint is None:
        return {**state, "status": "UNKNOWN", "reason": "could not fingerprint current inputs"}
    if record["input_fingerprint"] != input_fingerprint:
        return {**state, "status": "STALE", "reason": "relevant inputs have changed"}
    if component not in {"game_data", "visual_assets"}:
        try:
            context = build_context(directory)
        except OSError:
            return {**state, "status": "UNKNOWN", "reason": "could not read build configuration"}
        if context and any(record[key] != value for key, value in context.items()):
            return {**state, "status": "STALE", "reason": "build configuration or toolchain has changed"}
    return {**state, "status": "CURRENT"}


def status(root, build_root, wasm_preset="wasm-tiles", selected=LABELS):
    result = {}
    try:
        inputs = fingerprints(root, selected)
    except (OSError, ValueError, KeyError):
        inputs = {}
        for name in selected:
            try:
                inputs.update(fingerprints(root, (name,)))
            except (OSError, ValueError, KeyError):
                pass
    memo = {}
    for component in selected:
        fingerprint = inputs.get(component)
        if component == "browser_harness":
            if not all((root / name).is_file() for name in HARNESS_REQUIRED):
                result[component] = {"status": "MISSING", "reason": "browser tooling file not found"}
            else:
                result[component] = {
                    "status": "CURRENT" if fingerprint else "UNKNOWN",
                    "input_fingerprint": fingerprint,
                    "artifact_fingerprint": fingerprint,
                }
            continue
        preset = "linux-tests" if component == "native_inspector" else wasm_preset
        result[component] = component_status(build_root / preset, preset, component, fingerprint, memo)
    return result


def remediation(components, active=None):
    pending = {name for name, report in components.items() if report["status"] != "CURRENT"}
    if components["browser_harness"]["status"] == "STALE":
        pending.discard("browser_harness")
    actions = []
    if pending & {"wasm_engine", "browser_player"}:
        pending -= {"wasm_engine", "browser_player", "game_data", "visual_assets"}
        actions.append(ACTIONS["wasm_engine"])
    actions.extend(dict.fromkeys(ACTIONS[name] for name in LABELS if name in pending))
    if active is not None:
        matches = active.get("matches", {})
        if matches.get("browser_harness") is not True:
            actions.append("Restart the browser session to load the current harness and player.")
        elif any(matches.get(name) is not True for name in FILES if name != "native_inspector"):
            actions.append("Reload the browser player after saving, or restart the session.")
        elif any(components[name]["status"] != "CURRENT" for name in FILES if name not in {"native_inspector"}):
            actions.append("Reload the browser player after rebuilding or refreshing assets.")
    return actions


def active_browser(root):
    try:
        result = subprocess.run(
            [str(root / "browser"), "status", "--json"], cwd=root,
            capture_output=True, text=True, timeout=20,
        )
        if result.returncode == 0:
            payload = json.loads(result.stdout)
            if payload.get("session") not in (None, "stopped"):
                return payload.get("artifactIdentity", {})
    except (OSError, ValueError, subprocess.TimeoutExpired):
        pass
    return None


def compare_loaded(components, active):
    matches = {}
    for name in LABELS.keys() - {"native_inspector"}:
        disk = components[name]
        loaded = active.get("loaded", {}).get(name, {})
        if name == "browser_harness":
            expected = disk.get("artifact_fingerprint")
            observed = loaded.get("artifact_fingerprint")
        else:
            expected = disk.get("files")
            observed = loaded.get("files")
        matches[name] = expected == observed if expected and observed else None
    return {**active, "matches": matches}


def main(argv=None):
    parser = argparse.ArgumentParser(description="Check development artifact identity without building.")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--build-root", type=Path, help="inspect a specific build directory")
    parser.add_argument("--preset", choices=("wasm-tiles", "wasm-release", "wasm-ci", "wasm-pthreads"),
                        default="wasm-tiles")
    parser.add_argument("--disk-only", action="store_true", help="skip the active browser")
    args = parser.parse_args(argv)
    storage = os.environ.get("CATA_DOCKER_STORAGE", "volume")
    if args.build_root is not None or storage == "bind":
        build_root = args.build_root or ROOT / "out/docker-build"
        components = status(ROOT, build_root, args.preset)
    elif storage == "volume":
        result = subprocess.run(
            ["bash", "build-scripts/run-docker.sh", "--artifact-status", args.preset],
            cwd=ROOT, capture_output=True, text=True,
        )
        if result.returncode == 0:
            components = json.loads(result.stdout)["components"]
        else:
            components = status(ROOT, ROOT / "out/build", args.preset, ("browser_harness",))
            for name in FILES:
                components[name] = {"status": "UNKNOWN", "reason": "Docker build volume unavailable"}
            if result.stderr.strip():
                print(result.stderr.strip(), file=sys.stderr)
    else:
        parser.error(f"unknown CATA_DOCKER_STORAGE: {storage}")
    active = active_browser(ROOT) if not args.disk_only and args.preset == "wasm-tiles" else None
    if active is not None:
        active = compare_loaded(components, active)
        if active["matches"]["browser_harness"] is False:
            components["browser_harness"].update(status="STALE", reason="active session uses an older harness")
    actions = remediation(components, active)
    if args.json:
        print(json.dumps({"format_version": VERSION, "components": components,
                          "active_browser": active, "actions": actions}, sort_keys=True))
    else:
        print("Development artifacts\n")
        for name, label in LABELS.items():
            current = components[name]
            suffix = f" ({current['reason']})" if "reason" in current else ""
            print(f"{label:<18} {current['status']}{suffix}")
        if active is not None:
            print("\nActive browser")
            for name in ("wasm_engine", "game_data", "visual_assets", "browser_player", "browser_harness"):
                match = active.get("matches", {}).get(name)
                verdict = {True: "yes", False: "no", None: "unknown"}[match]
                print(f"  {LABELS[name]} matches disk: {verdict}")
        if actions:
            print("\nRequired action:")
            for action in actions:
                print(f"  {action}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
