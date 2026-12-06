"""Offline comparison of version 1 Cataclysm map captures."""

from collections import Counter, defaultdict
import json


OMT_SIZE = 24
EXAMPLE_LIMIT = 8
ENTITIES = ("items", "npcs", "monsters", "deferred_spawns", "vehicles", "fields", "traps")
TILE_FIELDS = ("terrain", "furniture", "passable", "door", "vertical")


def point(raw):
    if not isinstance(raw, list) or len(raw) != 3 or any(type(n) is not int for n in raw):
        raise ValueError("expected a map coordinate [x, y, z]")
    return tuple(raw)


def records(value, name):
    if not isinstance(value, list) or any(not isinstance(entry, dict) for entry in value):
        raise ValueError(f"{name}: expected an array of objects")
    return value


def omt(p):
    return p[0] // OMT_SIZE, p[1] // OMT_SIZE, p[2]


def collect(entries, transform, name):
    result = {}
    for rec in records(entries, name):
        pos = transform(rec["position"])
        if pos in result:
            raise ValueError(f"{name}: duplicate position {pos}")
        result[pos] = {field: value for field, value in rec.items() if field != "position"}
    return result


class Capture:
    def __init__(self, data, alignment):
        if not isinstance(data, dict) or data.get("format_version") != 1 or not all(
            key in data for key in ("generation", "bounds", "floors")
        ):
            raise ValueError("comparison requires full version 1 map exports")
        self.data = data
        self.generation = data["generation"]
        if not isinstance(self.generation, dict):
            raise ValueError("generation: expected an object")
        if alignment == "relative" and "origin" not in self.generation:
            raise ValueError("relative alignment requires generation.origin in both exports")
        self.origin = point(self.generation["origin"]) if alignment == "relative" else (0, 0, 0)
        self.bounds = tuple(self.square(data["bounds"][k]) for k in ("min", "max"))
        if any(a > b for a, b in zip(*self.bounds)):
            raise ValueError("bounds.min must not exceed bounds.max")
        floors = records(data["floors"], "floors")
        self.tiles = collect(
            [tile for floor in floors for tile in records(floor["tiles"], "tiles")],
            self.square, "tiles",
        )
        for tile in self.tiles.values():
            if not all(key in tile for key in TILE_FIELDS[:3]):
                raise ValueError("tiles require terrain, furniture, and passable")
            tile.setdefault("door", None)
            tile.setdefault("vertical", [])
        self.segments = collect(data.get("segments", []), self.segment, "segments")
        self.coverage = {}
        coverage = data.get("coverage", {})
        if not isinstance(coverage, dict):
            raise ValueError("coverage: expected an object")
        for status in ("unavailable_segments", "generated_segments"):
            raw = coverage.get(status, [])
            if not isinstance(raw, list):
                raise ValueError(f"coverage.{status}: expected an array of coordinates")
            self.coverage[status] = {self.segment(p) for p in raw}
        self.footprint = (
            self.segments.keys() | {omt(p) for p in self.tiles}
            | self.coverage["unavailable_segments"] | self.coverage["generated_segments"]
        )
        self.entity_coverage = {name: coverage[name] for name in ENTITIES if name in coverage}

    def segment(self, raw):
        return tuple(p - o for p, o in zip(point(raw), self.origin))

    def square(self, raw):
        return tuple(p - o * scale for p, o, scale in zip(point(raw), self.origin, (OMT_SIZE, OMT_SIZE, 1)))

    def population(self, name, common_tiles):
        raw = self.data.get(name)
        status = self.entity_coverage.get(name)
        if raw is None or status == "unavailable":
            return None, None, 0, "unavailable"
        if status is None and name == "monsters" and (
            self.generation.get("runtime") == "native"
            or ("runtime" not in self.generation and raw == [])
        ):
            return None, None, 0, "unavailable"
        if status is None:
            status = {"monsters": "active", "deferred_spawns": "stored"}.get(name, "captured")
        result = defaultdict(list)
        outside = 0
        for rec in records(raw, name):
            pos = self.square(rec["position"])
            if pos not in common_tiles:
                outside += 1
                continue
            value = {key: value for key, value in rec.items() if key != "position"}
            if "id" not in value:
                raise ValueError(f"{name}: entity has no id")
            if name == "vehicles" and "footprint" in value:
                value["footprint"] = sorted(self.square(p) for p in value["footprint"])
            result[pos, value["id"]].append(value)
        return result, status, outside, None


def difference(position, before, after):
    return {"position": position, "before": before, "after": after}


