// Landscape and route sprites use ground colors and centered joins from the base Dusk set.
{
    const rotating = { rotates: true };
    const rock = "#293640";
    const dirt = "#79674e";
    const shallowWater = "#3a7884";
    const deepWater = "#1b4156";
    const concrete = "#7b9294";
    const cropSoil = "#67583f";
    const grassEdge = "#7c956d";

    function countryRoad(mask, forest, paved) {
        if (forest) woods(1);
        else base();
        roadSurface(mask, paved ? "om_rural_road_small" : "dirt_road");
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
                rotating,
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
        replaceArt(keys, () => countryRoad(mask, forest, false), rotating);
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

    function stream(mask) {
        base();
        routeBand(mask, 6, grassEdge);
        routeBand(mask, 5, shallowWater);
        routeBand(mask, 3, lake);
        if (mask & 8) r(14, 2, 1, 7, teal);
        if (mask & 4) dash(3, 17, 6, teal);
        if (mask & 1) r(17, 23, 1, 6, teal);
    }
    claim("stream", () => stream(9), rotating);
    claim("stream_end", () => stream(1), rotating);
    claim("stream_corner", () => stream(12), rotating);

    function pond(kind) {
        if (kind === "forest") woods(1);
        else base(kind === "bog" ? "#40584b" : meadow);
        const wider = kind === "spring" ? 7 : 13;
        oval(15, 16, wider, 10, grassEdge);
        oval(15, 16, wider - 1, 9, kind === "bog" ? "#395956" : shallowWater);
        oval(16, 16, wider - 3, 7, kind === "bog" ? "#304846" : lake);
        for (const [x, y, width] of [
            [12, 13, 8],
            [10, 18, 4],
            [17, 20, 5],
        ])
            dash(x, y, width, teal);
        if (kind === "bog" || kind === "spring") {
            for (let i = 0; i < 5; i++) {
                const x = 4 + i * 6;
                const y = (i % 2 ? 22 : 9) + rnd(2);
                r(x, y, 1, 4, pine);
                dash(x - 1, y, 2, moss);
            }
        }
    }
    for (const [id, kind] of [
        ["pond_field", "open"],
        ["pond_forest", "forest"],
        ["pond_swamp", "bog"],
        ["natural_spring", "spring"],
    ])
        claim(id, () => pond(kind));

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
        oval(15, 16, 13, 11, shallowWater);
        oval(15, 16, 11, 9, "#bfa779");
        oval(16, 16, 8, 6, "#988a5c");
        dash(12, 11, 6, "#d5bc87");
        dash(19, 18, 3, "#c8b680");
    });

    // The approach keeps the same road edges as a basic street. Only the
    // deck has water on both sides; the bridgeheads are land tiles.
    function bridgeDeck(rail) {
        water();
        r(6, 0, 20, 32, "#183746");
        r(7, 0, 18, 32, slate);
        r(9, 0, 14, 32, tar);
        for (const x of [7, 24]) {
            r(x, 0, 1, 32, concrete);
            for (let y = 3; y < 32; y += 8) r(x, y, 1, 2, bone);
        }
        if (rail) {
            r(12, 0, 8, 32, "#584f4b");
            for (let y = 1; y < 32; y += 4) dash(12, y, 8, "#b88b6a");
            for (const x of [14, 17]) r(x, 0, 1, 32, silver);
        } else {
            for (let y = 1; y < 32; y += 8) r(15, y, 2, 4, gold);
        }
    }
    replaceArt("bridge bridge_road", () => bridgeDeck(false), rotating);
    replaceArt("railroad_bridge", () => bridgeDeck(true), rotating);
    replaceArt(
        "bridgehead_ramp bridgehead_ground",
        () => {
            route(9, "road");
            for (const x of [7, 24]) {
                r(x, 8, 1, 16, concrete);
                for (const y of [9, 14, 19]) r(x, y, 1, 2, silver);
            }
        },
        rotating,
    );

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
        for (let x = 3; x < 32; x += 6) {
            r(x - 1, 0, 4, 32, "#534c38");
            r(x, 0, 2, 32, kind === "hay" ? "#a18c50" : "#506349");
            for (let y = 3; y < 32; y += 7) {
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
        base("#566748");
        for (const x of [5, 16, 27])
            for (const y of [6, 21]) {
                fruitTree(x, y);
            }
    });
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
    claim(group("hay field"), () => cultivars("hay"), rotating);
    for (const [id, sides] of [
        ["farm_lot_wire_straight_v", "w"],
        ["farm_lot_wire_straight_v_open", "w"],
        ["farm_lot_wire_straight_h", "n"],
        ["farm_lot_wire_turn_v", "nw"],
        ["farm_lot_wire_turn_v_open", "nw"],
        ["farm_lot_wire_turn_h", "ne"],
    ]) {
        replaceArt(
            id,
            () => {
                cultivars("crop");
                function fence(x, y, dx, dy) {
                    for (let i = 0; i < 32; i++) {
                        if (id.endsWith("_open") && i >= 12 && i <= 19) continue;
                        r(x + i * dx, y + i * dy, 1, 1, i % 6 === 0 ? chalk : "#83796a");
                    }
                }
                if (sides.includes("w")) fence(2, 0, 0, 1);
                if (sides.includes("n")) fence(0, 2, 1, 0);
                if (sides.includes("e")) fence(29, 0, 0, 1);
            },
            rotating,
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

    claim("cave cave_rat", () => pit(ink, "#62746d", true));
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
    claim("slimepit slimepit_down", () => {
        pit("#4b6441", "#566350", true);
        oval(15, 18, 6, 4, "#657e4d");
        for (const [x, y] of [
            [11, 16],
            [17, 19],
            [22, 17],
        ])
            dash(x, y, 2, moss);
    });
    claim("crater", () => {
        const rock = "#868d89",
            soil = "#8d6545";
        base(meadow);
        for (let k = 0; k < 45; k++) {
            let x = rnd(32),
                y = rnd(32);
            r(x, y, 2, 2, k % 2 ? rock : soil);
        }
        oval(15, 16, 14, 11, deep);
        oval(15, 15, 13, 10, rock);
        oval(15, 16, 11, 9, soil);
        oval(15, 15, 10, 7, "#503e39");
        oval(15, 16, 7, 5, "#302e32");
        for (const [x, y] of [
            [3, 14],
            [11, 6],
            [26, 20],
            [13, 25],
        ])
            dash(x, y, 4, silver);
    });
    claim("rift hellmouth", () => {
        base(rock, 24);
        poly(ink, 6, 0, 19, 0, 25, 10, 21, 19, 24, 32, 11, 32, 9, 24, 13, 16, 5, 8);
        trail(rust, 13, 0, 11, 8, 20, 15, 15, 23, 18, 31);
        trail("#d38a55", 12, 1, 13, 7, 18, 13);
    });

    for (const acid of [false, true]) {
        claim(acid ? "acid_anthill" : "anthill", () => {
            base();
            oval(16, 19, 11, 5, "#453e36");
            oval(16, 17, 9, 5, acid ? "#8f905c" : "#9b7954");
            oval(16, 16, 7, 4, acid ? "#b9af67" : "#bd9668");
            oval(16, 16, 3, 2, ink);
            dash(11, 20, 9, acid ? "#657948" : dirt);
        });
        for (const [id, tint] of [
            ["food", "#8b7555"],
            ["larvae", "#b29175"],
            ["queen", "#956063"],
        ]) {
            claim(
                `${acid ? "acid_" : ""}ants_${id}`,
                () => {
                    route(1, acid ? "acid_ants" : "ants");
                    oval(16, 15, 10, 8, ink);
                    oval(16, 15, 9, 7, acid ? "#636e42" : "#424c51");
                    oval(16, 14, id === "queen" ? 5 : 6, id === "queen" ? 4 : 2, tint);
                    if (id !== "queen") dash(12, 17, 8, tint);
                },
                rotating,
            );
        }
    }

    claim("hive", () => {
        base("#5d5947", 15);
        // A sixteen-pixel honeycomb repeats on both sides of the 32-pixel cell.
        for (let y = -8; y < 40; y += 8) {
            for (let x = -8; x < 40; x += 16) {
                const u = x + (Math.abs(y / 8) % 2 ? 8 : 0);
                poly(
                    "#554737",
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
                    "#936f43",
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
                    "#c49a59",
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
                dash(u - 2, y - 2, 4, "#dfbb78");
            }
        }

        for (let [x, y] of [
            [16, 9],
            [10, 13],
            [22, 13],
            [16, 17],
            [10, 21],
            [22, 21],
        ]) {
            for (let j = -4; j <= 4; j++) {
                const w = 4 - Math.max(0, Math.abs(j) - 1);
                dash(x - w, y + j, w * 2 + 1, ink);
                if (Math.abs(j) < 4) dash(x - w + 1, y + j, 2 * w - 1, gold);
                if (Math.abs(j) < 3) dash(x - w + 2, y + j, 2 * w - 3, "#8a4c22");
            }
        }
    });

    function fungus(stage) {
        base("#566568", 23);
        for (let i = 0; i < 8; i++) {
            const x = 4 + rnd(24);
            const y = 4 + rnd(24);
            oval(x, y, 2, 2, stage === "buds" ? "#a5aba0" : "#8d9b85");
            dash(x - 1, y - 1, 2, "#dad7b5");
        }
        if (stage === "tower") {
            poly(ink, 10, 25, 11, 11, 15, 4, 20, 4, 22, 12, 21, 25);
            poly("#9ca490", 11, 24, 12, 12, 15, 5, 19, 5, 21, 12, 20, 24);
            r(15, 9, 3, 15, "#d6d1b3");
            oval(17, 8, 4, 3, cold);
        } else if (stage === "bloom" || stage === "flowers") {
            for (const [x, y] of [
                [10, 10],
                [21, 14],
                [13, 21],
            ]) {
                oval(x, y + 2, 5, 3, "#586b68");
                oval(x, y, 4, 3, cold);
                dash(x - 2, y, 4, stage === "bloom" ? "#ccafb5" : "#e1d2a4");
            }
        }
    }
    for (const stage of ["tower", "bloom", "buds", "flowers"]) {
        claim(`fungal_${stage}`, () => fungus(stage));
    }

    claim("triffid_field triffid_sprout", () => {
        base("#566e48", 24);
        for (const [x, y] of [
            [8, 9],
            [22, 7],
            [15, 16],
            [8, 24],
            [23, 23],
        ]) {
            oval(x, y, 4, 3, fir);
            oval(x - 1, y - 1, 3, 2, pine);
            dash(x - 1, y - 2, 3, "#c69963");
        }
    });
    claim("triffid_grove triffid_grove_roof triffid_grove_z2 triffid_grove_z3", () => {
        woods(2);
        oval(16, 16, 11, 9, ink);
        oval(16, 15, 9, 8, "#587950");
        oval(15, 13, 7, 5, "#729364");
        dash(11, 12, 9, moss);
        dash(14, 15, 7, fir);
    });
    for (const [suffix, mask] of [
        ["", 15],
        ["n", 8],
        ["e", 2],
        ["s", 1],
        ["w", 4],
        ["en", 10],
        ["nw", 12],
        ["se", 3],
        ["sw", 5],
    ]) {
        claim(
            `triffid_roots${suffix}`,
            () => {
                base(rock, 17);
                routeBand(mask, 7, "#423b3c");
                routeBand(mask, 4, "#534a3e");
                for (const [bit, x, y] of [
                    [8, 15, 0],
                    [2, 31, 15],
                    [1, 15, 31],
                    [4, 0, 15],
                ]) {
                    if (mask & bit) line(x, y, 15, 15, "#988251", 2);
                }
                oval(16, 16, 5, 5, "#6d6148");
                dash(14, 14, 4, "#aa995f");
            },
            rotating,
        );
    }
    claim("triffid_finale triffid_sprout_finale", () => {
        pit("#59483d", "#6d7052");
        oval(16, 16, 6, 4, "#985f52");
        oval(16, 15, 4, 3, "#b87868");
        dash(14, 15, 4, "#d19c80");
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
    claim("ore_vein", () => pit("#6e6258", "#607474"));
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
        claim(`omt_ore_vein_${metal}`, () => {
            base(rock, 26);
            trail("#4d5e61", 3, 26, 10, 19, 17, 14, 17, 9, 26, 3);
            for (const [x, y, size] of [
                [8, 21, 4],
                [14, 15, 4],
                [18, 10, 3],
                [23, 5, 4],
            ]) {
                oval(x, y, size, 2, color);
                dash(x - 1, y - 1, 2, silver);
            }
        });
    }

    // Reserve the pickaxe for access points. Plain drift cells repeat underground.
    function mineRock() {
        base("#2c353b");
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
    claim("urban_subway", () => route(9, "subway"), rotating);
    claim(
        "underground_sub_station sewer_sub_station",
        () => {
            route(9, "subway");
            for (const x of [3, 23]) {
                panel(x, 3, 6, 26, "#5b737b", "#8fa9a6", deep);
                r(x + 3, 6, 1, 20, "#c4ae74");
            }
        },
        rotating,
    );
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
        "small_wooded_trail NatureTrail_1a NatureTrail_1b",
        () => {
            woods(1);
            routeBand(9, 3, dirt);
            routeBand(9, 2, "#a28d63");
        },
        rotating,
    );

    function campsite(wild) {
        if (wild) woods(1);
        else base();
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
    claim("campsite campsite_a survivor_forest_camp", () => campsite(true), rotating);
    claim("campsite_field_biker campsite_field_biker_destroyed", () => campsite(false), rotating);
    function campground() {
        r(0, 0, 64, 64, "#52664e");
        for (const [x, y] of [
            [5, 13],
            [20, 6],
            [32, 10],
            [55, 7],
            [62, 27],
            [14, 26],
            [4, 35],
            [5, 47],
            [19, 61],
            [28, 40],
            [41, 54],
            [55, 44],
            [60, 61],
        ])
            tree(x, y);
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
        claim(keys, () => at(-x, -y, campground), rotating);
    }
    claim(
        "cground_4 cground_4_1 cground_5 cground_5_1",
        () => {
            woods(1);
            routeBand(9, 3, dirt);
            panel(19, 6, 8, 6, "#678180", "#a6bbac", deep);
            panel(5, 21, 8, 6, "#867760", "#c5b084", deep);
        },
        rotating,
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
        "trailhead_shack_z0 trailhead_outhouse_z0 trailhead_shack_z1 trailhead_outhouse_z1 hunting_blind",
        () => {
            woods(1);
            roof(12, 10, 12, 9, "clay");
        },
        rotating,
    );
    claim("nest_dermatik nest_dermatik_roof", () => pit("#625041", "#9d8867", true));

    for (const [id, flavor] of [
        ["island_forest", 1],
        ["island_forest_thick", 2],
        ["island_forest_water", 3],
    ]) {
        claim(id, () => woods(flavor));
    }
    claim("island_field", () => base());
    claim("ranch_camp_17", () => pond("open"));
    claim("cove_shoal", () => {
        water();
        oval(16, 15, 13, 9, shallowWater);
        oval(15, 15, 9, 5, "#7f9785");
        dash(11, 15, 10, "#a8b79f");
    });
    claim("kraken_lair", () => {
        lakeFloor();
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
