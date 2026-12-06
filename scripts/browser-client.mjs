import { randomUUID } from "node:crypto";
import { link, mkdir, open, rename, unlink } from "node:fs/promises";
import { request } from "node:http";
import { join } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";

export const socketPath = "/tmp/cataclysm-browser.sock";

class UsageError extends Error {}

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
        case "new":
            if (!rest || (rest === 2 && first === "--seed")) {
                return { wire: `new\n${number(second ?? "12345", 0, 4294967295, "Seed")}` };
            }
            break;
        case "state":
            if (!rest) return { wire: "state" };
            break;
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

function parse(command, args) {
    if (command === "game") return game(args);
    if (command === "lua") {
        if (args.length === 1 && args[0] && args[0] !== "--file") return { wire: `lua\n${args[0]}` };
        if (args.length === 2 && args[0] === "--file") return { file: args[1] };
        throw new UsageError("Use lua CODE or lua --file PATH.");
    }
    if (command === "scenario") {
        if (args.length === 1 && args[0] === "--list") return { list: true };
        const [name, variant] = args;
        const scenarioName = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;
        const variantName = name === "robotics-location" ? /^[A-Za-z0-9]+(?:[-_][A-Za-z0-9]+)*$/ : scenarioName;
        if (
            [1, 2].includes(args.length) && scenarioName.test(name) &&
            (variant === undefined || variantName.test(variant))
        ) {
            return { name, variant };
        }
        throw new UsageError("Use scenario --list or scenario NAME [VARIANT].");
    }
    const positional = [];
    const options = {};
    const allowed = {
        status: { "--json": true },
        screenshot: { "--viewport": true, "--overwrite": true },
        sequence: { "--delay": false },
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
            if (count === 1 && first) return { keys: [first] };
            break;
        case "type":
            if (count === 1 && first && [...first].length <= 512 && !/\p{Cc}/u.test(first)) return { text: first };
            throw new UsageError("Text must be a single nonempty argument of up to 512 characters without control characters.");
        case "sequence":
            if (count >= 1 && count <= 50 && positional.every(Boolean)) {
                const delay = number(options["--delay"] ?? "0", 0, 1000, "Delay");
                return { keys: positional, delay };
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
    console.log(`Build: ${status.build} (existing artifacts, source revision unverified)`);
    if (artifacts) {
        console.log(`Executable modified: ${artifacts.executableModified}`);
        console.log(`Assets modified: ${artifacts.assetsModified}`);
    }
    console.log(`Profile: isolated temporary profile (${status.profile})`);
    console.log(`Browser errors: ${status.errors}`);
}

async function main() {
    const [command, ...raw] = process.argv.slice(2);
    const args = parse(command, raw);
    if (args.file) {
        process.stdin.setEncoding("utf8");
        let code = "";
        for await (const chunk of process.stdin) {
            code += chunk;
            if (code.length > 30_000) throw new UsageError("Lua script exceeds 30,000 characters.");
        }
        args.wire = `lua\n${code}`;
        delete args.file;
    }
    let result;
    for (let attempt = 0; ; attempt++) {
        try {
            result = await call(command, args);
            break;
        } catch (error) {
            if (["ENOENT", "ECONNREFUSED"].includes(error.code)) {
                if (attempt < 20) {
                    await sleep(250);
                    continue;
                }
                throw new Error("Session container has no responding harness. Run ./browser logs or ./browser reset.");
            }
            throw error;
        }
    }
    switch (command) {
        case "lua":
        case "game":
        case "scenario":
            console.log(JSON.stringify(result, null, 2));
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

if (import.meta.main) {
    try {
        await main();
    } catch (error) {
        console.error(`error: ${error.message}${error instanceof UsageError ? " See ./browser help." : ""}`);
        process.exitCode = error instanceof UsageError ? 2 : 1;
    }
}
