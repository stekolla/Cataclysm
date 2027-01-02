// Street-facing approaches turn with the lot. Figures and signs stay upright.
{
    const path = "#b7a581",
        soil = "#8d6044",
        water = "#318ba5";
    function canopy(x, y) {
        oval(x + 1, y + 1, 4, 4, fir);
        oval(x, y, 4, 3, pine);
        oval(x - 1, y - 1, 2, 1, moss);
    }
    function fence() {
        for (let i = 2; i < 30; i++) {
            for (const [x, y] of [[i, 29], [2, i], [29, i], ...(i < 12 || i > 19 ? [[i, 3]] : [])]) {
                r(x, y, 1, 2, deep);
                r(x, y, i % 4 === 2 ? 2 : 1, 1, i % 4 === 2 ? silver : pine);
            }
        }
        r(13, 0, 6, 8, path);
        r(12, 2, 8, 3, ink);
        dash(13, 3, 6, gold);
    }
    function icon(x, y, rows, pal) {
        const pts = [];
        rows.split("/").forEach((row, j) =>
            [...row].forEach((c, i) => {
                if (c !== ".") pts.push([x + i, y + j, pal[c]]);
            }),
        );
        for (const [a, b] of pts) {
            r(a - 1, b, 3, 1, ink);
            r(a, b - 1, 1, 3, ink);
        }
        for (const [a, b, c] of pts) r(a, b, 1, 1, c);
    }
    const lime = "#b4ef46",
        pink = "#ff5795",
        orange = "#ff9437",
        sky = "#63d6ff";
    function splat(x, y, c) {
        icon(
            x - 5,
            y - 5,
            ".....X..X../..X..X...../...X.XX..X./...XXXXX.../.XXXXXXXXXX/...XXXXXX../..XXXXXX.../.X.XXXX.X../...X..X..X./..X...X..../.......X...",
            { X: c },
        );
    }
    function pool() {
        grid = blank(32, 32);
        seed = 92;
        ox = oy = 0;
        base(meadow, 24);
        oval(16, 17, 14, 12, "#63815965");
        fence();
        r(4, 6, 24, 22, "#cbbfa1");
        tile(5, 7, 22, 19, blue);
        r(7, 9, 18, 15, water);
        for (let y of [12, 16, 20]) {
            dash(7, y, 18, teal);
            for (let x of [7, 11, 15, 19, 23]) dash(x, y, 2, x === 7 || x === 23 ? red : cold);
        }
        r(14, 6, 4, 8, slate);
        r(14, 6, 3, 7, bone);
        dash(14, 12, 3, silver);
        return grid;
    }
    function park(n, d) {
        grid = blank(32, 32);
        ox = oy = 0;
        seed = hash(n);
        base(meadow, 12);
        oval(16, 15, 12, 11, "#63815940");
        if (n === "cemetery") fence();
        else {
            r(14, 0, 4, 32, path);
            r(0, 14, 32, 4, path);
            for (let x of [5, 26]) for (let y of [5, 26]) canopy(x, y);
        }
        if (n === "cemetery") r(14, 5, 4, 24, path);
        grid = turnSiteGrid(grid, d);
        const W = "#fff3d6",
            Y = "#ffcb58";
        if (n === "picnic") {
            for (const [x, y] of [
                [5, 25],
                [26, 7],
            ])
                canopy(x, y);
            for (const [a, b] of [
                [8, 22],
                [22, 8],
            ]) {
                line(a, 12, b, 24, ink, 4);
                line(a + 1, 12, b + 1, 24, "#d58b48", 2);
            }
            tile(5, 8, 22, 6, "#edaa54");
            dash(6, 9, 20, W);
            for (const x of [3, 20]) {
                tile(x, 16, 9, 5, "#edaa54");
                dash(x + 1, 17, 7, W);
            }
        }
        if (n === "cemetery") {
            for (let x of d % 2 ? [7, 18] : [4, 19])
                for (let y of d % 2 ? [4, 19] : [7, 18]) {
                    r(x, y + 3, 9, 7, ink);
                    r(x + 1, y + 1, 7, 7, ink);
                    r(x + 2, y, 5, 1, ink);
                    r(x + 2, y + 1, 5, 6, silver);
                    r(x + 3, y + 1, 3, 1, W);
                    r(x + 1, y + 3, 7, 5, silver);
                    dash(x + 3, y + 4, 3, slate);
                    dash(x + 3, y + 6, 3, slate);
                    dash(x + 1, y + 8, 7, cold);
                }
        }
        if (n === "pavilion") {
            r(4, 10, 24, 16, deep);
            for (let x of [6, 23]) r(x, 12, 3, 12, W);
            r(4, 23, 24, 3, "#ac6c3e");
            dash(4, 23, 24, Y);
            r(11, 18, 10, 2, Y);
            for (let x of [12, 18]) r(x, 20, 2, 3, "#bf7a47");
            for (let j = 0; j < 8; j++) {
                let x = 7 - Math.floor(j * 0.8);
                dash(x, j + 6, 32 - 2 * x, ink);
                if (j > 0 && j < 7) dash(x + 2, j + 6, 28 - 2 * x, j === 1 ? red : rust);
            }
            dash(4, 12, 24, amber);
        }
        return grid;
    }
    function landscape(n, d) {
        if (n === "pool") return turnSiteGrid(pool(), d);
        if (["picnic", "cemetery", "pavilion"].includes(n)) return park(n, d);
        grid = blank(32, 32);
        ox = oy = 0;
        seed = hash(n);
        base(meadow, 18);
        oval(16, 17, 12, 12, "#63815940");
        if (n === "garden" || n === "paintball") fence();
        if (n === "garden") {
            r(14, 5, 4, 23, path);
            for (let x of [4, 19])
                for (let y of [6, 18]) {
                    tile(x, y, 9, 10, soil);
                    for (let a of [1, 5])
                        for (let b of [1, 5]) {
                            r(x + a, y + b, 3, 3, pine);
                            dash(x + a, y + b, 3, lichen);
                            r(x + a + 1, y + b + 1, 2, 2, b === 1 ? red : "#97c850");
                        }
                }
        }
        if (n === "skate") {
            r(13, 0, 6, 9, path);
            tile(1, 4, 30, 25, "#899b9c");
            for (let x of [3, 23]) {
                tile(x, 6, 6, 20, slate);
                dash(x + 1, 7, 4, blue);
                dash(x + 1, 24, 4, blue);
                r(x + 1, 9, 4, 4, teal);
                r(x + 1, 19, 4, 4, teal);
            }
            for (let y of [8, 24]) {
                dash(11, y, 10, ink);
                dash(11, y - 1, 10, cold);
                for (let x of [11, 20]) r(x, y, 1, 2, ink);
            }
        }
        if (n === "flowers") {
            r(14, 0, 4, 32, path);
            r(0, 14, 32, 4, path);
            for (let x of [2, 21])
                for (let y of [2, 21]) {
                    oval(x + 4, y + 4, 5, 5, fir);
                    oval(x + 4, y + 4, 4, 4, pine);
                    for (let a of [1, 5])
                        for (let b of [1, 5]) {
                            r(x + a, y + b, 3, 3, a === b ? gold : "#fe8596");
                            r(x + a + 1, y + b + 1, 1, 1, bone);
                        }
                }
            oval(16, 16, 9, 9, path);
            oval(16, 16, 8, 8, fir);
        }
        if (n === "paintball") {
            r(13, 5, 6, 23, "#7c7758");
            for (let y of [6, 23])
                for (let x of [5, 21]) {
                    tile(x, y, 6, 5, y === 6 ? "#c75748" : "#367dae");
                    dash(x + 1, y + 1, 4, y === 6 ? red : sky);
                }
            for (let x of [4, 24]) {
                tile(x, 13, 4, 8, soil);
                r(x + 1, 14, 1, 6, "#d49d57");
            }
        }
        grid = turnSiteGrid(grid, d);
        if (n === "garden")
            icon(
                9,
                9,
                ".........GG../.......G.GG../.......GGG.GG/....OOO.GGGG./...OOOOO...../...OWOOOO..../..OOOWOOO..../..OOOOOOO..../.OWOOOOO...../.OOWOO......./.OOOO......../OOO........../OO...........",
                { O: orange, G: lime, W: bone },
            );
        if (n === "skate")
            icon(
                7,
                12,
                "OO..............OO/OOO............OOO/.OOOOOOOOOOOOOOOO./..WWWWWWWWWWWWWW../....WW......WW..../...YYYY....YYYY.../...YYYY....YYYY.../....YY......YY....",
                { O: orange, W: bone, Y: gold },
            );
        if (n === "flowers")
            icon(
                10,
                9,
                ".....PPP...../....PPPPP..../.PP.PPPPP.PP./PPPPPPPPPPPPP/PPPPPYYYPPPPP/.PPPYYYYYPPP./..PPPYYYPPP../.PPPPPPPPPPP./.PPPPP.PPPPP./..PPP.G.PPP../......G...GG./.GGG..G.GGGG./..GGGGGGGGG../....GGGGG..../......G......",
                { P: "#ff83a6", Y: gold, G: "#99d967" },
            );
        if (n === "paintball") {
            splat(12, 13, pink);
            splat(20, 20, lime);
        }
        return grid;
    }
    const path9 = "#b6aa8c";
    const W = "#fff3d6",
        Y = "#ffce54",
        R = "#ff4936",
        O = "#ff9244",
        B = "#64caff";
    function civic(i, d, cover) {
        function wing(x, y, w, h, ...colors) {
            cover(x, y, w, h);
            panel(x, y, w, h, ...colors);
        }
        seed = hash(i);
        ox = oy = 0;
        grid = blank(32, 32);
        base(i === "fire" ? pave : lawn);
        let cx = 16,
            cy = 19,
            dy = 7;
        r(14, 0, 4, 10, path9);
        if (i === "church") {
            for (let x of [4, 27]) {
                canopy(x, 6);
                canopy(x, 26);
            }
            const brick = "#714d40",
                ridge = "#e69266";
            function nave(x, y, w, h) {
                cover(x, y, w, h);
                tile(x, y, w, h, brick);
                r(x + 1, y + 1, w / 2 - 1, h - 2, "#c56449");
                r(15, y + 1, 2, h - 2, ridge);
                for (let u of [x - 1, x + w - 1])
                    for (let j = y + 3; j < y + h - 2; j += 5) {
                        r(u, j, 2, 3, ink);
                        dash(u, j + 1, 2, blue);
                    }
            }
            for (let dy = 0; dy <= 6; dy++) {
                const dx = Math.round(7 * Math.sqrt(1 - (dy * dy) / 36));
                cover(16 - dx, 25 + dy, 2 * dx + 1, 1);
            }
            oval(16, 25, 7, 6, ink);
            oval(16, 25, 6, 5, brick);
            nave(9, 7, 14, 20);
            cover(1, 15, 30, 9);
            tile(1, 15, 30, 9, brick);
            r(2, 16, 28, 3, "#b9835b");
            dash(2, 19, 28, ridge);
            r(15, 8, 2, 20, ridge);
            wing(11, 4, 10, 9, ...inks.stone);
            cy = 19;
        }
        if (i === "fire") {
            wing(1, 7, 30, 22, ...inks.brick);
            for (let x of [2, 22]) {
                r(x, 0, 8, 8, tar);
                r(x + 1, 0, 6, 8, "#697679");
                tile(x, 7, 8, 8, slate);
                for (let j of [8, 10, 12]) dash(x + 1, j, 6, silver);
            }
            r(10, 5, 12, 7, ink);
            dash(10, 5, 12, red);
            tile(5, 12, 22, 16, ink);
            cy = 20;
        }
        if (i === "washroom") {
            for (let x of [4, 27]) canopy(x, 6);
            r(5, 3, 22, 5, path9);
            wing(2, 7, 28, 22, ...inks.sea);
            tile(4, 11, 24, 17, ink);
            dash(4, 8, 24, blue);
        }
        if (i === "evac") {
            r(8, 0, 16, 15, "#84918b");
            for (let x of [8, 22]) r(x, 0, 2, 9, slate);
            for (let j = 0; j < 24; j++) {
                let z = Math.max(0, 6 - Math.min(j, 23 - j)),
                    x = 1 + z;
                cover(x, 6 + j, 32 - 2 * x, 1);
                dash(x, 6 + j, 32 - 2 * x, ink);
                if (j > 0 && j < 23) dash(x + 1, 6 + j, 30 - 2 * x, "#8f9b9f");
                if (j > 2 && j < 21) dash(x + 3, 6 + j, 26 - 2 * x, deep);
            }
            for (let x of [3, 27]) {
                r(x, 13, 2, 10, O);
                dash(x, 13, 2, W);
            }
            r(8, 5, 16, 6, ink);
            r(9, 6, 14, 3, O);
            tile(7, 11, 18, 17, ink);
        }
        if (i === "police") {
            for (let x of [2, 22]) {
                r(x, 0, 8, 14, tar);
                r(x + 1, 0, 6, 9, "#697679");
                wing(x, 8, 8, 20, ...inks["denim"]);
                r(x + 1, 9, 6, 7, ink);
                for (let y of [10, 12, 14]) dash(x + 2, y, 4, teal);
                r(x + 2, 18, 4, 7, ink);
                for (let y of [19, 22]) dash(x + 2, y, 4, B);
            }
            wing(7, 6, 18, 24, ...inks["denim"]);
            r(8, 11, 16, 17, ink);
            r(6, 6, 20, 3, ink);
            r(7, 6, 18, 2, B);
            cy = 20;
        }
        if (i === "museum") {
            for (let x of [4, 26]) canopy(x, 5);
            r(9, 0, 14, 9, "#949987");
            for (let y of [2, 4, 6]) dash(8, y, 16, silver);
            wing(1, 10, 30, 19, ...inks.sand);
            wing(6, 7, 20, 23, ...inks.stone);
            r(8, 11, 16, 17, ink);
            for (let x of [3, 6, 24, 27]) {
                r(x, 11, 2, 15, silver);
                r(x, 11, 1, 15, W);
            }
            dash(2, 9, 28, bone);
            cy = 20;
        }
        r(12, dy - 1, 8, 5, ink);
        dash(13, dy, 6, gold);
        r(14, dy + 2, 4, 2, slate);
        grid = turnSiteGrid(grid, d);
        for (let j = 0; j < d; j++) [cx, cy] = [cy, 31 - cx];
        function sign(s, pal = { W, Y, R, B }) {
            let a = s.split("/");
            icon(cx - Math.floor(a[0].length / 2), cy - Math.floor(a.length / 2), s, pal);
        }
        if (i === "police")
            sign(
                "......Y....../..YYYYYYYYY../YYYYYYYYYYYYY/YBBBBBBBBBBBY/YBBBBBYBBBBBY/YBBBBYYYBBBBY/YBYYYYYYYYYBY/YBBYYYYYYYBBY/.YBBYYYYYBBY./.YBBYYBYYBBY./..YBYBBBYBY../...YBBBBBY.../....YYBYY..../......Y......",
                { B: "#3169a3", Y },
            );
        if (i === "museum")
            sign(
                "..WWWWWWWWW../..YYYYYYYYY../...WWWWWWW.../.WWWWWWWWWWW./W.WWWWWWWWW.W/W.WWWWWWWWW.W/.WWWWWWWWWWW./..YYYYYYYYY../...WWWWWWW.../....WWWWW..../.....WWW...../....WWWWW..../...YYYYYYY...",
                { W, Y: "#c68140" },
            );
        if (i === "church")
            sign(
                "....YY..../....YY..../....YY..../YYYYYYYYYY/YYYYYYYYYY/....YY..../....YY..../....YY..../....YY..../....YY..../....YY..../....YY....",
            );
        if (i === "fire") {
            const front =
                ".......RRR......./.....RRRRRRR...../....RRRYYYRRR..../...RRYYYYYYYRR.../...RRY..W..YRR.../..RRRY..W..YRRR../..RRRY..W..YRRR../..WWRRY...YRRWW../..RRRRRYYYRRRRR../.RRRRRRRRRRRRRRR./RRRRRRRRRRRRRRRRR/WWWWW.......WWWWW";
            sign(front);
        }
        if (i === "washroom") {
            const man =
                "..WWW../..WWW../..WWW../......./.WWWWW./WWWWWWW/W www W/W www W/W www W/W www W/.WW.WW./.WW.WW./.WW.WW./.WW.WW./.WW.WW."
                    .replaceAll(" ", ".")
                    .toUpperCase();
            const woman =
                "...WWW.../...WWW.../...WWW.../........./...WWW.../..WWWWW../.WWWWWWW./.W.WWW.W./W.WWWWW.W/..WWWWW../.WWWWWWW./.WWWWWWW./...W.W.../...W.W.../...W.W...";
            r(cx, cy - 6, 1, 13, teal);
            icon(cx - 9, cy - 7, man, { W });
            icon(cx + 2, cy - 7, woman, { W });
        }
        if (i === "evac")
            sign(
                ".......Y......./......YYY....../.....YY.YY...../....YY...YY..../...YY.....YY.../..YY..WWW..YY../.YY...WWW...YY./YY....WWW....YY/..WW.......WW../..WW..WWW..WW../.....WWWWW...../.WWW.WWWWW.WWW./WWWW.WWWWW.WWWW/WWWW.WWWWW.WWWW",
            );
        return grid;
    }

    function facing(keys, draw) {
        replaceArt(keys, () => seq(4).map(draw), { rotates: true, directional: true });
    }
    for (const [kind, keys] of Object.entries({
        garden: "communitygarden communitygarden_1 communitygarden_2 cs_gardening_allotment",
        pool: "pool pool_1 pool_2 pool_3 pool_4 pool_5 pool_6",
        picnic: "park_picnic",
        cemetery: group("small cemetery"),
        skate: "skate_park",
        flowers: "publicgarden publicgarden_plaza publicgarden_fenced",
        paintball: "paintball_field paintball_field_1",
        pavilion: "park_pavilion",
    }))
        facing(keys, (d) => landscape(kind, d));
    for (const [kind, keys] of Object.entries({
        police: "police police_1 police_2",
        church: "church church_1",
        fire: "fire_station fire_station_1",
        museum: "museum",
        washroom: "roadstop_a",
        evac: "shelter shelter_1 shelter_2 shelter_vandal shelter_1_vandal shelter_2_vandal",
    })) {
        const { mask, cover } = roofMask();
        facing(keys, (d) => civic(kind, d, cover));
        const outline = maskEdge(mask);
        for (const key of asList(keys)) heightMasks.set(key, { mask, outline, chevron: true });
    }
    {
        function table(x, y) {
            r(x, y + 1, 12, 9, deep);
            for (let a of [0, 8]) {
                dash(x, y + a, 12, "#c88b50");
                dash(x, y + a + 1, 12, soil);
            }
            r(x + 1, y + 3, 10, 4, "#dba665");
            dash(x + 1, y + 3, 10, "#ffda8c");
            dash(x + 1, y + 6, 10, soil);
        }
        const W = "#fff0d0",
            O = "#ff9049",
            P = "#ff8496",
            Y = "#ffcf53";
        function recreation(i) {
            const w = i === "trailers" ? 96 : i === "pond" ? 32 : 64,
                h = ["baseball", "rv", "fishing"].includes(i) ? 64 : 32;
            ox = oy = 0;
            seed = hash(i);
            grid = blank(w, h, meadow);
            const signs = [];
            for (let k = 0; k < (w * h) / 25; k++) dash(rnd(w - 2), rnd(h), 2, k % 2 ? pine : moss);
            function gate(x) {
                r(x - 3, h - 6, 6, 6, path);
                tile(x - 4, h - 5, 8, 3, gold);
            }
            function rail(x) {
                for (let a = 2; a < w - 2; a++)
                    for (let b of [2, h - 4]) {
                        r(a, b, 1, 2, deep);
                        dash(a, b, 1, a % 4 === 2 ? cold : pine);
                    }
                for (let a of [2, w - 3])
                    for (let b = 2; b < h - 3; b++) {
                        r(a, b, 2, 1, deep);
                        dash(a, b, 1, b % 4 === 2 ? cold : pine);
                    }
                gate(x);
            }
            function pond(x, y, a, b) {
                oval(x, y, a + 1, b + 1, "#b5ab7c");
                oval(x, y, a, b, teal);
                oval(x, y, a - 2, b - 2, water);
            }
            function trees(...pts) {
                for (const [x, y] of pts) signs.push({ x, y, radius: 5, draw: canopy });
            }
            function ripple(x, y) {
                signs.push({
                    x: x + 4,
                    y,
                    radius: 4,
                    draw(a, b) {
                        dash(a - 4, b, 5, "#79cfcb");
                        dash(a + 2, b - 1, 2, teal);
                    },
                });
            }
            if (i === "baseball") {
                rail(48);
                oval(28, 26, 22, 20, "#647b4c");
                poly("#bf9369", 28, 19, 44, 35, 28, 51, 12, 35);
                poly(meadow, 28, 25, 38, 35, 28, 45, 18, 35);
                line(28, 49, 4, 25, W);
                line(28, 49, 57, 20, W);
                for (let [x, y] of [
                    [28, 21],
                    [14, 35],
                    [42, 35],
                    [28, 49],
                ])
                    r(x - 1, y - 1, 3, 3, W);
                r(27, 34, 3, 3, "#d4a378");
                for (let j = 0; j < 3; j++) {
                    dash(10, 54 + 2 * j, 27, silver);
                    r(51 + 2 * j, 25, 1, 15, silver);
                }
                r(41, 47, 19, 12, pave);
                for (let x = 43; x < 60; x += 5) r(x, 53, 1, 6, silver);
                panel(45, 41, 13, 6, ...inks.steel);
            }
            if (i === "rv") {
                r(27, 5, 10, 59, pave);
                r(10, 6, 44, 8, pave);
                for (let x of [4, 39])
                    for (let y of [16, 32, 48]) {
                        r(x, y, 21, 12, "#948c71");
                        tile(x + 1, y + 1, 18, 9, bone);
                        r(x + 3, y + 3, 4, 5, slate);
                        tile(x + 10, y + 3, 5, 4, silver);
                        dash(x + 3, y + 8, 12, teal);
                    }
                trees([6, 6], [57, 6], [58, 30], [5, 30]);
                gate(32);
            }
            if (i === "botanical") {
                r(4, 12, 56, 5, path);
                r(30, 2, 4, 29, path);
                for (let x of [17, 47]) {
                    oval(x, 14, 12, 12, path);
                    oval(x, 14, 10, 10, pine);
                    for (let j = 0; j < 6; j++) {
                        let a = (j * Math.PI) / 3;
                        oval(
                            x + Math.round(6 * Math.sin(a)),
                            14 + Math.round(6 * Math.cos(a)),
                            3,
                            3,
                            x === 17 ? P : W,
                        );
                    }
                    oval(x, 14, 3, 3, ink);
                    oval(x, 14, 2, 2, Y);
                }
                trees([5, 5], [58, 5], [5, 24], [58, 24]);
                gate(32);
            }
            if (i === "publicPond") {
                pond(26, 13, 22, 12);
                pond(42, 11, 14, 9);
                oval(31, 12, 14, 8, water);
                ripple(29, 7);
                ripple(16, 14);
                ripple(39, 14);
                trees([5, 6], [58, 5], [5, 25], [60, 23]);
                table(12, 21);
                table(41, 21);
                gate(32);
            }
            if (i === "pond") {
                for (let x of [1, 28]) r(x, 2, 3, 27, soil);
                for (let y of [1, 27]) {
                    r(1, y, 30, 3, soil);
                    for (let x = 2; x < 30; x += 4) dash(x, y, 3, "#ce9067");
                }
                pond(14, 13, 9, 7);
                r(13, 15, 5, 13, path);
                for (let y = 15; y < 22; y += 2) dash(13, y, 5, "#865d3c");
                trees([6, 6], [25, 6], [6, 23]);
                panel(20, 18, 8, 8, ...inks.brick);
                gate(16);
            }
            if (i === "fishing") {
                rail(32);
                oval(31, 30, 27, 25, path);
                oval(31, 30, 24, 22, meadow);
                pond(31, 29, 21, 18);
                ripple(22, 17);
                ripple(34, 41);
                ripple(15, 36);
                trees([8, 9], [20, 6], [53, 10], [8, 46], [55, 49], [18, 54], [42, 54]);
                for (let x of [8, 47]) tile(x, 22, 8, 3, soil);
            }
            if (i === "trailers") {
                r(0, 13, 96, 6, pave);
                r(45, 16, 6, 16, pave);
                for (let x of [2, 25, 51, 74])
                    for (let y of [2, 21]) {
                        panel(x, y, 20, 9, ...inks[y === 2 ? "sand" : "steel"]);
                        dash(x + 2, y + 2, 16, silver);
                        tile(x + 4, y + 3, 5, 4, slate);
                        let a = y === 2 ? 9 : 20;
                        tile(x + 12, a, 6, 3, gold);
                        r(x + 13, a + (y === 2 ? 3 : -1), 4, 1, path);
                    }
                trees([23, 5], [72, 25]);
                gate(48);
            }
            return { landscape: grid, signs };
        }

        facing("pond_field", (d) => {
            const { landscape, signs } = recreation("pond");
            grid = turnSiteGrid(landscape, d);
            for (const sign of signs) drawSiteSign(turnSiteSign(sign, d));
            return grid;
        });
        const sites = {
            baseball: "baseball_field",
            rv: "rvpark_city",
            botanical: "botanical_garden",
            publicPond: "public_pond_city",
            fishing: "fishing_pond_city",
            trailers: "trailerpark_city",
        };
        for (const [kind, site] of Object.entries(sites)) {
            // Center these large signs across the join. Turn the entire lot before
            // drawing, then return each quadrant to the correct terrain ID.
            if (kind === "rv" || kind === "fishing") {
                const { landscape, signs } = recreation(kind);
                const directions = seq(4).map((d) => {
                    grid = turnSiteGrid(landscape.map((row) => row.slice()), d);
                    for (const sign of signs) drawSiteSign(turnSiteSign(sign, d, 64, 64));
                    if (kind === "rv")
                        icon(
                            19,
                            21,
                            ".WWWWWWWWWWWWWWWWW......./WWWWWWWWWWWWWWWWWW......./WW....WW....WWWWWWWWWW.../WW....WW....WWWWWWWWWW.../WW....WW....WWWW...WW..../WWWWWWWWWWWWWWWW....WW.../WWWWWWWWWWWWWWWWWWWWWWW../WOOOOOOOOOOOOOOOOOOOOOOW./WWWWWWWWWWWWWWWWWWWWWWWW/WWWW...WWWWWWWWW...WWWWW/...W.W.W.......W.W.W...../....WWW.........WWW......",
                            { W, O },
                        );
                    else
                        icon(
                            19,
                            23,
                            ".........WWWWWWW......../.......WWWWWWWWWW....WW/.....WWWWWWWWWWWWW..WWW/...WWWWWWWWWWWWWWWWWWWW/..WWW..WWWWWWWWWWWWWWWW/.WWWW..WWWWWWWWWWWWWWWW/WWWWWWWWWWWWWWWWWWW.WWW/.WWWWWWWWWWWWWWWWW...WW/...WWWWWWWWWWWWWW.....W/.....WWWWWWWWWWW......./........WWWWWW.........",
                            { W },
                        );
                    return turnSiteGrid(grid, (4 - d) % 4);
                });
                for (const [key, [x, y, z], raw] of sitePlacements["city_building/" + site].positions) {
                    if (z !== 0) continue;
                    if (raw !== key + "_north") throw Error("Unexpected facing " + raw);
                    facing(key, (d) =>
                        turnSiteGrid(
                            directions[d]
                                .slice(y * 32, y * 32 + 32)
                                .map((row) => row.slice(x * 32, x * 32 + 32)),
                            d,
                        ),
                    );
                }
                continue;
            }
            illustrate(
                "city_building/" + site,
                ({ w, h }) => {
                    const { landscape, signs } = recreation(kind);
                    if (landscape.length !== h || landscape[0].length !== w) throw Error(site);
                    return { signs };
                },
                { redraw: true },
            );
        }
    }
}
