import { randomUUID } from "node:crypto";
import { link, mkdir, open, rename, unlink } from "node:fs/promises";
import { request } from "node:http";
import { join } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { artifactStatusLines, artifactWarnings } from "./browser-artifacts.mjs";
import { parseSnapshot } from "./browser-snapshot.mjs";
import { captureState, parseAssertion, parseState, runAssertion, StateUsageError, writeCapture } from "./browser-state.mjs";

export const socketPath = "/tmp/cataclysm-browser.sock";

class UsageError extends Error {}

const scenarioName = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;
const pointName = /^[A-Za-z0-9]+(?:[-_][A-Za-z0-9]+)*$/;
const rotations = new Map([
    ["0", "north"], ["90", "east"], ["180", "south"], ["270", "west"],
    ["north", "north"], ["east", "east"], ["south", "south"], ["west", "west"],
]);
const citySettings = { CITY_SIZE: [4, 12], CITY_SPACING: [2, 5] };

function citySetting(name, value) {
    return number(value, ...citySettings[name], name);
}

function number(value, min, max, name, integer = true) {
    const result = Number(value);
    if (!value || !Number.isFinite(result) || (integer && !Number.isInteger(result)) || result < min || result > max) {
        throw new UsageError(`${name} must be ${integer ? "an integer" : "a number"} from ${min} to ${max}.`);
    }
    return result;
}

function id(value) {
    if (!value || !/^[A-Za-z0-9_][A-Za-z0-9_.:-]{0,127}$/.test(value)) throw new UsageError("Invalid game ID.");
    return JSON.stringify(value);
}

function game(args) {
    const [command, first, second, option, value] = args;
    const rest = args.length - 1;
    let code;
    switch (command) {
        case "export": {
            const outputAt = args.indexOf("--output");
            const output = args[outputAt + 1];
            if (outputAt < 1 || !output || output.startsWith("--")) {
                throw new UsageError("Use game export [--site | --radius N | --footprint REPORT] --output PATH.");
            }
            const selection = args.slice(1, outputAt).concat(args.slice(outputAt + 2));
            if (!selection.length) return { wire: "export\n{}" };
            if (selection.length === 1 && selection[0] === "--site") return { wire: 'export\n{"site":true}' };
            if (selection.length === 2 && selection[0] === "--radius") {
                return { wire: `export\n${JSON.stringify({ radius: number(selection[1], 0, 3, "Radius") })}` };
            }
            if (selection.length === 2 && selection[0] === "--footprint" && !selection[1].startsWith("--")) {
                return { footprintFile: selection[1] };
            }
            throw new UsageError("Choose one export selection: --site, --radius N, or --footprint REPORT.");
        }
        case "new":
            if (!rest || (rest === 2 && first === "--seed")) {
                return { wire: `new\n${number(second ?? "12345", 0, 4294967295, "Seed")}` };
            }
            break;
        case "state":
            return { state: parseState(args.slice(1)) };
        case "talk":
            if (rest === 1) return { wire: `talk\n${JSON.parse(id(first))}` };
            break;
        case "goto":
        case "npc":
            if (rest === 1) code = `harness.${command === "goto" ? "go_to" : "npc"}(${id(first)})`;
            break;
        case "give":
            if (!first || !(rest === 1 || (rest === 3 && ["--count", "--charges"].includes(second)))) break;
            code = `harness.give(${id(first)}, ${number(option ?? "1", 1, 10000, "Quantity")}, ${second === "--charges"})`;
            break;
        case "mission":
            if (rest === 4 && first === "assign" && option === "--giver") {
                code = `harness.mission_assign(${id(second)}, ${id(value)})`;
            } else if (rest === 2 && ["complete", "goto", "state"].includes(first)) {
                code = `harness.mission_${first}(${id(second)})`;
            }
            break;
    }
    if (code) return { wire: `lua\nreturn ${code}` };
    throw new UsageError("Invalid arguments for game.");
}

