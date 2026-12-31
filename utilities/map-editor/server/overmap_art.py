"""Read the placement index used to assemble Dusk overmap artwork."""

from .repository import Repository  # makes the repository scripts importable
from dusk_overmap.inventory import placement_index


class OvermapArt:
    def __init__(self, repo: Repository):
        self.repo = repo
        self._sites = None
        self._definition_version = None

    def _current_sites(self):
        defs = self.repo.definitions
        if self._definition_version is not defs:
            groups = {
                kind: defs[kind].values()
                for kind in ("city_building", "overmap_special")
            }
            self._sites, _ = placement_index(groups, defs["overmap_terrain"])
            self._definition_version = defs
        return self._sites

    def list(self):
        return [
            {"key": key, "name": key.split("/", 1)[1]}
            for key, site in sorted(self._current_sites().items(), key=lambda item: item[0].split("/", 1)[1].casefold())
            if len(site["positions"]) > 1 or site["nested"] or site["modules"]
        ]

    def views(self, key):
        sites = self._current_sites()
        if key not in sites:
            raise ValueError("Unknown overmap location.")
        site = sites[key]
        floor_cells = {}

        def add_floors(current, origin):
            for art, point, raw in current["positions"]:
                if point is None:
                    continue
                x, y, z = (a + b for a, b in zip(point, origin, strict=True))
                floor_cells.setdefault(z, {})[x, y] = [art, [x, y], raw]
            for child in current["nested"] or []:
                offset = tuple(a + b for a, b in zip(origin, child["point"], strict=True))
                add_floors(sites["overmap_special/" + child["special"]], offset)

        add_floors(site, (0, 0, 0))
        views = [
            {"label": f"Floor {z}", "cells": list(floor_cells[z].values())}
            for z in sorted(floor_cells, key=lambda z: (abs(z), -z))
        ]
        for phase in site["phases"] or []:
            for rule in phase if isinstance(phase, list) else (phase,):
                if not rule.get("chunk"):
                    continue
                by_floor = {}
                for entry in rule["chunk"]:
                    art, _, raw = site["modules"][entry["overmap"]]
                    x, y, z = entry["pos"]
                    by_floor.setdefault(z, []).append([art, [x, y], raw])
                for z, cells in sorted(by_floor.items()):
                    name = rule.get("name") or "Procedural chunk"
                    views.append({"label": f"{name} · floor {z}", "cells": cells})
        return {
            "views": views,
            "partial": bool(site["modules"] or site["nested"] or site["variants"]),
        }
