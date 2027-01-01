import assert from "node:assert/strict";
import { test } from "node:test";
import { parse, parseReplay } from "../../scripts/browser-client.mjs";

test("scenario keeps the legacy positional variant and default seed", () => {
    assert.deepEqual(parse("scenario", ["robotics-location", "robotics_manufacturing_plant_SW_east"]), {
        name: "robotics-location", variant: "robotics_manufacturing_plant_SW_east", seed: 12345, setup: {},
    });
    assert.deepEqual(parse("scenario", ["--list"]), { list: true });
});

test("a temporary scenario accepts a host path and reproducible setup options", () => {
    assert.deepEqual(parse("scenario", [
        "--file", "out/browser/my scenario.lua", "--seed", "4294967295",
        "--location", "s_robotics_showroom", "--rotation", "90", "--floor", "-1",
        "--start", "sales-floor", "sample",
    ]), {
        file: "out/browser/my scenario.lua", variant: "sample", seed: 4294967295,
        setup: { location: "s_robotics_showroom", rotation: "east", floor: -1, start: "sales-floor" },
    });
});

test("inspection commands cannot be mixed with scenario setup", () => {
    assert.deepEqual(parse("scenario", ["points"]), { points: true });
    assert.deepEqual(parse("scenario", ["goto", "loading_dock"]), { point: "loading_dock" });
    assert.throws(() => parse("scenario", ["goto", "entrance", "--seed", "1"]));
    assert.throws(() => parse("scenario", ["goto", "name\nreturn 1"]));
});

test("city settings are separate from Lua setup and checked before world creation", () => {
    const { settings, setup } = parse("scenario", [
        "--file", "night.lua", "--city-size", "4", "--city-spacing", "5", "--start", "entrance",
    ]);
    assert.deepEqual(settings, { CITY_SIZE: 4, CITY_SPACING: 5 });
    assert.deepEqual(setup, { start: "entrance" });
    assert.throws(() => parse("scenario", ["robotics-location", "--city-size", "13"]));
    assert.throws(() => parse("scenario", ["robotics-location", "--city-spacing", "2.5"]));
});

test("scenario rejects ambiguous and invalid setup arguments", () => {
    for (const args of [
        ["--file"],
        ["--list", "--seed", "0"],
        ["robotics-combat-sandbox", "grocery_bot"],
        ["robotics-location", "--location", "--start", "entrance"],
        ["robotics-location", "--location", "../a.lua"],
        ["robotics-location", "--seed", "0", "--seed", "1"],
        ["robotics-location", "--seed", "4294967296"],
        ["robotics-location", "--rotation", "45"],
        ["robotics-location", "--floor", "0.5"],
        ["robotics-location", "--start", "a b"],
    ]) {
        assert.throws(() => parse("scenario", args), `should reject ${args.join(" ")}`);
    }
});

function findReport() {
    const generation = { mode: "natural", location: "test_site", seed: 19 };
    const origin = [-2, 3, 0];
    return {
        format_version: 1,
        generation,
        matches: [{ position: origin, segments: 2 }],
        map: {
            format_version: 1,
            generation: { ...generation, origin },
            segments: [
                { position: [-3, 3, -1], terrain: "test_basement" },
                { position: [-3, 3, 0], terrain: "test_ground_west" },
            ],
            floors: [{ z: 0, tiles: [] }],
        },
    };
}

test("replay uses exact coordinates and sends only overmap data to the harness", () => {
    assert.deepEqual(parse("scenario", ["replay", "path with spaces.json"]), { replayFile: "path with spaces.json" });
    assert.throws(() => parse("scenario", ["replay", "report.json", "--seed", "7"]));
    const report = findReport();
    report.map.generation.settings = { CITY_SIZE: 4, CITY_SPACING: 5, SPAWN_DENSITY: 1 };
    assert.deepEqual(parseReplay(JSON.stringify(report)), {
        seed: 19, origin: [-2, 3, 0], landing: [-3, 3, 0], location: "test_site", segments: report.map.segments,
        settings: { CITY_SIZE: 4, CITY_SPACING: 5 },
    });
});

test("replay rejects unusable reports before starting a new world", () => {
    for (const modify of [
        (report) => delete report.map.segments,
        (report) => report.map.generation.mode = "forced",
        (report) => report.matches[0].position = [0, 0, 0],
        (report) => report.map.segments.pop(),
        (report) => report.map.segments[1] = report.map.segments[0],
        (report) => report.map.segments[0].terrain = "bad_terrain\n",
    ]) {
        const report = findReport();
        modify(report);
        assert.throws(() => parseReplay(JSON.stringify(report)));
    }
});

test("browser map export accepts one bounded selection and requires an output", () => {
    assert.deepEqual(parse("game", ["export", "--output", "current.json"]), { wire: "export\n{}" });
    assert.deepEqual(parse("game", ["export", "--radius", "3", "--output", "nearby.json"]), {
        wire: 'export\n{"radius":3}',
    });
    assert.deepEqual(parse("game", ["export", "--output", "map.json", "--footprint", "find report.json"]), {
        footprintFile: "find report.json",
    });
    for (const args of [
        ["--site"],
        ["--site", "--radius", "0", "--output", "map.json"],
        ["--radius", "4", "--output", "map.json"],
        ["--output", "map.json", "--output", "other.json"],
    ]) {
        assert.throws(() => parse("game", ["export", ...args]));
    }
});

test("browser input timing is opt-in and preserves sequence order and delay", () => {
    assert.equal(Boolean(parse("press", ["i"]).timing), false);
    assert.deepEqual(parse("press", ["i", "--timing"]), { keys: ["i"], timing: true });
    assert.deepEqual(parse("sequence", ["Right", "Escape", "--delay", "15", "--timing"]), {
        keys: ["Right", "Escape"], delay: 15, timing: true,
    });
    assert.throws(() => parse("press", ["--timing"]));
    assert.throws(() => parse("sequence", ["--timing", "--timing", "i"]));
});
