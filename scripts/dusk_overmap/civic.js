// Civic and commercial landmarks. Each plan uses the facing and cell coordinates
// from the placement itself, so long roofs, walkways and loading aprons slice cleanly.
{
    const curb = "#a6a798";
    const walk = "#a49878";
    const stonework = "#768483";
    const glass = "#527f90";
    const shadow = "#243638";

    function pavement(x, y, w, h, c = pave) {
        lot(x, y, w, h, c);
        dash(x, y, w, "#819287");
    }

    function glassRoof(x, y, w, h, vertical = false) {
        panel(x, y, w, h, glass, "#9bcbca", "#305368");
        if (vertical) {
            for (let i = 3; i < h - 2; i += 5) dash(x + 2, y + i, w - 4, deep);
            r(x + (w >> 1), y + 2, 1, h - 4, teal);
        } else {
            for (let i = 3; i < w - 2; i += 5) r(x + i, y + 2, 1, h - 4, deep);
            dash(x + 2, y + (h >> 1), w - 4, teal);
        }
    }

    function ac(x, y) {
        r(x + 1, y + 2, 7, 6, "#192d39");
        panel(x, y, 7, 6, "#5b707a", silver, deep);
        dash(x + 2, y + 2, 3, "#263d4a");
    }

    function lawnTree(x, y) {
        oval(x + 1, y + 3, 5, 2, shadow);
        oval(x, y, 5, 4, "#29493e");
        oval(x - 1, y - 2, 4, 3, "#638266");
        dash(x - 2, y - 3, 3, "#a0a976");
    }

    function pool(x, y, w, h) {
        panel(x, y, w, h, lake, "#bee0db", "#244453");
        dash(x + 3, y + 4, w - 7, "#68a6b3");
        r(x + 3, y + 4, 1, h - 8, "#68a6b3");
        dash(x + 5, y + h - 5, w - 11, "#498295");
        r(x + w - 6, y + 2, 2, 4, "#d1d1ab");
    }

    function planter(x, y, w, h) {
        r(x + 1, y + 2, w, h, shadow);
        r(x, y, w, h, "#8b8773");
        r(x + 1, y + 1, w - 2, h - 2, "#49634e");
        for (let i = 3; i < w - 3; i += 4) dash(x + i, y + 2, 2, "#8d9d6c");
    }

    function entry(x, y, w, h, accent = teal) {
        r(x + 2, y + 2, w, h, shadow);
        panel(x, y, w, h, "#526478", accent, "#263e4d");
        dash(x + 2, y + h - 3, w - 4, accent);
    }

    function curbWalk(x, y, w, h) {
        r(x, y, w, h, "#818678");
        dash(x, y, w, curb);
        for (let i = 4; i < w; i += 8) r(x + i, y + 1, 1, h - 1, "#707d77");
    }

    illustrate("city_building/school", () => {
        stalls(1, 1, 32, 29);
        curbWalk(31, 1, 62, 8);
        hall(37, 11, 54, 49, "clay", "s");
        hall(3, 33, 47, 56, "brick", "e");
        hall(38, 32, 48, 22, "sand", "");
        glassRoof(50, 13, 32, 8);
        glassRoof(10, 46, 7, 32, true);
        entry(56, 51, 24, 11, gold);
        r(61, 61, 7, 27, walk);
        r(38, 82, 53, 5, walk);
        for (const x of [43, 84]) lawnTree(x, 71);
        planter(71, 72, 17, 7);
        ac(43, 18);
        ac(84, 27);
    });

    function towerHotel() {
        stalls(0, 33, 96, 31);
        r(39, 32, 18, 33, tar);
        for (let y = 34; y < 64; y += 8) r(47, y, 2, 4, gold);
        for (const x of [3, 87]) planter(x, 62, 6, 4);
        pavement(0, 65, 96, 17);
        curbWalk(8, 79, 83, 9);
        hall(6, 91, 84, 32, "sand", "");
        hall(11, 91, 23, 27, "clay", "");
        hall(62, 91, 23, 27, "clay", "");
        hall(31, 88, 35, 31, "smoke", "");
        glassRoof(42, 91, 15, 22, true);
        entry(34, 77, 28, 16, gold);
        for (const x of [38, 57]) {
            r(x, 74, 1, 6, cold);
            pip(x - 1, 72, gold);
        }
        for (const x of [9, 25, 68, 84]) dash(x, 87, 8, "#ba9667");
        for (const x of [3, 92]) lawnTree(x, 110);
    }
    illustrate(["city_building/hotel_1", "city_building/hotel_2", "city_building/hotel_3"], towerHotel);

    illustrate("city_building/urban_35_hospital", () => {
        pavement(1, 1, 61, 23);
        stalls(2, 2, 14, 17);
        stalls(48, 2, 14, 17);
        curbWalk(1, 54, 61, 8);
        hall(17, 7, 30, 49, "smoke", "n");
        hall(4, 24, 54, 25, "sea", "");
        hall(32, 40, 27, 14, "smoke", "");
        glassRoof(8, 28, 16, 7);
        glassRoof(40, 29, 15, 7);
        entry(24, 4, 16, 10, cold);
        ac(49, 41);
        lawnTree(8, 55);
    });

    illustrate(
        "city_building/mall",
        () => {
            pavement(5, 37, 277, 285, "#3e5460");
            stalls(4, 290, 89, 29);
            curbWalk(34, 52, 220, 14);
            curbWalk(34, 248, 218, 11);
            hall(36, 65, 219, 188, "smoke", "");
            hall(129, 244, 122, 40, "steel", "");
            // Lower department-store roofs frame the glass arcade.
            hall(40, 69, 67, 63, "brick", "");
            hall(183, 70, 67, 62, "sea", "");
            hall(39, 169, 67, 80, "night", "");
            hall(185, 170, 65, 74, "sand", "");
            hall(110, 66, 70, 188, "steel", "");
            glassRoof(135, 79, 22, 169, true);
            glassRoof(55, 145, 184, 18);
            oval(146, 154, 22, 20, ink);
            oval(146, 152, 18, 16, "#547f8e");
            oval(146, 151, 13, 12, "#80afad");
            r(143, 137, 3, 29, slate);
            dash(130, 150, 30, slate);
            entry(123, 59, 39, 14, blue);
            entry(31, 134, 22, 32, blue);
            entry(239, 134, 22, 32, blue);
            entry(126, 250, 38, 18, blue);
            for (const y of [105, 117, 196, 211, 226]) for (const x of [48, 87, 194, 232]) ac(x, y);
            for (const x of [66, 76, 214, 226]) ac(x, 84);
            for (const x of [42, 54, 206, 237]) planter(x, 60, 10, 4);
            for (const x of [203, 218, 233]) {
                r(x, 275, 11, 12, tar);
                dash(x + 1, 275, 8, gold);
                r(x + 1, 276, 1, 10, "#718480");
            }
            hall(131, 288, 57, 23, "smoke", "");
            for (const x of [139, 157, 175]) ac(x, 299);
            for (const x of [196, 207, 218]) {
                r(x, 287, 8, 19, tar);
                dash(x, 307, 8, amber);
            }
            r(189, 299, 35, 10, tar);
            return {
                signs: [
                    { x: 225, y: 204, radius: 7, draw: (x, y) => badge(x, y, "food", "#995f40") },
                ],
            };
        },
        { include: (key) => names[key] !== "road" },
    );

    function courtMotel(city) {
        if (city) curbWalk(1, 1, 62, 4);
        pavement(15, 24, 49, 29);
        pavement(42, 12, 22, 24);
        for (const x of [17, 23, 29, 50, 56]) r(x, 32, 1, 9, curb);
        for (const y of [28, 37, 46]) dash(13, y, 9, curb);
        pool(4, 7, 14, 14);
        curbWalk(3, 21, 16, 3);
        gable(23, 5, 22, 15, "sand");
        entry(41, 17, 9, 7, gold);
        gable(3, 25, 13, 28, "clay");
        gable(17, 49, 43, 11, "clay");
        for (const y of [29, 36, 43]) r(12, y, 3, 2, cold);
        for (const x of [22, 29, 36, 43, 50, 57]) dash(x, 51, 3, cold);
        for (const x of [11, 48]) lawnTree(x, 62);
    }
    illustrate(["city_building/2fmotel_city", "city_building/motel_city"], () => courtMotel(true));
    illustrate(["overmap_special/2fMotel", "overmap_special/Motel"], () => courtMotel(false));

    illustrate("overmap_special/motel-twd", () => {
        pavement(2, 3, 60, 50);
        // Both halves of the motel lot have a north-facing road entrance.
        for (const x of [8, 40]) {
            r(x, 0, 16, 8, pave);
            r(x, 0, 1, 4, curb);
            r(x + 15, 0, 1, 4, curb);
        }
        for (const x of [14, 20, 26, 33, 40, 47]) r(x, 20, 1, 7, curb);
        gable(2, 8, 12, 19, "clay");
        gable(50, 8, 12, 20, "clay");
        gable(6, 22, 52, 8, "sand");
        for (const x of [11, 17, 23, 29, 36, 42, 48]) dash(x, 23, 3, cold);
        pip(50, 7, amber);
        lawnTree(4, 31);
        lawnTree(61, 31);
    });

    function apartmentTower(concrete, newer) {
        curbWalk(4, 1, 56, 7);
        r(29, 3, 7, 53, walk);
        if (concrete) {
            hall(8, 11, 48, 44, "stone", "n");
            hall(11, 11, 17, 47, "smoke", "");
            hall(36, 11, 17, 47, "smoke", "");
            r(28, 18, 8, 34, "#425a60");
            for (const y of [19, 27, 35, 43, 51]) {
                dash(12, y, 11, "#89988f");
                dash(40, y, 11, "#89988f");
            }
            entry(25, 8, 14, 11, teal);
            if (newer) {
                hall(23, 36, 19, 16, "stone", "");
                ac(27, 41);
            }
        } else {
            hall(3, 14, 58, 31, "night", "n");
            hall(13, 8, 38, 46, "steel", "");
            glassRoof(22, 15, 21, 35, true);
            for (const x of [5, 47]) for (const y of [19, 35]) glassRoof(x, y, 12, 6);
            if (newer) {
                hall(24, 32, 17, 26, "denim", "");
                glassRoof(28, 36, 9, 10, true);
            }
            entry(25, 6, 14, 8, "#a6dfd9");
        }
        for (const x of [7, 57]) {
            lawnTree(x, 11);
            lawnTree(x, 61);
        }
    }
    illustrate("city_building/apartments_con", () => apartmentTower(true, false));
    illustrate("city_building/apartments_con_new", () => apartmentTower(true, true));
    illustrate("city_building/apartments_mod", () => apartmentTower(false, false));
    illustrate("city_building/apartments_mod_new", () => apartmentTower(false, true));

    illustrate("city_building/cathedral", () => {
        r(25, 0, 14, 63, walk);
        gable(19, 17, 26, 38, "night");
        gable(10, 34, 44, 15, "grape");
        gable(21, 38, 22, 19, "grape");
        oval(32, 53, 13, 8, ink);
        oval(32, 52, 11, 7, "#705670");
        dash(25, 53, 15, "#a68c9d");
        gable(17, 12, 30, 24, "night");
        for (const x of [12, 40]) {
            panel(x, 7, 12, 17, stonework, silver, deep);
            poly("#526375", x + 1, 15, x + 5, 4, x + 10, 15, x + 5, 17);
            dash(x + 4, 10, 4, gold);
        }
        for (const y of [26, 30, 34, 43]) {
            r(19, y, 2, 3, "#c19578");
            r(43, y, 2, 3, "#c19578");
        }
        for (const x of [8, 56]) {
            lawnTree(x, 28);
            lawnTree(x, 53);
        }
        return {
            signs: [
                {
                    x: 32,
                    y: 19,
                    radius: 6,
                    draw: (x, y) => {
                        r(x - 1, y - 5, 2, 11, gold);
                        dash(x - 4, y - 2, 8, gold);
                    },
                },
            ],
        };
    });

    illustrate("city_building/city_block_2", () => {
        pavement(0, 24, 128, 8, tar);
        curbWalk(0, 20, 128, 8);
        const units = [
            [2, 4, 22, 16, "brick"],
            [25, 3, 19, 16, "stone"],
            [45, 2, 31, 18, "night"],
            [78, 4, 22, 15, "sea"],
            [102, 3, 24, 16, "clay"],
        ];
        const awnings = [gold, "#87a6af", "#b17166", blue, red];
        units.forEach(([x, y, w, h, palette], i) => {
            if (i % 2 === 0) gable(x, y, w, h, palette);
            else hall(x, y, w, h, palette, "");
            r(x + 3, 19, w - 6, 4, deep);
            dash(x + 4, 19, w - 8, awnings[i]);
            for (let a = x + 4; a < x + w - 5; a += 5) r(a, 19, 2, 4, awnings[i]);
        });
        for (const x of [24, 75, 100]) pip(x, 24, cold);
        for (let x = 4; x < 128; x += 15) dash(x, 29, 6, curb);
    });

    illustrate("city_building/convention_center", ({ w, h }) => {
        pavement(2, 2, w - 4, h - 4);
        curbWalk(4, 1, w - 8, 10);
        hall(6, 14, 148, 76, "smoke", "");
        hall(11, 20, 58, 67, "denim", "");
        hall(92, 20, 57, 67, "denim", "");
        hall(62, 10, 35, 77, "steel", "");
        glassRoof(71, 18, 19, 63, true);
        for (const y of [27, 46, 65]) {
            glassRoof(19, y, 40, 8);
            glassRoof(104, y, 36, 8);
        }
        entry(61, 4, 38, 13, gold);
        for (const x of [32, 53, 107, 128]) {
            r(x, 6, 1, 8, stonework);
            r(x, 6, 5, 3, x % 2 ? amber : teal);
        }
        for (const x of [22, 32, 116, 126]) ac(x, 78);
    });

    function loadingBay(x, y, count, vertical = false) {
        for (let i = 0; i < count; i++) {
            const a = x + (vertical ? 0 : i * 11);
            const b = y + (vertical ? i * 11 : 0);
            if (vertical) {
                r(a, b, 11, 8, tar);
                r(a, b + 1, 2, 6, "#a19976");
                dash(a + 2, b, 8, curb);
            } else {
                r(a, b, 8, 11, tar);
                dash(a + 1, b, 6, "#a19976");
                r(a, b + 2, 1, 7, curb);
            }
        }
    }

    function hardwareStore(newer) {
        pavement(1, 2, 62, 91);
        stalls(1, 1, 62, newer ? 22 : 15);
        hall(3, newer ? 26 : 19, 45, 62, "steel", "");
        hall(16, 29, 45, 35, "steel", "");
        hall(6, 29, 33, 56, "smoke", "");
        hall(43, 36, 17, 20, "stone", "");
        glassRoof(11, 37, 10, 33, true);
        glassRoof(27, 37, 8, 26, true);
        entry(5, newer ? 22 : 15, 48, 11, amber);
        for (const x of [9, 15, 21, 27, 33, 39, 45]) dash(x, newer ? 28 : 21, 3, gold);
        badge(33, 43, "tool", "#8a5a47");
        if (newer) {
            fence(50, 64, 62, 64);
            fence(62, 64, 62, 91);
            for (const y of [68, 77, 86]) {
                r(52, y, 8, 4, "#78694c");
                dash(53, y, 6, "#a28e62");
            }
        } else {
            r(1, 72, 27, 20, pave);
            loadingBay(4, 72, 2);
        }
        ac(43, 46);
        ac(41, 55);
    }
    illustrate("city_building/home_improvement_superstore", () => hardwareStore(false));
    illustrate("city_building/home_improvement_superstore_new", () => hardwareStore(true));

    illustrate("city_building/homeless_shelter", () => {
        curbWalk(0, 0, 32, 5);
        r(4, 4, 5, 50, walk);
        gable(9, 8, 19, 22, "stone");
        gable(4, 25, 25, 26, "clay");
        gable(11, 48, 15, 9, "clay");
        entry(5, 10, 13, 7, cold);
        glassRoof(16, 34, 8, 10, true);
        r(14, 22, 4, 5, "#594543");
        dash(14, 22, 4, "#c29279");
        for (const y of [32, 43, 56]) lawnTree(2, y);
        planter(9, 58, 19, 4);
    });

    illustrate("city_building/megastore", () => {
        // Standard repeated parking tiles provide the perimeter apron.
        pavement(1, 2, 95, 94);
        hall(3, 10, 91, 81, "steel", "");
        hall(8, 8, 80, 23, "denim", "");
        hall(5, 33, 88, 27, "smoke", "");
        hall(8, 65, 80, 23, "denim", "");
        for (const y of [14, 42, 72]) {
            glassRoof(16, y, 27, 9);
            glassRoof(54, y, 26, 9);
        }
        for (const x of [20, 39, 55, 73]) {
            ac(x, 27);
            ac(x, 57);
        }
        curbWalk(5, 88, 84, 7);
        entry(27, 79, 41, 14, amber);
        badge(48, 82, "food", "#635d4a");
        for (const x of [8, 15, 74, 82]) r(x, 88, 1, 6, gold);
    });

    function movieTheater() {
        pavement(0, 0, 96, 96);
        curbWalk(0, 0, 96, 9);
        hall(4, 13, 88, 77, "night", "");
        hall(7, 30, 30, 55, "grape", "");
        hall(59, 30, 30, 55, "grape", "");
        hall(36, 29, 25, 57, "steel", "");
        hall(13, 13, 70, 21, "smoke", "");
        glassRoof(35, 31, 26, 10);
        glassRoof(42, 44, 12, 25, true);
        entry(28, 6, 40, 18, amber);
        oval(48, 12, 7, 5, "#584248");
        for (const [x, y] of [
            [48, 9],
            [44, 12],
            [51, 12],
            [47, 15],
        ])
            r(x, y, 2, 2, gold);
        for (const x of [12, 18, 72, 78]) {
            pip(x, 20, amber);
            ac(x, 45);
            ac(x, 73);
        }
        dash(11, 82, 21, "#9a72a0");
        dash(64, 82, 21, "#9a72a0");
    }
    illustrate(["city_building/movie_theater", "overmap_special/Movie Theater"], movieTheater);

    function officeCourt() {
        pavement(2, 2, 92, 60, "#687a77");
        curbWalk(3, 2, 90, 5);
        hall(7, 9, 56, 47, "night", "");
        hall(45, 34, 45, 23, "night", "");
        hall(13, 14, 45, 37, "steel", "");
        for (const y of [19, 31, 43]) glassRoof(18, y, 32, 7);
        for (const x of [58, 69, 80]) ac(x, 42);
        entry(24, 5, 22, 11, cold);
        planter(68, 8, 22, 6);
        lawnTree(70, 24);
        lawnTree(86, 26);
        oval(80, 20, 5, 3, lake);
        dash(78, 19, 5, "#72a8ae");
    }
    // Both towers have the same visible cover and courtyard.
    illustrate(["city_building/office_tower_2", "city_building/office_tower_hiddenlab"], officeCourt);

    illustrate("overmap_special/office_tower_collapsed", () => {
        pavement(3, 2, 90, 59, "#6e756c");
        hall(8, 10, 52, 47, "night", "");
        hall(44, 35, 41, 23, "stone", "");
        poly("#545a57", 18, 14, 45, 7, 59, 12, 72, 31, 62, 51, 49, 55, 35, 39, 15, 41);
        poly("#29343b", 22, 20, 44, 14, 58, 23, 55, 44, 42, 44, 33, 31, 17, 29);
        for (let i = 0; i < 60; i++) {
            const x = 13 + rnd(75);
            const y = 14 + rnd(36);
            const c = i % 3 === 0 ? "#b0987c" : "#7c7b70";
            dash(x, y, 1 + rnd(4), c);
        }
        glassRoof(10, 41, 16, 8);
        line(32, 17, 58, 25, "#818d7d", 2);
        line(41, 27, 61, 36, "#8c8871", 2);
        line(25, 49, 48, 54, "#3a4c4a", 2);
        lawnTree(77, 12);
        oval(78, 37, 8, 3, "#4e6f75");
    });

    illustrate("city_building/office_tower_large", () => {
        pavement(3, 3, 58, 58, "#65746d");
        hall(7, 8, 32, 48, "steel", "");
        hall(29, 31, 28, 25, "denim", "");
        hall(12, 13, 23, 36, "night", "");
        glassRoof(17, 16, 13, 29, true);
        glassRoof(36, 38, 16, 9);
        entry(35, 29, 22, 8, cold);
        for (const y of [12, 22]) planter(42, y, 14, 5);
        for (const x of [9, 54]) lawnTree(x, 58);
        ac(47, 48);
    });

    illustrate("overmap_special/outlet_mall", () => {
        curbWalk(1, 1, 158, 122);
        r(66, 3, 29, 114, "#7d8a76");
        r(73, 7, 17, 123, walk);
        for (const x of [4, 105]) {
            const right = x > 100;
            hall(x, 4, 51, 120, right ? "sand" : "clay", "");
            for (let y = 9; y < 119; y += 23) {
                const sign = ((y - 9) / 23 + Number(right)) % 3;
                hall(x + 4, y, 43, 17, ["steel", "sea", "night"][sign], "");
                glassRoof(x + 13, y + 4, 23, 6);
                entry(right ? x - 2 : x + 43, y + 8, 10, 7, [gold, teal, "#d09066"][sign]);
            }
        }
        for (const y of [18, 44, 86, 110]) {
            lawnTree(62, y);
            lawnTree(97, y);
        }
        pool(72, 7, 17, 21);
        oval(81, 74, 8, 6, stonework);
        oval(81, 73, 6, 4, lake);
        pip(80, 72, teal);
        gable(67, 103, 11, 12, "grape");
        gable(85, 103, 11, 12, "grape");
        stalls(0, 132, 160, 59);
        for (let x = 10; x < 160; x += 22) {
            if (x < 70 || x >= 90) planter(x, 127, 13, 5);
        }
        r(71, 125, 18, 67, pave);
        for (const x of [71, 88]) r(x, 174, 1, 18, curb);
    });

    illustrate("overmap_special/private_resort", () => {
        pavement(3, 81, 90, 44);
        stalls(5, 96, 86, 31);
        curbWalk(9, 74, 78, 13);
        r(10, 20, 76, 54, "#919484");
        gable(7, 16, 24, 62, "clay");
        gable(65, 8, 24, 69, "clay");
        gable(29, 6, 38, 24, "clay");
        hall(31, 63, 35, 16, "sand", "");
        pool(35, 33, 25, 24);
        for (const y of [31, 42, 56]) {
            dash(27, y, 3, gold);
            dash(66, y, 3, gold);
        }
        for (const x of [13, 79]) {
            lawnTree(x, 90);
            lawnTree(x, 5);
        }
        entry(33, 76, 30, 11, gold);
        for (const x of [20, 74]) planter(x - 5, 86, 12, 5);
    });

    illustrate(
        "overmap_special/retirement_community",
        () => {
            curbWalk(1, 2, 222, 7);
            for (let x = 4; x < 220; x += 31) {
                gable(x, 10, 24, 18, "clay");
                entry(x + 6, 24, 10, 6, "#9fa679");
                lawnTree(x + 27, 14);
            }
            // The central pavilion joins the paths on the neighboring park tiles.
            at(96, 96, () => {
                r(0, 14, 32, 5, walk);
                r(14, 0, 5, 32, walk);
                oval(16, 16, 11, 11, ink);
                oval(16, 16, 10, 10, "#93735c");
                for (const x of [10, 22]) for (const y of [10, 22]) line(x, y, 16, 16, "#e2b58a");
                tile(13, 13, 7, 7, teal);
                dash(14, 14, 5, cold);
            });
            // Detached residences surround the existing park and road.
            for (const [x, palette, footpath] of [
                [5, "clay", 26],
                [196, "sand", -5],
            ]) {
                for (const y of [71, 104, 137]) {
                    gable(x, y, 22, 18, palette);
                    r(x + footpath, y + 4, 4, 14, walk);
                    lawnTree(x + 12, y + 22);
                    planter(x + 5, y + 19, 12, 4);
                }
            }
            stalls(1, 163, 31, 27);
            stalls(194, 163, 29, 27);
            hall(4, 202, 88, 20, "clay", "n");
            hall(132, 199, 87, 21, "stone", "n");
            glassRoof(20, 205, 32, 9);
            glassRoof(148, 202, 31, 9);
            entry(91, 198, 43, 19, gold);
            for (const x of [90, 132]) lawnTree(x, 229);
            for (const x of [12, 58, 181, 210]) ac(x, 205);
        },
        {
            include: (key) =>
                key === "retirement_community_park_5" ||
                !["road", "retirement community park"].includes(names[key]),
        },
    );

    illustrate("overmap_special/state_police", () => {
        pavement(1, 1, 30, 62);
        stalls(2, 33, 28, 28);
        hall(2, 3, 27, 25, "night", "");
        entry(6, 23, 20, 10, "#8ea9a7");
        r(9, 28, 14, 2, stonework);
        for (let x = 11; x < 22; x += 3) dash(x, 28, 2, silver);
        r(8, 48, 16, 16, pave);
        for (const x of [8, 23]) r(x, 54, 1, 10, curb);
        lawnTree(4, 61);
        lawnTree(28, 61);
        return {
            signs: [{ x: 16, y: 13, radius: 7, draw: (x, y) => badge(x, y, "shield", "#3b5e85") }],
        };
    });

    illustrate("city_building/town_hall", () => {
        curbWalk(1, 1, 62, 7);
        r(25, 5, 14, 56, walk);
        gable(8, 13, 48, 38, "clay");
        gable(7, 25, 50, 26, "brick");
        gable(20, 9, 24, 47, "smoke");
        entry(18, 6, 28, 12, gold);
        for (const x of [22, 29, 36, 43]) r(x, 8, 2, 5, bone);
        for (const x of [9, 53]) for (const y of [20, 40, 56]) lawnTree(x, y);
        panel(26, 29, 13, 14, "#686574", silver, deep);
        oval(32, 35, 4, 4, "#eee2c5");
        r(32, 32, 1, 4, "#233747");
        dash(32, 35, 3, "#233747");
        for (const x of [12, 46]) ac(x, 31);
    });
}
