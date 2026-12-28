"""Game-scale architectural evidence shared by authored previews and proposed plans."""

import json
from collections import Counter
from pathlib import Path

from .design_evidence import open_rectangle
from .furniture_examples import groups


def preview(repo, doc):
    """Connected floor patches are observable proxies. Never infer room function from them."""
    symbols = {"walls": "#", "windows": "=", "doors": "+", "floor": ".", "perimeter": "|",
               "vertical": "^", "gates": "+"}
    families = repo.structural_families
    floor, fixtures, rows = set(), {}, []
    for y, row in enumerate(doc["cells"]):
        line = []
        for x, tile in enumerate(row):
            terrain, furniture = tile["terrain"], tile["furniture"]
            group = families.get(terrain)
            if group == "floor":
                floor.add((x, y))
            if furniture:
                fixtures[x, y] = furniture
            line.append("X" if furniture else symbols.get(group, ":" if terrain in {
                "t_pavement", "t_pavement_y", "t_concrete", "t_sidewalk"} else " "))
        rows.append("".join(line).rstrip())
    patches = []
    components = (set(group) for _, _, group in groups(dict.fromkeys(floor, "floor")))
    for cells in sorted(components, key=lambda c: (-len(c), min(c))):
        bare = cells - fixtures.keys()
        rect = open_rectangle({(x, y, 0) for x, y in bare})
        wh = [rect[2] - rect[0] + 1, rect[3] - rect[1] + 1] if rect else [0, 0]
        patches.append([len(cells), len(cells) - len(bare), wh])
    return {"id": doc["id"], "rows": rows, "patches": patches, "fixtures": Counter(fixtures.values())}


def library():
    return json.loads(Path(__file__).with_name("architectural_patterns.json").read_text())


def rank(function, query=""):
    terms = set(query.lower().replace("-", " ").split())

    def relevance(row):
        tags = row[1].split()
        return (function in tags) * 5 + (row[0] in terms) * 10 + len(terms.intersection(tags + row[2].lower().split()))

    return sorted(library(), key=relevance, reverse=True)


def examples(repo, patterns):
    result = []
    for ident, _, title, lesson in patterns:
        entry = next((e for e in repo.map_index.values() if e["kind"] == "overmap" and e["id"] == ident), None)
        if not entry:
            continue
        try:
            doc = repo.document(entry["key"])
        except (FileNotFoundError, ValueError):
            continue
        sample = preview(repo, doc)
        result.append([ident, title, lesson, sample["patches"][:5], "\n".join(sample["rows"]).strip("\n")])
    return result


KEY = ("Authored examples [id, pattern, tradeoff, connected floor patches [cells, furniture cells, "
       "largest bare rectangle wh], plan]. # wall, = window, + door/gate, | fence, X furniture, "
       ". floor, : paving, ^ vertical, blank other. Preview may omit vehicles, terrain uses or random "
       "contents. Patches can span multiple uses. Adapt relationships, never require a density or copy a plan.")
