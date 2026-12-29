import { expect, it } from "vitest";
import { type RawTileset, Renderer } from "../src/renderer";
import { cell, tile } from "./fixture";

const raw: RawTileset = {
    config: {
        tile_info: [{ width: 8, height: 8 }],
        "tiles-new": [{ file: "base.png", tiles: [{ id: ["t_floor", "t_floor_alt"], fg: 0 }] }, {
            file: "tall.png",
            sprite_width: 8,
            sprite_height: 12,
            sprite_offset_y: -4,
            tiles: [{
                id: "t_wall",
                fg: 4,
                multitile: true,
                additional_tiles: [{ id: "end_piece", bg: 0, fg: 5 }, { id: "edge", fg: [6, 7] }],
            }, { id: "f_desk", fg: [{ weight: 1, sprite: 6 }, { weight: 3, sprite: 7 }] }],
        }],
    },
    atlases: {
        "base.png": { width: 16, height: 16, url: "/api/base.png" },
        "tall.png": { width: 16, height: 24, url: "/api/tall.png" },
    },
};

it("resolves global indices, connected terrain subtiles and compositing order", () => {
    const renderer = new Renderer(raw);
    renderer.definitions.remember([
        tile("t_wall", { connects_to: ["WALL"] }),
        tile("t_window", { connect_groups: ["WALL"] }),
        tile("f_screen", { connect_groups: ["WALL"] }),
    ]);
    const read = ({ x, y }: { x: number; y: number }) =>
        y === 0 && x === 0
            ? cell("t_wall", { furniture: "f_desk" })
            : y === 0 && x === 1
            ? cell("t_window")
            : y === 0 && x === -1
            ? cell("t_floor", { furniture: "f_screen" })
            : undefined;
    const sprites = renderer.sprites({ x: 0, y: 0 }, read);
    expect(sprites).toMatchObject([{ file: "base.png", sx: 0, sy: 0, y: -4, radians: 0, layer: "terrain" }, {
        file: "tall.png",
        sx: 8,
        sy: 0,
        sh: 12,
        y: -4,
        radians: -Math.PI / 2,
        layer: "terrain",
    }, { file: "tall.png", sy: 12, y: -4, layer: "furniture" }]);
    expect(renderer.sprites({ x: 0, y: 0 }, read)).toEqual(sprites);
});

it("resolves each built-in overlay's local sprite indices across its sheets", () => {
    const renderer = new Renderer({
        ...raw,
        config: {
            ...raw.config,
            "tiles-new": [
                ...raw.config["tiles-new"]!,
                { file: "fixtures.png", overlay_start: true, tiles: [{ id: "f_desk", bg: 0, fg: [1] }] },
                { file: "detail.png", tiles: [] },
                { file: "other.png", overlay_start: true, tiles: [{ id: "f_other", fg: 0 }] },
            ],
        },
        atlases: {
            ...raw.atlases,
            "fixtures.png": { width: 8, height: 8, url: "/fixtures" },
            "detail.png": { width: 8, height: 8, url: "/detail" },
            "other.png": { width: 8, height: 8, url: "/other" },
        },
    });
    const files = (furniture: string) =>
        renderer.sprites({ x: 0, y: 0 }, () => cell("t_floor", { furniture })).map(s => s.file);
    expect(files("f_desk")).toEqual(["base.png", "fixtures.png", "detail.png"]);
    expect(files("f_other")).toEqual(["base.png", "other.png"]);
});

it("uses directional frames rather than rotating their bitmaps and follows sprite parents", () => {
    const renderer = new Renderer(raw);
    renderer.definitions.remember([tile("t_floor_child", { parent: "t_floor_alt" })]);
    const edge = renderer.sprites({ x: 0, y: 0 }, ({ y }) => y === 0 ? cell("t_wall") : undefined);
    expect(edge).toMatchObject([{ file: "tall.png", sx: 8, sy: 12, radians: 0 }]);
    const child = renderer.sprites({ x: 0, y: 0 }, () => cell("t_floor_child"));
    expect(child).toMatchObject([{ file: "base.png", sx: 0, sy: 0 }]);
});

it("renders exposed items and the selected vehicle state above the host tile", () => {
    const renderer = new Renderer(raw);
    const visual = { item: "missing", fallback: "f_desk", part: "t_wall", state: "broken", direction: 90 } as const;
    const draw = (access: "exposed" | "adjacent" | "sealed") =>
        renderer.sprites({ x: 0, y: 0 }, () => cell("t_floor", { visual: { ...visual, access } }));
    expect(draw("exposed").map(s => s.layer)).toEqual(["terrain", "item", "vehicle"]);
    for (const access of ["adjacent", "sealed"] as const) {
        expect(draw(access).map(s => s.layer)).toEqual(["terrain", "vehicle"]);
    }
    expect(draw("exposed").at(-1)?.radians).toBe(-Math.PI);
});
