import { chromium } from "@playwright/test";
import { readFile, stat, writeFile } from "node:fs/promises";
import { extname, join } from "node:path";
import { parseArgs } from "node:util";

const help = `Usage: node render-generated.mjs --input EXPORT.json --output MAP.png [options]
       node render-generated.mjs --input EXPORT.json --output DIRECTORY --all-floors [options]

  --floor Z        Render a specific exported floor (default: z 0 if present, otherwise highest)
  --all-floors     Render one PNG per exported floor into an existing directory
  --compare FILE   Load Map B and render a difference image
  --view VIEW      a, b, or difference (default: difference with --compare, otherwise a)
  --alignment MODE absolute or relative (align B to A's facility origin)
  --crop X,Y,X,Y   Crop to inclusive map-square bounds (in Map A coordinates when aligned)
  --overlays LIST  Comma-separated overlay names, e.g. segments,doors,walkability
  --tileset ID     Select an alternate game tileset
  --constructed    Input is a JSON object of construction floor previews keyed by z level
  --review         Frame each generated floor to its occupied cells and require a working tileset
  --port PORT      Running map editor port (default: 8765)
  --help           Show this message`;

function integers(text, count, name) {
    const values = text.split(",");
    if (values.length !== count || !values.every(part => /^-?\d+$/.test(part) && Number.isSafeInteger(Number(part)))) {
        throw new Error(`Expected ${count} integer(s) for ${name}.`);
    }
    return values.map(Number);
}

