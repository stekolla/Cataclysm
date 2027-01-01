"""Command line interface for the standalone Cataclysm: Fault Lines map editor."""

import argparse
import asyncio
import base64
import json
import os
import socket
import subprocess
import sys
import threading
import time
from contextlib import contextmanager, nullcontext
from dataclasses import dataclass
from pathlib import Path
from tempfile import TemporaryDirectory
from urllib.parse import urlsplit

DEFAULT_ROOT = Path(__file__).resolve().parents[3]
FRONTEND = Path(__file__).resolve().parents[1] / "frontend"
HOST = "127.0.0.1"
PNG_HEADER = b"\x89PNG\r\n\x1a\n"
RENDER_SCRIPT = """
const { chromium } = require('@playwright/test');
const [url, key] = process.argv.slice(1);
(async () => {
    const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN || undefined });
    try {
        const page = await browser.newPage();
        await page.goto(url);
        await page.waitForFunction(() => typeof window.renderMapPNG === 'function');
        const data = await page.evaluate(key => window.renderMapPNG(key), key);
        process.stdout.write(data);
    } finally {
        await browser.close();
    }
})().catch(error => {
    console.error(error.message);
    process.exitCode = 1;
});
"""


def _parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=DEFAULT_ROOT, help="repository root")
    parser.add_argument("--port", type=int, default=8765, help="browser server port")
    commands = parser.add_subparsers(dest="command")

    def command(name, help, map_id=False):
        sub = commands.add_parser(name, help=help)
        sub.add_argument("--root", type=Path, default=argparse.SUPPRESS, help=argparse.SUPPRESS)
        if map_id:
            sub.add_argument("--id", required=True, help="map key or unique mapgen ID")
        return sub

    command("setup-search", "download the required local search model")
    world = command("world", "discover native network and mutable world plans")
    world.add_argument("--search", default="", help="filter by site name or purpose")
    serve = command("serve", "start the browser editor on loopback (default)")
    serve.add_argument("--port", type=int, default=argparse.SUPPRESS)
    maps = command("list", "list indexed mapgen definitions")
    maps.add_argument("--search", default="")
    maps.add_argument("--limit", type=int, default=100)
    command("inspect", "inspect a normalized map document", map_id=True)
    preview = command("preview", "generate a saved OMT or nested definition without a game", map_id=True)
    preview.add_argument("--seed", type=int, default=1)
    preview.add_argument("--rotation", type=int, choices=(0, 90, 180, 270), default=0)
    preview.add_argument("--trace", action="store_true")
    preview.add_argument("--neighbors", type=json.loads, default={}, help="external direction to OMT ID as JSON")
    preview.add_argument("--parameters", type=json.loads, default={}, help="special parameter values as JSON strings")
    render = command("render", "render an existing map with the browser renderer", map_id=True)
    render.add_argument("--output", type=Path, required=True)
    command("validate", "validate an existing map document", map_id=True)
    tiles = command("search-tiles", "search terrain and furniture")
    tiles.add_argument("--query", required=True)
    tiles.add_argument("--layer", choices=["terrain", "furniture"], default="")
    tiles.add_argument("--limit", type=int, default=100)
    apply = command("apply", "validate structured map changes (dry run unless --write)", map_id=True)
    apply.add_argument("--operations", type=Path, required=True)
    apply.add_argument("--write", action="store_true", help="persist the validated changes")
    architecture = command("architecture", "preview and compile an explicit location construction plan")
    architecture.add_argument("--id", required=True, help="unused location ID for the temporary definition")
    architecture.add_argument("--plan", type=Path, required=True, help="plan or previous architecture draft JSON")
    encounters = architecture.add_mutually_exclusive_group()
    encounters.add_argument("--location-only", dest="include_encounters", action="store_false",
                            help="check and compile the physical design without additional encounters")
    encounters.add_argument("--with-encounters", dest="include_encounters", action="store_true",
                            help="apply the fixed plan's optional encounter rules")
    architecture.set_defaults(include_encounters=None)
    architecture.add_argument("--draft", action="store_true", help="allow missing activities, roles, stock and rewards")
    architecture.add_argument("--auto-stock", nargs="?", const="", metavar="ROOM",
                              help="suggest stock for the whole plan or one named space")
    architecture.add_argument("--baseline", type=Path, help="approved architecture draft JSON (requires --scope)")
    architecture.add_argument("--scope", type=Path, help="editable regions and protected cells JSON (requires --baseline)")
    architecture.add_argument("--mapgen-output", type=Path, help="write the native definitions outside game data")
    architecture.add_argument("--preview-seed", type=int, help="include scratch engine previews of the compiled OMTs")
    architecture.add_argument("--validate-native", action="store_true", help="generate in isolated game data")
    architecture.add_argument("--world-seed", type=int, action="append",
                              help="world plan terrain seed, repeat for more samples")
    architecture.add_argument("--find-natural", action="store_true", help="also check natural placement in a bounded search")
    architecture.add_argument("--generated-map", type=Path, help="write the --preview-seed or --validate-native capture")
    production = command("production", "prepare, validate or apply a fixed-location production diff")
    operations = production.add_subparsers(dest="operation", required=True)
    prepare = operations.add_parser("prepare", help="prepare a production artifact without editing game data")
    prepare.add_argument("--draft", type=Path, required=True, help="architecture native JSON or designer export ZIP")
    prepare.add_argument("--config", type=Path, required=True, help="production identity, mode and placement JSON")
    prepare.add_argument("--patch", type=Path, help="write a unified review diff outside game data")
    validate = operations.add_parser("validate", help="validate the prepared changes in isolated game data")
    validate.add_argument("--prepared", type=Path, required=True)
    validate.add_argument("--find-natural", action="store_true", help="also check bounded natural placement")
    apply_production = operations.add_parser("apply", help="write exactly the separately validated production diff")
    apply_production.add_argument("--prepared", type=Path, required=True)
    for operation in (validate, apply_production):
        operation.add_argument("--evidence", type=Path, help="gameplay evidence JSON for this fingerprint")
    for operation in (prepare, validate):
        operation.add_argument("--output", type=Path, required=True, help="production artifact outside game data")
    from .playcheck import add_command

    add_command(command)
    from .design_batch import add_command as add_design_batch

    add_design_batch(command)
    return parser


