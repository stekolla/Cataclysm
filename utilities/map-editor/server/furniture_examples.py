"""Measure game-scale objects in the editor's static map previews, independently of activity minima."""

from collections import Counter, defaultdict
from typing import NamedTuple

from .building_details import Observations
from .design import DIRS
from .room_examples import Rooms


def groups(cells):
    """Separate adjacent runs of the same furniture. Preserve gaps in L and U shapes."""
    unseen = set(cells)
    for start, asset in cells.items():
        if start not in unseen:
            continue
        unseen.remove(start)
        group = [start]
        for x, y in group:
            for dx, dy in DIRS:
                p = (x + dx, y + dy)
                if p in unseen and cells[p] == asset:
                    unseen.remove(p)
                    group.append(p)
        xs, ys = zip(*group)
        w, h = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
        short, long = sorted((w, h))
        size = f"{short}x{long}"
        if w * h != len(group):
            size += f"/{len(group)}"
        yield asset, size, group


def footprints(site, name):
    cells = {(x, y): site.sketch.cells[x, y, z].furniture for x, y, z in sorted(site.sketch.regions[name])
             if site.sketch.cells[x, y, z].furniture}
    counts = defaultdict(Counter)
    for asset, size, _ in groups(cells):
        counts[asset][size] += 1
    return dict(counts)


def parallel_runs(rows, cells, objects):
    """Find repeated rectangular fixtures across an uninterrupted strip of the same surface."""
    rectangles = set()
    for asset, size, group in objects:
        if len(group) < 2 or "/" in size:
            continue
        xs, ys = zip(*group)
        w, h = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
        if w != h and max(w, h) <= 12:
            rectangles.add((asset, min(xs), min(ys), w, h))
    for asset, x, y, w, h in sorted(rectangles):
        dx, dy = (1, 0) if w < h else (0, 1)
        for gap in range(1, 6):
            stride = min(w, h) + gap
            if (asset, x + dx * stride, y + dy * stride, w, h) not in rectangles:
                continue
            strip = [(u, v) for u in range(x, x + w + dx * stride) for v in range(y, y + h + dy * stride)]
            if all(rows[v][u]["terrain"] == rows[y][x]["terrain"] for u, v in strip) and (
                    sum(p in cells for p in strip) == 2 * w * h):
                yield asset, (w, h, dx * stride, dy * stride)
            break


class Sample(NamedTuple):
    sizes: dict
    stamps: dict
    pairs: dict
    sources: dict
    floors: dict
    inventories: Counter
    buildings: dict
    rooms: Rooms


def sample(repo, queries):
    """Each source definition votes once per actual object, even across overlapping searches."""
    seen = set()
    rooms = Rooms(queries)
    inventories = Counter()
    buildings = defaultdict(Observations)
    floors = {q: defaultdict(Counter) for q in queries}
    sizes = defaultdict(Counter)
    stamps = defaultdict(Counter)
    sources = {}
    pairs = defaultdict(Counter)
    for query in queries:
        for item in repo.maps(query, 500 if query == "house" else 80):
            if item["kind"] != "overmap" or item["key"] in seen:
                continue
            if query in ("house", "cabin") and not item["id"].startswith(query):
                continue
            seen.add(item["key"])
            try:
                doc = repo.document(item["key"])
                rows = doc["cells"]
            except (ValueError, FileNotFoundError):
                continue
            cells = {(x, y): c["furniture"] for y, row in enumerate(rows) for x, c in enumerate(row)
                     if c["furniture"]}
            # Search can also hit filenames and other floors. Keep direct matches for the primary use.
            if query == queries[0] and query in item["id"]:
                inventories[frozenset(cells.values())] += 1
            if query.replace(" ", "_") in item["id"]:
                # A house with a garage is poor evidence for an automotive business.
                prefix = {"garage": "s_garage", "doctor": "office_doctor", "farm": "farm"}.get(query)
                if not prefix or item["id"].startswith(prefix):
                    layer = next((part for part in ("roof", "basement") if part in item["id"]), None)
                    buildings[layer or prefix or query].observe(repo, doc)
                for (x, y), asset in cells.items():
                    if terrain := rows[y][x]["terrain"]:
                        floors[query][asset][terrain] += 1
            objects = list(groups(cells))
            if "roof" not in item["id"] and any(q.replace(" ", "_") in item["id"] for q in queries):
                rooms.observe(repo, item["id"], rows, cells, objects)
            for asset, pair in parallel_runs(rows, cells, objects):
                pairs[asset][pair] += 1
                sources.setdefault((asset, pair), item["id"])
            owners = {point: i for i, (_, _, group) in enumerate(objects) for point in group}
            for i, (asset, size, group) in enumerate(objects):
                sizes[asset][size] += 1
                if len(group) > 16:
                    continue
                # Preserve complete touching objects, including multi-tile seating and appliances.
                adjacent = {owners.get((x + dx, y + dy)) for x, y in group for dx, dy in DIRS}
                points = set(group)
                for j in adjacent - {None, i}:
                    points.update(objects[j][2])
                if len(points) > 20:
                    continue
                xs, ys = zip(*points)
                if max(xs) - min(xs) > 8 or max(ys) - min(ys) > 8:
                    continue
                glyphs = {asset: "A"}
                stamp = []
                for y in range(min(ys), max(ys) + 1):
                    stamp.append("".join(glyphs.setdefault(cells[x, y], chr(65 + len(glyphs)))
                                         if (x, y) in points else "." for x in range(min(xs), max(xs) + 1)))
                key = (tuple(stamp), tuple(glyphs))
                stamps[asset][key] += 1
                sources.setdefault(key, item["id"])
    return Sample(sizes, stamps, pairs, sources, floors, inventories, buildings, rooms)


