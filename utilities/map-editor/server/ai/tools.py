"""Bounded map queries and proposal mutations over the editor repository."""

from string import ascii_letters, digits


MAX_REGION_CELLS = 576
MAX_CHANGES = 16_384
LAYERS = ("terrain", "furniture")
MAP_METADATA = (
    "type", "method", "om_terrain", "nested_mapgen_id", "update_mapgen_id",
    "weight", "palettes", "fill_ter", "rotation", "mapgensize", "flags",
    "predecessor_mapgen", "fallback_predecessor_mapgen",
)
COORD = {"type": "integer"}
TEXT = {"type": "string", "maxLength": 256}
TERRAIN = {"type": "string", "maxLength": 256, "minLength": 1}
FURNITURE = {**TERRAIN, "type": ["string", "null"]}
RECT = dict.fromkeys(("x1", "y1", "x2", "y2"), COORD)
TILES = dict(zip(LAYERS, (TERRAIN, FURNITURE)))
BASELINE = {"baseline": {"type": "boolean"}}
SEARCH = {
    "q": TEXT,
    "limit": {"type": "integer", "minimum": 1, "maximum": 25},
}


class ToolError(ValueError):
    """An error whose static message is safe to show in the editor or to the model."""


def _object(properties, required=()):
    return {
        "type": "object",
        "properties": properties,
        "required": list(required),
        "additionalProperties": False,
    }


CELL_CHANGE = _object({"x": COORD, "y": COORD, **TILES}, ("x", "y"))


def _tool(name, description, properties=None, required=()):
    return {
        "type": "function",
        "name": name,
        "description": description,
        "strict": False,
        "parameters": _object(properties or {}, required),
    }


TOOLS = [
    _tool("get_map", "Get map metadata and compact layout, if small enough.", BASELINE),
    _tool("get_selection", "Inspect the active selection, if any.", BASELINE),
    _tool("get_region", "Inspect up to 576 cells in a rectangle (inclusive).",
          {**RECT, **BASELINE}, RECT),
    _tool("get_tile", "Inspect one cell and its placements, warnings and locks.",
          {"x": COORD, "y": COORD, **BASELINE}, ("x", "y")),
    _tool("search_tiles", "Search the existing terrain and furniture catalog.",
          {**SEARCH, "layer": {"type": "string", "enum": ["", *LAYERS]}}),
    _tool("get_tile_definition", "Retrieve a complete terrain or furniture definition.",
          {"id": TERRAIN}, ("id",)),
    _tool("find_maps", "Search existing mapgen definitions for read-only references.", SEARCH),
    _tool("inspect_reference_map", "Inspect a reference map; optionally specify a rectangle.",
          {"key": TERRAIN, **RECT}, ("key",)),
    _tool("paint_tiles", "Propose explicit cell changes. Null furniture removes it.",
          {"changes": {"type": "array", "items": CELL_CHANGE, "maxItems": MAX_CHANGES}},
          ("changes",)),
    _tool("fill_region", "Propose filling an inclusive rectangle with terrain and/or furniture.",
          {**RECT, **TILES}, RECT),
    _tool("draw_line", "Propose painting a line between two inclusive endpoints.",
          {**RECT, **TILES}, RECT),
    _tool("replace_tiles", "Replace matches on the same layer in an inclusive rectangle.",
          {**RECT, "layer": {"type": "string", "enum": list(LAYERS)},
           "from": FURNITURE, "to": FURNITURE}, (*RECT, "layer", "from", "to")),
    _tool("copy_region", "Copy terrain and furniture; x and y are the destination's top left.",
          {**RECT, "x": COORD, "y": COORD,
           "layer": {"type": "string", "enum": list(LAYERS)}}, (*RECT, "x", "y")),
    _tool("render_map", "Get a text schematic. A graphical image requires user attachment.",
          {**RECT, **BASELINE}),
    _tool("validate_map", "Check the entire working edit and proposal for source compatibility."),
    _tool("reset_draft", "Discard proposed changes, keeping the user's working changes."),
]
SCHEMAS = {tool["name"]: tool["parameters"] for tool in TOOLS}
MUTATIONS = {
    "paint_tiles", "fill_region", "draw_line", "replace_tiles", "copy_region", "reset_draft",
}
TYPES = {
    "string": str, "null": type(None), "integer": int, "boolean": bool,
    "object": dict, "array": list,
}


