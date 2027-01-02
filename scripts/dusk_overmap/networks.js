// Landscape and route sprites use ground colors and centered joins from the base Dusk set.
function weatheredGround(cx, cy, rx, ry, [fringe, soil, center]) {
    const phase = rnd(30) / 5;
    for (let y = cy - ry - 2; y <= cy + ry + 2; y++) {
        for (let x = cx - rx - 2; x <= cx + rx + 2; x++) {
            const dx = (x - cx) / rx;
            const dy = (y - cy) / ry;
            const angle = Math.atan2(dy, dx);
            const edge = 0.9 + 0.1 * Math.sin(3 * angle + phase) + 0.07 * Math.cos(7 * angle);
            const distance = Math.hypot(dx, dy) / edge;
            if (distance > 1) continue;
            r(x, y, 1, 1, distance > 0.83 ? fringe : distance > 0.55 ? soil : center);
        }
    }
}

function drawHoneycomb(keep) {
    // A sixteen-pixel honeycomb repeats on both sides of the 32-pixel cell.
    for (let y = -8; y < 40; y += 8) {
        for (let x = -8; x < 40; x += 16) {
            const u = x + (Math.abs(y / 8) % 2 ? 8 : 0);
            if (!keep(u, y)) continue;
            // The center may lie in the neighboring tile. Both slices use the same wax.
            const cell = (Math.floor(u / 8) & 3) + (Math.floor(y / 8) & 3);
            const wax = cell < 2 ? "#ffcc63" : cell > 4 ? "#694531" : "#926036";
            poly(
                "#423329",
                u,
                y - 5,
                u + 7,
                y - 2,
                u + 7,
                y + 3,
                u,
                y + 6,
                u - 7,
                y + 3,
                u - 7,
                y - 2,
            );
            poly(
                "#be8b49",
                u,
                y - 4,
                u + 6,
                y - 1,
                u + 6,
                y + 2,
                u,
                y + 5,
                u - 6,
                y + 2,
                u - 6,
                y - 1,
            );
            poly(
                wax,
                u,
                y - 3,
                u + 4,
                y - 1,
                u + 4,
                y + 1,
                u,
                y + 3,
                u - 4,
                y + 1,
                u - 4,
                y - 1,
            );
            dash(u - 2, y - 2, 4, "#edbd6c");
        }
    }
}

// Match the concept sheet's branching colonies. The center belongs to
// the landmark. Slice the surrounding growth only after drawing it all.
function colonyPatch(group, colors) {
    const savedGrid = grid, savedSeed = seed;
    const fungal = group === "fungal", triffid = group === "triffid";
    seed = hash(group);
    grid = blank(160, 96);
    function depthAt(x, y) {
        const u = x + (fungal ? 204 : triffid ? 255 : 153);
        const noise = Math.sin(u / 14 + y / 8) + Math.cos(y / 13 - u / 9)
            + 0.4 * Math.sin(u / 4 + y / 5) + 0.22 * Math.sin(u / 2 - y / 3);
        return 48 - Math.hypot((x - 80) * 0.77, (y - 48) * 1.14) + noise * 5;
    }
    for (let y = 0; y < 96; y++) {
        for (let x = 0; x < 160; x++) {
            const d = depthAt(x, y);
            if (d > 0) grid[y][x] = colors[d > 25 ? 2 : d > 10 ? 1 : 0];
        }
    }
    for (let i = 0; i < 27; i++) {
        let angle = i * 2 * Math.PI / 27;
        let x = 80, y = 48;
        const length = 8 + rnd(7);
        for (let j = 0; j < length; j++) {
            const a = x + Math.round(Math.cos(angle) * 6) + rnd(7) - 3;
            const b = y + Math.round(Math.sin(angle) * 4) + rnd(5) - 2;
            if (depthAt(a, b) < -3) break;
            if (triffid) {
                line(x, y, a, b, "#233d29", 3);
                line(x, y, a, b, j < 4 ? "#94ab53" : "#76954c", j < 4 ? 2 : 1);
            } else line(x, y, a, b, fungal ? "#b7a5d2" : "#af6978", j < 4 ? 2 : 1);
            x = a;
            y = b;
            if (!rnd(4)) angle += rnd(3) - 1;
        }
    }
    for (let i = 0; i < (fungal ? 100 : triffid ? 135 : 56); i++) {
        const x = rnd(160), y = rnd(96);
        if (depthAt(x, y) < (fungal || triffid ? -4 : 1)) continue;
        if (triffid) {
            const w = 2 + rnd(3);
            oval(x, y + 1, w + 1, 3, "#1c392d");
            oval(x, y, w, 3, rnd(2) ? "#688d49" : "#547b39");
            dash(x - 2, y - 2, w, "#b9ce65");
            if (!rnd(3)) dash(x - 1, y, 2, amber);
        } else if (fungal) {
            const w = 1 + rnd(4);
            oval(x, y + 2, w, 2, "#4b5261");
            oval(x, y, w, Math.ceil(w / 2), rnd(2) ? "#aab9b3" : "#b9a3cc");
            dash(x - 1, y - 1, 2, cold);
        } else {
            oval(x, y, 3, 2, "#352639");
            dash(x - 1, y - 1, 2, "#d0817f");
        }
    }
    // Only soften the perimeter. Internal cuts must preserve the veins.
    for (let y = 0; y < 96; y++) {
        for (let x = 0; x < 160; x++) {
            const edge = Math.min(x, y, 159 - x, 95 - y);
            if (edge < 6 && grid[y][x]) {
                const alpha = ["00", "26", "59", "8c", "bd", "e6"][edge];
                grid[y][x] = edge ? grid[y][x] + alpha : null;
            }
        }
    }
    const patch = grid;
    grid = savedGrid;
    seed = savedSeed;
    return (x, y) => patch.slice(32 + y * 32, 64 + y * 32)
        .map((row) => row.slice(64 + x * 32, 96 + x * 32));
}
const fungalPatch = colonyPatch("fungal", ["#586760", "#66697a", "#55546a"]);
const triffidPatch = colonyPatch("triffid", ["#4f6948", "#42643e", "#274c3a"]);
const miGoPatch = colonyPatch("migo", ["#514e4d", "#564457", "#422f46"]);

// Black goo reads by its silhouette and the small cold reflections on
// each bulge. Keep the bodies dark even against underground rock.
const blobBlack = "#080910", blobSkin = "#151521", blobGlint = "#b9d9e2";
function blobBead(x, y, size) {
    const h = Math.ceil(size * 0.7);
    oval(x, y + 1, size, h, blobBlack);
    oval(x, y, size, h, "#343448");
    oval(x, y + 1, size - 1, h, "#0d0d17");
    dash(x - size + 1, y - h + 1, size, "#6c7794");
    dash(x - 1, y - h, Math.ceil(size / 2), blobGlint);
    if (size >= 4) dash(x + 2, y + h - 1, 2, "#575372");
}

function blobSink() {
    oval(16, 17, 11, 8, blobBlack);
    oval(16, 16, 10, 7, "#474662");
    oval(16, 15, 9, 6, "#1e1d32");
    oval(16, 15, 8, 5, "#020207");
    trail("#8588ae", 7, 15, 9, 12, 14, 10, 19, 10, 22, 11);
    dash(11, 11, 4, blobGlint);
    trail("#646586", 12, 21, 18, 21, 22, 19, 23, 17);
    dash(18, 21, 3, blobGlint);
    blobBead(7, 19, 3);
    blobBead(24, 12, 2);
}

