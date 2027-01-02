{
    // These blocks all read "dense urban". Show rooflines, courtyards and
    // shop fronts without identifying the businesses or hidden encounters.
    function canopy(x, y, w, color) {
        r(x, y + 1, w, 5, ink);
        for (let u = 1; u < w - 1; u += 3) r(x + u, y, Math.min(3, w - u - 1), 4, u % 2 ? color : bone);
    }
    function glass(x, y, w, h) {
        tile(x, y, w, h, deep);
        for (let u = 2; u < w - 3; u += 5) {
            r(x + u, y + 2, 4, h - 4, slate);
            dash(x + u, y + 2, 4, teal);
            dash(x + u, y + h - 3, 4, "#2f495a");
        }
    }
    function streetTrees(points) {
        return points.map(([x, y]) => ({ x, y, radius: 7, draw: tree }));
    }
    // Left edge, setback, frontage, depth, roof finish, facade.
    const rows = {
        urban_13_dense_house_apt_house: [
            [1, 4, 17, 19, "clay", "g"],
            [19, 1, 25, 26, "smoke", "v"],
            [46, 4, 16, 18, "brick", "g"],
        ],
        urban_14_dense_house_mart_food: [
            [1, 2, 19, 24, "pine", "g"],
            [21, 7, 24, 19, "steel", "a"],
            [46, 2, 16, 24, "red", "a"],
        ],
        urban_23_dense_office_theater: [
            [1, 1, 31, 27, "denim", "v"],
            [32, 6, 30, 20, "plum", "a"],
        ],
        urban_24_dense_bank_house: [
            [2, 3, 36, 21, "stone", "v"],
            [40, 1, 21, 23, "clay", "g"],
        ],
        urban_25_dense_diner_apt: [
            [1, 3, 21, 22, "sea", "a"],
            [28, 2, 34, 25, "brick", "v"],
        ],
        urban_26_dense_club: [
            [1, 8, 14, 18, "night", "v"],
            [15, 1, 34, 26, "grape", "a"],
            [49, 6, 13, 19, "smoke", "g"],
        ],
        urban_27_dense_barber_apt: [
            [1, 4, 20, 18, "red", "a"],
            [21, 2, 20, 24, "sand", "g"],
            [45, 1, 17, 23, "denim", "v"],
        ],
        urban_28_dense_cafe_laundry: [
            [2, 3, 20, 23, "clay", "a"],
            [22, 13, 17, 13, "smoke", "g"],
            [39, 2, 23, 25, "sea", "a"],
        ],
        urban_29_dense_row: [
            [1, 2, 15, 25, "brick", "g"],
            [16, 5, 15, 18, "clay", "g"],
            [31, 5, 15, 18, "steel", "g"],
            [46, 2, 16, 25, "forest", "g"],
        ],
        urban_30_dense_subway: [
            [1, 1, 15, 23, "stone", "g"],
            [16, 9, 24, 18, "steel", "v"],
            [40, 1, 22, 25, "sea", "v"],
        ],
        urban_38_bar_hardware_house: [
            [2, 6, 17, 20, "grape", "a"],
            [20, 9, 23, 14, "smoke", "v"],
            [46, 1, 16, 27, "clay", "g"],
        ],
        urban_39_market_subway_newspaper: [
            [1, 9, 22, 15, "forest", "a"],
            [23, 7, 12, 17, "steel", "g"],
            [35, 2, 27, 26, "stone", "v"],
        ],
    };
    for (const [site, blocks] of Object.entries(rows))
        illustrate("city_building/" + site, () => {
            lot(0, 0, 64, 32, "#43505b");
            dash(0, 31, 64, chalk);
            for (const [x, y, w, h, p, face] of blocks) {
                if (face === "g") {
                    gable(x, y, w, h, p);
                    tile(x + 3, y + 3, 4, 5, deep);
                    dash(x + 4, y + 3, 2, chalk);
                } else {
                    hall(x, y, w, h, p);
                    if (face === "a") canopy(x + 1, y + h - 4, w - 2, inks[p][0]);
                    if (face === "v") glass(x + 3, y + Math.floor(h / 2), w - 6, 6);
                }
                dash(x + Math.floor(w / 2) - 2, 30, 5, silver);
            }
        });
    illustrate("city_building/urban_31_police_station", () => {
        stalls(2, 32, 43, 30);
        hall(1, 2, 61, 27, "denim");
        hall(45, 24, 17, 34, "steel", "w");
        for (const x of [6, 39]) glass(x, 11, 18, 10);
        tile(22, 21, 18, 10, slate);
        dash(23, 22, 16, teal);
    });
    illustrate("city_building/urban_32_fire_station", () => {
        lot(0, 0, 64, 64, pave);
        for (let x = 8; x < 55; x += 13) {
            r(x - 4, 0, 11, 22, tar);
            r(x + 1, 1, 1, 12, gold);
        }
        hall(2, 17, 60, 28, "red", "");
        for (let x = 4; x < 54; x += 13) {
            tile(x, 17, 10, 8, deep);
            for (let i = 1; i < 7; i += 2) dash(x + 1, 17 + i, 8, amber);
            glass(x, 30, 10, 9);
        }
        gable(3, 44, 43, 16, "brick");
        hall(47, 41, 14, 19, "stone", "w");
        r(49, 44, 9, 9, ink);
        r(50, 45, 7, 7, silver);
        r(51, 46, 5, 5, rust);
    });
    illustrate("city_building/urban_33_hotel", () => {
        lot(0, 0, 64, 64, pave);
        gable(3, 3, 57, 18, "clay");
        hall(3, 19, 16, 40, "sand");
        hall(44, 19, 16, 40, "sand");
        for (let y = 29; y < 52; y += 6) for (const x of [6, 47]) dash(x, y, 10, deep);
        tile(23, 24, 17, 19, chalk);
        tile(25, 26, 13, 15, teal);
        dash(26, 27, 10, cold);
        gable(16, 46, 31, 12, "brick");
        canopy(24, 55, 15, rust);
    });
    illustrate("city_building/urban_34_school", () => {
        lot(0, 0, 64, 64, pave);
        hall(6, 8, 53, 18, "brick");
        hall(3, 24, 19, 30, "clay");
        hall(41, 24, 19, 30, "clay");
        r(24, 27, 15, 18, lawn);
        r(29, 41, 5, 23, chalk);
        gable(20, 44, 23, 12, "brick");
        return {
            signs: streetTrees([
                [31, 33],
                [5, 6],
                [59, 6],
            ]),
        };
    });
    illustrate("city_building/urban_36_projects", () => {
        stalls(0, 26, 32, 17);
        for (const y of [2, 44]) {
            hall(2, y, 59, 17, "stone");
            glass(5, y + 4, 50, 8);
            for (let x = 7; x < 54; x += 10) dash(x, y + 14, 6, amber);
        }
        hall(34, 19, 25, 23, "brick", "w");
        return { signs: streetTrees([[25, 22], [6, 22]]) };
    });
    illustrate("city_building/urban_37_office_tower_beehive", () => {
        lot(0, 0, 64, 64, pave);
        hall(2, 3, 59, 36, "denim");
        hall(3, 36, 24, 21, "smoke");
        glass(9, 8, 46, 25);
        dash(10, 20, 44, silver);
        tile(23, 35, 17, 7, slate);
        dash(24, 36, 15, teal);
        return {
            signs: streetTrees([
                [32, 49],
                [40, 49],
                [48, 49],
                [56, 49],
            ]),
        };
    });
    illustrate("city_building/urban_41_library", () => {
        r(27, 45, 10, 19, chalk);
        gable(7, 9, 50, 18, "clay");
        gable(5, 27, 54, 22, "brick");
        for (let x = 12; x < 54; x += 6) r(x, 48, 3, 7, bone);
        hall(19, 14, 26, 32, "sand");
        return {
            signs: streetTrees([
                [6, 6],
                [57, 6],
                [6, 56],
                [56, 56],
            ]),
        };
    });
    illustrate(["city_building/vending_park", "overmap_special/vending_park"], () => {
        r(9, 5, 47, 23, pave);
        r(28, 0, 8, 32, chalk);
        for (const x of [11, 45])
            for (let y = 6; y < 26; y += 7) {
                tile(x, y, 8, 7, cycle([teal, rust, amber], Math.floor(y / 7)));
                dash(x + 2, y + 2, 4, bone);
                dash(x + 2, y + 4, 4, deep);
            }
        for (const x of [5, 58]) for (const y of [7, 24]) tree(x, y);
        for (const x of [23, 39]) r(x, 12, 2, 10, "#b49065");
    });
    // Preserve ordinary town streets, craters and residences above the vault.
    illustrate(
        "overmap_special/Necropolis",
        ({ cells }) => {
            for (const { x, y, key, label } of cells) {
                if (owners.get(key) !== "footprints") continue;
                at(x, y, () => {
                    stalls(0, 0, 32, 11);
                    if (label === "motel") {
                        gable(1, 11, 30, 15, "clay");
                        for (let i = 3; i < 29; i += 5) r(i, 24, 3, 3, teal);
                    } else if (label === "pump station") {
                        tank(10, 19, 8);
                        tank(24, 23, 6);
                        r(0, 11, 32, 2, slate);
                    } else if (label === "church") {
                        gable(0, 9, 32, 17, "stone");
                        if (x === 128) {
                            r(13, 7, 4, 22, bone);
                            r(8, 14, 14, 4, bone);
                        }
                    } else {
                        const p = {
                            bank: "stone",
                            "police station": "denim",
                            "abandoned store": "night",
                            "gardening store": "forest",
                            salon: "grape",
                            "pawn shop": "sand",
                            "furniture store": "smoke",
                            "clothing store": "plum",
                            bar: "brick",
                        }[label];
                        hall(2, 9, 27, 19, p, "n");
                        if (label === "abandoned store") line(5, 12, 23, 24, ink, 2);
                        else canopy(5, 8, 20, inks[p][0]);
                    }
                });
            }
        },
        { include: (key) => owners.get(key) === "footprints" },
    );
}
