// The pixel data below is used only for the generated review sheets.
const art = new Map([...compiled].map(([pixels, key]) => [key, JSON.parse(pixels)]));
const scene = blank(16 * 32, 10 * 32);
function connected(entry, mask) {
    for (let [id, m] of Object.entries(forms)) {
        for (let turn = 0; turn < 4; turn++) {
            if (m === mask) return [entry.additional_tiles.find((t) => t.id === id).fg, turn];
            m = ((m & 1) << 1) | ((m & 2) << 2) | ((m & 8) >> 1) | ((m & 4) >> 2);
        }
    }
    throw Error("Invalid connection mask " + mask);
}
// Weighted alternatives and directional frames are different kinds of arrays.
function previewFrame(fg, turns, random = false) {
    if (Array.isArray(fg) && typeof fg[0] === "object") fg = fg[random ? rnd(fg.length) : 0].sprite;
    if (Array.isArray(fg)) return art.get(fg[Math.max(0, turns) % fg.length]);
    let image = art.get(fg);
    while (turns-- > 0) image = rotate(image);
    return image;
}
function place(x, y, key, rot = 0, mask = null, target = scene) {
    const e = unique.get(key);
    let f = e.fg;
    if (mask !== null) [f, rot] = connected(e, mask);
    const im = previewFrame(f, rot, true);
    im.forEach((row, j) =>
        row.forEach((c, i) => {
            if (c) {
                const line = target[32 * y + j];
                line[32 * x + i] = blend(line[32 * x + i], c);
            }
        }),
    );
}
seed = 11;
const roadAt = (x, y) => x === 6 || x === 12 || y === 3 || (y === 7 && x >= 6);
for (let y = 0; y < 10; y++)
    for (let x = 0; x < 16; x++) {
        if (roadAt(x, y)) {
            let m =
                (roadAt(x, y + 1) ? 1 : 0) +
                (roadAt(x + 1, y) ? 2 : 0) +
                (roadAt(x - 1, y) ? 4 : 0) +
                (roadAt(x, y - 1) ? 8 : 0);
            place(x, y, y === 3 ? "om_rural_road_major" : "road", 0, m);
            continue;
        }
        if (x >= 7 && x <= 9 && y >= 4 && y <= 6) {
            place(x, y, plan[y - 4][x - 7]);
            continue;
        }
        let k =
            x < 2
                ? "forest_thick"
                : x < 4
                  ? "forest"
                  : x === 4
                    ? "field"
                    : x >= 15
                      ? "forest"
                      : x === 5 && y === 5
                        ? "shelter"
                        : x === 5 && y > 6
                          ? "field"
                          : x >= 10 && x <= 11 && y === 4
                            ? "s_lot"
                            : x === 10 && y === 5
                              ? "s_pharm"
                              : x === 11 && y === 5
                                ? "s_grocery"
                                : x === 13 && y === 4
                                  ? "s_gas"
                                  : x === 13 && y === 5
                                    ? "s_hardware"
                                    : (x === 9 && y === 1) || (x === 13 && y === 8)
                                      ? "park"
                                      : "house_03";
        place(x, y, k, y === 2 ? 2 : x === 5 ? 3 : 0);
    }
for (let x = 7; x < 12; x++) place(x, 3, "overmap_path");
place(6, 3, "player_male");
place(6, 3, "cursor");
png(new URL("../../district.png", out), scene, 2);