def summarize(entries, full):
    return {"count": len(entries), "differences": entries if full else entries[:EXAMPLE_LIMIT]}


def field_names(entries):
    return set().union(*(entry.keys() for entry in entries))


def shared_values(a, b):
    shared = a.keys() & b.keys()
    return (
        {key: a[key] for key in sorted(shared)},
        {key: b[key] for key in sorted(shared)},
        sorted(a.keys() ^ b.keys()),
    )


def entity_values(entries, fields):
    return sorted(
        ({key: item[key] for key in sorted(item.keys() & fields)} for item in entries),
        key=lambda item: json.dumps(item, sort_keys=True),
    )


def quantity(entries):
    return sum(entry.get("count", 1) for entry in entries)


def crossing(tiles, first, second):
    pair = (tiles[first], tiles[second])
    if all(tile["passable"] for tile in pair):
        return "walkable"
    if all(tile["passable"] or tile["door"] in ("closed", "locked") for tile in pair):
        return "door"
    return "blocked"


def metadata(before, after):
    a, b = before.generation, after.generation
    changes = {
        key: {"before": a.get(key), "after": b.get(key)}
        for key in sorted(a.keys() | b.keys())
        if key not in a or key not in b or a[key] != b[key]
    }
    artifact_a, artifact_b = before.data.get("artifact_identity"), after.data.get("artifact_identity")
    if artifact_a != artifact_b:
        changes["artifact_identity"] = {"before": artifact_a, "after": artifact_b}
    return changes


