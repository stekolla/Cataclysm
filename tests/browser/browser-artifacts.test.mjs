import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { EventEmitter } from "node:events";
import test from "node:test";
import { BrowserArtifacts, artifactWarnings } from "../../scripts/browser-artifacts.mjs";

const sha256 = bytes => createHash("sha256").update(bytes).digest("hex");
const wasm = "cataclysm-tiles.wasm";
const build = (bytes, harness = "first") => ({
    wasm_engine: {
        status: "CURRENT",
        artifact_fingerprint: sha256(bytes),
        files: { [`web/${wasm}`]: sha256(bytes) },
    },
    browser_harness: { status: "CURRENT", artifact_fingerprint: harness },
});

function serve(identity, bytes, finish = true) {
    const stream = new EventEmitter();
    const response = new EventEmitter();
    identity.track(wasm, stream, response);
    stream.emit("data", Buffer.from(bytes));
    if (finish) response.emit("finish");
}

test("a rebuild does not relabel the loaded page or harness", async () => {
    let disk = build("first binary");
    const identity = new BrowserArtifacts(async () => disk);
    await identity.beginLoad();
    serve(identity, "first binary");
    identity.finishLoad();
    assert.equal(identity.snapshot().matches.wasm_engine, true);

    disk = build("second binary", "second");
    const status = await identity.refresh();
    assert.equal(status.loaded.wasm_engine.artifact_fingerprint, sha256("first binary"));
    assert.equal(status.matches.wasm_engine, false);
    assert.equal(status.matches.browser_harness, false);
    assert.match(artifactWarnings(status).join(" "), /WASM engine loaded by this session differs/);

    await identity.beginLoad();
    serve(identity, "second binary");
    identity.finishLoad();
    assert.equal(identity.snapshot().matches.wasm_engine, true);
    assert.equal(identity.snapshot().matches.browser_harness, false);
});

test("mismatched or incomplete responses cannot inherit a build receipt", async () => {
    const identity = new BrowserArtifacts(async () => build("expected"));
    await identity.beginLoad();
    serve(identity, "unexpected");
    identity.finishLoad();
    assert.equal(identity.snapshot().loaded.wasm_engine.status, "UNKNOWN");
    assert.equal(identity.snapshot().matches.wasm_engine, false);

    await identity.beginLoad();
    serve(identity, "expected", false);
    identity.finishLoad();
    assert.equal(identity.snapshot().loaded.wasm_engine.status, "UNKNOWN");
    assert.equal(identity.snapshot().matches.wasm_engine, null);
});
