"""Read-only previews from the engine's content-only mapgen worker."""

import asyncio
import json
import os

from .design import OMT_SIZE, rotate
from .generation_content import fingerprint
from .repository import ConflictError

WORKER = "out/build/linux-tests/tests/cata_inspect"
DIRECTIONS = {"north": (0, -1), "east": (1, 0), "south": (0, 1), "west": (-1, 0),
              "northeast": (1, -1), "southeast": (1, 1), "southwest": (-1, 1), "northwest": (-1, -1)}


def segments(entry, raw):
    """Select the exact source, including the slice of a combined mapgen."""
    if entry["kind"] == "update" or raw.get("method") != "json":
        raise ValueError("Select a JSON overmap or nested mapgen.")
    if raw.get("weight") == 0:
        raise ValueError("This mapgen has zero weight and is disabled in the engine.")
    common = {"file": entry["file"], "index": entry["index"]}
    if entry["kind"] == "nested":
        return [{**common, "nested": True, "id": entry["id"]}]
    grid = raw["om_terrain"]
    if not isinstance(grid, list) or not isinstance(grid[0], list):
        grid = [[entry["id"]]]
    ids = {(x, y): cell[0] if isinstance(cell, list) else cell
           for y, row in enumerate(grid) for x, cell in enumerate(row)}
    if not ids or len(ids) > 128 or len(ids) != len(grid) * len(grid[0]):
        raise ValueError("Expected a rectangular mapgen of up to 128 OMTs.")
    return [{**common, "id": ident, "x": x * OMT_SIZE, "y": y * OMT_SIZE, "omt_x": x, "omt_y": y,
             "neighbors": {name: ids[x + dx, y + dy] for name, (dx, dy) in DIRECTIONS.items()
                           if ids.get((x + dx, y + dy)) not in (None, "null")}} for (x, y), ident in ids.items()]


class PreviewUnavailable(OSError):
    """Infrastructure failure. Never ask the designer to repair the map for this."""


