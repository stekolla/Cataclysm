const read = (f) => JSON.parse(readFileSync(new URL("../" + f + ".json", import.meta.url)));
const names = read("names"),
    terrain = read("ids"),
    ids = Object.keys(names),
    group = (...ns) => ids.filter((i) => ns.includes(names[i]));
const meadow = "#485e50",
    lawn = meadow,
    fir = "#213f3e",
    lake = "#24526b",
    openWater = "#214865",
    tar = "#253543",
    pave = "#465462",
    chalk = "#adb69f";
function base(c = meadow, n = 16) {
    r(0, 0, 32, 32, c);
    for (let i = 0; i < n; i++)
        r(rnd(32), rnd(32), 1 + rnd(4), 1 + rnd(2), i % 2 ? "#142d3730" : "#c0cf8416");
}
function frontThreshold(x, y, span = 6, depth = 1) {
    r(x - 1, y - 1, span + 2, depth + 2, ink);
    r(x, y, span, depth, gold);
}
function tree(x, y, t = 0) {
    oval(x, y + 3, 4, 2, "#152f32");
    r(x, y, 1, 4, "#a07a4c");
    for (let i = 0; i < 3; i++) {
        let w = 4 - i;
        dash(x - w, y - 2 * i, w * 2 + 1, ink);
        r(x - w + 1, y - 2 * i - 2, w * 2 - 1, 2, [fir, "#34594a", "#527e60"][i]);
        dash(x - w + 1, y - 2 * i - 2, w, t ? moss : pine);
    }
    dash(x, y - 7, 1, t ? lichen : pine);
}
function pineFrames(...points) {
    return uprightFrames(points.map(([x, y, type]) => ({ x, y, draw: (a, b) => tree(a, b, type) })));
}
function woods(k, crown = tree) {
    base([meadow, "#304e45", fir, "#284b50"][k]);
    if (k === 3) for (let i = 0; i < 13; i++) dash(rnd(30), rnd(32), 4, "#478283");
    for (let j = 0; j < 3; j++)
        for (let i = 0; i < 3; i++)
            if (k === 2 || rnd(10) < (k === 1 ? 7 : 4))
                crown(i * 10 + 5 + rnd(3) - 1, j * 10 + 7 + rnd(2), rnd(5) === 1);
}
function forestCanopy(dense, upright = true) {
    base(dense ? fir : "#304e45", 24);
    // Scatter different crown sizes around a coarse set of clearings. Keep
    // small shapes on the edges so adjacent tiles read as one forest.
    const crowns = [];
    const count = dense ? 19 : 11;
    for (let attempt = 0; attempt < 80 && crowns.length < count; attempt++) {
        const x = rnd(32),
            y = rnd(32);
        if (crowns.some(([cx, cy]) => (x - cx) ** 2 + (y - cy) ** 2 < 20)) continue;
        crowns.push([x, y, 3 + rnd(4), rnd(5)]);
    }
    crowns.sort((a, b) => a[1] - b[1]);
    for (const crown of crowns) drawCrown(...crown, upright);
}
function drawCrown(x, y, width, kind, upright = true) {
    if (upright && kind < 2 && width >= 5) return tree(x, y, kind);
    const height = width === 6 ? 4 : 3;
    oval(x + 1, y + 2, width, height + 1, "#1c3936");
    oval(x, y, width, height, kind < 3 ? "#456b55" : "#527859");
    oval(x - 1, y - 1, width - 2, height - 1, kind < 3 ? "#678660" : "#789365");
    dash(x - 1, y - 2, width - 2, kind === 4 ? "#99a56d" : "#819666");
}
function variant(keys, n, draw, rotates = false) {
    const fg = seq(n).map((i) => {
        add("pattern" + tiles.length + "_" + i, () => {
            seed = hash(keys[0] + i);
            draw(i);
        });
        return { weight: 1, sprite: tiles.pop().fg };
    });
    tiles.push({ id: keys, fg, rotates });
}
function grassland() {
    base();
    for (let j = 0; j < 3; j++) {
        let x = rnd(27),
            y = rnd(28);
        dash(x, y, 4, pine);
        dash(x + 2, y - 1, 1, moss);
    }
}
variant(["field"], 24, grassland);
variant(group("field").filter((id) => id !== "field"), 4, grassland);
variant(
    group("forest").filter((i) => !i.includes("thick")),
    12,
    () => forestCanopy(false),
);
variant(["forest_thick", "special_forest_thick"], 12, () => forestCanopy(true));
variant(["forest_water"], 2, () => {
    base("#29535b");
    for (let a = 0; a < 14; a++) dash(rnd(30), rnd(32), 4, "#43848a");
    for (let [x, y] of [
        [7, 7],
        [25, 8],
        [15, 19],
        [2, 25],
        [28, 27],
    ]) {
        oval(x, y, 7, 4, fir);
        oval(x, y, 6, 3, pine);
        for (let k of [-3, 0, 2]) {
            r(x + k, y - 4, 1, 5, moss);
            dash(x + k, y - 4, 1, gold);
        }
    }
    tree(8, 11);
    tree(23, 26);
});
function cropRows(x, y, w, h, soil = "#996439") {
    r(x, y, w, h, "#674532");
    for (let a = x; a + 6 < x + w; a += 8) {
        r(a + 1, y, 6, h, soil);
        r(a + 2, y, 4, h, "#614330");
        for (let b = y; b + 2 < y + h; b += 4) {
            dash(a + 1, b, 2, moss);
            dash(a + 4, b, 2, "#8fc359");
            r(a + 3, b + 1, 2, 2, "#679544");
            dash(a + 3, b + 1, 1, "#e3d870");
        }
    }
}
const mutableCropFields = [
    "farmland_straight",
    "farmland_turn",
    "farmland_turn_inside",
    "farmland_U",
];
add(
    group("farm field").filter((id) => !mutableCropFields.includes(id)),
    () => cropRows(0, 0, 32, 32),
    { rotates: true },
);
// The placement rotations describe track and boundary geometry. Keep the rows
// on one axis across a plot, with a spacing that divides the 32-pixel cell.
add(mutableCropFields, () => cropRows(0, 0, 32, 32));
function water() {
    base(openWater, 5);
    for (let i = 0; i < 6; i++) {
        let x = rnd(28),
            y = rnd(32);
        dash(x, y, 5, "#38708a");
        dash(x + 2, y - 1, 2, "#599ba3");
    }
}
add("lake_surface river_center lake_water_cube", water);
add("lake_shore river_shore lake_underwater_shore", () => {
    water();
    for (let i = 0; i < 15; i++) dash(rnd(30), rnd(32), 4, teal);
});
for (let a of ["ne", "nw", "sw", "se"])
    for (let neg of [false, true])
        add("river_" + (neg ? "c_not_" : "") + a, () => {
            water();
            for (let y = 0; y < 32; y++) {
                let w = Math.max(0, (neg ? 9 : 25) - y);
                if (w) r(a[1] === "w" ? 0 : 32 - w, a[0] === "n" ? y : 31 - y, w, 1, meadow);
            }
        });
