// Paint flooded structures at the scale of the whole deck. Each slice is turned
// back to its terrain's canonical facing before the overmap renderer uses it.
{
    const bedrock = "#242f3b",
        deepLake = "#1b4156",
        hullDark = "#132a3a",
        bulkhead = "#527785",
        machinery = "#45616b",
        rustedSteel = "#825848",
        hatchLight = "#88b3aa";

    function submergedDeck(site, z, background, draw, sideways = false) {
        const { positions } = sitePlacements["overmap_special/" + site];
        const layer = positions.filter(([, p]) => p && p[2] === z);
        const left = Math.min(...layer.map(([, p]) => p[0]));
        const top = Math.min(...layer.map(([, p]) => p[1]));
        const w = 32 * (Math.max(...layer.map(([, p]) => p[0])) - left + 1);
        const h = 32 * (Math.max(...layer.map(([, p]) => p[1])) - top + 1);
        seed = hash(site + z);
        const [width, height] = sideways ? [h, w] : [w, h];
        grid = blank(width, height);
        ox = oy = 0;
        lot(0, 0, width, height, background);
        draw(width, height);
        const sheet = sideways ? turnSiteGrid(grid, 3) : grid;
        for (const [key, [x, y], raw] of layer) {
            const a = (x - left) * 32,
                b = (y - top) * 32;
            const part = sheet.slice(b, b + 32).map((row) => row.slice(a, a + 32));
            const suffix = raw.slice(key.length + 1);
            const facing = suffix ? ["north", "east", "south", "west"].indexOf(suffix) : 0;
            if (facing < 0) throw Error("Unexpected submerged terrain facing " + raw);
            const rotates = !terrain[key].includes("NO_ROTATE");
            replaceArt(key, () => { grid = turnSiteGrid(part, facing); }, { rotates });
        }
    }

    function floodedHull(w, h, floor, trim, inset, bow) {
        const top = inset,
            lower = h - inset - 1;
        poly(hullDark, 3, h / 2, bow, top, w - 8, top, w - 3, top + 4,
            w - 3, lower - 4, w - 8, lower, bow, lower);
        poly(trim, 6, h / 2, bow + 1, top + 1, w - 8, top + 1, w - 5, top + 5,
            w - 5, lower - 5, w - 8, lower - 1, bow + 1, lower - 1);
        poly(floor, 9, h / 2, bow + 3, top + 3, w - 9, top + 3, w - 7, top + 6,
            w - 7, lower - 6, w - 9, lower - 3, bow + 3, lower - 3);
    }

    function cargoStack(x, y, w, h, color) {
        panel(x, y, w, h, color, "#8d9390", hullDark);
        for (let i = x + 4; i < x + w - 3; i += 3) r(i, y + 2, 1, h - 5, "#1d3b4a65");
    }

    for (const z of [-5, -4, -3]) {
        // Draw the original bow-to-stern order and turn the sheet east to
        // match the special's authored placement.
        submergedDeck("sunken_cargo_ship", z, deepLake, (w, h) => {
            if (z === -5) {
                floodedHull(w, h, "#2b5462", rustedSteel, 4, 15);
                dash(18, 15, 72, hullDark);
            }
            for (let i = 0; i < 5; i++) {
                const x = 15 + i * 12;
                const fill = z === -3 ? "#446373" : i % 2 ? "#57736f" : rustedSteel;
                cargoStack(x, 6, 11, 9, fill);
                cargoStack(x, 18, 11, 8, fill);
            }
            panel(77, 6, 16, 21, machinery, bulkhead, hullDark);
            if (z === -3) {
                r(80, 11, 9, 2, hatchLight);
                for (const x of [80, 86]) r(x, 16, 3, 5, "#244a5e");
            } else {
                for (const y of [10, 17]) {
                    r(80, y, 7, 4, "#2a4954");
                    dash(81, y, 5, hatchLight);
                    r(89, y, 2, 3, rustedSteel);
                }
            }
        }, true);
    }

    submergedDeck("sunken_ship_wood", -5, deepLake, (w, h) => {
        floodedHull(w, h, "#655c4d", "#998065", 7, 14);
        for (let y = 10; y < 23; y += 3) dash(15, y, 39, "#453d39");
        for (const x of [16, 29, 44, 55]) {
            r(x, 8, 1, 16, "#b39a71");
            if (x !== 29) r(x + 1, 9, 2, 14, "#343e40");
        }
        panel(25, 11, 9, 10, "#453e38", "#b09573", "#313d3c");
        line(42, 10, 50, 17, "#938465", 2);
        dash(39, 20, 10, "#254b57");
        dash(41, 21, 8, "#315b65");
        for (const [x, y] of [[13, 7], [22, 25], [39, 26], [59, 9]]) {
            dash(x, y, 4, "#756b56");
            dash(x + 1, y + 2, 3, "#426268");
        }
    });

    submergedDeck("Shipwreck", -1, bedrock, (w, h) => {
        floodedHull(w, h, "#40616d", rustedSteel, 9, 11);
        dash(14, 15, 44, "#244c60");
        for (const x of [14, 27, 45]) {
            r(x, 11, 7, 4, "#273b46");
            dash(x + 1, 11, 4, bulkhead);
        }
        r(37, 12, 1, 9, hullDark);
        r(18, 17, 15, 3, "#305c70");
        r(40, 17, 8, 2, "#315b71");
        panel(52, 13, 6, 7, "#45616b", hatchLight, hullDark);
        for (let i = 0; i < 3; i++) dash(54, 15 + i, 2, "#a0ada6");
    });

    // The carrier's waterline silhouettes are shared with the lake, while the
    // flooded hold shows transverse bulkheads and an uninterrupted passage.
    submergedDeck("aircraft_carrier", -1, deepLake, (w, h) => {
        poly(hullDark, 49, 1, 65, 15, 70, 57, 71, h - 48, 63, h - 13,
            50, h - 3, 34, h - 9, 25, h - 48, 23, 57, 31, 15);
        poly(bulkhead, 49, 5, 63, 17, 68, 57, 69, h - 48, 61, h - 14,
            50, h - 6, 36, h - 11, 27, h - 48, 25, 57, 33, 17);
        poly("#2b515d", 49, 9, 60, 19, 65, 60, 66, h - 48, 58, h - 16,
            50, h - 9, 39, h - 14, 30, h - 48, 28, 60, 36, 19);
        r(43, 22, 10, h - 46, "#234455");
        r(43, 22, 1, h - 46, "#64818a");
        r(52, 22, 1, h - 46, "#182f3f");
        for (let y = 62; y < h - 42; y += 19) {
            for (const x of [30, 53]) {
                dash(x, y, 13, hullDark);
                dash(x, y + 1, 13, bulkhead);
                if ((x + y) % 3) cargoStack(x + 2, y + 4, 9, 10, machinery);
                else {
                    oval(x + 7, y + 9, 4, 4, hullDark);
                    oval(x + 7, y + 8, 3, 3, rustedSteel);
                    dash(x + 5, y + 7, 4, "#a38d73");
                }
            }
        }
        for (const y of [26, h - 33]) panel(44, y, 7, 10, machinery, hatchLight, hullDark);
    });

    for (const z of [-1, -4, -5]) {
        submergedDeck("oil_platform", z, deepLake, (w, h) => {
            if (z === -5) {
                // The footing below the four columns is a single bedplate.
                poly(hullDark, 26, 11, w - 25, 11, w - 14, 24, w - 14, h - 24,
                    w - 25, h - 12, 25, h - 12, 13, h - 24, 13, 24);
                poly("#29434e", 27, 14, w - 26, 14, w - 17, 25, w - 17, h - 25,
                    w - 26, h - 15, 26, h - 15, 16, h - 25, 16, 25);
                for (const y of [17, 40, 62, 85, 108]) dash(22, y, 52, "#365762");
            }
            for (const y of [29, 99]) for (const x of [22, 75]) {
                const radius = z === -1 ? 8 : 11;
                oval(x, y, radius + 1, radius, hullDark);
                oval(x, y, radius, radius - 1, "#506a6c");
                oval(x, y, radius - 2, radius - 3, "#243d49");
                oval(x, y, radius - 4, radius - 4, "#aa8860");
                oval(x, y, radius - 5, radius - 5, "#5e6961");
                dash(x - 2, y - 3, 5, hatchLight);
                r(x - 2, y, 4, 4, hullDark);
            }
            const cx = Math.floor(w / 2),
                cy = Math.floor(h / 2);
            if (z !== -1) oval(cx, cy, 10, 9, hullDark);
            oval(cx, cy, 5, 5, "#23404d");
            oval(cx, cy, 3, 3, bulkhead);
            r(cx - 1, cy - 2, 2, 4, rustedSteel);
        });
    }

    function hatch(x, y, width, height) {
        panel(x, y, width, height, "#264453", hatchLight, hullDark);
        for (let i = 2; i < height - 2; i += 2) dash(x + 2, y + i, width - 4, "#b5c6aa");
    }

    for (const depth of [1, 2, 3, 4, 5]) {
        submergedDeck("Freshwater Research Station", -depth, deepLake, () => {
            if (depth <= 2) {
                if (depth === 2) {
                    oval(16, 16, 10, 11, "#294d56");
                    oval(16, 16, 8, 9, "#365962");
                    for (const [x, y] of [[9, 11], [10, 19], [20, 9], [21, 22]]) dash(x, y, 3, "#49707a");
                }
                oval(16, 16, 5, 6, hullDark);
                hatch(13, 11, 6, 10);
            } else if (depth === 3) {
                panel(8, 4, 16, 24, machinery, hatchLight, hullDark);
                hatch(13, 12, 6, 9);
                dash(11, 7, 10, "#7eaeae");
                dash(11, 24, 10, "#7eaeae");
                r(10, 10, 1, 12, "#609c9b");
                r(21, 10, 1, 12, "#609c9b");
            } else if (depth === 4) {
                panel(3, 10, 25, 13, "#36545b", hatchLight, hullDark);
                r(6, 14, 5, 6, "#326c7e");
                dash(6, 15, 5, bulkhead);
                hatch(14, 12, 6, 8);
                r(22, 13, 3, 5, "#9a815d");
            } else {
                oval(16, 17, 13, 10, "#2d535c");
                for (const x of [9, 15, 20]) {
                    r(x, 15, 3, 6, "#5d7e7d");
                    dash(x, 15, 3, hatchLight);
                    dash(x, 21, 3, hullDark);
                }
                dash(11, 10, 10, "#54818b");
            }
        });
    }

    submergedDeck("Lighthouse Island", -1, bedrock, () => {
        // The cellar is excavated out of a small island. Fill the corners with
        // water using the same subdued palette as the surrounding depth.
        poly(deepLake, 0, 0, 13, 0, 9, 6, 6, 9, 0, 11);
        poly(deepLake, 31, 0, 25, 0, 31, 8);
        poly(deepLake, 0, 25, 7, 29, 13, 31, 0, 31);
        poly(deepLake, 31, 26, 26, 27, 24, 31, 31, 31);
        panel(11, 11, 13, 15, "#4c534f", "#86918a", hullDark);
        hatch(14, 12, 6, 8);
        dash(14, 22, 7, "#967a5a");
    });
}