async function main() {
    const { values: args } = parseArgs({
        options: {
            input: { type: "string" },
            compare: { type: "string" },
            view: { type: "string" },
            alignment: { type: "string", default: "absolute" },
            output: { type: "string" },
            floor: { type: "string" },
            "all-floors": { type: "boolean" },
            crop: { type: "string" },
            overlays: { type: "string" },
            tileset: { type: "string" },
            constructed: { type: "boolean" },
            review: { type: "boolean" },
            port: { type: "string", default: "8765" },
            help: { type: "boolean" },
        },
    });
    if (args.help) {
        console.log(help);
        return;
    }
    if (!args.input || !args.output) throw new Error("Both --input and --output are required.");
    const view = args.view ?? (args.compare ? "difference" : "a");
    if (!["a", "b", "difference"].includes(view)) throw new Error("--view must be a, b, or difference.");
    if (!["absolute", "relative"].includes(args.alignment)) {
        throw new Error("--alignment must be absolute or relative.");
    }
    if (!args.compare && (view !== "a" || args.alignment === "relative")) {
        throw new Error("A comparison view or relative alignment requires --compare.");
    }
    if (args.constructed && (args.compare || args.overlays)) {
        throw new Error("Constructed previews support terrain and furniture rendering.");
    }
    if (args["all-floors"] && args.floor !== undefined) throw new Error("Choose --floor or --all-floors, not both.");
    if (args["all-floors"]) {
        if (!(await stat(args.output)).isDirectory()) {
            throw new Error("--all-floors expects an existing output directory.");
        }
    } else if (extname(args.output).toLowerCase() !== ".png") throw new Error("Output must be a .png file.");
    for (const path of [args.input, args.compare].filter(Boolean)) {
        const file = await stat(path);
        if (!file.isFile()) throw new Error(`${path}: expected a regular export file.`);
        if (file.size > 32 * 1024 * 1024) throw new Error(`${path}: export exceeds 32 MiB.`);
    }
    const selected = args.floor === undefined ? undefined : integers(args.floor, 1, "--floor")[0];
    const crop = args.crop === undefined ? undefined : integers(args.crop, 4, "--crop");
    const overlays = args.overlays ? args.overlays.split(",") : [];
    const [port] = integers(args.port, 1, "--port");
    if (port < 1 || port > 65535) throw new Error("Port must be between 1 and 65535.");

    const browser = await chromium.launch({ executablePath: process.env.CHROME_BIN || undefined });
    try {
        const page = await browser.newPage();
        const response = await page.goto(`http://127.0.0.1:${port}/generated.html`);
        if (!response?.ok()) throw new Error("Could not open the generated viewer; start ./map-editor first.");
        if (
            (args.constructed || args.review)
            && !await page.evaluate(() => typeof window.renderReviewPNG === "function")
        ) {
            throw new Error(
                "The built map editor does not support floor review. Rebuild the frontend before retrying.",
            );
        }
        async function writePNG(data, floor) {
            const prefix = "data:image/png;base64,";
            if (!data.startsWith(prefix)) throw new Error("Browser did not return PNG data.");
            const source = args.constructed ? "constructed" : "generated";
            const output = args["all-floors"]
                ? join(args.output, `${source}-${args.compare ? `${view}-` : ""}z${floor}.png`)
                : args.output;
            await writeFile(output, Buffer.from(data.slice(prefix.length), "base64"), { flag: "wx" });
            console.log(output);
        }
        if (args.constructed) {
            await page.waitForFunction(() => typeof window.renderConstructionPNG === "function");
            if (args.tileset !== undefined) {
                await page.locator("#tileset").selectOption(args.tileset, { timeout: 5000 });
                await page.waitForFunction(() =>
                    !document.querySelector("#asset-warning").textContent.startsWith("Loading tileset")
                );
            }
            const floors = JSON.parse(await readFile(args.input, "utf8"));
            const levels = Object.keys(floors).map(Number).sort((a, b) => b - a);
            if (!levels.length) throw new Error("No construction floors to render.");
            for (const floor of args["all-floors"] ? levels : [selected ?? (levels.includes(0) ? 0 : levels[0])]) {
                if (!Object.hasOwn(floors, floor)) throw new Error(`No construction floor at z ${floor}.`);
                await writePNG(
                    await page.evaluate(([data, bounds]) => window.renderConstructionPNG(data, bounds), [
                        floors[floor],
                        crop,
                    ]),
                    floor,
                );
            }
            return;
        }
        await page.locator("#export-file").setInputFiles(args.input);
        await page.waitForFunction(() => {
            const status = document.querySelector("#notice").textContent;
            return status && status !== "Reading export…";
        });
        const status = await page.locator("#notice").textContent();
        if (!(await page.locator("#floor").isEnabled())) throw new Error(status);
        if (args.compare) {
            await page.locator("#compare-file").setInputFiles(args.compare);
            await page.waitForFunction(previous => {
                const status = document.querySelector("#notice").textContent;
                return status && status !== previous && status !== "Reading export…";
            }, status);
            if (!(await page.locator("#view-field").isVisible())) {
                throw new Error(await page.locator("#notice").textContent());
            }
            if (args.alignment === "relative") {
                if (!(await page.locator("#alignment option[value=relative]").isEnabled())) {
                    throw new Error("Relative alignment requires a facility origin in both exports.");
                }
                await page.locator("#alignment").selectOption("relative");
            }
        }
        const ready = () => page.waitForFunction(() => !document.querySelector("#download").disabled);
        await ready();
        if (args.tileset !== undefined) {
            await page.locator("#tileset").selectOption(args.tileset, { timeout: 5000 });
            await ready();
        }
        const warning = await page.locator("#asset-warning").textContent();
        if (args.review && warning) throw new Error(warning);
        if (warning) console.error(`map-editor: ${warning}`);
        const levels = args["all-floors"]
            ? await page.locator("#floor option").evaluateAll(options => options.map(option => Number(option.value)))
            : [
                selected ?? await page.locator("#floor option").evaluateAll(options => {
                    const floors = options.map(option => Number(option.value));
                    return floors.includes(0) ? 0 : floors[0];
                }),
            ];
        for (const floor of levels) {
            const data = await page.evaluate(({ review, ...options }) => {
                const render = review ? window.renderReviewPNG : window.renderGeneratedPNG;
                return render(options);
            }, { floor, crop, overlays, view, review: args.review });
            await writePNG(data, floor);
        }
    } finally {
        await browser.close();
    }
}

main().catch(error => {
    console.error(`map-editor: ${error.message}`);
    process.exitCode = 1;
});
