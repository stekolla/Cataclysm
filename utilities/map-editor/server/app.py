"""Local HTTP interface for the map editor and its optional assistant."""

import json
import logging
import os
from contextlib import aclosing, asynccontextmanager
from pathlib import Path
from typing import Annotated, Literal

from fastapi import FastAPI, Query, Request
from fastapi.exceptions import RequestValidationError
from fastapi.responses import FileResponse, JSONResponse, Response, StreamingResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, ConfigDict, Field
from starlette.middleware.trustedhost import TrustedHostMiddleware

from . import world_design
from .development import catalog
from .discovery import DiscoveryError, require_model
from .generation import Acceptance, Generation, Manual, Resume, Revision, RoomPin, Start, StockAction, Version
from .generation import Message as DesignMessage
from .locations import location, locations, overlay
from .mapgen import MAX_CELLS
from .overmap_art import OvermapArt
from .repository import ConflictError, Repository
from .tilesets import Tilesets

DIST = Path(__file__).resolve().parents[1] / "frontend" / "dist"


class MapEdit(BaseModel):
    model_config = ConfigDict(extra="forbid", strict=True)
    key: str
    revision: str
    changes: list[dict] = Field(max_length=MAX_CELLS)
    placement_changes: list[dict] = Field(default_factory=list, max_length=2048)


class Batch(BaseModel):
    maps: list[MapEdit] = Field(min_length=1, max_length=128)


class EnginePreview(BaseModel):
    model_config = ConfigDict(extra="forbid", strict=True)
    key: str
    revision: str
    seed: int = Field(ge=1, le=2147483647)
    rotation: Literal[0, 90, 180, 270] = 0


class UpdatePreview(MapEdit):
    update: str
    origin: list[int] = Field(default_factory=lambda: [0, 0], min_length=2, max_length=2)


class NewMap(BaseModel):
    model_config = ConfigDict(extra="forbid", strict=True)
    id: str
    file: str
    kind: Literal["overmap", "nested", "update"]
    width: int
    height: int
    terrain: str
    palette: str | None = None


class AssistantMessage(BaseModel):
    role: Literal["assistant", "user"]
    content: str = Field(max_length=24000)


class AssistantRequest(MapEdit):
    selection: list[int] | None = None
    scope: Literal["read", "selection", "map"]
    messages: list[AssistantMessage] = Field(min_length=1, max_length=32)
    draft: list[dict] = Field(default_factory=list, max_length=65536)
    image: str | None = Field(default=None, max_length=4_000_000)


