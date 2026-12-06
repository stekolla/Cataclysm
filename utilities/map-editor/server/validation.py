"""Shared validation and encoding of coordinate edits."""

from collections import deque
from string import ascii_letters, digits, punctuation

from .mapgen import MAX_CELLS
from .palettes import resolve_palettes


def changes_for(doc, changes, definitions):
    if not isinstance(changes, (list, tuple)) or len(changes) > MAX_CELLS:
        raise ValueError(f"Expected at most {MAX_CELLS:,} cell changes.")
    edits = {}
    for change in changes:
        if not isinstance(change, dict) or not set(change) <= {"x", "y", "terrain", "furniture"}:
            raise ValueError("Edit must contain coordinates and terrain and/or furniture.")
        x, y = change.get("x"), change.get("y")
        if not (type(x) is type(y) is int and 0 <= x < doc["width"] and 0 <= y < doc["height"]):
            raise ValueError(f"Cell out of bounds: ({x}, {y}).")
        if not {"terrain", "furniture"}.intersection(change):
            raise ValueError(f"No layer specified at ({x}, {y}).")
        cell = doc["cells"][y][x]
        pair = edits.setdefault((x, y), {layer: cell[layer] for layer in ("terrain", "furniture")})
        for layer in ("terrain", "furniture"):
            if layer not in change:
                continue
            tile = change[layer]
            if layer == "furniture" and tile in (None, "f_null"):
                tile = None
            elif not isinstance(tile, str) or tile == "t_null" or tile not in definitions[layer]:
                raise ValueError(f"Unknown or unusable {layer} ID: {tile!r}.")
            pair[layer] = tile
    result = {}
    for (x, y), pair in edits.items():
        cell = doc["cells"][y][x]
        if all(cell[layer] == tile for layer, tile in pair.items()):
            continue
        if cell.get("locked"):
            raise ValueError(f"Cell ({x}, {y}) cannot be edited: {cell['locked']}.")
        result[x, y] = pair
    return result


def encode_cells(obj, doc, edits, palettes):
    symbols, _, _ = resolve_palettes(obj, palettes)
    had_rows = "rows" in obj
    fill = doc["metadata"].get("fill_ter") if doc["kind"] == "overmap" else None
    if fill == "t_null":
        fill = None
    rows = [[cell["symbol"] for cell in row] for row in doc["cells"]]
    used = set(symbols) | {glyph for row in rows for glyph in row}
    if not had_rows:
        # A fill-only map has no symbol effects until rows are introduced.
        base = next((glyph for glyph in ". " if glyph not in symbols), None)
        if base is None:
            raise ValueError("Cannot introduce rows: both blank symbols already have palette behavior.")
        rows = [[base] * doc["width"] for _ in range(doc["height"])]
        used.add(base)
    existing = {}
    for glyph in sorted(used):
        if glyph not in symbols:
            if glyph in ". ":
                existing.setdefault((fill, None), glyph)
            continue
        s = symbols[glyph]
        if s.placements or s.warnings or (doc["kind"] == "overmap" and not (fill or s.has_terrain)):
            continue
        existing.setdefault((s.terrain or fill, s.furniture), glyph)
    terrain, furniture = {}, {}
    available = iter(glyph for glyph in ascii_letters + digits + punctuation if glyph not in used)
    for (x, y), pair in edits.items():
        combination = pair["terrain"], pair["furniture"]
        if combination not in existing:
            glyph = next(available, None)
            if glyph is None:
                raise ValueError("No unused single-character map symbols remain.")
            existing[combination] = glyph
            if pair["terrain"] is not None:
                terrain[glyph] = pair["terrain"]
            if pair["furniture"] is not None:
                furniture[glyph] = pair["furniture"]
        rows[y][x] = existing[combination]
    return ["".join(row) for row in rows], {"terrain": terrain, "furniture": furniture}


def connectivity(doc, tile, edits):
    walkable = set()
    for y, row in enumerate(doc["cells"]):
        for x, cell in enumerate(row):
            cell = edits.get((x, y), cell)
            ground = tile(cell["terrain"])
            furnishing = tile(cell["furniture"])
            if not ground or not (ground.get("move_cost", 0) > 0 or ground.get("open")):
                continue
            if furnishing and furnishing.get("move_cost_mod", 0) < 0 and not furnishing.get("open"):
                continue
            walkable.add((x, y))
    sizes = []
    while walkable:
        frontier = deque([walkable.pop()])
        count = 0
        while frontier:
            x, y = frontier.popleft()
            count += 1
            for near in ((x-1, y), (x+1, y), (x, y-1), (x, y+1)):
                if near in walkable:
                    walkable.remove(near)
                    frontier.append(near)
        sizes.append(count)
    if len(sizes) > 1:
        return [f"Approximate connectivity: {len(sizes)} disconnected walkable areas; largest has {max(sizes)} cells."]
    return []