@contextmanager
def _render_server(root):
    import uvicorn

    from .app import create_app

    app = create_app(root)
    config = uvicorn.Config(app, host=HOST, port=0, log_level="warning")
    server = uvicorn.Server(config)
    with socket.socket() as sock:
        sock.bind((HOST, 0))
        port = sock.getsockname()[1]
        worker = threading.Thread(target=server.run, kwargs={"sockets": [sock]}, daemon=True)
        worker.start()
        try:
            deadline = time.monotonic() + 15
            while not server.started:
                if not worker.is_alive() or time.monotonic() >= deadline:
                    raise RuntimeError("Could not start the local renderer server.")
                time.sleep(0.02)
            yield f"http://{HOST}:{port}/"
        finally:
            server.should_exit = True
            worker.join(timeout=5)


def _render(root, key, output):
    if not (FRONTEND / "dist/index.html").is_file():
        raise ValueError("Frontend is not built; start ./map-editor first to prepare it.")
    try:
        browser_env = dict(os.environ)
        browser_env.pop("OPENAI_API_KEY", None)
        with _render_server(root) as url:
            result = subprocess.run(
                ["node", "-e", RENDER_SCRIPT, "--", url, key],
                cwd=FRONTEND,
                env=browser_env,
                capture_output=True,
                check=True,
                text=True,
                timeout=90,
            )
    except FileNotFoundError as exc:
        raise RuntimeError("CLI rendering requires Node.js and Playwright Chromium.") from exc
    except subprocess.CalledProcessError as exc:
        raise RuntimeError(
            f"Browser rendering failed: {exc.stderr.strip()}\n"
            "If Chromium is missing, set CHROME_BIN to an installed executable or run "
            "`npx playwright install chromium` in utilities/map-editor/frontend."
        ) from exc
    except subprocess.TimeoutExpired as exc:
        raise RuntimeError("Browser rendering timed out.") from exc
    prefix = "data:image/png;base64,"
    if not result.stdout.startswith(prefix):
        raise RuntimeError("The browser renderer did not return PNG data.")
    png = base64.b64decode(result.stdout[len(prefix) :], validate=True)
    if not png.startswith(PNG_HEADER):
        raise RuntimeError("The browser renderer returned invalid PNG data.")
    output.write_bytes(png)
    return {"output": str(output)}


@dataclass
class FloorImage:
    z: int
    bounds: tuple[int, int, int, int]
    source: str
    png: bytes