// Also used by blinking rock notes. Keep the strata quiet in large fields.
add(group("solid rock"), () => {
    base("#242f3b", 26);
    for (const [x, y, w] of [
        [10, 16, 10],
        [19, 18, 5],
        [4, 5, 5],
        [24, 27, 4],
    ]) {
        r(x, y, w, 2, "#192635");
        r(x + 1, y - 2, w - 2, 3, "#344350");
        dash(x + 2, y - 3, w - 4, "#506171");
    }
});
add(group("open air"), () => base("#162736", 2));
add("unknown_terrain", () => base("#101e2a", 0));
add("unknown unknown_overmap_terrain", () => {
    base(deep);
    stamp([" ggg ", "g   g", "   g ", "  g  ", "     ", "  g  "], 14, 13);
});
function routeBand(mask, z, c) {
    r(16 - z, 16 - z, z * 2, z * 2, c);
    if (mask & 1) r(16 - z, 16, z * 2, 16, c);
    if (mask & 8) r(16 - z, 0, z * 2, 16, c);
    if (mask & 2) r(16, 16 - z, 16, z * 2, c);
    if (mask & 4) r(0, 16 - z, 16, z * 2, c);
}

function roadShoulder(mask, width, unpaved) {
    for (let y = 0; y < 32; y++) {
        for (let x = 0; x < 32; x++) {
            const across = Math.abs(x - 15.5);
            const along = Math.abs(y - 15.5);
            const vertical = mask & (y < 16 ? 8 : 1);
            const horizontal = mask & (x < 16 ? 4 : 2);
            let distance = Math.max(across, along);
            if (vertical) distance = Math.min(distance, across);
            if (horizontal) distance = Math.min(distance, along);
            const fringe = distance - width;
            if (fringe < 0 || fringe >= 3) continue;
            const fleck = (x * 17 + y * 23 + x * y) % 11;
            if (fringe < 1 || fleck < (fringe < 2 ? 7 : 3)) {
                r(x, y, 1, 1, fleck < 2 ? "#a79c7180" : unpaved ? "#a487548f" : "#9c9b784d");
            }
        }
    }
}