def samples(repo, queries):
    with repo.lock:
        key = tuple(queries)
        if key not in repo.furniture_samples:
            if len(repo.furniture_samples) >= 12:
                repo.furniture_samples.clear()
            repo.furniture_samples[key] = sample(repo, queries)
        return repo.furniture_samples[key]


def examples(repo, queries, assets, limit=8, *, priority=()):
    if not assets:
        return {}
    sizes, stamps, pairs, sources, *_ = samples(repo, queries)
    selected = set(assets)

    # Favor the defining equipment over generic surfaces from optional activities.
    def relevance(asset):
        counts = sizes[asset]
        multi = sum(counts.values()) - counts["1x1"]
        return (asset not in priority, -multi, -sum(counts.values()), asset)

    ranked = sorted(selected & sizes.keys(), key=relevance)
    result = {}
    for asset in ranked[:limit]:
        record = {"footprints": dict(sizes[asset].most_common(4))}
        candidates = stamps.get(asset)
        if candidates:
            def usefulness(key):
                rows, ids = key
                # A companion used by this activity is stronger evidence than an incidental
                # neighbor in an unrelated part of the same building.
                companions = set(ids[1:])
                return (bool(selected & companions), -len(companions - selected),
                        min(4, sum(c != "." for row in rows for c in row)), candidates[key])

            key = max(candidates, key=usefulness)
            rows, ids = key
            record.update(rows=rows, legend={chr(65 + i): ident for i, ident in enumerate(ids)}, source=sources[key])
        if pairs.get(asset) and max(pairs[asset].values()) > 1:
            pair, count = pairs[asset].most_common(1)[0]
            w, h, dx, dy = pair
            record["repeat_example"] = {"rows": ["A" * w] * h, "repeat": 2, "stride": [dx, dy],
                                        "source": sources[asset, pair], "observations": count}
        result[asset] = record
    return result


def related_maps(function):
    # Search terms bridge function names and map IDs. They carry no required dimensions.
    terms = {
        "dwelling": ["house", "cabin"],
        "equipment_workshop": ["garage", "warehouse"],
        "hardware_store": ["hardware", "warehouse"],
        "outpatient_clinic": ["clinic", "doctor"],
        "plant_nursery": ["greenhouse", "farm", "garage"],
    }
    return terms.get(function, [function.replace("_", " ")])


def building_samples(repo, function):
    queries = related_maps(function)
    observations = dict(samples(repo, queries).buildings)
    # Include actual service businesses alongside agricultural or industrial analogues.
    extra = {"plant_nursery": ["s_gardening"], "equipment_workshop": ["craft_shop", "s_lightindustry"]}
    for q in extra.get(function, ()):
        if source := samples(repo, [q]).buildings.get(q):
            observations[q] = source
    return observations


def references(repo, function, assets, priority=()):
    return examples(repo, related_maps(function), assets, priority=priority)


def inventories(repo, function):
    return samples(repo, related_maps(function)).inventories


def room_queries(function):
    queries = {"plant_nursery": ["s_gardening", "greenhouse", "s_garage"],
               "equipment_workshop": ["s_garage", "s_lightindustry", "craft_shop"]}
    return queries.get(function, related_maps(function))


def room_samples(repo, function):
    return samples(repo, room_queries(function)).rooms
