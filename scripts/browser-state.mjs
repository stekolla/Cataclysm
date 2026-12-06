import { randomUUID } from "node:crypto";
import { link, mkdir, open, readFile, unlink } from "node:fs/promises";
import { dirname, isAbsolute, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { isDeepStrictEqual } from "node:util";

export class StateUsageError extends Error {}

const categories = ["player", "inventory", "npc", "missions", "map", "economy", "world"];
const gameId = /^[A-Za-z0-9_][A-Za-z0-9_.:-]{0,127}$/;
const render = (value) => value === undefined ? "unavailable" : JSON.stringify(value);
const coordinates = ({ x, y, z }) => `${x},${y},${z}`;
const record = (value) => value && typeof value === "object" && !Array.isArray(value);

function options(args, flags, repeated = []) {
    const result = new Map();
    for (let i = 0; i < args.length; i += 2) {
        const [key, value] = [args[i], args[i + 1]];
        if (!flags.includes(key)) throw new StateUsageError(`Unexpected option: ${key}`);
        if (!value || value.startsWith("--")) throw new StateUsageError(`Missing value for ${key}.`);
        if (repeated.includes(key)) {
            result.set(key, [...(result.get(key) ?? []), value]);
        } else {
            if (result.has(key)) throw new StateUsageError(`Duplicate option: ${key}`);
            result.set(key, value);
        }
    }
    return result;
}

function id(value, label) {
    if (!gameId.test(value ?? "")) throw new StateUsageError(`Invalid ${label}.`);
    return value;
}

function position(value) {
    const parts = value?.split(",") ?? [];
    const [x, y, z] = parts.map(Number);
    if (parts.length !== 3 || parts.some((part, i) =>
        !/^-?\d+$/.test(part) || Math.abs(Number(part)) > (i === 2 ? 10 : 100_000_000))) {
        throw new StateUsageError("Use an absolute map-square coordinate X,Y,Z (z from -10 to 10).");
    }
    return { x, y, z };
}

export function parseState(args) {
    const opts = options(args, ["--include", "--at", "--npc", "--var", "--output"], ["--at", "--var"]);
    const names = opts.get("--include")?.split(",") ?? [];
    if (new Set(names).size !== names.length || names.some((name) => !categories.includes(name))) {
        throw new StateUsageError(`Select distinct categories from ${categories.join(",")}.`);
    }
    const include = categories.filter((name) => names.includes(name));
    const tiles = (opts.get("--at") ?? []).map(position);
    if (Boolean(tiles.length) !== include.includes("map") || tiles.length > 32 ||
        new Set(tiles.map(coordinates)).size !== tiles.length) {
        throw new StateUsageError("Select map with 1 to 32 distinct --at X,Y,Z options.");
    }
    const npc = opts.has("--npc") ? id(opts.get("--npc"), "NPC template ID") : undefined;
    if (npc && !include.some((name) => name === "npc" || name === "economy")) {
        throw new StateUsageError("--npc requires npc or economy.");
    }
    const variables = (opts.get("--var") ?? []).map((key) => id(key, "dialogue variable key")).sort();
    if (variables.length && (!include.some((name) => name === "player" || name === "npc") ||
        variables.length > 16 || new Set(variables).size !== variables.length)) {
        throw new StateUsageError("Use up to 16 distinct --var KEY options with player or npc.");
    }
    return { include, tiles, npc, variables, output: opts.get("--output") };
}

export function parseAssertion([kind, ...args]) {
    const common = ["--file"];
    switch (kind) {
        case "mission": {
            const mission = id(args.shift(), "mission ID");
            const opts = options(args, [...common, "--status"]);
            const expected = opts.get("--status");
            if (!["not_assigned", "active", "awaiting_turn_in", "completed", "failed"].includes(expected)) {
                throw new StateUsageError("Choose a valid mission --status.");
            }
            return { kind, id: mission, expected, file: opts.get("--file"), selector: parseState(["--include", "missions"]) };
        }
        case "inventory": {
            const item = id(args.shift(), "item ID");
            const opts = options(args, [...common, "--count-at-least"]);
            const count = opts.get("--count-at-least");
            const expected = Number(count);
            if (!/^\d+$/.test(count ?? "") || !Number.isSafeInteger(expected) || expected < 1) {
                throw new StateUsageError("--count-at-least must be a positive integer.");
            }
            return { kind, id: item, expected, file: opts.get("--file"), selector: parseState(["--include", "inventory"]) };
        }
        case "terrain": {
            const opts = options(args, [...common, "--at", "--id"]);
            const at = opts.get("--at");
            const expected = id(opts.get("--id"), "terrain ID");
            return {
                kind, position: position(at), expected, file: opts.get("--file"),
                selector: parseState(["--include", "map", "--at", at]),
            };
        }
        default:
            throw new StateUsageError("Choose assert mission, inventory or terrain.");
    }
}

function verify(capture) {
    if (capture?.schema_version !== 1 || !Array.isArray(capture.requested_categories) ||
        !capture.requested_categories.every((name) => categories.includes(name)) || !record(capture.game) ||
        !record(capture.selectors)) {
        throw new Error("Expected a version 1 browser game state capture.");
    }
    return capture;
}

export async function captureState(call, selector) {
    const { include, npc, tiles, variables } = selector;
    const selection = { include, npc, tiles, variables };
    const state = await call("game", { wire: `state\n${JSON.stringify(selection)}` });
    if (state.runtime === "title") {
        if (include.length || selector.output) throw new Error("State unavailable: load a game from the title screen.");
        return state;
    }
    return verify({
        ...state,
        schema_version: 1,
        requested_categories: include,
        selectors: { npc, tiles, variables },
    });
}

export async function writeCapture(output, capture, hostRoot) {
    const root = process.cwd();
    const path = resolve(root, hostRoot && isAbsolute(output) ? relative(hostRoot, output) : output);
    const local = relative(root, path);
    if (!local || local === ".." || local.startsWith("../") || isAbsolute(local)) {
        throw new StateUsageError("--output must be a file inside the checkout.");
    }
    await mkdir(dirname(path), { recursive: true });
    const staging = `${path}.${randomUUID()}.partial`;
    const handle = await open(staging, "wx");
    try {
        try {
            await handle.writeFile(`${JSON.stringify(capture, null, 2)}\n`);
        } finally {
            await handle.close();
        }
        try {
            await link(staging, path);
        } catch (error) {
            if (error.code === "EEXIST") throw new Error(`Capture already exists: ${output}`);
            throw error;
        }
    } finally {
        await unlink(staging);
    }
}

const readCapture = async (file) => verify(JSON.parse(await readFile(file, "utf8")));

export function checkAssertion(capture, spec) {
    verify(capture);
    const category = { mission: "missions", inventory: "inventory", terrain: "map" }[spec.kind];
    const data = capture.requested_categories.includes(category) ? capture[category] : undefined;
    let subject;
    let actual;
    let matches;
    switch (spec.kind) {
        case "mission": {
            subject = `Mission ${spec.id} status`;
            const statuses = Array.isArray(data) ? data.filter((entry) => entry?.id === spec.id).map((entry) => entry.status) : [];
            actual = statuses.length === 1 ? statuses[0] : statuses.length ? statuses : undefined;
            matches = actual === spec.expected;
            break;
        }
        case "inventory": {
            subject = `Inventory ${spec.id} count`;
            if (Array.isArray(data?.items)) {
                const entries = data.items.filter((entry) => entry?.id === spec.id);
                if (!entries.length) actual = 0;
                else if (entries.length === 1 && Number.isSafeInteger(entries[0].count)) actual = entries[0].count;
            }
            matches = actual >= spec.expected;
            break;
        }
        case "terrain":
            subject = `Terrain at ${coordinates(spec.position)}`;
            if (Array.isArray(data)) {
                actual = data.find((entry) => isDeepStrictEqual(entry?.position, spec.position))?.terrain;
            }
            matches = actual === spec.expected;
            break;
    }
    const expected = `${spec.kind === "inventory" ? "at least " : ""}${render(spec.expected)}`;
    if (!matches) throw new Error(`${subject}: expected ${expected}; actual ${render(actual)}.`);
    return `${subject}: ${render(actual)} (expected ${expected})`;
}

export async function runAssertion(spec, call) {
    return checkAssertion(spec.file ? await readCapture(spec.file) : await captureState(call, spec.selector), spec);
}

function compareValues(path, before, after, ignored, changes) {
    if (ignored.some((field) => path === field || path.startsWith(`${field}.`)) ||
        isDeepStrictEqual(before, after)) return;
    if (record(before) && record(after)) {
        for (const key of [...new Set([...Object.keys(before), ...Object.keys(after)])].sort()) {
            compareValues(`${path}.${key}`, before[key], after[key], ignored, changes);
        }
    } else {
        changes.push(`${path}: ${render(before)} -> ${render(after)}`);
    }
}

const stableKeys = {
    effects: (row) => `${row.id}@${row.bodypart}`,
    items: (row) => row.id,
    worn: (row) => row.id,
    wielded: (row) => row.id,
    stock: (row) => row.id,
    merchants: (row) => `${row.template_id}#${row.instance_id}`,
    missions: (row) => `${row.id}#${row.instance_id}`,
    npc: (row) => `${row.template_id}#${row.instance_id}`,
    map: (row) => coordinates(row.position),
};

function index(value, field) {
    if (Array.isArray(value) && Object.hasOwn(stableKeys, field)) {
        return Object.fromEntries(value.map((row) => [stableKeys[field](row), index(row, "")]));
    }
    if (record(value)) return Object.fromEntries(Object.entries(value).map(([name, entry]) => [name, index(entry, name)]));
    return value;
}

export function compareCaptures(before, after, ignored = []) {
    verify(before);
    verify(after);
    const changes = [];
    const warnings = [];
    for (const field of ["game", "artifact_identity.loaded"]) {
        const [a, b] = field.split(".");
        const values = [before, after].map((capture) => b ? capture[a]?.[b] : capture[a]);
        if (values.every(Boolean) && !isDeepStrictEqual(...values)) {
            warnings.push(`${field} differs between captures.`);
        }
    }
    for (const field of ["player_position", "dimension", "turn", ...categories]) {
        if (categories.includes(field)) {
            const selected = [before, after].map((capture) => capture.requested_categories.includes(field));
            const available = ["map", "missions", "npc"].includes(field) ? Array.isArray : record;
            if (!selected.some(Boolean)) continue;
            if (!selected.every(Boolean) || !available(before[field]) || !available(after[field]) ||
                (["npc", "economy"].includes(field) && before.selectors.npc !== after.selectors.npc)) {
                warnings.push(`${field} unavailable or not selected with the same scope in both captures.`);
                continue;
            }
        }
        if (field === "map") {
            if (before.dimension !== after.dimension) {
                warnings.push("map positions cannot be compared across dimensions.");
                continue;
            }
            const a = index(before.map, field);
            const b = index(after.map, field);
            for (const tile of [...new Set([...Object.keys(a), ...Object.keys(b)])].sort()) {
                if (a[tile]?.unavailable || b[tile]?.unavailable || !a[tile] || !b[tile]) {
                    warnings.push(`map.${tile} unavailable in at least one capture.`);
                } else compareValues(`map.${tile}`, a[tile], b[tile], ignored, changes);
            }
        } else {
            const a = index(before[field], field);
            const b = index(after[field], field);
            if (["player", "npc"].includes(field) &&
                !isDeepStrictEqual(before.selectors.variables, after.selectors.variables)) {
                warnings.push(`${field} dialogue variable selections differ.`);
                if (field === "player") {
                    delete a.variables;
                    delete b.variables;
                } else {
                    for (const actor of [...Object.values(a), ...Object.values(b)]) delete actor.variables;
                }
            }
            compareValues(field, a, b, ignored, changes);
        }
    }
    return { changes, warnings };
}

async function offline([command, operation, ...args]) {
    if (command === "assert") {
        const spec = parseAssertion([operation, ...args]);
        if (!spec.file) throw new StateUsageError("Provide --file for an offline assertion.");
        console.log(await runAssertion(spec));
        return;
    }
    if (command !== "state" || operation !== "compare" || args.length < 2 || args.slice(0, 2).some((file) => file.startsWith("--"))) {
        throw new StateUsageError("Use state compare BEFORE.json AFTER.json [--ignore FIELD,...].");
    }
    const opts = options(args.slice(2), ["--ignore"]);
    const ignored = opts.get("--ignore")?.split(",") ?? [];
    if (ignored.some((field) => !/^[a-z_][a-z_0-9]*(?:\.[^.]+)*$/.test(field))) {
        throw new StateUsageError("--ignore requires comma-separated field paths.");
    }
    const [before, after] = await Promise.all(args.slice(0, 2).map(readCapture));
    const { changes, warnings } = compareCaptures(before, after, ignored);
    for (const warning of warnings) console.log(`Warning: ${warning}`);
    console.log(changes.length ? changes.join("\n") : "No changes in comparable state.");
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    offline(process.argv.slice(2)).catch((error) => {
        console.error(`error: ${error.message}`);
        process.exitCode = error instanceof StateUsageError ? 2 : 1;
    });
}