def render_floor_images(root, source, bounds, *, port=None, origin=(0, 0, 0), crop=None, remaining=None, overlays=()):
    """Render construction floor previews or a native capture with the existing viewer and tileset."""
    from .design import OMT_SIZE, SpatialError

    if not (FRONTEND / "dist/generated.html").is_file():
        raise SpatialError("rendering", "The map editor frontend is missing. Build it before resuming visual review.")
    native = isinstance(source, Path)
    kind = "generated" if native else "constructed"
    ox, oy, oz = origin
    browser = nullcontext(f"http://{HOST}:{port}/") if port is not None else _render_server(root)
    env = dict(os.environ)
    env.pop("OPENAI_API_KEY", None)
    try:
        with TemporaryDirectory() as temporary:
            output = Path(temporary)
            if native:
                path = source.resolve()
            else:
                path = output / "construction.json"
                path.write_text(json.dumps(source), encoding="utf-8")
            args = ["node", "render-generated.mjs", "--input", str(path)]
            if native:
                args += ["--review"]
                if overlays:
                    args += ["--overlays=" + ",".join(overlays)]
            else:
                args += ["--constructed"]
            if crop is None:
                args += ["--all-floors", "--output", str(output)]
                paths = {z: output / f"{kind}-z{z + oz}.png" for z in bounds}
            else:
                z, extent = crop
                left, top, right, bottom = bounds[z]
                x, y, x1, y1 = extent
                if not (left <= x <= x1 <= right and top <= y <= y1 <= bottom):
                    raise SpatialError("query", "The crop must be within the selected floor's bounds.")
                captured = x + ox * OMT_SIZE, y + oy * OMT_SIZE, x1 + ox * OMT_SIZE, y1 + oy * OMT_SIZE
                path = output / "crop.png"
                # Node's parseArgs treats a separate negative value as another option.
                args += [f"--floor={z + oz}", "--crop=" + ",".join(map(str, captured)), "--output", str(path)]
                paths, bounds = {z: path}, {z: extent}
            with browser as url:
                time_left = min(45, remaining()) if remaining else 45
                if time_left <= 0:
                    raise TimeoutError
                subprocess.run(
                    [*args, "--port", str(urlsplit(url).port)], cwd=FRONTEND, env=env,
                    capture_output=True, check=True, text=True, timeout=time_left,
                )
            images = []
            for z, path in sorted(paths.items()):
                png = path.read_bytes()
                if not png.startswith(PNG_HEADER) or len(png) < 24:
                    raise RuntimeError(f"The browser renderer returned invalid PNG data for floor {z}.")
                label = "Annotated generated map" if native and overlays else "native generated" if native else kind
                images.append(FloorImage(z, bounds[z], label, png))
            return images
    except FileNotFoundError as error:
        detail = "Node.js is required for visual review." if error.filename == "node" else str(error)
        raise SpatialError("rendering", detail) from error
    except subprocess.CalledProcessError as error:
        raise SpatialError("rendering", f"Browser rendering failed: {error.stderr.strip()[:1800]}") from error
    except subprocess.TimeoutExpired as error:
        if remaining and remaining() <= 0:
            raise TimeoutError from error
        raise SpatialError("rendering", "The browser renderer timed out.") from error
    except (RuntimeError, OSError) as error:
        if isinstance(error, TimeoutError):
            raise
        raise SpatialError("rendering", str(error)) from error


def _apply(repo, key, doc, path, write):
    data = json.loads(path.read_text(encoding="utf-8"))
    if isinstance(data, list):
        data = {"changes": data}
    if not isinstance(data, dict) or data.keys() - {"revision", "changes", "placement_changes"}:
        raise ValueError(
            "Operations must be a cell-change array or an object with changes and optional "
            "revision and placement_changes."
        )
    revision = data.get("revision", doc["revision"])
    changes = data.get("changes", [])
    placements = data.get("placement_changes", [])
    if (
        not isinstance(revision, str)
        or not isinstance(changes, list)
        or not isinstance(placements, list)
        or not all(isinstance(change, dict) for change in [*changes, *placements])
    ):
        raise ValueError("Expected a revision string and arrays of change objects.")
    validated = repo.validate(key, revision, changes, placements)
    if write:
        updated = repo.save(key, revision, changes, placements)
        return {"dry_run": False, "revision": updated["revision"], "warnings": validated["warnings"]}
    return {"dry_run": True, "revision": revision, "warnings": validated["warnings"]}


