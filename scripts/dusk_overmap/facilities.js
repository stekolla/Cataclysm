// Surface identity for utilities, transport, and industrial properties.
{
    const cement = "#898d81",
        approach = "#a9997b",
        earth = "#766854",
        green = "#a6e969",
        cyan = "#69cfff",
        orange = "#f37b47";

    function sign(cx, cy, pattern, palette) {
        const rows = pattern.split("/");
        const points = [];
        rows.forEach((row, y) =>
            [...row].forEach((symbol, x) => {
                if (symbol !== ".") {
                    const color = palette[symbol];
                    if (!color) throw Error("Unknown facility sign color " + symbol);
                    points.push([
                        cx - Math.floor(rows[0].length / 2) + x,
                        cy - Math.floor(rows.length / 2) + y,
                        color,
                    ]);
                }
            }),
        );
        for (const [x, y] of points) {
            dash(x - 1, y, 3, ink);
            r(x, y - 1, 1, 3, ink);
        }
        for (const [x, y, color] of points) dash(x, y, 1, color);
    }

    // Rotating entrances keep signs and raised structures upright on screen.
    function facility(keys, draw, detail) {
        replaceArt(
            keys,
            () => {
                draw();
                if (!detail) return;
                const frames = [];
                let property = grid;
                for (let d = 0; d < 4; d++) {
                    grid = property.map((row) => row.slice());
                    detail(d);
                    frames.push(grid);
                    property = rotate(property);
                }
                return frames;
            },
            { rotates: true, directional: Boolean(detail) },
        );
    }

    function signAt(x, y, pattern, palette) {
        return (direction) => {
            const [cx, cy] = [
                [x, y],
                [y, 31 - x],
                [31 - x, 31 - y],
                [31 - y, x],
            ][direction];
            sign(cx, cy, pattern, palette);
        };
    }

    function entrance(x, y, end, ground = approach) {
        r(x - 4, end, 8, y - end + 1, ground);
        r(x - 4, y - 1, 8, 4, ink);
        dash(x - 3, y, 6, gold);
    }

    function southEntrance(x, y, end = 32) {
        r(x - 4, y, 8, end - y, cement);
        r(x - 4, y - 1, 8, 4, ink);
        dash(x - 3, y, 6, gold);
    }

    // A framed perimeter, its access gap and the two gate posts identify a work yard.
    function yard(w, h, color, { hazard = false, gate = Math.floor(w / 2), north = false } = {}) {
        lot(0, 0, w, h, lawn);
        r(2, 2, w - 4, h - 5, color);
        const front = north ? 4 : h - 5,
            back = north ? h - 2 : 1;
        fence(1, front, 1, back);
        fence(1, back, w - 2, back);
        fence(w - 2, back, w - 2, front);
        for (const [left, right] of [
            [1, gate - 5],
            [gate + 5, w - 2],
        ]) {
            fence(left, front, right, front);
            if (hazard) {
                for (let x = left + 1; x + 2 < right; x += 5)
                    for (let y = 0; y < 3; y++) dash(x + 2 - y, front - 2 + y, 2, gold);
            }
        }
        if (north) entrance(gate, front, 0, cement);
        else southEntrance(gate, front, h);
        for (const x of [gate - 8, gate + 4]) {
            tile(x, front - 3, 4, 6, slate);
            r(x + 1, front - 2, 2, 2, hazard ? cold : gold);
        }
    }

    function apron() {
        base(meadow, 12);
        weatheredGround(16, 17, 13, 12, ["#50634e", "#60664f", "#706c57"]);
        fence(2, 2, 10, 2);
        fence(21, 2, 29, 2);
        fence(2, 2, 2, 28);
        fence(29, 2, 29, 28);
        fence(2, 28, 29, 28);
        entrance(16, 3, 0);
        r(14, 6, 4, 13, approach);
    }

    function beam(x, y, x2, y2, color, width = 1) {
        for (const [dx, dy] of [
            [1, 0],
            [-1, 0],
            [0, 1],
            [0, -1],
        ])
            line(x + dx, y + dy, x2 + dx, y2 + dy, ink, width);
        line(x, y, x2, y2, color, width);
    }

    facility("water_tower_0zl", apron, () => {
        oval(20, 20, 8, 4, "#243e41");
        beam(10, 14, 9, 22, silver, 2);
        beam(22, 14, 21, 22, silver, 2);
        line(11, 16, 20, 22, slate);
        line(21, 16, 11, 22, slate);
        dash(10, 22, 12, silver);
        oval(16, 14, 10, 5, ink);
        r(6, 10, 21, 5, ink);
        oval(16, 14, 9, 4, "#33759a");
        r(7, 10, 19, 5, "#549dbc");
        oval(16, 10, 10, 5, ink);
        oval(16, 10, 9, 4, "#9bc6ce");
        line(9, 12, 22, 8, teal);
        line(10, 8, 22, 12, cold);
        dash(12, 6, 9, cold);
        dash(14, 10, 5, slate);
        dash(15, 9, 3, cold);
    });

    facility(
        "wind_turbine_ground",
        () => {
            base(meadow, 12);
            weatheredGround(16, 20, 11, 8, ["#536850", "#656c54", "#817a60"]);
            r(14, 0, 4, 15, approach);
        },
        () => {
            line(16, 23, 27, 26, "#243e41", 2);
            oval(16, 23, 4, 2, deep);
            dash(14, 23, 5, silver);
            beam(16, 13, 16, 21, silver, 2);
            for (const [x, y] of [
                [13, 5],
                [6, 16],
                [27, 16],
            ]) {
                beam(15, 13, x, y, cold);
                line(15, 13, Math.round((15 + x) / 2), Math.round((13 + y) / 2), bone, 2);
            }
            oval(15, 13, 3, 2, ink);
            oval(15, 13, 2, 1, blue);
        },
    );

    facility("radio_tower radio_tower_1 wasp_tower wasp_tower_1", apron, () => {
        oval(20, 20, 8, 3, "#243e41");
        const feet = [
            [8, 20],
            [16, 16],
            [24, 20],
            [16, 24],
        ];
        feet.forEach(([x, y], i) => {
            beam(x, y, ...feet[(i + 1) % feet.length], slate);
            tile(x - 2, y - 1, 5, 3, silver);
        });
        beam(16, 8, 16, 16, slate);
        for (const x of [8, 24]) {
            beam(16, 8, x, 20, cold);
            line(16, 13, x, 19, teal);
        }
        beam(16, 8, 16, 24, silver);
        dash(12, 13, 9, rust);
        r(16, 3, 1, 7, silver);
        dash(15, 3, 3, red);
    });

    for (const [key, access] of [
        ["2silos", "front"],
        ["2silos_internal", "none"],
        ["2silos_rear_fenced", "fenced"],
        ["2silos_rear_walk", "rear"],
    ]) {
        facility(
            key,
            () => {
                base();
                weatheredGround(16, 20, 14, 11, ["#546651", "#6b6b54", "#837b61"]);
                if (access === "front") {
                    r(12, 0, 7, 23, approach);
                    tile(12, 2, 8, 3, gold);
                } else if (access === "rear") {
                    r(14, 21, 4, 11, approach);
                } else if (access === "fenced") {
                    fence(1, 28, 30, 28);
                }
                dash(7, 24, 16, "#969272");
            },
            () => {
                grainSilo(9, 4);
                grainSilo(22, 8);
            },
        );
    }
    facility(
        "ws_fire_lookout_tower_base",
        () => {
            base(meadow);
            weatheredGround(16, 19, 12, 10, ["#526750", "#626951", "#766d52"]);
        },
        (d) => {
            for (const anchor of [{ x: 7, y: 24 }, { x: 24, y: 16 }]) {
                const { x, y } = turnSiteSign(anchor, d);
                tree(x, y);
            }
            for (const x of [8, 23]) beam(16, 9, x, 25, "#a7825e", 2);
            beam(9, 24, 21, 13, "#c1925f");
            beam(22, 24, 11, 13, "#c1925f");
            for (let y = 14; y < 26; y += 3) dash(14, y, 4, silver);
            panel(6, 7, 20, 10, ...inks.clay);
            r(7, 8, 18, 4, teal);
            poly(ink, 5, 7, 10, 3, 22, 3, 27, 7, 25, 11, 7, 11);
            dash(10, 5, 12, "#dfac70");
            dash(8, 8, 16, "#af7050");
        },
    );
    facility(
        "control_tower_0 airport_support_1",
        () => base(pave),
        () => {
            oval(18, 23, 10, 4, deep);
            tile(9, 22, 14, 5, slate);
            panel(11, 12, 10, 12, ...inks.smoke);
            poly(ink, 6, 10, 9, 5, 23, 5, 26, 10, 23, 16, 9, 16);
            dash(9, 7, 15, cold);
            r(8, 9, 17, 4, teal);
            for (const x of [11, 16, 21]) r(x, 9, 1, 5, deep);
            dash(10, 14, 13, slate);
            r(16, 2, 1, 4, silver);
            dash(15, 2, 3, red);
        },
    );

    const recycling =
        ".......GGG......./......GGGGG....../.....GGG.GGG...../....GGG...GGG.G../....GG.....GGGG../..........GGGGG../.GGGGG.........../.GGGGG........GG./..GGGG.......GGG./.GGG.G........GGG/GGG......G....GGG/GGG.....GG....GGG/.GGGGG.GGGGGGGGG./..GGGG..GGGGGGG../.........G.......";
    const bolt =
        "......YYYYY../.....YYYYY.../....YYYYY..../....YYYY...../...YYYY....../..YYYY......./.YYYYYYYYYYYY/YYYYYYYYYYYY./......YYYYY../.....YYYYY.../....YYYY...../...YYYY....../...YYY......./..YY........./.Y...........";
    const crane =
        ".....Y.............../....YYY............../...YY.YYY............/..YY..Y.YYY........../.YY...Y...YYY......../YYYYYYYYYYYYYYYYYYYYY/YYYYYYYYYYYYYYYYYYYYY/..YYY.YY.........W.../..YYY.YY.........W.../.....YYY.........W.../.....Y.Y.........W.../.....YYY.......W.W.../.....Y.Y.......WWW.../.....YYY............./.....Y.Y............./....YYYYY............/....YYYYY............";
    const radioDish =
        "......WWW....../.....WWWWW...../.B...WWWWW...B./B..B.WWWWW.B..B/B..B.WWWWW.B..B/B..B.WWWWW.B..B/.B...WWWWW...B./...W..WWW..W.../...W.......W.../....WW...WW..../.....WWWWW...../.......W......./.......W......./....WWWWWWW....";

    function loadingRoof(style) {
        base(pave, 10);
        panel(1, 8, 30, 21, ...inks[style]);
        for (const x of [3, 22]) {
            r(x, 0, 7, 9, tar);
            tile(x, 8, 7, 8, slate);
            for (const y of [9, 11, 13]) dash(x + 1, y, 5, silver);
            for (const y of [17, 20, 23, 26]) dash(x, y, 7, deep);
        }
        entrance(16, 8, 0);
        r(6, 11, 20, 17, ink);
    }
    function boxes(cx, cy) {
        for (const [x, y] of [
            [cx - 4, cy - 7],
            [cx - 9, cy + 1],
            [cx + 1, cy + 1],
        ]) {
            tile(x, y, 9, 8, "#d39259");
            dash(x + 1, y + 1, 7, "#ffdb94");
            r(x + 4, y + 1, 2, 3, bone);
            dash(x + 1, y + 6, 7, "#a45a37");
        }
    }
    facility(
        "recyclecenter recyclecenter_1 recyclecenter_2",
        () => loadingRoof("forest"),
        signAt(16, 19, recycling, { G: green }),
    );
    facility(
        "warehouse",
        () => loadingRoof("smoke"),
        () => boxes(16, 19),
    );
    facility(
        "station_radio station_radio_1",
        () => {
            base(pave);
            panel(3, 7, 26, 22, ...inks.denim);
            panel(6, 9, 20, 18, ...inks.steel);
            for (const x of [3, 26]) for (const y of [12, 17, 22]) r(x, y, 3, 3, teal);
            r(7, 10, 18, 17, ink);
            entrance(16, 7, 0);
        },
        signAt(16, 18, radioDish, { W: bone, B: cyan }),
    );
    facility(
        group("construction site").filter((id) => id.startsWith("construction_site")),
        () => {
            yard(32, 32, "#937653", { north: true });
            for (const x of [5, 23]) {
                for (const y of [9, 23]) {
                    r(x, y, 5, 3, "#533f37");
                    dash(x, y, 5, bone);
                }
                for (const y of [14, 17, 20]) r(x, y, 3, 2, "#c19569");
            }
        },
        signAt(16, 15, crane, { Y: gold, W: bone }),
    );
    facility(
        "pwr_sub_s",
        () => {
            yard(32, 32, "#56636a", { north: true });
            for (const x of [4, 21]) {
                tile(x, 7, 7, 16, deep);
                for (const y of [8, 13, 18]) {
                    r(x + 1, y, 5, 4, slate);
                    dash(x + 1, y, 5, silver);
                    dash(x + 1, y + 2, 5, teal);
                }
            }
        },
        signAt(16, 15, bolt, { Y: gold }),
    );
    facility(
        "solar_farm",
        () => {
            yard(32, 32, "#435954");
            for (const y of [9, 17])
                for (const x of [4, 16])
                    for (let j = 0; j < 6; j++) {
                        const left = x + Math.floor((5 - j) / 2);
                        dash(left, y + j, 11, ink);
                        if (j > 0 && j < 5) {
                            dash(left + 1, y + j, 9, j === 1 ? cyan : "#3267ad");
                            for (const offset of [3, 6]) dash(left + offset, y + j, 1, "#84afd8");
                        }
                    }
        },
        signAt(16, 7, ".....Y...../.Y.......Y./...YYYYY.../..YYYYYYY../Y.YYYYYYY.Y/...YYYYY.../.....Y.....", {
            Y: gold,
        }),
    );

    const metro = "WW.....WW/WWW...WWW/WWWW.WWWW/WW.WWW.WW/WW..W..WW/WW.....WW/WW.....WW";
    facility(
        "sub_station",
        () => {
            base(pave);
            r(0, 2, 32, 29, "#737e79");
            dash(0, 29, 32, chalk);
            for (const x of [2, 26]) {
                tile(x, 5, 4, 21, deep);
                for (const y of [8, 17]) r(x + 1, y, 2, 6, pine);
            }
            tile(7, 7, 18, 20, ink);
            for (let row = 0; row < 6; row++)
                dash(
                    13 - Math.floor(row / 2),
                    13 + row * 2,
                    6 + row,
                    row < 2 ? slate : row < 4 ? teal : silver,
                );
            for (const x of [7, 23]) {
                r(x, 10, 2, 16, "#2a7870");
                r(x, 11, 1, 14, blue);
                oval(x + 1, 24, 2, 2, ink);
                oval(x + 1, 24, 1, 1, "#78d994");
            }
            panel(5, 3, 22, 9, ...inks.sea);
            tile(10, 3, 12, 10, "#165190");
            southEntrance(16, 26);
        },
        signAt(16, 8, metro, { W: bone }),
    );

    // Paint continuous ground and perimeter details once, then register each authored cell.
    // These sheets use north-oriented IDs in placement order.
    function facilitySheet(keys, columns, draw, details = {}) {
        const width = 32 * columns;
        const height = 32 * (keys.length / columns);
        grid = blank(width, height);
        seed = hash(keys[0]);
        ox = oy = 0;
        draw(width, height);
        const sheet = grid;
        keys.forEach((id, i) => {
            const x = 32 * (i % columns),
                y = 32 * Math.floor(i / columns);
            facility(
                id,
                () => {
                    grid = sheet.slice(y, y + 32).map((row) => row.slice(x, x + 32));
                },
                details[id],
            );
        });
    }

    const bus =
        ".YYYYYYYYY./YYYYYYYYYYY/YBBYBBYBBBY/YBBYBBYBBBY/YYYYYYYYYYY/YWWYYYYYWWY/YYYYYYYYYYY/.WW.....WW.";
    facilitySheet(
        ["bus_stat_0", "bus_stat_1"],
        2,
        () => {
            r(0, 0, 64, 32, pave);
            r(22, 2, 41, 28, tar);
            for (const x of [25, 35, 45, 55]) {
                line(x - 1, 5, x + 3, 24, chalk);
                tile(x + 2, 8, 6, 15, silver);
                r(x + 3, 10, 4, 9, slate);
                dash(x + 3, 20, 4, gold);
            }
            for (let x = 26; x < 61; x += 6) dash(x, 9, 3, gold);
            panel(1, 4, 22, 25, ...inks.sea);
            tile(2, 23, 19, 6, slate);
            for (let x = 4; x <= 18; x += 4) r(x, 24, 2, 4, teal);
            r(18, 25, 43, 5, deep);
            r(19, 26, 42, 3, "#91b4b0");
            for (let x = 19; x < 61; x += 5) r(x, 26, 1, 3, cold);
            tile(4, 9, 16, 12, ink);
            entrance(16, 5, 0, cement);
            for (const x of [24, 56]) {
                r(x - 4, 0, 8, 4, cement);
                dash(x - 3, 4, 6, gold);
            }
        },
        { bus_stat_0: signAt(12, 14, bus, { Y: gold, B: cyan, W: bone }) },
    );

    facility(
        "roadstop_b",
        () => {
            base(lawn);
            r(4, 0, 24, 11, pave);
            for (const x of [5, 12, 19, 26]) r(x, 2, 1, 8, chalk);
            r(4, 11, 21, 7, cement);
            r(24, 10, 3, 10, cement);
            for (const [x, y] of [
                [7, 14],
                [13, 13],
                [20, 14],
            ]) {
                r(x - 2, y - 1, 6, 3, deep);
                r(x, y - 2, 2, 5, gold);
                r(x - 2, y, 1, 1, bone);
                r(x + 3, y, 1, 1, bone);
            }
            panel(21, 19, 9, 8, ...inks.stone);
            tile(5, 17, 18, 10, "#596c75");
            for (let x = 6; x < 22; x += 4) r(x, 17, 4, 2, x % 8 === 6 ? red : bone);
            entrance(16, 17, 15, cement);
        },
        signAt(14, 23, "W.W.W..WW/W.W.W.WWW/WWWWW.WWW/..W...WWW/..W....WW/..W....WW/..W....WW", {
            W: bone,
        }),
    );

    facility(
        "hangar airport_support_2 airport_support_2_west airport_support_3 airport_support_3_west",
        () => {
            base(pave);
            for (let row = 0; row < 18; row++) {
                const inset = [6, 3, 1][row] ?? 1;
                dash(inset, 2 + row, 32 - 2 * inset, ink);
                if (row > 0)
                    dash(
                        inset + 1,
                        2 + row,
                        30 - 2 * inset,
                        row < 4 ? slate : row < 7 ? teal : row < 11 ? silver : "#809aa8",
                    );
            }
            for (const x of [5, 10, 15, 20, 25]) {
                r(x, 6, 1, 12, slate);
                r(x, 6, 1, 6, cold);
            }
            r(1, 17, 30, 7, ink);
            for (const x of [2, 24]) {
                r(x, 18, 6, 5, slate);
                for (const a of [x + 1, x + 3]) r(a, 18, 1, 5, teal);
            }
            r(15, 23, 2, 9, gold);
            dash(8, 23, 16, gold);
        },
        signAt(
            16,
            20,
            ".....WWWWWWW....../........W........./.......WWW......../.......WWW......../.......WWW......../.....WWWWWWW....../..WWWWWWWWWWWWW.../WWWWWWWWWWWWWWWWW./.......WWW......../.......BBB......../.......WWW......../........W.........",
            { W: bone, B: cyan },
        ),
    );

    function kayak(x, y, color) {
        for (let j = 0; j < 13; j++) {
            const half = j === 0 || j === 12 ? 0 : j < 3 || j > 9 ? 1 : 2;
            dash(x - half, y + j, half * 2 + 1, ink);
            if (half) dash(x - half + 1, y + j, half * 2 - 1, color);
        }
        tile(x - 1, y + 5, 3, 4, deep);
    }
    facility("boat_rental boat_rental_front_walk boat_rental_setback_walk", () => {
        base(lake);
        r(0, 23, 32, 6, "#baa981");
        r(0, 29, 32, 3, lawn);
        for (const x of [6, 17]) {
            r(x, 3, 4, 21, deep);
            for (let y = 4; y < 23; y += 2) dash(x, y, 4, "#d6a271");
        }
        kayak(3, 5, gold);
        kayak(13, 3, red);
        kayak(23, 6, gold);
        kayak(28, 4, red);
        panel(6, 17, 20, 10, ...inks.sea);
        for (let x = 6; x < 26; x += 4) r(x, 16, 4, 4, x % 8 === 6 ? cyan : bone);
        southEntrance(16, 26);
    });

    const lock =
        "...WWWWWW.../..WWWWWWWW../.WW......WW./.WW......WW./.WW......WW./.WW......WW./YYYYYYYYYYYY/YYYYYYYYYYYY/YYYYY..YYYYY/YYYY....YYYY/YYYYY..YYYYY/YYYYY..YYYYY/YYYYYYYYYYYY/YYYYYYYYYYYY";
    facility(
        "small_storage_units small_storage_units_1",
        () => {
            base(pave);
            panel(1, 4, 30, 23, ...inks.steel);
            for (const y of [7, 10, 13, 16]) dash(3, y, 26, deep);
            for (const x of [3, 12, 21]) {
                tile(x - 1, 17, 10, 10, ink);
                r(x, 18, 8, 8, "#cc5e32");
                for (const y of [19, 21, 23]) dash(x, y, 8, "#ffa45f");
                dash(x + 3, 25, 2, bone);
            }
            southEntrance(16, 27);
            grid.reverse();
        },
        signAt(16, 21, lock, { W: bone, Y: gold }),
    );

    const residence =
        "......R....../.....RRR...../....RRRRR..../...RRRRRRR.../..RRRRRRRRR../.RRRRRRRRRRR./..WWWWWWWWW../..WWW...WWW../..WWW...WWW../..WWW...WWW..";
    const shop =
        ".RRWWRRRWWRR./.RRWWRRRWWRR./RRRWWRRRWWRRR/RRRWWRRRWWRRR/.R.WW.R.WW.R./.W.........W./.W.BBBB.WW.W./.W.BBBB.WW.W./.W......WW.W./.WWWWWWWWWWW.";
    for (const [keys, isShop] of [
        [group("empty residential lot"), false],
        [group("empty commercial lot"), true],
    ]) {
        facility(
            keys,
            () => {
                base(lawn, 14);
                if (isShop) {
                    lot(4, 4, 24, 22, cement);
                    stalls(18, 25, 11, 6);
                } else {
                    for (const [x, y] of [
                        [3, 19],
                        [8, 12],
                        [25, 25],
                        [19, 5],
                        [13, 27],
                    ]) {
                        dash(x, y, 3, moss);
                        r(x + 1, y - 1, 1, 2, pine);
                    }
                }
            },
            (d) => {
                if (!isShop)
                    for (const a of [8, 23]) {
                        const { x, y } = turnSiteSign({ x: a, y: 10 }, d);
                        tree(x, y);
                    }
                r(6, 7, 4, 22, ink);
                r(7, 8, 2, 20, bone);
                tile(4, 9, 24, 4, bone);
                for (const x of [13, 23]) r(x, 13, 1, 3, ink);
                tile(10, 15, 17, 12, ink);
                sign(18, 21, isShop ? shop : residence, { W: bone, B: cyan, R: red });
            },
        );
    }

    function boarded(x, y, w, h) {
        tile(x, y, w, h, deep);
        line(x + 1, y + 1, x + w - 2, y + h - 2, "#cb9055", 2);
        line(x + 1, y + h - 2, x + w - 2, y + 1, "#cb9055", 2);
    }
    facility("abstorefront abstorefront_1 abstorefront_2", () => {
        base(lawn);
        lot(0, 0, 32, 27, cement);
        panel(1, 5, 30, 22, ...inks.stone);
        for (let x = 2; x < 28; x += 4) r(x, 6, 4, 4, x % 8 === 2 ? "#bb5949" : "#d7c4a2");
        for (const x of [3, 20]) boarded(x, 11, 9, 6);
        entrance(16, 6, 0);
        for (const x of [3, 12, 26]) dash(x, 26, 3, moss);
    });
    facility(
        "abandonedwarehouse abandonedwarehouse_1 abandonedwarehouse_2 abandonedwarehouse_3 abandonedwarehouse_4",
        () => {
            loadingRoof("smoke");
            for (const x of [3, 22]) boarded(x, 9, 7, 8);
            for (const x of [1, 8, 20, 26]) dash(x, 28, 3, moss);
        },
        () => boxes(16, 19),
    );

    const cars =
        "....CCCCCCCC..../...CBBBCCBBBC.../..CBBBBCCBBBBC../CCCCCCCCCCCCCCCC/CCCCCCCCCCCCCCCW/CC...CCCCCC...CC/...W........W...";
    function wrecks() {
        for (const [x, y, color] of [
            [4, 16, rust],
            [20, 13, slate],
            [10, 19, silver],
            [17, 22, rust],
            [4, 21, slate],
            [21, 19, silver],
        ]) {
            tile(x, y, 8, 5, color);
            dash(x + 1, y + 1, 5, "#60625e");
            r(x + 3, y + 1, 2, 3, deep);
        }
    }
    facility(
        group("small scrap yard", "scrap yard").filter((id) => id.startsWith("smallscrapyard")),
        () => {
            yard(32, 32, "#554a42", { north: true });
            wrecks();
        },
        (direction) => {
            signAt(15, 17, cars, { C: cyan, B: ink, W: bone })(direction);
            signAt(17, 10, cars, { C: orange, B: ink, W: bone })(direction);
        },
    );

    function heaps(colors) {
        for (let i = 0; i < 50; i++) {
            const x = 5 + rnd(21),
                y = 5 + rnd(17);
            r(x, y, 3, 3, deep);
            r(x, y, 2, 2, colors[rnd(colors.length)]);
        }
    }
    const trash =
        ".....WWWW...../....WW..WW..../WWWWWWWWWWWWWW/WWWWWWWWWWWWWW/............../.BB..BBBB..BB./.BB..BBBB..BB./.BB..BBBB..BB./.BB..BBBB..BB./.BB..BBBB..BB./.BB..BBBB..BB./.BB..BBBB..BB./.BB..BBBB..BB./.BBBBBBBBBBBB./..BBBBBBBBBB..";
    const skull =
        "....WWWWWWW..../..WWWWWWWWWWW../.WWWWWWWWWWWWW./WWWWWWWWWWWWWWW/WWWWWWWWWWWWWWW/WWKKKWWWWWKKKWW/WWKKKWWWWWKKKWW/WWKKKWWWWWKKKWW/.WWWWWW.WWWWWW./..WWWW...WWWW../....WWWWWWW..../....W.W.W.W..../.............../.GGG.......GGG./...GGGG.GGGG.../......GGG....../...GGGG.GGGG.../.GGG.......GGG.";
    facility(
        group("dump", "dumpsite"),
        () => {
            yard(32, 32, earth, { north: true });
            heaps(["#60625e", "#795d44", cement, slate, "#575144"]);
        },
        signAt(16, 14, trash, { W: bone, B: cyan }),
    );
    facility(
        "toxic_dump",
        () => {
            yard(32, 32, "#635b43", { hazard: true });
            for (const [x, y] of [
                [9, 9],
                [23, 17],
                [12, 19],
            ]) {
                oval(x, y, 5, 4, pine);
                oval(x, y, 4, 3, "#89ad40");
            }
        },
        signAt(16, 14, skull, { W: bone, G: green, K: ink }),
    );

    replaceArt("derelict_property", () => {
        base(lawn);
        r(7, 8, 18, 17, "#67584b");
        line(7, 8, 7, 22, ink, 2);
        line(7, 8, 19, 8, "#a3896b", 2);
        line(23, 11, 23, 20, "#a3896b", 2);
        heaps([slate, "#82674e", "#766755", "#9b9b89"]);
        for (const [x, y] of [
            [7, 20],
            [13, 24],
            [21, 10],
        ])
            dash(x, y, 3, moss);
        return pineFrames([7, 11], [24, 24]);
    }, { rotates: true, directional: true });

    const robot =
        ".....YY...../.....YY...../.BBBBBBBBBB./.BBBBBBBBBB./BB........BB/BB.WW..WW.BB/BB.WW..WW.BB/BB........BB/.BBBBBBBBBB./.BBBBBBBBBB./...B....B...";
    function bay(x, y, color = silver) {
        tile(x, y, 8, 8, ink);
        for (let dy = 1; dy < 7; dy += 2) dash(x + 1, y + dy, 6, color);
    }
    const westRobot = "robot_recycling_facility_west",
        eastRobot = "robot_recycling_facility_east";
    facilitySheet(
        [westRobot, eastRobot],
        2,
        () => {
            lot(0, 0, 64, 32, pave);
            hall(2, 3, 60, 22, "smoke", "");
            for (const x of [4, 13, 44, 53]) bay(x, 17);
            r(13, 4, 40, 16, ink);
            entrance(20, 4, 0, cement);
            entrance(57, 4, 0, cement);
        },
        {
            [westRobot]: signAt(21, 12, robot, { Y: gold, B: cyan, W: bone }),
            [eastRobot]: signAt(11, 12, recycling, { G: green }),
        },
    );

    facilitySheet(
        ["pump_station_1", "pump_station_2"],
        1,
        (w, h) => {
            yard(w, h, "#435965", { north: true, gate: 11 });
            for (const y of [12, 28, 44]) {
                tank(11, y, 7);
                tile(16, y - 2, 11, 5, cold);
            }
            tile(23, 7, 5, 42, silver);
            hall(14, 35, 14, 17, "steel", "s");
        },
        {
            pump_station_1: signAt(
                16,
                18,
                "......Q....../.....QQQ...../.....QQQ...../....QQQQQ..../...QQQQQQQ.../..QQQQQQQQQ../.QQQQQQQQQQQ./.QQQQQQQQQQQ./QQQQQQQQQQQQQ/QQWWQQQQQQQQQ/QQWWQQQQQQQQQ/.QQWWQQQQQQQ./.QQQWWWQQQQQ./..QQQQQQQQQ../....QQQQQ....",
                { Q: cyan, W: bone },
            ),
        },
    );

    function mill(w, h) {
        yard(w, h, earth, { north: true, gate: 28 });
        for (const y of [6, 32]) {
            hall(6, y, 21, 22, "brick", "");
            bay(13, y + 15);
        }
        hall(40, 6, 17, 16, "steel", "");
        for (const y of [26, 36, 46])
            for (let j = 0; j < 3; j++) {
                tile(38, y + j * 3, 20, 4, "#cd8953");
                dash(39, y + 1 + j * 3, 16, "#f0bd76");
            }
        for (const [x, y] of [
            [21, 25],
            [25, 35],
        ]) {
            tile(x, y - 5, 23, 11, "#a7552e");
            dash(x + 2, y - 3, 19, "#eda967");
            dash(x + 3, y + 2, 15, "#eda967");
            oval(x + 22, y, 5, 5, ink);
            oval(x + 22, y, 4, 4, "#ffda91");
            oval(x + 22, y, 2, 2, "#a7552e");
        }
    }
    for (const prefix of ["lumbermill", "lumberyard"])
        for (const suffix of prefix === "lumbermill" ? ["", "_ocu"] : [""])
            facilitySheet(
                ["0_0", "1_0", "0_1", "1_1"].map((cell) => prefix + "_" + cell + suffix),
                2,
                mill,
            );

    const wheelbarrow =
        "..............TTT......./............TTTTTTT...../..........TTTTTTTTTT..../WW.......TTTTTTTTTTTT.../.WW...OOOOOOOOOOOOOOOOOO/..WW...OOOOOOOOOOOOOOOO./...WW...OOOOOOOOOOOOOO../....WW...OOOOOOOOOOOO.../.....WW...OOOOOOOOOO..../......WWWWWWWWWWWWW...../......W..W.....WWWW...../.....W....W...WW..WW..../....W......W..W....W..../...W........W.W....W..../..............WW..WW..../...............WWWW.....";
    facilitySheet(
        ["landscapingsupplyco_1a", "landscapingsupplyco_1b"],
        2,
        (w, h) => {
            yard(w, h, earth, { north: true, gate: 53 });
            hall(5, 5, 22, 19, "forest", "");
            bay(12, 17);
            for (const x of [31, 41, 51])
                for (const y of [6, 15]) {
                    tile(x, y, 9, 8, deep);
                    oval(x + 4, y + 4, 3, 2, x === 31 ? "#eda967" : x === 41 ? silver : moss);
                }
        },
        {
            landscapingsupplyco_1a: signAt(16, 12, wheelbarrow, {
                O: "#ff632c",
                T: "#deb378",
                W: bone,
            }),
        },
    );

    const helmet =
        ".........YYY........./......YYY.Y.YYY....../....YYYYY.Y.YYYYY..../...YYYYYY.Y.YYYYYY.../...YYYYYY.Y.YYYYYY.../..YYYYYYYYYYYYYYYYY../..YYYYYYYYYYYYYYYYY../YYYYYYYYYYYYYYYYYYYYY/YYYYYYYYYYYYYYYYYYYYY";
    facilitySheet(
        ["public_works_NW", "public_works_NE", "public_works_SW", "public_works_SE"],
        2,
        (w, h) => {
            yard(w, h, "#596671", { gate: 37 });
            hall(5, 5, 24, 19, "steel", "");
            hall(39, 5, 19, 29, "steel", "");
            hall(31, 37, 27, 18, "smoke", "");
            for (const x of [33, 42, 51]) bay(x, 47);
            for (const y of [28, 37]) {
                tile(6, y, 13, 8, slate);
                dash(7, y + 1, 11, silver);
            }
            r(23, 23, 16, 24, ink);
            for (const x of [24, 37]) r(x, 24, 1, 22, bone);
            for (const y of [25, 32, 39]) r(30, y, 2, 4, gold);
        },
        { public_works_NW: signAt(19, 19, helmet, { Y: gold }) },
    );

    for (const keys of [
        ["medium_storage_units_2", "medium_storage_units_1"],
        ["large_storage_units_3", "large_storage_units_2", "large_storage_units_1"],
    ]) {
        facilitySheet(
            keys,
            keys.length,
            (w, h) => {
                yard(w, h, tar, { north: true, gate: w === 64 ? 24 : 48 });
                for (let x = 5; x < w - 5; x += 32) {
                    hall(x, 5, 22, 19, "steel", "");
                    for (let j = 0; j < 3; j++) bay(x + j * 7, 15, amber);
                }
            },
            { [keys[Math.floor(keys.length / 2)]]: signAt(16, 12, lock, { W: bone, Y: gold }) },
        );
    }

    function vendingMachine(x, y, color) {
        at(x - 9, y - 12, () => {
            tile(0, 2, 18, 21, color);
            r(2, 4, 11, 13, ink);
            for (const y of [5, 10])
                for (const dx of [3, 6, 9]) {
                    r(dx, y, 2, 4, [gold, bone, red][dx / 3 - 1]);
                    dash(dx, y + 1, 2, ink);
                }
            tile(13, 6, 4, 8, ink);
            dash(14, 7, 2, green);
            dash(14, 10, 2, bone);
            tile(2, 19, 11, 3, ink);
            dash(3, 19, 9, silver);
        });
    }
    illustrate(
        "city_building/vending_park",
        () => {
            r(6, 3, 52, 24, cement);
            entrance(32, 3, 0, cement);
            return {
                signs: [
                    { x: 19, y: 14, draw: (x, y) => vendingMachine(x, y, red) },
                    { x: 44, y: 14, draw: (x, y) => vendingMachine(x, y, cyan) },
                    { x: 7, y: 24, draw: tree },
                    { x: 56, y: 24, draw: tree },
                ],
            };
        },
        { redraw: true },
    );

    facility(
        "lighthouse_ground",
        () => {
            base(openWater, 20);
            oval(15, 18, 15, 11, "#527f80");
            oval(15, 18, 13, 10, "#b3aa87");
            oval(15, 18, 11, 8, "#787f6b");
            r(12, 24, 7, 8, deep);
            for (const y of [25, 27, 29, 31]) dash(13, y, 5, "#d2a779");
        },
        () => {
            oval(21, 21, 8, 4, "#233a3b");
            for (let y = 7; y < 23; y++) {
                const width = 4 + Math.floor((y - 7) / 7);
                const color = y > 15 && y < 20 ? rust : cold;
                dash(15 - width, y, 2 * width + 1, ink);
                dash(16 - width, y, 2 * width - 1, color);
            }
            oval(15, 22, 7, 3, ink);
            oval(15, 22, 6, 2, cold);
            oval(15, 10, 8, 3, ink);
            oval(15, 10, 7, 2, slate);
            r(10, 5, 11, 6, ink);
            for (const x of [11, 14, 17]) r(x, 6, 2, 4, gold);
            oval(15, 5, 6, 3, ink);
            oval(15, 5, 5, 2, rust);
            dash(13, 4, 5, red);
            r(14, 1, 3, 2, ink);
        },
    );

    // A mine can face any road. Keep the headframe upright and inside its
    // own tile so the adjoining parking lot can be revealed independently.
    facility(
        "mine_entrance",
        () => {
            base();
            weatheredGround(16, 19, 15, 12, ["#535f53", "#5d6056", "#746759"]);
            gable(4, 5, 24, 22, "clay");
        },
        () => {
            for (const side of [-1, 1]) {
                line(15 + side * 4, 6, 15 + side * 12, 26, ink, 4);
                line(16 + side * 4, 6, 16 + side * 12, 26, gold, 2);
            }
            tile(8, 3, 18, 6, amber);
            line(10, 9, 21, 21, gold, 2);
            line(21, 9, 10, 21, gold, 2);
            oval(16, 5, 5, 5, ink);
            oval(16, 5, 3, 3, silver);
            oval(16, 5, 2, 2, deep);
            tile(7, 20, 19, 11, slate);
            r(10, 22, 13, 9, ink);
        },
    );
    // Use a large upright star on one-cell military destinations. Place one
    // smaller star on a public-facing anchor in each larger installation.
    const militaryStar =
        ".......Y......./......YYY....../......YYY....../.....YYYYY...../YYYYYYYYYYYYYYY/.YYYYYYYYYYYYY./..YYYYYYYYYYY../....YYYYYYY..../....YYYYYYY..../...YYYY.YYYY.../...YYY...YYY.../..YY.......YY..";
    facility(
        "bunker",
        () => {
            base();
            weatheredGround(16, 17, 15, 12, ["#50664f", "#646c55", "#76715b"]);
            r(13, 0, 6, 11, "#968a71");
            for (let x of [2, 27])
                for (let y of [4, 24]) {
                    tile(x - 1, y, 5, 5, slate);
                    r(x, y + 1, 3, 2, silver);
                }
            for (let j = 0; j < 15; j++) {
                const a = Math.max(0, 6 - j);
                dash(2 + a, 10 + j, 28 - 2 * a, ink);
                if (j > 0 && j < 14) dash(3 + a, 10 + j, 26 - 2 * a, "#69765e");
            }
            tile(6, 13, 20, 8, deep);
            r(8, 15, 16, 2, ink);
            dash(9, 15, 14, "#a1b3a1");
            r(8, 18, 16, 2, "#899280");
            tile(8, 7, 16, 7, slate);
            for (let x of [9, 20]) {
                r(x, 8, 3, 4, gold);
                dash(x, 9, 3, ink);
                dash(x, 11, 3, ink);
            }
            tile(12, 6, 8, 3, gold);
        },
        signAt(16, 17, militaryStar, { Y: gold }),
    );
    facility(
        "outpost outpost_1",
        () => {
            base();
            weatheredGround(16, 17, 15, 12, ["#516751", "#656d55", "#776e55"]);
            r(13, 0, 6, 17, approach);
            for (const x of [3, 26]) for (const y of [4, 25]) tile(x - 2, y - 2, 6, 6, slate);
            for (const x of [4, 27]) r(x, 8, 1, 16, silver);
            dash(5, 27, 22, silver);
            dash(5, 4, 7, silver);
            dash(20, 4, 7, silver);
            panel(6, 9, 20, 17, ...inks.forest);
            tile(12, 3, 8, 3, gold);
        },
        signAt(16, 17, militaryStar, { Y: gold }),
    );
    const insignia = "....Y..../...YYY.../YYYYYYYYY/.YYYYYYY./..YYYYY../..YY.YY../.YY...YY.";
    const anchors = [
        ["fema_entrance", 16, 16],
        ["mil_barracks", 16, 10],
        ["helipad_ne", 9, 10],
        ["mil_base_5g", 16, 16],
        ["mil_airfield_2_3", 19, 8],
        ["mil_blacksite_1_1", 16, 16],
        ["military_technology_development_center_ground_33", 26, 18],
    ];
    // An insignia may sit on an already directional drawing (e.g. the helipad).
    const originalNames = new Set(anchors.flatMap(([key]) => unique.get(key).fg));
    const originals = new Map();
    for (const [pixels, name] of compiled)
        if (originalNames.has(name)) originals.set(name, JSON.parse(pixels));
    for (const [key, x, y] of anchors) {
        const { fg } = unique.get(key);
        const star = signAt(x, y, insignia, { Y: gold });
        replaceArt(
            key,
            () =>
                seq(4).map((d) => {
                    const frame = Array.isArray(fg) ? originals.get(fg[d]) : turnSiteGrid(originals.get(fg), d);
                    grid = frame.map((row) => row.slice());
                    star(d);
                    return grid;
                }),
            { rotates: true, directional: true },
        );
    }
    replaceArt("fungal_tower", () => {
        fungalGround();
        const cap = "#bf92eb",
            gill = "#ecdcb8",
            stem = "#82c5ba";
        for (const [x, y] of [
            [7, 27],
            [4, 22],
            [23, 28],
            [28, 23],
            [22, 19],
            [10, 19],
        ]) {
            line(15, 21, x, y, "#856a99", 2);
            oval(x, y, 2, 1, cap);
        }
        for (let j = 0; j < 16; j++) {
            const w = 3 + Math.floor((j * j) / 64);
            dash(16 - w, 11 + j, w * 2, ink);
            dash(17 - w, 11 + j, w * 2 - 2, stem);
        }
        for (let j = 0; j < 12; j++) {
            let w = [3, 6, 8, 9, 10, 11, 12, 12, 12, 11, 9, 6][j];
            dash(16 - w, 3 + j, 2 * w, ink);
            if (j && j < 11) dash(17 - w, 3 + j, 2 * w - 2, j < 8 ? cap : gill);
        }
        for (let x of [9, 13, 17, 21]) r(x, 12, 1, 2, "#79568d");
        for (let [x, y] of [
            [10, 8],
            [15, 5],
            [20, 7],
        ])
            r(x, y, 3, 2, cold);
    });
    replaceArt("silo", () => {
        base();
        weatheredGround(16, 16, 15, 14, ["#54674f", "#687262", slate]);
        oval(16, 16, 12, 12, ink);
        oval(16, 16, 11, 11, silver);
        oval(16, 16, 9, 9, deep);
        for (let j = 4; j < 29; j += 4) {
            dash(j, 3, 2, gold);
            dash(j, 28, 2, gold);
        }
        sign(
            16,
            16,
            "....R..../...RRR.../...RRR.../...WWW.../...WWW.../...WWW.../...WWW.../...WWW.../...WWW.../..RWWWR../.RRWWWRR./.RRWWWRR./.R.....R.",
            { R: red, W: cold },
        );
    });
    replaceArt("spider_pit", () => {
        base(meadow);
        weatheredGround(16, 17, 14, 12, ["#536950", "#596354", "#4a514a"]);
        oval(16, 16, 12, 10, ink);
        for (let i = 0; i < 8; i++) {
            let t = (i * Math.PI) / 4;
            line(16, 16, 16 + Math.round(13 * Math.cos(t)), 16 + Math.round(13 * Math.sin(t)), silver);
        }
        for (const w of [5, 10])
            for (let i = 0; i < 8; i++) {
                const p = (j) => [
                    16 + Math.round(w * Math.cos((j * Math.PI) / 4)),
                    16 + Math.round(w * Math.sin((j * Math.PI) / 4)),
                ];
                line(...p(i), ...p(i + 1), silver);
            }
        return uprightFrames([{
            x: 16, y: 16, draw(x, y) {
                oval(x, y, 5, 5, ink);
                r(x - 2, y - 2, 2, 2, red);
                r(x + 2, y - 2, 2, 2, red);
            },
        }]);
    }, { rotates: true, directional: true });
    replaceArt("lab", () => {
        base("#293640");
        panel(3, 3, 26, 26, ...inks.steel);
        tile(6, 6, 20, 20, deep);
        sign(
            16,
            16,
            "....WWWWW..../.....W.W...../.....W.W...../.....W.W...../....W...W..../...W.....W.../..WGGGGGGGW../..WGGGGGGGW../.WGGGWWGGGGW./WGGGGGGGGGGGW/WGGGGGGGGGGGW/.WWWWWWWWWWW.",
            { W: cold, G: "#89ed94" },
        );
    });
}