// Compare the same symbols against dark, busy and light backgrounds.
{
    const markers = [
        "player_male",
        "npc_female",
        "overmap_remembered_vehicle",
        "cursor",
        "highlight",
        "overmap_path",
        "overmap_path_above",
        "overmap_path_below",
        "mission_cursor",
        ...["n", "ne", "e", "se", "s", "sw", "w", "nw", "up", "down"].map((d) => "mission_arrow_" + d),
    ];
    const backdrops = ["unknown_terrain", "lake_surface", "forest_thick", "field", "road", plan[1][1]];
    const panel = blank(32 * markers.length, 32 * backdrops.length);
    for (const [y, bg] of backdrops.entries()) {
        for (const [x, key] of markers.entries()) {
            place(x, y, bg, 0, bg === "road" ? 6 : null, panel);
            place(x, y, key, 0, null, panel);
        }
    }
    png(new URL("../../navigation.png", out), panel, 2);
    const networks = [...unique].filter(([, entry]) => entry.multitile);
    const joins = blank(32 * 16, 32 * networks.length);
    for (const [y, [key]] of networks.entries())
        for (let mask = 0; mask < 16; mask++) place(mask, y, key, 0, mask, joins);
    png(new URL("../../connections.png", out), joins, 2);
    // Compare road classes along the same bend, straight and junction.
    const roads = blank(32 * 8, 32 * 8);
    for (const [i, key] of [
        "dirt_road",
        "om_rural_road_small",
        "road",
        "om_rural_road_major",
    ].entries()) {
        const layout = [
            [6, 15, 6, 6, 6, 5, 3, 6],
            [0, 9, 0, 0, 0, 10, 12, 0],
        ];
        const fixed = {
            6: [key, 1],
            9: [key, 0],
            15: ["dirt_road_4way", 0],
            5: ["dirt_road_turn", 0],
            3: ["dirt_road_turn", 1],
            10: ["dirt_road_turn", 2],
            12: ["dirt_road_turn", 3],
        };
        for (const [row, masks] of layout.entries())
            for (const [x, mask] of masks.entries()) {
                const y = i * 2 + row;
                if (!mask) place(x, y, "field", 0, null, roads);
                else if (i === 0) place(x, y, ...fixed[mask], null, roads);
                else place(x, y, key, 0, mask, roads);
            }
    }
    png(new URL("../../roads.png", out), roads, 2);
    const conditions = read("weather_type")
        .map((r) => r.definition.id)
        .filter((k) => k !== "null");
    const sky = blank(32 * conditions.length, 32);
    for (const [x, key] of conditions.entries()) place(x, 0, key, 0, null, sky);
    png(new URL("../../weather.png", out), sky, 2);
}

// Reassemble the actual assigned pieces, including direction suffixes. Empty
// positions remain unpainted. This is a proof of the source, not a game capture.
const proofs = new URL("../../proofs/", out);
mkdirSync(proofs, { recursive: true });
function rotate(g) {
    return g[0].map((_, i) => g.map((row) => row[g[0].length - 1 - i]));
}
const assemblies = read("placements");
// A rule's chunk is fixed even when the final layout depends on joins.
for (const [site, { modules, phases }] of Object.entries(assemblies)) {
    for (const [index, rule] of (phases || []).flat().entries()) {
        if (!rule.chunk) continue;
        const positions = rule.chunk.map(({ overmap, pos }) => {
            const [key, , raw] = modules[overmap];
            return [key, pos, raw];
        });
        assemblies[site + "_chunk_" + index + "_" + (rule.name || "")] = { positions };
    }
}
for (const [name, { positions }] of Object.entries(assemblies)) {
    const floors = new Set(positions.filter(([, p]) => p).map(([, p]) => p[2]));
    for (const z of floors) {
        const cells = positions.filter(([, p]) => p && p[2] === z);
        if (cells.length < 2) continue;
        const xs = cells.map(([, p]) => p[0]),
            ys = cells.map(([, p]) => p[1]);
        const x0 = Math.min(...xs),
            y0 = Math.min(...ys),
            w = Math.max(...xs) - x0 + 1,
            h = Math.max(...ys) - y0 + 1;
        // Skip the world boundary, which encloses an entire overmap.
        if (w * h > 1024) continue;
        const sheet = blank(w * 32, h * 32);
        for (const [key, [x, y], raw] of cells) {
            const entry = unique.get(key);
            if (!entry) continue;
            let fg = entry.fg;

            let turns = entry.rotates
                ? ["north", "west", "south", "east"].indexOf(raw.slice(key.length + 1))
                : 0;
            if (entry.multitile) {
                // om_lines names the closed end of a dead end.
                const suffix = raw.slice(key.length + 1);
                const sides =
                    { end_south: "n", end_west: "e", end_north: "s", end_east: "w", isolated: "" }[
                        suffix
                    ] ?? suffix;
                const mask = [...sides].reduce((m, d) => m | { s: 1, e: 2, w: 4, n: 8 }[d], 0);
                [fg, turns] = connected(entry, mask);
            }
            const cell = previewFrame(fg, turns);
            if (!cell) throw Error("Cannot render " + key);
            for (let j = 0; j < 32; j++)
                for (let i = 0; i < 32; i++) sheet[32 * (y - y0) + j][32 * (x - x0) + i] = cell[j][i];
        }
        png(new URL(name.replace(/[^a-z0-9_-]/gi, "_") + "_" + z + ".png", proofs), sheet, 2);
    }
}
