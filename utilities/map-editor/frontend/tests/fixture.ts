import type { Cell, MapDocument, Tile } from "../src/api";

export function cell(terrain = "t_floor", extra: Partial<Cell> = {}): Cell {
    return { terrain, furniture: null, symbol: ".", placements: [], warnings: [], ...extra };
}

export function map(id = "test_map", cells = [[cell(), cell()], [cell(), cell()]]): MapDocument {
    return {
        id,
        ids: [id],
        key: id,
        kind: "overmap",
        file: `data/json/mapgen/${id}.json`,
        index: 0,
        revision: "base",
        width: cells[0].length,
        height: cells.length,
        cells,
        warnings: [],
        placements: [],
        metadata: {},
    };
}

export function tile(id: string, extra: Partial<Tile> = {}): Tile {
    return {
        id,
        layer: id.startsWith("f_") ? "furniture" : "terrain",
        name: id,
        description: "",
        flags: [],
        connect_groups: [],
        connects_to: [],
        ...extra,
    };
}
