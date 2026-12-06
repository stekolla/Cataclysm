import { expect, it } from "vitest";
import { key, omtKey, parseGenerated } from "../src/generated";
import { compareGenerated } from "../src/generated-comparison";
import { screenshotExtent } from "../src/generated-render";

const tile = { position: [-25, 47, 0], terrain: "t_concrete", furniture: "f_null", passable: false };
const base = {
    format_version: 1,
    generation: { seed: 123 },
    bounds: { min: [-25, 47, -2], max: [0, 49, 0] },
    floors: [{ z: 0, tiles: [tile] }, { z: -2, tiles: [] }],
};

it("preserves sparse layers, absolute coordinates, and independent segment and entity positions", () => {
    const result = parseGenerated(
        JSON.stringify({
            ...base,
            floors: [{ z: 0, tiles: [{ ...tile, door: "locked", vertical: ["down"] }] }, base.floors[1]],
            segments: [{ position: [-2, 1, 0], terrain: "building" }],
            roads: [{ position: [-60, 36, 0], terrain: "road_ns" }],
            deferred_spawns: [{ position: [-25, 47, 0], id: "spawn", count: 5 }],
            monsters: [{ position: [-25, 47, 0], id: "creature" }],
            items: [{ position: [0, 49, -2], id: "object" }],
        }),
    );
    expect([...result.floors.keys()]).toEqual([0, -2]);
    const ground = result.floors.get(0)!;
    expect(ground.segments.get(omtKey(-25, 47))?.terrain).toBe("building");
    expect(ground.roads.get(omtKey(-60, 36))?.position).toEqual([-60, 36, 0]);
    expect(ground.tiles.get(key(-25, 47))).toMatchObject({
        passable: false,
        door: "locked",
        vertical: { labels: ["down"] },
    });
    expect(ground.tiles.has(key(-24, 47))).toBe(false);
    expect(ground.entities.get(key(-25, 47))).toMatchObject([{ id: "creature" }, { id: "spawn", count: 5 }]);
    expect(result.floors.get(-2)?.entities.get(key(0, 49))).toMatchObject([{ id: "object" }]);
});

it.each([
    [{ ...base, format_version: 2 }, /format_version/],
    [{ ...base, bounds: { min: [10, 0, -2], max: [0, 49, 0] } }, /bounds/],
    [{ ...base, floors: [{ z: 0, tiles: [tile, tile] }] }, /duplicate tile/],
    [{ ...base, floors: [{ z: -2, tiles: [tile] }] }, /containing floor/],
    [{ ...base, floors: [{ z: 0, tiles: [{ ...tile, position: [-26, 47, 0] }] }] }, /outside map-square bounds/],
    [{ ...base, floors: [{ z: 0, tiles: [{ ...tile, passable: "yes" }] }] }, /passable/],
    [{ ...base, items: {} }, /items/],
    [{ ...base, deferred_spawns: [{ id: "spawn", position: [-25, 47, 0], count: 0 }] }, /positive count/],
])("rejects invalid export records", (document, error) => {
    expect(() => parseGenerated(JSON.stringify(document))).toThrow(error);
});

it("does not expand coordinate bounds into cells and validates inclusive screenshot crops", () => {
    const world = parseGenerated(
        JSON.stringify({ ...base, bounds: { min: [-2_147_483_648, 47, -2], max: [2_147_483_647, 49, 0] } }),
    );
    expect(world.floors.get(0)?.tiles.size).toBe(1);
    expect(screenshotExtent(world.bounds, [2_147_483_647, 49, 2_147_483_647, 49])).toEqual([
        2_147_483_647,
        49,
        2_147_483_647,
        49,
    ]);
    expect(() => screenshotExtent(world.bounds, [-25, 49, -26, 49])).toThrow(/ordered/);
    expect(() => screenshotExtent(world.bounds, [-25, 46, -25, 49])).toThrow(/within/);
});

it("aligns facility origins and keeps missing coverage distinct from a footprint change", () => {
    const a = parseGenerated(
        JSON.stringify({
            ...base,
            generation: { origin: [-2, 1, 0], runtime: "native" },
            floors: [{ z: 0, tiles: [{ ...tile, door: "closed" }, { ...tile, position: [0, 49, 0] }] }],
            coverage: { unavailable_segments: [[-2, 1, -2]] },
            deferred_spawns: [{ position: tile.position, id: "same_id", count: 1 }],
            items: [{ position: tile.position, id: "object" }],
        }),
    );
    const b = parseGenerated(
        JSON.stringify({
            ...base,
            generation: { origin: [-1, 1, 1], runtime: "browser" },
            bounds: { min: [-1, 47, -1], max: [0, 49, 1] },
            floors: [{ z: 1, tiles: [{ ...tile, position: [-1, 47, 1], door: "open", passable: true }] }],
            coverage: { unavailable_segments: [[-1, 1, -1]], monsters: "active" },
            monsters: [{ position: [-1, 47, 1], id: "same_id" }],
            items: [],
        }),
    );
    expect(compareGenerated(a, b, "absolute").footprintMatches).toBe(false);
    const compare = compareGenerated(a, b, "relative");
    expect(compare.offset).toEqual([-24, 0, -1]);
    expect([...compare.floors.keys()]).toEqual([0, -2]);
    expect(compare.difference(0).changes.get("-25,47")).toEqual(["door", "structure", "entities"]);
    expect(compare.difference(0).changes.get("0,49")).toEqual(["removed"]);
    expect(compare.difference(-2).floor.unavailable.get("-2,1")).toEqual([-2, 1, -2]);
    expect([...compare.commonEntities]).toEqual(["items"]);
});