def create_app(root=None, *, render_port=None):
    require_model(load=True)
    repo = Repository(root)
    atlases = Tilesets(repo.root)
    overmap_art = OvermapArt(repo)
    generation = Generation(repo, render_port=render_port)
    previews = generation.room_library.engine

    @asynccontextmanager
    async def lifespan(_app):
        yield
        await generation.shutdown()

    app = FastAPI(title="Cataclysm: Fault Lines Map Editor", docs_url=None, redoc_url=None, openapi_url=None,
                  lifespan=lifespan)
    app.add_middleware(TrustedHostMiddleware, allowed_hosts=["localhost", "127.0.0.1"])

    @app.middleware("http")
    async def local_writes(request, call_next):
        if request.method not in {"GET", "HEAD", "OPTIONS"}:
            origin = request.headers.get("origin")
            if origin and origin != f"http://{request.headers.get('host')}":
                return JSONResponse({"detail": "Only the local editor can submit changes."}, status_code=403)
            if request.url.path != "/api/refresh" and request.headers.get("content-type", "").split(";")[0] != "application/json":
                return JSONResponse({"detail": "Expected application/json."}, status_code=415)
        return await call_next(request)

    @app.exception_handler(DiscoveryError)
    async def unavailable_search(_request, error):
        return JSONResponse({"detail": str(error)}, status_code=503)

    @app.exception_handler(ValueError)
    async def invalid_input(_request, error):
        return JSONResponse({"detail": str(error)}, status_code=400)

    @app.exception_handler(RequestValidationError)
    async def invalid_request(request: Request, error: RequestValidationError):
        errors = error.errors()
        logging.getLogger(__name__).warning(
            "Invalid %s %s request: %s", request.method, request.url.path,
            [(issue["loc"], issue["type"]) for issue in errors[:3]],
        )
        reasons = "; ".join(dict.fromkeys(issue["msg"] for issue in errors[:3]))
        return JSONResponse({"detail": f"Invalid editor request: {reasons}."}, status_code=422)

    @app.exception_handler(ConflictError)
    async def conflict(_request, error):
        return JSONResponse({"detail": str(error)}, status_code=409)

    @app.exception_handler(OSError)
    async def io_error(_request, error):
        return JSONResponse({"detail": f"Checkout I/O failed: {error}"}, status_code=500)

    @app.get("/api/status")
    def status():
        return {"ai": bool(os.environ.get("OPENAI_API_KEY")), "generation_planner": "semantic",
                "warnings": repo.warnings + atlases.warnings}

    @app.post("/api/refresh")
    def refresh():
        nonlocal atlases
        repo.refresh()
        atlases = Tilesets(repo.root)
        return status()

    @app.get("/api/maps")
    def maps(q: str = "", limit: Annotated[int, Query(ge=1, le=10000)] = 100):
        return repo.maps(q, limit)

    @app.get("/api/map")
    def document(key: str):
        return repo.document(key)

    @app.post("/api/preview")
    async def preview(request: EnginePreview):
        result = await previews.source(repo, **request.model_dump(), trace=True)
        # The tile inspector only uses the stack and location. Keep the full trace in the CLI.
        result["events"] = [{k: event[k] for k in ("position", "category", "mapgen")}
                            for event in result["events"] if event.get("mapgen")]
        return result

    @app.post("/api/preview/asset")
    async def preview_asset(asset: Annotated[str, Query(max_length=256)]):
        repo.tile(asset)
        return (await previews.run([{"asset": asset}]))[0]

    @app.get("/api/tiles")
    def tiles(q: str = "", layer: Literal["", "terrain", "furniture"] = "",
              limit: Annotated[int, Query(ge=1, le=10000)] = 100):
        return repo.tiles(q, layer, limit)

    @app.get("/api/tileset")
    def tileset(view: Literal["local", "overmap"] = "local"):
        return atlases.get(view)

    @app.get("/api/atlas")
    def atlas(view: Literal["local", "overmap"], file: str):
        content = atlases.atlas_content(view, file)
        if isinstance(content, bytes):
            return Response(content, media_type="image/png")
        return FileResponse(content, media_type="image/png")

    @app.post("/api/validate")
    def validate(edit: MapEdit):
        return repo.validate(**edit.model_dump())

    @app.post("/api/save")
    def save(edit: MapEdit):
        return repo.save(**edit.model_dump())

    @app.post("/api/save-batch")
    def save_batch(batch: Batch):
        return repo.save_batch([edit.model_dump() for edit in batch.maps])

    @app.post("/api/new")
    def new_map(info: NewMap):
        return repo.create(**info.model_dump())

    @app.get("/api/overmap-art")
    def overmap_art_sites():
        return overmap_art.list()

    @app.get("/api/overmap-art/site")
    def overmap_art_views(key: str):
        return overmap_art.views(key)

    @app.get("/api/locations")
    def find_locations(q: str = ""):
        return locations(repo, q)

    @app.get("/api/location")
    def open_location(id: str, z: int):
        return location(repo, id, z)

    @app.get("/api/world")
    def world_templates():
        return world_design.catalog(repo)

    @app.post("/api/world/preview")
    def preview_world(request: world_design.Preview):
        with repo.lock:
            special, seams, outputs = world_design.compile_world(repo, request.plan, request.id)
        evidence, observations, capture = world_design.validate_world(
            repo, request.id, special, seams, outputs, [request.seed], rotation=request.rotation,
            template=request.plan.template,
        )
        return {"capture": capture, "special": special, "sample": observations[0], "evidence": evidence}

    @app.post("/api/overlay")
    def preview_update(edit: UpdatePreview):
        return overlay(repo, edit.key, edit.revision, edit.changes, edit.update, edit.origin)

    @app.post("/api/assistant")
    async def assistant(payload: AssistantRequest):
        if not os.environ.get("OPENAI_API_KEY"):
            logging.getLogger(__name__).warning("Assistant request blocked: OPENAI_API_KEY is not set.")
            return JSONResponse({"detail": "The AI assistant is unavailable."}, status_code=503)
        if payload.placement_changes:
            raise ValueError("Save or discard placement edits before using the assistant.")
        from .ai.assistant import stream_assistant

        async def events():
            stream = stream_assistant(repo, payload.model_dump(exclude={"placement_changes"}))
            async with aclosing(stream):
                async for event in stream:
                    yield json.dumps(event, ensure_ascii=False) + "\n"

        return StreamingResponse(events(), media_type="application/x-ndjson", headers={"Cache-Control": "no-store"})

    @app.get("/api/generation")
    def generation_list():
        return generation.list()

    @app.post("/api/generation")
    async def generation_start(payload: Start):
        if not os.environ.get("OPENAI_API_KEY"):
            logging.getLogger(__name__).warning("Location design request blocked: OPENAI_API_KEY is not set.")
            return JSONResponse({"detail": "AI design is unavailable."}, status_code=503)
        return generation.start(payload)

    @app.get("/api/generation/catalog")
    def generation_catalog():
        with repo.lock:
            return catalog(repo.design)

    @app.get("/api/generation/{ident}/export")
    def generation_export(ident: str, version: int):
        content_id, data = generation.export(ident, version)
        return Response(data, media_type="application/zip", headers={
            "Content-Disposition": f'attachment; filename="{content_id}.zip"',
            "Cache-Control": "no-store",
        })

    @app.get("/api/generation/{ident}")
    def generation_status(ident: str):
        return generation.status(ident)

    @app.get("/api/generation/{ident}/floor")
    def generation_floor(ident: str, z: int, checkpoint: str | None = None):
        return generation.floor(ident, z, checkpoint)

    @app.get("/api/generation/{ident}/native")
    def generation_native(ident: str, revision: int):
        return Response(generation.native_capture(ident, revision), media_type="application/json",
                        headers={"Cache-Control": "no-store"})

    @app.post("/api/generation/{ident}/message")
    async def generation_message(ident: str, payload: DesignMessage):
        return generation.send(ident, payload)

    @app.post("/api/generation/{ident}/resume")
    async def generation_resume(ident: str, payload: Resume):
        return generation.resume(ident, payload)

    @app.post("/api/generation/{ident}/pin-room")
    async def generation_pin_room(ident: str, payload: RoomPin):
        return generation.pin_room(ident, payload)

    @app.post("/api/generation/{ident}/revise")
    async def generation_revise(ident: str, payload: Revision):
        return generation.revise(ident, payload)

    @app.post("/api/generation/{ident}/cancel")
    async def generation_cancel(ident: str):
        return generation.stop(ident)

    @app.post("/api/generation/{ident}/stock")
    async def generation_stock(ident: str, payload: StockAction):
        return generation.stock(ident, payload)

    @app.post("/api/generation/{ident}/manual")
    async def generation_manual(ident: str, payload: Manual):
        return generation.manual(ident, payload)

    @app.post("/api/generation/{ident}/unlock")
    async def generation_unlock(ident: str, payload: Version):
        return generation.unlock(ident, payload.version)

    @app.post("/api/generation/{ident}/save")
    async def generation_save(ident: str, payload: Acceptance):
        return generation.save(ident, payload)

    @app.post("/api/generation/{ident}/discard")
    async def generation_discard(ident: str, payload: Version):
        return generation.discard(ident, payload.version)

    if DIST.is_dir():
        app.mount("/", StaticFiles(directory=DIST, html=True), name="frontend")
    return app
