import assert from "node:assert/strict";
import { randomUUID } from "node:crypto";
import { readdir, rm, symlink, writeFile } from "node:fs/promises";
import { join } from "node:path";
import test from "node:test";
import { parse } from "../../scripts/browser-client.mjs";
import { browserSnapshots } from "../../scripts/browser-snapshot-harness.mjs";
import { snapshotStore, validateSnapshotContext } from "../../scripts/browser-snapshot.mjs";

function fixture(t) {
    const directory = `out/browser/snapshot-test-${randomUUID()}`;
    t.after(() => rm(directory, { recursive: true, force: true }));
    const game = {
        world: "Example", character_id: "Visitor", save_path: "#VmlzaXRvcg==", save_version: 29,
        seed: 123, turn: 42, player: { name: "Visitor", dimension: "", position: { x: -12, y: 21, z: 0 } },
    };
    const data = new Map(Object.entries({
        "master.gsav": Buffer.from("master"),
        "map.sqlite3": Buffer.from("map"),
        "worldoptions.json": Buffer.from("{}"),
        [`${game.save_path}.sav`]: Buffer.from("# version 29\n{}"),
        "dimensions/x/region": Buffer.from(""),
    }));
    const files = [...data].map(([path, value]) => ({ path, size: value.length }));
    return {
        directory, data, store: snapshotStore(directory),
        input: { description: "Before an interaction", game, files },
        read: async (path, start, length) => data.get(path).subarray(start, start + length),
    };
}

test("snapshot restore needs explicit discard permission and uses a local name", () => {
    assert.throws(() => parse("snapshot", ["restore", "ready"]), /without saving/);
    assert.throws(() => parse("snapshot", ["delete", "../ready"]), /name/i);
    assert.deepEqual(parse("snapshot", ["restore", "ready", "--discard"]), {
        action: "restore", name: "ready", discard: true,
    });
});

test("a completed snapshot can be read repeatedly without changing its contents", async (t) => {
    const { directory, data, input, read, store } = fixture(t);
    const saved = await store.create("ready", input, read);
    assert.equal(saved.game.character_id, input.game.character_id);
    assert.equal((await store.list())[0].name, "ready");
    await assert.rejects(store.create("ready", input, read), /already exists/);
    const reopened = snapshotStore(directory);
    for (let i = 0; i < 2; i++) {
        assert.deepEqual(await reopened.info("ready"), saved);
        const payload = new Map();
        await reopened.read(saved, (path, _, bytes) => payload.set(path, bytes));
        assert.deepEqual(payload, data);
    }
    await reopened.delete("ready");
    assert.deepEqual(await reopened.list(), []);
});

test("missing and interrupted saves are not published", async (t) => {
    const { directory, input, read, store } = fixture(t);
    const missing = input.files.filter((entry) => entry.path !== "map.sqlite3");
    await assert.rejects(store.create("missing", { ...input, files: missing }, read), /missing.+map.sqlite3/);
    await assert.rejects(store.create("interrupted", input, () => Buffer.alloc(0)), /Incomplete browser save/);
    assert.deepEqual(await store.list(), []);
    assert.deepEqual(await readdir(directory), []);
});

test("a failed engine save cannot be copied and an invalid snapshot never reloads the active game", async () => {
    const harness = browserSnapshots({
        engine: async () => { throw new Error("Could not persist active save"); },
        page: () => assert.fail("Must not read browser files after a failed save"),
        reload: () => assert.fail("Must not discard gameplay for an invalid snapshot"),
        store: {
            assertAvailable: async () => {},
            info: async () => { throw new Error("Invalid snapshot"); },
            create: () => assert.fail("Must not publish a failed save"),
        },
    });
    await assert.rejects(harness.dispatch({ action: "create", name: "invalid" }), /Could not persist active save/);
    await assert.rejects(harness.dispatch({ action: "restore", name: "invalid", discard: true }), /Invalid snapshot/);
});

test("invalid paths and modified world files are rejected", async (t) => {
    const { directory, input, read, store } = fixture(t);
    const files = [...input.files, { path: "map/../../escape", size: 1 }];
    await assert.rejects(store.create("escape", { ...input, files }, read), /Invalid.+world file/);
    await store.create("ready", input, read);
    await writeFile(join(directory, "ready/world/map.sqlite3"), "bad");
    await assert.rejects(store.info("ready"), /checksum mismatch/);
    const file = join(directory, "ready/world/map.sqlite3");
    await rm(file);
    await symlink("master.gsav", file);
    await assert.rejects(store.info("ready"), /Invalid snapshot file/);
});

test("inspection point metadata is bounded to the recorded site and floor range", () => {
    const site = { terrain_id: "example", position: { x: -2, y: 1, z: 0 } };
    const inspection = { dimension: "", site, points: { entry: { x: -45, y: 27, z: 0 } } };
    const context = { scenario: "example", inspection };
    assert.deepEqual(validateSnapshotContext(context), context);
    assert.throws(() => validateSnapshotContext({
        ...context, inspection: { ...inspection, points: { entry: { x: 9000, y: 27, z: 0 } } },
    }), /inspection points/);
});