function scenario(args) {
    if (args.length === 1 && args[0] === "--list") return { list: true };
    if (args.length === 1 && args[0] === "points") return { points: true };
    if (args.length === 2 && args[0] === "goto" && pointName.test(args[1])) return { point: args[1] };
    if (args[0] === "replay") {
        const exportMap = args.length === 4 && args[2] === "--export" && args[3] && !args[3].startsWith("--");
        if ((args.length !== 2 && !exportMap) || !args[1] || args[1].startsWith("--")) {
            throw new UsageError("Use scenario replay REPORT.json [--export PATH].");
        }
        return { replayFile: args[1], ...(exportMap ? { exportMap: true } : {}) };
    }

    const [source, path] = args;
    const file = source === "--file";
    if (file ? !path || path.startsWith("--") : !source || !scenarioName.test(source) || ["points", "goto"].includes(source)) {
        throw new UsageError("Use scenario --list, scenario NAME [VARIANT], scenario --file PATH [VARIANT], scenario points or scenario goto POINT.");
    }
    const variantName = file || source === "robotics-location" ? pointName : scenarioName;
    let variant;
    let seed = 12345;
    const setup = {};
    const settings = {};
    const seen = new Set();
    for (let i = file ? 2 : 1; i < args.length; i++) {
        const arg = args[i];
        if (!arg.startsWith("--")) {
            if (variant !== undefined || !variantName.test(arg)) throw new UsageError(`Invalid scenario variant: ${arg}`);
            variant = arg;
            continue;
        }
        if (seen.has(arg)) throw new UsageError(`Duplicate scenario option: ${arg}`);
        seen.add(arg);
        const value = args[++i];
        if (!value || value.startsWith("--")) throw new UsageError(`Missing value for ${arg}.`);
        switch (arg) {
            case "--seed":
                seed = number(value, 0, 4294967295, "Seed");
                break;
            case "--city-size":
            case "--city-spacing": {
                const name = arg === "--city-size" ? "CITY_SIZE" : "CITY_SPACING";
                settings[name] = citySetting(name, value);
                break;
            }
            case "--location":
                id(value);
                setup.location = value;
                break;
            case "--rotation":
                setup.rotation = rotations.get(value);
                if (!setup.rotation) throw new UsageError("Rotation must be north, east, south, west, 0, 90, 180 or 270.");
                break;
            case "--floor":
                setup.floor = number(value, -10, 10, "Floor");
                break;
            case "--start":
                if (!pointName.test(value)) throw new UsageError("Invalid starting point name.");
                setup.start = value;
                break;
            default:
                throw new UsageError(`Unexpected scenario option: ${arg}`);
        }
    }
    return {
        ...(file ? { file: path } : { name: source }), variant, seed, setup,
        ...(Object.keys(settings).length ? { settings } : {}),
    };
}