// Match road_profile's unmarked local, dashed collector and solid arterial.
// Each stripe follows the connected shape through bends and stops at the curb.
function roadSurface(mask, kind) {
    const unpaved = kind === "dirt_road";
    const halfWidth =
        unpaved || kind === "om_rural_road_small" ? 6 : kind === "om_rural_road_major" ? 12 : 9;
    roadShoulder(mask, halfWidth, unpaved);
    const band = (width, color) => routeBand(mask, width, color);
    if (unpaved) {
        band(6, "#392f29");
        band(5, "#96633e");
        band(4, "#ddb172");
        band(2, "#b38152");
    } else if (kind === "om_rural_road_small") {
        band(6, ink);
        band(5, "#83959b");
        band(4, "#506575");
    } else if (kind === "om_rural_road_major") {
        band(12, ink);
        band(11, "#c9cebb");
        band(9, "#1b2939");
        band(3, gold);
        band(1, "#392e25");
        // Leave the crossing open instead of tracing a box around the junction.
        if ([7, 11, 13, 14, 15].includes(mask)) r(11, 11, 10, 10, "#1b2939");
    } else {
        band(9, ink);
        band(8, chalk);
        band(7, tar);
        // At 8 px the renderer samples just outside the two center pixels.
        // Keep a softer rim on the dash so both sampling phases see it.
        for (const i of [2, 10, 18, 26]) {
            if (mask & (i < 16 ? 8 : 1)) {
                r(14, i, 4, 4, "#b79965");
                r(15, i, 2, 4, "#ebc582");
            }
            if (mask & (i < 16 ? 4 : 2)) {
                r(i, 14, 4, 4, "#b79965");
                r(i, 15, 4, 2, "#ebc582");
            }
        }
    }
}

