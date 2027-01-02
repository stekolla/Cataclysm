{
    const grass = "#455f50",
        water = "#294e61",
        waterline = "#669293",
        gravel = "#8b866d",
        trailSand = "#b49a70",
        rail = "#a7b6ac",
        vine = "#526f58",
        steelSeat = "#6f8490";

    function routePath(color, thickness, ...points) {
        for (let i = 2; i < points.length; i += 2) {
            const shift = Math.floor(thickness / 2);
            line(
                points[i - 2] - shift,
                points[i - 1] - shift,
                points[i] - shift,
                points[i + 1] - shift,
                color,
                thickness,
            );
        }
    }

    function deciduous(x, y, color = "#55765b") {
        oval(x + 1, y + 3, 6, 5, "#233e3b");
        r(x, y + 4, 2, 3, "#8c674a");
        oval(x, y, 5, 5, "#2e4c43");
        oval(x - 1, y - 2, 4, 4, color);
        oval(x - 2, y - 3, 3, 2, "#83986a");
        dash(x + 1, y + 1, 3, "#486951");
    }

    function trees(...points) {
        for (let i = 0; i < points.length; i += 2) deciduous(points[i], points[i + 1]);
    }

    function grassFence(x, y, width, height, opening = 0) {
        fence(x, y, x + width, y);
        fence(x, y, x, y + height);
        fence(x + width, y, x + width, y + height);
        fence(x, y + height, x + width / 2 - opening, y + height);
        fence(x + width / 2 + opening, y + height, x + width, y + height);
    }

    function dirtRows(x, y, w, h, tone) {
        cropRows(x, y, w, h, tone);
    }
    function vineyard(x, y, w, h) {
        lot(x, y, w, h, "#6c6650");
        for (let i = 5; i < w - 3; i += 8) {
            r(x + i, y + 2, 1, h - 4, trailSand);
            for (let j = 5; j < h - 4; j += 6) {
                oval(x + i, y + j, 3, 2, "#243f3c");
                dash(x + i - 1, y + j - 1, 3, vine);
                dash(x + i, y + j, 2, "#996586");
            }
        }
    }

    function orchard(signs, x, y, w, h) {
        lot(x, y, w, h, "#596549");
        grassFence(x, y, w - 1, h - 1);
        for (let i = 6; i < w - 4; i += 10)
            for (let j = 7; j < h - 7; j += 15)
                signs.push({ x: x + i, y: y + j, radius: 8, draw: fruitTree });
    }

    function trough(x, y, w) {
        panel(x, y, w, 5, water, waterline, "#1b3949");
    }

    function barn(x, y, w, h, palette = "brick") {
        gable(x, y, w, h, palette);
        r(x + w / 2 - 4, y + h - 3, 8, 6, "#192e37");
        r(x + w / 2 - 3, y + h - 2, 6, 3, "#be9170");
        dash(x + w / 2 - 3, y + h + 2, 6, gold);
        // Roof plan for small barns embedded in a larger composition.
        barnMark(Math.floor(x + w / 2), Math.floor(y + h / 2));
    }

    function barnMark(cx, cy) {
        tile(cx - 4, cy - 4, 9, 9, rust);
        line(cx - 3, cy - 3, cx + 3, cy + 3, bone);
        line(cx - 3, cy + 3, cx + 3, cy - 3, bone);
    }

    function farmHome(x, y, facing = "n", palette = "clay") {
        gable(x + 5, y + 7, 20, 17, palette);
        if (facing === "w") {
            r(x, y + 13, 8, 5, trailSand);
            panel(x + 3, y + 11, 6, 8, "#856d54", silver, deep);
        } else {
            r(x + 12, y, 6, 10, trailSand);
            panel(x + 11, y + 5, 8, 6, "#856d54", silver, deep);
        }
        r(x + 20, y + 10, 4, 5, deep);
        dash(x + 20, y + 10, 3, rust);
        trees(x + 28, y + 26);
    }

    function featurePond(x, y, rx, ry) {
        oval(x + 1, y + 2, rx + 3, ry + 2, "#344f42");
        oval(x, y, rx + 1, ry + 1, "#719183");
        oval(x, y, rx, ry, "#345d66");
        oval(x + 2, y - 1, rx - 3, ry - 3, water);
        dash(x - rx / 2, y + 1, rx / 2, "#639c98");
        dash(x + 1, y - 3, rx / 2, "#4a838d");
    }

    function campTent(x, y, color) {
        poly(ink, x - 6, y + 6, x, y - 6, x + 6, y + 6, x, y + 9);
        poly(color, x - 4, y + 5, x, y - 4, x + 4, y + 5, x, y + 7);
        line(x, y - 4, x, y + 4, trailSand);
        poly("#2b3d3d", x - 2, y + 5, x, y + 1, x + 3, y + 5, x, y + 7);
    }

    illustrate("overmap_special/bandit_camp", () => {
        routePath(trailSand, 7, 64, 43, 34, 43, 34, 63);
        lot(5, 7, 54, 52, "#746251");
        r(4, 6, 56, 4, ink);
        r(6, 7, 53, 2, "#a48663");
        for (const x of [6, 58]) {
            r(x, 8, 3, 49, ink);
            r(x + 1, 8, 1, 49, "#a48663");
            for (let y = 12; y < 56; y += 5) r(x - 1, y, 5, 2, "#5b463d");
        }
        for (const [x, w] of [
            [7, 23],
            [38, 21],
        ]) {
            r(x, 56, w, 4, ink);
            dash(x, 57, w, "#a48663");
        }
        for (const [x, y] of [
            [3, 3],
            [52, 4],
            [4, 51],
            [52, 51],
        ])
            hall(x, y, 8, 9, "sand", "");
        gable(12, 13, 25, 19, "clay");
        gable(43, 35, 11, 15, "sand");
        oval(33, 42, 6, 5, "#4d4a42");
        oval(33, 42, 4, 3, "#271f25");
        r(32, 41, 3, 2, "#e59658");
        return {
            signs: [
                [18, 39],
                [23, 46],
                [16, 49],
            ].map(([x, y]) => ({ x, y, radius: 9, draw: (x, y) => campTent(x, y, "#bb8461") })),
        };
    });

    illustrate("city_building/baseball_field", () => {
        lot(3, 4, 57, 56, "#506c51");
        grassFence(4, 4, 54, 54, 4);
        stalls(3, 5, 22, 14);
        gable(6, 23, 13, 7, "steel");
        oval(38, 27, 17, 16, "#667951");
        poly("#aa8160", 36, 13, 55, 30, 36, 47, 20, 30);
        poly("#536c4f", 36, 20, 48, 30, 36, 40, 26, 30);
        line(36, 13, 10, 41, bone);
        line(36, 13, 61, 39, bone);
        for (const [x, y] of [
            [36, 13],
            [52, 30],
            [36, 45],
            [22, 30],
        ])
            r(x - 1, y - 1, 3, 3, bone);
        r(35, 29, 3, 2, "#c7986d");
        for (let i = 0; i < 3; i++) dash(23, 7 + i * 2, 26, i % 2 ? steelSeat : silver);
    });

    illustrate("city_building/botanical_garden", () => {
        stalls(2, 0, 60, 8);
        lot(3, 9, 58, 20, "#586e53");
        routePath("#d0bb91", 3, 3, 20, 60, 20);
        routePath("#d0bb91", 3, 31, 6, 31, 29);
        for (const x of [16, 46]) {
            oval(x, 19, 10, 8, "#c6b58e");
            oval(x, 19, 8, 6, "#384f45");
            for (const [dx, dy, hue] of [
                [-5, 0, "#b67387"],
                [-2, -3, "#dd9e65"],
                [3, -3, "#92bcc0"],
                [5, 0, "#bb6880"],
                [0, 3, "#bfc66d"],
            ]) {
                oval(x + dx, 19 + dy, 2, 2, hue);
            }
            oval(x, 19, 3, 2, "#76a9a0");
            r(x, 18, 1, 2, bone);
        }
        trees(5, 11, 6, 28, 55, 11, 57, 27);
    });

    function grave(x, y) {
        r(x, y + 1, 4, 4, "#3c504a");
        dash(x, y, 3, "#a4a997");
        r(x + 1, y - 1, 1, 3, "#b8b8aa");
    }

    function graveRows(signs, x, y, w, h) {
        for (let j = y; j < y + h; j += 8) {
            for (let i = x; i < x + w; i += 7) {
                signs.push({ x: i, y: j, radius: 4, draw: grave });
            }
        }
    }

    illustrate(["overmap_special/cemetery", "city_building/cemetery_city"], () => {
        grassFence(3, 3, 57, 26, 4);
        routePath(trailSand, 4, 31, 31, 31, 13, 12, 13);
        routePath(trailSand, 4, 31, 13, 52, 13);
        const signs = [];
        graveRows(signs, 8, 7, 45, 4);
        graveRows(signs, 9, 20, 18, 6);
        graveRows(signs, 37, 20, 15, 6);
        trees(7, 24, 56, 24, 5, 7, 58, 6);
        oval(31, 13, 4, 4, "#858f85");
        r(30, 11, 3, 4, "#d6d2b3");
        return { signs };
    });

    illustrate(["overmap_special/cemetery_religious", "city_building/cemetery_religious_city"], () => {
        grassFence(3, 3, 57, 57, 5);
        routePath("#c4ad86", 5, 32, 64, 32, 16);
        routePath("#c4ad86", 3, 8, 35, 56, 35);
        gable(24, 8, 16, 19, "stone");
        gable(21, 15, 22, 7, "stone");
        const signs = [
            {
                x: 32,
                y: 16,
                radius: 5,
                draw: (x, y) => {
                    r(x - 1, y - 4, 2, 9, bone);
                    dash(x - 4, y - 1, 8, bone);
                },
            },
        ];
        for (const x of [8, 39]) {
            graveRows(signs, x, 14, 16, 17);
            graveRows(signs, x, 43, 17, 15);
        }
        trees(6, 7, 57, 7, 8, 56, 56, 56);
        return { signs };
    });

    illustrate("overmap_special/Drive-in Theater", () => {
        stalls(11, 16, 109, 59);
        lot(20, 19, 92, 49, "#465155");
        for (let y = 34; y < 70; y += 8) {
            dash(23, y, 87, "#bda985");
            for (let x = 27; x < 110; x += 8) r(x, y, 1, 5, "#778b86");
        }
        r(35, 17, 56, 12, "#1c333e");
        r(32, 14, 59, 10, ink);
        r(34, 15, 55, 6, "#d7dcca");
        dash(35, 16, 53, "#e8e5cd");
        for (const x of [35, 85]) r(x, 23, 3, 8, steelSeat);
        hall(60, 77, 18, 12, "clay", "s");
        routePath("#596362", 9, 73, 94, 73, 76, 117, 76, 117, 25);
        gable(122, 54, 15, 18, "sand");
        fence(6, 9, 125, 9);
        fence(6, 9, 6, 90);
        fence(6, 90, 61, 90);
        for (let x = 13; x < 118; x += 12) trees(x, 83);
    });

    function livestockPen(x, y, w, h) {
        lot(x, y, w, h, "#5c6f53");
        grassFence(x, y, w - 1, h - 1, 3);
        trough(x + 4, y + 3, 10);
    }

    function dairyNorth(signs, x, y) {
        routePath(gravel, 7, x + 31, y, x + 31, y + 32);
        // Compact silos above the pen. Each turns around its own center.
        for (const dx of [9, 21]) {
            signs.push({
                x: x + dx,
                y: y + 9,
                draw(a, b) {
                    oval(a, b + 6, 5, 2, deep);
                    tile(a - 4, b - 4, 9, 11, "#96acaa");
                    r(a - 2, b - 3, 1, 9, cold);
                    for (const dy of [-3, 1, 4]) dash(a - 3, b + dy, 7, slate);
                    poly(ink, a - 5, b - 3, a, b - 8, a + 5, b - 3);
                    poly(rust, a - 3, b - 4, a, b - 7, a + 3, b - 4);
                },
            });
        }
        dairyBarn(signs, x + 48, y + 15, -1, "brick");
        livestockPen(x + 3, y + 19, 22, 11);
    }

    function dairyBarn(signs, x, y, side, palette) {
        // The entry faces the drive even when the gable stays upright.
        r(side < 0 ? x - 16 : x + 9, y - 3, 8, 6, gravel);
        tile(x + side * 11 - 1, y - 4, 3, 8, gold);
        signs.push({
            x,
            y,
            draw(a, b) {
                gable(a - 9, b - 9, 19, 19, palette);
                barnMark(a, b);
            },
        });
    }

    function dairySouth(signs, x, y) {
        routePath(gravel, 7, x + 31, y, x + 31, y + 31);
        dairyBarn(signs, x + 15, y + 13, 1, "clay");
        livestockPen(x + 39, y + 5, 21, 22);
        trough(x + 12, y + 26, 12);
    }

    function twoSilos(signs, x, y) {
        signs.push({
            x: x + 11,
            y: y + 7,
            radius: 15,
            draw(a, b) {
                grainSilo(a - 7, b - 12);
                grainSilo(a + 6, b - 8);
            },
        });
    }

    illustrate("overmap_special/Dairy Farm", () => {
        const signs = [];
        dairyNorth(signs, 0, 0);
        dairySouth(signs, 0, 32);
        return { signs };
    });

    function farmstead(x, y) {
        routePath(gravel, 7, x + 46, y, x + 46, y + 34, x + 12, y + 34, x + 12, y + 25);
        barn(x + 4, y + 5, 23, 19);
        farmHome(x + 32, y, "n", "sand");
        dirtRows(x + 64, y + 5, 26, 25, "#aa9463");
        dirtRows(x + 4, y + 41, 40, 47);
        dirtRows(x + 49, y + 39, 43, 50, "#988d5a");
        grassFence(x + 2, y + 38, 91, 53);
        trees(x + 62, y + 33, x + 92, y + 34);
    }

    illustrate("overmap_special/Farm", () => farmstead(0, 0));

    illustrate("overmap_special/Farm_2side", () => {
        const signs = [];
        routePath(trailSand, 8, 44, 64, 44, 27, 21, 27, 21, 19);
        barn(8, 9, 22, 17);
        barn(35, 6, 22, 18, "clay");
        barn(5, 35, 24, 18, "sand");
        livestockPen(34, 34, 26, 24);
        twoSilos(signs, 69, 44);
        dirtRows(68, 6, 53, 28, "#9d8a5d");
        dirtRows(97, 36, 25, 25);
        routePath(trailSand, 7, 44, 96, 44, 132, 27, 132, 27, 157, 106, 157);
        farmHome(32, 96, "n", "sand");
        orchard(signs, 5, 103, 21, 42);
        dirtRows(66, 99, 57, 54, "#a99965");
        dirtRows(5, 165, 57, 52, "#9c885c");
        dirtRows(66, 165, 57, 52, "#a59562");
        for (const [x, y] of [
            [5, 103],
            [66, 99],
            [5, 165],
            [66, 165],
        ]) {
            const width = x === 5 && y === 103 ? 21 : 56;
            grassFence(x - 1, y - 2, width + 2, y === 99 ? 56 : y === 103 ? 44 : 54);
        }
        return { signs };
    });

    function abandonedDrive(x, y, entrance) {
        for (const [dx, dy] of [
            [5, 8],
            [7, 21],
            [25, 24],
            [24, 9],
        ])
            trees(x + dx, y + dy);
        routePath("#746654", 10, x + 16, y, x + 16, y + 32);
        routePath("#a28a66", 6, x + 16, y, x + 16, y + 32);
        if (entrance) {
            for (const dx of [9, 22]) r(x + dx, y + 5, 2, 5, "#a38b70");
        }
    }

    illustrate(
        "overmap_special/farm_abandoned",
        ({ cells }) => {
            const signs = [];
            for (const { key, x, y } of cells) {
                if (key === "forest_aban1") {
                    for (const [dx, dy] of [
                        [7, 7],
                        [16, 10],
                        [24, 7],
                        [7, 19],
                        [20, 23],
                        [24, 17],
                        [11, 24],
                    ])
                        signs.push({ x: x + dx, y: y + dy, radius: 7, draw: (x, y) => tree(x, y, 1) });
                }
                if (key === "dirtroad1_aban1" || key === "dirtroad2_aban1")
                    abandonedDrive(x, y, key === "dirtroad1_aban1");
                if (key === "dirtplaza_aban1") {
                    abandonedDrive(x, y, false);
                    routePath("#a28a66", 6, x + 16, y + 16, x + 31, y + 16);
                }
                if (key === "barn_aban1") {
                    routePath("#a28a66", 6, x, y + 16, x + 19, y + 16);
                    barn(x + 8, y + 5, 19, 18, "stone");
                    poly(ink, x + 12, y + 8, x + 19, y + 17, x + 22, y + 10);
                    for (let j = 0; j < 4; j++) r(x + 9 + 4 * j, y + 26, 2, 1, trailSand);
                }
                if (key === "cabin_aban1") {
                    farmHome(x, y, "n", "stone");
                    poly(ink, x + 12, y + 9, x + 18, y + 13, x + 12, y + 21);
                }
                if (key === "car_corner_aban1") {
                    lot(x + 2, y + 4, 26, 24, "#6e7062");
                    r(x + 8, y + 11, 12, 6, ink);
                    r(x + 9, y + 12, 9, 4, rust);
                    r(x + 12, y + 13, 4, 2, "#778b86");
                    trees(x + 23, y + 23);
                }
            }
            return { signs };
        },
        { modules: ["forest_aban1", "dirtroad2_aban1"] },
    );

    function greenhouse(x, y, w, h) {
        panel(x, y, w, h, "#648d83", "#b5c8a3", "#385b5c");
        for (let i = 4; i < w - 2; i += 5) {
            r(x + i, y + 2, 1, h - 4, silver);
        }
        dash(x + 2, y + h / 2, w - 5, "#b5c8a3");
    }

    function horseFarm(x, y) {
        routePath(
            gravel,
            7,
            x + 75,
            y + 128,
            x + 75,
            y + 89,
            x + 62,
            y + 57,
            x + 72,
            y + 53,
            x + 106,
            y + 26,
        );
        routePath(gravel, 5, x + 73, y + 104, x + 32, y + 103, x + 16, y + 111);
        grassFence(x + 9, y + 11, 70, 32);
        grassFence(x + 82, y + 53, 39, 62);
        livestockPen(x + 6, y + 44, 43, 20);
        livestockPen(x + 39, y + 71, 27, 22);
        barn(x + 99, y + 8, 23, 15, "sand");
        barn(x + 69, y + 39, 19, 20);
        greenhouse(x + 6, y + 76, 21, 16);
        gable(x + 38, y + 68, 13, 9, "sand");
        farmHome(x, y + 96, "n", "red");
        featurePond(x + 20, y + 53, 10, 5);
        trees(x + 10, y + 13, x + 18, y + 33, x + 92, y + 13, x + 121, y + 37);
    }

    illustrate("overmap_special/farm_horse", () => horseFarm(0, 0));

    illustrate("overmap_special/farm_lot_forest", () => {
        const signs = [];
        dirtRows(4, 6, 57, 115);
        grassFence(2, 3, 60, 121);
        lot(26, 56, 39, 9, trailSand);
        twoSilos(signs, 103, 13);
        farmHome(96, 64, "w");
        return { signs };
    });

    illustrate("overmap_special/Farm_stills", () => {
        const signs = [];
        routePath(trailSand, 7, 50, 0, 50, 62, 32, 62, 32, 94);
        routePath(trailSand, 5, 50, 59, 71, 59);
        for (const y of [4, 34, 64]) vineyard(3, y, 25, 29);
        farmHome(32, 0, "n", "red");
        barn(36, 35, 22, 15, "sand");
        tank(42, 54, 4);
        tank(52, 54, 3);
        orchard(signs, 36, 66, 26, 26);
        dirtRows(67, 4, 56, 44, "#a19461");
        dirtRows(67, 52, 56, 40, "#9b895c");
        grassFence(2, 3, 123, 90);
        return { signs };
    });

    illustrate("overmap_special/St_Johns_farm", () => {
        const signs = [];
        grassFence(3, 4, 121, 87);
        orchard(signs, 6, 8, 38, 29);
        orchard(signs, 6, 69, 48, 22);
        routePath(gravel, 8, 68, 96, 77, 70, 67, 59, 53, 58, 49, 32, 50, 17);
        routePath(gravel, 6, 66, 48, 112, 48, 112, 34);
        barn(83, 12, 34, 18, "clay");
        barn(89, 73, 27, 13, "clay");
        farmHome(17, 39, "n", "red");
        twoSilos(signs, 59, 15);
        livestockPen(70, 50, 44, 17);
        trees(120, 69, 120, 81, 119, 39, 54, 77);
        return { signs };
    });

    illustrate("overmap_special/Isherwood Farms", () => {
        const signs = [];
        farmHome(128, 128, "n", "sand");
        horseFarm(16 * 32, 7 * 32);
        farmstead(10 * 32, 18 * 32);
        dairyNorth(signs, 25 * 32, 20 * 32);
        routePath(gravel, 7, 25 * 32 + 31, 21 * 32, 25 * 32 + 31, 22 * 32);
        livestockPen(25 * 32 + 4, 21 * 32 + 4, 20, 22);
        barn(26 * 32 + 6, 21 * 32 + 7, 19, 17, "sand");
        dairySouth(signs, 25 * 32, 22 * 32);
        barn(25 * 32 + 6, 24 * 32 + 7, 21, 18, "clay");
        hall(24 * 32 + 7, 22 * 32 + 8, 17, 16, "stone", "");
        return { signs };
    });

    illustrate("overmap_special/ranch_camp", ({ w, h }) => {
        const signs = [];
        // Leave a gate on the offset driveway, including room for its shoulders.
        fence(3, 3, w - 4, 3);
        fence(3, 3, 3, h - 4);
        fence(w - 4, 3, w - 4, h - 4);
        fence(3, h - 4, 105, h - 4);
        fence(121, h - 4, w - 4, h - 4);
        featurePond(240, 48, 11, 9);
        routePath(gravel, 8, 113, 288, 113, 254, 111, 235, 143, 235);
        routePath(gravel, 6, 111, 235, 80, 235, 79, 208);
        twoSilos(signs, 68, 203);
        barn(67, 229, 24, 17, "brick");
        barn(101, 227, 23, 17, "sand");
        farmHome(128, 224, "w", "clay");
        stalls(100, 260, 25, 20);
        for (const [x, y] of [
            [101, 214],
            [134, 249],
            [125, 273],
            [67, 246],
            [69, 225],
            [83, 258],
        ])
            trees(x, y);
        return { signs };
    });

    illustrate(
        [
            "overmap_special/rural_house",
            "overmap_special/rural_house_turn",
            "overmap_special/rural_house_yard",
        ],
        ({ cells }) => {
            for (const { key, x, y } of cells) {
                if (key === "house_farm") farmHome(x, y, "n", "clay");
                if (key === "yard") {
                    dirtRows(x + 7, y + 5, 19, 20, "#a49461");
                    grassFence(x + 6, y + 4, 21, 23, 3);
                    gable(x + 20, y + 20, 8, 9, "sand");
                    trees(x + 5, y + 23, x + 25, y + 5);
                }
            }
        },
        { modules: ["house_farm", "yard"] },
    );

    illustrate("overmap_special/nature trail", () => {
        // The north entrance forks into a loop. Both branches cross the cell boundary.
        weatheredGround(22, 16, 21, 15, ["#475e4f", "#405b4b", "#385445"]);
        weatheredGround(45, 17, 18, 14, ["#475e4f", "#405b4b", "#385445"]);
        routePath(trailSand, 4, 16, 0, 16, 7, 20, 12, 38, 12, 46, 18);
        routePath(trailSand, 4, 16, 7, 9, 17, 9, 24, 20, 27, 28, 22, 38, 22, 46, 18);
        routePath(trailSand, 3, 46, 18, 52, 8, 57, 9, 59, 15);
        routePath(trailSand, 3, 46, 18, 48, 26, 55, 26);
        const signs = [
            [7, 8], [7, 24], [18, 19], [26, 7], [34, 17], [39, 7],
            [43, 24], [46, 8], [56, 19], [56, 24],
        ].map(([x, y], i) => ({ x, y, radius: 7, draw: (a, b) => tree(a, b, i % 2) }));
        return { signs };
    });

    illustrate("overmap_special/State Park", ({ w, h }) => {
        lot(0, 0, w, h, meadow);
        weatheredGround(29, 32, 29, 31, ["#4c6652", "#4f6953", "#526d57"]);
        for (const [x, y, rx, ry] of [
            [9, 9, 8, 6],
            [21, 24, 8, 7],
            [9, 54, 10, 8],
            [41, 58, 6, 5],
        ]) {
            oval(x, y, rx, ry, "#405e4d");
        }
        // The visitor lot connects to the road on the north side. The trails
        // join across each of the four mapgen cells and circle the pond.
        r(44, 0, 8, 10, pave);
        r(37, 6, 23, 20, pave);
        dash(38, 7, 6, "#92988d");
        dash(52, 7, 7, "#92988d");
        for (const y of [11, 16, 21]) {
            dash(52, y, 7, chalk);
            if (y < 21) dash(38, y, 6, chalk);
        }
        hall(40, 20, 9, 6, "pine", "s");
        routePath(trailSand, 4, 39, 16, 32, 15, 25, 16, 17, 21, 12, 26, 11, 32);
        routePath(trailSand, 4, 11, 32, 13, 40, 10, 45, 16, 53, 32, 50);
        routePath(trailSand, 4, 48, 25, 48, 32, 46, 39, 40, 42, 36, 46, 32, 50);
        routePath(trailSand, 4, 32, 50, 37, 56, 47, 61, 55, 59, 60, 53, 58, 44, 53, 40, 46, 39);
        featurePond(49, 50, 6, 6);
        lot(18, 39, 9, 7, gravel);
        hall(19, 40, 7, 5, "sand", "s");
        routePath(trailSand, 3, 22, 44, 22, 50, 18, 53);
        const signs = [
            [9, 10],
            [21, 24],
            [23, 8],
            [9, 55],
            [22, 56],
            [40, 55],
        ].map(([x, y], i) => ({ x, y, radius: 7, draw: (x, y) => tree(x, y, i % 2) }));
        return { signs };
    });

    illustrate("overmap_special/golf course", ({ w, h }) => {
        lot(0, 0, w, h, meadow);
        weatheredGround(47, 47, 47, 46, ["#4e6751", "#55705a", "#55705a"]);
        const flags = [];
        // Leave space for the upright flag even when its tile turns.
        const fitFlag = (n) => 32 * Math.floor(n / 32) + Math.min(23, Math.max(8, n % 32));
        routePath(
            gravel,
            4,
            113,
            90,
            114,
            83,
            76,
            73,
            38,
            77,
            15,
            64,
            10,
            36,
            25,
            11,
            49,
            7,
            88,
            19,
            101,
            23,
        );
        for (const [x, y, w, h] of [
            [24, 30, 10, 22],
            [48, 33, 9, 25],
            [76, 38, 12, 23],
            [40, 59, 16, 7],
            [85, 78, 11, 9],
        ]) {
            oval(x, y, w + 2, h + 2, "#657e59");
            oval(x, y, w, h, "#7a915f");
            oval(x, y - h / 2, w - 2, 5, "#a3b875");
            oval(x + w - 1, y + 4, 4, 6, "#b39b6e");
            flags.push({ x: fitFlag(x), y: fitFlag(Math.round(y - h / 2)), draw: golfFlag });
        }
        featurePond(13, 18, 6, 7);
        stalls(98, 3, 28, 27);
        r(109, 0, 7, 8, pave);
        hall(99, 35, 24, 25, "clay", "n");
        r(106, 34, 10, 4, ink);
        r(107, 35, 8, 2, gold);
        lot(98, 60, 28, 9, "#978d70");
        const trees = [
            [8, 8],
            [8, 53],
            [19, 78],
            [72, 72],
            [87, 55],
            [87, 86],
            [115, 78],
        ].map(([x, y]) => ({ x, y, radius: 7, draw: deciduous }));
        return { signs: [...trees, ...flags] };
    });

    function golfFlag(x, y) {
        r(x - 1, y - 6, 3, 8, ink);
        r(x, y - 5, 1, 6, bone);
        poly(ink, x + 1, y - 7, x + 7, y - 5, x + 1, y - 2);
        poly("#e48d60", x + 1, y - 6, x + 6, y - 5, x + 1, y - 3);
    }

    function lodge() {
        routePath(gravel, 6, 63, 20, 43, 20, 34, 12);
        gable(8, 8, 34, 17, "clay");
        gable(18, 5, 13, 22, "clay");
        panel(13, 24, 24, 5, "#967959", "#c8a57b", deep);
        r(31, 13, 5, 8, deep);
        dash(31, 13, 5, rust);
        for (let x = 15; x < 33; x += 5) dash(x, 27, 2, amber);
        gable(52, 6, 8, 9, "stone");
        trees(4, 7, 6, 24, 47, 9, 48, 27, 59, 27);
    }

    illustrate(["overmap_special/Hunting Lodge", "overmap_special/Hunting Lodge - Normal"], lodge);

    illustrate("city_building/landscaping_supply_co", () => {
        stalls(0, 1, 63, 10);
        routePath("#7f8a7c", 4, 10, 12, 56, 12);
        hall(5, 14, 22, 15, "forest", "n");
        lot(31, 14, 31, 16, "#726f58");
        grassFence(30, 13, 31, 17, 4);
        for (const [x, y, c] of [
            [37, 19, "#bb9565"],
            [47, 19, "#c5b598"],
            [56, 19, "#948369"],
            [37, 25, "#8e725b"],
            [47, 25, "#9d7460"],
            [56, 25, "#b8ab80"],
        ]) {
            r(x - 3, y - 2, 6, 4, ink);
            r(x - 2, y - 1, 4, 3, c);
            dash(x - 1, y - 1, 2, silver);
        }
    });

    illustrate("overmap_special/Large Campground", () => {
        routePath(
            gravel,
            12,
            112,
            64,
            112,
            141,
            98,
            146,
            80,
            134,
            76,
            113,
            111,
            110,
            143,
            112,
            148,
            131,
            135,
            146,
            110,
            142,
        );
        stalls(101, 67, 22, 21);
        gable(73, 76, 15, 11, "clay");
        gable(133, 86, 12, 10, "sand");
        gable(126, 151, 14, 7, "stone");
        const signs = [
            [78, 101, "#af8a62"],
            [94, 101, "#739480"],
            [87, 126, "#b57455"],
            [130, 102, "#a29965"],
            [139, 121, "#66918d"],
            [117, 127, "#be9066"],
            [112, 152, "#7c947c"],
        ].map(([x, y, color]) => ({ x, y, radius: 9, draw: (x, y) => campTent(x, y, color) }));
        for (const [x, y] of [
            [82, 102],
            [108, 130],
            [134, 106],
            [126, 123],
        ])
            signs.push({
                x,
                y: y + 5,
                radius: 3,
                draw: (x, y) => {
                    oval(x, y, 3, 2, "#1b3333");
                    r(x, y, 1, 1, "#e39c5b");
                },
            });
        trees(
            67,
            69,
            94,
            69,
            136,
            67,
            154,
            75,
            150,
            103,
            152,
            146,
            144,
            155,
            68,
            98,
            68,
            126,
            69,
            143,
            82,
            151,
            97,
            152,
        );
        return { signs };
    });

    function lagoon(x, y, w, h) {
        lot(x, y, w, h, openWater);
        for (let i = 0; i < (w * h) / 110; i++) dash(x + rnd(w - 3), y + rnd(h), 2 + rnd(4), "#417a8a");
    }

    function pier(x, y, w, h) {
        r(x - 1, y, w + 2, h, "#1a343d");
        r(x, y, w, h, "#ad8c66");
        if (w > h) {
            dash(x, y + 1, w, "#d0b283");
            for (let i = 4; i < w; i += 5) r(x + i, y, 1, h, "#67544b");
        } else {
            r(x + 1, y, 1, h, "#d0b283");
            for (let i = 4; i < h; i += 5) dash(x, y + i, w, "#67544b");
        }
    }

    illustrate("overmap_special/Lake Cabin", () => {
        lot(96, 64, 32, 32, grass);
        lagoon(96, 64, 32, 9);
        r(96, 73, 32, 3, waterline);
        pier(108, 60, 7, 20);
        gable(104, 76, 17, 13, "sand");
        routePath(trailSand, 4, 111, 89, 112, 100, 83, 100, 83, 115);
        gable(69, 103, 24, 18, "clay");
        panel(77, 119, 12, 5, "#a78962", silver, deep);
        r(85, 108, 4, 5, deep);
        dash(85, 108, 4, rust);
        trees(68, 98, 91, 99, 121, 91, 91, 124);
    });

    illustrate(
        "overmap_special/Lighthouse Island",
        () => {
            lagoon(32, 32, 32, 32);
            oval(47, 46, 15, 12, "#6a8e88");
            oval(46, 46, 13, 10, "#b1a47d");
            oval(46, 46, 10, 8, "#828675");
            pier(44, 52, 6, 12);
            oval(46, 46, 9, 8, deep);
            oval(46, 44, 8, 7, "#b7c2ad");
            oval(46, 42, 7, 6, "#ac614e");
            oval(46, 41, 6, 5, "#d7d1b3");
            oval(46, 40, 5, 4, "#7eada6");
            oval(46, 39, 3, 2, "#f0cb82");
            r(47, 38, 2, 2, bone);
        },
        { modules: ["lighthouse_ground"] },
    );

    function dinghy(x, y, color) {
        poly("#193643", x, y - 5, x + 3, y - 1, x + 3, y + 4, x, y + 6, x - 3, y + 3, x - 3, y - 1);
        poly(color, x, y - 4, x + 2, y - 1, x + 2, y + 4, x - 2, y + 4, x - 2, y - 1);
        r(x - 1, y, 2, 3, "#577a7d");
    }

    illustrate("overmap_special/marina", () => {
        // The piers turn with the lot, but ripples stay parallel to open water.
        lot(32, 32, 160, 74, openWater);
        const ripples = [];
        for (let i = 0; i < 90; i++) {
            const x = 36 + rnd(152), y = 34 + rnd(68);
            ripples.push({ x, y, radius: 3, draw(a, b) {
                for (let dx = -2; dx <= 2; dx++) {
                    if (grid[b]?.[a + dx] === openWater) dash(a + dx, b, 1, "#376c86");
                }
            } });
        }
        r(32, 104, 160, 4, "#699397");
        lot(32, 107, 160, 21, "#817b5e");
        for (const x of [34, 142, 186]) {
            pier(x, 42, 5, 66);
        }
        pier(34, 42, 51, 5);
        pier(92, 42, 99, 5);
        for (const x of [54, 70, 111, 158, 174]) {
            pier(x, 58, 4, 48);
            pier(x - 5, 62, 10, 4);
        }
        pier(33, 102, 158, 7);
        for (const [x, y, c] of [
            [42, 57, "#e5d8b9"],
            [61, 76, "#d09b69"],
            [82, 59, "#d9cda4"],
            [103, 86, "#aa7159"],
            [121, 67, "#d7dcbd"],
            [135, 69, "#b2bdac"],
            [149, 57, "#e0c59a"],
            [164, 90, "#d9d5af"],
            [180, 79, "#bd9374"],
        ])
            dinghy(x, y, c);
        stalls(35, 129, 154, 28);
        r(104, 143, 16, 17, pave);
        for (const x of [104, 119]) r(x, 149, 1, 11, chalk);
        gable(78, 111, 21, 16, "clay");
        gable(110, 112, 18, 14, "sand");
        for (const x of [43, 63, 151, 176]) trees(x, 119);
        return { signs: ripples };
    });

    function miniatureTracks(x, y, w, h) {
        const drawLoop = (color, thickness, offset) =>
            routePath(
                color,
                thickness,
                x + 11,
                y + offset,
                x + w - 11,
                y + offset,
                x + w - offset,
                y + 11,
                x + w - offset,
                y + h - 11,
                x + w - 11,
                y + h - offset,
                x + 11,
                y + h - offset,
                x + offset,
                y + h - 11,
                x + offset,
                y + 11,
                x + 11,
                y + offset,
            );
        drawLoop("#6e5d4f", 7, 0);
        drawLoop(rail, 1, 2);
        drawLoop(rail, 1, -2);
        for (let i = 14; i < w - 12; i += 5) {
            r(x + i, y - 1, 1, 3, "#a28b6d");
            r(x + i, y + h - 1, 1, 3, "#a28b6d");
        }
        for (let j = 14; j < h - 12; j += 5) {
            dash(x - 1, y + j, 3, "#a28b6d");
            dash(x + w - 1, y + j, 3, "#a28b6d");
        }
    }

    illustrate("overmap_special/miniature railway", () => {
        stalls(4, 0, 56, 13);
        grassFence(3, 15, 58, 46);
        miniatureTracks(9, 21, 46, 33);
        panel(23, 25, 20, 8, "#ad825e", "#d3ac7c", deep);
        r(19, 20, 12, 4, rust);
        r(32, 20, 8, 4, "#4b7774");
        gable(44, 28, 8, 13, "stone");
        trees(16, 36, 35, 44, 45, 47);
    });

    illustrate("overmap_special/Luna Park", () => {
        stalls(13, 0, 69, 12);
        grassFence(5, 14, 85, 46);
        routePath("#b3a180", 6, 47, 9, 47, 51);
        routePath("#b3a180", 5, 12, 42, 82, 42);
        gable(9, 17, 22, 12, "red");
        gable(12, 49, 14, 7, "sand");
        miniatureTracks(55, 18, 28, 29);
        oval(69, 33, 10, 8, "#517a77");
        oval(69, 33, 8, 6, "#3e626f");
        r(64, 30, 3, 4, gold);
        r(73, 34, 3, 4, rust);
        trees(10, 34, 13, 47, 81, 53, 86, 51);
        return {
            signs: [
                {
                    x: 34,
                    y: 39,
                    radius: 9,
                    draw: (x, y) => {
                        oval(x, y, 9, 8, deep);
                        for (let i = 0; i < 8; i++) {
                            const angle = (Math.PI * i) / 4;
                            const u = x + 7 * Math.cos(angle);
                            const v = y + 6 * Math.sin(angle);
                            line(x, y, u, v, "#b5b9a3");
                            r(u - 1, v - 1, 3, 3, i % 2 ? "#d28466" : "#8cb7aa");
                        }
                        oval(x, y, 2, 2, bone);
                    },
                },
            ],
        };
    });

    illustrate("city_building/stadium", () => {
        stalls(4, 3, 119, 27);
        routePath(gravel, 7, 48, 16, 48, 41);
        lot(6, 37, 115, 116, "#6e7870");
        panel(8, 42, 111, 105, "#5b6b74", "#9baca2", "#374c56");
        panel(21, 54, 85, 77, "#354b51", "#81938f", deep);
        lot(31, 61, 66, 61, "#557950");
        for (let y = 63; y < 122; y += 7) {
            r(33, y, 62, 4, "#638358");
            dash(34, y, 60, "#c1c7a1");
            for (const x of [50, 78]) r(x, y + 2, 1, 2, "#c3c8a8");
        }
        r(32, 62, 64, 6, "#b46d50");
        r(32, 116, 64, 5, "#b46d50");
        oval(63, 91, 7, 4, "#9ba47c");
        oval(63, 91, 4, 2, "#66875d");
        for (const x of [12, 17, 108, 113]) {
            r(x, 56, 2, 68, "#9bb1a7");
            for (let y = 60; y < 126; y += 6) r(x, y, 2, 1, steelSeat);
        }
        for (const y of [46, 51, 130, 136]) {
            dash(23, y, 81, "#a5b4ac");
            for (let x = 29; x < 104; x += 8) r(x, y, 1, 2, "#53676a");
        }
        hall(38, 34, 21, 14, "sand", "n");
        hall(4, 135, 25, 17, "steel", "s");
        hall(102, 136, 22, 17, "clay", "s");
    });

    illustrate("city_building/zoo", () => {
        stalls(3, 1, 58, 27);
        routePath("#baaa85", 5, 46, 22, 46, 86);
        routePath("#baaa85", 4, 8, 63, 85, 63, 85, 48);
        grassFence(4, 34, 86, 57, 4);
        gable(70, 10, 19, 14, "sand");
        hall(7, 38, 25, 20, "clay", "e");
        hall(32, 72, 38, 16, "sand", "n");
        hall(66, 35, 19, 18, "stone", "s");
        grassFence(52, 35, 11, 22);
        featurePond(57, 45, 4, 6);
        livestockPen(9, 69, 20, 18);
        lot(73, 70, 13, 16, "#8a7759");
        grassFence(71, 68, 17, 20);
        for (const [x, y] of [
            [74, 75],
            [81, 81],
            [76, 83],
        ])
            r(x, y, 2, 2, "#a39879");
        trees(5, 29, 55, 29, 67, 27, 88, 28, 10, 67, 26, 66, 35, 46, 54, 51, 81, 57);
    });
}