export function parseReplay(input) {
    const hint = "Use a report from game-inspect find ID --inspect --full.";
    const report = JSON.parse(input);
    const map = report?.map;
    const generation = map?.generation;
    if (report?.format_version !== 1 || report.generation?.mode !== "natural" ||
        map?.format_version !== 1 || generation?.mode !== "natural" || !Array.isArray(map.segments)) {
        throw new UsageError(`Expected a version 1 find report with an inspected natural map. ${hint}`);
    }
    const { seed, origin, location } = generation;
    const isPosition = (p) => Array.isArray(p) && p.length === 3 && p.every((n, i) =>
        Number.isInteger(n) && Math.abs(n) <= (i === 2 ? 10 : 1_000_000));
    if (!Number.isInteger(seed) || seed < 1 || seed > 4294967295 || !isPosition(origin) ||
        typeof location !== "string" || !location || location !== report.generation.location || seed !== report.generation.seed ||
        !Array.isArray(report.matches) || !isPosition(report.matches[0]?.position) ||
        origin.some((n, i) => n !== report.matches[0].position[i])) {
        throw new UsageError(`Inconsistent seed, location or origin in the find report. ${hint}`);
    }
    const seen = new Set();
    if (!map.segments.length || map.segments.length > 256 || map.segments.length !== report.matches[0].segments) {
        throw new UsageError("Expected 1 to 256 inspected overmap segments matching the report's footprint count.");
    }
    const segments = map.segments.map((segment) => {
        const { position, terrain } = segment ?? {};
        if (!isPosition(position) || seen.has(position.join(",")) ||
            typeof terrain !== "string" || !terrain.length || terrain.length > 128 || /[^ -~]/.test(terrain)) {
            throw new UsageError("Invalid or duplicate inspected overmap segment.");
        }
        seen.add(position.join(","));
        return { position, terrain };
    });
    const landing = seen.has(origin.join(",")) ? origin : segments.find(({ position }) => position[2] === 0)?.position;
    if (!landing) throw new UsageError("The inspected site has no replay landing segment.");
    const settings = {};
    for (const name of Object.keys(citySettings)) {
        if (Object.hasOwn(generation.settings ?? {}, name)) {
            const value = generation.settings[name];
            if (!Number.isInteger(value)) throw new UsageError(`Invalid ${name} in the find report.`);
            settings[name] = citySetting(name, value);
        }
    }
    return { seed, origin, landing, location, segments, ...(Object.keys(settings).length ? { settings } : {}) };
}

export function parse(command, args) {
    if (command === "snapshot") {
        try {
            return parseSnapshot(args);
        } catch (error) {
            throw new UsageError(error.message);
        }
    }
    if (command === "game") return game(args);
    if (command === "assert") return parseAssertion(args);
    if (command === "lua") {
        if (args.length === 1 && args[0] && args[0] !== "--file") return { wire: `lua\n${args[0]}` };
        if (args.length === 2 && args[0] === "--file") return { file: args[1] };
        throw new UsageError("Use lua CODE or lua --file PATH.");
    }
    if (command === "scenario") return scenario(args);
    const positional = [];
    const options = {};
    const allowed = {
        status: { "--json": true },
        screenshot: { "--viewport": true, "--overwrite": true },
        press: { "--timing": true },
        sequence: { "--delay": false, "--timing": true },
        resize: { "--scale": false },
        logs: { "--tail": false, "--errors": true },
    }[command] ?? {};
    for (let i = 0; i < args.length; i++) {
        const arg = args[i];
        if (command === "type") {
            positional.push(arg);
        } else if (arg.startsWith("--")) {
            if (!Object.hasOwn(allowed, arg) || Object.hasOwn(options, arg)) {
                throw new UsageError(`Unexpected option: ${arg}`);
            }
            options[arg] = allowed[arg] || args[++i];
            if (options[arg] === undefined) throw new UsageError(`Missing value for ${arg}.`);
        } else {
            positional.push(arg);
        }
    }
    const [first, second] = positional;
    const count = positional.length;
    switch (command) {
        case "press":
            if (count === 1 && first) return { keys: [first], timing: options["--timing"] };
            break;
        case "type":
            if (count === 1 && first && [...first].length <= 512 && !/\p{Cc}/u.test(first)) return { text: first };
            throw new UsageError("Text must be a single nonempty argument of up to 512 characters without control characters.");
        case "sequence":
            if (count >= 1 && count <= 50 && positional.every(Boolean)) {
                const delay = number(options["--delay"] ?? "0", 0, 1000, "Delay");
                return { keys: positional, delay, timing: options["--timing"] };
            }
            break;
        case "resize":
            if (count === 2) {
                return {
                    width: number(first, 1, 4096, "Width"),
                    height: number(second, 1, 4096, "Height"),
                    scale: options["--scale"] === undefined
                        ? undefined
                        : number(options["--scale"], 0.5, 4, "Scale", false),
                };
            }
            break;
        case "screenshot":
            if (count > 1) break;
            if (count && !/^[A-Za-z0-9][A-Za-z0-9._-]{0,195}\.png$/.test(first)) {
                throw new UsageError("Screenshot name must be a plain .png filename (letters, numbers, dots, underscores or hyphens).");
            }
            return { name: first, viewport: options["--viewport"], overwrite: options["--overwrite"] };
        case "logs":
            if (!count) return { tail: number(options["--tail"] ?? "50", 1, 500, "Tail"), errors: options["--errors"] };
            break;
        case "status":
            if (!count) return { json: options["--json"] };
            break;
        case "focus":
        case "reload":
        case "wait":
            if (!count) return {};
            break;
    }
    throw new UsageError(`Invalid arguments for ${command}.`);
}

