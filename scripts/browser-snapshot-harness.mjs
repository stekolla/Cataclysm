import { randomUUID } from "node:crypto";
import { readFile } from "node:fs/promises";
import {
    snapshotFileLimit,
    snapshotSizeLimit,
    snapshotStore,
    validateSnapshotContext,
    validateSnapshotGame,
} from "./browser-snapshot.mjs";

const saveRoot = "/userdata/save";
const restoreWarnings = (saved, current) => ["wasm_engine", "game_data"].flatMap((key) => {
    const label = key === "wasm_engine" ? "WASM engine" : "Game data";
    const previous = saved?.loaded?.[key]?.artifact_fingerprint;
    const actual = current?.loaded?.[key]?.artifact_fingerprint;
    if (!previous || !actual) return [`${label} identity could not be verified against the snapshot.`];
    if (previous !== actual) return [`${label} differs from the snapshot; restoration is allowed for compatible saves.`];
    return [];
});

export function browserSnapshots({ engine, page, reload, artifacts, artifactWarnings = () => [], store = snapshotStore() }) {
    let active;

    async function create(args) {
        await store.assertAvailable(args.name);
        const {
            world_path: path, other_save_paths: other,
            ...game
        } = await engine("snapshot-save");
        validateSnapshotGame(game);
        if (path !== `${saveRoot}/${game.world}` || !Array.isArray(other) ||
            other.some((entry) => typeof entry !== "string" || entry.includes("/"))) {
            throw new Error("The active world is not in the isolated browser save directory.");
        }
        const context = active?.world === game.world ? active.context : null;
        const artifactIdentity = await artifacts();
        const browser = page();
        try {
            // Read one committed IndexedDB view, never the live SQLite or Chromium profile files.
            const files = await browser.evaluate(async ({ prefix, other, limit, maxFiles }) => {
                const db = await new Promise((resolve, reject) => {
                    IDBFS.getDB("/userdata", (error, handle) => error ? reject(error) : resolve(handle));
                });
                const objects = new Map();
                const files = [];
                let size = 0;
                await new Promise((resolve, reject) => {
                    const transaction = db.transaction(IDBFS.DB_STORE_NAME, "readonly");
                    const request = transaction.objectStore(IDBFS.DB_STORE_NAME).openCursor(
                        IDBKeyRange.bound(prefix, `${prefix}\uffff`),
                    );
                    transaction.oncomplete = resolve;
                    transaction.onabort = () => reject(transaction.error ?? new Error("Could not read persisted browser saves."));
                    request.onsuccess = () => {
                        try {
                            const cursor = request.result;
                            if (!cursor) return;
                            const path = cursor.key.slice(prefix.length);
                            const { mode, contents } = cursor.value;
                            if (other.some((player) => path.startsWith(`${player}.`)) || FS.isDir(mode)) {
                                cursor.continue();
                                return;
                            }
                            if (!FS.isFile(mode) || !(contents instanceof Uint8Array)) {
                                throw new Error(`Unexpected entry in browser world saves: ${path}.`);
                            }
                            size += contents.byteLength;
                            if (size > limit || files.length >= maxFiles) throw new Error("Browser world exceeds snapshot limits (512 MiB or 4096 files).");
                            files.push({ path, size: contents.byteLength });
                            objects.set(path, contents);
                            cursor.continue();
                        } catch (error) {
                            transaction.abort();
                            reject(error);
                        }
                    };
                });
                globalThis.__cataBrowserGameplay.snapshotFiles = objects;
                return files;
            }, { prefix: `${path}/`, other, limit: snapshotSizeLimit, maxFiles: snapshotFileLimit });
            const result = await store.create(args.name, { ...args, game, context, artifactIdentity, files },
                async (path, offset, length) => {
                    const data = await browser.evaluate(({ path, offset, length }) => {
                        const bytes = globalThis.__cataBrowserGameplay.snapshotFiles.get(path).subarray(offset, offset + length);
                        let text = "";
                        for (let i = 0; i < bytes.length; i += 8192) {
                            text += String.fromCharCode(...bytes.subarray(i, i + 8192));
                        }
                        return btoa(text);
                    }, { path, offset, length });
                    return Buffer.from(data, "base64");
                });
            const { files: entries, ...metadata } = result;
            return { ...metadata, files: entries.length, warnings: artifactWarnings(artifactIdentity) };
        } finally {
            await browser.evaluate(() => { delete globalThis.__cataBrowserGameplay.snapshotFiles; }).catch(() => {});
        }
    }

    async function restore(args) {
        if (!args.discard) throw new Error("Restoring discards unsaved gameplay. Specify --discard.");
        const record = await store.info(args.name);
        const world = `snapshot-${randomUUID().replaceAll("-", "")}`;
        const staging = `${saveRoot}/.${world}`;
        const target = `${saveRoot}/${world}`;
        let staged = false;
        await reload();
        active = undefined;
        const browser = page();
        try {
            await browser.evaluate(({ staging, target }) => {
                if (FS.analyzePath(target).exists) throw new Error("Restore would overwrite an existing browser world.");
                FS.mkdir(staging, 0o700);
            }, { staging, target });
            staged = true;
            await store.read(record, (path, offset, bytes) =>
                browser.evaluate(({ path, offset, base64 }) => {
                    const decoded = Uint8Array.from(atob(base64), (character) => character.charCodeAt(0));
                    FS.mkdirTree(path.slice(0, path.lastIndexOf("/")));
                    if (offset === 0 && FS.analyzePath(path).exists) throw new Error(`Duplicate restore file ${path}.`);
                    const stream = FS.open(path, offset === 0 ? "w" : "r+");
                    try {
                        const written = FS.write(stream, decoded, 0, decoded.byteLength, offset);
                        if (written !== decoded.byteLength) throw new Error(`Could not restore browser save file ${path}.`);
                    } finally {
                        FS.close(stream);
                    }
                }, { path: `${staging}/${path}`, offset, base64: bytes.toString("base64") }));
            await browser.evaluate(async ({ staging, target }) => {
                if (FS.analyzePath(target).exists) throw new Error("Restore would overwrite an existing browser world.");
                FS.rename(staging, target);
                if (!(await flushBrowserSaves())) {
                    FS.rename(target, staging);
                    throw new Error("Could not persist the restored snapshot to browser storage.");
                }
            }, { staging, target });
            staged = false;
        } finally {
            if (staged) {
                await browser.evaluate((directory) => {
                    function remove(path) {
                        for (const name of FS.readdir(path)) {
                            if (name === "." || name === "..") continue;
                            const child = `${path}/${name}`;
                            if (FS.isDir(FS.lstat(child).mode)) remove(child);
                            else FS.unlink(child);
                        }
                        FS.rmdir(path);
                    }
                    if (FS.analyzePath(directory).exists) remove(directory);
                }, staging).catch(() => {});
            }
        }

        const identity = await artifacts();
        const warnings = [...restoreWarnings(record.artifactIdentity, identity), ...artifactWarnings(identity)];
        const { inspection, ...scenarioContext } = record.context ?? {};
        const state = await engine(`snapshot-load\n${JSON.stringify({
            world,
            character_id: record.game.character_id,
            save_version: record.game.save_version,
            inspection: inspection ? { ...inspection.site, dimension: inspection.dimension } : undefined,
        })}`);
        if (state.world !== world || state.seed !== record.game.seed ||
            state.character_id !== record.game.character_id || state.save_path !== record.game.save_path) {
            throw new Error("The browser did not load the expected snapshot world and character.");
        }
        if (state.player.dimension !== record.game.player.dimension ||
            ["x", "y", "z"].some((axis) => state.player.position[axis] !== record.game.player.position[axis])) {
            warnings.push("Player position or dimension after normal loading differs from the snapshot metadata.");
        }
        const context = record.context ? scenarioContext : null;
        active = { world, snapshot: args.name, context };
        if (inspection) {
            if (state.inspection_site_matches) {
                try {
                    await installPoints(engine, inspection);
                    context.inspection = inspection;
                } catch (error) {
                    warnings.push(`Could not restore scenario inspection points: ${error.message}`);
                }
            } else {
                warnings.push("Inspection points were not restored: their site or dimension did not match.");
            }
        }
        return {
            restored: args.name, original_world: record.game.world, saved_turn: record.game.turn, state,
            context, artifactIdentity: identity, warnings,
        };
    }

    return {
        async dispatch(args) {
            if (args.action === "create") return create(args);
            if (args.action === "restore") return restore(args);
            throw new Error("Invalid browser snapshot operation.");
        },
        clear() { active = undefined; },
        setScenario(world, raw) {
            try {
                active = { world, context: validateSnapshotContext(raw) };
            } catch (error) {
                active = { world, context: validateSnapshotContext({ scenario: raw.scenario }) };
                return error.message;
            }
            return undefined;
        },
        status() { return { scenario: active?.context?.scenario, snapshot: active?.snapshot }; },
    };
}

async function installPoints(engine, { dimension, points }) {
    const helper = await readFile("tests/browser/scenarios/_scenario.lua", "utf8");
    const positions = Object.entries(points).map(([name, { x, y, z }]) =>
        `[${JSON.stringify(name)}]={x=${x},y=${y},z=${z}}`).join(",");
    await engine(`lua
local _, _, restore = (function(...)\n${helper}\nend)(harness, {})
restore({ dimension = ${JSON.stringify(dimension)}, points = { ${positions} } })
return true`);
}