def _construction(repo, args):
    from pydantic import TypeAdapter

    from .construction import Construction, ConstructionScope, Plan
    from .generation_content import ContentID

    if args.generated_map and not args.validate_native and args.preview_seed is None:
        raise ValueError("--generated-map requires --preview-seed or --validate-native.")
    if (args.baseline is None) != (args.scope is None):
        raise ValueError("--baseline and --scope must be supplied together.")
    destinations = [path.resolve() for path in (args.mapgen_output, args.generated_map) if path is not None]
    if len(set(destinations)) != len(destinations):
        raise ValueError("Mapgen and generated map output paths must be different.")
    for path in destinations:
        if path.is_relative_to((repo.root / "data").resolve()):
            raise ValueError("Architecture output must stay outside game data.")
        if path.exists():
            raise FileExistsError(f"Architecture output already exists: {path}")

    content_id = TypeAdapter(ContentID).validate_python(args.id)
    source = json.loads(args.plan.read_text(encoding="utf-8"))
    if isinstance(source, dict) and source.get("kind") == "world-draft":
        source = source["plan"]
    if isinstance(source, dict) and source.get("kind") == "world-plan":
        from .world_design import WorldPlan, compile_world, validate_world

        if args.include_encounters:
            raise ValueError("World plans preserve native encounters. --with-encounters applies to fixed plans.")
        if args.baseline or args.auto_stock is not None or args.preview_seed is not None or args.draft:
            raise ValueError("World plans use native mapgen. Use --validate-native for assembled previews.")
        if (args.find_natural or args.world_seed) and not args.validate_native:
            raise ValueError("Use --validate-native with --find-natural or --world-seed.")
        seeds = args.world_seed or [12345]
        if any(not 1 <= seed <= 2147483647 for seed in seeds):
            raise ValueError("Use positive 31-bit world seeds.")
        plan = WorldPlan.model_validate(source)
        special, seams, outputs = compile_world(repo, plan, content_id)
        result = {"kind": "world-draft", "content_id": content_id, "plan": plan.model_dump(exclude_defaults=True),
                  "special": special, "seams": seams}
        if args.validate_native:
            evidence, observations, capture = validate_world(repo, content_id, special, seams, outputs, seeds,
                                                             args.find_natural, template=plan.template)
            result.update(evidence=evidence, samples=observations)
        return _write_construction(args, result, outputs, capture if args.generated_map else None)
    if args.world_seed or args.find_natural and not args.validate_native:
        raise ValueError("--world-seed requires a world-plan. --find-natural requires --validate-native.")
    if isinstance(source, dict) and source.get("kind") == "architecture-draft":
        source = source["plan"]
    elif (isinstance(source, list) and any(isinstance(entry, dict) and entry.get("type") == "mapgen"
                                          for entry in source)) or (
        isinstance(source, dict) and (source.get("type") == "mapgen" or {"format_version", "generation"} <= source.keys())
    ):
        raise ValueError("Construction authoring information is unavailable for native maps and captures. "
                         "Supply an explicit construction plan or architecture draft.")
    revision = None
    if args.baseline is not None and args.scope is not None:
        baseline = json.loads(args.baseline.read_text(encoding="utf-8"))
        if not isinstance(baseline, dict) or baseline.get("kind") != "architecture-draft" or "plan" not in baseline:
            raise ValueError("--baseline must be an approved architecture draft, not a bare plan.")
        scope = ConstructionScope.model_validate_json(args.scope.read_text(encoding="utf-8"))
        revision = Construction(repo, Plan.model_validate(baseline["plan"])), scope
    plan = Plan.model_validate(source)
    if args.include_encounters is not None:
        plan.include_encounters = args.include_encounters
    if not plan.location_function or not plan.difficulty:
        raise ValueError("A construction plan needs both location_function and difficulty.")
    report = None
    if args.auto_stock is not None:
        from .stocking import stock_plan

        stocked, report = stock_plan(repo, plan, room=args.auto_stock or None, revision=revision)
        plan = stocked.plan
    construction = Construction(repo, plan, revision=revision, final=not args.draft)
    outputs = construction.compile(content_id)
    result = {"content_id": content_id, **construction.preview()}
    if report:
        result["stock_report"] = report
    if args.preview_seed is not None:
        from .engine_preview import draft_capture, preview_draft

        result["engine_preview"] = asyncio.run(preview_draft(repo, outputs, args.preview_seed))
    if args.validate_native:
        result["evidence"], capture = construction.validate_native(content_id, outputs, find_naturally=args.find_natural)
    if args.generated_map:
        if not args.validate_native:
            capture = draft_capture(result["engine_preview"])
    return _write_construction(args, result, outputs, capture if args.generated_map else None)