function route(m, k) {
    const rail = k === "railroad" || k === "subway",
        und = ["sewer", "subway", "ants", "acid_ants"].includes(k);
    if (k === "forest_trail" || k === "om_trail") {
        // All arms meet at the center and at the midpoint of each shared edge.
        if (k === "forest_trail") forestCanopy(false, false);
        for (const [side, dx, dy] of [
            [1, 0, 1],
            [2, 1, 0],
            [4, -1, 0],
            [8, 0, -1],
        ]) {
            if (!(m & side)) continue;
            const curve = k === "om_trail" ? rnd(7) - 3 : 2;
            for (let j = 0; j <= 16; j++) {
                const bend = Math.round(curve * Math.sin((j * Math.PI) / 16));
                const x = 14 + j * dx - dy * bend,
                    y = 14 + j * dy + dx * bend;
                r(x, y, 4, 4, "#b9a77e");
            }
        }
        if (!m) oval(16, 16, 4, 3, "#b9a77e");
        return;
    }
    base(und ? "#242f3b" : meadow);
    if (!rail && !und) return roadSurface(m, k);
    if (k === "ants" || k === "acid_ants") {
        // Packed earth galleries bow between chambers but meet at the
        // midpoint of each edge, independent of the subtile rotation.
        const acid = k === "acid_ants";
        for (const [width, color] of [[5, ink], [4, acid ? "#69753a" : "#91643d"],
            [3, acid ? "#424d30" : "#4c392f"]]) {
            oval(16, 16, width, width, color);
            for (const [bit, dx, dy] of [[1, 0, 1], [2, 1, 0], [4, -1, 0], [8, 0, -1]]) {
                if (!(m & bit)) continue;
                for (let i = 0; i <= 16; i++) {
                    const bend = Math.round(2 * Math.sin(Math.PI * i / 16));
                    r(16 + i * dx - bend * dy - width, 16 + i * dy + bend * dx - width,
                        width * 2, width * 2, color);
                }
            }
        }
        return;
    }
    const w = rail ? 3 : 2;
    routeBand(m, w + 2, ink);
    routeBand(m, w + 1, rail ? "#655248" : "#60727b");
    routeBand(m, w, k === "sewer" ? "#386b64" : tar);
    if (k === "sewer") {
        for (const [bit, dx, dy] of [[1, 0, 1], [2, 1, 0], [4, -1, 0], [8, 0, -1]]) {
            if (!(m & bit)) continue;
            const x = 16 + dx * 8, y = 16 + dy * 8;
            for (const j of [-5, 3])
                r(x + (dx ? -1 : j), y + (dy ? -1 : j),
                    2, 2, "#9fb3aa");
            line(x, y, x + dx * 3, y + dy * 3, "#86b59d");
        }
        if (!m) tile(11, 11, 10, 10, "#54877c");
    }
    if (rail) {
        for (let a of [1, 2, 4, 8])
            if (m & a)
                for (let i = 0; i < 16; i++) {
                    let p = a === 1 || a === 2 ? 16 + i : 15 - i;
                    if (i % 4 === 1) {
                        if (a === 1 || a === 8) dash(12, p, 8, "#c58a60");
                        else r(p, 12, 1, 8, "#c58a60");
                    }
                    for (let b of [14, 17])
                        r(a === 1 || a === 8 ? b : p, a === 1 || a === 8 ? p : b, 1, 1, silver);
                }
    }
}
const forms = { unconnected: 0, corner: 3, edge: 9, end_piece: 1, t_connection: 7, center: 15 };
for (let k of [
    ...ids.filter((i) => terrain[i].includes("LINEAR")),
    "om_rural_road_small",
    "om_rural_road_major",
]) {
    const additional_tiles = Object.entries(forms).map(([id, m]) => {
        add(k + "_" + id, () => route(m, k));
        return { id, fg: tiles.pop().fg };
    });
    tiles.push({ id: k, fg: additional_tiles[2].fg, multitile: true, rotates: true, additional_tiles });
}
for (const [id, mask, kind] of [
    ["hiway_ns", 9, "om_rural_road_major"],
    ["hiway_ew", 6, "om_rural_road_major"],
    ["road_nesw_manhole 4way_road", 15, "road"],
    ["dirt_road dirt_road_forest", 9, "dirt_road"],
    ["dirt_road_3way dirt_road_3way_forest", 7, "dirt_road"],
    ["dirt_road_turn dirt_road_turn_forest", 5, "dirt_road"],
    ["dirt_road_4way", 15, "dirt_road"],
])
    add(id, () => route(mask, kind), { rotates: true });
for (let k of ["bridge bridge_road", "railroad_bridge", "bridgehead_ground bridgehead_ramp"])
    add(
        k,
        () => {
            route(9, k.startsWith("rail") ? "railroad" : "road");
            for (let x of [0, 7]) {
                r(x ? 25 : 0, 0, 7, 32, lake);
                r(x ? 25 : 6, 0, 1, 32, teal);
            }
        },
        { rotates: true },
    );