def compare_maps(before, after, *, mode, alignment, full):
    a, b = Capture(before, alignment), Capture(after, alignment)
    dimensions = (a.generation.get("dimension"), b.generation.get("dimension"))
    incompatible = alignment == "absolute" and None not in dimensions and dimensions[0] != dimensions[1]
    common_tiles = set() if incompatible else a.tiles.keys() & b.tiles.keys()
    footprint_matches = not incompatible and a.bounds == b.bounds and a.footprint == b.footprint
    result = {
        "format_version": 1, "mode": mode, "alignment": alignment,
        "metadata_differences": metadata(a, b),
        "footprint": {
            "matches": footprint_matches, "before_bounds": a.bounds, "after_bounds": b.bounds,
            "removed_segments": summarize(sorted(a.footprint - b.footprint) if not incompatible else [], full),
            "added_segments": summarize(sorted(b.footprint - a.footprint) if not incompatible else [], full),
        },
        "coverage": {"common_tiles": len(common_tiles)},
        "not_comparable": {},
    }
    unknown = result["not_comparable"]
    if incompatible:
        unknown["coordinates"] = "absolute coordinates belong to different dimensions"
    elif alignment == "absolute" and (dimensions[0] is None) != (dimensions[1] is None):
        unknown["dimension"] = "dimension absent from one export; assumed compatible"
    for status in a.coverage:
        result["coverage"][status] = {
            "before": summarize(sorted(a.coverage[status]), full),
            "after": summarize(sorted(b.coverage[status]), full),
        }
    added, removed, unobserved = [], [], []
    for own, other, changes, side in (() if incompatible else (
        (a, b, removed, "after"), (b, a, added, "before"),
    )):
        for p in sorted(own.tiles.keys() - common_tiles):
            if omt(p) in other.footprint:
                unobserved.append({"position": p, "missing_from": side})
            else:
                changes.append(difference(
                    p, own.tiles[p] if side == "after" else None, own.tiles[p] if side == "before" else None,
                ))
    result["coverage"]["unobserved_tiles"] = summarize(unobserved, full)
    if unobserved or any(c.coverage["unavailable_segments"] for c in (a, b)):
        unknown["coverage"] = "squares inside the requested footprint were not captured on both sides"
    if not common_tiles:
        unknown["tiles"] = "no overlapping captured map squares"

    if mode != "population":
        changes = {field: [] for field in TILE_FIELDS}
        more = defaultdict(list)
        unavailable_fields = set()
        for p in sorted(common_tiles):
            left, right = a.tiles[p], b.tiles[p]
            for field in TILE_FIELDS:
                x, y = left[field], right[field]
                if field == "vertical":
                    x, y = sorted(x), sorted(y)
                if x != y:
                    changes[field].append(difference(p, x, y))
            if mode == "exact":
                x, y, unavailable = shared_values(left, right)
                unavailable_fields.update(unavailable)
                for field in x.keys() - set(TILE_FIELDS):
                    if x[field] != y[field]:
                        more[field].append(difference(p, x[field], y[field]))
        if unavailable_fields:
            unknown["tile_fields"] = sorted(unavailable_fields)
        if more:
            changes["extra_tile_fields"] = [
                {"field": field, **entry} for field in sorted(more) for entry in more[field]
            ]
        changes["removed_tiles"], changes["added_tiles"] = removed, added
        seam_changes = []
        for x, y, z in sorted(common_tiles):
            p = (x, y, z)
            for q in ((x + 1, y, z), (x, y + 1, z)):
                if omt(p) != omt(q) and q in common_tiles:
                    left, right = crossing(a.tiles, p, q), crossing(b.tiles, p, q)
                    if left != right:
                        seam_changes.append({"positions": [p, q], "before": left, "after": right})
        changes["segment_crossings"] = seam_changes
        for name, left, right in (
            ("segments", a.segments, b.segments),
            ("roads", collect(a.data.get("roads", []), a.square, "roads"),
             collect(b.data.get("roads", []), b.square, "roads")),
        ):
            if name not in a.data or name not in b.data:
                unknown[name] = "category not captured by both exports"
                continue
            changes[name] = []
            if incompatible:
                continue
            positions = left.keys() & right.keys() if name == "segments" else left.keys() | right.keys()
            for p in sorted(positions):
                if p not in left or p not in right:
                    if not any(omt(p) in c.coverage["unavailable_segments"] for c in (a, b)):
                        changes[name].append(difference(p, left.get(p), right.get(p)))
                    continue
                x, y, unavailable = shared_values(left[p], right[p])
                if unavailable and mode == "exact":
                    unknown.setdefault(f"{name}_fields", set()).update(unavailable)
                if mode == "structure":
                    x, y = x.get("terrain"), y.get("terrain")
                if x != y:
                    changes[name].append(difference(p, x, y))
            if f"{name}_fields" in unknown:
                unknown[f"{name}_fields"] = sorted(unknown[f"{name}_fields"])
        result["structure"] = {name: summarize(entries, full) for name, entries in changes.items()}

    if mode != "structure":
        population = result["population"] = {}
        entity_coverage = result["coverage"]["entities"] = {}
        for name in ENTITIES:
            left, status_a, skipped_a, reason_a = a.population(name, common_tiles)
            right, status_b, skipped_b, reason_b = b.population(name, common_tiles)
            entity_coverage[name] = {"before": status_a or reason_a, "after": status_b or reason_b}
            if reason_a or reason_b:
                unknown[name] = "category not captured by both exports"
                continue
            if status_a != status_b and "captured" not in (status_a, status_b):
                unknown[name] = "different entity observations"
                continue
            if not common_tiles:
                unknown[name] = "no common coverage"
                continue
            if skipped_a or skipped_b:
                unknown[name] = {"outside_common_coverage": {"before": skipped_a, "after": skipped_b}}
            changes, fields = [], set()
            for p, ident in sorted(left.keys() | right.keys()):
                x, y = left.get((p, ident), []), right.get((p, ident), [])
                keys_a, keys_b = field_names(x), field_names(y)
                comparable = keys_a & keys_b if x and y else keys_a | keys_b
                if x and y:
                    fields.update(keys_a ^ keys_b)
                x, y = entity_values(x, comparable), entity_values(y, comparable)
                if x != y:
                    changes.append({"id": ident, **difference(p, x, y)})
            if fields:
                unknown.setdefault(name, {})["uncaptured_fields"] = sorted(fields)
            count_a = sum(map(quantity, left.values()))
            count_b = sum(map(quantity, right.values()))
            population[name] = {
                **summarize(changes, full), "before_count": count_a, "after_count": count_b,
                "count_delta": count_b - count_a,
            }

    result["equal_on_compared_fields"] = footprint_matches and not any(
        entry["count"] for category in ("structure", "population")
        for entry in result.get(category, {}).values()
    )
    if mode == "exact":
        generation_a, generation_b, _ = shared_values(a.generation, b.generation)
        # Origin is reported either way, but relative coordinates intentionally remove translation.
        if alignment == "relative":
            generation_a.pop("origin", None)
            generation_b.pop("origin", None)
        artifact = "artifact_identity"
        artifact_matches = artifact not in a.data or artifact not in b.data or a.data[artifact] == b.data[artifact]
        result["map_equal_on_compared_fields"] = result["equal_on_compared_fields"]
        result["equal_on_compared_fields"] &= generation_a == generation_b and artifact_matches
    return result
