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
            base(lawn);
            r(14, 0, 4, 13, path);
            for (let [x, y] of [
                [5, 9],
                [25, 8],
                [26, 28],
                [5, 28],
            ])
                tree(x, y);
            roof(6, 10, 20, 14, "clay");
            tile(19, 11, 4, 5, slate);
            dash(20, 12, 2, silver);
            tile(10, 8, 12, 5, wood);
            dash(11, 9, 10, amber);
            tile(12, 7, 8, 3, gold);
            for (let x of [8, 11, 14]) dash(x, 25, 2, wood);
        },
        { rotates: true },
    );
    const { mask, cover } = roofMask();
    cover(6, 10, 20, 14);
    cover(10, 8, 12, 5);
    for (const key of cabins) heightMasks.set(key, { mask, outline: maskEdge(mask), chevron: true });
    replaceArt("cave", () => {
        base(lawn);
        for (let [x, y] of [
            [5, 8],
            [26, 8],
            [6, 27],
            [26, 28],
        ])
            tree(x, y);
        r(14, 21, 4, 11, path);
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
    replaceArt("campsite campsite_a", () => {
        base(lawn);
        for (let [x, y] of [
            [4, 8],
            [26, 8],
            [5, 26],
            [26, 27],
        ])
            tree(x, y);
        oval(16, 17, 12, 10, "#747055");
        for (const [x, y, c] of [
            [3, 6, amber],
            [17, 9, teal],
        ]) {
            poly(ink, x, y + 10, x + 6, y, x + 13, y + 10);
            poly(c, x + 2, y + 9, x + 6, y + 2, x + 11, y + 9);
            poly(deep, x + 4, y + 10, x + 6, y + 5, x + 9, y + 10);
            dash(x, y + 10, 14, ink);
        }
        oval(15, 24, 5, 3, slate);
        oval(15, 23, 4, 2, ink);
        r(13, 21, 5, 3, red);
        r(15, 19, 2, 5, gold);
        dash(13, 24, 5, amber);
    });
    replaceArt(
        "trailhead trailhead_shack_z0 trailhead_outhouse_z0",
        () => {
            base(lawn);
            r(14, 0, 5, 32, path);
            r(3, 20, 26, 12, pave);
            for (let [x, y] of [
                [5, 8],
                [26, 9],
                [5, 18],
                [26, 18],
            ])
                tree(x, y);
            tile(12, 22, 8, 3, gold);
            const ground = grid;
            return seq(4).map((d) => {
                grid = turnSiteGrid(
                    ground.map((row) => row.slice()),
                    d,
                );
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
                base("#596348");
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
    barnLot("farm_3 farm_3_internal farm_3_frontage desolatebarn barn_aban1", () => r(13, 27, 6, 5, path));
    barnLot("2farm_4", () => r(13, 26, 19, 4, path));
    barnLot("2farm_3", () => {
        r(0, 26, 18, 4, path);
        r(12, 26, 6, 6, path);
    });
    barnLot("2farm_8", () => r(13, 26, 19, 4, path));
}
