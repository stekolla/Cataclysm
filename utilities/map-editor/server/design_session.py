"""The location conversation and its immutable map previews."""

import gzip
import json
from typing import Literal
from uuid import uuid4

from pydantic import Field

from .design import Model, Name, Sketch, Tile, XYZ
from .repository import _stage


class MapRoomOption(Model):
    seed: XYZ
    bounds: tuple[int, int, int, int]
    reason: str


class MapPlacement(Model):
    asset: Name
    at: XYZ
    rotation: int
    bounds: tuple[int, int, int, int]


class MapSpace(Model):
    name: str
    purpose: str
    z: int
    bounds: tuple[int, int, int, int]
    workgroups: int
    activities: list[str] = Field(default_factory=list)
    supports: list[str] = Field(default_factory=list)
    templates: list[str] = Field(default_factory=list)
    fallback_groups: int = 0
    fit: Literal["pending", "failed"] | None = None
    reason: str | None = None
    choices: list[MapRoomOption] = Field(default_factory=list)
    preview: list[MapPlacement] = Field(default_factory=list)


class MapView(Model):
    id: str
    floors: list[int]
    focus_floor: int
    label: str
    spaces: list[MapSpace] = Field(default_factory=list)


class Entry(Model):
    id: str
    kind: Literal["user", "reply", "activity", "result", "problem"]
    text: str
    view: MapView | None = None
    details: list[str] = Field(default_factory=list)
    details_label: str | None = None
    context: str | None = None


def entry(kind, text, *, view=None, details=(), details_label=None, context=None):
    return Entry(id=uuid4().hex, kind=kind, text=text, view=view, details=list(details),
                 details_label=details_label, context=context)


def _cells(floor):
    origins = {segment["key"]: (segment["x"], segment["y"]) for segment in floor["segments"]}
    return {
        (ox + x, oy + y): (cell["terrain"], cell["furniture"], cell["placements"])
        for doc in floor["docs"] for ox, oy in [origins[doc["key"]]]
        for y, row in enumerate(doc["cells"]) for x, cell in enumerate(row)
    }


def checkpoint_scene(repo, floor, z):
    return Sketch(repo, {
        (x, y, z): Tile(terrain=terrain, furniture=furniture)
        for (x, y), (terrain, furniture, _) in _cells(floor).items() if terrain
    }, allowed=set())


class Views:
    def __init__(self, directory):
        self.directory = directory

    def path(self, draft, view):
        return self.directory / draft.id / f"{view.id}.json.gz"

    def read(self, draft, view):
        with gzip.open(self.path(draft, view), "rt", encoding="utf-8") as stream:
            return json.load(stream)

    def add(self, draft, floors, label, *, scope=None):
        previous = next((event.view for event in reversed(draft.timeline) if event.view), None)
        before = self.read(draft, previous) if previous else {}
        affected = []
        for z, floor in floors.items():
            old = before.get(z)
            changed = []
            if old:
                cells = _cells(floor)
                baseline = _cells(old)
                changed = sorted(p for p in cells if cells[p] != baseline.get(p))
            floor.update(changed=changed, focus=scope[1] if scope and int(z) == scope[0] else None)
            if changed:
                affected.append(int(z))
        levels = sorted(map(int, floors))
        focus = scope[0] if scope else 0 if 0 in affected or not affected and 0 in levels else (affected or levels)[0]
        view = MapView(id=uuid4().hex, floors=levels, focus_floor=focus, label=label, spaces=draft.spaces())
        path = self.path(draft, view)
        path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
        staged = _stage(path, gzip.compress(json.dumps(floors, ensure_ascii=False).encode(), compresslevel=3))
        try:
            staged.replace(path)
        finally:
            staged.unlink(missing_ok=True)
        return view

    def discard(self, draft):
        directory = self.directory / draft.id
        if directory.exists():
            for path in directory.glob("*.json.gz"):
                path.unlink()
            directory.rmdir()