function blobPool() {
    const saved = grid;
    grid = blank(96, 96);
    // Merge uneven lobes before shading so a single slick flows across
    // the center and the eight surrounding tiles.
    const lobes = [
        [48, 48, 23, 19], [29, 43, 13, 9], [37, 31, 10, 7], [57, 29, 8, 9],
        [67, 40, 12, 8], [72, 52, 13, 6], [60, 62, 12, 11], [38, 63, 11, 7],
        [27, 59, 9, 6], [18, 40, 7, 4], [63, 71, 5, 6],
    ];
    for (let y = 0; y < 96; y++) {
        for (let x = 0; x < 96; x++) {
            let d = Infinity;
            for (const [a, b, w, h] of lobes) {
                d = Math.min(d, (Math.hypot((x - a) / w, (y - b) / h) - 1) * h);
            }
            d += 0.9 * Math.sin(x / 3 + y / 2) + 0.55 * Math.sin(x - y / 3);
            if (d > 5) continue;
            grid[y][x] = d > 2 ? "#1f182d44" : d > 0 ? "#2a243a90"
                : d > -2 ? blobBlack : d > -3 ? "#39374b" : d > -6 ? blobSkin : blobBlack;
        }
    }
    for (const bead of [
        [18, 39, 4], [27, 41, 6], [34, 44, 3], [36, 30, 5], [42, 33, 2],
        [55, 28, 6], [62, 31, 3], [68, 39, 5], [73, 42, 2], [78, 51, 4],
        [58, 61, 5], [66, 63, 4], [62, 72, 3], [39, 63, 5], [30, 58, 4],
        [26, 60, 2], [11, 56, 2], [18, 66, 4], [26, 71, 2], [38, 77, 2],
        [58, 84, 2], [78, 69, 3], [82, 65, 2], [86, 33, 3], [72, 24, 4],
        [67, 17, 2], [48, 13, 3], [28, 19, 3], [19, 26, 2], [10, 32, 2],
    ]) blobBead(...bead);
    const patch = grid;
    grid = saved;
    return (x, y) => patch.slice(32 + y * 32, 64 + y * 32)
        .map((row) => row.slice(32 + x * 32, 64 + x * 32));
}
const slimePatch = blobPool();

// Draw these after shaping the colony floor. An isolated tile must still
// show the whole silhouette, including the outer petals and pod tips.
const fungalStages = ["fungal_buds", "fungal_flowers", "fungal_bloom"];
function fungalGrowth(stage) {
    const shadow = "#342a49", vein = "#82c5ba";
    for (const [x, y] of [[4, 17], [9, 7], [19, 4], [27, 11], [26, 24], [9, 27]]) {
        line(15, 21, x, y, shadow, 3);
        trail(vein, 16, 22, x + 1, y + 1, x - 2, y);
        oval(x, y, 2, 1, "#b7ded1");
    }
    if (stage === "fungal_buds") {
        for (const [x, y] of [[8, 15], [22, 13], [15, 9]]) {
            line(15, 24, x, y, shadow, 3);
            line(16, 23, x + 1, y, vein, 2);
            oval(x, y, 4, 6, shadow);
            oval(x, y, 3, 5, "#9562ae");
            oval(x, y - 2, 2, 3, "#e6adee");
            r(x - 1, y - 4, 1, 3, cold);
            trail(vein, x - 3, y + 1, x, y + 4, x + 3, y + 1);
        }
        return;
    }
    const bloom = stage === "fungal_bloom";
    const flowers = bloom ? [[16, 15, 7]] : [[9, 15, 3], [22, 11, 3], [18, 21, 4]];
    for (const [x, y, size] of flowers) {
        for (let layer = 0; layer < 3; layer++) {
            for (let i = 0; i < 6; i++) {
                const a = i * Math.PI / 3;
                const u = x + Math.round(size * Math.cos(a));
                const v = y + Math.round(size * Math.sin(a));
                const radius = Math.round(size * 0.55);
                if (!layer) oval(u, v + 1, radius + 1, radius + 1, shadow);
                else if (layer === 1) oval(u, v, radius, radius, bloom ? "#ae74c3" : "#d786b5");
                else oval(u, v - 1, radius - 1, radius - 1, bloom ? "#e5b6fa" : "#ffe1e8");
            }
        }
        oval(x, y, size - 1, size - 1, shadow);
        oval(x, y, size - 2, size - 2, "#eca55b");
        dash(x - 1, y - 1, 2, "#fff4b7");
        if (bloom) {
            oval(x, y, 4, 4, "#76488f");
            oval(x, y, 2, 3, vein);
            dash(x - 1, y - 2, 2, cold);
        }
    }
}

function fungalGround() {
    grid = fungalPatch(0, 0);
    oval(16, 16, 10, 9, "#514961");
}