function call(command, args) {
    return new Promise((resolve, reject) => {
        const req = request({ socketPath, path: `/${command}`, method: "POST" }, (res) => {
            const chunks = [];
            res.on("data", (chunk) => chunks.push(chunk));
            res.on("error", reject);
            res.on("end", () => {
                const body = Buffer.concat(chunks);
                if (res.headers["content-type"] === "image/png") {
                    resolve(body);
                } else {
                    try {
                        const result = JSON.parse(body.toString());
                        if (res.statusCode === 200) resolve(result);
                        else reject(new Error(result.error));
                    } catch (error) {
                        reject(error);
                    }
                }
            });
        });
        req.on("error", reject);
        req.setTimeout(180_000, () => req.destroy(new Error("Browser harness did not respond.")));
        req.end(JSON.stringify(args));
    });
}

function showStatus(status) {
    const { viewport, canvas, terminal, screen, artifacts } = status;
    console.log(`Session: ${status.session} (${status.storage} storage)`);
    console.log(`Browser: Chromium (Playwright)`);
    console.log(`Runtime: ${status.runtime}${status.message ? ` (${status.message})` : ""}`);
    if (viewport) console.log(`Requested viewport: ${viewport.width}x${viewport.height} at ${viewport.scale}x`);
    if (status.actualViewport) {
        const actual = status.actualViewport;
        console.log(`Browser viewport: ${actual.width}x${actual.height} at ${actual.scale}x`);
    }
    if (canvas) console.log(`Canvas: ${canvas.width}x${canvas.height} CSS; ${canvas.pixelWidth}x${canvas.pixelHeight} backing pixels`);
    if (terminal) console.log(`Terminal: ${terminal.width}x${terminal.height} cells (game options)`);
    if (screen) console.log(`Screen: ${screen}`);
    if (status.focus) console.log(`Focus: ${status.focus}`);
    console.log(`Build: ${status.build}`);
    for (const line of artifactStatusLines(status.artifactIdentity)) console.log(line);
    if (artifacts) {
        console.log(`Executable modified: ${artifacts.executableModified}`);
        console.log(`Game data modified: ${artifacts.dataModified}`);
        console.log(`Graphics modified: ${artifacts.graphicsModified}`);
    }
    console.log(`Profile: isolated temporary profile (${status.profile})`);
    console.log(`Browser errors: ${status.errors}`);
}