def _check(value, schema):
    types = schema["type"]
    if isinstance(types, str):
        types = [types]
    if type(value) not in [TYPES[kind] for kind in types]:
        raise ToolError("Invalid argument type.")
    if "enum" in schema and value not in schema["enum"]:
        raise ToolError("Invalid argument value.")
    if type(value) is int and not (
        schema.get("minimum", value) <= value <= schema.get("maximum", value)
    ):
        raise ToolError("Argument is out of range.")
    if isinstance(value, str) and not schema.get("minLength", 0) <= len(value) <= schema.get(
        "maxLength", len(value)
    ):
        raise ToolError("Invalid argument length.")
    if isinstance(value, list):
        if len(value) > schema["maxItems"]:
            raise ToolError("Too many cell changes.")
        for entry in value:
            _check(entry, schema["items"])
    if isinstance(value, dict):
        properties = schema["properties"]
        if value.keys() - properties.keys() or set(schema["required"]) - value.keys():
            raise ToolError("Unknown or missing arguments.")
        for key, entry in value.items():
            _check(entry, properties[key])


def _line(x1, y1, x2, y2):
    dx, dy = abs(x2 - x1), -abs(y2 - y1)
    sx, sy = (1 if x1 < x2 else -1), (1 if y1 < y2 else -1)
    error = dx + dy
    while True:
        yield x1, y1
        if (x1, y1) == (x2, y2):
            return
        twice = 2 * error
        if twice >= dy:
            error += dy
            x1 += sx
        if twice <= dx:
            error += dx
            y1 += sy


def _coordinates(rect):
    x1, y1, x2, y2 = rect
    return ((x, y) for y in range(y1, y2 + 1) for x in range(x1, x2 + 1))


def _area(rect):
    x1, y1, x2, y2 = rect
    return (x2 - x1 + 1) * (y2 - y1 + 1)


def _bounds(doc):
    return 0, 0, doc["width"] - 1, doc["height"] - 1


def _point(doc, x, y):
    if type(x) is not int or type(y) is not int or not (
        0 <= x < doc["width"] and 0 <= y < doc["height"]
    ):
        raise ToolError("Coordinates are outside the map.")


def _rect(doc, coords):
    x1, y1, x2, y2 = coords
    _point(doc, x1, y1)
    _point(doc, x2, y2)
    return min(x1, x2), min(y1, y2), max(x1, x2), max(y1, y2)


def _projection(entry, fields):
    return {field: entry[field] for field in fields if field in entry}


def _tile_value(layer, value):
    return None if layer == "furniture" and value == "f_null" else value


def _change_list(changes):
    return [
        {"x": x, "y": y, **changes[x, y]}
        for x, y in sorted(changes, key=lambda point: (point[1], point[0]))
    ]


