{
    const gravel = "#676f65";
    const concrete = "#677682";
    const pavement = "#344550";
    const serviceYard = "#606052";
    const ochre = "#b99a65";
    const roofing = "#587280";

    function paved(x, y, w, h) {
        lot(x, y, w, h, pavement);
        dash(x, y, w, "#788991");
        r(x, y + 1, 1, h - 1, "#788991");
    }

    function pipe(x1, y1, x2, y2, color = "#a9b4a4") {
        line(x1, y1, x2, y2, ink, 5);
        line(x1 + 1, y1 + 1, x2 + 1, y2 + 1, color, 3);
        line(x1 + 1, y1 + 1, x2 + 1, y2 + 1, bone);
        if (x1 === x2) {
            for (let y = y1 + 6; y < y2; y += 9) dash(x1, y, 5, "#405866");
        } else if (y1 === y2) {
            for (let x = x1 + 6; x < x2; x += 9) r(x, y1, 1, 5, "#405866");
        }
    }

    function loadingBays(x, y, count, direction = "s") {
        for (let i = 0; i < count; ++i) {
            const left = x + i * 10;
            if (direction === "s") {
                r(left, y - 3, 7, 5, ink);
                dash(left + 1, y - 2, 5, silver);
                dash(left + 1, y + 1, 5, ochre);
                r(left, y + 3, 1, 5, "#9f9d83");
                r(left + 6, y + 3, 1, 5, "#9f9d83");
            } else {
                r(x - 3, y + i * 10, 5, 7, ink);
                r(x - 2, y + i * 10 + 1, 1, 5, silver);
                r(x + 1, y + i * 10 + 1, 1, 5, ochre);
                dash(x + 3, y + i * 10, 5, "#9f9d83");
                dash(x + 3, y + i * 10 + 6, 5, "#9f9d83");
            }
        }
    }

    function stack(x, y, color = rust, radius = 4) {
        oval(x + 3, y + 2, radius + 1, radius, "#18343b");
        oval(x, y, radius, radius, ink);
        oval(x, y - 2, radius - 1, radius - 1, color);
        oval(x, y - 2, radius - 2, radius - 2, deep);
        dash(x - radius + 1, y - radius - 1, radius, amber);
    }

    function skylight(x, y, w, h) {
        panel(x, y, w, h, "#4d92a1", "#a6dfcf", "#365463");
        for (let y1 = y + 4; y1 < y + h - 2; y1 += 4) dash(x + 1, y1, w - 2, "#365463");
        for (let x1 = x + 5; x1 < x + w - 2; x1 += 5) r(x1, y + 1, 1, h - 2, deep);
    }

    function rail(x, y, length, vertical = true) {
        if (vertical) {
            lot(x - 2, y, 9, length, "#615d55");
            for (let j = y; j < y + length; j += 4) dash(x - 1, j, 7, "#9e775d");
            for (const i of [1, 3]) r(x + i, y, 1, length, silver);
        } else {
            lot(x, y - 2, length, 9, "#615d55");
            for (let j = x; j < x + length; j += 4) r(j, y - 1, 1, 7, "#9e775d");
            for (const i of [1, 3]) dash(x, y + i, length, silver);
        }
    }

    function trees(x, y, length, vertical = false) {
        return seq(Math.ceil(length / 10)).map((i) => ({
            x: x + (vertical ? 0 : i * 10),
            y: y + (vertical ? i * 10 : 0),
            radius: 7,
            draw: (x, y) => tree(x, y, i % 2),
        }));
    }

    function radiationSign(x, y) {
        oval(x, y, 7, 7, deep);
        for (let i = 0; i < 3; i++) {
            const angle = (i * 2 * Math.PI) / 3;
            for (const offset of [-0.38, -0.19, 0, 0.19, 0.38])
                line(
                    x + Math.cos(angle + offset) * 3,
                    y + Math.sin(angle + offset) * 3,
                    x + Math.cos(angle + offset) * 6,
                    y + Math.sin(angle + offset) * 6,
                    gold,
                );
        }
        r(x, y, 1, 1, gold);
    }

    function conduit(x, y, length) {
        pipe(x, y, x + length, y, "#618890");
        pipe(x, y + 5, x + length, y + 5, "#79817a");
    }

    function rowsOfStock(x, y, cols, rows) {
        for (let j = 0; j < rows; ++j)
            for (let i = 0; i < cols; ++i) {
                const tone = cycle(["#916753", "#a67a52", "#786957"], i + j);
                panel(x + i * 9, y + j * 10, 7, 8, tone, ochre, "#4e4940");
            }
    }

    illustrate(
        "city_building/abandoned_textile_mill",
        ({ w, h }) => {
            lot(1, 0, 31, h, gravel);
            paved(28, 68, w - 30, 29);
            gable(6, 13, 21, 75, "clay");
            gable(33, 65, 58, 24, "clay");
            for (const y of [25, 49, 73]) skylight(11, y, 11, 11);
            for (const x of [42, 65]) skylight(x, 72, 18, 8);
            loadingBays(36, 89, 5);
            stack(19, 19, rust, 5);
            stack(19, 69, "#946d58");
            fence(2, 45, 2, 88);
        },
        {
            modules: [
                "abandoned_textile_mill_0_1",
                "abandoned_textile_mill_0_2",
                "abandoned_textile_mill_0_3",
            ],
        },
    );

    illustrate("overmap_special/advanced_materials_laboratory", () => {
        paved(12, 8, 54, 59);
        paved(17, 56, 11, 40);
        hall(12, 8, 46, 48, "night");
        skylight(17, 13, 36, 12);
        hall(14, 28, 21, 26, "steel", "");
        hall(38, 28, 18, 26, "smoke", "e");
        pipe(40, 34, 54, 34);
        pipe(40, 40, 54, 40);
        lot(60, 40, 17, 30, gravel);
        stalls(60, 42, 16, 26);
        fence(7, 73, 89, 73);
        for (const x of [38, 48, 58]) tank(x, 84, 4);
        gable(70, 79, 18, 12, "forest");
        return { signs: [...trees(81, 13, 25, true), ...trees(10, 88, 30)] };
    });

    // These four specials share the same surface mine office and loading terrain.
    illustrate(
        [
            "overmap_special/Amigara mine",
            "overmap_special/Mine Entrance",
            "overmap_special/Spiral mine",
            "overmap_special/Wyrms mine",
        ],
        () => {
            // The parking lot has two banks of stalls divided by a center aisle.
            // Keep the mapgen's grass verge around the pavement.
            r(3, 2, 26, 28, pave);
            r(12, 2, 8, 28, tar);
            for (const y of [8, 15, 22]) {
                dash(3, y, 9, chalk);
                dash(20, y, 9, chalk);
            }
            for (const x of [3, 27]) tile(x, 3, 2, 2, amber);
            lot(0, 32, 64, 32, serviceYard);
            paved(31, 41, 28, 17);
            gable(2, 34, 27, 28, "clay");
            skylight(8, 38, 13, 7);
            hall(44, 33, 18, 16, "smoke", "s");
            loadingBays(43, 49, 2);
            for (let x = 31; x < 38; x += 3) r(x, 55, 1, 7, ochre);
            rowsOfStock(42, 55, 2, 1);
            for (let i = 0; i < 2; i++) {
                line(36 + 7 * i, 36, 36 + 7 * i, 61, ink, 2);
                line(36 + 7 * i, 36, 36 + 7 * i, 61, silver);
            }
            for (let y = 38; y <= 60; y += 4) dash(35, y, 10, "#bc895b");
        },
    );

    illustrate("overmap_special/applied_physics_research_campus", () => {
        paved(3, 3, 120, 119);
        lot(5, 5, 23, 110, gravel);
        fence(2, 2, 126, 2);
        fence(2, 2, 2, 123);
        fence(126, 2, 126, 126);
        hall(31, 5, 94, 80, "night", "s");
        hall(29, 7, 66, 76, "steel", "s");
        hall(45, 19, 34, 31, "smoke");
        skylight(52, 23, 20, 20);
        for (const x of [35, 81, 99, 113]) conduit(x, 64, 8);
        hall(96, 87, 28, 34, "steel");
        hall(70, 89, 25, 33, "night");
        for (const [y, len] of [
            [5, 50],
            [58, 22],
            [84, 34],
        ])
            hall(7, y, 19, len, "smoke", "e");
        stalls(32, 89, 32, 21);
        lot(36, 113, 28, 9, "#687b63");
        return { signs: trees(36, 120, 26) };
    });

    illustrate("overmap_special/automated_logistics_depot", () => {
        paved(4, 2, 57, 60);
        stalls(5, 4, 26, 27);
        hall(34, 4, 26, 13, "steel", "");
        hall(35, 16, 11, 28, "steel", "w");
        hall(21, 35, 35, 20, "steel");
        for (const y of [19, 27]) skylight(37, y, 7, 6);
        loadingBays(26, 55, 3);
        r(12, 37, 10, 6, ochre);
        dash(13, 40, 8, deep);
        fence(2, 2, 2, 61);
        fence(2, 61, 15, 61);
        fence(60, 61, 62, 61);
    });

    illustrate("overmap_special/biomedical_research_institute", () => {
        paved(7, 4, 83, 52);
        hall(6, 6, 84, 52, "smoke");
        hall(10, 10, 76, 16, "steel", "");
        hall(10, 39, 76, 16, "steel", "");
        for (const x of [15, 33, 63]) {
            skylight(x, 13, 14, 8);
            skylight(x, 42, 14, 8);
        }
        panel(10, 27, 76, 11, "#6d9ca0", "#a4cfc7", deep);
        for (let x = 12; x < 83; x += 8) r(x, 28, 1, 7, "#34525c");
        paved(44, 59, 13, 5);
        return { signs: [...trees(12, 56, 30), ...trees(65, 56, 26)] };
    });

    illustrate(
        "overmap_special/Central Lab",
        ({ cells, w, h }) => {
            const signs = [];
            const upper = Math.min(
                ...cells.filter((c) => c.label === "perimeter wall").map((c) => c.y),
            );
            for (const { key, label, x, y } of cells) {
                if (label === "forest") continue;
                if (label === "perimeter wall") {
                    const edgeX = x === 0 || x === w - 32 ? x + 16 : null;
                    const edgeY = y === upper || y === h - 32 ? y + 16 : null;
                    if (edgeX !== null && edgeY !== null) {
                        const tx = x === 0 ? 32 : x;
                        const ty = y === upper ? y + 32 : y;
                        line(edgeX, edgeY, tx, edgeY, deep, 3);
                        line(edgeX, edgeY, edgeX, ty, deep, 3);
                        dash(Math.min(edgeX, tx), edgeY, 16, silver);
                        r(edgeX, Math.min(edgeY, ty), 1, 16, silver);
                        hall(edgeX - 4, edgeY - 4, 9, 9, "night", "");
                    } else if (edgeX !== null) {
                        r(edgeX, y, 3, 32, deep);
                        r(edgeX + 1, y, 1, 32, silver);
                        for (const dy of [8, 24]) r(edgeX - 1, y + dy, 5, 2, slate);
                    } else if (edgeY !== null) {
                        r(x, edgeY, 32, 3, deep);
                        dash(x, edgeY + 1, 32, silver);
                        for (const dx of [8, 24]) r(x + dx, edgeY - 1, 2, 5, slate);
                    }
                    continue;
                }
                paved(x, y, 32, 32);
                if (label === "parking lot") {
                    stalls(x + 1, y + 1, 30, 29);
                } else if (label === "utilities") {
                    for (const dx of [9, 23]) tank(x + dx, y + 14, 5);
                    conduit(x + 4, y + 22, 23);
                } else if (label === "plaza") {
                    lot(x + 1, y + 1, 30, 30, concrete);
                    for (const dx of [7, 24])
                        signs.push({ x: x + dx, y: y + 23, draw: (x, y) => tree(x, y, 1) });
                    oval(x + 16, y + 13, 7, 6, deep);
                    oval(x + 16, y + 13, 5, 4, teal);
                } else if (label === "entrance gate") {
                    fence(x, y + 16, x + 10, y + 16);
                    fence(x + 22, y + 16, x + 31, y + 16);
                    hall(x + 2, y + 4, 8, 11, "night", "");
                    hall(x + 22, y + 4, 8, 11, "night", "");
                } else if (/security/.test(label)) {
                    const left = x === 64,
                        right = x === 128,
                        top = y === upper + 32,
                        bottom = y === upper + 96;
                    const a = left ? 4 : 0,
                        b = top ? 4 : 0,
                        c = right ? 4 : 0,
                        d = bottom ? 4 : 0;
                    r(x + a, y + b, 32 - a - c, 32 - b - d, deep);
                    r(
                        x + (left ? 6 : 0),
                        y + (top ? 6 : 0),
                        32 - (left ? 6 : 0) - (right ? 6 : 0),
                        32 - (top ? 6 : 0) - (bottom ? 6 : 0),
                        roofing,
                    );
                    if (left) r(x + 5, y + b, 1, 32 - b - d, silver);
                    if (right) r(x + 26, y + b, 1, 32 - b - d, silver);
                    if (top) dash(x + a, y + 5, 32 - a - c, silver);
                    if (bottom) dash(x + a, y + 26, 32 - a - c, silver);
                    if (!key.endsWith("corner")) {
                        hall(x + 6, y + 6, 20, 20, "night", "");
                        skylight(x + 10, y + 9, 12, 9);
                    } else {
                        const dx = left ? 12 : 21,
                            dy = top ? 12 : 21;
                        tank(x + dx, y + dy, 4);
                    }
                } else if (label === "loading bay") {
                    loadingBays(x + 1, y + 8, 3);
                    for (let j = 3; j < 30; j += 6) r(x + j, y + 18, 1, 9, ochre);
                } else {
                    const coat =
                        label === "medical center" ? "sea" : label === "cafeteria" ? "linen" : "night";
                    hall(x + 2, y + 4, 28, 24, coat);
                    if (label === "medical center") {
                        r(x + 10, y + 10, 12, 4, bone);
                        r(x + 14, y + 6, 4, 12, bone);
                    } else skylight(x + 9, y + 8, 14, 8);
                }
            }
            return { signs };
        },
        {
            modules: [
                "central_lab_perimeter_corner",
                "central_lab_perimeter_edge",
                "central_lab_surface_security_corner",
                "central_lab_surface_security_edge",
                "central_lab_surface_utilities",
                "central_lab_surface_cafeteria",
                "central_lab_surface_office",
                "central_lab_surface_dorms",
                "central_lab_surface_parking",
            ],
            include: (key) => key !== "central_lab_entrance",
        },
    );

    // These detached landmarks are also placed independently. Give each
    // a complete silhouette that works without the surrounding campus.
    replaceArt("radio_tower_1", () => {
        lot(0, 0, 32, 32);
        fence(3, 20, 3, 29);
        fence(3, 29, 29, 29);
        fence(29, 29, 29, 20);
        hall(19, 18, 10, 9, "smoke", "");
        for (const x of [6, 22]) line(14, 4, x, 26, ink, 3);
        for (let y = 6; y < 26; y += 4) {
            const w = Math.round(y * 0.32);
            dash(15 - w, y, 2 * w + 1, y % 8 === 2 ? red : cold);
            line(15 - w, y, 16 + w, y + 4, silver);
        }
        pip(14, 2, red);
    });
    replaceArt(
        "office_cubical",
        () => {
            base(lawn);
            stalls(1, 0, 30, 12);
            hall(3, 10, 26, 19, "smoke", "n");
            skylight(7, 16, 18, 6);
        },
        { rotates: true },
    );
    replaceArt(
        "pwr_sub_s",
        () => {
            base(lawn);
            paved(1, 1, 30, 30);
            fence(2, 3, 29, 3);
            fence(2, 28, 29, 28);
            for (const x of [5, 18]) {
                panel(x, 8, 10, 16, slate, teal, ink);
                for (let y = 10; y < 22; y += 3) dash(x + 2, y, 6, silver);
                pip(x + 3, 6, gold);
            }
            dash(8, 6, 15, chalk);
        },
        { rotates: true },
    );

    illustrate("overmap_special/hub_01", () => {
        paved(15, 5, 108, 57);
        stalls(15, 5, 33, 27);
        hall(47, 6, 49, 32, "night", "w");
        hall(77, 4, 38, 22, "steel");
        hall(46, 37, 76, 24, "steel", "w");
        hall(97, 22, 21, 23, "smoke", "");
        for (const x of [53, 73, 96]) skylight(x, 42, 14, 8);
        conduit(55, 17, 17);
        pipe(94, 22, 94, 39);
        for (let x = 19; x < 44; x += 6) r(x, 38, 1, 15, ochre);
        fence(3, 3, 125, 3);
        fence(3, 63, 125, 63);
        fence(125, 3, 125, 63);
        fence(3, 3, 3, 29);
        fence(3, 50, 3, 63);
    });

    illustrate("overmap_special/Industrial_Center", ({ cells }) => {
        paved(1, 32, 126, 96);
        for (const { x, y, label } of cells) {
            if (label === "parking lot") stalls(x + 2, y + 3, 28, 26);
            if (label === "warehouse") {
                hall(x + 2, y + 2, 31, 29, "smoke");
                loadingBays(x + 5, y + 31, 2);
            }
            if (label === "light industry") {
                gable(x + 1, y + 3, 28, 27, "clay");
                for (const dx of [10, 20]) stack(x + dx, y + 9, rust);
            }
            if (label === "pump station") {
                hall(x + 1, y + 2, 16, 23, "steel", "e");
                for (const dx of [22, 29]) tank(x + dx, y + 16, 3);
            }
            if (label === "power substation") {
                lot(x + 2, y + 3, 28, 24, gravel);
                for (const dx of [6, 17]) {
                    panel(x + dx, y + 7, 7, 16, concrete, bone, slate);
                    for (const j of [10, 15, 20]) dash(x + dx, y + j, 7, deep);
                }
                fence(x + 1, y + 2, x + 29, y + 2);
            }
            if (label === "medical center" || label === "data center" || label === "administration") {
                hall(x + 2, y + 3, 27, 27, "steel", "w");
                if (label === "medical center") {
                    r(x + 11, y + 13, 11, 3, bone);
                    r(x + 15, y + 9, 3, 11, bone);
                } else skylight(x + 11, y + 11, 12, 9);
            }
        }
        for (const [x, y, endX, endY] of [
            [48, 55, 80, 55],
            [80, 55, 80, 79],
            [80, 79, 17, 79],
            [48, 79, 48, 127],
            [48, 55, 48, 79],
        ]) {
            line(x, y, endX, endY, "#8f9b91", 12);
            line(x + 1, y + 1, endX + 1, endY + 1, "#263c47", 10);
            if (y === endY) {
                for (let u = Math.min(x, endX) + 4; u < Math.max(x, endX); u += 8)
                    dash(u, y + 5, 4, ochre);
            } else {
                for (let v = y + 4; v < endY; v += 8) r(x + 5, v, 1, 4, ochre);
            }
        }
        fence(0, 1, 126, 1);
        fence(126, 1, 126, 125);
    });

    illustrate("overmap_special/irradiator", () => {
        paved(2, 2, 92, 92);
        fence(3, 3, 92, 3);
        fence(3, 3, 3, 90);
        fence(92, 3, 92, 90);
        hall(8, 8, 80, 65, "night");
        hall(19, 17, 58, 40, "smoke", "");
        hall(23, 55, 48, 16, "steel");
        for (const dx of [14, 81]) for (const dy of [21, 42, 61]) tank(dx, dy, 4);
        conduit(23, 22, 50);
        panel(31, 33, 34, 17, "#52646f", silver, deep);
        for (let x = 35; x < 64; x += 5) r(x, 34, 1, 12, deep);
        stalls(7, 78, 28, 15);
        stalls(60, 78, 28, 15);
        paved(39, 72, 17, 24);
        return { signs: [{ x: 47, y: 63, radius: 7, draw: radiationSign }] };
    });

    illustrate("overmap_special/junkyard", () => {
        lot(2, 2, 60, 60, gravel);
        fence(2, 1, 61, 1);
        fence(2, 1, 2, 61);
        fence(61, 1, 61, 61);
        fence(2, 61, 23, 61);
        fence(43, 61, 61, 61);
        paved(12, 8, 42, 8);
        paved(24, 12, 17, 50);
        gable(9, 4, 21, 13, "clay");
        hall(32, 3, 21, 15, "smoke");
        for (const [x, y, coat] of [
            [10, 23, "clay"],
            [44, 22, "night"],
            [11, 38, "steel"],
            [43, 38, "brick"],
        ])
            for (let i = 0; i < 3; ++i)
                panel(x + i * 4, y + (i % 2) * 2, 5, 9, inks[coat][0], ochre, deep);
        panel(27, 34, 10, 9, gravel, silver, deep);
        r(5, 53, 16, 5, "#5f665e");
        rowsOfStock(44, 50, 2, 1);
    });

    illustrate("overmap_special/lab_mutagen_6_level", ({ h, w, cells }) => {
        // The public face is a logistics warehouse with service parking.
        paved(5, 5, w - 10, h - 10);
        for (const { x, y, label } of cells) if (label === "parking lot") stalls(x + 3, y + 2, 28, 28);
        hall(68, 33, 88, 94, "steel", "w");
        hall(102, 4, 53, 33, "night", "w");
        hall(103, 123, 52, 31, "night", "w");
        for (let y = 42; y <= 110; y += 15) {
            skylight(107, y, 39, 8);
            loadingBays(69, y, 1, "e");
        }
        for (const y of [15, 132]) {
            rowsOfStock(111, y, 4, 1);
            loadingBays(114, y + 13, 3);
        }
        fence(155, 4, 155, 154);
    });

    illustrate("overmap_special/lab_surface_big", () => {
        paved(4, 4, 152, 152);
        stalls(9, 10, 53, 47);
        stalls(70, 9, 80, 24);
        stalls(65, 39, 42, 28);
        stalls(70, 71, 31, 39);
        hall(16, 42, 45, 104, "clay", "e");
        hall(102, 38, 43, 106, "clay", "w");
        hall(59, 112, 49, 34, "smoke", "n");
        for (const x of [26, 112]) {
            for (const y of [54, 82, 111]) skylight(x, y, 23, 12);
        }
        for (const x of [28, 120]) tank(x, 134, 5);
        fence(1, 1, 157, 1);
        fence(1, 1, 1, 157);
        fence(157, 1, 157, 157);
        return { signs: trees(30, 151, 100) };
    });

    // The occupied mill has the same recognized yard and saw sheds.
    illustrate(["overmap_special/Lumbermill", "overmap_special/Occupied Lumbermill"], () => {
        lot(1, 2, 63, 61, serviceYard);
        paved(25, 0, 13, 64);
        lot(20, 21, 44, 32, gravel);
        gable(5, 6, 20, 24, "clay");
        gable(43, 12, 18, 11, "clay");
        hall(44, 25, 17, 11, "smoke", "w");
        hall(7, 33, 19, 12, "steel", "e");
        gable(24, 49, 18, 12, "forest");
        for (const [x, y] of [
            [5, 48],
            [43, 44],
            [47, 55],
        ]) {
            for (let j = 0; j < 3; j++) {
                dash(x, y + j * 3, 12, "#bd8b58");
                r(x + 12, y + j * 3, 2, 2, "#6d523e");
            }
        }
        fence(2, 2, 2, 62);
        fence(62, 2, 62, 59);
    });

    illustrate("city_building/lumberyard", () => {
        lot(2, 2, 60, 60, gravel);
        gable(4, 5, 24, 24, "clay");
        gable(7, 34, 22, 25, "clay");
        hall(43, 6, 14, 13, "night");
        hall(42, 22, 17, 12, "smoke", "w");
        for (const [x, y] of [
            [42, 40],
            [40, 51],
        ]) {
            for (let j = 0; j < 4; ++j) {
                dash(x, y + j * 2, 16, "#b48d5b");
                r(x + 16, y + j * 2, 2, 2, "#725340");
            }
        }
        fence(2, 2, 2, 61);
        fence(61, 2, 61, 61);
        fence(2, 61, 27, 61);
        fence(38, 61, 61, 61);
    });

    illustrate("overmap_special/mil_blacksite", () => {
        lot(4, 4, 88, 88, "#536454");
        for (const i of [4, 14]) {
            fence(i, i, 95 - i, i);
            fence(i, i, i, 95 - i);
            fence(95 - i, i, 95 - i, 95 - i);
            fence(i, 95 - i, 37, 95 - i);
            fence(59, 95 - i, 95 - i, 95 - i);
        }
        paved(35, 55, 26, 41);
        for (const x of [12, 80]) for (const y of [12, 80]) hall(x - 3, y - 3, 9, 9, "night", "");
        hall(24, 23, 48, 51, "night");
        hall(28, 26, 40, 15, "steel", "");
        hall(33, 45, 30, 22, "night");
        for (const x of [33, 53]) panel(x, 31, 10, 6, concrete, silver, deep);
        r(37, 85, 20, 2, ochre);
    });

    illustrate("overmap_special/military_technology_development_center", () => {
        paved(15, 56, 121, 62);
        paved(14, 119, 55, 32);
        paved(63, 128, 17, 32);
        stalls(19, 58, 60, 31);
        stalls(117, 42, 29, 47);
        hall(23, 7, 65, 22, "night");
        hall(81, 27, 12, 30, "steel", "");
        hall(35, 45, 75, 17, "steel", "");
        hall(75, 54, 34, 69, "night");
        hall(64, 92, 40, 25, "steel");
        for (const [x, y] of [
            [33, 12],
            [62, 12],
            [44, 49],
            [86, 68],
            [86, 90],
        ])
            skylight(x, y, 14, 8);
        hall(119, 43, 19, 24, "clay", "w");
        loadingBays(119, 67, 2);
        hall(59, 145, 12, 11, "night", "");
        for (const y of [5, 154]) {
            fence(5, y, 60, y);
            fence(78, y, 155, y);
        }
        fence(5, 5, 5, 155);
        fence(155, 5, 155, 155);
        return { signs: [...trees(14, 36, 27, true), ...trees(112, 134, 35)] };
    });

    illustrate("overmap_special/municipal_reactor", () => {
        paved(0, 0, 95, 32);
        stalls(1, 4, 28, 21);
        hall(32, 14, 36, 16, "night");
        panel(35, 20, 24, 7, slate, silver, deep);
        for (const x of [40, 54]) tank(x, 17, 5);
        pipe(44, 16, 50, 16);
        hall(71, 5, 20, 24, "smoke");
        loadingBays(72, 29, 2);
        fence(32, 1, 91, 1);
    });

    illustrate("overmap_special/o_lightindustry", () => {
        paved(4, 3, 56, 90);
        hall(5, 4, 53, 25, "clay", "s");
        hall(6, 68, 52, 24, "steel", "n");
        for (const x of [10, 27, 44]) {
            skylight(x, 12, 11, 8);
            skylight(x, 78, 11, 8);
        }
        loadingBays(9, 30, 4);
        for (const x of [9, 18, 46, 55]) r(x, 54, 1, 11, ochre);
        for (const [x, y] of [
            [7, 51],
            [49, 43],
        ])
            rowsOfStock(x, y, 1, 1);
        fence(2, 2, 2, 93);
        fence(61, 2, 61, 93);
    });

    illustrate("overmap_special/oil_platform", ({ w, h }) => {
        lot(0, 0, w, h, openWater);
        // Four supports and machinery at waterline. The deck remains above.
        for (const y of [29, 99]) {
            for (const x of [26, 70]) {
                oval(x + 1, y + 2, 13, 10, "#1a435a");
                oval(x, y, 11, 9, ink);
                oval(x, y - 2, 9, 6, "#8e8d74");
                oval(x, y - 2, 5, 4, "#afb9a1");
                oval(x, y - 2, 2, 2, deep);
                for (const dx of [-7, 7]) r(x + dx, y, 2, 4, ochre);
                dash(x - 12, y + 7, 24, "#5a8795");
            }
        }
        pipe(25, 36, 25, 90, "#8b8980");
        pipe(69, 36, 69, 90, "#8b8980");
        pipe(30, 95, 63, 95, "#4b7b8c");
        for (const x of [14, 82]) {
            for (const y of [29, 99]) {
                dash(x - 4, y - 3, 7, "#6897a4");
                dash(x - 3, y + 5, 9, "#6897a4");
            }
        }
    });

    illustrate("overmap_special/Power_Plant_Small", () => {
        paved(4, 2, 56, 59);
        stalls(5, 4, 25, 26);
        hall(32, 4, 28, 23, "steel");
        hall(18, 38, 41, 22, "night");
        for (const y of [43, 51]) conduit(26, y, 20);
        for (const x of [45, 54]) stack(x, 14, "#a3754d", 4);
        lot(4, 35, 15, 25, gravel);
        for (const y of [42, 52]) tank(10, y, 4);
        fence(1, 1, 60, 1);
        fence(60, 1, 60, 61);
        fence(1, 61, 60, 61);
    });

    illustrate("overmap_special/precision_electronics_plant", () => {
        paved(6, 5, 84, 89);
        hall(7, 7, 82, 77, "steel");
        hall(16, 13, 64, 58, "smoke", "");
        hall(22, 17, 54, 14, "sea", "");
        for (const y of [37, 53]) for (const x of [21, 42, 62]) skylight(x, y, 13, 9);
        for (const x of [10, 80]) for (const y of [27, 51, 72]) panel(x, y, 7, 11, deep, teal, ink);
        panel(38, 73, 20, 14, "#8eadac", silver, deep);
        for (const x of [42, 49, 56]) r(x, 75, 1, 10, "#40606b");
        return { signs: [...trees(15, 88, 21), ...trees(66, 88, 20)] };
    });

    illustrate("city_building/public_works", () => {
        paved(3, 3, 58, 60);
        hall(5, 5, 20, 17, "smoke", "s");
        hall(42, 4, 18, 29, "night", "w");
        hall(33, 37, 26, 24, "steel", "w");
        loadingBays(34, 40, 2, "e");
        for (const y of [29, 43, 55]) {
            rowsOfStock(6, y, 1, 1);
        }
        dash(12, 61, 15, ochre);
        fence(1, 2, 1, 63);
        fence(3, 1, 62, 1);
        fence(62, 2, 62, 63);
    });

    illustrate("overmap_special/pump_station", () => {
        paved(3, 3, 26, 61);
        hall(19, 4, 11, 32, "steel", "w");
        stalls(4, 4, 13, 17);
        for (const y of [34, 47]) {
            tank(9, y, 5);
            pipe(13, y, 26, y);
        }
        hall(4, 53, 25, 10, "night", "");
        fence(1, 1, 30, 1);
        fence(1, 1, 1, 61);
        fence(30, 1, 30, 61);
    });

    illustrate("city_building/robot_recycling_facility", () => {
        paved(4, 3, 56, 27);
        hall(4, 5, 30, 22, "smoke", "");
        hall(27, 10, 26, 17, "steel", "n");
        hall(49, 5, 10, 21, "night", "");
        for (const x of [10, 21, 35]) skylight(x, 8, 8, 8);
        for (const x of [30, 40]) {
            panel(x, 18, 8, 6, "#86948e", silver, deep);
            dash(x + 1, 20, 5, deep);
        }
        loadingBays(9, 26, 3);
        panel(54, 9, 4, 13, pavement, teal, deep);
    });

    illustrate("overmap_special/robotics_manufacturing_plant", () => {
        paved(3, 3, 90, 60);
        hall(5, 5, 86, 48, "steel");
        hall(11, 8, 78, 27, "night", "");
        for (const x of [17, 34, 51, 68]) skylight(x, 12, 13, 15);
        for (const x of [14, 33, 53, 72]) {
            panel(x, 40, 12, 9, concrete, silver, deep);
            dash(x + 2, 45, 7, deep);
        }
        loadingBays(52, 54, 4);
        hall(5, 47, 28, 13, "smoke");
        fence(2, 2, 93, 2);
        fence(93, 2, 93, 60);
        return { signs: trees(9, 56, 25) };
    });

    illustrate("overmap_special/Sewage Treatment Plant", ({ cells }) => {
        const y = Math.min(
            ...cells.filter((c) => c.label === "sewage treatment plant").map((c) => c.y),
        );
        paved(2, y + 2, 59, 60);
        stalls(3, y + 4, 28, 25);
        hall(34, y + 5, 27, 24, "steel", "w");
        for (let x of [10, 26]) {
            oval(x, y + 49, 8, 8, ink);
            oval(x, y + 49, 7, 7, silver);
            oval(x, y + 49, 6, 6, "#41675c");
            line(x - 5, y + 46, x + 5, y + 52, bone);
            r(x - 1, y + 48, 3, 3, ink);
        }
        for (let j of [y + 38, y + 46, y + 54]) {
            tile(38, j, 21, 7, deep);
            r(40, j + 1, 17, 4, teal);
            dash(41, j + 2, 11, cold);
        }
        conduit(6, y + 33, 47);
        fence(1, y + 1, 1, y + 62);
        fence(62, y + 1, 62, y + 62);
        fence(1, y + 62, 62, y + 62);
    });

    illustrate("overmap_special/steel mill", () => {
        lot(1, 1, 126, 156, serviceYard);
        paved(67, 3, 54, 95);
        paved(46, 81, 77, 62);
        for (const x of [91, 105]) rail(x, 97, 63);
        hall(5, 5, 60, 87, "clay", "e");
        gable(8, 8, 48, 28, "clay");
        for (const x of [15, 30, 46]) stack(x, 15, rust, 5);
        hall(9, 38, 66, 25, "night", "e");
        conduit(16, 47, 49);
        hall(9, 64, 48, 27, "steel", "");
        for (const x of [16, 31, 45]) skylight(x, 71, 9, 12);
        hall(9, 125, 58, 25, "clay", "e");
        loadingBays(64, 129, 2, "e");
        for (const [x, y] of [
            [17, 99],
            [80, 61],
            [77, 119],
        ])
            rowsOfStock(x, y, 3, 2);
        for (const x of [71, 86, 102]) stack(x, 25, "#996a50", 5);
        pipe(69, 30, 106, 30);
        pipe(72, 30, 72, 54);
        fence(2, 2, 2, 155);
        fence(125, 2, 125, 155);
    });

    illustrate(["city_building/storage_units_large", "city_building/storage_units_medium"], ({ w }) => {
        paved(1, 1, w - 2, 30);
        for (const x of [2, w - 14]) {
            gable(x, 2, 12, 28, "night");
            for (const y of [5, 12, 19, 26]) dash(x + 6, y, 5, silver);
        }
        for (let x = 25; x < w - 22; x += 32) {
            hall(x, 12, 16, 20, "steel", "");
            for (const y of [15, 21, 27]) {
                dash(x + 1, y, 4, silver);
                dash(x + 10, y, 4, silver);
            }
        }
        fence(1, 1, 1, 30);
        fence(w - 2, 1, w - 2, 30);
        for (let x = 17; x < w - 17; x += 12) dash(x, 3, 4, ochre);
    });

    // Both variants have the same waste cells and public drive. Keep the
    // occupied variant free of hints about what may be hiding at the dump.
    illustrate(["overmap_special/ws_biker_dump", "overmap_special/ws_regional_dump"], () => {
        lot(2, 3, 124, 122, "#646456");
        paved(4, 4, 82, 47);
        paved(74, 0, 25, 53);
        lot(81, 51, 39, 22, "#766c54");
        hall(103, 6, 15, 18, "steel", "w");
        stalls(17, 10, 49, 22);
        for (const [x, y, w, h] of [
            [8, 58, 49, 28],
            [69, 80, 47, 36],
            [11, 93, 34, 23],
        ]) {
            lot(x, y, w, h, "#786958");
            dash(x, y - 1, w, ochre);
            r(x, y, 1, h, ochre);
            for (let i = 0; i < (w * h) / 30; ++i) {
                const shade = cycle(["#a07b62", "#516164", "#49504a", "#8f8364"], i);
                r(x + 2 + rnd(w - 5), y + 2 + rnd(h - 5), 1 + rnd(3), 1 + rnd(2), shade);
            }
        }
        for (let y = 31; y < 60; y += 9) rowsOfStock(106, y, 2, 1);
        fence(2, 2, 74, 2);
        fence(99, 2, 125, 2);
        fence(2, 2, 2, 125);
        fence(125, 2, 125, 125);
        fence(2, 125, 125, 125);
        fence(2, 51, 72, 51);
    });
}
