import assert from "node:assert/strict";
import { randomUUID } from "node:crypto";
import { readFile, rm } from "node:fs/promises";
import { test } from "node:test";
import { parse } from "../../scripts/browser-client.mjs";
import { captureState, checkAssertion, compareCaptures, writeCapture } from "../../scripts/browser-state.mjs";

const position = { x: 10, y: -4, z: -1 };
const otherPosition = { x: 11, y: -4, z: -1 };
const fixture = () => ({
    schema_version: 1,
    game: { world: "fixture", character_id: 1 },
    requested_categories: ["inventory", "map", "missions", "world"],
    selectors: { tiles: [position], variables: [] },
    turn: 24,
    dimension: "main",
    player_position: position,
    inventory: { items: [{ id: "fixture_a", count: 1 }, { id: "fixture_b", count: 2 }] },
    map: [{ position, terrain: "t_fixture_closed", door: "closed" }],
    missions: [{ id: "mission_fixture", instance_id: 2, status: "active" }],
    world: { turn: 24, weather: "weather_fixture" },
});

test("capture sends only read-only selectors and keeps metadata from the same request", async () => {
    const { state } = parse("game", ["state", "--include", "map,player", "--at", "10,-4,-1", "--var", "fixture", "--output", "out/a.json"]);
    const result = await captureState(async (command, args) => {
        assert.equal(command, "game");
        const [operation, payload] = args.wire.split("\n");
        assert.equal(operation, "state");
        assert.deepEqual(JSON.parse(payload), { include: ["player", "map"], tiles: [position], variables: ["fixture"] });
        return { runtime: "gameplay", game: { world: "fixture" }, artifact_identity: { loaded: { data: "a" } }, turn: 24, player_position: position };
    }, state);
    assert.deepEqual(result.requested_categories, ["player", "map"]);
    assert.deepEqual(result.artifact_identity.loaded, { data: "a" });
    for (const args of [
        ["--include", "map"],
        ["--at", "10,-4,-1"],
        ["--include", "map", "--at", "10,-4,-11"],
        ["--include", "player", "--npc", "unrelated"],
    ]) {
        assert.throws(() => parse("game", ["state", ...args]));
    }
});

test("comparison ignores order and scoped transients but detects gameplay changes", () => {
    const before = fixture();
    const after = fixture();
    after.inventory.items.reverse();
    after.inventory.items[0].count++;
    after.map[0].door = "open";
    after.map[0].terrain = "t_fixture_open";
    after.missions[0].status = "completed";
    after.turn++;
    after.world.turn++;
    assert.deepEqual(compareCaptures(before, after, ["turn", "world.turn"]), {
        changes: [
            "inventory.items.fixture_b.count: 2 -> 3",
            'missions.mission_fixture#2.status: "active" -> "completed"',
            'map.10,-4,-1.door: "closed" -> "open"',
            'map.10,-4,-1.terrain: "t_fixture_closed" -> "t_fixture_open"',
        ],
        warnings: [],
    });
});

test("comparison does not report a removal for unobserved positions or categories", () => {
    const before = fixture();
    const after = fixture();
    after.requested_categories = ["map"];
    after.selectors.tiles = [otherPosition];
    after.map = [{ position: otherPosition, unavailable: "outside active map" }];
    const { changes, warnings } = compareCaptures(before, after);
    assert.deepEqual(changes, []);
    assert.ok(warnings.some((entry) => entry.includes("missions unavailable")));
    assert.ok(warnings.some((entry) => entry.includes("map.10,-4,-1 unavailable")));
});

test("assertions report expected and actual values without treating missing data as success", () => {
    const state = fixture();
    const mission = parse("assert", ["mission", "mission_fixture", "--status", "completed"]);
    const inventory = parse("assert", ["inventory", "fixture_b", "--count-at-least", "2"]);
    const terrain = parse("assert", ["terrain", "--at", "11,-4,-1", "--id", "t_fixture_closed"]);
    assert.throws(() => checkAssertion(state, mission), /expected "completed"; actual "active"/);
    assert.match(checkAssertion(state, inventory), /count: 2/);
    assert.throws(() => checkAssertion(state, terrain), /expected "t_fixture_closed"; actual unavailable/);
    state.requested_categories = ["missions"];
    assert.throws(() => checkAssertion(state, inventory), /expected at least 2; actual unavailable/);
    state.missions.push({ id: mission.id, instance_id: 3, status: "completed" });
    assert.throws(() => checkAssertion(state, mission), /actual \["active","completed"\]/);
});

test("writing a second capture does not overwrite the first observation", async (t) => {
    const directory = `out/browser/state-test-${randomUUID()}`;
    const file = `${directory}/before.json`;
    t.after(() => rm(directory, { recursive: true, force: true }));
    const before = fixture();
    const after = { ...before, turn: before.turn + 1 };
    await writeCapture(file, before);
    await assert.rejects(writeCapture(file, after), /Capture already exists/);
    assert.deepEqual(JSON.parse(await readFile(file, "utf8")), before);
});
