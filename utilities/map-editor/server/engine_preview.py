"""Read-only previews from the engine's content-only mapgen worker."""

import asyncio
import json
import os
import shutil
from pathlib import Path
from tempfile import TemporaryDirectory

from .design import OMT_SIZE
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


class PreviewEngine:
    """One serialized stream per checkout. Discard the process after any interrupted exchange."""

    def __init__(self, root, directory=None):
        self.root = root
        self.directory = directory or root
        self.worker = None
        self.data = None
        self.lock = asyncio.Lock()

    async def close(self):
        async with self.lock:
            await self._stop()

    async def _stop(self):
        worker, self.worker = self.worker, None
        if worker:
            worker.stdin.close()
            try:
                await asyncio.wait_for(worker.wait(), 4)
            except TimeoutError:
                if worker.returncode is None:
                    worker.kill()
                await worker.wait()

    async def _start(self):
        self.worker = await asyncio.create_subprocess_exec(
            "bash", "build-scripts/run-docker.sh", "bash", "-c",
            'cd "$1" && exec "/workspace/$2" preview', "_", str(self.directory.relative_to(self.root)), WORKER,
            cwd=self.root, env={**os.environ, "CATA_DOCKER_STDIN": "1", "CATA_DOCKER_INTERACTIVE": "0"},
            stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE, limit=32 * 1024 * 1024)

    async def _exchange(self, request):
        self.worker.stdin.write(json.dumps(request).encode() + b"\n")
        await self.worker.stdin.drain()
        line = await self.worker.stdout.readline()
        if not line:
            raise ValueError("Preview worker exited. Check Docker and rebuild cata_inspect with preview support.")
        return json.loads(line)

    async def run(self, requests):
        async with self.lock:
            data = await asyncio.to_thread(fingerprint, self.directory)
            if self.worker and (self.worker.returncode is not None or data != self.data):
                await self._stop()
            if not self.worker:
                await self._start()
                self.data = data
            results = []
            for request in requests:
                try:
                    result = await asyncio.wait_for(self._exchange(request), timeout=90)
                except (TimeoutError, BrokenPipeError, ConnectionResetError) as error:
                    await self._stop()
                    raise ValueError("Engine preview interrupted. Check Docker and retry.") from error
                except BaseException:
                    await self._stop()
                    raise
                if "error" in result:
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
                vehicles.append({**v, "footprint": [[a + ox, b + oy] for a, b in v["footprint"]]})
            for event in result.get("events", []):
                a, b, z = event["position"]
                events.append({**event, "position": [a - p["x"] + ox, b - p["y"] + oy, z]})
            warnings.update(result["warnings"])
        return {"width": len(cells[0]), "height": len(cells), "seed": seed, "cells": cells, "vehicles": vehicles,
                "warnings": sorted(warnings), "events": events, "dropped": sum(r.get("dropped", 0) for r in results),
                "generation_us": sum(r["generation_us"] for r in results)}


async def preview_draft(repo, outputs, seed):
    """Load Construction's native output into a temporary content tree."""
    if not 1 <= seed <= 2147483647:
        raise ValueError("Use a positive 31-bit seed.")
    base = repo.root / "out"
    base.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=base) as directory:
        root = Path(directory)
        shutil.copytree(repo.root / "data", root / "data")
        requests = []
        for path, (old, new) in outputs.items():
            name = path.relative_to(repo.root)
            target = root / name
            if (target.read_bytes() if target.exists() else None) != old:
                raise ConflictError("Content changed while staging preview.")
            target.write_bytes(new)
            definitions = json.loads(new)
            special = next(d for d in definitions if d["type"] == "overmap_special")
            positions = {tuple(t["point"]): t["overmap"].removesuffix("_north") for t in special["overmaps"]}
            for i, raw in enumerate(definitions):
                if raw["type"] != "mapgen":
                    continue
                first = raw["om_terrain"]
                while isinstance(first, list):
                    first = first[0]
                for part in segments({"file": name.as_posix(), "index": i, "kind": "overmap", "id": first}, raw):
                    x, y, z = next(p for p, ident in positions.items() if ident == part["id"])
                    neighbors = {k: positions[x + dx, y + dy, z] for k, (dx, dy) in DIRECTIONS.items()
                                 if (x + dx, y + dy, z) in positions}
                    for key, dz in (("above", 1), ("below", -1)):
                        if (x, y, z + dz) in positions:
                            neighbors[key] = positions[x, y, z + dz]
                    requests.append({**part, "omt_x": x, "omt_y": y, "z": z, "seed": seed, "neighbors": neighbors})
        engine = PreviewEngine(repo.root, root)
        try:
            return [{"omt": [p["omt_x"], p["omt_y"], p["z"]], **result}
                    for p, result in zip(requests, await engine.run(requests))]
        finally:
            await engine.close()
