import { chromium } from "@playwright/test";
import { stat, writeFile } from "node:fs/promises";
import { extname, join } from "node:path";
import { parseArgs } from "node:util";

const help = `Usage: node render-generated.mjs --input EXPORT.json --output MAP.png [options]
       node render-generated.mjs --input EXPORT.json --output DIRECTORY --all-floors [options]

  --floor Z        Render a specific exported floor (default: z 0 if present, otherwise highest)
  --all-floors     Render one PNG per exported floor into an existing directory
  --crop X,Y,X,Y   Crop to inclusive absolute map-square bounds
  --overlays LIST  Comma-separated overlay names, e.g. segments,doors,walkability
  --tileset ID     Select an alternate game tileset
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
            output: { type: "string" },
            floor: { type: "string" },
            "all-floors": { type: "boolean" },
            crop: { type: "string" },
            overlays: { type: "string" },
            tileset: { type: "string" },
            port: { type: "string", default: "8765" },
            help: { type: "boolean" },
        },
    });
    if (args.help) {
        console.log(help);
        return;
    }
    if (!args.input || !args.output) throw new Error("Both --input and --output are required.");
    if (args["all-floors"] && args.floor !== undefined) throw new Error("Choose --floor or --all-floors, not both.");
    if (args["all-floors"]) {
        if (!(await stat(args.output)).isDirectory()) {
            throw new Error("--all-floors expects an existing output directory.");
        }
    } else if (extname(args.output).toLowerCase() !== ".png") throw new Error("Output must be a .png file.");
    const input = await stat(args.input);
    if (!input.isFile()) throw new Error("Input must be a regular export file.");
    if (input.size > 32 * 1024 * 1024) throw new Error("Export exceeds 32 MiB.");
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
        await page.locator("#export-file").setInputFiles(args.input);
        await page.waitForFunction(() => {
            const status = document.querySelector("#notice").textContent;
            return status && status !== "Reading export…";
        });
        const status = await page.locator("#notice").textContent();
        if (!(await page.locator("#floor").isEnabled())) throw new Error(status);
        const ready = () => page.waitForFunction(() => !document.querySelector("#download").disabled);
        await ready();
        if (args.tileset !== undefined) {
            await page.locator("#tileset").selectOption(args.tileset, { timeout: 5000 });
            await ready();
        }
        const warning = await page.locator("#asset-warning").textContent();
        if (warning) console.error(`map-editor: ${warning}`);
        const levels = args["all-floors"]
            ? await page.locator("#floor option").evaluateAll(options => options.map(option => Number(option.value)))
            : [selected];
        for (const floor of levels) {
            const data = await page.evaluate(options => window.renderGeneratedPNG(options), { floor, crop, overlays });
            const prefix = "data:image/png;base64,";
            if (!data.startsWith(prefix)) throw new Error("Browser did not return PNG data.");
            const output = args["all-floors"] ? join(args.output, `generated-z${floor}.png`) : args.output;
            await writeFile(output, Buffer.from(data.slice(prefix.length), "base64"), { flag: "wx" });
            console.log(output);
        }
    } finally {
        await browser.close();
    }
}

main().catch(error => {
    console.error(`map-editor: ${error.message}`);
    process.exitCode = 1;
});