def _write_construction(args, result, outputs, capture):
    if args.generated_map:
        path = args.generated_map.resolve()
        with path.open("x", encoding="utf-8") as file:
            json.dump(capture, file, ensure_ascii=False)
        result["generated_map"] = str(path)
    if args.mapgen_output:
        path = args.mapgen_output.resolve()
        (_, native), = outputs.values()
        with path.open("xb") as file:
            file.write(native)
        result["mapgen_output"] = str(path)
    return result


def _run(args):
    if args.command in (None, "serve"):
        import uvicorn

        from .app import create_app

        uvicorn.run(create_app(args.root, render_port=args.port), host=HOST, port=args.port)
        return None

    if args.command == "production":
        return _production(args)
    if args.command == "playcheck":
        from .playcheck import run

        return run(args)
    if args.command == "design-batch":
        from .design_batch import run

        return run(args)

    from .discovery import provision, require_model
    from .repository import Repository

    if args.command == "setup-search":
        provision()
        require_model(load=True)
        return None

    require_model()
    repo = Repository(args.root)
    if args.command == "world":
        from .world_design import catalog
        return catalog(repo, args.search)
    if args.command in ("list", "search-tiles") and args.limit < 1:
        raise ValueError("--limit must be positive.")
    if args.command == "list":
        return repo.maps(args.search, args.limit)
    if args.command == "search-tiles":
        return repo.tiles(args.query, args.layer, args.limit)
    if args.command == "architecture":
        return _construction(repo, args)
    key = repo.resolve(args.id)
    if args.command == "preview":
        from .engine_preview import PreviewEngine

        async def preview():
            engine = PreviewEngine(repo.root)
            try:
                return await engine.source(repo, key, seed=args.seed, rotation=args.rotation, trace=args.trace,
                                           neighbors=args.neighbors, parameters=args.parameters)
            finally:
                await engine.close()

        return asyncio.run(preview())
    if args.command == "render":
        return _render(args.root, key, args.output)
    doc = repo.document(key)
    if args.command == "inspect":
        return doc
    if args.command == "validate":
        return repo.validate(key, doc["revision"], [])
    return _apply(repo, key, doc, args.operations, args.write)


def _production(args):
    from zipfile import BadZipFile

    from . import production

    def read(path):
        return json.loads(path.read_bytes())

    def destination(path):
        path = path.resolve()
        if path.is_relative_to((args.root / "data").resolve()):
            raise ValueError("Production reports must stay outside game data.")
        if path.exists():
            raise FileExistsError(f"Production report already exists: {path}")
        return path

    if args.operation == "apply":
        return production.apply(args.root, read(args.prepared), evidence=read(args.evidence) if args.evidence else None)
    output = destination(args.output)
    if args.operation == "prepare":
        patch = destination(args.patch) if args.patch else None
        if patch == output:
            raise ValueError("Artifact and diff outputs must be different files.")
        try:
            inputs = {str(path.resolve()): production.digest(path.read_bytes()) for path in (args.draft, args.config)}
            prepared = production.prepare(args.root, production.read_draft(args.draft), read(args.config), inputs=inputs)
            if any(production.digest(Path(path).read_bytes()) != value for path, value in inputs.items()):
                raise ValueError("Production inputs changed during preparation. Retry with stable inputs.")
        except BadZipFile as error:
            raise ValueError(f"Invalid draft ZIP: {error}") from error
        if patch:
            with patch.open("x", encoding="utf-8") as file:
                file.write(production.unified_diff(prepared))
    else:
        prepared = production.validate(args.root, read(args.prepared),
                                       evidence=read(args.evidence) if args.evidence else None,
                                       find_naturally=args.find_natural)
    with output.open("x", encoding="utf-8") as file:
        json.dump(prepared, file, ensure_ascii=False, indent=2)
    return {key: prepared[key] for key in ("id", "mode", "fingerprint", "warnings", "required_checks")} | {
        "output": str(output), "files": list(prepared["files"]), "validation": prepared.get("validation"),
    }


def main(argv=None):
    args = _parser().parse_args(argv)
    try:
        result = _run(args)
    except (KeyError, ValueError, OSError, RuntimeError) as exc:
        print(f"map-editor: {exc}", file=sys.stderr)
        return 1
    if result is not None:
        print(json.dumps(result, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