async function main() {
    const [command, ...raw] = process.argv.slice(2);
    const args = parse(command, raw);
    if (command === "assert") {
        console.log(await runAssertion(args, callWithRetry));
        return;
    }
    if (args.state) {
        const capture = await captureState(callWithRetry, args.state);
        if (args.state.output) {
            await writeCapture(args.state.output, capture, process.env.CATA_BROWSER_HOST_ROOT);
            console.log(args.state.output);
        } else {
            console.log(JSON.stringify(capture, null, 2));
        }
        return;
    }
    if (args.file || args.replayFile || args.footprintFile) {
        process.stdin.setEncoding("utf8");
        let code = "";
        const limit = args.replayFile || args.footprintFile ? 32 * 1024 * 1024 : 30_000;
        for await (const chunk of process.stdin) {
            code += chunk;
            if (code.length > limit) throw new UsageError(args.replayFile || args.footprintFile ?
                "Inspector report exceeds 32 MiB." : "Lua script exceeds 30,000 characters.");
        }
        if (args.footprintFile) {
            const { origin, segments } = parseReplay(code);
            args.wire = `export\n${JSON.stringify({ origin, segments: segments.map(({ position }) => position) })}`;
            delete args.footprintFile;
        } else if (args.replayFile) {
            args.replay = parseReplay(code);
            delete args.replayFile;
        } else if (command === "scenario") {
            args.script = code;
        } else {
            args.wire = `lua\n${code}`;
        }
        delete args.file;
    }
    const result = await callWithRetry(command, args);
    switch (command) {
        case "snapshot":
            for (const warning of result.warnings ?? []) console.error(`warning: ${warning}`);
            console.log(JSON.stringify(result, null, 2));
            break;
        case "lua":
        case "game":
        case "scenario":
            if (command === "scenario" && args.exportMap) {
                console.error(JSON.stringify(result.diagnostics, null, 2));
                if (!result.map) {
                    process.exitCode = 1;
                    break;
                }
                for (const warning of artifactWarnings(result.map.artifact_identity)) console.error(warning);
                console.log(JSON.stringify(result.map));
                break;
            }
            if (args.wire?.startsWith("export\n")) {
                for (const warning of artifactWarnings(result.artifact_identity)) console.error(warning);
            }
            console.log(JSON.stringify(result, null, 2));
            if (command === "scenario" && args.replay && result.diagnostics.mismatches.length) process.exitCode = 1;
            break;
        case "screenshot": {
            const directory = "out/browser/screenshots";
            const name = args.name ?? `browser-${Date.now()}-${randomUUID()}.png`;
            const file = join(directory, name);
            await mkdir(directory, { recursive: true });
            const temp = join(directory, `.browser-${randomUUID()}.tmp`);
            const handle = await open(temp, "wx");
            let moved = false;
            try {
                try {
                    await handle.writeFile(result);
                } finally {
                    await handle.close();
                }
                if (args.overwrite) {
                    await rename(temp, file);
                    moved = true;
                } else {
                    await link(temp, file);
                }
            } catch (error) {
                if (error.code !== "EEXIST") throw error;
                throw new Error(`${name} already exists. Choose another name or use --overwrite.`);
            } finally {
                if (!moved) await unlink(temp);
            }
            console.log(join(process.env.CATA_BROWSER_HOST_ROOT, file));
            break;
        }
        case "logs":
            for (const entry of result) console.log(`${entry.at} [${entry.level}/${entry.source}] ${entry.text}`);
            break;
        case "press":
        case "sequence":
            if (args.timing) console.log(JSON.stringify(result));
            else if (result.warning) console.error(`warning: ${result.warning}`);
            break;
        case "status":
        case "wait":
        case "resize":
        case "reload":
            if (args.json) console.log(JSON.stringify(result));
            else showStatus(result);
            if (result.runtime === "error") process.exitCode = 1;
            break;
        default:
            if (result.warning) console.error(`warning: ${result.warning}`);
    }
}

async function callWithRetry(command, args) {
    for (let attempt = 0; ; attempt++) {
        try {
            return await call(command, args);
        } catch (error) {
            if (!["ENOENT", "ECONNREFUSED"].includes(error.code)) throw error;
            if (attempt === 20) {
                throw new Error("Session container has no responding harness. Run ./browser logs or ./browser reset.");
            }
            await sleep(250);
        }
    }
}

if (import.meta.main) {
    try {
        await main();
    } catch (error) {
        const usage = error instanceof UsageError || error instanceof StateUsageError;
        console.error(`error: ${error.message}${usage ? " See ./browser help." : ""}`);
        process.exitCode = usage ? 2 : 1;
    }
}