class MapTools:
    def __init__(self, repo, payload):
        self.repo = repo
        self.key = payload.get("key")
        self.revision = payload.get("revision")
        self.scope = payload.get("scope")
        if not isinstance(self.key, str) or not self.key or not isinstance(self.revision, str):
            raise ToolError("A map key and revision are required.")
        if self.scope not in ("read", "selection", "map"):
            raise ToolError("Invalid editing scope.")
        self.doc = self._document(self.key)
        if self.doc["revision"] != self.revision:
            raise ToolError("This map revision has changed. Reload the map and try again.")
        selection = payload.get("selection")
        self.selection = None
        if selection is not None:
            if not isinstance(selection, (list, tuple)) or len(selection) != 4:
                raise ToolError("A selection must have four coordinates.")
            self.selection = _rect(self.doc, selection)
        if self.scope == "selection" and self.selection is None:
            raise ToolError("Select a region before enabling selection edits.")
        self._tile_layers = {}
        self.baseline = {}
        self.draft = {}
        self._apply(payload.get("changes", []), working=True)
        initial = payload.get("draft", [])
        self._apply(initial)
        self.had_draft = bool(initial)

    def _document(self, key):
        try:
            return self.repo.document(key)
        except ValueError:
            raise ToolError("Map not found or unavailable.") from None

    def context(self):
        return {
            "map": self._overview(self.doc, layout=False),
            "selection": self.selection,
            "scope": self.scope,
            "working_cell_count": len(self.baseline),
            "proposed_cell_count": len(self.draft),
        }

    def proposal(self):
        return _change_list(self.draft)

    def _allowed(self, x, y):
        if self.scope == "read":
            raise ToolError("Editing is disabled in read-only scope.")
        if self.scope == "selection":
            x1, y1, x2, y2 = self.selection
            if not (x1 <= x <= x2 and y1 <= y <= y2):
                raise ToolError("A change is outside the active selection.")
        if self.doc["cells"][y][x].get("locked"):
            raise ToolError("A change touches a locked cell.")

    def _validate(self, draft):
        combined = self.baseline.copy()
        for point, change in draft.items():
            combined[point] = {**combined.get(point, {}), **change}
        try:
            result = self.repo.validate(self.key, self.revision, _change_list(combined))
        except ValueError:
            raise ToolError(
                "The combined changes are not compatible with this map source or revision."
            ) from None
        return {"warnings": result.get("warnings", [])}

    def validate_map(self):
        return self._validate(self.draft)

    def _tile(self, tile_id):
        try:
            return self.repo.tile(tile_id)
        except ValueError:
            raise ToolError("Unknown tile ID. Search existing tiles first.") from None

    def _tile_id(self, layer, tile_id):
        _check(tile_id, TILES[layer])
        if tile_id is not None:
            if tile_id not in self._tile_layers:
                self._tile_layers[tile_id] = self._tile(tile_id).get("layer")
            if self._tile_layers[tile_id] != layer:
                raise ToolError("The tile ID is not on the requested layer.")

    def _apply(self, changes, *, working=False):
        _check(changes, SCHEMAS["paint_tiles"]["properties"]["changes"])
        candidate = {} if working else self.draft.copy()
        for change in changes:
            x, y = change["x"], change["y"]
            _point(self.doc, x, y)
            if not working:
                self._allowed(x, y)
            values = {
                layer: _tile_value(layer, change[layer]) for layer in LAYERS if layer in change
            }
            if not values:
                raise ToolError("Provide terrain and/or furniture for each changed cell.")
            point = x, y
            baseline = self.doc["cells"][y][x]
            if not working:
                baseline = {**baseline, **self.baseline.get(point, {})}
            cell_change = {**candidate.get(point, {}), **values}
            for layer, tile_id in values.items():
                self._tile_id(layer, tile_id)
                if tile_id == baseline.get(layer):
                    cell_change.pop(layer)
            if cell_change:
                candidate[point] = cell_change
            else:
                candidate.pop(point, None)
        if len(candidate) > MAX_CHANGES:
            raise ToolError("Too many changed cells in the proposal.")
        if working:
            self.baseline = candidate
        if changes or working:
            result = self._validate({} if working else candidate)
        else:
            result = {}
        if not working:
            self.draft = candidate
        return {"proposed_cell_count": len(self.draft), **result}

    def _cell(self, doc, x, y, baseline=False, *, reference=False):
        cell = doc["cells"][y][x]
        if not reference:
            point = x, y
            return {**cell, **self.baseline.get(point, {}),
                    **({} if baseline else self.draft.get(point, {}))}
        return cell

    def _region(self, doc, rect, baseline=False, *, reference=False):
        result = {"bounds": rect}
        if _area(rect) > MAX_REGION_CELLS:
            return {
                **result,
                "note": "Layout omitted for size. Use get_region or a reference rectangle.",
            }
        legend = {}
        details = []
        rows = []
        x1, y1, x2, y2 = rect
        for y in range(y1, y2 + 1):
            row = []
            for x in range(x1, x2 + 1):
                cell = self._cell(doc, x, y, baseline, reference=reference)
                key = cell.get("terrain"), cell.get("furniture"), bool(cell.get("locked"))
                row.append(legend.setdefault(key, len(legend)))
                notes = {
                    field: cell[field] for field in ("warnings", "placements") if cell.get(field)
                }
                if notes:
                    details.append({"x": x, "y": y, **notes})
            rows.append(row)
        return {
            **result, "rows": rows, "legend_fields": [*LAYERS, "locked"],
            "legend": list(legend), "cell_details": details,
        }

    def _overview(self, doc, rect=None, baseline=False, *, layout=True, reference=False):
        result = _projection(doc, ("key", "id", "ids", "kind", "width", "height", "warnings"))
        result["metadata"] = _projection(doc.get("metadata", {}), MAP_METADATA)
        if layout:
            result["placements"] = doc.get("placements", [])
            result["region"] = self._region(
                doc, rect or _bounds(doc), baseline, reference=reference,
            )
        else:
            placements = doc.get("placements", [])
            result["placement_count"] = len(placements)
        return result

    def _dynamic_rect(self, doc, args, *, required=False):
        supplied = args.keys() & RECT.keys()
        if supplied == RECT.keys():
            return _rect(doc, [args[coord] for coord in RECT])
        if supplied or required:
            raise ToolError("Provide all four rectangle coordinates.")
        return _bounds(doc)

    def _mutation(self, name, args):
        if self.scope == "read":
            raise ToolError("Editing is disabled in read-only scope.")
        if name == "paint_tiles":
            return self._apply(args["changes"])
        if name == "reset_draft":
            warnings = self._validate({})
            self.draft = {}
            return {"proposed_cell_count": 0, **warnings}
        rect = self._dynamic_rect(self.doc, args, required=True)
        if name == "draw_line":
            if max(rect[2] - rect[0], rect[3] - rect[1]) >= MAX_CHANGES:
                raise ToolError("The line contains too many cells.")
            points = _line(*(args[coord] for coord in RECT))
        else:
            if _area(rect) > MAX_CHANGES:
                raise ToolError("The region contains too many cells.")
            points = _coordinates(rect)
        if name in ("fill_region", "draw_line"):
            values = _projection(args, LAYERS)
            return self._apply([{"x": x, "y": y, **values} for x, y in points])
        if name == "replace_tiles":
            layer = args["layer"]
            old, new = (_tile_value(layer, args[field]) for field in ("from", "to"))
            self._tile_id(layer, old)
            self._tile_id(layer, new)
            return self._apply([
                {"x": x, "y": y, layer: new}
                for x, y in points if self._cell(self.doc, x, y).get(layer) == old
            ])
        dx, dy = args["x"] - rect[0], args["y"] - rect[1]
        layers = (args["layer"],) if "layer" in args else LAYERS
        return self._apply([
            {"x": x + dx, "y": y + dy,
             **{layer: self._cell(self.doc, x, y).get(layer) for layer in layers}}
            for x, y in points
        ])

    def dispatch(self, name, args):
        if name not in SCHEMAS:
            raise ToolError("Unknown map editor tool.")
        _check(args, SCHEMAS[name])
        if name in MUTATIONS:
            return self._mutation(name, args)
        baseline = args.get("baseline", False)
        if name == "get_map":
            return self._overview(self.doc, baseline=baseline)
        if name == "get_selection":
            return {"selection": self.selection,
                    "region": self._region(self.doc, self.selection, baseline)
                    if self.selection is not None else None}
        if name in ("get_region", "render_map"):
            region = self._region(self.doc, self._dynamic_rect(self.doc, args), baseline)
            glyphs = ascii_letters + digits
            if name == "render_map" and "rows" in region and len(region["legend"]) <= len(glyphs):
                region["rows"] = ["".join(glyphs[index] for index in row) for row in region["rows"]]
                region["legend"] = dict(zip(glyphs, region["legend"]))
            return region
        if name == "get_tile":
            x, y = args["x"], args["y"]
            _point(self.doc, x, y)
            return {"x": x, "y": y, **self._cell(self.doc, x, y, baseline)}
        if name == "search_tiles":
            limit = args.get("limit", 12)
            tiles = self.repo.tiles(q=args.get("q", ""), layer=args.get("layer", ""), limit=limit)
            return [
                _projection(tile, ("id", "layer", "name", "description", "flags",
                                   "connect_groups", "connects_to", "parent"))
                for tile in tiles[:limit]
            ]
        if name == "get_tile_definition":
            return self._tile(args["id"])
        if name == "find_maps":
            limit = args.get("limit", 12)
            return [
                _projection(item, ("key", "id", "ids", "kind", "width", "height", "warnings"))
                for item in self.repo.maps(q=args.get("q", ""), limit=limit)[:limit]
            ]
        if name == "inspect_reference_map":
            doc = self._document(args["key"])
            return self._overview(doc, self._dynamic_rect(doc, args), reference=True)
        return self.validate_map()
