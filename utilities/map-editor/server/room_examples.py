"""Local furniture relationships in OMT previews, cached with the existing samples."""

from collections import Counter, defaultdict

from .design import DIRS


def boundary(repo, terrain):
    return {"walls": "|", "windows": "=", "doors": "+", "gates": "+"}.get(repo.structural_families.get(terrain))


# Fallback for uncommon fixtures in a particular property type. At least 80% of
# connected groups touched solid walls across the full authored OMT survey.
BACKED = set("""
f_dresser f_wardrobe f_bookcase f_cupboard f_fridge f_utility_shelf f_rack_wood
f_locker f_rack_coat f_bigmirror f_filing_cabinet f_sink f_washer f_dryer f_bathtub
f_shower f_toilet f_safe_l f_eyewash
""".split())


class Rooms:
    def __init__(self, queries=()):
        self.queries = queries
        self.count = Counter()
        self.backed = Counter()
        self.examples = []
        self.neighbors = defaultdict(Counter)

    def prefers_wall(self, asset):
        if self.count[asset] < 10:
            return asset in BACKED
        return self.backed[asset] >= self.count[asset] * .8

    def observe(self, repo, source, rows, cells, objects, *, capture=None):
        if not cells:
            return
        plan = {(x, y): boundary(repo, tile["terrain"]) or ("." if tile["terrain"] else "?")
                for y, row in enumerate(rows) for x, tile in enumerate(row)}
        for asset, _, group in objects:
            self.count[asset] += 1
            if any(plan.get((x + dx, y + dy)) == "|" for x, y in group for dx, dy in DIRS):
                self.backed[asset] += 1
        # Only flood components that actually contain furniture. Large or cut
        # components contribute bounded vignettes, never purported whole rooms.
        free = {p for p, c in plan.items() if c == "."}
        for start in cells:
            if start not in free:
                continue
            free.remove(start)
            area = [start]
            enclosed = True
            for x, y in area:
                for dx, dy in DIRS:
                    p = x + dx, y + dy
                    if p in free:
                        free.remove(p)
                        area.append(p)
                    elif plan.get(p, "?") == "?":
                        enclosed = False
            fixtures = sorted(cells.keys() & set(area))
            xs, ys = zip(*area)
            if enclosed and max(xs) - min(xs) < (22 if capture else 14) and max(ys) - min(ys) < (22 if capture else 12):
                self.record(source, plan, cells, area, True, capture)
            else:
                remaining = set(fixtures)
                for x, y in fixtures:
                    if (x, y) not in remaining:
                        continue
                    local = [p for p in area if abs(p[0] - x) <= 4 and abs(p[1] - y) <= 4]
                    remaining.difference_update(local)
                    self.record(source, plan, cells, local, False, capture)

    def record(self, source, plan, cells, area, whole, capture=None):
        region = set(area)
        ids = frozenset(cells[p] for p in region & cells.keys())
        if not 2 <= len(ids) <= 26 and not (capture and len(ids) == 1 and len(region & cells.keys()) >= 4):
            return
        for asset in ids:
            self.neighbors[asset].update(sorted(ids - {asset}))
        xs, ys = zip(*area)
        alphabet = {a: chr(65 + i) for i, a in enumerate(sorted(ids))}

        def symbol(p):
            if p in region:
                return alphabet.get(cells.get(p), ".")
            c = plan.get(p, "?")
            return " " if c == "." else c

        columns = range(min(xs) - 1, max(xs) + 2)
        grid = tuple("".join(symbol((x, y)) for x in columns)
                     for y in range(min(ys) - 1, max(ys) + 2))
        self.examples.append((source, whole, ids, grid))
        if capture:
            capture(whole, ids, grid, min(xs), min(ys))

    def select(self, repo, assets, installed=(), limit=2):
        relevant = set(assets)
        seen = set(installed)
        palette = Counter()
        for a in sorted(relevant):
            palette.update(self.neighbors.get(a, {}))
        choices = [ex for ex in self.examples if relevant & ex[2]]
        result = []
        sources = set()
        for _ in range(limit):
            def score(ex):
                source, whole, ids, grid = ex
                primary = self.queries and self.queries[0].replace(" ", "_") in source
                return (source not in sources, len(ids & relevant) + (2 if primary else 0), whole,
                        min(5, len(ids - seen)), -len(grid) * len(grid[0]))

            if not choices:
                break
            source, whole, ids, grid = max(choices, key=score)
            result.append({"source": source, "room" if whole else "crop": grid,
                           "A_onward": sorted(ids)})
            seen.update(ids)
            sources.add(source)
            choices = [ex for ex in choices if ex[2] - seen and ex[3] != grid]
        by_role = defaultdict(list)
        for asset, _ in palette.most_common():
            if asset in seen or asset not in repo.tile_catalog:
                continue
            roles = repo.tile_catalog[asset].get("//design", {}).get("roles", [])
            key = next(iter(roles), "other")
            if len(by_role[key]) < 3:
                by_role[key].append(asset)
            if sum(map(len, by_role.values())) >= 10:
                break
        return {"examples": result, "nearby_by_role": dict(by_role)} if result else {}
