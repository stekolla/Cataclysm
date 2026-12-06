"""Resolve the ordered, static subset of mapgen palettes."""

from dataclasses import dataclass, field


@dataclass
class Symbol:
    terrain: str | None = None
    furniture: str | None = None
    has_terrain: bool = False
    warnings: list = field(default_factory=list)
    placements: list = field(default_factory=list)


def representative(value, member):
    """Return one possible ID and whether it represents a dynamic expression."""
    if isinstance(value, str):
        return value, False
    if isinstance(value, list):
        best = (0, None)
        for item in value:
            entry, weight = item if isinstance(item, list) and len(item) == 2 else (item, 1)
            candidate, _ = representative(entry, member)
            if candidate is not None and type(weight) is int and max(1, weight) > best[0]:
                best = (max(1, weight), candidate)
        return best[1], True
    if isinstance(value, dict):
        if member in value:
            tile, dynamic = representative(value[member], member)
            return tile, dynamic or bool(set(value) - {member})
        for key in ("distribution", "fallback", "default"):
            if key in value:
                return representative(value[key], member)[0], True
        if isinstance(value.get("cases"), dict):
            for candidate in value["cases"].values():
                tile, _ = representative(candidate, member)
                if tile is not None:
                    return tile, True
    return None, True


# These members carry behavior attached to a row symbol rather than a coordinate.
SYMBOL_PLACEMENTS = frozenset(
    "fields npcs signs vendingmachines toilets gaspumps items monsters vehicles item "
    "artifact artifacts traps monster rubble computers sealed_item nested liquids graffiti "
    "translate zones ter_furn_transforms faction_owner_character remove_all".split()
)


def resolve_palettes(obj, palettes):
    symbols = {}
    warnings = []
    uncertain = False

    def apply(symbol, kind, value, *, direct=False):
        entry = symbols.setdefault(symbol, Symbol())
        if kind not in {"terrain", "furniture"}:
            entry.placements.append({"kind": kind, "data": value})
            return
        if kind == "terrain" and direct:
            entry.has_terrain = True
        member, null = ("ter", "t_null") if kind == "terrain" else ("furn", "f_null")
        tile, dynamic = representative(value, member)
        if dynamic:
            entry.warnings.append(f"Representative or unsupported {kind} mapping")
        if tile is not None and tile != null:
            setattr(entry, kind, tile)

    def visit(source, ancestors):
        nonlocal uncertain
        for value in source.get("palettes", []):
            palette, dynamic = representative(value, "palette")
            if dynamic:
                warnings.append(f"Dynamic palette reference: previewing {palette or 'no palette'}")
                uncertain = True
            if palette in ancestors:
                warnings.append(f"Palette reference cycle: {' → '.join((*ancestors, palette))}")
                uncertain = True
            elif palette not in palettes:
                warnings.append(f"Missing palette: {palette or value}")
                uncertain = True
            else:
                visit(palettes[palette], (*ancestors, palette))
        for symbol, mapping in source.get("mapping", {}).items():
            if isinstance(mapping, dict):
                for kind, value in mapping.items():
                    apply(symbol, kind, value)
        for kind in ("terrain", "furniture", *sorted(SYMBOL_PLACEMENTS)):
            if isinstance(source.get(kind), dict):
                for symbol, value in source[kind].items():
                    apply(symbol, kind, value, direct=True)
        for kind, mapping in source.items():
            if (
                kind not in {"type", "id", "//", "mapping", "parameters", "palettes",
                             "terrain", "furniture", *SYMBOL_PLACEMENTS}
                and isinstance(mapping, dict)
                and mapping and all(isinstance(key, str) and len(key) == 1 for key in mapping)
            ):
                for symbol, value in mapping.items():
                    apply(symbol, kind, value)

    visit(obj, ())
    return symbols, warnings, uncertain