class PreviewEngine:
    """One serialized stream per checkout. Discard the process after any interrupted exchange."""

    def __init__(self, root, directory=None):
        self.root = root
        self.directory = directory or root
        self.worker = None
        self.data = None
        self.stderr_task = None
        self.stderr_tail = b""
        self.identity = None
        self.recoveries = 0
        self.lock = asyncio.Lock()

    async def close(self):
        async with self.lock:
            await self._stop()

    async def _stop(self):
        worker, self.worker = self.worker, None
        if worker:
            worker.stdin.close()
            # A cancelled exchange can leave a response larger than the pipe buffer.
            async def discard_response():
                while await worker.stdout.read(65536):
                    pass

            drain = asyncio.create_task(discard_response())
            try:
                await asyncio.wait_for(worker.wait(), 4)
            except TimeoutError:
                if worker.returncode is None:
                    worker.kill()
                await worker.wait()
            finally:
                await drain
                if self.stderr_task:
                    await self.stderr_task
                    self.stderr_task = None
        return worker.returncode if worker else None

    async def _drain(self, stream):
        while chunk := await stream.read(4096):
            self.stderr_tail = (self.stderr_tail + chunk)[-2048:]

    async def _start(self):
        self.stderr_tail = b""
        self.worker = await asyncio.create_subprocess_exec(
            "bash", "build-scripts/run-docker.sh", "bash", "-c",
            'cd "$1" && stat -c "%i:%s:%y" "/workspace/$2" && exec "/workspace/$2" preview',
            "_", str(self.directory.relative_to(self.root)), WORKER,
            cwd=self.root, env={**os.environ, "CATA_DOCKER_STDIN": "1", "CATA_DOCKER_INTERACTIVE": "0"},
            stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
            stderr=asyncio.subprocess.PIPE, limit=32 * 1024 * 1024)
        self.stderr_task = asyncio.create_task(self._drain(self.worker.stderr))
        self.identity = await self.worker.stdout.readline()
        if not self.identity:
            raise EOFError("worker failed to start")

    async def _exchange(self, request):
        self.worker.stdin.write(json.dumps(request).encode() + b"\n")
        await self.worker.stdin.drain()
        line = await self.worker.stdout.readline()
        if not line:
            raise EOFError("worker exited")
        result = json.loads(line)
        if not isinstance(result, dict):
            raise ValueError("Invalid preview response")
        return result

    async def preflight(self):
        result, = await self.run([{"asset": "t_floor"}], allow_errors=True)
        if result.get("id") != "t_floor":
            await self.close()
            raise PreviewUnavailable("Incompatible inspector. Rebuild cata_inspect with preview support.")

    async def _request(self, request, data):
        expected = self.identity if self.worker else None
        failures = []
        for attempt in range(2):
            try:
                async with asyncio.timeout(90):
                    if not self.worker:
                        await self._start()
                        self.data = data
                    if expected and self.identity != expected:
                        raise ConflictError("Inspector changed during preview. Resume to regenerate the sample.")
                    expected = self.identity
                    return await self._exchange(request)
            except (TimeoutError, BrokenPipeError, ConnectionResetError, EOFError) as error:
                code = await self._stop()
                detail = self.stderr_tail.decode(errors="replace").strip()
                failures.append(f"{type(error).__name__} (exit {code}) {detail}".strip())
                if attempt or code in {125, 126, 127} or (not self.identity and code == 1):
                    raise PreviewUnavailable("Engine preview interrupted. Check Docker and cata_inspect. "
                                             + " / ".join(failures)) from error
                if await asyncio.to_thread(fingerprint, self.directory) != data:
                    raise ConflictError("Game data changed during preview. Resume to regenerate the sample.")
                self.recoveries += 1
            except BaseException:
                await self._stop()
                raise

    async def run(self, requests, *, allow_errors=False):
        async with self.lock:
            data = await asyncio.to_thread(fingerprint, self.directory)
            if self.worker and (self.worker.returncode is not None or data != self.data):
                await self._stop()
            results = []
            for request in requests:
                result = await self._request(request, data)
                if "error" in result and not allow_errors:
                    raise ValueError(result["error"])
                results.append(result)
            return results

    async def source(self, repo, key, *, seed=1, rotation=0, trace=False, revision=None,
                     neighbors=None, parameters=None):
        with repo.lock:
            summary, _, data = repo._read(key)
            if revision is not None and revision != repo._revision(data):
                raise ConflictError("Reopen this map before previewing its updated source.")
            parts = segments(summary, repo._entry(summary, json.loads(data)))
        for obj in (neighbors, parameters):
            if obj is not None and (not isinstance(obj, dict) or not all(isinstance(v, str) for v in obj.values())):
                raise ValueError("Expected a JSON object with string values.")
        if neighbors and set(neighbors) - {*DIRECTIONS, "above", "below"}:
            raise ValueError("Unknown neighbor direction.")
        if parameters and summary["kind"] == "nested":
            raise ValueError("Special parameters need a parent OMT.")
        for part in parts:
            part["neighbors"] = {**(neighbors or {}), **part.get("neighbors", {})}
            part["parameters"] = parameters or {}
        return await self.assemble(parts, seed, rotation, trace)

    async def assemble(self, parts, seed, rotation, trace):
        if rotation not in (0, 90, 180, 270) or not 1 <= seed <= 2147483647:
            raise ValueError("Use a positive 31-bit seed and a cardinal rotation.")
        active = [p for p in parts if p["id"] not in (None, "null")]
        if not active:
            raise ValueError("No occupied OMTs to preview.")
        results = await self.run([{**part, "seed": seed, "rotation": rotation, "trace": trace} for part in active])
        if len(parts) == 1:
            return results[0]
        cols = 1 + max(p["omt_x"] for p in parts)
        rows = 1 + max(p["omt_y"] for p in parts)
        cells = [[{"terrain": "t_null", "move_cost": 0}] * ((rows if rotation % 180 else cols) * OMT_SIZE)
                 for _ in range((cols if rotation % 180 else rows) * OMT_SIZE)]
        vehicles, events, warnings = [], [], set()
        if len(active) < len(parts):
            warnings.add("Empty OMT slots shown as t_null")
        for p, result in zip(active, results, strict=True):
            x, y = p["omt_x"], p["omt_y"]
            w, h = cols, rows
            for _ in range(rotation // 90):
                x, y, w, h = h - 1 - y, x, h, w
            ox, oy = x * OMT_SIZE, y * OMT_SIZE
            for dy, row in enumerate(result["cells"]):
                cells[oy + dy][ox:ox + OMT_SIZE] = row
            for v in result["vehicles"]:
                origin = v.get("origin")
                vehicles.append({**v, **({"origin": [origin[0] + ox, origin[1] + oy]} if origin else {}),
                                 "footprint": [[a + ox, b + oy] for a, b in v["footprint"]]})
            for event in result.get("events", []):
                a, b, z = event["position"]
                events.append({**event, "position": [a - p["x"] + ox, b - p["y"] + oy, z]})
            warnings.update(result["warnings"])
        return {"width": len(cells[0]), "height": len(cells), "seed": seed, "cells": cells, "vehicles": vehicles,
                "warnings": sorted(warnings), "events": events, "dropped": sum(r.get("dropped", 0) for r in results),
                "generation_us": sum(r["generation_us"] for r in results)}


def draft_requests(outputs, seed, *, extent=None, level=None, rotation=0):
    """Slice compiler output just as registered combined mapgens are sliced."""
    if not 1 <= seed <= 2147483647 or rotation not in (0, 90, 180, 270):
        raise ValueError("Use a positive 31-bit seed and cardinal rotation.")
    for path, (old, new) in outputs.items():
        if (path.read_bytes() if path.exists() else None) != old:
            raise ConflictError("Content changed while preparing preview.")
        definitions = json.loads(new)
        special = next(d for d in definitions if d["type"] == "overmap_special")
        positions = {t["overmap"].removesuffix("_north"): t["point"] for t in special["overmaps"]}
        for raw in definitions:
            if raw["type"] != "mapgen":
                continue
            grid = raw["om_terrain"]
            if isinstance(grid, str):
                grid = [[grid]]
            for j, row in enumerate(grid):
                for i, ident in enumerate(row):
                    x, y, z = positions[ident]
                    if level is not None and level != z:
                        continue
                    if extent and not (extent[0] // OMT_SIZE <= x <= extent[2] // OMT_SIZE and
                                       extent[1] // OMT_SIZE <= y <= extent[3] // OMT_SIZE):
                        continue
                    a, b = rotate((x, y), rotation // 90)
                    yield dict(id=ident, omt_x=a, omt_y=b, z=z, seed=seed, rotation=rotation,
                               columns=len(row), rows=len(grid), x=i * OMT_SIZE, y=j * OMT_SIZE,
                               draft=raw["object"])


async def preview_draft(repo, outputs, seed, *, engine=None, **selection):
    requests = list(draft_requests(outputs, seed, **selection))
    if not requests:
        raise ValueError("No map segments in this preview.")
    worker = engine or PreviewEngine(repo.root)
    try:
        results = await worker.run(requests)
        return [{"omt": [p["omt_x"], p["omt_y"], p["z"]], "rotation": p["rotation"], **result}
                for p, result in zip(requests, results, strict=True)]
    finally:
        if engine is None:
            await worker.close()


def draft_capture(samples):
    """Adapt scratch maps to the generated viewer without inventing world entities."""
    floors, segments, items, vehicles, spawns = {}, [], [], [], []
    for sample in samples:
        x, y, z = sample["omt"]
        segments.append({"position": [x, y, z], "terrain": sample["id"]})
        tiles = floors.setdefault(z, [])
        def absolute(a, b):
            return [x * OMT_SIZE + a, y * OMT_SIZE + b, z]

        for j, row in enumerate(sample["cells"]):
            for i, cell in enumerate(row):
                p = absolute(i, j)
                furniture = cell.get("furniture", "f_null")
                tiles.append({"position": p, "furniture": furniture,
                              **{k: cell[k] for k in ("terrain", "visual", "passable", "vertical", "door") if k in cell}})
                for ident, charges in zip(cell.get("items", ()), cell.get("charges", ()), strict=True):
                    items.append(dict(position=p, id=ident, charges=charges, count=1, container=furniture,
                                      storage="ground" if furniture == "f_null" else "furniture"))
        for v in sample["vehicles"]:
            vehicles.append({**v, "position": absolute(*v["origin"]),
                             "footprint": [absolute(*p) for p in v["footprint"]]})
        if sample.get("dropped"):
            raise ValueError("Incomplete native preview trace.")
        for event in sample.get("events", ()):
            if event["category"] == "encounters":
                spawns.append(dict(position=event["position"], id=event["value"], count=event.get("count", 1),
                                   **({"group": event["group"]} if "group" in event else {})))
    axes = list(zip(*(s["omt"] for s in samples)))
    scale = (OMT_SIZE, OMT_SIZE, 1)
    return dict(format_version=1, warnings=sorted({w for s in samples for w in s["warnings"]}),
                segments=segments, items=items, vehicles=vehicles, deferred_spawns=spawns,
                generation=dict(origin=[0, 0, 0], rotation=samples[0].get("rotation", 0),
                                seed=samples[0]["seed"], runtime="content-only"),
                coverage=dict(monsters="unavailable", deferred_spawns="stored"),
                bounds=dict(min=[min(a) * n for a, n in zip(axes, scale)],
                            max=[(max(a) + 1) * n - 1 for a, n in zip(axes, scale)]),
                floors=[dict(z=z, tiles=tiles) for z, tiles in sorted(floors.items())])


def draft_floors(samples):
    floors = {}
    for sample in samples:
        x, y, z = sample["omt"]
        floor = floors.setdefault(z, {"segments": [], "docs": []})
        key = sample["id"]
        floor["segments"].append(dict(x=x * OMT_SIZE, y=y * OMT_SIZE, key=key))
        floor["docs"].append(dict(key=key, cells=sample["cells"]))
    return floors
