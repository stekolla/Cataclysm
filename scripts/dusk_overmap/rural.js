function fruitTree(x, y) {
    oval(x + 1, y + 6, 4, 2, fir);
    r(x - 1, y, 3, 7, ink);
    r(x, y, 1, 7, "#dea56c");
    oval(x, y, 5, 4, ink);
    oval(x, y - 1, 4, 4, "#40734c");
    oval(x - 1, y - 2, 3, 3, "#77a454");
    r(x, y + 4, 1, 4, "#e0ac73");
    for (const [a, b] of [
        [-3, 0],
        [1, -3],
        [1, 1],
    ])
        r(x + a, y + b, 2, 2, "#ff6849");
}
// Shared grain storage silhouette for farm compounds and individual lots.
function grainSilo(x, y) {
    oval(x + 1, y + 18, 7, 3, deep);
    r(x - 6, y + 4, 13, 15, ink);
    oval(x, y + 18, 6, 2, ink);
    r(x - 5, y + 5, 11, 13, "#96acaa");
    oval(x, y + 17, 5, 2, "#96acaa");
    r(x + 3, y + 6, 2, 12, slate);
    for (let j of [9, 14]) dash(x - 5, y + j, 11, deep);
    r(x - 4, y + 5, 1, 13, cold);
    for (let j = 0; j < 6; j++) {
        let w = Math.min(6, j + 1);
        dash(x - w, y + j, w * 2 + 1, ink);
        if (j > 0) dash(x - w + 1, y + j, w * 2 - 1, j === 1 ? amber : rust);
    }
    dash(x - 6, y + 6, 13, ink);
    dash(x - 5, y + 7, 11, cold);
}
{
    const path = "#b9a77e",
        rock = "#868d89",
        wood = "#9f6743",
        soil = "#8d6545";
    const cabins = group("cabin").filter((key) => owners.get(key) === "town");
    replaceArt(
        cabins,
        () => {
            base();
            weatheredGround(15, 17, 14, 13, ["#53664f", "#59654d", "#696650"]);
            r(14, 0, 4, 13, path);
            roof(6, 10, 20, 14, "clay");
            tile(19, 11, 4, 5, slate);
            dash(20, 12, 2, silver);
            tile(10, 8, 12, 5, wood);
            dash(11, 9, 10, amber);
            tile(12, 7, 8, 3, gold);
            for (let x of [8, 11, 14]) dash(x, 25, 2, wood);
            return pineFrames([7, 7], [24, 8, 1], [24, 24]);
        },
        { rotates: true, directional: true },
    );
    const { mask, cover } = roofMask();
    cover(6, 10, 20, 14);
    cover(10, 8, 12, 5);
    for (const key of cabins) heightMasks.set(key, { mask, outline: maskEdge(mask), chevron: true });
    replaceArt("cave", () => {
        base();
        weatheredGround(16, 17, 15, 12, ["#526758", "#566558", "#5e6255"]);
        for (let [x, y] of [
            [5, 10],
            [26, 9],
            [25, 26],
        ])
            tree(x, y);
        line(15, 23, 16, 29, "#766a53", 3);
        oval(15, 17, 13, 9, deep);
        for (let [x, y, w] of [
            [9, 16, 6],
            [16, 12, 7],
            [23, 16, 5],
            [6, 21, 3],
            [24, 21, 3],
        ]) {
            oval(x, y, w, w - 1, slate);
            oval(x, y - 1, w - 1, w - 2, rock);
            dash(x - 2, y - w + 1, 5, silver);
        }
        oval(15, 19, 7, 6, ink);
        r(9, 19, 13, 6, ink);
        dash(10, 25, 11, soil);
    });
    function tent(x, y, color) {
        poly(ink, x - 6, y + 5, x, y - 5, x + 7, y + 5);
        poly(color, x - 4, y + 4, x, y - 3, x + 5, y + 4);
        poly(deep, x - 2, y + 5, x, y, x + 3, y + 5);
        dash(x - 6, y + 5, 14, ink);
    }

    for (const [ids, fortified] of [["campsite campsite_a", false], ["survivor_forest_camp", true]]) {
        replaceArt(ids, () => {
            base();
            weatheredGround(16, 16, 14, 13, ["#566a50", "#676a50", "#797254"]);
            for (const [x, y, width] of [
                [5, 19, 3],
                [9, 27, 4],
                [24, 23, 4],
                [25, 8, 2],
            ]) {
                dash(x, y, width, "#889774");
            }
            if (fortified) {
                for (let x = 4; x <= 27; x += 3) {
                    r(x, 2, 3, 4, ink);
                    r(x, 2, 2, 3, wood);
                    dash(x, 2, 2, "#cdab73");
                }
            }
            return uprightFrames([
                { x: 24, y: 24, draw: tree },
                { x: 7, y: 7, draw: (x, y) => tree(x, y, 1) },
                { x: 10, y: 14, draw: (x, y) => tent(x, y, amber) },
                { x: 22, y: 12, draw: (x, y) => tent(x, y, teal) },
                {
                    x: 15,
                    y: 23,
                    draw: (x, y) => {
                        oval(x, y + 1, 5, 3, slate);
                        oval(x, y, 4, 2, ink);
                        r(x - 2, y - 2, 5, 3, red);
                        r(x, y - 4, 2, 5, gold);
                        dash(x - 2, y + 1, 5, amber);
                    },
                },
            ]);
        }, { rotates: true, directional: true });
    }
    replaceArt(
        "trailhead trailhead_shack_z0 trailhead_outhouse_z0",
        () => {
            base();
            weatheredGround(16, 24, 14, 9, ["#5e6b53", "#6d6a54", "#85775e"]);
            r(14, 0, 5, 32, "#7f755b");
            dash(14, 9, 3, path);
            dash(15, 14, 3, path);
            for (const x of [7, 23]) {
                r(x, 24, 1, 5, "#a09374");
                dash(x - 3, 27, 3, "#96886b");
            }
            tile(12, 22, 8, 3, gold);
            const frames = pineFrames([7, 7], [24, 8, 1], [7, 19], [24, 20]);
            return frames.map((frame) => {
                grid = frame;
                r(14, 4, 4, 21, ink);
                r(15, 5, 2, 20, wood);
                for (let [y, d] of [
                    [6, 1],
                    [14, -1],
                ]) {
                    for (let j = 0; j < 7; j++) {
                        const cut = Math.abs(j - 3),
                            x = d === 1 ? 5 : 5 + cut;
                        dash(x, y + j, 22 - cut, ink);
                        if (j > 0 && j < 6) dash(x + 1, y + j, 20 - cut, amber);
                    }
                    const q = d === 1 ? 21 : 10;
                    dash(d === 1 ? 11 : 10, y + 3, 11, ink);
                    for (let k = 1; k < 3; k++) {
                        dash(q - d * k, y + 3 - k, 1, ink);
                        dash(q - d * k, y + 3 + k, 1, ink);
                    }
                }
                return grid;
            });
        },
        { rotates: true, directional: true },
    );
    // Keep the gable upright and turn only the approach and threshold.
    function barnFront() {
        r(4, 10, 24, 17, ink);
        r(5, 11, 22, 15, "#ad4832");
        for (let j = 0; j < 11; j++) {
            let w = [4, 6, 8, 9, 10, 10, 11, 11, 12, 12, 13][j];
            dash(16 - w, 2 + j, 2 * w, ink);
            if (j) dash(17 - w, 2 + j, 2 * w - 2, j < 5 ? slate : "#77342d");
            for (const x of [17 - w, 14 + w]) r(x, 2 + j, 2, 1, bone);
        }
        tile(13, 6, 6, 6, ink);
        dash(14, 7, 4, gold);
        dash(4, 13, 24, bone);
        for (let x of [5, 26]) r(x, 14, 1, 12, bone);
        for (let x of [8, 16]) {
            tile(x, 15, 8, 11, rust);
            line(x + 1, 17, x + 6, 23, bone);
            line(x + 6, 17, x + 1, 23, bone);
        }
        for (let x of [1, 6, 24, 29]) r(x, 26, 2, 4, wood);
        dash(1, 27, 7, path);
        dash(24, 27, 7, path);
    }
    function barnLot(keys, approach) {
        replaceArt(
            keys,
            () => {
                base();
                weatheredGround(16, 19, 14, 11, ["#576952", "#676c50", "#797053"]);
                approach();
                const lot = grid;
                return seq(4).map((d) => {
                    grid = turnSiteGrid(
                        lot.map((row) => row.slice()),
                        d,
                    );
                    barnFront();
                    const [x, y, w, h] = [
                        [12, 25, 8, 3],
                        [26, 12, 3, 8],
                        [12, 1, 8, 3],
                        [3, 12, 3, 8],
                    ][d];
                    tile(x, y, w, h, gold);
                    return grid;
                });
            },
            { rotates: true, directional: true },
        );
    }
    // Fixed farms have their own continuous drives and fences in countryside.js.
    barnLot("farm_3_internal desolatebarn", () => r(13, 27, 6, 5, path));
}
