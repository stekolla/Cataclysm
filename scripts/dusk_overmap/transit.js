{
    const tarmac = "#52616a",
        stripe = "#edd79a";
    function runway(x, y, length, width, vertical = false) {
        function rect(a, b, w, h, c) {
            if (vertical) r(x + b, y + a, h, w, c);
            else r(x + a, y + b, w, h, c);
        }
        rect(0, 0, length, width, ink);
        rect(1, 1, length - 2, width - 2, tar);
        for (const side of [2, width - 3]) {
            rect(2, side, length - 4, 1, chalk);
            for (let i = 9; i < length - 6; i += 16) rect(i, side, 2, 1, bone);
        }
        for (let i = 16; i < length - 16; i += 8) rect(i, width / 2 - 1, 4, 2, bone);
        for (let j = 5; j < width - 4; j += 3) {
            rect(5, j, 8, 1, cold);
            rect(length - 13, j, 8, 1, cold);
        }
    }
    function tower(x, y) {
        oval(x + 2, y + 3, 9, 9, deep);
        oval(x, y, 9, 9, ink);
        oval(x, y, 7, 7, teal);
        oval(x, y, 5, 5, slate);
        r(x - 1, y - 1, 2, 2, bone);
        r(x - 1, y - 10, 2, 9, ink);
        pip(x - 1, y - 12, red);
        dash(x - 4, y - 3, 9, silver);
    }
    function pad(x, y, size) {
        oval(x + 1, y + 2, size, size, deep);
        oval(x, y, size, size, chalk);
        oval(x, y, size - 2, size - 2, slate);
        for (const u of [-5, 3]) r(x + u, y - 6, 3, 13, bone);
        r(x - 4, y - 1, 9, 3, bone);
        for (const i of [-1, 1])
            for (const j of [-1, 1]) pip(x + i * (size - 2) - 1, y + j * (size - 2) - 1, amber);
    }
    function hangar(x, y, w, h) {
        hall(x, y, w, h, "smoke", "");
        for (let j = 4; j < h - 5; j += 5) dash(x + 2, y + j, w - 5, "#364956");
        r(x + 4, y + h - 6, w - 8, 6, ink);
        for (let i = 6; i < w - 7; i += 4) r(x + i, y + h - 5, 3, 4, teal);
        for (const u of [2, w - 4]) pip(x + u, y + h - 5, gold);
    }
    illustrate("overmap_special/commercial_airport", () => {
        lot(66, 32, 92, 256, tarmac);
        r(127, 97, 129, 126, pave);
        for (const x of [72, 135]) {
            r(x, 46, 17, 229, tar);
            r(x + 8, 48, 1, 225, stripe);
        }
        for (const y of [42, 112, 172, 262]) {
            r(71, y, 81, 10, tar);
            dash(75, y + 5, 73, stripe);
        }
        for (const y of [130, 165]) {
            r(18, y + 23, 58, 10, tar);
            dash(26, y + 28, 55, stripe);
            for (const x of [1, 33]) hangar(x, y, 29, 24);
        }
        runway(89, 33, 254, 37, true);
        for (const y of [8, 296])
            for (let x = 95; x < 124; x += 6) r(x, y, 2, 15, x === 107 ? gold : "#94a790");
        tower(47, 112);
        tank(42, 209, 8);
        tank(56, 202, 6);
        tank(56, 217, 6);
        stalls(224, 98, 31, 29);
        r(239, 128, 10, 51, tar);
        r(206, 150, 40, 10, tar);
        for (const y of [99, 135, 174]) {
            hall(164, y, 55, 13, "sea", "");
            for (let x = 168; x < 201; x += 13) {
                r(x, y + 11, 4, 8, deep);
                r(x, y + 12, 2, 6, chalk);
                r(x - 2, y + 16, 7, 3, slate);
            }
        }
        hall(201, 97, 20, 114, "steel", "e");
        hall(171, 186, 76, 29, "denim", "n");
        for (let x = 177; x < 240; x += 6) r(x, 191, 3, 16, teal);
        r(179, 207, 56, 2, deep);
        for (let y = 116; y < 170; y += 23) dash(223, y + 17, 10, stripe);
        return {
            signs: [{ x: 16, y: 208, radius: 14, draw: (x, y) => pad(x, y, 12) }],
        };
    });
    illustrate("overmap_special/mil_airfield", () => {
        lot(6, 4, 54, 216, tarmac);
        r(43, 7, 44, 207, pave);
        r(47, 13, 11, 192, tar);
        r(52, 16, 1, 186, amber);
        for (const y of [9, 51, 77, 113, 151, 195]) {
            r(22, y, 62, 11, tar);
            dash(27, y + 5, 52, stripe);
        }
        runway(10, 6, 212, 30, true);
        for (const y of [5, 37]) {
            hangar(63, y, 25, 24);
            gable(99, y, 24, 21, "forest");
        }
        r(73, 74, 55, 14, tar);
        for (let x = 80; x < 128; x += 8) dash(x, 81, 4, stripe);
        for (const y of [66, 88]) hall(111, y, 11, 9, "sand", "");
        for (const y of [105, 137, 169]) hangar(95, y, 29, 26);
        tank(71, 202, 7);
        tank(87, 202, 7);
        fence(124, 2, 124, 71);
        fence(124, 92, 124, 220);
        return {
            signs: [
                { x: 78, y: 129, radius: 13, draw: (x, y) => pad(x, y, 11) },
                { x: 77, y: 169, radius: 13, draw: tower },
            ],
        };
    });
    illustrate(
        "overmap_special/o_airport",
        () => {
            runway(0, 36, 352, 24);
            lot(64, 0, 160, 32, pave);
            hangar(98, 2, 27, 25);
            hall(161, 4, 28, 21, "sea", "n");
            stalls(193, 0, 28, 31);
            for (const x of [112, 176]) {
                r(x - 3, 26, 7, 13, tar);
                r(x, 26, 1, 13, stripe);
            }
            return {
                signs: [
                    { x: 79, y: 16, radius: 14, draw: (x, y) => pad(x, y, 12) },
                    { x: 144, y: 17, radius: 13, draw: tower },
                ],
            };
        },
        { modules: ["s_air_runway", "s_air_runway_B"] },
    );
    illustrate(
        "overmap_special/regional_airport",
        () => {
            runway(32, 37, 320, 22);
            for (let x of [64, 96]) {
                r(x + 11, 57, 10, 15, tar);
                hangar(x + 2, 68, 28, 24);
            }
            stalls(98, 1, 59, 28);
            gable(161, 5, 29, 20, "steel");
            tower(304, 16);
            tank(264, 11, 7);
            tank(278, 19, 8);
            for (const x of [175, 271]) {
                r(x - 4, 24, 9, 16, tar);
                r(x, 24, 1, 15, stripe);
            }
        },
        { modules: ["runway_wild", "hangar"] },
    );
    illustrate("city_building/bus_station", () => {
        lot(0, 0, 64, 32, pave);
        hall(1, 2, 15, 27, "sea", "e");
        for (let x = 21; x < 60; x += 10) {
            line(x, 8, x + 4, 24, chalk);
            r(x, 9, 3, 14, deep);
            r(x, 8, 2, 13, silver);
        }
        for (let y of [3, 28]) for (let x = 18; x < 61; x += 7) dash(x, y, 3, gold);
    });
    illustrate(["overmap_special/Railroad Station", "city_building/railroad_city"], ({ h }) => {
        const offset = h === 128 ? 0 : 32;
        at(0, offset, () => {
            lot(0, 0, 96, 128, pave);
            for (let x of [2, 22]) {
                r(x, 0, 9, 128, deep);
                for (let y = 0; y < 128; y += 4) dash(x, y, 9, "#926344");
                for (let u of [1, 6]) r(x + u, 0, 1, 128, silver);
            }
            for (let y = 5; y < 125; y += 13) r(13, y, 6, 9, "#c49553");
            gable(11, 17, 10, 94, "smoke");
            gable(32, 7, 15, 113, "brick");
            hall(39, 32, 22, 64, "clay", "e");
            for (let y = 38; y < 94; y += 9) r(43, y, 12, 4, deep);
            r(65, 0, 31, 128, tar);
            for (let y = 2; y < 128; y += 6) {
                dash(66, y, 8, chalk);
                dash(87, y, 9, chalk);
            }
            r(57, 60, 18, 9, slate);
            dash(59, 61, 14, teal);
        });
        return {
            signs: [
                {
                    x: 47,
                    y: 64 + offset,
                    radius: 7,
                    draw: (x, y) => {
                        oval(x, y, 7, 7, ink);
                        oval(x, y, 5, 5, bone);
                        r(x - 1, y - 4, 2, 5, ink);
                        dash(x, y, 4, ink);
                    },
                },
            ],
        };
    });
    illustrate("overmap_special/Rest_Area", () => {
        stalls(0, 0, 64, 31);
        r(0, 12, 64, 9, tar);
        r(29, 21, 6, 26, chalk);
        gable(10, 43, 44, 16, "clay");
        tile(26, 43, 12, 6, teal);
        return { signs: [8, 17, 46, 55].map((x) => ({ x, y: 40, radius: 7, draw: tree })) };
    });
    // The ship turns independently of the riverbank underneath. Keep a
    // narrow rim of water between the hull and even the shallowest bank.
    function bargeHull() {
        poly("#316e80", 2, 62, 2, 15, 6, 5, 16, 0, 26, 5, 30, 15, 30, 62);
        for (const x of [2, 29]) {
            r(x, 18, 1, 8, "#73b2b6");
            r(x, 29, 1, 3, "#538f90");
            r(x, 46, 1, 5, "#538f90");
        }
        poly(ink, 4, 60, 4, 16, 8, 6, 16, 1, 24, 6, 28, 16, 28, 60);
        poly("#995743", 6, 58, 6, 16, 11, 6, 16, 4, 21, 6, 26, 16, 26, 58);
        for (let y = 15; y < 45; y += 10) for (let x of [8, 17]) panel(x, y, 8, 9, slate, teal, deep);
        hall(7, 46, 18, 10, "linen", "");
        r(15, 6, 2, 7, silver);
        dash(10, 11, 12, deep);
    }
    illustrate("overmap_special/cargoship", () => {
        lot(0, 0, 32, 64, openWater);
        bargeHull();
    });
    for (const [index, key] of ["Cargoshipu_0_0", "Cargoshipu_1_0"].entries()) {
        add("om_hull_" + key, () => at(0, -32 * index, bargeHull), { rotates: true });
        register(tiles.at(-1));
    }
    illustrate("overmap_special/Shipwreck", () => {
        // The exposed hull sits on a muddy shoal. Keep meadow at its perimeter
        // to meet the banks drawn by neighboring river tiles.
        weatheredGround(31, 16, 28, 13, ["#63744f", "#93825d", "#a5936c"]);
        for (const [x, y, w] of [[15, 21, 8], [34, 15, 10], [45, 24, 7], [51, 12, 6]]) {
            oval(x, y, w + 1, 4, "#b29f75");
            oval(x, y, w, 3, "#578785");
            oval(x, y, w - 2, 2, "#346876");
        }
        poly(ink, 3, 16, 12, 6, 35, 8, 31, 15, 36, 22, 12, 23);
        poly("#94543f", 6, 16, 13, 8, 32, 10, 28, 16, 32, 20, 13, 21);
        for (let x = 14; x < 30; x += 5) r(x, 10, 2, 9, deep);
        poly(ink, 38, 8, 59, 13, 56, 28, 36, 23, 42, 17);
        poly("#71554a", 41, 11, 57, 15, 54, 26, 39, 22, 45, 17);
        panel(46, 15, 8, 8, slate, silver, deep);
        for (const [x, y] of [[9, 23], [20, 24], [35, 17], [44, 26]]) dash(x, y, 3, "#85b9ad");
        for (const [x, y] of [[12, 5], [22, 26], [38, 6], [59, 19]]) {
            dash(x - 1, y, 4, "#3b5140");
            r(x, y - 2, 1, 2, moss);
            r(x + 2, y - 1, 1, 1, pine);
        }
    });
    // Only the one cell identified as a crash is visible as such to the player.
    illustrate(
        "overmap_special/airliner_crashed",
        () => {
            at(32, 32, () => {
                lot(0, 0, 32, 32, meadow);
                line(16, 31, 16, 10, "#574933", 5);
                poly(
                    ink,
                    13,
                    3,
                    19,
                    3,
                    19,
                    10,
                    30,
                    19,
                    29,
                    22,
                    18,
                    17,
                    18,
                    25,
                    23,
                    28,
                    9,
                    28,
                    14,
                    24,
                    13,
                    17,
                    2,
                    22,
                    2,
                    18,
                    13,
                    10,
                );
                poly(
                    silver,
                    15,
                    4,
                    17,
                    4,
                    18,
                    12,
                    28,
                    19,
                    17,
                    15,
                    17,
                    23,
                    15,
                    23,
                    14,
                    15,
                    4,
                    20,
                    14,
                    11,
                );
                r(14, 13, 4, 3, deep);
                r(11, 25, 10, 2, rust);
                pip(24, 22, amber);
            });
        },
        { include: (key) => names[key] === "crashed airliner" },
    );
}