add("bridge_under", water);
add(
    group("parking lot"),
    () => {
        base(pave);
        for (let x = 2; x < 32; x += 7) {
            r(x, 1, 1, 9, chalk);
            r(x, 22, 1, 9, chalk);
        }
    },
    { rotates: true },
);
function roof(x, y, w, h, p) {
    let [c, hue, shade] = inks[p];
    r(x + 1, y + 2, w + 1, h + 1, deep);
    r(x, y, w, h, ink);
    r(x + 1, y + 1, w - 2, h - 2, c);
    for (let i = 1; i < h / 2; i++) {
        dash(x + i, y + i, w - 2 * i, hue);
        dash(x + i, y + h - 1 - i, w - 2 * i, shade);
    }
    dash(x + 4, y + Math.floor(h / 2), w - 8, c);
    r(x + 3, y + 3, 3, 4, ink);
    dash(x + 3, y + 3, 3, silver);
}
variant(
    group("house", "house roof"),
    6,
    (i) => {
        base();
        // Keep the yard tone near the structure and break it up at the edges.
        oval(15, 20, 12, 8, "#354e4380");
        oval(5, 26, 4, 2, "#527152a0");
        r(14, 0, 4, 11, "#9a9472");
        r(12, 7, 8, 5, ink);
        dash(13, 8, 6, gold);
        let p = ["brick", "denim", "clay", "stone", "pine", "sand"][i];
        roof(4, 10, 23, 13, p);
        if (i % 2) roof(17, 16, 10, 11, p);
        oval(5, 26, 4, 3, fir);
        oval(4, 25, 3, 2, pine);
        if (i % 3) {
            oval(26, 5, 4, 3, fir);
            oval(25, 4, 3, 2, pine);
        }
    },
    true,
);
add("park", () => {
    base();
    r(14, 0, 4, 32, "#b7a477");
    r(0, 14, 32, 4, "#b7a477");
    return pineFrames([7, 8, 1], [24, 7, 1], [8, 24, 1], [24, 23, 1]);
}, { rotates: true, directional: true });
// Keep healthcare crosses warm white, including when a site uses a red roof palette.
const medicalGreen = "#237353";
function medicalSign(x, y, size, span, stroke) {
    const edge = Math.floor(size / 2);
    const arm = Math.floor(span / 2);
    const bar = Math.floor(stroke / 2);
    panel(x - edge, y - edge, size, size, medicalGreen, "#63ab80", "#17513f");
    r(x - bar, y - arm, stroke, span, bone);
    r(x - arm, y - bar, span, stroke, bone);
}
function badge(x, y, s, c) {
    r(x - 7, y - 7, 15, 15, ink);
    r(x - 6, y - 6, 13, 13, c);
    const patterns = {
        shield: ["   w   ", " wwwww ", " wwwww ", " wwwww ", " wwwww ", "  www  ", "   w   "],
        crate: ["wwwwwww", "w     w", "ww   ww", "w w w w", "w  w  w", "w     w", "wwwwwww"],
        chip: [" w w w ", "wwwwwww", " w   w ", "ww w ww", " w   w ", "wwwwwww", " w w w "],
        gate: ["wwwwwww", "w     w", "w  w  w", "w www w", "w  w  w", "w     w", "w     w"],
        ball: ["  www  ", " ww ww ", "w w w w", "w www w", "w w w w", " ww ww ", "  www  "],
        portal: ["  www  ", " w   w ", "w www w", "w w w w", "w   w w", " www  w", "  w ww "],
        med: ["  www  ", "  www  ", "wwwwwww", "wwwwwww", "wwwwwww", "  www  ", "  www  "],
        food: ["  w w  ", "w w w w", "wwwwwww", " wwwww ", " wwwww ", " w   w ", "       "],
        gas: ["wwwww  ", "w   w w", "wwwww w", "wwwwwww", "wwwww w", "wwwww  ", "wwwww  "],
        home: ["   w   ", "  www  ", " wwwww ", "wwwwwww", " w   w ", " w   w ", " wwwww "],
        tool: ["wwwww  ", "wwwwwww", "  ww   ", "  ww   ", "  ww   ", "  ww   ", "  ww   "],
        meal: ["w w  ww", "w w  ww", "www  ww", " w   ww", " w    w", " w    w", " w    w"],
        book: ["www www", "www www", "www www", "www www", "www www", "   w   ", "       "],
    };
    if (patterns[s]) stamp(patterns[s], x - 3, y - 3);
}
for (let [ns, s, c] of [
    [["pharmacy"], "med", "#317a68"],
    [["grocery store"], "food", "#658244"],
    [["gas station"], "gas", rust],
    [["hardware store", "garage"], "tool", slate],
    [["restaurant", "pizza parlor", "fast food restaurant", "coffee shop"], "meal", "#a9633b"],
    [["library", "bookstore"], "book", "#786088"],
    [["evac shelter"], "home", "#25798a"],
]) {
    let keys = s === "home" ? ids.filter((i) => /^shelter(?!.*under)/.test(i)) : group(...ns);
    add(
        keys,
        () => {
            base(pave);
            panel(3, 7, 26, 21, "#6d8183", silver, slate);
            for (let x = 4; x < 28; x += 4) r(x, 5, 4, 5, x % 8 ? c : bone);
            return uprightFrames([{ x: 16, y: 17, draw: (x, y) => badge(x, y, s, c) }]);
        },
        { rotates: true, directional: true },
    );
}
const hospital = read("city_building").find((x) => x.definition.id === "hospital").definition.overmaps;
const plan = blank(3, 3);
for (let {
    point: [x, y, z],
    overmap,
} of hospital)
    if (!z) {
        const id = overmap.replace(/_north$/, "");
        plan[y][x] = id;
        const trees = y === 2 ? [8, 23, 72, 87].filter((a) => Math.floor(a / 32) === x) : [];
        add(
            [id, id + "_roof"],
            () => {
                base(pave);
                at(-32 * x, -32 * y, () => {
                    for (let a of [4, 71]) for (let b = 5; b < 94; b += 6) dash(a, b, 21, chalk);
                    for (let [a, b, w, h] of [
                        [9, 21, 78, 50],
                        [8, 13, 23, 69],
                        [65, 13, 23, 69],
                        [34, 7, 28, 79],
                    ]) {
                        panel(a, b, w, h, "#78969a", "#d1d9bc", "#3a5966");
                        for (let i = b + 5; i < b + h - 6; i += 7) dash(a + 4, i, w - 9, "#607988");
                    }
                    for (let a of [13, 70])
                        for (let b of [18, 60]) panel(a, b, 12, 12, slate, silver, deep);
                    r(39, 0, 18, 7, tar);
                    r(36, 4, 24, 6, ink);
                    r(37, 5, 22, 4, red);
                    medicalSign(48, 48, 30, 20, 8);
                });
                if (!trees.length) return;
                return pineFrames(...trees.map((a) => [a % 32, 23, 1]));
            },
            { rotates: true, directional: trees.length > 0 },
        );
    }
