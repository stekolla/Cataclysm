// Ground-level treatments approved in the large-site and neighborhood review.
// Paint each composition once at site scale before assigning its oriented terrain slices.
{
    const colors = {
        W: "#fff3d6",
        Y: "#ffcd53",
        B: "#8bd2ed",
        R: "#ff6345",
        C: "#e6a368",
    };
    const walk = "#ac9e80";
    let signs;
    let mask;
    const spritePixels = new Map([...compiled].map(([pixels, name]) => [name, JSON.parse(pixels)]));

    function groundSite(ids, draw, { turns = 0, retain = false } = {}) {
        illustrate(
            ids,
            ({ cells }) => {
                const backgrounds = new Map();
                if (retain) {
                    for (const { x, y, key, raw } of cells) {
                        const entry = unique.get(key);
                        if (!entry || entry.multitile) continue;
                        const turn = entry.rotates
                            ? Math.max(
                                  0,
                                  ["north", "west", "south", "east"].indexOf(raw.slice(key.length + 1)),
                              )
                            : 0;
                        const sprites = Array.isArray(entry.fg) ? entry.fg : [entry.fg];
                        if (sprites.length > 1 && typeof sprites[0] === "string") {
                            const frames = sprites.map((sprite) => spritePixels.get(sprite));
                            if (frames.some((frame) => !frame)) continue;
                            const ground = grid.slice(y, y + 32).map((row) => row.slice(x, x + 32));
                            const north = turnSiteGrid(ground, (4 - turn) % 4);
                            // Preserve the chosen direction of the original art underneath the
                            // rotating composition, including signs and trees already on it.
                            backgrounds.set(
                                key,
                                seq(4).map((facing) => {
                                    const sprite = frames[facing % frames.length];
                                    return turnSiteGrid(north, facing).map((row, j) =>
                                        row.map((pixel, i) => blend(pixel, sprite[j][i])),
                                    );
                                }),
                            );
                            for (let j = y; j < y + 32; j++) grid[j].fill(null, x, x + 32);
                            continue;
                        }
                        const fg = sprites[0];
                        const sprite = spritePixels.get(typeof fg === "object" ? fg.sprite : fg);
                        if (!sprite) continue;
                        const layer = turnSiteGrid(sprite, turn);
                        for (let j = 0; j < 32; j++)
                            for (let i = 0; i < 32; i++)
                                grid[y + j][x + i] = blend(grid[y + j][x + i], layer[j][i]);
                    }
                }
                grid = turnSiteGrid(grid, turns);
                mask = blank(grid[0].length, grid.length, false);
                signs = [];
                draw();
                const undo = (4 - turns) % 4;
                const artWidth = grid[0].length,
                    artHeight = grid.length;
                if (turns) grid = turnSiteGrid(grid, undo);
                return {
                    mask: mask.some((row) => row.includes(true)) ? turnSiteGrid(mask, undo) : undefined,
                    signs: signs.map((s) => turnSiteSign(s, undo, artWidth, artHeight)),
                    backgrounds,
                };
            },
            { redraw: true },
        );
    }

    // Keep each sign in one tile so all four orientations can preserve it upright.
    function sign(x, y, pattern, overrides = {}, backing = ink) {
        const rows = pattern.split("/");
        const radius = Math.ceil(Math.max(rows.length, ...rows.map((row) => row.length)) / 2) + 1;
        const fit = (n) => 32 * Math.floor(n / 32) + Math.min(31 - radius, Math.max(radius, n % 32));
        signs.push({
            x: fit(x),
            y: fit(y),
            rows,
            colors: { ...colors, ...overrides },
            backing,
        });
    }

    function structure(x, y, w, h) {
        for (let a = x; a < x + w; a++)
            for (let b = y; b < y + h; b++) if (mask[b]?.[a] !== undefined) mask[b][a] = true;
    }
    function canopy(x, y, size = 4) {
        signs.push({
            x,
            y,
            radius: size + 1,
            draw: (x, y) => {
                oval(x + 1, y + 1, size, size, fir);
                oval(x, y, size, size - 1, pine);
                oval(x - 1, y - 1, Math.max(1, size - 2), Math.max(1, size - 3), moss);
            },
        });
    }
    function entrance(x, y) {
        frontThreshold(x - 4, y, 8, 2);
    }
    function glass(x, y, w, h) {
        tile(x, y, w, h, "#397089");
        for (let a = x + 2; a < x + w - 2; a += 5) r(a, y + 1, 1, h - 2, deep);
        for (let b = y + 2; b < y + h - 2; b += 5) {
            dash(x + 1, b, w - 2, "#84bfcc");
            dash(x + 1, b + 1, w - 2, deep);
        }
    }
    const bed =
        "WW................../WW................../WW..WWW............./WW.WWWWW.BBBBBBBBBB./WW.WWWWW.BBBBBBBBBBB/WW..WWW..BBBBBBBBBBB/WW.......BBBBBBBBBBB/WWWWWWWWWWWWWWWWWWWW/WWWWWWWWWWWWWWWWWWWW/WW................WW/WW................WW";
    const cap =
        ".......Y......./.....YYYYY...../...YYYYYYYYY.../.YYYYYYYYYYYYY./YYYYYYYYYYYYYYY/..YYYYYYYYYYY.Y/....YYYYYYY...Y/....WW...WW...Y/....WWWWWWW..YY/.....WWWWW.....";
    const cross = "...WWW.../...WWW.../...WWW.../WWWWWWWWW/WWWWWWWWW/WWWWWWWWW/...WWW.../...WWW.../...WWW...";
    const { W, Y, B, R } = colors;

    // Civic buildings and lodging.
    groundSite(
        "city_building/school",
        () => {
            r(28, 43, 11, 53, walk);
            panel(14, 47, 34, 29, ...inks.clay);
            for (const x of [17, 40]) tile(x, 71, 5, 4, slate);
            entrance(33, 78);
            sign(27, 57, cap);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        ["city_building/2fmotel_city", "city_building/motel_city"],
        () => {
            r(12, 44, 6, 20, walk);
            r(0, 44, 13, 8, pave);
            entrance(18, 44);
            sign(17, 19, bed);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        "city_building/town_hall",
        () => {
            signs.push({
                x: 32,
                y: 28,
                radius: 9,
                draw: (x, y) => {
                    oval(x, y, 9, 9, ink);
                    oval(x, y, 7, 7, W);
                    r(x - 1, y - 6, 2, 7, ink);
                    line(x, y, x + 4, y + 2, ink, 2);
                },
            });
            for (const x of [21, 27, 34, 40]) r(x, 50, 3, 6, W);
            entrance(32, 58);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        "city_building/movie_theater",
        () => {
            panel(27, 65, 42, 23, ...inks.plum);
            for (let x = 29; x < 68; x += 4) for (const y of [66, 84]) r(x, y, 2, 2, Y);
            for (const y of [70, 75, 80]) for (const x of [28, 66]) r(x, y, 2, 2, Y);
            for (const x of [34, 42, 50, 58]) tile(x, 71, 6, 10, x % 3 ? B : R);
            const reel =
                "...WWWWW.../.WWW...WWW./.W.W...W.W./WWWWWWWWWWW/W...W.W...W/W...WWW...W/WWWWWWWWWWW/.W.W...W.W./.WWW...WWW./...WWWWW...";
            sign(48, 48, reel);
            entrance(48, 88);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        "city_building/cathedral",
        () => {
            for (const x of [17, 46]) {
                poly(ink, x - 6, 48, x, 34, x + 6, 48);
                poly(slate, x - 4, 47, x, 37, x + 4, 47);
                dash(x - 2, 45, 5, gold);
            }
            entrance(32, 51);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        "city_building/hospital",
        () => {
            tile(36, 86, 24, 6, slate);
            entrance(48, 89);
            r(44, 92, 8, 4, walk);
            structure(9, 25, 78, 50);
            structure(65, 14, 23, 69);
            structure(8, 14, 23, 69);
            structure(34, 10, 28, 79);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        "city_building/homeless_shelter",
        () => {
            sign(
                16,
                37,
                "........YY......../......YYYYYY....../....YYYYYYYYYY..../..YYYY......YYYY../YYYY..........YYYY/................../...WW........WW.../...WW........WW.../..WWWW..BB..WWWW../.WWWWWW.BB.WWWWWW./..WWWW.BBBB.WWWW../..WWWW.BBBB.WWWW../..WWWW......WWWW..",
            );
            entrance(21, 56);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        "city_building/parking_garage",
        () => {
            r(0, 0, 64, 32, pave);
            for (const y of [2, 10, 18]) {
                panel(2, y, 60, 10, ...inks.smoke);
                for (let x = 5; x < 59; x += 7) tile(x, y + 2, 5, 5, deep);
            }
            structure(2, 2, 60, 26);
            r(25, 21, 14, 11, tar);
            sign(
                24,
                14,
                "WWWWWW../WWWWWWW./WW...WWW/WW...WWW/WW...WWW/WWWWWWW./WWWWWW../WW....../WW....../WW......",
                {},
                "#386ab0",
            );
            entrance(32, 25);
        },
        { turns: 2 },
    );

    // Hotels, apartment blocks, offices and large stores.
    groundSite(
        ["city_building/hotel_1", "city_building/hotel_2", "city_building/hotel_3"],
        () => {
            r(0, 0, 96, 64, lawn);
            r(17, 37, 62, 27, pave);
            for (let x of [4, 60]) {
                panel(x, 8, 32, 30, ...inks.sand);
                for (let y of [12, 19, 26, 33])
                    for (let j = 0; j < 5; j++) {
                        tile(x + 2 + j * 6, y, 5, 4, deep);
                        dash(x + 3 + j * 6, y + 1, 3, (j + y) % 3 ? B : W);
                    }
            }
            panel(30, 2, 36, 39, ...inks.clay);
            glass(35, 6, 26, 29);
            for (let x of [32, 62]) r(x, 5, 2, 32, W);
            oval(48, 51, 26, 11, tar);
            oval(48, 51, 17, 6, silver);
            oval(48, 51, 15, 5, pine);
            oval(48, 51, 7, 4, ink);
            oval(48, 51, 6, 3, teal);
            oval(48, 51, 2, 2, W);
            panel(29, 33, 38, 12, ...inks.plum);
            dash(31, 42, 34, gold);
            for (let x of [31, 63]) r(x, 35, 2, 8, W);
            entrance(48, 43);
            for (let x of [8, 87]) for (let y of [45, 57]) canopy(x, y);
            for (let x of [15, 80]) canopy(x, 107);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        ["city_building/apartments_mod", "city_building/apartments_mod_new"],
        () => {
            r(0, 0, 64, 64, lawn);
            r(27, 6, 10, 58, "#aa9f80");
            for (let x of [5, 39]) {
                panel(x, 5, 20, 53, ...inks["denim"]);
                for (let y of [10, 21, 32, 43]) {
                    tile(x + 2, y, 16, 8, deep);
                    for (let j = 0; j < 3; j++) r(x + 3 + 5 * j, y + 1, 4, 4, (j + y) % 4 ? teal : W);
                    dash(x + 2, y + 6, 16, cold);
                }
            }
            panel(20, 21, 24, 20, ...inks["steel"]);
            glass(23, 23, 18, 15);
            panel(24, 37, 16, 9, ...inks["denim"]);
            for (let x of [6, 57]) canopy(x, 58);
            for (let x of [27, 33]) tile(x, 40, 4, 5, teal);
            entrance(32, 46);
            structure(5, 5, 20, 53);
            structure(39, 5, 20, 53);
            structure(20, 21, 24, 20);
            structure(24, 37, 16, 9);
        },
        { turns: 2 },
    );
    groundSite(
        ["city_building/home_improvement_superstore", "city_building/home_improvement_superstore_new"],
        () => {
            r(0, 0, 64, 96, pave);
            stalls(1, 79, 62, 16);
            hall(3, 5, 37, 62, "smoke", "");
            for (let x of [9, 22]) glass(x, 17, 9, 34);
            tile(40, 6, 21, 55, "#62514a");
            for (let y of [9, 21, 33, 45])
                for (let j = 0; j < 3; j++) {
                    tile(43, y + j * 3, 15, 4, "#ab673c");
                    dash(44, y + 1 + j * 3, 12, "#f0bf80");
                }
            for (let x of [4, 24, 44]) {
                panel(x, 55, 17, 15, ...inks.clay);
                tile(x + 1, 65, 15, 10, ink);
                for (let y of [66, 69, 72]) dash(x + 2, y, 13, "#f68b41");
            }
            panel(22, 59, 21, 17, ...inks.sun);
            glass(25, 65, 15, 9);
            sign(
                30,
                58,
                "...WWW...../..WWWWW..WW/.WWWWWWWWWW/WW..CC...WW/....CC...../....CC...../....CC...../....CC...../....CC...../....CC.....",
            );
            front(32, 75);
            structure(3, 5, 37, 62);
            structure(40, 6, 21, 55);
            structure(4, 55, 57, 20);
        },
        { turns: 2 },
    );
    groundSite(
        "city_building/convention_center",
        () => {
            r(0, 0, 160, 96, pave);
            r(4, 52, 152, 44, "#8c948c");
            for (let x of [6, 94]) {
                panel(x, 6, 60, 60, ...inks.smoke);
                for (let a = x + 3; a < x + 57; a += 18) {
                    panel(a, 9, 18, 54, ...inks.steel);
                    r(a + 3, 11, 12, 49, "#769aa9");
                    r(a + 5, 11, 5, 49, "#b2c9ca");
                    for (let y = 14; y < 60; y += 8) dash(a + 2, y, 14, slate);
                }
            }
            panel(62, 2, 36, 72, ...inks.night);
            glass(66, 6, 28, 62);
            for (let j = 0; j < 8; j++) {
                let a = 25 + j * 8,
                    b = 60 + Math.min(j, 7 - j) * 3;
                glass(a, b, 54, 11);
            }
            panel(53, 70, 54, 11, ...inks.night);
            for (let x = 56; x < 105; x += 7) tile(x, 72, 6, 7, B);
            for (let j = 0; j < 4; j++) dash(56 - j * 2, 82 + j * 2, 48 + j * 4, silver);
            for (let x of [9, 121]) garden(x, 85, 30);
            for (let x of [16, 28, 40, 111, 123, 135]) {
                const color = x % 3 === 1 ? Y : x % 3 === 2 ? B : R;
                signs.push({
                    x,
                    y: 73,
                    radius: 6,
                    draw: (x, y) => {
                        r(x, y - 5, 2, 11, ink);
                        r(x, y - 5, 1, 10, W);
                        r(x + 1, y - 5, 6, 7, color);
                    },
                });
            }
            entrance(80, 80);
            structure(6, 6, 60, 60);
            structure(94, 6, 60, 60);
            structure(62, 2, 36, 72);
            structure(25, 60, 110, 20);
        },
        { turns: 2 },
    );
    groundSite(
        ["city_building/office_tower_2", "city_building/office_tower_hiddenlab"],
        () => {
            panel(32, 4, 56, 49, ...inks.night);
            glass(35, 7, 50, 42);
            panel(41, 2, 38, 38, ...inks.steel);
            glass(44, 5, 32, 32);
            for (let x of [46, 72]) r(x, 6, 1, 30, cold);
            panel(48, 44, 26, 13, ...inks.smoke);
            glass(50, 46, 22, 9);
            front(61, 57);
        },
        { turns: 2, retain: true },
    );
    groundSite(
        ["city_building/apartments_con", "city_building/apartments_con_new"],
        () => {
            r(0, 0, 64, 64, lawn);
            r(27, 6, 10, 58, "#aa9f80");
            for (let x of [5, 39]) {
                panel(x, 5, 20, 53, ...inks["stone"]);
                for (let y of [10, 21, 32, 43]) {
                    tile(x + 2, y, 16, 8, deep);
                    for (let j = 0; j < 3; j++) r(x + 3 + 5 * j, y + 1, 4, 4, (j + y) % 4 ? slate : W);
                    dash(x + 2, y + 6, 16, silver);
                }
            }
            panel(20, 21, 24, 20, ...inks["smoke"]);
            for (const y of [24, 30]) for (const x of [23, 33]) tile(x, y, 8, 5, deep);
            panel(24, 37, 16, 9, ...inks["stone"]);
            for (let x of [6, 57]) canopy(x, 58);
            for (let x of [27, 33]) tile(x, 40, 4, 5, teal);
            entrance(32, 46);
            structure(5, 5, 20, 53);
            structure(39, 5, 20, 53);
            structure(20, 21, 24, 20);
            structure(24, 37, 16, 9);
        },
        { turns: 2 },
    );
    groundSite(
        "city_building/megastore",
        () => {
            panel(6, 72, 84, 21, ...inks.denim);
            glass(9, 78, 78, 12);
            for (let x of [10, 59]) for (let j = 0; j < 6; j++) r(x + j * 5, 76, 5, 6, j % 2 ? W : R);
            panel(37, 69, 23, 24, ...inks.red);
            glass(40, 78, 17, 13);
            entrance(48, 92);
            for (let x of [16, 74])
                for (let y of [103, 135]) {
                    tile(x, y, 8, 16, slate);
                    dash(x + 1, y + 1, 6, R);
                    for (let j = 0; j < 4; j++) dash(x + 2, y + 4 + 2 * j, 4, silver);
                }
        },
        { retain: true },
    );
    groundSite("city_building/shopping_plaza", () => {
        r(0, 0, 192, 32, lawn);
        stalls(1, 34, 190, 29);
        for (let j = 0; j < 6; j++) {
            let x = 2 + 32 * j;
            panel(x, 3, 29, 28, ...inks[["clay", "steel", "smoke", "plum", "sand", "stone"][j]]);
            tile(x + 7, 6, 15, 6, deep);
            for (let k = 0; k < 7; k++)
                r(x + 1 + k * 4, 15, 4, 5, k % 2 ? "#beae94" : j % 2 ? "#537985" : "#ad5845");
            for (let a of [x + 2, x + 18]) {
                tile(a, 20, 9, 10, ink);
                for (let b = 0; b < 7; b++) for (let u of [b, 6 - b]) r(a + 1 + b, 21 + u, 1, 2, "#e7aa6c");
            }
            entrance(x + 14, 29);
            for (let k = 0; k < 4; k++) dash(x + rnd(25), 35 + rnd(18), 3, pine);
        }
        for (let x of [2, 38, 94, 150]) dash(x, 57, 13, "#656e68");
        structure(2, 3, 189, 28);
    });

    function front(x, y) {
        r(x - 4, y, 8, grid.length - y, walk);
        entrance(x, y);
    }
    function garden(x, y, w) {
        tile(x, y, w, 6, pine);
        for (let a = x + 2; a < x + w - 2; a += 4) oval(a, y + 2, 2, 1, moss);
    }
    function windows(x, y, count) {
        for (let j = 0; j < count; j++) {
            tile(x + j * 6, y, 5, 5, deep);
            dash(x + j * 6 + 1, y + 1, 3, j % 3 === 1 ? W : teal);
        }
    }
    // Civic blocks with clear approaches and plantings outside the building silhouette.
    groundSite(
        "city_building/urban_32_fire_station",
        () => {
            for (let x of [4, 17, 30, 43]) {
                tile(x, 17, 10, 10, ink);
                for (let y of [18, 20, 22, 24]) dash(x + 1, y, 8, "#dc6340");
                dash(x + 1, 22, 8, W);
            }
            panel(17, 26, 23, 16, ...inks.red);
            sign(
                25,
                39,
                ".......RRR......./.....RRRRRRR...../....RRRYYYRRR..../...RRYYYYYYYRR.../...RRY..W..YRR.../..RRRY..W..YRRR../..RRRY..W..YRRR../..WWRRY...YRRWW../..RRRRRYYYRRRRR../.RRRRRRRRRRRRRRR./RRRRRRRRRRRRRRRRR/WWWWW.......WWWWW",
            );
            entrance(55, 18);
            structure(2, 17, 60, 28);
            structure(3, 44, 43, 16);
            structure(47, 41, 14, 19);
        },
        { retain: true },
    );
    groundSite(
        "city_building/urban_36_projects",
        () => {
            for (let y of [2, 44]) {
                panel(2, y, 59, 17, ...inks.stone);
                for (let b of [y + 3, y + 9]) windows(5, b, 9);
                for (let x of [13, 31, 49]) entrance(x, y + 16);
            }
            panel(36, 18, 23, 26, ...inks.brick);
            for (let j = 0; j < 3; j++) windows(39, 21 + 7 * j, 3);
            tile(35, 29, 3, 7, gold);
            structure(2, 2, 59, 17);
            structure(2, 44, 59, 17);
            structure(34, 18, 25, 26);
            canopy(7, 23, 2);
            canopy(24, 23, 2);
        },
        { retain: true },
    );
    groundSite(
        "city_building/urban_41_library",
        () => {
            tile(23, 23, 18, 14, "#593749");
            sign(
                24,
                28,
                ".WWWW...WWWW./WWWWWW.WWWWWW/WWWWWW.WWWWWW/WWWWWW.WWWWWW/WWWWWW.WWWWWW/WWWWWW.WWWWWW/W....W.W....W/.BBBB...BBBB./.....BBB.....",
            );
            entrance(32, 47);
            structure(7, 9, 50, 18);
            structure(5, 27, 54, 22);
            structure(12, 48, 39, 7);
            canopy(6, 4, 3);
            canopy(57, 4, 3);
            canopy(6, 56, 3);
            canopy(57, 56, 3);
        },
        { retain: true },
    );
    groundSite(
        "city_building/urban_33_hotel",
        () => {
            for (let x of [5, 46]) for (let y = 22; y < 53; y += 7) windows(x, y, 2);
            for (let x = 6; x < 56; x += 6) tile(x, 10, 5, 5, teal);
            panel(17, 48, 30, 11, ...inks.plum);
            dash(19, 55, 26, gold);
            for (let j = 0; j < 3; j++) {
                let x = 25 + j * 7;
                dash(x - 2, 52, 5, gold);
                r(x, 50, 1, 5, gold);
            }
            entrance(32, 58);
            structure(3, 3, 57, 18);
            structure(3, 19, 16, 40);
            structure(44, 19, 16, 40);
            structure(16, 46, 31, 13);
        },
        { retain: true },
    );
    groundSite(
        "city_building/urban_31_police_station",
        () => {
            entrance(31, 30);
            sign(
                24,
                15,
                "YYYYYYYYYYY/YYYYYYYYYYY/YYYYYBYYYYY/YYYBBBBBYYY/YYYYBBBYYYY/YYYYBYBYYYY/.YYYYYYYYY./..YYYYYYY../...YYYYY.../....YYY....",
            );
            structure(1, 2, 61, 27);
            structure(45, 24, 17, 34);
            structure(22, 21, 18, 10);
        },
        { retain: true },
    );
    groundSite(
        "city_building/urban_37_office_tower_beehive",
        () => {
            panel(9, 6, 47, 29, ...inks.steel);
            for (let y = 9; y < 33; y += 5)
                for (let x = 12; x < 53; x += 6) {
                    r(x, y, 5, 4, deep);
                    dash(x, y, 5, B);
                    dash(x, y + 1, 5, teal);
                }
            entrance(31, 41);
            structure(2, 3, 59, 36);
            structure(3, 36, 24, 21);
            structure(23, 35, 17, 7);
            canopy(32, 50, 3);
            canopy(41, 50, 3);
            canopy(50, 50, 3);
            canopy(59, 50, 3);
        },
        { retain: true },
    );
    groundSite(
        "city_building/urban_34_school",
        () => {
            panel(8, 10, 48, 15, ...inks.brick);
            windows(10, 16, 2);
            windows(43, 16, 2);
            sign(24, 18, cap, {}, "#603438");
            entrance(31, 55);
            structure(6, 8, 53, 18);
            structure(3, 24, 19, 30);
            structure(41, 24, 19, 30);
            structure(20, 44, 23, 12);
            canopy(31, 34, 4);
            canopy(5, 3, 2);
            canopy(59, 3, 2);
        },
        { retain: true },
    );
    groundSite(
        "city_building/urban_35_hospital",
        () => {
            entrance(32, 5);
            for (let x of [6, 49]) {
                r(x, 6, 9, 13, ink);
                r(x + 1, 7, 7, 11, W);
                dash(x + 1, 10, 7, teal);
                dash(x + 1, 15, 7, teal);
            }
            sign(25, 25, cross, { W: "#ffffff" }, medicalGreen);
            structure(17, 7, 30, 49);
            structure(4, 24, 54, 25);
            structure(32, 40, 27, 14);
            structure(24, 4, 16, 10);
            canopy(8, 56, 3);
        },
        { retain: true },
    );

    // Research and medical sites use the public approach and exterior silhouette.
    // Their signs and rooftop details stay readable independently of the room layout.
    groundSite("overmap_special/biotechnology_research_campus", () => {
        r(16, 44, 6, 20, walk);
        r(20, 49, 49, 6, walk);
        stalls(65, 49, 25, 14);
        hall(5, 5, 86, 44, "steel", "");
        structure(5, 5, 86, 44);
        for (const x of [8, 37, 66]) {
            glass(x, 10, 22, 12);
            for (const a of [x, x + 12]) panel(a, 29, 9, 8, slate, silver, deep);
        }
        panel(8, 37, 22, 12, ...inks.sea);
        glass(11, 39, 16, 6);
        entrance(19, 47);
        r(69, 46, 15, 4, tar);
        dash(70, 46, 13, silver);
        canopy(9, 56, 3);
        canopy(44, 59, 3);
    });

    groundSite("overmap_special/xedra_anomaly_containment_facility", () => {
        r(12, 45, 10, 19, pave);
        r(22, 52, 25, 8, pave);
        hall(5, 5, 54, 44, "smoke", "");
        structure(5, 5, 54, 44);
        panel(35, 9, 20, 23, ...inks.steel);
        for (const x of [37, 47]) panel(x, 12, 6, 16, slate, silver, deep);
        panel(8, 8, 20, 15, ...inks.smoke);
        for (const x of [12, 21]) r(x, 11, 3, 10, deep);
        panel(10, 37, 15, 12, ...inks.steel);
        for (const x of [8, 25, 50])
            for (let i = 0; i < 6; i += 2) dash(x + i, 44 - i / 2, 2, amber);
        entrance(17, 47);
    });

    groundSite("city_building/afs_augmentation_clinic_1", () => {
        r(4, 0, 4, 52, walk);
        r(5, 3, 55, 6, walk);
        r(27, 0, 7, 15, walk);
        r(5, 50, 45, 7, pave);
        stalls(21, 49, 26, 13);
        hall(13, 18, 43, 21, "sea", "");
        hall(13, 33, 25, 15, "sea", "");
        hall(19, 11, 22, 23, "sea", "");
        structure(13, 18, 43, 21);
        structure(13, 33, 25, 15);
        structure(19, 11, 22, 23);
        glass(15, 20, 7, 14);
        glass(45, 21, 8, 14);
        glass(16, 38, 17, 6);
        entrance(30, 11);
        sign(27, 25, cross, { W: "#ffffff" }, medicalGreen);
        canopy(59, 13, 3);
        canopy(9, 55, 3);
    });

    groundSite(["overmap_special/garage_gas", "city_building/garage_gas_city"], () => {
        r(2, 0, 77, 25, pave);
        r(2, 0, 77, 7, tar);
        r(8, 8, 20, 12, walk);
        for (const y of [9, 16]) {
            tile(12, y, 5, 5, rust);
            dash(13, y + 1, 3, bone);
        }
        hall(29, 10, 20, 20, "sand", "");
        hall(48, 10, 30, 20, "smoke", "");
        structure(29, 10, 49, 20);
        r(20, 19, 13, 4, walk);
        r(31, 17, 1, 8, ink);
        r(30, 18, 1, 6, gold);
        for (const x of [51, 65]) {
            r(x, 0, 9, 13, tar);
            tile(x, 10, 9, 6, slate);
            dash(x + 1, 12, 7, chalk);
            dash(x + 1, 14, 7, chalk);
        }
        glass(35, 13, 9, 12);
        canopy(86, 12, 4);
        canopy(87, 24, 3);
    });

    groundSite("overmap_special/Rural Gas Station", () => {
        r(0, 0, 32, 13, pave);
        for (const x of [8, 22]) {
            tile(x - 1, 5, 4, 5, rust);
            dash(x, 6, 2, bone);
        }
        r(14, 10, 4, 8, walk);
        hall(2, 16, 28, 14, "clay", "");
        structure(2, 16, 28, 14);
        entrance(16, 16);
        sign(16, 24, "WWWWW../W...W../W...W.W/WWWWW.W/WWWWW.W/WWWWW.W/WWWWWW./WWWWW..");
    });

    // Dense blocks keep individual shop signs over the shared sidewalk.
    const patterns = {
        food: "S.S.S.....SS/S.S.S....SSS/S.S.S....SSS/SSSSS....SSS/.SSS.....SSS/..S......SSS/..C.......CC/..C.......CC/..C.......CC/..C.......CC",
        coffee: "...S.S..../..S.S...../...S.S..../........../CCCCCCCWW./WWWWWWW.WW/WWWWWWW.WW/.WWWWWWWW./..WWWW..../WWWWWWWW..",
        washing:
            "WWWWWWWWWW/W.W..W...W/WWWWWWWWWW/W........W/W..BBBB..W/W.B....B.W/W.B..BBB.W/W..BBBB..W/W........W/WWWWWWWWWW",
        note: ".......YYYY/....YYYYYYY/....YY...YY/....YY...YY/....YY...YY/....YY.BBBB/..BBBB.BBBB/.BBBBB...../.BBBB......",
        film: "...WWWWW.../.WWW...WWW./.W.W...W.W./WWWWWWWWWWW/W...W.W...W/W...WWW...W/WWWWWWWWWWW/.W.W...W.W./.WWW...WWW./...WWWWW...",
        bank: ".....Y...../...YYYYY.../.YYYYYYYYY./YYYYYYYYYYY/.........../.W..WWW..W./.W..WWW..W./.W..WWW..W./.W..WWW..W./WWWWWWWWWWW",
        pole: "..WWWWW../..RRRWW../..RRWWB../..RWWBB../..WWBBB../..RRRWW../..RRWWB../..RWWBB../..WWBBB../..WWWWW..",
        ring: "..BBBBBB../.B.B..B.B./BBBBBBBBBB/.B.B..B.B./..B.BB.B../...BBBB.../....BB....",
        shoe: "WWWW......./WWWWW....../WW.WWW...../WW..WWW..../WWWWWWWWWW./WWWWWWWWWWW/.........../RRRRRRRRRRR",
        bar: "WWWWWWWWWWW/.WW.....WW./..RRRRRRR../...RRRRR.../....RRR..../.....W...../.....W...../.....W...../...WWWWW...",
        tool: "...WWW...../..WWWWW..WW/.WWWWWWWWWW/WW..CC...WW/....CC...../....CC...../....CC...../....CC...../....CC...../....CC.....",
    };
    const blocks = [
        [
            [1, 4, 26, 22, "sea", "food"],
            [31, 1, 32, 26, "brick", "apt"],
        ],
        [
            [1, 1, 22, 26, "steel", "office"],
            [25, 4, 38, 23, "plum", "film"],
        ],
        [
            [1, 2, 21, 25, "denim", "washing"],
            [24, 8, 16, 12, "stone", "patio"],
            [42, 4, 21, 23, "clay", "coffee"],
        ],
        [
            [1, 3, 39, 23, "stone", "bank"],
            [43, 5, 20, 20, "forest", "house"],
        ],
        [
            [1, 2, 19, 25, "grape", "ring"],
            [22, 7, 16, 20, "steel", "steps"],
            [40, 3, 23, 24, "denim", "shoe"],
        ],
        [
            [1, 5, 18, 21, "red", "pole"],
            [22, 4, 18, 22, "sand", "apt"],
            [42, 4, 21, 22, "denim", "apt"],
        ],
        [
            [1, 2, 39, 25, "grape", "note"],
            [42, 6, 21, 20, "clay", "house"],
        ],
        [
            [1, 3, 19, 24, "plum", "bar"],
            [22, 5, 20, 22, "smoke", "tool"],
            [45, 2, 18, 23, "brick", "house"],
        ],
    ];
    const mixedUse = [
        "urban_25_dense_diner_apt",
        "urban_23_dense_office_theater",
        "urban_28_dense_cafe_laundry",
        "urban_24_dense_bank_house",
        "urban_30_dense_subway",
        "urban_27_dense_barber_apt",
        "urban_26_dense_club",
        "urban_38_bar_hardware_house",
    ];
    for (const [index, id] of mixedUse.entries())
        groundSite("city_building/" + id, () => {
            r(0, 0, 64, 32, pave);
            r(0, 26, 64, 6, "#939c91");
            dash(0, 31, 64, silver);
            for (const [x, y, w, h, p, t] of blocks[index]) {
                const m = x + Math.floor(w / 2),
                    b = y + h;
                r(m - 2, b, 4, 32 - b, "#b4a886");
                if (t === "house") {
                    panel(x, y, w, h, ...inks[p]);
                    r(x + 1, y + Math.floor(h / 2), w - 2, Math.floor(h / 2) - 1, inks[p][2]);
                    dash(x + 2, y + Math.floor(h / 2), w - 4, inks[p][1]);
                    tile(x + 3, y + 3, 4, 5, deep);
                    dash(x + 4, y + 4, 2, silver);
                } else panel(x, y, w, h, ...inks[p]);
                if (t === "office" || t === "apt") {
                    for (let j = y + 3; j < b - 5; j += 6) {
                        tile(x + 2, j, w - 4, 6, deep);
                        for (let a = x + 3; a < x + w - 5; a += 5)
                            r(a, j + 1, 4, 3, t === "office" ? B : (a + j) % 3 ? teal : W);
                        if (t === "apt") dash(x + 3, j + 4, w - 6, silver);
                    }
                    tile(m - 4, b - 5, 8, 5, slate);
                } else if (t === "steps") {
                    tile(x + 2, y + 3, w - 4, h - 4, deep);
                    for (let j = 0; j < 6; j++) dash(x + 3, y + 5 + j * 2, 5 + j, silver);
                    for (let a of [x + 1, x + w - 3]) r(a, y + 4, 2, h - 5, teal);
                } else if (t === "patio") {
                    for (let a of [x + 4, x + 11]) {
                        oval(a, y + 6, 3, 3, ink);
                        oval(a, y + 6, 2, 2, "#c99a6c");
                    }
                    for (let a of [x + 3, x + 11]) {
                        r(a, 22, 3, 3, deep);
                        dash(a, 22, 3, W);
                    }
                    continue;
                } else if (t !== "house") {
                    tile(x + 2, b - 6, w - 4, 5, deep);
                    for (let a = x + 3; a < x + w - 4; a += 5) dash(a, b - 5, 3, teal);
                    if (t === "bank") {
                        for (let a = x + 3; a < x + w - 3; a += 6) r(a, b - 9, 3, 8, W);
                    } else if (["film", "note", "bar"].includes(t)) {
                        for (let a = x + 3; a < x + w - 2; a += 4) {
                            r(a, b - 6, 2, 2, Y);
                            r(a, y + 2, 2, 2, t === "film" ? R : B);
                        }
                        for (let a of [x + 1, x + w - 3])
                            r(a, y + 5, 2, h - 12, t === "film" ? Y : "#fc8ace");
                    } else
                        for (let a = 0; a < Math.floor((w - 2) / 3); a++)
                            r(x + 1 + a * 3, b - 8, 3, 3, a % 2 ? W : t === "tool" ? "#ee8749" : inks[p][0]);
                    const pattern = patterns[t];
                    const signHeight = pattern.split("/").length;
                    sign(m, b - 9 - Math.ceil(signHeight / 2), pattern, { S: W });
                }
                structure(x, y, w, h);
                tile(m - 4, b - 2, 8, 3, gold);
            }
        });

    // Residential lots preserve the house, garage and access path as a composition.
    function homeBlock(x, y, w, h, palette, flat = false) {
        if (flat) panel(x, y, w, h, ...inks[palette]);
        else roof(x, y, w, h, palette);
        structure(x, y, w, h);
    }
    function homeEntry(x, y) {
        r(x - 2, y, 4, 32 - y, walk);
        entrance(x, y);
    }
    function drive(x, y, w) {
        r(x, y, w, 32 - y, pave);
        dash(x, y, w, silver);
    }
    function garage(x, y, w) {
        tile(x, y, w, 6, ink);
        for (const a of [1, 3]) dash(x + 1, y + a, w - 2, cold);
    }
    groundSite(
        "city_building/urban_20_duplex",
        () => {
            for (let a of [0, 1]) {
                let x = 13 + 19 * a;

                homeBlock(x, 4, 19, 19, a ? "clay" : "brick");
                homeBlock(x + 3, 15, 13, 9, a ? "clay" : "brick");
                homeEntry(x + 9, 24);
                drive(a ? 53 : 2, 13, 9);
            }
            canopy(6, 6);
            canopy(57, 6);
            canopy(32, 27, 2);
        },
        { turns: 2 },
    );
    groundSite(
        "city_building/urban_10_house_brick_pool",
        () => {
            tile(20, 1, 24, 11, "#aca790");
            tile(22, 2, 20, 9, "#4298aa");
            dash(24, 4, 16, B);
            dash(27, 8, 7, teal);

            homeBlock(9, 13, 46, 13, "brick");
            for (let x of [9, 42]) homeBlock(x, 9, 13, 16, "brick");
            homeEntry(32, 26);
            canopy(5, 5);
            canopy(58, 5);
            canopy(59, 25);
        },
        { turns: 2 },
    );
    groundSite("city_building/urban_29_dense_row", () => {
        r(0, 0, 64, 32, pave);
        r(0, 26, 64, 6, "#939c91");
        for (let a = 0; a < 4; a++) {
            const x = a * 15 + 2,
                y = a === 1 || a === 2 ? 5 : 3;

            homeBlock(x, y, 15, 25 - y, ["brick", "stone", "denim", "pine"][a]);
            tile(x + 3, 18, 9, 5, ink);
            for (let j of [4, 9]) r(x + j, 19, 2, 3, cold);
            homeEntry(x + 7, 25);
        }
    });
    groundSite(
        "city_building/urban_9_house_garage_loft",
        () => {
            drive(44, 13, 15);

            homeBlock(41, 3, 20, 14, "steel");
            garage(44, 12, 14);

            homeBlock(4, 7, 25, 14, "sand");
            homeBlock(4, 14, 12, 12, "sand");
            homeEntry(22, 21);
            r(24, 23, 20, 3, walk);
            canopy(34, 7);
            canopy(34, 17, 2);
        },
        { turns: 2 },
    );
    groundSite(
        "city_building/urban_18_victorian",
        () => {
            for (let y of [1, 28])
                for (let x = 1; x < 63; x += 4) if (y === 1 || Math.abs(x - 32) > 5) dash(x, y, 3, "#9c7860");

            homeBlock(13, 6, 38, 16, "grape");
            homeBlock(22, 3, 20, 20, "plum");
            homeBlock(24, 17, 16, 8, "grape");
            for (let x of [16, 47]) {
                oval(x, 11, 7, 7, ink);
                oval(x, 11, 6, 6, "#855870");
                oval(x, 11, 4, 4, "#b08290");
                oval(x, 11, 2, 2, deep);
                dash(x - 1, 10, 3, gold);
                for (let y = 5; y <= 17; y++)
                    for (let a = x - 6; a <= x + 6; a++)
                        if ((x - a) ** 2 + (y - 11) ** 2 < 46) structure(a, y, 1, 1);
            }
            for (let x of [20, 24, 39, 43]) r(x, 22, 2, 4, bone);
            homeEntry(32, 25);
            canopy(5, 21);
            canopy(58, 21);
        },
        { turns: 2 },
    );
    groundSite(
        "city_building/urban_7_house_garden",
        () => {
            homeBlock(10, 6, 30, 12, "forest");
            homeBlock(10, 11, 18, 15, "forest");
            homeEntry(21, 26);
            for (let x of [43, 53])
                for (let y of [4, 15]) {
                    tile(x, y, 9, 10, "#8f6045");
                    for (let a of [2, 5])
                        for (let b of [2, 6]) {
                            r(x + a, y + b, 2, 2, "#92c764");
                            dash(x + a, y + b, 1, (x + b) % 3 ? gold : red);
                        }
                }
            r(30, 22, 11, 3, walk);
            r(35, 24, 3, 8, walk);
            canopy(5, 5);
            canopy(5, 24);
        },
        { turns: 2 },
    );
    groundSite("city_building/urban_13_dense_house_apt_house", () => {
        for (let x of [1, 45]) {
            homeBlock(x, 7, 18, 16, x === 1 ? "clay" : "denim");
            homeEntry(x + 9, 23);
        }

        homeBlock(21, 2, 22, 25, "smoke", true);
        for (let y of [5, 12, 19]) {
            tile(23, y, 18, 6, ink);
            for (let x of [25, 30, 35]) r(x, y + 1, 4, 3, teal);
            dash(24, y + 4, 16, silver);
        }
        homeEntry(32, 27);
    });
    groundSite(
        "city_building/urban_16_house_ranch",
        () => {
            drive(9, 12, 15);

            homeBlock(6, 3, 22, 17, "clay");
            homeBlock(20, 9, 37, 14, "sand");
            garage(9, 15, 15);
            homeEntry(36, 23);
            canopy(52, 4, 2);
            canopy(60, 26, 2);
            canopy(4, 25, 2);
        },
        { turns: 2 },
    );

    // Outdoor landmarks use field lines, structures and landscape objects.
    function car(x, y, c) {
        tile(x, y, 6, 10, c);
        dash(x + 1, y + 2, 4, deep);
        dash(x + 1, y + 6, 4, slate);
    }
    function tent(x, y, c) {
        poly(ink, x - 9, y + 5, x, y - 7, x + 6, y - 7, x + 13, y + 5);
        poly(c, x - 7, y + 4, x, y - 5, x + 6, y - 5, x + 11, y + 4);
        poly(ink, x - 5, y + 4, x, y - 3, x + 5, y + 4);
        line(x, y - 5, x + 6, y + 4, W);
    }
    groundSite(
        "city_building/stadium",
        () => {
            entrance(48, 35);
            for (let x of [36, 88])
                for (let y of [56, 120]) {
                    tile(x, y, 6, 6, deep);
                    dash(x + 1, y + 2, 4, silver);
                }
            for (let y of [65, 116]) {
                dash(57, y, 14, Y);
                for (let x of [57, 70]) r(x, y - 2, 1, 5, Y);
            }
            structure(30, 25, 68, 22);
        },
        { retain: true },
    );
    groundSite(
        "overmap_special/miniature railway",
        () => {
            for (let [x, c] of [
                [15, R],
                [26, Y],
                [37, teal],
            ]) {
                tile(x, 17, 11, 8, c);
                dash(x + 2, 18, 7, W);
                for (let a of [x + 2, x + 7]) tile(a, 20, 3, 3, deep);
            }
            tile(15, 13, 5, 6, ink);
            dash(15, 13, 5, silver);
            canopy(17, 36);
            canopy(34, 43);
            entrance(31, 14);
        },
        { retain: true },
    );
    groundSite(
        "city_building/zoo",
        () => {
            for (let [x, y] of [
                [6, 29],
                [54, 29],
                [65, 26],
                [90, 28],
                [12, 64],
                [25, 64],
                [37, 67],
                [80, 59],
            ])
                canopy(x, y);
            entrance(46, 33);
            for (let x of [8, 65]) for (let y of [41, 48]) dash(x + 4, y, 12, "#cda672");
            for (let x of [14, 23, 62, 79]) {
                oval(x, 79, 3, 2, deep);
                r(x + 2, 76, 2, 3, "#c99a6c");
                r(x - 2, 77, 5, 3, "#c99a6c");
            }
            tile(37, 35, 18, 20, "#24433d");
            sign(
                47,
                43,
                "....WW..WW..../...WWW..WWW.../...WWW..WWW.../WW..WW..WW..WW/WWW........WWW/WWW...WW...WWW/.WW..WWWW..WW./....WWWWWW..../...WWWWWWWW.../..WWWWWWWWWW../..WWWWWWWWWW../..WWW....WWW..",
                { W: "#f6ce85" },
                "#24433d",
            );
        },
        { retain: true },
    );
    groundSite(
        "overmap_special/Drive-in Theater",
        () => {
            for (let [x, y, c] of [
                [29, 37, R],
                [45, 37, teal],
                [92, 37, silver],
                [53, 53, Y],
                [77, 53, R],
                [101, 53, teal],
            ])
                car(x, y, c);
            tile(31, 11, 61, 16, ink);
            r(33, 13, 57, 11, W);
            poly("#618b93", 34, 23, 48, 15, 58, 23, 71, 14, 87, 23);
            oval(78, 16, 2, 2, "#e89a52");
            entrance(125, 76);
            structure(31, 11, 61, 16);
        },
        { retain: true },
    );
    groundSite(
        "overmap_special/Luna Park",
        () => {
            tile(62, 30, 6, 5, R);
            tile(70, 34, 6, 5, Y);
            canopy(11, 37);
            canopy(16, 45);
            canopy(79, 54);
            entrance(47, 14);
            structure(21, 25, 28, 26);
        },
        { retain: true },
    );
    groundSite("overmap_special/campground", () => {
        r(0, 0, 64, 64, lawn);
        for (let [x, y] of [
            [6, 7],
            [20, 6],
            [44, 50],
            [11, 32],
            [57, 24],
            [7, 54],
            [55, 53],
        ])
            canopy(x, y);
        r(29, 0, 5, 48, "#a99574");
        r(15, 30, 35, 4, "#a99574");
        roof(40, 4, 20, 12, "clay");
        for (const [x, y, color] of [
            [15, 20, "#f19a52"],
            [46, 40, "#80b7a7"],
            [19, 48, "#c66c54"],
        ]) {
            signs.push({ x, y, radius: 13, draw: (x, y) => tent(x, y, color) });
        }
        oval(32, 30, 6, 5, deep);
        oval(32, 30, 4, 3, "#864634");
        signs.push({
            x: 32,
            y: 30,
            radius: 5,
            draw: (x, y) => {
                poly(R, x - 3, y + 2, x, y - 5, x + 3, y + 2);
                dash(x - 1, y + 1, 3, Y);
            },
        });
        entrance(31, 3);
        structure(40, 4, 20, 12);
    });
    groundSite(
        "city_building/football_field",
        () => {
            r(67, 38, 27, 22, "#477658");
            r(80, 10, 1, 76, cold);
            for (let j of [34, 60]) for (let n = 70; n < 92; n += 3) dash(n, j, 1, silver);
        },
        { retain: true },
    );
}
