import { describe, expect, it } from "vitest";
import type { GeneratedMap, Position } from "../src/generated";
import { matchesTrace, parseTrace, reproduceTrace } from "../src/generated-provenance";

const origin: Position = [-1, 2, -1];
const generation = {
    location: "sample",
    origin,
    mode: "forced",
    runtime: "native",
    revision: "test",
    dimension: "earth",
    seed: 42,
    rotation: 90,
    turn: 0,
    settings: { ITEM_SPAWNRATE: 1 },
};
const map: GeneratedMap = {
    generation,
    origin,
    floors: new Map(),
    bounds: [-24, 48, -1, 71],
    capturedEntities: new Map(),
};
const events = [{ sequence: 7, position: [-3, 51, 0], category: "terrain", value: "t_wall", symbol: "#" }, {
    sequence: 12,
    position: [-3, 51, 0],
    category: "terrain",
    previous: "t_wall",
    value: "t_floor",
}];
const companion = { format_version: 1, generation, dropped: 2, events };

describe("mapgen trace attachment", () => {
    it("indexes only recorded absolute squares and checks that map metadata matches", () => {
        const trace = parseTrace(JSON.stringify(companion));
        expect(trace.byPosition.get("-3,51,0")).toEqual(events);
        expect(trace.byPosition.has("-3,51,-1")).toBe(false);
        expect(matchesTrace(map, trace)).toBe(true);
        expect(matchesTrace({ ...map, generation: { ...generation, rotation: 180 } }, trace)).toBe(false);
        expect(reproduceTrace(map, [-3, 51, 0])).toContain("--rotation 90 --at=21,3,1");
        expect(reproduceTrace({ ...map, generation: { ...generation, runtime: "browser" } }, [-3, 51, 0]))
            .toBeUndefined();
    });

    it("rejects reordered operations instead of displaying a misleading overwrite history", () => {
        expect(() => parseTrace(JSON.stringify({ ...companion, events: [...events].reverse() }))).toThrow(
            "out-of-order",
        );
    });
});