add(
    "river",
    () => {
        water();
        for (let i = 0; i < 32; i++) {
            let h = 6 + Math.round(Math.sin(i * 0.4));
            r(i, 0, 1, h, meadow);
            r(i, h, 1, 2, "#98ab81");
            r(i, h + 2, 1, 2, "#458392");
        }
    },
    { rotates: true },
);
for (let [id, c] of [
    ["cursor", bone],
    ["mission_cursor", gold],
    ["highlight", red],
])
    add(id, () => {
        for (let x of [0, 31])
            for (let y of [0, 31]) {
                r(x ? 22 : 0, y ? 28 : 0, 10, 4, ink);
                r(x ? 28 : 0, y ? 22 : 0, 4, 10, ink);
                r(x ? 23 : 1, y ? 29 : 1, 8, 2, c);
                r(x ? 29 : 1, y ? 23 : 1, 2, 8, c);
            }
        if (id === "mission_cursor") {
            r(14, 8, 4, 10, gold);
            r(14, 20, 4, 4, gold);
        }
    });
for (let [i, c] of [
    ["player", gold],
    ["npc", blue],
])
    add(i + "_male " + i + "_female", () => {
        oval(16, 15, 10, 10, ink);
        oval(16, 15, 8, 8, c);
        oval(16, 12, 3, 3, ink);
        oval(16, 20, 5, 4, ink);
    });
add("overmap_remembered_vehicle", () => {
    r(6, 10, 20, 13, ink);
    r(8, 12, 16, 8, blue);
    r(11, 13, 10, 3, deep);
    r(10, 20, 3, 2, ink);
    r(19, 20, 3, 2, ink);
});
add("overmap_path", () => {
    oval(16, 16, 5, 5, ink);
    oval(16, 16, 3, 3, gold);
});
for (let [i, dir] of ["n", "ne", "e", "se", "s", "sw", "w", "nw", "up", "down"].entries()) {
    const a = i < 8 ? (i * Math.PI) / 4 : i === 8 ? 0 : Math.PI,
        p = (x, y) => [
            Math.round(16 + x * Math.cos(a) - y * Math.sin(a)),
            Math.round(16 + x * Math.sin(a) + y * Math.cos(a)),
        ];
    add(
        "mission_arrow_" + dir + (i > 7 ? " overmap_path_" + (i === 8 ? "above" : "below") : ""),
        () => {
            for (let n of [2, 0])
                poly(
                    n ? ink : gold,
                    ...p(0, -10 - n),
                    ...p(9 + n, 5 + n),
                    ...p(0, 1 + n),
                    ...p(-9 - n, 5 + n),
                );
            if (i > 7) {
                r(10, i === 8 ? 23 : 7, 12, 3, ink);
                dash(11, i === 8 ? 24 : 8, 10, gold);
            }
        },
    );
}
