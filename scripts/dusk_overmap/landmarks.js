{
    const sites = read("overmap_special").map((r) => r.definition);
    const atlas = new Map();
    const grass = "#425d50",
        tar = "#263544",
        stone = "#526777",
        sand = "#8a8668",
        clay = "#9e5643",
        dark = "#20363a";
    function fill(x, y, w, h, c = grass) {
        r(x, y, w, h, c);
        for (let n = 0; n < (w * h) / 56; n++)
            r(
                x + rnd(w - 4),
                y + rnd(h - 2),
                rnd(3) + 1,
                1 + rnd(2),
                n % 2 ? "#132c3940" : "#bdd39d24",
            );
    }
    function block(x, y, w, h, c = stone) {
        r(x + 2, y + 3, w, h, dark);
        panel(x, y, w, h, c, silver, deep);
        for (let i = 5; i < w - 4; i += 5) r(x + i, y + 3, 1, h - 7, "#112d3b48");
        dash(x + 2, y + h - 5, w - 5, "#112d3b55");
        for (let i = 4; i < w - 4; i += 6) dash(x + i, y + h - 3, 3, teal);
    }
    function vent(x, y) {
        panel(x, y, 7, 7, slate, silver, deep);
        dash(x + 2, y + 3, 3, ink);
    }
    function road(x, y, w, h) {
        r(x, y, w, h, ink);
        r(x + 1, y + 1, w - 2, h - 2, tar);
        for (let i = 4; i < Math.max(w, h) - 4; i += 9)
            if (w > h) dash(x + i, y + (h >> 1), 5, gold);
            else r(x + (w >> 1), y + i, 1, 5, gold);
    }
    function wall(x, y, w, h) {
        r(x, y, w, h, ink);
        r(x + 1, y + 1, w - 2, h - 2, "#98a398");
        for (let i = 4; i < Math.max(w, h); i += 8)
            if (w > h) r(x + i, y, 1, h, deep);
            else dash(x, y + i, w, deep);
    }
    function prison() {
        fill(0, 0, 96, 96);
        r(3, 8, 90, 17, tar);
        road(35, -5, 17, 22);
        for (let x = 6; x < 52; x += 6) r(x, 17, 1, 7, silver);
        block(54, 7, 40, 18, clay);
        vent(58, 10);
        vent(67, 10);
        r(6, 27, 84, 63, "#67766a");
        r(16, 28, 46, 10, grass);
        r(63, 24, 6, 64, sand);
        wall(1, 25, 4, 70);
        wall(91, 25, 4, 70);
        wall(1, 91, 94, 4);
        wall(1, 25, 61, 4);
        wall(71, 25, 24, 4);
        for (const a of [7, 83])
            for (const b of [29, 87]) {
                tile(a - 3, b - 3, 9, 9, slate);
                tile(a - 2, b - 2, 7, 7, silver);
                tile(a, b, 3, 3, ink);
            }
        for (let x of [11, 68]) {
            block(x, 40, 17, 46);
            for (let i = 0; i < 6; i++) {
                r(x + 3, 44 + i * 6, 10, 3, deep);
                dash(x + 4, 44 + i * 6, 8, teal);
            }
        }
        for (let x of [12, 70])
            for (let y = 46; y <= 78; y += 6) for (let k = 0; k < 4; k++) r(x + 2 + 3 * k, y, 1, 4, silver);
        block(34, 39, 27, 48, "#6b7c7c");
        block(31, 49, 33, 13, "#57747b");
        vent(39, 66);
        vent(49, 66);
        vent(44, 41);
        for (let i = 0; i < 5; i++) r(62 + i * 2, 26, 2, 2, i % 2 ? rust : gold);
    }
    function base() {
        fill(32, 32, 256, 352);
        for (let j = 0; j < 13; j++)
            for (let i = 0; i < 10; i++)
                if (!i || !j || i === 9 || j === 12)
                    at(i * 32, j * 32, () => {
                        seed = 33;
                        fill(0, 0, 32, 32, "#526048");
                        if (!j && i === 4) {
                            road(5, -4, 22, 36);
                            r(6, 28, 20, 4, tar);
                            return;
                        }
                        for (let y of [6, 23])
                            for (let x of [6, 23]) {
                                r(x - 2, y, 5, 2, dark);
                                r(x - 1, y - 1, 3, 1, sand);
                            }
                        if (!i || i === 9) r(i ? 4 : 26, 0, 2, 32, deep);
                        if ((!j || j === 12) && i && i !== 9) r(0, j ? 4 : 26, 32, 2, deep);
                        if (!j && [3, 5].includes(i)) {
                            r(0, 0, 32, 32, grass);
                            r(10, 14, 12, 4, deep);
                            dash(11, 15, 10, amber);
                            dash(11, 16, 10, amber);
                        }
                    });
        at(32, 32, () => {
            r(100, 5, 122, 26, tar);
            for (let i = 125; i < 220; i += 8) r(i, 6, 1, 11, chalk);
            wall(1, 37, 95, 5);
            wall(124, 37, 131, 5);
            wall(1, 37, 5, 313);
            wall(250, 37, 5, 313);
            wall(1, 345, 254, 5);
            for (let x of [1, 244])
                for (let y of [36, 181, 339]) panel(x, y, 11, 11, stone, bone, deep);
            r(170, 168, 75, 89, tar);
            for (let x = 181; x < 243; x += 10) for (let y of [196, 228]) r(x, y, 1, 15, silver);
            road(99, -6, 22, 319);
            road(101, 165, 144, 22);
            road(102, 291, 119, 21);
            r(100, 0, 20, 10, tar);
            r(100, 163, 20, 27, tar);
            r(100, 289, 20, 22, tar);
            r(115, 292, 9, 19, tar);
            r(115, 166, 9, 20, tar);
            for (let x of [91, 119]) block(x, 28, 10, 22, sand);
            for (let x = 102; x < 120; x += 4) r(x, 37, 2, 3, gold);
            for (let x of [146, 173, 200]) {
                block(x, 66, 18, 41, sand);
                r(x + 8, 68, 2, 34, lichen);
            }
            for (let y of [100, 126]) block(30, y, 45, 20, sand);
            block(42, 165, 51, 24, sand);
            block(36, 193, 57, 30);
            block(64, 240, 28, 29, stone);
            block(128, 135, 31, 25, "#5d7063");
            block(165, 128, 72, 33, slate);
            for (let x = 170; x < 235; x += 10) r(x, 153, 7, 7, deep);
            block(128, 193, 34, 26, sand);
            vent(135, 198);
            block(129, 225, 34, 55, "#799093");
            medicalSign(146, 251, 15, 9, 3);
            oval(197, 271, 15, 15, ink);
            oval(197, 271, 13, 13, chalk);
            oval(197, 271, 12, 12, slate);
            r(192, 264, 3, 14, bone);
            r(200, 264, 3, 14, bone);
            dash(193, 271, 8, bone);
            for (let y of [265, 281]) {
                oval(231, y, 8, 8, deep);
                oval(230, y - 1, 6, 6, clay);
                dash(225, y - 2, 10, gold);
            }
            for (let a of [-1, 1]) line(76, 275, 76 + 10 * a, 290, silver, 2);
            r(76, 260, 2, 31, ink);
            r(76, 260, 2, 11, amber);
            r(74, 260, 6, 3, red);
        });
    }
    const chalk = silver;
    function radiationMark(x, y) {
        for (let i = 0; i < 3; i++) {
            let a = (i * 2 * Math.PI) / 3;
            for (let n = -0.45; n < 0.46; n += 0.025)
                line(
                    x + Math.cos(a + n) * 6,
                    y + Math.sin(a + n) * 6,
                    x + Math.cos(a + n) * 15,
                    y + Math.sin(a + n) * 15,
                    gold,
                );
        }
        oval(x, y, 3, 3, gold);
    }
    function plant() {
        at(0, 64, () => {
            fill(0, 0, 512, 256);
            for (let y of [32, 48]) {
                r(0, y, 388, 6, dark);
                for (let x = 0; x < 388; x += 5) r(x, y, 2, 6, sand);
                for (let k of [1, 4]) dash(0, y + k, 388, silver);
            }
            road(386, 0, 24, 160);
            road(325, 86, 76, 19);
            r(385, 87, 16, 17, tar);
            r(20, 153, 472, 96, "#737e78");
            block(21, 157, 470, 85, "#546f7c");
            for (let x of [33, 150, 268, 385]) {
                block(x, 179, 94, 49, "#657e8b");
                for (let i = 0; i < 4; i++) {
                    let a = x + 6 + 20 * i;
                    panel(a, 186, 15, 28, deep, teal, ink);
                    for (let y = 190; y < 209; y += 4) dash(a + 3, y, 9, slate);
                }
                for (let y of [169, 233]) dash(x, y, 94, amber);
            }
            block(150, 59, 214, 106, "#87948b");
            for (let x of [157, 264]) {
                block(x, 69, 91, 76, slate);
                for (let j = 0; j < 3; j++) r(x + 12 + j * 9, 134, 4, 33, teal);
                for (let [rad, c] of [
                    [32, ink],
                    [30, deep],
                    [27, silver],
                    [25, stone],
                    [21, "#8aa3a1"],
                    [15, "#acc0b4"],
                ])
                    oval(x + 45, 106, rad, rad, c);
                for (let i = 0; i < 8; i++) {
                    let a = (i * Math.PI) / 4;
                    line(
                        x + 45 + Math.cos(a) * 23,
                        106 + Math.sin(a) * 23,
                        x + 45 + Math.cos(a) * 29,
                        106 + Math.sin(a) * 29,
                        gold,
                        2,
                    );
                }
                oval(x + 41, 100, 7, 5, "#cbd8bd");
            }
            for (let rad of [12, 10, 8, 6, 4])
                oval(
                    251,
                    93,
                    rad,
                    rad,
                    rad === 12 ? ink : rad === 10 ? bone : rad === 8 ? rust : rad === 6 ? stone : deep,
                );
        });
        for (let x of [0, 448])
            at(x, 0, () => {
                seed = 8;
                fill(0, 0, 64, 64);
                block(4, 5, 56, 54, "#827b6c");
                for (let y of [10, 48])
                    for (let x = 9; x < 55; x += 6) r(x, y, 4, 3, x % 4 === 1 ? gold : deep);
                fill(0, 320, 64, 64);
                panel(4, 324, 56, 56, tar, teal, ink);
                for (let i of [11, 28, 45]) {
                    r(i, 329, 7, 44, sand);
                    for (let j = 334; j < 373; j += 6) dash(i - 3, j, 13, silver);
                }
            });
        fill(288, 32, 64, 32);
        block(288, 32, 61, 29);
        for (let x = 295; x < 350; x += 8) r(x, 36, 2, 19, silver);
    }
    // A single service deck under the plant. Broad pipe bands and supports
    // suggest industrial scale without mapping individual rooms or access.
    function serviceDeck() {
        fill(0, 0, 512, 256, "#273846");
        for (let y = 0; y < 256; y += 64)
            for (let x = 0; x < 512; x += 64) {
                panel(x + 2, y + 2, 60, 60, "#344955", "#475e69", deep);
                for (let i = 8; i < 60; i += 8) dash(x + 6, y + i, 51, "#2e414e");
                for (const i of [6, 52]) panel(x + i, y + 6, 6, 6, stone, silver, ink);
            }
        for (const x of [48, 208, 304, 464]) {
            r(x - 4, 0, 9, 256, ink);
            r(x - 3, 0, 6, 256, stone);
            r(x - 2, 0, 1, 256, silver);
        }
        for (const y of [32, 128, 224]) {
            for (const dy of [-6, 4]) {
                r(0, y + dy, 512, 8, ink);
                r(0, y + dy + 1, 512, 5, stone);
                dash(0, y + dy + 1, 512, silver);
                for (let x = 16; x < 512; x += 32) panel(x - 2, y + dy, 4, 7, stone, silver, ink);
            }
            for (const x of [48, 208, 304, 464]) {
                panel(x - 10, y - 10, 20, 24, tar, stone, ink);
                oval(x, y + 1, 7, 7, stone);
                oval(x, y + 1, 4, 4, deep);
                dash(x - 4, y + 1, 9, clay);
            }
        }
    }
    for (let [id, w, h, dx, dy, draw, scale, level = 0] of [
        ["Prison", 3, 3, 1, 0, prison, 4],
        ["mil_base", 10, 13, 1, 1, base, 2],
        ["nuclear power plant", 16, 12, 0, 2, plant, 2],
        ["nuclear power plant", 16, 8, 0, 0, serviceDeck, 2, -1],
    ]) {
        grid = blank(w * 32, h * 32);
        seed = 14;
        draw();
        const cells = sites
            .find((s) => s.id === id)
            .overmaps.filter(
                (e) => e.point[2] === level && (level === 0 || e.overmap.startsWith("nuclear_plant_")),
            );
        for (let {
            point: [x, y],
            overmap,
        } of cells) {
            const key = overmap.replace(/_(north|south)$/, "");
            let part = grid
                .slice((y + dy) * 32, (y + dy + 1) * 32)
                .map((row) => row.slice((x + dx) * 32, (x + dx + 1) * 32));
            const original = grid;
            if (overmap.endsWith("_south")) part = part.reverse().map((row) => row.reverse());
            if (part.flat().includes(null)) throw Error(key);
            if (atlas.has(key)) {
                if (atlas.get(key) !== JSON.stringify(part)) throw Error("conflict " + key);
                continue;
            }
            atlas.set(key, JSON.stringify(part));
            // Both two-by-two sarcophagi share one upright symbol across all four slices.
            const hazard = key.startsWith("haz_sar_");
            replaceArt(
                [key],
                () => {
                    grid = part;
                    if (hazard)
                        return uprightFrames([
                            { x: 32 - (x % 2) * 32, y: 30 - (y + dy) * 32, draw: radiationMark },
                        ]);
                },
                { rotates: true, directional: hazard },
            );
            grid = original;
        }
        png(new URL("../" + id.replaceAll(" ", "_") + (level || "") + ".png", out), grid, scale);
    }
}
{
    // The carrier superstructure occupies its own smaller levels. Use one deck
    // on the full hull levels so that water around the bows stays open.
    const layout = read("placements")["overmap_special/aircraft_carrier"];
    function deck(z) {
        for (let y = 0; y < 416; y++) {
            const inset = Math.max(0, Math.round(31 - y * 0.24), Math.round(27 - (415 - y) * 0.33));
            const half = 43 - inset;
            dash(48 - half, y, half * 2, ink);
            dash(50 - half, y, half * 2 - 4, z < 0 ? deep : slate);
            if (y % 8 === 0) dash(51 - half, y, half * 2 - 6, "#314855");
            if (y % 16 < 8) dash(51 - half, y, 2, gold);
            if (y % 16 < 8) dash(43 + half, y, 2, gold);
        }
        if (z < 0) return;
        for (const x of [33, 55]) r(x, 13, 1, 382, silver);
        for (let y = 18; y < 393; y += 13) r(44, y, 2, 6, bone);
        for (let y of [35, 332]) for (let j = 0; j < 5; j++) dash(34, y + 4 * j, 21, chalk);
        for (let y of [147, 236]) panel(12, y, 15, 41, deep, teal, ink);
        panel(62, 146, 20, 104, "#708b93", silver, deep);
        panel(57, 165, 27, 31, tar, blue, ink);
        for (let y of [216, 232]) {
            oval(70, y, 6, 6, deep);
            oval(70, y, 4, 4, silver);
        }
        r(66, 167, 3, 22, amber);
        dash(59, 177, 22, amber);
    }
    for (const [key, [x, y, z]] of layout.positions) {
        if (!key.startsWith("aircraft_carrier_") || z > 2) continue;
        replaceArt(
            [key],
            () => {
                water();
                at(-32 * x, -32 * y, deck, z);
            },
            { rotates: true },
        );
    }
}
{
    // The mansion permutations rotate the same corner, edge, entry and court.
    // Each module has a matching roof ridge on its shared edges.
    for (const role of ["c", "e", "t", "+"]) {
        const keys = ids.filter(
            (k) =>
                k.startsWith("mansion_" + role) &&
                names[k] === "mansion" &&
                !k.endsWith("d") &&
                !k.endsWith("_dn"),
        );
        replaceArt(
            keys,
            () => {
                base(lawn);
                const [face, light, shade] = inks.clay;
                const x = role === "c" ? 5 : 0,
                    y = role === "t" ? 0 : 5;
                if (role === "+") {
                    r(0, 0, 32, 32, face);
                    panel(3, 3, 26, 26, lawn, light, shade);
                    oval(16, 16, 8, 8, deep);
                    oval(16, 16, 6, 6, teal);
                    oval(16, 16, 2, 2, cold);
                    return;
                }
                r(x, y, 32, 32, face);
                if (y) {
                    r(x, y, 32, 2, ink);
                    dash(x + 2, y + 2, 30, light);
                    dash(x + 4, 28, 30, shade);
                }
                if (x) {
                    r(x, y, 2, 32, ink);
                    r(x + 2, y + 2, 1, 25, light);
                    r(28, 9, 1, 23, shade);
                }
                if (role === "t") {
                    r(0, 0, 2, 32, shade);
                    r(28, 0, 1, 32, light);
                }
                if (role === "c") {
                    panel(10, 10, 17, 17, rust, gold, shade);
                    panel(14, 14, 9, 9, slate, teal, ink);
                } else if (role === "e") {
                    r(13, 0, 6, 9, "#938274");
                    panel(8, 5, 16, 11, rust, amber, deep);
                    dash(11, 6, 10, gold);
                } else {
                    for (let j of [5, 19]) panel(9, j, 10, 7, slate, silver, ink);
                }
            },
            { rotates: true },
        );
    }
}
