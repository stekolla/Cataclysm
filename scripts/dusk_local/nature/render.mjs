// Input and output are native RGBA bytes. The Python entry point owns PNG I/O
// and checks the assembled sprite dimensions before installing the new pixels.
import { readFileSync } from "node:fs";
import { Sprite } from "./pixels.mjs";
import { aquatic } from "./aquatic.mjs";
import { ground, relief } from "./terrain.mjs";
import { plant, specimen } from "./plants.mjs";
import { shore, water } from "./water.mjs";

const jobs = JSON.parse(readFileSync(0, "utf8"));
for (const { kind, type, variant, input, base, grass, produce, connections } of jobs) {
    const tile = new Sprite();
    if (grass) ground(tile, 9, variant);
    else if (base) {
        tile.drawImage({ data: Buffer.from(base, "base64") }, 0, 0);
    }
    if (kind === "ground") ground(tile, type, variant);
    else if (kind === "plant") plant(tile, type, variant, 0, 0);
    else if (kind === "specimen") {
        specimen(
            tile,
            type,
            0,
            0,
            variant,
            input && { data: Buffer.from(input, "base64") },
            produce,
        );
    } else if (kind === "aquatic") aquatic(tile, type, variant, connections);
    else if (kind === "relief")
        relief(tile, type, 0, 0, [3, 12].includes(type) ? 2 : 1, variant);
    else if (kind === "shore") shore(tile, type);
    else if (kind === "water") water(tile, type, variant);
    else throw Error("Unknown nature painter " + kind);
    console.log(Buffer.from(tile.data).toString("base64"));
}
