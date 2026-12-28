"""Observed building details and the designer's selected provisions, independent of activity minima."""

from collections import Counter, defaultdict

from pydantic import Field

from . import structures
from .design import DIRS, Model, Name, SpatialError
from .population import ExactItem, GroupStock


class Provision(Model):
    need: Name
    space: Name | None = Field(description="Program space, or null for building-wide or exterior details.")
    representation: Name = Field(description="How this need is met at game scale, including any architectural work.")
    evidence: list[Name] = Field(max_length=5, description="Intended terrain, furniture, item or stock group IDs.")


def validate(repo, program):
    names = {s.name for s in program.spaces}
    for detail in program.provisions:
        if detail.space is not None and detail.space not in names:
            raise SpatialError("design", f"Assign {detail.need} to a program space or use null for the property.")
        for ident in detail.evidence:
            if (ident not in repo.tile_catalog and ident not in repo.assets.get("item", ())
                    and ident not in repo.assets.get("item_group", ())):
                raise SpatialError("asset", f"Unknown provision evidence {ident} for {detail.need}.")


def progress(program, site, focus=None):
    """Keep choices visible after drawing compaction. Presence alone cannot prove suitability."""
    wanted = {asset for detail in program.provisions for asset in detail.evidence}
    found = defaultdict(set)

    def record(p, asset):
        if asset in wanted:
            found[None].add(asset)
            found[site.space_at.get(p)].add(asset)

    for point, tile in site.sketch.cells.items():
        record(point, tile.furniture)
        record(point, tile.terrain)
    for spec, (point, _, _) in site.population_operations:
        if isinstance(spec, GroupStock):
            record(point, spec.item_group)
        elif isinstance(spec, ExactItem):
            record(point, spec.item)
    result = []
    for detail in program.provisions:
        space = detail.space
        if focus and space and space not in focus:
            continue
        entry = detail.model_dump(exclude={"evidence"})
        if space and space not in site.approaches:
            entry["space_missing"] = True
        for ident in detail.evidence:
            key = "present" if ident in found[space] else "unseen"
            entry.setdefault(key, []).append(ident)
        result.append(entry)
    return result


def stock_groups(cell):
    """Include symbol/palette placements as well as explicit mapgen regions."""
    for placement in cell.get("placements", ()):
        if placement["kind"] not in ("items", "place_items"):
            continue
        data = placement["data"]
        for spec in data if isinstance(data, list) else [data]:
            group = spec.get("item") if isinstance(spec, dict) else spec
            if isinstance(group, str):
                yield group


BACKGROUND = {"WALL", "WINDOW", "FLAT", "NO_FLOOR", "PLOWABLE"}


class Observations:
    """Each preview votes once. Do not require role metadata to discover a detail."""

    def __init__(self):
        self.maps = 0
        self.structures = structures.Examples()
        self.features = Counter()
        self.pockets = Counter()
        self.stock = Counter()
        self.pairs = Counter()

    def observe(self, repo, doc):
        rows = doc["cells"]
        self.maps += 1
        self.structures.observe(repo, doc)
        features = {}
        stock = set()
        for y, row in enumerate(rows):
            for x, cell in enumerate(row):
                asset = cell["furniture"]
                terrain = cell["terrain"]
                tile = repo.tile_catalog.get(terrain, {})
                if (not asset and tile and not terrain.startswith("t_region_")
                        and not BACKGROUND.intersection(tile.get("flags", ()))):
                    asset = terrain
                if asset and asset in repo.tile_catalog:
                    features[x, y] = asset
                if cell["furniture"]:
                    for group in stock_groups(cell):
                        if group in repo.assets["item_group"]:
                            stock.add((cell["furniture"], group))
        pairs = set()
        for (x, y), a in features.items():
            for dx, dy in ((1, 0), (0, 1)):
                b = features.get((x + dx, y + dy))
                if b and a != b:
                    pairs.add(tuple(sorted((a, b))))
        self.pairs.update(sorted(pairs))
        self.stock.update(sorted(stock))
        self.features.update(sorted(set(features.values())))
        self.pockets.update(sorted(set(small_enclosures(repo, rows))))

    def compact(self, core, choices):
        # Surface companions and supports the primary activity list would omit.
        features = [(k, n) for k, n in self.features.most_common() if k not in core]
        stock = [(a, b, n) for (a, b), n in self.stock.most_common() if b in choices.groups
                 and choices.index.compatible(a, b, tuple(choices.activities), kind="furniture",
                                              function=choices.function["id"])]
        # Avoid a page of alternative rolls for the same cupboard. Component groups
        # cannot be placed directly, but their roles still explain what the host was for.
        hosts = {}
        for asset, group, n in stock:
            hosts.setdefault(asset, (group, n))
        for (asset, group), n in self.stock.most_common():
            if asset not in hosts and (roles := choices.index.metadata("item_group", group).get("roles")):
                hosts[asset] = ({"roles": roles[:2]}, n)
        pairs = [(a, b, n) for (a, b), n in self.pairs.most_common() if a not in core or b not in core]
        return {"previews": self.maps, "other_features": dict(features[:12]),
                "small_enclosures": dict(self.pockets.most_common(4)),
                "touching": pairs[:5], "stock_on": dict(list(hosts.items())[:6])}

    def companions(self, installed):
        """Find common adjacent features absent from this draft, even outside the original program."""
        for (a, b), count in self.pairs.most_common():
            if count < 2:
                break
            if (a in installed) != (b in installed):
                host, missing = (a, b) if a in installed else (b, a)
                yield host, missing, count, self.features[host]


def small_enclosures(repo, rows):
    """Flood between structural runs. Exclude cropped rooms and never infer use from size alone."""
    free = {(x, y) for y, row in enumerate(rows) for x, cell in enumerate(row)
            if not {"WALL", "CONNECT_TO_WALL", "DOOR", "WINDOW"}.intersection(
                repo.tile_catalog.get(cell["terrain"], {}).get("flags", ()))}
    while free:
        queue = [free.pop()]
        for x, y in queue:
            for dx, dy in DIRS:
                p = x + dx, y + dy
                if p in free:
                    free.remove(p)
                    queue.append(p)
        if len(queue) > 6 or any(x in (0, len(rows[y]) - 1) or y in (0, len(rows) - 1) for x, y in queue):
            continue
        ids = {rows[y][x]["furniture"] for x, y in queue} - {None}
        if ids:
            yield f"{len(queue)}: {', '.join(sorted(ids))}"