{
    const rotating = { rotates: true };
    const rock = "#242f3b";
    const dirt = "#79674e";
    const shallowWater = "#3a7884";
    const deepWater = "#1b4156";
    const concrete = "#7b9294";
    const cropSoil = "#67583f";
    const grassEdge = "#7c956d";

    function countryRoad(mask, forest, paved) {
        base();
        const signs = [];
        if (forest) {
            // Keep canopy off the connected road edges so its shoulder reads
            // through a row of otherwise irregular trees.
            for (const [x, y, adjacent] of [
                [7, 8, 12],
                [24, 9, 10],
                [7, 24, 5],
                [24, 24, 3],
            ]) {
                if ((mask & adjacent) === adjacent) continue;
                oval(x, y + 1, 5, 3, "#385445");
                signs.push({ x, y, draw: (a, b) => tree(a, b, x % 2) });
            }
        }
        roadSurface(mask, paved ? "om_rural_road_small" : "dirt_road");
        if (forest) return uprightFrames(signs);
    }

    // Match the actual road sides of north-facing rural and agricultural mapgen.
    for (const [suffix, mask] of [
        ["", 9],
        ["_3way", 11],
        ["_turn", 5],
        ["_turn1", 3],
    ]) {
        for (const forest of [false, true]) {
            const forestSuffix = forest ? "_forest" : "";
            claim(
                `rural_road${suffix}${forestSuffix}`,
                () => countryRoad(mask, forest, true),
                { rotates: true, directional: forest },
            );
        }
    }
    for (const [keys, mask, forest] of [
        ["dirt_road dirtroad agricultural_track", 9, false],
        ["dirt_road_3way agricultural_track_tee", 7, false],
        ["dirt_road_turn", 5, false],
        ["dirt_road_4way", 15, false],
        ["dirt_road_forest", 9, true],
        ["dirt_road_3way_forest", 7, true],
        ["dirt_road_turn_forest", 5, true],
    ]) {
        replaceArt(keys, () => countryRoad(mask, forest, false), { rotates: true, directional: forest });
    }

    replaceArt("road_nesw_manhole", () => {
        route(15, "road");
        oval(16, 16, 4, 4, ink);
        oval(16, 16, 3, 3, concrete);
        dash(14, 15, 5, deep);
        dash(14, 17, 5, deep);
    });
    claim(
        "railroad_level_crossing",
        () => {
            route(9, "road");
            r(0, 11, 32, 10, ink);
            r(0, 12, 32, 8, dirt);
            for (let x = 1; x < 32; x += 4) r(x, 12, 1, 8, "#b88b6a");
            for (const y of [14, 17]) dash(0, y, 32, silver);
            r(10, 9, 12, 2, "#ddac6b");
            r(10, 21, 12, 2, "#ddac6b");
        },
        rotating,
    );

    // Rivers carry an eight-pixel bank on each dry side. Inner bites and
    // outer bends meet that bank at the same positions on neighboring edges.
    function paintBank(distance) {
        water();
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const d = distance(x, y);
                if (d < 0) r(x, y, 1, 1, meadow);
                else if (d < 1) r(x, y, 1, 1, grassEdge);
                else if (d < 2.5) r(x, y, 1, 1, shallowWater);
            }
        }
    }

    replaceArt("river", () => paintBank((x, y) => y - 8 - Math.sin((x * Math.PI) / 31) * 2), rotating);
    for (const corner of ["ne", "nw", "se", "sw"]) {
        for (const inner of [false, true]) {
            replaceArt(`river_${inner ? "c_not_" : ""}${corner}`, () =>
                paintBank((x, y) => {
                    const a = corner.endsWith("w") ? x : 31 - x;
                    const b = corner.startsWith("n") ? y : 31 - y;
                    return inner
                        ? (a + b - 8) / Math.SQRT2
                        : Math.min(a, b) - 8 - 3 * Math.exp(-Math.abs(a - b) / 4);
                }),
            );
        }
    }

    // Sample the channel down its center. Each end meets the midpoint of
    // its edge at a right angle so any two rotated variants can join.
    function stream(key, variantIndex) {
        grassland();
        const bend = key === "stream_corner";
        const spring = key === "stream_end";
        const swing = (variantIndex % 2 ? 1 : -1) * (3 + rnd(5));
        const phase = rnd(628) / 100;
        const path = seq(65).map((i) => {
            const t = i / 64;
            const envelope = Math.sin(Math.PI * t) ** 2;
            if (bend) {
                const angle = t * Math.PI / 2;
                const radius = 16 + envelope * (swing * 0.48 + 1.4 * Math.cos(angle * 2 + phase));
                return [radius * Math.cos(angle), radius * Math.sin(angle)];
            }
            if (spring) return [16 + swing * (1 - t) ** 2, 12 + 20 * t];
            return [16 + envelope * (swing + 3 * Math.cos(2 * Math.PI * t + phase)), 32 * t];
        });
        const banks = [];
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                let distance = Infinity;
                for (const [a, b] of path)
                    distance = Math.min(distance, (x + 0.5 - a) ** 2 + (y + 0.5 - b) ** 2);
                const rim = Math.min(x, y, 31 - x, 31 - y);
                const fade = Math.min(1, rim / 6);
                const noise = 0.8 * Math.sin(x * 0.4 + y * 0.3 + phase)
                    + 0.5 * Math.cos(x * 0.7 - y * 0.5) + rnd(3) * 0.32 - 0.32;
                const pool = spring ? Math.max(0, 1 - Math.abs(y - 12) / 10) * 3 : 0;
                // At the seam measure across the channel, even if an inside
                // bank is closer to the next bend than to its own endpoint.
                let d = Math.sqrt(distance) - fade * (noise + pool);
                if (rim === 0) {
                    if ((!spring && y === 0) || (!bend && y === 31)) d = Math.abs(x - 15.5);
                    else if (bend && x === 0) d = Math.abs(y - 15.5);
                    else continue;
                }
                if (d > 7) continue;
                grid[y][x] = d < 2.6 ? lake : d < 4 ? "#316e80" : d < 5 ? "#538f90"
                    : d < 6 ? "#a69b72" : "#697950";
                if (rim > 3 && d > 5 && d < 7 && !rnd(20)) banks.push([x, y]);
                if (rim > 3 && d < 2 && !rnd(44)) dash(x - 1, y, 2, "#599ba6");
            }
        }
        for (const [x, y] of banks) {
            dash(x - 1, y, 3, "#405b42");
            dash(x, y - 1, 2, "#85985d");
            if (rnd(2)) r(x - 1, y - 2, 1, 2, moss);
        }
    }
    for (const key of ["stream", "stream_corner", "stream_end"]) {
        variant([key], 12, (i) => stream(key, i), true);
        register(tiles.at(-1));
    }

    function pond(kind) {
        if (kind !== "discovery") grassland();
        const bog = kind === "bog", spring = kind === "spring";
        // Offset lobes form a cove. Turn the shoreline with the terrain,
        // then place reflections and vegetation in screen space.
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const d = Math.min(Math.hypot(x - 12, y - 17) - 8,
                    Math.hypot(x - 19, y - 12) - 7, Math.hypot(x - 22, y - 19) - 5)
                    + Math.sin(x + y / 2) * 0.6 + Math.cos(y * 1.4) * 0.5 + (spring ? 2 : 0);
                if (d < 2) grid[y][x] = d > 1 ? "#547051" : d > 0 ? "#84905e"
                    : d > -2 ? bog ? "#54795f" : "#58989a"
                    : bog ? "#284e4b" : spring ? "#287d8a" : lake;
            }
        }
        const signs = [[12, 16], [19, 12], [21, 19]].map(([x, y]) => ({
            x, y, draw(a, b) {
                dash(a - 2, b, 4, bog ? "#507871" : teal);
                dash(a, b - 1, 2, spring ? cold : "#699fa6");
            },
        }));
        for (const [x, y] of [[7, 13], [16, 24], [26, 17]]) {
            signs.push({ x, y, draw(a, b) {
                oval(a, b, 3, 1, "#295044");
                for (const i of [-2, 0, 2]) {
                    r(a + i, b - 3, 1, 4, moss);
                    dash(a + i, b - 4, 1, "#d8b576");
                }
            } });
        }
        if (kind === "forest" || bog) {
            for (const [x, y, k] of [[6, 6, 3], [11, 7, 2], [25, 6, 4], [7, 24, 3], [23, 25, 2]]) {
                signs.push({ x, y, draw: (a, b) => drawCrown(a, b, 4, k) });
            }
        }
        if (spring) signs.push({ x: 15, y: 15, draw(a, b) {
            oval(a, b, 4, 2, "#69c4bb");
            oval(a, b, 3, 1, "#287d8a");
            dash(a - 1, b - 2, 2, cold);
        } });
        return uprightFrames(signs);
    }
    for (const [id, kind] of [
        ["pond_field", "open"],
        ["pond_forest", "forest"],
        ["pond_swamp", "bog"],
        ["natural_spring", "spring"],
    ])
        claim(id, () => pond(kind), { rotates: true, directional: true });

    discovery("mx_pond", () => { grid = pond("discovery")[0]; });

    function lakeFloor() {
        base(deepWater, 20);
        for (let y = 5; y < 32; y += 7) {
            const x = 3 + rnd(13);
            dash(x, y, 13, "#356578");
            dash(x + 3, y - 1, 7, "#3b7282");
            dash(x + 7, y + 1, 8, "#244b61");
        }
    }
    claim("lake_bed lake_bed_lab_entrance_roof island_sand_lakebed", lakeFloor);
    claim("island_sand island_sand_column", () => {
        water();
        weatheredGround(15, 16, 15, 14, ["#316e80", shallowWater, "#94b7a4"]);
        weatheredGround(15, 16, 12, 10, ["#c9b78b", "#bfa779", "#988a5c"]);
        return uprightFrames([[12, 12], [19, 18]].map(([x, y]) =>
            ({ x, y, draw: (a, b) => dash(a - 1, b, 3, "#d5bc87") })));
    }, { rotates: true, directional: true });

    // Both banks stay visible beside the bridge. The north-facing bridgehead
    // points away from the water, with the deck joining on its south edge.
    function bridgeDeck(rail, approach = false) {
        water();
        if (approach) {
            // Continue the lake's shallow shelf past the abutments. Paint the
            // bank up to the deck and keep the road shoulders on dry land.
            for (let x = 0; x < 32; x++) {
                const bank = 7 + Math.round(3 * Math.sin((x * Math.PI) / 31));
                r(x, 0, 1, bank - 4, meadow);
                r(x, bank - 4, 1, 2, "#697950");
                r(x, bank - 2, 1, 2, "#a69b72");
                r(x, bank, 1, 1, "#94b7a4");
                r(x, bank + 1, 1, 3, "#538f90");
                r(x, bank + 4, 1, 5, "#316e80");
                r(x, bank + 9, 1, 7, lake);
            }
            const bank = grid;
            grid = bank.slice(0, 5);
            roadSurface(9, "road");
            grid = bank;
        }
        const first = approach ? 5 : 0;
        r(24, first, 3, 32 - first, "#112d4266");
        r(6, first, 20, 32 - first, "#183746");
        r(7, first, 18, 32 - first, slate);
        r(9, first, 14, 32 - first, tar);
        for (const x of [7, 24]) {
            r(x, first, 1, 32 - first, concrete);
            for (let y = 6; y < 32; y += 8) {
                r(x - 1, y, 3, 3, ink);
                r(x - 1, y, 2, 2, "#a9a38c");
            }
        }
        if (rail) {
            r(12, 0, 8, 32, "#584f4b");
            for (let y = 1; y < 32; y += 4) dash(12, y, 8, "#b88b6a");
            for (const x of [14, 17]) r(x, 0, 1, 32, silver);
        } else {
            for (let y = approach ? 10 : 2; y < 32; y += 8) {
                r(14, y, 4, 4, "#b79965");
                r(15, y, 2, 4, "#ebc582");
            }
        }
    }
    replaceArt("bridge bridge_road bridge_under", () => bridgeDeck(false), rotating);
    replaceArt("railroad_bridge", () => bridgeDeck(true), rotating);
    replaceArt("bridgehead_ramp bridgehead_ground", () => bridgeDeck(false, true), rotating);

    function damDeck(roadway, ramp) {
        if (ramp) route(9, "road");
        else water();
        r(6, ramp ? 10 : 0, 20, ramp ? 22 : 32, ink);
        r(7, ramp ? 11 : 0, 18, ramp ? 21 : 32, concrete);
        r(9, ramp ? 12 : 0, 14, ramp ? 20 : 32, roadway ? tar : slate);
        for (let y = ramp ? 17 : 1; y < 32; y += 8) {
            if (roadway) r(15, y, 2, 4, gold);
            else {
                dash(10, y, 12, silver);
                dash(10, y + 4, 12, deep);
            }
        }
    }
    claim("dam", () => damDeck(false, false), rotating);
    claim("dam_road", () => damDeck(true, false), rotating);
    claim("damhead_ground damhead_ramp", () => damDeck(true, true), rotating);
    claim(
        "dam_under dam_center_under",
        () => {
            water();
            for (const y of [6, 22]) {
                panel(6, y, 20, 5, concrete, silver, slate);
                for (let x = 10; x < 24; x += 5) r(x, y + 1, 2, 3, ink);
            }
        },
        rotating,
    );

    // Preserve recognizable official runway geometry and distinguish runway
    // safety fields, terminals and parking without implying aircraft are present.
    function runway(strip, mark) {
        base();
        const horizontal = strip === "horizontal";
        if (horizontal) {
            r(0, 6, 32, 20, ink);
            r(0, 7, 32, 18, tar);
            for (const y of [9, 22]) dash(0, y, 32, chalk);
            for (let x = 3; x < 32; x += 8) r(x, 15, 4, 2, bone);
            if (mark) {
                const x = mark === "start" ? 2 : 26;
                for (const y of [11, 13, 18, 20]) dash(x, y, 4, bone);
            }
        } else {
            const edge = strip === "west" ? 13 : strip === "east" ? 0 : 0;
            const width = strip === "east" ? 19 : 32 - edge;
            r(edge, 0, width, 32, tar);
            if (strip !== "center") r(strip === "west" ? 15 : 16, 0, 2, 32, chalk);
            if (strip === "center") for (let y = 3; y < 32; y += 8) r(15, y, 2, 4, bone);
            if (mark === "start" || mark === "end") {
                const y = mark === "start" ? 3 : 26;
                for (let x = edge + 4; x < edge + width - 3; x += 5) r(x, y, 2, 4, bone);
            }
        }
    }
    claim(
        group("runway").filter((id) => !["runway_start", "runway_end"].includes(id)),
        () => runway("horizontal"),
        rotating,
    );
    claim("runway_start", () => runway("horizontal", "start"), rotating);
    claim("runway_end", () => runway("horizontal", "end"), rotating);
    claim("s_air_runway_l", () => runway("horizontal", "start"), rotating);
    claim("s_air_runway_r", () => runway("horizontal", "end"), rotating);
    claim(
        "s_air_runway s_air_runway_B s_air_runway_hangars s_air_runway_term",
        () => runway("horizontal"),
        rotating,
    );
    for (const strip of ["west", "center", "east"]) {
        const prefix = `airport_runway_${strip}`;
        const idsInStrip = ids.filter((id) => id === prefix || id.startsWith(`${prefix}_`));
        claim(
            idsInStrip.filter((id) => !/_marked_[07]$/.test(id)),
            () => runway(strip),
            rotating,
        );
        claim(
            idsInStrip.filter((id) => /_marked_0$/.test(id)),
            () => runway(strip, "start"),
            rotating,
        );
        claim(
            idsInStrip.filter((id) => /_marked_7$/.test(id)),
            () => runway(strip, "end"),
            rotating,
        );
    }
    claim("airport_runway_airliner_end", () => runway("center", "end"), rotating);
    claim(
        group("commercial airport runway safety field"),
        () => {
            base();
            for (let x = 3; x < 32; x += 8) {
                dash(x, 14, 4, grassEdge);
                dash(x + 1, 17, 3, grassEdge);
            }
        },
        rotating,
    );
    for (const [column, strip] of [
        [0, "west"],
        [1, "center"],
        [2, "east"],
    ]) {
        const runwayIds = group("military airfield runway").filter((id) => id.endsWith(`_${column}`));
        claim(runwayIds, () => runway(strip), rotating);
    }

    function cultivars(kind) {
        if (kind === "crop") return cropRows(0, 0, 32, 32);
        base(cropSoil);
        for (let x = 3; x < 32; x += kind === "hay" ? 8 : 6) {
            r(x - 1, 0, 4, 32, "#534c38");
            r(x, 0, 2, 32, kind === "hay" ? "#a18c50" : "#506349");
            for (let y = 3; y < 32; y += 8) {
                if (kind === "trees") {
                    oval(x, y, 3, 3, fir);
                    oval(x - 1, y - 1, 2, 2, pine);
                    if (x % 3 === 0) dash(x, y, 1, rust);
                } else {
                    dash(x, y, 2, kind === "hay" ? "#c9af6d" : moss);
                }
            }
        }
    }

    claim(group("orchard", "apple orchard"), () => {
        grassland();
        const trees = [];
        for (const x of [6, 16, 25]) {
            for (const y of [8, 23]) {
                oval(x, y, 5, 4, "#58694f99");
                trees.push({ x, y, draw(a, b) {
                    // Compact trees fit both row spacings after a quarter turn.
                    oval(a, b + 4, 4, 2, fir);
                    r(a, b + 1, 1, 5, "#dea56c");
                    drawCrown(a, b - 1, 4, 3);
                    for (const [dx, dy] of [[-3, -1], [0, -3], [1, 0]])
                        r(a + dx, b + dy, 2, 2, red);
                } });
            }
        }
        return uprightFrames(trees);
    }, { rotates: true, directional: true });
    claim(
        group("grape farm"),
        () => {
            cultivars("vines");
            for (let x = 3; x < 32; x += 6) {
                r(x + 2, 0, 1, 32, "#504440");
                for (let y = 3; y < 32; y += 8) dash(x, y, 2, "#a47891");
            }
        },
        rotating,
    );
    claim(group("hay field"), () => cultivars("hay"));
    // A north-facing lot has its fence on the south edge for a vertical
    // run, the north edge for a horizontal run and south/west for a turn.
    for (const [id, sides] of [
        ["farm_lot_wire_straight_v", "s"],
        ["farm_lot_wire_straight_v_open", "s"],
        ["farm_lot_wire_straight_h", "n"],
        ["farm_lot_wire_turn_v", "sw"],
        ["farm_lot_wire_turn_v_open", "sw"],
        ["farm_lot_wire_turn_h", "sw"],
    ]) {
        replaceArt(
            id,
            () => {
                for (const side of sides) {
                    for (let i = 0; i < 32; i++) {
                        const depth = 3 + (i % 7 < 3 ? 1 : 0);
                        for (let j = 0; j < depth; j++) {
                            const x = side === "w" ? j : i;
                            const y = side === "w" ? i : side === "s" ? 31 - j : j;
                            grid[y][x] = j === 2 ? (i % 6 === 0 ? chalk : "#83796a") : meadow;
                        }
                    }
                }
                if (id.endsWith("_open")) r(13, 21, 6, 11, "#b7a581");
                // Only the fence and its entrance rotate with the lot.
                const border = grid;
                grid = blank(32, 32);
                cultivars("crop");
                return seq(4).map((turns) =>
                    turnSiteGrid(border, turns).map((row, y) => row.map((c, x) => c ?? grid[y][x])),
                );
            },
            { directional: true, rotates: true },
        );
    }
    claim("farm_dairy_twd_11", () => countryRoad(9, false, false), rotating);

    function pit(fill, rim = slate, surface = false) {
        base(surface ? meadow : rock, 22);
        oval(16, 17, 12, 9, ink);
        oval(16, 16, 11, 8, rim);
        oval(16, 17, 9, 6, fill);
        dash(12, 11, 8, "#9ea495");
        dash(9, 13, 3, "#8a9184");
    }

    claim("cave", () => pit(ink, "#62746d", true));
    claim("cave_rat", () => pit(ink, "#62746d"));
    claim("cave_underground cave_rat_underground cavern spider_pit_under", () => {
        pit(deep);
        for (const [x, y] of [
            [10, 21],
            [20, 20],
            [25, 12],
        ]) {
            poly("#586672", x - 3, y + 2, x, y - 3, x + 3, y + 2);
        }
    });
    claim("ws_giant_sinkhole_1", () => pit(ink, "#776955", true));
    claim("ws_giant_sinkhole_2", () => pit(deep, "#645968"));
    claim("spider_pit", () => {
        pit(deep, "#616f68", true);
        for (const [x, y] of [
            [10, 14],
            [21, 14],
            [20, 22],
        ])
            line(16, 17, x, y, "#929e89");
    });
    for (const id of ["slimepit", "slimepit_down"]) {
        claim(id, () => {
            grid = slimePatch(0, 0);
            if (id === "slimepit_down") blobSink();
            else blobBead(15, 15, 7);
        });
    }
    function crater() {
        weatheredGround(16, 16, 15, 14, ["#616452", "#766452", "#514537"]);
        weatheredGround(15, 17, 12, 11, ["#857569", "#6e5142", "#40363a"]);
        weatheredGround(14, 18, 8, 7, ["#55423a", "#413536", "#302d32"]);
        for (let i = 0; i < 32; i++) {
            const angle = i * 2 * Math.PI / 32;
            const radius = 8 + rnd(6);
            const x = 16 + Math.round(radius * Math.cos(angle));
            const y = 16 + Math.round(radius * Math.sin(angle));
            dash(x, y, 1 + rnd(2), i % 3 ? "#9b8875" : "#524a43");
        }
    }
    claim("crater", () => {
        base();
        crater();
    });
    discovery("mx_crater", crater);
    claim("rift", () => {
        base(rock, 24);
        poly(ink, 6, 0, 19, 0, 25, 10, 21, 19, 24, 32, 11, 32, 9, 24, 13, 16, 5, 8);
        trail(rust, 13, 0, 11, 8, 20, 15, 15, 23, 18, 31);
        trail("#d38a55", 12, 1, 13, 7, 18, 13);
    });
    claim("hellmouth nether_lesser_incursion", () => {
        base();
        weatheredGround(16, 16, 15, 14, ["#5d5b4a", "#594141", "#3d3037"]);
        poly(ink, 6, 7, 12, 5, 15, 12, 25, 15, 21, 22, 24, 27, 18, 26, 14, 20, 17, 17, 10, 14);
        trail(rust, 8, 8, 13, 12, 12, 15, 22, 17, 17, 22, 21, 25);
        trail(amber, 12, 12, 14, 15, 21, 17, 18, 20);
        trail("#8e5350", 13, 13, 9, 17, 7, 17, 5, 20);
        trail("#8e5350", 20, 17, 22, 11, 26, 10);
        dash(18, 17, 2, gold);
    });

    for (const acid of [false, true]) {
        claim(acid ? "acid_anthill" : "anthill", () => {
            base();
            const soil = acid ? "#8f905c" : "#9b7954";
            weatheredGround(16, 18, 14, 12, ["#62694d", "#73634a", soil]);
            trail(soil, 16, 17, 9, 18, 8, 23, 4, 25);
            trail(soil, 16, 17, 22, 12, 22, 8, 26, 7);
            trail(soil, 16, 17, 21, 23, 25, 25, 29, 25);
            oval(16, 19, 11, 5, "#453e36");
            oval(16, 17, 9, 5, soil);
            oval(16, 16, 7, 4, acid ? "#b9af67" : "#bd9668");
            oval(16, 16, 3, 2, ink);
            dash(11, 20, 9, acid ? "#657948" : dirt);
            oval(6, 24, 2, 1, "#453e36");
            oval(25, 8, 2, 1, "#453e36");
        });
        for (const id of ["food", "larvae", "queen"]) {
            claim(
                `${acid ? "acid_" : ""}ants_${id}`,
                () => {
                    // The canonical chamber has a north passage in the mutable special.
                    route(8, acid ? "acid_ants" : "ants");
                    oval(16, 17, 11, 10, ink);
                    oval(16, 17, 10, 9, acid ? "#69753a" : "#91643d");
                    oval(16, 17, 8, 7, acid ? "#424d30" : "#4c392f");
                    if (id === "food") {
                        for (const [x, y, w] of [[11, 16, 3], [18, 13, 3], [20, 20, 4], [13, 21, 2]]) {
                            oval(x, y, w, 2, "#372e28");
                            dash(x - w + 1, y - 1, w * 2 - 2, "#c0905d");
                            dash(x, y, w, "#96724b");
                        }
                    } else if (id === "larvae") {
                        for (const [x, y] of [[12, 14], [18, 14], [14, 19], [20, 20]]) {
                            oval(x, y + 1, 2, 2, "#817d5e");
                            oval(x, y, 2, 2, "#d6ceb0");
                            dash(x - 1, y - 1, 2, "#f1e7cb");
                        }
                    } else {
                        const abdomen = acid ? "#b4bd56" : "#b96c57";
                        for (const y of [13, 16, 19]) {
                            line(13, y, 9, y + 2, "#232327");
                            line(18, y, 22, y + 2, "#232327");
                        }
                        oval(16, 19, 6, 5, "#27262a");
                        oval(16, 19, 4, 4, abdomen);
                        oval(16, 14, 2, 3, "#30262c");
                        oval(16, 11, 2, 2, "#47343b");
                        dash(14, 18, 4, acid ? "#d9dc84" : "#d99971");
                    }
                },
                rotating,
            );
        }
    }

    claim("hive", () => {
        base("#605f46", 15);
        drawHoneycomb(() => true);
    });
    for (const stage of fungalStages) {
        claim(stage, () => {
            fungalGround();
            fungalGrowth(stage);
        });
    }

    function triffidFlower(small = false) {
        const radius = small ? 6 : 10;
        oval(16, 17, radius + 5, radius + 3, ink);
        for (let i = 0; i < 9; i++) {
            const a = i * Math.PI * 2 / 9;
            const x = 16 + Math.round(Math.cos(a) * radius);
            const y = 16 + Math.round(Math.sin(a) * (radius - 1));
            oval(x, y, 5, 5, "#35552e");
            oval(x, y - 1, 4, 3, "#90ab52");
            dash(x - 2, y - 3, 4, lichen);
        }
        oval(16, 16, 8, 7, fir);
        oval(16, 15, 6, 5, "#c84e2f");
        oval(16, 14, 4, 3, gold);
        dash(14, 12, 4, "#fff2a0");
    }
    // The eight field tiles share an ID. The renderer places each slice
    // relative to the visible grove, even after the whole site turns.
    claim("triffid_field", () => {
        grassland();
        for (const [x, y] of [[6, 8], [25, 15], [15, 24]]) {
            oval(x, y, 3, 2, "#698849");
            dash(x - 1, y - 1, 2, amber);
        }
    });
    for (const id of ["triffid_sprout", "triffid_grove"]) {
        claim(id, () => {
            grid = triffidPatch(0, 0);
            triffidFlower(id === "triffid_sprout");
        });
    }
    claim("triffid_grove_roof triffid_grove_z2 triffid_grove_z3", () => {
        woods(2);
        triffidFlower();
    });

    // The suffixes describe mapgen variants. Follow the actual nine
    // placements, drawing the entire root system before slicing it.
    const roots = read("placements")["overmap_special/Triffid Grove"].positions
        .filter(([key]) => key.startsWith("triffid_roots"));
    seed = hash("triffid_roots");
    grid = blank(96, 96);
    lot(0, 0, 96, 96, "#242f3b");
    for (const [key, [x, y]] of roots) {
        if (!x && !y) continue;
        const u = 48 + 32 * x, v = 48 + 32 * y;
        const bend = 5 + rnd(6);
        const a = 48 + x * 18 + y * bend, b = 48 + y * 18 - x * bend;
        for (const [width, color] of [[12, "#172331"], [9, "#493e38"], [5, "#875c3c"], [2, "#c29758"]]) {
            const d = Math.floor(width / 2);
            line(48 - d, 48 - d, a - d, b - d, color, width);
            line(a - d, b - d, u - d, v - d, color, width);
        }
        for (const sign of [-1, 1]) {
            const e = u + sign * 8 * y, f = v - sign * 8 * x;
            line(u, v, e, f, "#936e42", 3);
            line(e, f, e + x * 6, f + y * 6, "#cf995e", 1);
            oval(e, f, 3, 2, "#526438");
            dash(e - 1, f - 1, 2, lichen);
        }
        oval(u, v, 5, 4, "#513930");
        oval(u, v - 1, 3, 2, "#bb7946");
    }
    oval(48, 48, 12, 10, "#382c2d");
    oval(48, 47, 9, 7, "#70402d");
    oval(48, 47, 6, 5, ink);
    dash(45, 42, 6, amber);
    const rootSheet = grid;
    for (const [key, [x, y]] of roots) {
        claim(key, () => {
            grid = rootSheet.slice(32 + y * 32, 64 + y * 32)
                .map((row) => row.slice(32 + x * 32, 64 + x * 32));
        }, rotating);
    }
    claim("triffid_finale triffid_sprout_finale", () => {
        pit("#59483d", "#6d7052");
        for (const [x, y] of [[4, 5], [25, 4], [25, 26], [6, 25]])
            trail("#bc8851", x, y, x, 14, 16, 16);
        oval(16, 16, 8, 8, "#492133");
        oval(16, 15, 6, 6, "#b83f43");
        oval(15, 13, 4, 3, "#ed7749");
        dash(13, 12, 4, gold);
    });

    claim("rock_border", () => base(rock, 16));
    claim("surface_vein_indicator standing_stones", () => {
        base();
        for (const [x, y, width, height] of [
            [5, 17, 8, 5],
            [13, 10, 11, 9],
            [22, 19, 6, 4],
        ]) {
            panel(x, y, width, height, "#798583", "#a5ae9e", slate);
        }
    });
    claim("ore_vein", () => {
        base(rock, 26);
        trail(ink, 3, 20, 9, 17, 16, 18, 20, 10, 27, 8);
        for (const [x, y] of [[7, 18], [13, 17], [18, 14], [22, 10]]) {
            oval(x, y + 1, 4, 3, deep);
            poly("#b08969", x - 3, y, x, y - 3, x + 3, y, x + 1, y + 2);
            dash(x - 1, y - 1, 2, gold);
        }
    });

    // Subterranean landmarks share the surrounding strata, not the
    // standing stones, launch buildings or tower icons seen above.
    for (const key of ["om_depth_temple_stairs", "temple_finale"]) {
        seed = hash(key);
        add(key, () => {
            base(rock, 26);
            panel(4, 4, 24, 24, "#60554b", "#bc9362", deep);
            tile(8, 8, 16, 16, "#322d39");
            for (const x of [6, 23]) for (const y of [6, 23])
                tile(x, y, 4, 4, "#ffcf70");
            if (key === "om_depth_temple_stairs") {
                for (let i = 0; i < 5; i++) dash(10 + i, 10 + i * 2, 12 - i * 2, "#edbc7d");
            } else {
                poly("#b8704c", 16, 9, 23, 16, 16, 23, 9, 16);
                poly("#ffda86", 16, 12, 20, 16, 16, 20, 12, 16);
                r(15, 14, 2, 4, ink);
            }
        });
        register(tiles.at(-1));
    }
    claim("silo_1 silo_2 silo_3 silo_4 silo_finale", () => {
        base(rock, 26);
        for (const [size, color] of [[13, ink], [12, slate], [10, deep], [7, ink], [5, "#973f38"], [3, silver]])
            oval(16, 16, size, size, color);
        for (const x of [7, 23]) for (const y of [7, 23]) r(x, y, 2, 2, amber);
        dash(14, 14, 3, "#dce1ca");
        panel(22, 13, 8, 6, slate, silver, deep);
    });
    claim("lab_subway_vent_shaft-1 lab_subway_vent_shaft-2 lab_subway_vent_shaft-3 lab_subway_vent_shaft-4", () => {
        base(rock, 24);
        panel(7, 7, 18, 18, slate, silver, deep);
        oval(16, 16, 7, 7, ink);
        for (const [x, y] of [[12, 13], [19, 12], [20, 19], [13, 20]])
            line(15, 15, x - 1, y - 1, "#7899a2", 3);
        oval(16, 16, 2, 2, deep);
        dash(15, 15, 2, amber);
    });
    const metalTints = {
        gold: "#c3a462",
        silver: "#b0c6cc",
        lead: "#8596a0",
        copper: "#bd795f",
        tin: "#9cb4a9",
        iron: "#8c7765",
        banded_iron: "#ac6d52",
        tetrahedrite: "#7e979c",
        chalcopyrite: "#ad9b59",
        galena: "#86949e",
        galenau: "#a5a273",
        coppin: "#ba8b65",
        bronzium: "#ba9868",
        electrumite: "#c8b47d",
    };
    for (const [metal, color] of Object.entries(metalTints)) {
        const id = `omt_ore_vein_${metal}`;
        function outcrop() {
            const stones = [];
            for (const [x, y, size] of [
                [8, 21, 4],
                [14, 15, 4],
                [18, 10, 3],
                [23, 5, 4],
            ]) {
                stones.push({ x, y, draw(a, b) {
                    oval(a, b + 1, size + 1, 3, "#263638");
                    oval(a, b, size, 2, color);
                    dash(a - 1, b - 1, 2, silver);
                } });
            }
            return uprightFrames(stones);
        }
        claim(id, () => {
            grassland();
            weatheredGround(16, 16, 13, 12, ["#536055", "#55574f", "#434a48"]);
            trail("#333e41", 3, 26, 10, 19, 17, 14, 17, 9, 26, 3);
            return outcrop();
        }, { rotates: true, directional: true });
        // The same prospecting terrain can also be generated in bedrock.
        add("om_depth_" + id, () => {
            seed = hash("om_depth_" + id);
            base("#242f3b", 26);
            trail("#111e2b", 3, 27, 10, 19, 17, 14, 17, 9, 26, 3);
            trail(color, 5, 25, 10, 19, 16, 15, 17, 9, 25, 4);
            return outcrop();
        }, { rotates: true, directional: true });
        register(tiles.at(-1));
    }

    // Reserve the pickaxe for access points. Plain drift cells repeat underground.
    function mineRock() {
        base(rock);
        for (let a = 0; a < 50; a++) {
            let x = rnd(32),
                y = rnd(32);
            if (x < 6 || x > 25 || y < 5 || y > 25) r(x, y, 3, 2, "#52616b");
        }
    }
    claim(["mine", ...group("mine tunnels")], () => {
        mineRock();
        for (const x of [4, 24]) {
            tile(x, 5, 4, 21, "#966138");
            dash(x + 1, 8, 2, gold);
        }
        tile(3, 4, 26, 4, "#bb8550");
        for (let x = 8; x < 25; x += 5) r(x, 25, 3, 2, slate);
    });
    // Each shaft occupies two cells. Keep its ladder visible beside the pickaxe.
    claim("mine_shaft_middle_east mine_shaft_lower_east", () => {
        mineRock();
        panel(8, 6, 16, 21, "#5b6470", "#8f9890", deep);
        tile(11, 9, 10, 15, ink);
        for (const x of [14, 17]) r(x, 10, 1, 13, "#c1ad80");
        for (let y = 12; y < 23; y += 3) dash(14, y, 4, "#c1ad80");
    });
    claim("mine_down mine_finale mine_shaft_middle mine_shaft_lower", () => {
        mineRock();
        for (let x of [4, 24]) {
            tile(x, 5, 5, 23, "#bc8353");
            dash(x + 1, 8, 3, gold);
        }
        tile(3, 4, 27, 6, "#ba804d");
        dash(4, 5, 25, gold);
        for (let [x, y] of [
            [6, 6],
            [24, 6],
        ])
            r(x, y, 2, 2, ink);
        stamp(
            "SSSSSSS............/..SSSSSSS........../.....SSSSSS...SS.../.......SSSSSSSSSS../........SSSSSSSS.../.........SSSSSS..../.........OSSSSS..../........OOOSSSSS.../.......OOO..SSSS.../......OOO....SSS.../.....OOO......SSS../....OOO........SS../...OOO.........SS../..OOO...........S../.OOO............S../.OO.............S..".split(
                "/",
            ),
            7,
            10,
            { S: cold, O: amber, ".": null },
        );
    });
    claim(
        "cs_open_sewer",
        () => {
            base(pave);
            routeBand(9, 5, deep);
            routeBand(9, 3, "#558078");
            for (let y = 3; y < 32; y += 8) dash(14, y, 4, "#83ada0");
        },
        rotating,
    );
    // The tower itself is above ground. Its shaft abuts the sewer on
    // the south side of the north-facing placement.
    claim("water_tower_-1zl", () => {
        route(1, "sewer");
        for (const x of [6, 24]) for (const y of [6, 24]) tile(x, y, 3, 3, slate);
        panel(8, 8, 16, 16, "#49616e", silver, ink);
        oval(16, 16, 6, 6, ink);
        oval(16, 16, 5, 5, "#276387");
        dash(14, 13, 5, teal);
        for (const x of [12, 16]) r(x, 15, 1, 7, "#d5ad65");
        for (const y of [16, 18, 20]) dash(13, y, 3, chalk);
    }, rotating);

    // One connected cistern, with the corner and edge modules turned
    // by the placement. Keep the central stair landing above the water.
    for (const part of ["corner", "edge", "tank"]) {
        claim("water_tower_" + part, () => {
            base("#21516a", 10);
            for (const [x, y] of [[11, 8], [22, 23], [5, 26]]) {
                dash(x, y, 5, "#3b788b");
                dash(x + 2, y - 1, 2, "#62a1a4");
            }
            if (part !== "tank") {
                for (let y = 0; y < 32; y++) {
                    for (let x = 0; x < 32; x++) {
                        const d = part === "corner" ? Math.min(x, y, (x + y - 5) * 0.7) : y;
                        if (d < 8) grid[y][x] = d < 1 ? rock : d < 3 ? ink : d < 4 ? silver
                            : d < 6 ? slate : "#326d7e";
                    }
                }
            }
            for (const x of [11, 20]) for (const y of [11, 20]) tile(x, y, 2, 2, concrete);
            if (part === "tank") {
                panel(8, 8, 16, 16, slate, silver, ink);
                tile(11, 11, 10, 10, ink);
                for (let y = 12; y < 20; y += 2) dash(13, y, 6, gold);
            }
        }, rotating);
    }

    // Four sewer connections enter a shared gallery, with the lower
    // treatment basins flanking the south outlet.
    for (let y = 0; y < 2; y++) {
        for (let x = 0; x < 3; x++) {
            claim("sewage_treatment_" + x + "_" + y + "_-1", () => {
                base(rock);
                const left = x ? 0 : 3, right = x === 2 ? 29 : 32;
                const top = y ? 0 : 3, bottom = y ? 29 : 32;
                r(left, top, right - left, bottom - top, "#465562");
                if (!x) r(left, top, 2, bottom - top, concrete);
                if (x === 2) r(right - 2, top, 2, bottom - top, concrete);
                dash(left, y ? bottom - 2 : top, right - left, concrete);
                if (x === 1 || !y) {
                    const mask = x === 1 ? (y ? 9 : 15) : 6;
                    routeBand(mask, 4, ink);
                    routeBand(mask, 3, concrete);
                    routeBand(mask, 2, "#386b64");
                    if (x === 1) {
                        panel(9, 10, 14, 12, slate, silver, ink);
                        for (let u = 12; u < 21; u += 3) r(u, 12, 1, 8, ink);
                    } else {
                        for (const u of [7, 16, 22]) tile(u, 23, 5, 5, "#54877c");
                        for (let v = 6; v < 11; v += 2) dash(12, v, 8, chalk);
                    }
                } else {
                    oval(16, 13, 12, 11, ink);
                    oval(16, 13, 11, 10, silver);
                    oval(16, 13, 9, 8, "#35675e");
                    line(10, 7, 22, 19, teal, 2);
                    tile(14, 11, 5, 5, concrete);
                }
            }, rotating);
        }
    }

    function utilityLadder(x, y) {
        panel(x - 3, y - 4, 7, 9, slate, silver, ink);
        r(x - 2, y - 2, 5, 5, ink);
        for (const d of [-2, 0, 2]) dash(x - 1, y + d, 3, gold);
    }

    // The three service tiles form one pump line. Its branches use the
    // same cross-section as the public sewer.
    for (const [id, mask] of [["pump_station_3", 7], ["pump_station_4", 9], ["pump_station_5", 12]]) {
        claim(id, () => {
            route(mask, "sewer");
            panel(19, 9, 10, 14, "#475962", concrete, ink);
            if (id === "pump_station_4") utilityLadder(23, 15);
            else {
                oval(24, 15, 4, 4, ink);
                oval(24, 14, 3, 3, "#67918a");
                dash(21, 23, 6, rust);
            }
        }, rotating);
    }

    claim("retirement_community_sewer", () => {
        route(5, "sewer");
        utilityLadder(20, 12);
    }, rotating);

    claim("sewer_sub_station", () => {
        // The transfer hall is enclosed. The west annex is separate from
        // the municipal sewer and contains its map racks.
        base(rock);
        panel(7, 5, 20, 24, "#536570", concrete, ink);
        panel(3, 8, 8, 7, "#495962", concrete, ink);
        oval(17, 17, 6, 4, ink);
        oval(17, 16, 4, 2, "#4c7b72");
        utilityLadder(17, 9);
        utilityLadder(17, 24);
        dash(10, 15, 3, "#6eaaa6");
        dash(22, 15, 3, "#6eaaa6");
    }, rotating);

    function subwayPlatform(mask) {
        const eastWest = Boolean(mask & 6) && !(mask & 9);
        route(eastWest ? ((mask & 2 ? 1 : 0) | (mask & 4 ? 8 : 0)) : mask, "subway");
        for (const x of [3, 23]) {
            const platform = (top, height) => {
                panel(x, top, 6, height, "#5b737b", "#8fa9a6", deep);
                r(x === 3 ? 8 : 23, top + 2, 1, height - 4, "#c4ae74");
                dash(x + 1, top + 4, 3, "#304d5b");
            };
            if (!eastWest && (mask & 6)) {
                platform(3, 7);
                platform(22, 7);
            } else {
                platform(3, 26);
                dash(x + 1, 21, 3, "#304d5b");
            }
        }
        utilityLadder(6, !eastWest && (mask & 6) ? 6 : 16);
        if (eastWest) grid = turnSiteGrid(grid);
    }
    claim("underground_sub_station urban_subway", () => subwayPlatform(9), rotating);
    claim("mine_shaft_lower_sub_station", () => subwayPlatform(1), rotating);
    claim("microlab_sub_station", () => subwayPlatform(8), rotating);
    claim("underground_lab_cargo_stationA_sub_station", () => subwayPlatform(9), rotating);
    for (let mask = 1; mask <= 15; mask++) {
        add("om_subway_station_" + mask, () => subwayPlatform(mask));
        register(tiles.at(-1));
    }
    claim(
        "sub_station sub_station_roof",
        () => {
            base(pave);
            roof(4, 5, 24, 21, "steel");
            panel(11, 13, 10, 10, slate, silver, deep);
            r(13, 15, 6, 5, teal);
            dash(14, 21, 4, bone);
        },
        rotating,
    );
    claim(
        "small_wooded_trail",
        () => {
            const signs = [];
            grassland();
            for (const [x, y, kind] of [[7, 7, 1], [6, 15, 3], [7, 24, 2],
                [24, 7, 3], [24, 16, 0], [25, 25, 4]]) {
                signs.push({ x, y, draw: (a, b) => drawCrown(a, b, 5, kind) });
            }
            routeBand(9, 3, dirt);
            routeBand(9, 2, "#a28d63");
            return uprightFrames(signs);
        },
        { rotates: true, directional: true },
    );

    function campsite() {
        base();
        oval(16, 17, 13, 11, "#6f7656");
        for (const [x, y] of [
            [7, 11],
            [19, 11],
            [8, 22],
            [20, 23],
        ]) {
            panel(x - 2, y - 3, 8, 6, "#678180", "#a6bbac", deep);
            dash(x, y - 2, 4, "#c4bc88");
        }
        oval(16, 17, 4, 2, dirt);
        dash(14, 16, 5, "#afb08b");
    }
    claim("campsite_field_biker campsite_field_biker_destroyed", campsite, rotating);
    const campPines = [
        [7, 14], [20, 7], [32, 10], [55, 7], [56, 27], [14, 26],
        [7, 35], [7, 47], [19, 56], [28, 40], [41, 54], [55, 44], [56, 56],
    ];
    function campground() {
        r(0, 0, 64, 64, meadow);
        line(27, 0, 28, 29, dirt, 5);
        line(28, 29, 33, 63, dirt, 5);
        line(0, 30, 28, 30, dirt, 5);
        line(28, 33, 62, 33, dirt, 5);
        for (const [x, y] of [
            [7, 7],
            [19, 20],
            [9, 39],
            [13, 51],
            [38, 47],
            [48, 56],
        ]) {
            oval(x + 4, y + 2, 6, 5, "#6f7656");
            panel(x, y, 7, 6, "#678180", "#a6bbac", deep);
        }
        roof(46, 7, 14, 13, "clay");
        panel(45, 19, 14, 4, dirt, chalk, deep);
    }
    for (const [id, x, y] of [
        ["1a", 0, 0],
        ["1b", 32, 0],
        ["2a", 0, 32],
        ["2b", 32, 32],
    ]) {
        const keys = [`campground_${id}`, `campground_${id}_npc`];
        if (id === "1b") keys.push("campground_roof", "campground_roof_npc");
        claim(
            keys,
            () => {
                at(-x, -y, campground);
                return pineFrames(...campPines.map(([a, b]) => [a - x, b - y]));
            },
            { rotates: true, directional: true },
        );
    }
    claim(
        "cground_4 cground_4_1 cground_5 cground_5_1",
        () => {
            base("#304e45");
            routeBand(9, 3, dirt);
            panel(19, 6, 8, 6, "#678180", "#a6bbac", deep);
            panel(5, 21, 8, 6, "#867760", "#c5b084", deep);
            return pineFrames([7, 8], [7, 16], [24, 19], [24, 24]);
        },
        { rotates: true, directional: true },
    );
    claim(
        "trailhead",
        () => {
            woods(1);
            routeBand(1, 5, dirt);
            panel(4, 17, 11, 7, pave, chalk, slate);
            panel(18, 7, 10, 7, dirt, "#c5b084", deep);
        },
        rotating,
    );
    claim(
        "trailhead_shack_z0 trailhead_outhouse_z0 trailhead_shack_z1 trailhead_outhouse_z1",
        () => {
            grassland();
            roof(12, 10, 12, 9, "clay");
            return pineFrames([7, 8], [24, 8], [7, 18], [24, 24], [9, 24]);
        },
        { rotates: true, directional: true },
    );
    claim("hunting_blind", () => {
        grassland();
        oval(16, 17, 11, 8, "#536a4c");
        trail("#998564", 16, 21, 18, 26, 22, 29);
        const trees = [[6, 7, 4], [11, 5, 2], [25, 9, 3], [6, 24, 3], [25, 22, 2]];
        return uprightFrames([
            ...trees.map(([x, y, k]) => ({ x, y, draw: (a, b) => drawCrown(a, b, 4, k) })),
            { x: 15, y: 16, draw(x, y) {
                oval(x, y + 7, 8, 2, fir);
                for (const i of [-5, 5]) {
                    r(x + i, y, 2, 8, ink);
                    line(x + i, y + 1, x - i, y + 7, "#af885a");
                }
                tile(x - 6, y - 6, 14, 8, "#946049");
                dash(x - 5, y - 2, 12, "#d99c63");
                r(x - 5, y - 5, 12, 2, ink);
                dash(x - 4, y - 4, 9, "#42535b");
                for (let i = 0; i < 4; i++)
                    dash(x - 7 + i, y - 6 - i, 16 - 2 * i, [ink, "#704537", "#ac6041", "#e49c60"][i]);
                for (let i = 0; i < 4; i++) dash(x + 2, y + 2 * i, 4, "#e8bc79");
            } },
        ]);
    }, { rotates: true, directional: true });
    claim("nest_dermatik nest_dermatik_roof", () => pit("#625041", "#9d8867", true));

    for (const [id, flavor] of [
        ["island_forest", 1],
        ["island_forest_thick", 2],
        ["island_forest_water", 3],
    ]) {
        claim(id, () => woods(flavor));
    }
    claim("island_field", () => base());
    claim("ranch_camp_17", () => pond("open"), { rotates: true, directional: true });
    claim("cove_shoal", () => {
        water();
        oval(16, 15, 13, 9, shallowWater);
        oval(15, 15, 9, 5, "#7f9785");
        dash(11, 15, 10, "#a8b79f");
    });
    claim("kraken_lair", () => {
        water();
        weatheredGround(16, 16, 15, 14, ["#1f4561", "#1c3e56", "#193442"]);
        oval(16, 17, 11, 9, "#193442");
        oval(15, 15, 8, 6, ink);
        for (const [x, y] of [
            [4, 19],
            [18, 7],
            [25, 20],
            [12, 24],
        ])
            dash(x, y, 4, "#77948d");
    });
    function largePond(width, height) {
        const x = width / 2;
        const y = height / 2;
        const radiusX = x - 5;
        const radiusY = y - 5;
        r(0, 0, width, height, meadow);
        oval(x, y, radiusX, radiusY, grassEdge);
        oval(x, y, radiusX - 2, radiusY - 2, shallowWater);
        oval(x, y, radiusX - 5, radiusY - 4, lake);
        for (let row = 10; row < height - 5; row += 7) {
            dash(x - 12, row, 6, teal);
            dash(x + 7, row + 3, 8, "#558b92");
        }
    }
    for (let x = 0; x < 2; x++)
        for (let y = 0; y < 2; y++) {
            claim(`fishing_pond_${x}_${y}`, () => at(-32 * x, -32 * y, largePond, 64, 64), rotating);
        }
    for (const [i, id] of ["PublicPond_1a", "PublicPond_1b"].entries()) {
        claim(id, () => at(-32 * i, 0, largePond, 64, 32), rotating);
    }

    claim(
        "dairy_farm_NW dairy_farm_NE dairy_farm_isherwood_W dairy_farm_isherwood_E",
        () => {
            base("#627454", 22);
            for (let x = 2; x < 32; x += 6) r(x, 28, 1, 4, "#645644");
            dash(0, 29, 32, "#b0986e");
        },
        rotating,
    );
    claim(
        "farm_3 farm_3_frontage farm_3_internal farm_3_roof desolatebarn 2farm_7 2farm_7_frontage 2farm_7_internal",
        () => {
            base();
            r(12, 0, 8, 14, "#917d5b");
            roof(5, 11, 22, 16, "brick");
            dash(6, 18, 19, "#d18c63");
        },
        rotating,
    );
    claim("2farm_8 farm_dairy_twd_1 farm_dairy_twd_9", () => cultivars("crop"), rotating);
    claim("TreeFarm_1b", () => cultivars("trees"), rotating);
    claim(
        "TreeFarm_1a TreeFarm_1a_roof",
        () => {
            cultivars("trees");
            roof(4, 5, 13, 11, "clay");
        },
        rotating,
    );
    claim(
        "orchard_stall orchard_stall_roof",
        () => {
            base();
            panel(7, 10, 18, 14, "#936b50", "#dbaa79", deep);
            for (let x = 9; x < 24; x += 4) r(x, 11, 2, 6, "#d8c298");
        },
        rotating,
    );
    claim(
        "coop_chicken farm_1_coop farm_1_coop_roof",
        () => {
            base();
            panel(6, 12, 20, 15, dirt, chalk, deep);
            roof(9, 6, 14, 13, "clay");
            for (let x = 8; x < 26; x += 5) dash(x, 25, 1, gold);
        },
        rotating,
    );
    claim(
        "farm_1_greenhouse farm_1_greenhouse_roof",
        () => {
            base();
            panel(5, 7, 22, 19, "#426f70", "#a5c6ab", deep);
            for (let x = 8; x < 25; x += 5) r(x, 9, 2, 14, "#79a39b");
            dash(6, 16, 20, "#8ab4a5");
        },
        rotating,
    );
    claim(
        "farm_1_apiary farm_1_apiary_roof",
        () => {
            base();
            for (const x of [8, 18])
                for (const y of [10, 21]) {
                    panel(x, y, 7, 6, "#a48558", "#d4b77e", deep);
                }
        },
        rotating,
    );
}
