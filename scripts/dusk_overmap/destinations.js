// Urban destinations. Draw the approach and building facing north, then stamp
// the same upright sign onto each rotated property.
{
    const colors = {
        ".": ink,
        W: "#fff3d6",
        Y: "#ffcf52",
        R: "#ff6557",
        O: "#ff9736",
        G: "#9ddb59",
        B: "#64c6fa",
        T: "#51e5cc",
        P: "#ff92c7",
        C: "#c67b42",
        S: "#b9cbd6",
        V: "#bf99fc",
    };
    const accent = "#879faa";
    function shrub(x, y) {
        oval(x, y, 2, 2, fir);
        oval(x, y - 1, 2, 1, pine);
        dash(x - 1, y - 2, 2, moss);
    }
    function door(y) {
        r(12, y - 1, 8, 5, ink);
        dash(13, y, 6, gold);
        r(14, y + 2, 4, 2, slate);
    }
    function building(id, style, palette, variant, cover) {
        function wing(x, y, w, h, ...colors) {
            cover(x, y, w, h);
            panel(x, y, w, h, ...colors);
        }
        const [face, lit, shade] = inks[palette];
        if (style === "retail") {
            base(pave);
            r(0, 0, 32, 6, "#757e7c");
            dash(0, 5, 32, chalk);
            r(14, 0, 4, 9, "#bda887");
            const x = variant ? 4 : 3;
            r(x + 2, 11, 33 - 2 * x, 19, deep);
            wing(x, 8, 32 - 2 * x, 20, face, lit, shade);
            for (const u of [x + 2, 21 - x]) {
                tile(u, 9, 9, 6, ink);
                dash(u + 1, 11, 7, teal);
                dash(u + 1, 12, 7, slate);
                r(u + 2, 11, 1, 2, cold);
            }
            for (let i = 0; i < 8; i++) {
                r(4 + i * 3, 6, 3, 5, i % 2 ? lit : bone);
                dash(4 + i * 3, 10, 3, i % 2 ? shade : silver);
            }
            for (const x of [6, 24]) {
                r(x, 17, 2, 7, shade);
                dash(x, 17, 2, lit);
            }
            door(8);
        }
        if (style === "workshop") {
            base(pave);
            r(1, 0, 30, 14, "#5e6c72");
            const trim = variant ? amber : teal;
            r(2, 11, 30, 19, deep);
            wing(1, 10, 30, 19, ...inks[variant ? "smoke" : "steel"]);
            wing(9, 6, 14, 23, ...inks[variant ? "stone" : "denim"]);
            for (const x of [2, 22]) {
                r(x, 0, 8, 17, tar);
                r(x + 1, 0, 6, 8, pave);
                r(x, 8, 8, 10, ink);
                for (let y = 10; y < 17; y += 2) dash(x + 1, y, 6, silver);
                dash(x, 8, 8, trim);
                for (let y = 1; y < 7; y += 3) {
                    r(x, y, 1, 2, gold);
                    r(x + 7, y, 1, 2, gold);
                }
                for (let y = 20; y < 26; y += 2) dash(x + 1, y, 6, deep);
            }
            r(14, 0, 4, 8, "#ac9c7e");
            door(8);
            if (id === "s_gas")
                for (const a of [3, 23]) {
                    tile(a, 1, 6, 5, rust);
                    dash(a + 1, 2, 4, bone);
                }
        }
        if (style === "medical") {
            base(lawn);
            r(8, 0, 16, 14, pave);
            r(11, 0, 10, 12, "#849391");
            r(14, 0, 4, 13, "#ccc6a6");
            r(3, 12, 29, 17, deep);
            wing(2, 10, 28, 17, "#89aaa6", cold, "#4e767f");
            for (const x of [1, 23]) {
                wing(x, 4, 8, 25, "#b6cfbf", bone, "#719495");
                r(x + 1, 6, 6, 3, deep);
                dash(x + 2, 7, 4, teal);
                r(x + 2, 11, 4, 14, deep);
                for (let y = 12; y < 25; y += 4) r(x + 3, y, 2, 3, blue);
                if (variant) shrub(x + 4, 3);
            }
            r(9, 8, 14, 5, ink);
            r(9, 8, 14, 3, teal);
            dash(10, 8, 12, cold);
            door(10);
        }
        if (style === "offices") {
            base(lawn);
            const x = variant ? 5 : 1;
            r(14, 0, 4, 10, "#b1a287");
            r(x + 2, 10, 33 - 2 * x, 21, deep);
            wing(x, 8, 32 - 2 * x, 21, ...inks[variant ? "smoke" : "denim"]);
            for (let y = 10; y < 28; y += 4) {
                r(x + 1, y, 30 - 2 * x, 3, ink);
                for (let u = x + 2; u < 29 - x; u += 4) {
                    dash(u, y, 3, blue);
                    dash(u, y + 1, 3, slate);
                }
            }
            for (const u of [x + 2, 29 - x]) shrub(u, 5);
            r(10, 6, 12, 7, ink);
            dash(11, 6, 10, accent);
            door(8);
        }

        if (style === "dining") {
            base(lawn);
            r(1, 0, 30, 16, "#938772");
            r(14, 0, 4, 13, "#cab392");
            for (const x of [6, 25]) {
                oval(x, 5, 4, 4, deep);
                oval(x, 4, 3, 3, variant ? pine : rust);
                dash(x - 2, 3, 5, variant ? moss : amber);
                r(x, 2, 1, 5, bone);
            }
            wing(3, 10, 26, 19, ...inks[palette]);
            r(2, 9, 28, 4, ink);
            dash(3, 9, 26, bone);
            dash(3, 10, 26, variant ? moss : red);
            for (const x of [5, 24]) {
                r(x, 14, 3, 11, ink);
                for (let y = 15; y < 25; y += 4) r(x, y, 2, 2, gold);
            }
            door(10);
        }
        if (style === "civic") {
            seed = 96;
            base(pave);
            base(lawn);
            r(9, 0, 14, 10, "#959c90");
            for (let y = 2; y <= 6; y += 2) {
                dash(8, y, 16, ink);
                dash(8, y - 1, 16, silver);
            }
            r(3, 13, 29, 18, deep);
            wing(1, 11, 30, 18, slate, silver, deep);
            for (const x of [3, 25]) {
                r(x, 15, 4, 10, ink);
                for (let y = 16; y <= 22; y += 3) r(x + 1, y, 2, 2, teal);
            }
            wing(7, 7, 18, 23, "#647681", cold, deep);
            r(5, 7, 22, 6, ink);
            for (const x of [6, 10, 20, 24]) {
                r(x, 8, 2, 5, silver);
                r(x, 8, 1, 5, bone);
            }
            dash(5, 13, 22, silver);
            dash(5, 14, 22, ink);
            r(12, 7, 8, 6, ink);
            dash(13, 8, 6, gold);
            r(14, 10, 4, 2, slate);
            tile(9, 15, 14, 14, deep);
        }
        if (style === "superstore") {
            base(pave);
            r(14, 0, 4, 9, "#bda887");
            for (let a of [1, 21]) {
                r(a, 0, 10, 7, deep);
                for (let u = a; u <= a + 9; u += 3) r(u, 0, 1, 6, chalk);
            }
            wing(1, 9, 30, 20, ...inks[palette]);
            for (let x = 1; x < 31; x += 3) r(x, 8, 3, 4, x % 2 ? bone : variant ? amber : moss);
            for (let x of [3, 24])
                for (let y = 14; y < 27; y += 4) {
                    r(x, y, 5, 3, ink);
                    dash(x + 1, y, 3, teal);
                }
            door(8);
            if (id === "home_improvement") {
                wing(1, 9, 30, 21, ...inks.smoke);
                r(1, 8, 30, 5, ink);
                r(2, 8, 28, 3, amber);
                dash(2, 8, 28, gold);
                for (let x of [3, 24]) {
                    r(x, 13, 5, 15, deep);
                    for (let y = 14; y < 28; y += 3) dash(x, y, 5, silver);
                }
                door(8);
            }
        }
        if (id === "cs_market_small") {
            base(lawn);
            r(0, 0, 32, 5, "#788481");
            dash(0, 4, 32, chalk);
            r(14, 0, 4, 10, "#bda887");
            r(8, 10, 20, 20, deep);
            wing(6, 9, 20, 19, ...inks.sand);
            for (let x = 4; x < 28; x += 3) {
                r(x, 7, 3, 5, x % 2 ? bone : amber);
                dash(x, 11, 3, x % 2 ? silver : rust);
            }
            for (let x of [3, 25]) {
                tile(x, 13, 4, 8, inks.clay[0]);
                dash(x + 1, 14, 2, moss);
                dash(x + 1, 16, 2, red);
                dash(x + 1, 18, 2, gold);
            }
            door(8);
        }
        if (style === "resale") {
            seed = 321 + ["s_thrift", "pawn", "s_antique"].indexOf(id);
            const walk = "#b6a383";
            function windowBay(x, y, w, h) {
                tile(x, y, w, h, ink);
                r(x + 1, y + 1, w - 2, h - 2, slate);
                dash(x + 1, y + 1, w - 2, blue);
                r(x + 2, y + 2, 1, h - 3, teal);
                dash(x, y + h - 1, w, lit);
            }
            base(pave);
            r(0, 0, 32, 6, "#76807c");
            dash(0, 5, 32, chalk);
            r(13, 0, 6, 11, walk);
            r(5, 10, 24, 20, deep);
            wing(4, 10, 24, 18, face, lit, shade);
            for (let x of [2, 21]) {
                tile(x, 5, 9, 14, shade);
                r(x + 1, 6, 7, 2, lit);
                dash(x + 2, 6, 5, face);
                windowBay(x + 1, 8, 7, 8);
                r(x + 4, 9, 1, 6, ink);
                dash(x + 1, 12, 7, ink);
            }
            for (let x of [5, 25]) r(x, 19, 2, 7, lit);
            r(11, 8, 10, 5, ink);
            door(8);
        }
        if (style === "hall" || style === "theater") {
            seed = 621;
            base(pave);
            r(11, 0, 10, 11, shade);
            r(13, 0, 6, 11, face);
            for (const x of [11, 20]) r(x, 0, 1, 9, lit);
            for (let j = 0; j < 23; j++) {
                const inset = [10, 6, 4, 3, 2, 1, 1, 0, 0, 0, 0, 0][Math.min(j, 22 - j)];
                cover(inset, 8 + j, 32 - inset * 2, 1);
                dash(inset, 8 + j, 32 - inset * 2, ink);
                if (j > 0 && j < 22) dash(inset + 1, 8 + j, 30 - inset * 2, lit);
                if (j > 1 && j < 21) dash(inset + 3, 8 + j, 26 - inset * 2, shade);
                if (j > 3 && j < 19) dash(inset + 5, 8 + j, 22 - inset * 2, face);
            }
            for (const x of [2, 28]) {
                r(x, 16, 2, 7, ink);
                for (const y of [16, 19, 22]) dash(x, y, 2, bone);
            }

            if (style === "theater") {
                for (let y = 0; y < 8; y++) {
                    const x = [12, 9, 6, 4, 3, 3, 4, 6][y];
                    cover(x, y + 3, 32 - 2 * x, 1);
                    dash(x, y + 3, 32 - 2 * x, ink);
                    if (y > 0 && y < 7) dash(x + 1, y + 3, 30 - 2 * x, face);
                }
                for (let x of [5, 8, 11, 14, 16, 19, 22, 25])
                    r(x, Math.floor(Math.abs(15 - x) / 3) + 4, 2, 2, bone);
                dash(6, 10, 20, lit);
            } else {
                tile(8, 5, 16, 8, face);
                dash(9, 6, 14, bone);
                dash(9, 10, 14, lit);
            }
            door(8);
        }
        if (["service", "garden", "market", "office"].includes(style)) {
            const garden = style === "garden",
                wide = style === "market";
            base(garden || style === "office" ? lawn : pave);
            const x = wide ? 2 : style === "office" ? 5 : 4;
            if (!garden && style !== "office") {
                r(0, 0, 32, 5, "#767f7c");
                dash(0, 4, 32, chalk);
            }
            r(14, 0, 4, 10, "#bda887");
            r(x + 2, 11, 32 - 2 * x, 20, deep);
            wing(x, 9, 32 - 2 * x, 21, face, lit, shade);
            for (const a of [x + 2, 25 - x]) {
                tile(a, 10, 5, 4, deep);
                dash(a + 1, 11, 3, blue);
            }
            if (wide) {
                const step = style === "market" ? 4 : 3;
                for (let a = x; a < 32 - x; a += step) {
                    const w = Math.min(step, 32 - x - a);
                    r(a, 7, w, 4, (a - x) % (step * 2) ? bone : lit);
                    dash(a, 10, w, shade);
                }
                for (let a of [4, 24])
                    for (let j = 15; j < 26; j += 4) {
                        r(a, j, 4, 3, ink);
                        dash(a, j, 4, teal);
                    }
            }
            if (style === "office") {
                for (const a of [2, 25]) {
                    wing(a, 14, 5, 12, face, lit, shade);
                    for (let j = 16; j < 25; j += 3) dash(a + 1, j, 3, teal);
                }
            }
            if (garden || style === "office")
                for (const a of [5, 26]) {
                    oval(a, 5, 4, 3, fir);
                    oval(a - 1, 4, 3, 2, pine);
                }
            if (style === "service" || style === "garden") {
                for (const a of [6, 23]) {
                    r(a, 14, 3, 12, deep);
                    for (let j = 15; j < 26; j += 4) r(a, j, 2, 3, garden ? moss : teal);
                }
            }
            r(12, 7, 8, 6, ink);
            dash(13, 8, 6, gold);
            r(14, 10, 4, 2, slate);
            tile(9, 13, 14, 15, deep);
            if (id === "animalpound") {
                for (const u of [2, 24]) {
                    tile(u, 11, 6, 17, slate);
                    for (let a = u + 1; a < u + 6; a += 2) r(a, 12, 1, 15, silver);
                }
            }
            if (id === "animalshelter") {
                for (const u of [2, 25]) {
                    wing(u, 12, 5, 14, ...inks.forest);
                    r(u + 1, 16, 3, 8, deep);
                }
            }
            if (id === "cs_car_dealership") {
                for (const x of [2, 7, 21, 26]) {
                    r(x, 0, 4, 6, ink);
                    r(x + 1, 1, 2, 4, x % 2 ? red : blue);
                    dash(x + 1, 2, 2, slate);
                }
            }
            if (id === "cs_car_showroom") {
                for (const u of [3, 24]) {
                    tile(u, 11, 5, 17, teal);
                    for (let a = 13; a < 26; a += 4) dash(u + 1, a, 3, blue);
                }
            }
            if (id === "s_daycare") {
                for (const x of [5, 23])
                    for (let y = 13; y < 26; y += 4) r(x, y, 4, 3, [red, gold, blue, moss][(y - 13) / 4]);
            }
            if (id === "mortuary") {
                for (const x of [3, 25]) {
                    r(x, 9, 4, 18, ink);
                    r(x + 1, 10, 2, 16, silver);
                }
            }
        }
    }
    // List ground-floor variants explicitly. Roofs, lower floors and multi-cell complexes
    // keep their existing art. The first ID supplies the seed for the shared drawing.
    // The signboard stays horizontal, even on a side-facing facade.
    function destination(keys, style, palette, variant, boardWidth, boardHeight, sign) {
        const id = asList(keys)[0];
        const rows = sign.split("/");
        const h = rows.length,
            w = rows[0].length;
        if (rows.some((row) => row.length !== w || [...row].some((c) => !colors[c])))
            throw Error("Invalid sign: " + id);
        replaceArt(
            keys,
            () => {
                const { mask, cover } = roofMask();
                building(id, style, palette, variant, cover);
                const outline = maskEdge(mask);
                for (const key of asList(keys)) heightMasks.set(key, { mask, outline, chevron: true });
                let property = grid,
                    cx = 16,
                    cy = style === "civic" ? 22 : style === "medical" || style === "dining" ? 21 : 20;
                const directions = [];
                for (let d = 0; d < 4; d++) {
                    grid = property.map((row) => row.slice());
                    if (boardWidth)
                        tile(
                            cx - Math.floor(boardWidth / 2),
                            cy - Math.floor(boardHeight / 2),
                            boardWidth,
                            boardHeight,
                            deep,
                        );
                    if (style !== "hall" && style !== "theater") {
                        const half = id === "s_laundromat" ? 10 : 7;
                        r(cx - half, cy - 6, half * 2 + 1, 13, ink);
                    }
                    const x = cx - Math.floor(w / 2),
                        y = cy - Math.floor(h / 2);
                    r(x - 1, y - 1, w + 2, h + 2, ink);
                    rows.forEach((row, j) => [...row].forEach((c, i) => (grid[y + j][x + i] = colors[c])));
                    directions.push(grid);
                    property = property[0].map((_, i) => property.map((row) => row[31 - i]));
                    [cx, cy] = [cy, 31 - cx];
                }
                return directions;
            },
            { rotates: true, directional: true },
        );
    }
    const robot =
        "......Y....../......S....../.SSSSSSSSSSS./.S.........S./SS..TT.TT..SS/SS..TT.TT..SS/SS.........SS/.S..SSSSS..S./.S.........S./.SSSSSSSSSSS.";
    const briefcase =
        "....CCCCC..../....C...C..../CCCCCCCCCCCCC/CCCCCCCCCCCCC/CCCCCCCCCCCCC/.....WWW...../CCCCCWWWCCCCC/CCCCCCCCCCCCC/CCCCCCCCCCCCC/CCCCCCCCCCCCC";
    const book =
        ".WWWW...WWWW./WWWWWW.WWWWWW/WWWWWW.WWWWWW/WWWWWW.WWWWWW/WWWWWW.WWWWWW/WWWWWW.WWWWWW/WWWWWW.WWWWWW/W....W.W....W/.BBBB...BBBB./.....BBB.....";
    const hammer =
        "....SSSS......./...SSSSSS...SS./..SSSSSSSSSSSS./.SSS.SSSSSSSSS./SS...OOO....SS./.....OOO......./.....OOO......./.....OOO......./.....OOO......./.....OOO......./.....OOO......./.....OOO.......";
    const note =
        "..........TTTT/......TTTTTTTT/......TTTTTTTT/...TTTTTTTTTTT/...TT.....TTT./...TT.....TTT./...TT.....TTT./...TT.....TTT./...TT...TTTTT./TTTTT...TTTTT./TTTTT....TT.../TTTTT....TT.../.TTT..........";
    const shirt =
        "...BBB...BBB.../..BBBB...BBBB../.BBBBBB.BBBBBB./BBBBBBBBBBBBBBB/BBBBBBBBBBBBBBB/WW.WWWWWWWWW.WW/...WWWWWWWWW.../...BBBBBBBBB.../...BBBBBBBBB.../...BBBBBBBBB.../...BBBBBBBBB.../...BBBBBBBBB...";
    const cart =
        "RR............./.RR............/..SSSSSSSSSSSSS/..SSSSSSSSSSSS./...SSSSSSSSSSS./...SSSSSSSSSS../....SSSSSSSSS../...SS........../...SSSSSSSSSS../.............../....RR.....RR../....RR.....RR..";
    destination(
        "bank bank_1",
        "civic",
        "sand",
        true,
        13,
        13,
        "......GGG..../...GGGGGGGGG./...GGGGGGGGG./.GGG......GGG/.GGG........./.GGG........./...GGGGGGG.../.......GGGGG./.......GGGGG./GGG......GGG./.GGGGGGGGG.../.GGGGGGGGG.../....GGG......",
    );
    destination(
        "post_office post_office_1",
        "civic",
        "denim",
        false,
        15,
        12,
        "WWWWWWWWWWWWWWW/.WWWWWWWWWWWWW./W..WWWWWWWWW..W/WWW..WWWWW..WWW/WWWWW..W..WWWWW/WWWWWWW.WWWWWWW/WWWWWWWWWWWWWWW/WWWWWWWWWWWWWWW/WWWWWWWWWWWWWWW/WWWWWWWWWWWWWWW",
    );
    destination("s_library s_library_1 s_library_2", "civic", "steel", true, 15, 14, book);
    destination(
        "art_gallery",
        "civic",
        "grape",
        true,
        17,
        13,
        "YYYYYYYYYYYYYYY/Y.............Y/Y.........WWW.Y/Y....W....WWW.Y/Y..WWWW.......Y/Y..WWWW.......Y/Y.TTTTTT..TTT.Y/YTTTTTTTTTTTTTY/YTTTTTTTTTTTTTY/YYYYYYYYYYYYYYY",
    );
    destination(
        "s_restaurant_coffee s_restaurant_coffee_1 s_restaurant_coffee_2",
        "dining",
        "brick",
        true,
        15,
        15,
        "....S..S...../..SS..S....../....S..S...../....S..S...../............./CCCCCCCCCWWW./WWWWWWWWW..WW/WWWWWWWWW..WW/.WWWWWWWWWWW./.WWWWWWW...../.WWWWWWW...../..WWWWW....../WWWWWWWWWWW..",
    );
    destination(
        "s_pizza_parlor s_pizza_parlor_1",
        "dining",
        "red",
        false,
        15,
        15,
        "....CCCCC..../.CCCCCCCCCCC./CWWWWWWWWWWWC/CWWWWWWWWWWWC/.WWWRRWWWWWW./.WWWRRWWRRRW./..WWWWWWRRR../..WWRRWWWWW../....RRWWW..../.....WWW...../.....WWW...../.....WWW...../......W......",
    );
    destination(
        "icecream_shop",
        "dining",
        "linen",
        true,
        13,
        14,
        "....PPPP..../...PWWWPP.../...PWWWPP.../.PPWWPPPPPP./.PPPPPPPPPP./PPPPPPPPPPPP/...CCCCCC.../...CCCCCC.../...CCCCCC.../....CCCC..../....CCCC..../....CCCC..../.....CC.....",
    );
    destination(
        "s_teashop s_teashop_1",
        "dining",
        "pine",
        true,
        15,
        13,
        "......WW......./.......WW....../......WW......./.............../.....GGGG....GG/.GG.GGGGGG..GGG/G..GGGGGGGGGGG./G..GGGGGGGGGG../.GGGGGGGGGGG.../...GGGGGGGGG.../....GGGGGGG..../.....GGGGG.....",
    );
    destination(
        "s_restaurant_fast s_restaurant_fast_1",
        "dining",
        "sun",
        true,
        15,
        13,
        "....YYYYYYY..../...YYYYYYYYY.../...YYYYYYYYY.../.YYYYYYYYYYYYY./.YYYYYYYYYYYYY./GGGGGGGGGGGGGGG/GGGGGGGGGGGGGGG/.CCCCCCCCCCCCC./CCCCCCCCCCCCCCC/.YYYYYYYYYYYYY./.YYYYYYYYYYYYY./.YYYYYYYYYYYYY.",
    );
    destination(
        "s_restaurant s_restaurant_foodplace s_restaurant_2 s_restaurant_3 s_restaurant_1",
        "dining",
        "clay",
        false,
        15,
        15,
        "S.S.S......SS/S.S.S.....SSS/S.S.S....SSSS/S.S.S....SSSS/SSSSS....SSSS/.SSS.....SSSS/..SS.....SSSS/..CC.......CC/..CC.......CC/..CC.......CC/..CC.......CC/..CC.......CC",
    );
    destination(
        "cs_internet_cafe",
        "dining",
        "sea",
        true,
        15,
        12,
        "SSSSSSSSSS...../SBBBBBBBSS...../SBBBBBBBSS...../SBBBBBBBSS...../SSSSSSSSSS.OOO./....S......O..O/....S......O..O/.SSSSSSS...OOOO/..........OOOO./..........OOOO./........OOOOOOO",
    );
    destination(
        "animalshelter",
        "garden",
        "forest",
        false,
        19,
        15,
        "..YY.YY........../..YY.YY...RR.RR../YY.....YYRRRRRRR./YY..Y..YYRRRRRRR./...YYY....RRRRR../..YYYYY....RRR.../.YYYYYYY....R..../.YYYYYYY........./..YY.YY..........",
    );
    destination(
        "s_daycare",
        "garden",
        "grape",
        false,
        19,
        15,
        "....YYYYYYY..../....Y....YY..../....YY..Y.Y..../....Y.....Y..../....Y.YY.YY..../....YYYYYYY..../.............../RRRRRRR.BBBBBBB/R...RRR.B....BB/R.RR.RR.B.BBBBB/R...RRR.B.BBBBB/R....RR.B....BB/RRRRRRR.BBBBBBB",
    );
    destination(
        "s_arcade",
        "hall",
        "grape",
        true,
        0,
        0,
        "..VVVVVVVVVV./..VWWWWWWWWV./..VVVVVVVVVV./...V......V../...VBBBBBBV../...VBBBBBBV../...V......V../..VVVVVVVVV../.VWWVVVWVVWV./.VVVVVVVVVVV./..VV......V../..VV......V../..VVVVVVVVV..",
    );
    destination(
        "lancenter lancenter_1",
        "hall",
        "steel",
        true,
        0,
        0,
        "WWWWWWW.WWWWWWW/WBBBBBW.WBBBBBW/WBBBBBW.WBBBBBW/WBBBBBW.WBBBBBW/WWWWWWW.WWWWWWW/...W.......W.../.WWWWW...WWWWW./...Y.......Y.../...Y..YYY..Y.../...YYYYYYYYY.../......YYY......",
    );
    destination(
        "bowling_alley",
        "hall",
        "denim",
        true,
        0,
        0,
        ".....WWW....../.....WWW....../.....WWW....../.....RRR....../.....WWW....../....WWWWW...../....WWWW.VVVV./....WWWW.VVVV./....WW..V.V..V/....WW..VVVVVV/.....W..VVVVVV/.....W..VVVVVV/.........VVVV.",
    );
    destination(
        "cs_car_dealership",
        "market",
        "denim",
        false,
        19,
        15,
        ".YYYYY...RRRRR./YY...YY.RR...RR/YYYYYYYYRRRRRRR/YY...........RR/...BBBBBBBBB.../..BB.......BB../.BBBBBBBBBBBBB./.BYYBBBBBBBYYB./.BBBBBBBBBBBBB./..BB.......BB..",
    );
    destination(
        "cs_car_showroom",
        "market",
        "steel",
        true,
        15,
        15,
        "...........B.../...BBBBBB..BB../..BB....BB.B.../.BB......BB..../BBBBBBBBBBBBB../BYYBBBBBBBYYB../BBBBBBBBBBBBB../.BB.......BB.../.............../BBBBBBBBBBBBB..",
    );
    destination(
        "office_doctor office_doctor_1 office_doctor_2",
        "medical",
        "sea",
        false,
        13,
        15,
        ".....WWW...../.....WWW...../.....WWW...../.....WWW...../.....WWW...../WWWWWWWWWWWWW/WWWWWWWWWWWWW/WWWWWWWWWWWWW/.....WWW...../.....WWW...../.....WWW...../.....WWW...../.....WWW.....",
    );
    destination(
        "veterinarian",
        "medical",
        "pine",
        true,
        18,
        12,
        "..YY.YY.....WW../..YY.YY.....WW../YY.....YY...WW../YY..Y..YY.WWWWWW/...YYY....WWWWWW/..YYYYY.....WW../.YYYYYYY....WW../.YYY.YYY....WW..",
    );
    destination(
        "mortuary",
        "office",
        "night",
        false,
        15,
        15,
        "...CCCCCC.../..CCCCCCCC../.CCCC..CCCC./CCCCC..CCCCC/CC........CC/CCCCC..CCCCC/.CCCC..CCCC./.CCCC..CCCC./..CCC..CCC../..CCCCCCCC../...CCCCCC.../...CCCCCC...",
    );
    destination("office_cubical_1", "offices", "steel", false, 13, 12, briefcase);
    destination("small_office", "offices", "stone", true, 13, 12, briefcase);
    destination(
        "s_antique",
        "resale",
        "plum",
        false,
        15,
        16,
        "..CCCCCCC../.CCCWWWCCC./.CCWW.WWCC./.CCW..WWCC./.CCWW.WWWC./.CCCWWWCCC./..CCCCCCC../...C.Y.C.../...C.Y.C.../...CYYYC.../...C.Y.C.../..YYYYYYY..",
    );
    destination(
        "pawn pawn_1 pawn_pf",
        "resale",
        "clay",
        true,
        15,
        14,
        "......YY......./.....YYYY....../..YYYYYYYYYY.../..Y....Y...Y.../.YYY...Y..YYY../YYYYY..Y.YYYYY./YY.YY..Y.YY.YY./YYYYY..Y.YYYYY./.YYY..YYY.YYY../.....YYYYY...../.....YY.YY...../.....YYYYY...../......YYY......",
    );
    destination("s_thrift", "resale", "pine", false, 15, 14, shirt);
    destination(
        "s_pharm s_pharm_1",
        "retail",
        "sea",
        true,
        15,
        15,
        "........RRRR./.......RRRRRR/......RRRRRRR/......RRRRRRR/.....RRRRRRRR/....W.RRRRRR./..WWWW.RRRR../.WWWWWW.R..../WWWWWWWW...../WWWWWWW....../WWWWWWW....../WWWWWW......./.WWWW........",
    );
    destination("s_robotics_showroom", "retail", "brick", false, 15, 13, robot);
    destination(
        "bakery",
        "retail",
        "clay",
        true,
        15,
        11,
        "...YYYYYYYYY.../.YYYYYYYYYYYYY./.YYYYYYYYYYYYY./YYYYY..Y..Y.YYY/YYYY.YY.YY.YYYY/YYYY.YY.YY.YYYY/YYYYYYYYYYYYYYY/YYYYYYYYYYYYYYY/YYYYYYYYYYYYYYY/.YYYYYYYYYYYYY.",
    );
    destination("s_hardware s_hardware_1 s_hardware_2 s_hardware_3", "retail", "smoke", true, 15, 15, hammer);
    destination("s_music", "retail", "grape", false, 15, 14, note);
    destination(
        "s_clothes s_clothes_1 s_clothes_2 s_clothes_3 s_clothes_4 s_clothes_5 s_clothes_6",
        "retail",
        "plum",
        true,
        15,
        14,
        shirt,
    );
    destination("s_bookstore s_bookstore_1 s_bookstore_2", "retail", "pine", true, 15, 14, book);
    destination(
        "s_electronics s_electronics_1 s_electronics_2",
        "retail",
        "steel",
        false,
        17,
        14,
        "SSSSSSSSSSSSSSS/S.............S/S.BBBBBBBBBBB.S/S.BBBBBBBBBBB.S/S.BBBBBBBBBBB.S/S.BBBBBBBBBBB.S/S.BBBBBBBBBBB.S/S.............S/SSSSSSSSSSSSYSS/SSSSSSSSSSSSYSS/......SSS....../...SSSSSSSSS...",
    );
    destination(
        "s_games",
        "retail",
        "grape",
        false,
        15,
        12,
        "...VVV...VVV..../.VVVVVVVVVVVVV../.VVV.VVVVTT.VV../VVV...VVV.VYYYY./VVVV.VVVVVV.VVVV/VVVVVVVVVVVVVVV./VVVVV.....VVVVV./VVVV.......VVVV./VVV.........VVV.",
    );
    destination(
        "craft_shop craft_shop_1 craft_shop_2 craft_shop_3",
        "retail",
        "clay",
        false,
        17,
        15,
        "WWWWWWWWW....WW/.PPPPPPP....W.W/.PPPPPPP..WWWW./.PPPPPPP..WWWW./.PPPPPPP..WWW../.PPPPPPP.WWW.../.PPPPPPP.W...../.PPPPPPPW....../.PPPPPPPW....../WWWWWWWWW....../WWWWWWWWW....../......W......../.....W.........",
    );
    destination(
        "s_jewelry",
        "retail",
        "grape",
        true,
        15,
        12,
        "...TTTTTTTTT.../..T..T...T..T../.T..T.....T..T./WWWWWWWWWWWWWWW/.TTT.TTTTT.TTT./..TT.TTTTT.TT../...TT.TTT.TT.../....TT.T.TT..../.....TT.TT...../......TTT....../.......T.......",
    );
    destination("cs_market_small", "retail", "sand", true, 15, 14, cart);
    destination(
        "s_gardening",
        "retail",
        "pine",
        false,
        15,
        14,
        ".........GGGGG./.GGGG...GGGGGG./..GGGG.GGGGGG../...GGGGGGG...../......GG......./......GG......./.CCCCCCCCCCCCC./.CCCCCCCCCCCCC./...CCCCCCCCC.../...CCCCCCCCC.../....CCCCCCC....",
    );
    destination(
        "s_gun s_gun_1 s_gun_2 s_gun_3 s_gun_4",
        "retail",
        "night",
        true,
        15,
        12,
        ".SS.........SS./SSSSSSSSSSSSSSS/SSSSSSSSSSSSSSS/SSSSSSSSSSSSSSS/.....S...SSSS../.....S.SSSSSS../.....SSSSSSSS../.........CCCCC./.........CCCCC./..........CCCC./..........CCCCC",
    );
    destination(
        "s_hunting",
        "retail",
        "forest",
        false,
        15,
        14,
        "W...W.....W...W/W..WW.....WW..W/WW.WW.....WW.WW/.WWW.......WWW./..WWW.....WWW../....WW...WW..../CC...CC.CC...CC/.CCCCCCCCCCCCC./....CCCCCCC..../.....CCCCC...../.....CCCCC...../......CCC....../......CCC......",
    );
    destination(
        "mil_surplus mil_surplus_1 mil_surplus_2",
        "retail",
        "forest",
        false,
        15,
        13,
        ".......Y......./......YYY....../......YYY....../..YYYYYYYYYYY../...YYYYYYYYY.../.....YYYYY...../....YYYYYYY..../....YY...YY..../GG...........GG/.GGGG.....GGGG./...GGGG.GGGG.../.....GGGGG...../.......G.......",
    );
    destination(
        "s_bike_shop s_bike_shop_1",
        "retail",
        "denim",
        true,
        15,
        13,
        ".........YYYY../..YYYY....Y..../....Y.....Y..../....YYYYYYY..../...Y.Y...Y.Y.../..WYWWY.W.WYW../.W.Y.W.Y.W.Y.W./W..Y..YYW..Y..W/W..YYYYYW..W..W/W.....W.W.....W/.W...W...W...W./..WWW.....WWW..",
    );
    destination(
        "s_sports",
        "retail",
        "denim",
        false,
        15,
        15,
        "....OO.OO..../..O.OO.OO.O../.O.OOO.OOO.O./.OO.OO.OO.OO./OOO.OO.OO.OOO/OOO.OO.OO.OOO/............./OOO.OO.OO.OOO/OOO.OO.OO.OOO/.OO.OO.OO.OO./.O.OOO.OOO.O./..O.OO.OO.O../....OO.OO....",
    );
    destination(
        "s_dive_shop",
        "retail",
        "sea",
        false,
        15,
        13,
        "............YY./............YY./............YY./.WWWWWWWWWW.YY./WWWWWWWWWWWWYY./W....WW....WYY./W.BY.WW.BY.WYY./W.Y..WW.Y..WYY./.WWWW..WWWW.YY./............YY./....WWWW....YY./.....YYYYYYYY../.......YYYYY...",
    );
    destination(
        "s_petstore s_petstore_1 s_petstore_2",
        "retail",
        "plum",
        true,
        13,
        13,
        "...YY..YY.../..YYY..YYY../..YYY..YYY../Y..YY..YY..Y/YY........YY/YY...YY...YY/....YYYY..../...YYYYYY.../..YYYYYYYY../.YYYYYYYYYY./.YYYY..YYYY./..YY....YY..",
    );
    destination(
        "candy_shop candy_shop_1",
        "retail",
        "grape",
        true,
        14,
        12,
        "R....RRWWW....R/RR..RRWWWRR..RR/RRRRRWWWRRWWRRR/.RRRWWWRRWWWRR./..RRWWRRWWWRR../.RRRWRRWWWRRRR./RRRRRRWWWRRWRRR/RR..RWWWRRR..RR/R....WWRRR....R",
    );
    destination(
        "s_butcher s_butcher_1 s_butcher_2",
        "retail",
        "brick",
        false,
        15,
        11,
        "......WWWWW..../....WWRRRRWW.../...WWRRRRRRWW../..WWRRRRWWRRWW./.WWRRRRW..WRRW./WWRRRRRRWWRRRWW/WRRRRRRRRRRRRRW/WRRRRRRRWWWWWWW/WWRRRRWWW....../.WWWWWW......../...............",
    );
    destination(
        "s_liquor",
        "retail",
        "night",
        true,
        13,
        15,
        "...WWW........./....CC........./....CC........./....CC........./...CCCC......../..CCCCCC..WWWWW/.CCCCCCCC.WWWWW/.CWWWWWWC..WWW./.CWWWWWWC...W../.CCCCCCCC...W../.CCCCCCCC..WWW./.CCCCCCCC......",
    );
    destination(
        "headshop",
        "retail",
        "grape",
        true,
        15,
        12,
        "...SS........../..SS.........../...SS........../....SS........./.............../CCCCCCC.....CCC/.CCCCC....CCC../.CCCCC..CCC..../.CCCCCCCC....../..CCCCC......../...CCC.........",
    );
    destination(
        "dispensary dispensary_1 dispensary_2",
        "retail",
        "forest",
        true,
        15,
        14,
        "......G....../.....GGG...../.G...GGG...G./.GG..GGG..GG./.GGG.GGG.GGG./..GGGGGGGGG../...GGGGGGG.../GGGGGGGGGGGGG/....GGGGG..../...GG.G.GG.../......G....../......G......",
    );
    destination(
        "cs_sex_shop",
        "retail",
        "plum",
        true,
        13,
        11,
        "P...P.W...W.P...P/P...P.W...W.P...P/.P.P...W.W...P.P./..P.....W.....P../.P.P...W.W...P.P./P...P.W...W.P...P/P...P.W...W.P...P",
    );
    destination(
        "animalpound",
        "service",
        "smoke",
        true,
        19,
        15,
        "SSSSSSSSSSSSSSS/S.S..YY.YY..S.S/S.S..YY.YY..S.S/S.SYY.....YYS.S/S.SYY..Y..YYS.S/S.S...YYY...S.S/S.S..YYYYY..S.S/S.S.YYYYYYY.S.S/S.S.YY...YY.S.S/S.S.........S.S/SSSSSSSSSSSSSSS",
    );
    destination(
        "s_laundromat s_laundromat_1",
        "service",
        "denim",
        false,
        0,
        0,
        "WWWWWWW.WWWWWWW/W..WW.W.W..WW.W/WWWWWWW.WWWWWWW/WW...WW.WW...WW/W.....W.W.....W/W...BBW.W...BBW/W.BBBBW.W.BBBBW/WWBBBWW.WWBBBWW/WWWWWWW.WWWWWWW",
    );
    destination(
        "gym",
        "service",
        "brick",
        false,
        0,
        0,
        "....RRRRRR.../...RRRRRRRR../..RRRRRRRRRR./..RRRRRRRRRR./R.RRRRRRRRRR./RRRRRRRRRRRR./RRRRRRRRRRRR./.RRRRRRRRRR../..RRRRRRRR.../...WWWWWWW.../...WWWWWWW...",
    );
    destination(
        "gym_fitness gym_fitness_1",
        "service",
        "steel",
        true,
        0,
        0,
        "..SS.......SS../.SSS.......SSS./.SSS.......SSS./SSSS.......SSSS/SSSSBBBBBBBSSSS/SSSSBBBBBBBSSSS/SSSS.......SSSS/.SSS.......SSS./.SSS.......SSS./..SS.......SS..",
    );
    destination(
        "dojo dojo_1",
        "service",
        "stone",
        true,
        0,
        0,
        "....WW...WW..../...WWW...WWW.../..WWW.W.W.WWW../.WWWW..W..WWWW./.WW.WW..WWW.WW./WW..WW.WWWW..WW/WW..W.WWWWW..WW/....RRRRRRR..../....WW.R.WW..../....W.RWR.W..../....WWWWWWW..../....WWWWWWW....",
    );
    destination(
        "furniture",
        "superstore",
        "sand",
        true,
        19,
        14,
        "..BBBBBBBBBBB../.BBBBBBBBBBBBB./.BBBBBBBBBBBBB./.BBBBBBBBBBBBB./BBB.........BBB/BBBBBBBBBBBBBBB/BBBBBBBBBBBBBBB/BBBBBBBBBBBBBBB/.CCCCCCCCCCCCC./..CC.......CC..",
    );
    destination("home_improvement", "superstore", "smoke", true, 15, 15, hammer);
    destination(
        "dollarstore dollarstore_1",
        "superstore",
        "sun",
        false,
        19,
        13,
        "...G.......WW../.GGGGG....WWW../GG.G.GG..WWWW../GG.G.......WW../.GGGG......WW../...G.GG....WW../GG.G.GG....WW../.GGGGG.....WW../...G.....WWWWWW",
    );
    destination("s_grocery s_grocery_1", "superstore", "pine", true, 15, 14, cart);
    destination(
        "smoke_lounge smoke_lounge_1",
        "theater",
        "plum",
        true,
        0,
        0,
        "...........WW../..........WW.../...........WW../............WW./.............../..RRRRR...YYYYW/..RRRRR......../R.RRRRR.R....../RR.....RR....../RRRRRRRRR....../RRRRRRRRR....../.YY...YY.......",
    );
    destination(
        "bar bar_1",
        "theater",
        "clay",
        false,
        0,
        0,
        "..WWW..WWW...../.WWWWWWWWWW..../WWWWWWWWWWWW.../WOOOOOOOOOOWWWW/WOOOOOOOOOOW..W/WOOOOOOOOOOW..W/WOOOOOOOOOOW..W/WOOOOOOOOOOWWWW/WOOOOOOOOOOW.../WOOOOOOOOOOW.../.WWWWWWWWWW....",
    );
    destination(
        "stripclub stripclub_1 stripclub_2",
        "theater",
        "grape",
        true,
        0,
        0,
        "...PP........../..PPPP........./.PPPPPP......../.PPPP.PP......./.PP...PPP....../..P....PPP...../..P....PPPP..../..P.....PPPPPPP/..P.....PPPPPPP/..P......PPPPP.",
    );
    destination("music_venue music_venue_1", "theater", "plum", false, 0, 0, note);
    destination(
        "gambling_hall gambling_hall_1",
        "theater",
        "brick",
        false,
        0,
        0,
        ".WWWWW........./W.WWW.W......../WWWWWWW......../WWW.WWW......../WWWWWWW......../W.WWW.W..RRRRR./.WWWWW..R.RRR.R/........RRRRRRR/........RRR.RRR/........RRRRRRR/........R.RRR.R/.........RRRRR.",
    );
    destination(
        "s_garage s_garage_1 s_garage_2 s_garage_two_bays s_garage_electric",
        "workshop",
        "smoke",
        true,
        15,
        15,
        "...SSSSSSS.../..SS.....SS../.SS.......SS./SSSSSSSSSSSSS/SOOSSSSSSSOOS/SSSSSSSSSSSSS/.SS.......SS./............./OOOOOOOOOOOOO/.....OOO...../...OOOOOOO...",
    );
    destination(
        "s_gas s_gas_1",
        "workshop",
        "red",
        false,
        15,
        15,
        "WWWWWWWWW..../WWWWWWWWW.W../RR.....RR..W./RR.....RR..WW/RR.....RR..WW/YYYYYYYYY..WW/RRRRRRRRRW..W/RRRRRRRRRW..W/RRRRRRRRRW..W/RRRRRRRRR.WW./RRRRRRRRR..../RRRRRRRRRW...",
    );
    destination("s_robotics_service", "workshop", "steel", false, 15, 13, robot);
    destination(
        "cs_tire_shop",
        "workshop",
        "night",
        true,
        15,
        15,
        "...SSSSSSSS.../..SSSSSSSSYY../.SSS....SSSYY./.SS..SS..SS.Y./SS..SSSS..SSYY/SS..S..S..SS.Y/SS..SSSS..SSYY/SS..S..S..SS.Y/SS..SSSS..SSYY/.SS..SS..SS.Y./.SSS....SSSYY./..SSSSSSSSYY../...SSSSSSSS...",
    );
}
