// Keep discovered infestations and wilderness signs legible over existing terrain.
{
    const silk = "#dde9e7";
    const wax = "#ce8c4a";
    const bruise = "#64415d";

    function houseRoof(color, edge) {
        poly("#0c1c24d8", 2, 21, 5, 9, 15, 3, 25, 7, 29, 18, 25, 28, 6, 27);
        poly(ink, 4, 13, 15, 5, 26, 13, 24, 24, 6, 24);
        poly(color, 7, 13, 15, 7, 23, 13, 23, 21, 7, 21);
        trail(edge, 6, 13, 15, 7, 24, 13);
        r(13, 15, 5, 7, deep);
    }

    function web(x, y, size) {
        const anchors = [
            [0, -size],
            [size, -Math.round(size / 2)],
            [size, Math.round(size / 2)],
            [0, size],
            [-size, Math.round(size / 2)],
            [-size, -Math.round(size / 2)],
        ];
        for (const [dx, dy] of anchors) line(x, y, x + dx, y + dy, ink, 3);
        for (const [dx, dy] of anchors) line(x + 1, y + 1, x + dx + 1, y + dy + 1, silver);
        for (const t of [0.37, 0.74]) {
            const points = anchors.map(([dx, dy]) => [x + 1 + Math.round(dx * t), y + 1 + Math.round(dy * t)]);
            trail(silk, ...points.flat(), ...points[0]);
        }
    }

    function spider(x, y) {
        oval(x, y, 4, 4, ink);
        for (const dx of [-1, 1]) {
            for (const dy of [-2, 0, 2]) trail(ink, x + dx, y + dy, x + dx * 4, y + dy - 1, x + dx * 6, y + dy + 2);
        }
        oval(x, y - 1, 3, 2, bruise);
        dash(x - 1, y + 2, 3, red);
    }

    function cell(x, y, color) {
        poly(ink, x, y - 4, x + 5, y - 2, x + 5, y + 2, x, y + 4, x - 5, y + 2, x - 5, y - 2);
        poly(color, x, y - 3, x + 4, y - 1, x + 4, y + 1, x, y + 3, x - 4, y + 1, x - 4, y - 1);
        dash(x - 2, y - 1, 4, gold);
        dash(x - 1, y + 1, 3, "#784534");
    }

    discovery("mx_house_spider", () => {
        houseRoof("#536778", "#98b1bd");
        web(15, 16, 9);
        spider(16, 17);
    });

    discovery("mx_house_wasp", () => {
        houseRoof("#72534c", "#cb9c70");
        for (const [x, y] of [[13, 14], [19, 17], [13, 21], [20, 24]]) cell(x, y, wax);
        trail(gold, 23, 10, 25, 8, 28, 9);
    });

    discovery("mx_spider", () => {
        oval(16, 16, 13, 12, "#21364186");
        web(15, 15, 12);
        spider(16, 16);
    });

    discovery("mx_shia", () => {
        // A snapped trunk and an interrupted trail hint at danger in the woods.
        oval(16, 18, 12, 10, "#182f2baa");
        poly(ink, 5, 21, 7, 9, 14, 5, 16, 10, 11, 14, 10, 23, 7, 26);
        trail("#b08966", 7, 23, 9, 13, 13, 8);
        poly("#293a36", 14, 14, 18, 13, 23, 23, 22, 26, 18, 24);
        trail(lichen, 16, 14, 18, 17, 21, 22);
        for (const [x, y] of [[13, 25], [18, 20], [23, 14]]) {
            oval(x, y, 2, 3, ink);
            dash(x - 1, y, 2, "#bb815d");
        }
        r(24, 6, 2, 5, red);
        dash(24, 12, 2, red);
    });

    discovery("mx_jabberwock", () => {
        oval(16, 16, 13, 11, "#3a2434a8");
        for (let i = 0; i < 3; i++) {
            const x = 8 + i * 6;
            const y = 6 + i * 2;
            poly(ink, x + 3, y - 1, x + 1, y + 8, x - 4, y + 17, x - 5, y + 14, x - 3, y + 7);
            trail(red, x + 2, y + 2, x - 1, y + 9, x - 3, y + 14);
            dash(x, y + 5, 2, "#ffd7a2");
        }
    });

    discovery("mx_elfa", () => {
        oval(16, 17, 11, 12, "#314c5778");
        for (const [x, y] of [[6, 13], [25, 10], [25, 21], [8, 24]]) pip(x, y, "#b5d5c6");
        poly(ink, 9, 26, 11, 15, 12, 9, 16, 5, 21, 9, 21, 16, 24, 25, 20, 28, 12, 28);
        poly("#769b9a", 11, 25, 13, 13, 16, 7, 19, 11, 19, 17, 22, 25, 18, 26, 13, 26);
        oval(16, 12, 2, 2, deep);
        trail(blue, 13, 16, 14, 10, 16, 8, 18, 10);
        trail(cold, 16, 17, 14, 21, 14, 25);
    });

    discovery("mx_marloss_pilgrimage", () => {
        oval(16, 18, 13, 9, "#46384d91");
        trail("#b7a779", 5, 25, 11, 22, 17, 22, 24, 19);
        for (const [x, y] of [[9, 18], [13, 11], [19, 15], [23, 10]]) {
            oval(x, y + 1, 4, 4, ink);
            oval(x, y, 3, 3, "#ab5da5");
            dash(x - 1, y - 2, 3, "#f3bde7");
            dash(x - 1, y + 3, 3, "#aad576");
        }
        for (const [x, y] of [[6, 10], [18, 7], [25, 16]]) dash(x, y, 2, bone);
    });

    discovery("mx_nest_wasp", () => {
        poly("#33281cc0", 6, 7, 24, 7, 28, 17, 25, 24, 17, 30, 8, 26, 4, 19);
        trail("#bc9769", 5, 7, 15, 4, 25, 7);
        r(15, 5, 3, 7, "#794e36");
        for (const [x, y] of [[12, 12], [20, 12], [8, 18], [16, 18], [24, 18], [12, 24], [20, 24]]) cell(x, y, wax);
    });

    discovery("mx_nest_dermatik", () => {
        oval(16, 19, 13, 9, "#183f43b8");
        for (const [x, y] of [[10, 19], [21, 20], [16, 11]]) {
            oval(x + 1, y + 2, 6, 7, ink);
            oval(x, y, 5, 6, "#366a6d");
            oval(x - 1, y - 1, 4, 5, "#78baa0");
            trail("#d6e5a6", x - 3, y + 1, x - 2, y - 3, x + 1, y - 4);
            oval(x + 1, y + 2, 2, 2, bruise);
            dash(x, y + 1, 2, "#f4b5bf");
        }
    });
}
