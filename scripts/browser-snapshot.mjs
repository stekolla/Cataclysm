import { createHash, randomUUID } from "node:crypto";
import { constants } from "node:fs";
import { lstat, mkdir, open, readdir, rename, rm, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { pathToFileURL } from "node:url";

const root = "out/browser/snapshots";
const snapshotName = /^[a-z0-9]+(?:[-_][a-z0-9]+)*$/;
const pointName = /^[A-Za-z0-9]+(?:[-_][A-Za-z0-9]+)*$/;
const safePart = /^[^/\\:\p{Cc}]+$/u;
export const snapshotChunk = 1024 * 1024;
export const snapshotFileLimit = 4096;
export const snapshotSizeLimit = 512 * snapshotChunk;

export function parseSnapshot(args) {
    const [action, name, option, description] = args;
    if (action === "list" && args.length === 1) return { action };
    if (!name || name.length > 64 || !snapshotName.test(name)) {
        throw new Error("Snapshot name must use lowercase ASCII letters and numbers, optionally separated by - or _ (up to 64 characters).");
    }
    if ((action === "info" || action === "delete") && args.length === 2) return { action, name };
    if (action === "create" && (args.length === 2 ||
        (args.length === 4 && option === "--description" && description.length <= 2000 && !/\p{Cc}/u.test(description)))) {
        return { action, name, description: description ?? "" };
    }
    if (action === "restore") {
        if (args.length === 3 && option === "--discard") return { action, name, discard: true };
        throw new Error("Restoring reloads the game without saving and discards unsaved gameplay. Use snapshot restore NAME --discard to proceed.");
    }
    throw new Error("Use snapshot create NAME [--description TEXT], list, info NAME, restore NAME --discard, or delete NAME.");
}

function requireSnapshotName(name) {
    parseSnapshot(["info", name]);
}

function part(value) {
    return typeof value === "string" && value.length <= 255 && safePart.test(value) &&
        value !== "." && value !== ".." && !/[ .]$/.test(value);
}

function position(value) {
    return value && Number.isSafeInteger(value.x) && Math.abs(value.x) <= 24_000_000 &&
        Number.isSafeInteger(value.y) && Math.abs(value.y) <= 24_000_000 &&
        Number.isInteger(value.z) && Math.abs(value.z) <= 10;
}

export function validateSnapshotContext(context) {
    if (context === null || context === undefined) return null;
    const { scenario, location, inspection } = context;
    if (typeof scenario !== "string" || scenario.length > 128 || !pointName.test(scenario) ||
        (location !== undefined && (typeof location !== "string" || !/^[A-Za-z0-9_.:-]{1,128}$/.test(location)))) {
        throw new Error("Invalid snapshot scenario context.");
    }
    if (inspection !== undefined) {
        const { dimension, site, points } = inspection;
        if (typeof dimension !== "string" || !/^[A-Za-z0-9_.:-]{0,128}$/.test(dimension) ||
            !position(site?.position) || Math.abs(site.position.x) > 1_000_000 || Math.abs(site.position.y) > 1_000_000 ||
            typeof site.terrain_id !== "string" || !/^[A-Za-z0-9_.:-]{1,128}$/.test(site.terrain_id) ||
            !points || typeof points !== "object" || Array.isArray(points) || !Object.keys(points).length ||
            Object.keys(points).length > 128 || Object.entries(points).some(([name, point]) =>
                name.length > 128 || !pointName.test(name) || !position(point) ||
                Math.abs(point.x - site.position.x * 24) > 240 ||
                Math.abs(point.y - site.position.y * 24) > 240)) {
            throw new Error("Invalid snapshot inspection points or location.");
        }
    }
    return context;
}

export function validateSnapshotGame(game) {
    const { world, character_id, save_path, save_version, seed, player, turn } = game ?? {};
    if (!part(world) || typeof character_id !== "string" || !character_id || character_id.length > 255 ||
        /\p{Cc}/u.test(character_id) || !part(save_path) || !Number.isInteger(save_version) || save_version <= 0 ||
        !Number.isInteger(seed) || seed < 0 || seed > 4294967295 ||
        typeof player?.name !== "string" || typeof player.dimension !== "string" || !position(player.position) ||
        !Number.isSafeInteger(turn)) {
        throw new Error("Invalid snapshot world or character metadata.");
    }
    return game;
}

export function validateSnapshotFiles(files, game, requireHash = false) {
    if (!Array.isArray(files) || !files.length || files.length > snapshotFileLimit) {
        throw new Error("Snapshot must contain 1 to 4096 files.");
    }
    const paths = new Map();
    let total = 0;
    for (const { path, size, sha256 } of files) {
        if (typeof path !== "string" || path.length > 512 || !path.split("/").every(part) ||
            /-(?:journal|shm|wal)$/.test(path) || paths.has(path.toLowerCase()) || !Number.isSafeInteger(size) ||
            size < 0 || (requireHash && (typeof sha256 !== "string" || !/^[a-f0-9]{64}$/.test(sha256)))) {
            throw new Error(`Invalid, duplicate or uncommitted world file: ${JSON.stringify(path)}.`);
        }
        paths.set(path.toLowerCase(), { path, size });
        total += size;
    }
    if (total > snapshotSizeLimit) throw new Error("Snapshot world exceeds 512 MiB.");
    for (const { path } of files) {
        const components = path.toLowerCase().split("/");
        if (components.some((_, index) => index > 0 && paths.has(components.slice(0, index).join("/")))) {
            throw new Error(`Snapshot file conflicts with a directory: ${path}.`);
        }
    }
    for (const path of ["master.gsav", "map.sqlite3", "worldoptions.json", `${game.save_path}.sav`]) {
        const entry = paths.get(path.toLowerCase());
        if (entry?.path !== path || !entry.size) throw new Error(`Snapshot is missing the required world file ${path}.`);
    }
}

async function assertDirectory(path, create = false) {
    if (create) {
        try {
            await mkdir(path, { mode: 0o700 });
        } catch (error) {
            if (error.code !== "EEXIST") throw error;
        }
    }
    if (!(await lstat(path)).isDirectory()) throw new Error(`Expected a real snapshot directory: ${path}.`);
}

async function assertParents(path, create) {
    const parent = dirname(path);
    if (path === "." || path === parent) return;
    await assertParents(parent, create);
    await assertDirectory(path, create);
}

async function readRegular(file, limit, consume) {
    const info = await lstat(file);
    if (!info.isFile() || info.size > limit) throw new Error(`Invalid snapshot file: ${file}.`);
    const handle = await open(file, constants.O_RDONLY | constants.O_NOFOLLOW | constants.O_NONBLOCK);
    try {
        const opened = await handle.stat();
        if (!opened.isFile() || opened.size !== info.size) throw new Error(`Snapshot file changed: ${file}.`);
        return await consume(handle, opened.size);
    } finally {
        await handle.close();
    }
}

export function snapshotStore(directory = root) {
    async function assertAvailable(name) {
        requireSnapshotName(name);
        await assertParents(directory, true);
        const existing = await lstat(join(directory, name)).catch((error) => {
            if (error.code === "ENOENT") return null;
            throw error;
        });
        if (existing) throw new Error(`Snapshot ${name} already exists.`);
    }

    async function metadata(name) {
        requireSnapshotName(name);
        const location = join(directory, name);
        await assertParents(location, false);
        const record = await readRegular(join(location, "snapshot.json"), 4 * snapshotChunk, async (handle) =>
            JSON.parse(await handle.readFile("utf8")));
        if (record?.format_version !== 1) throw new Error("Unsupported snapshot format version.");
        if (record.name !== name || typeof record.description !== "string" ||
            !Number.isFinite(Date.parse(record.created_at))) {
            throw new Error("Invalid snapshot metadata.");
        }
        validateSnapshotGame(record.game);
        validateSnapshotContext(record.context);
        validateSnapshotFiles(record.files, record.game, true);
        return record;
    }

    async function stream(location, record, write) {
        for (const { path, size, sha256 } of record.files) {
            const file = join(location, "world", path);
            await assertParents(dirname(file), false);
            await readRegular(file, size, async (handle, actualSize) => {
                if (actualSize !== size) throw new Error(`Snapshot file size changed: ${path}.`);
                const hash = createHash("sha256");
                let offset = 0;
                for await (const bytes of handle.createReadStream({ highWaterMark: snapshotChunk, autoClose: false })) {
                    if (!offset && path === `${record.game.save_path}.sav` &&
                        !bytes.toString("utf8", 0, 32).startsWith(`# version ${record.game.save_version}\n`)) {
                        throw new Error("Snapshot character save version does not match its metadata.");
                    }
                    hash.update(bytes);
                    if (write) await write(path, offset, bytes);
                    offset += bytes.length;
                }
                if (offset !== size || hash.digest("hex") !== sha256) throw new Error(`Snapshot checksum mismatch: ${path}.`);
                if (write && size === 0) await write(path, 0, Buffer.alloc(0));
            });
        }
    }

    return {
        assertAvailable,
        async create(name, { description, game, context, artifactIdentity, files }, read) {
            requireSnapshotName(name);
            validateSnapshotGame(game);
            validateSnapshotContext(context);
            validateSnapshotFiles(files, game);
            await assertAvailable(name);
            const location = join(directory, name);
            const pending = join(directory, `.pending-${randomUUID()}`);
            await assertDirectory(pending, true);
            try {
                const entries = [];
                for (const { path, size } of files) {
                    const file = join(pending, "world", path);
                    await assertParents(dirname(file), true);
                    const handle = await open(file, "wx", 0o600);
                    const hash = createHash("sha256");
                    try {
                        for (let offset = 0; offset < size; offset += snapshotChunk) {
                            const length = Math.min(snapshotChunk, size - offset);
                            const bytes = await read(path, offset, length);
                            if (!(bytes instanceof Uint8Array) || bytes.length !== length) {
                                throw new Error(`Incomplete browser save file: ${path}.`);
                            }
                            await handle.writeFile(bytes);
                            hash.update(bytes);
                        }
                    } finally {
                        await handle.close();
                    }
                    entries.push({ path, size, sha256: hash.digest("hex") });
                }
                const record = {
                    format_version: 1, name, description, created_at: new Date().toISOString(),
                    game, context: context ?? null, artifactIdentity: artifactIdentity ?? null, files: entries,
                };
                await stream(pending, record);
                await writeFile(join(pending, "snapshot.json"), JSON.stringify(record, null, 2) + "\n", { flag: "wx", mode: 0o600 });
                await rename(pending, location);
                return record;
            } finally {
                await rm(pending, { recursive: true, force: true });
            }
        },
        async list() {
            try {
                await assertParents(directory, false);
            } catch (error) {
                if (error.code === "ENOENT") return [];
                throw error;
            }
            const entries = (await readdir(directory)).filter((name) => name.length <= 64 && snapshotName.test(name)).sort();
            return Promise.all(entries.map(async (name) => {
                try {
                    const { created_at, description, game, context } = await metadata(name);
                    return { name, created_at, description, world: game.world, character: game.player.name, scenario: context?.scenario };
                } catch (error) {
                    return { name, error: error.message };
                }
            }));
        },
        async info(name) {
            const record = await metadata(name);
            await stream(join(directory, name), record);
            return record;
        },
        async read(record, write) {
            requireSnapshotName(record.name);
            validateSnapshotGame(record.game);
            validateSnapshotFiles(record.files, record.game, true);
            await stream(join(directory, record.name), record, write);
        },
        async delete(name) {
            const record = await metadata(name);
            await rm(join(directory, name), { recursive: true });
            return { deleted: record.name };
        },
    };
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
    try {
        const { action, name } = parseSnapshot(process.argv.slice(2));
        if (!["list", "info", "delete"].includes(action)) throw new Error("This operation requires the browser harness.");
        console.log(JSON.stringify(await snapshotStore()[action](name), null, 2));
    } catch (error) {
        console.error(`error: ${error.message}`);
        process.exitCode = 1;
    }
}
