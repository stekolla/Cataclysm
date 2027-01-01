import { execFile } from "node:child_process";
import { createHash } from "node:crypto";
import { promisify } from "node:util";

const exec = promisify(execFile);
const components = ["wasm_engine", "game_data", "visual_assets", "browser_player", "browser_harness"];
const labels = {
    wasm_engine: "WASM engine",
    game_data: "Game data",
    visual_assets: "Visual assets",
    browser_player: "Browser player",
    browser_harness: "Browser harness",
};

async function inspectDisk(preset = "wasm-tiles") {
    const { stdout } = await exec("python3", [
        "scripts/artifact_identity.py", "--build-root", "out/build", "--disk-only", "--json", "--preset", preset,
    ], { timeout: 30_000 });
    return JSON.parse(stdout).components;
}

export class BrowserArtifacts {
    constructor(inspect, preset = "wasm-tiles") {
        this.inspect = inspect ?? (() => inspectDisk(preset));
        this.available = {};
        this.loaded = {};
    }

    async refresh() {
        try {
            this.available = await this.inspect();
        } catch (error) {
            this.available = Object.fromEntries(components.map(name => [
                name, { status: "UNKNOWN", reason: `could not check artifact identity: ${error.message}` },
            ]));
        }
        return this.snapshot();
    }

    async beginLoad() {
        await this.refresh();
        if (!this.loaded.browser_harness) {
            this.captureHarness();
        }
        this.loading = { available: this.available, files: new Map() };
        this.loaded = { browser_harness: this.loaded.browser_harness };
    }

    captureHarness() {
        this.loaded.browser_harness ??= this.available.browser_harness ?? { status: "UNKNOWN" };
    }

    // Fingerprint the response bytes, not the file at a later time or the latest manifest.
    track(file, stream, response) {
        const loading = this.loading;
        if (!loading) return;
        const digest = createHash("sha256");
        stream.on("data", chunk => digest.update(chunk));
        response.once("finish", () => {
            const key = `web/${file}`;
            const hash = digest.digest("hex");
            if (!loading.files.has(key)) loading.files.set(key, hash);
            else if (loading.files.get(key) !== hash) loading.files.set(key, null);
        });
    }

    finishLoad() {
        const loading = this.loading;
        this.loading = undefined;
        if (!loading) return;
        for (const name of components.filter(name => name !== "browser_harness")) {
            const expected = loading.available[name];
            const names = Object.keys(expected?.files ?? {});
            const files = Object.fromEntries(names.map(file => [file, loading.files.get(file)]));
            const observed = names.length && names.every(file => files[file]);
            if (observed && names.every(file => files[file] === expected.files[file])) {
                this.loaded[name] = expected;
            } else {
                this.loaded[name] = {
                    status: "UNKNOWN",
                    files: observed ? files : undefined,
                    reason: "initialization did not serve the recorded artifact bytes",
                };
            }
        }
    }

    snapshot() {
        const matches = Object.fromEntries(components.map(name => {
            const loaded = this.loaded[name];
            const available = this.available[name];
            if (name === "browser_harness" && loaded?.artifact_fingerprint && available?.artifact_fingerprint) {
                return [name, loaded.artifact_fingerprint === available.artifact_fingerprint];
            }
            if (!loaded?.files || !available?.files) return [name, null];
            return [name, Object.entries(loaded.files).every(([file, hash]) => hash === available.files[file])];
        }));
        return { available: this.available, loaded: this.loaded, matches };
    }
}

export function artifactStatusLines(identity) {
    return components.map(name => {
        const available = identity?.available?.[name];
        const matches = identity?.matches?.[name];
        const observed = identity?.loaded?.[name];
        const status = matches === true ? "matches disk" : matches === false ? "differs from disk" : "unknown";
        return `${labels[name]}: ${available?.status ?? "UNKNOWN"} on disk; loaded ${status}` +
            (observed?.status === "STALE" || observed?.status === "UNKNOWN" ? ` (${observed.status} at load)` : "");
    });
}

export function artifactWarnings(identity) {
    return components.flatMap(name => {
        const status = identity?.available?.[name]?.status ?? "UNKNOWN";
        const loaded = identity?.loaded?.[name]?.status ?? "UNKNOWN";
        const match = identity?.matches?.[name];
        const warnings = [];
        if (status !== "CURRENT") warnings.push(`${labels[name]} on disk is ${status}.`);
        if (match === false) warnings.push(`${labels[name]} loaded by this session differs from disk.`);
        else if (match == null) warnings.push(`${labels[name]} loaded by this session could not be verified.`);
        else if (loaded !== "CURRENT") warnings.push(`${labels[name]} was ${loaded} when loaded.`);
        return warnings;
    });
}
