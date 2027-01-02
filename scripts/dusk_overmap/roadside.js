// Small event scenes on transparent ground.
{
    function debris() {
        weatheredGround(16, 17, 13, 12, ["#633f342e", "#432f2d86", "#33282bd6"]);
        for (const [x, y] of [[4, 14], [7, 22], [21, 26], [24, 9], [10, 5], [26, 20]]) {
            dash(x - 1, y + 1, 4, ink);
            dash(x, y, 2, rnd(2) ? silver : rust);
        }
    }

    function flames(x, y) {
        poly("#812e2b", x - 4, y, x - 3, y - 6, x, y - 4, x + 2, y - 9, x + 4, y);
        poly(red, x - 3, y, x - 2, y - 5, x, y - 2, x + 2, y - 7, x + 3, y);
        r(x - 1, y - 2, 3, 3, gold);
        dash(x, y - 3, 1, bone);
        dash(x, y - 8, 1, amber);
    }

    discovery("mx_helicopter", () => {
        debris();
        // A nose-down cabin with a broken skid and drooping main rotor.
        poly(ink, 2, 7, 6, 7, 8, 13, 18, 15, 17, 21, 4, 16);
        poly("#959c79", 4, 9, 6, 12, 7, 15, 16, 16, 15, 19, 5, 15);
        line(3, 16, 9, 10, ink, 2);
        line(3, 16, 9, 10, gold);
        line(3, 10, 9, 16, ink, 2);
        line(3, 10, 9, 16, silver);
        trail(ink, 13, 21, 12, 24, 20, 27, 24, 26);
        line(11, 23, 19, 26, silver);
        oval(20, 18, 9, 7, ink);
        oval(20, 18, 8, 6, "#818b6d");
        oval(23, 19, 5, 5, ink);
        oval(24, 19, 3, 4, slate);
        trail(blue, 22, 16, 24, 16, 26, 19, 27, 20);
        r(13, 15, 5, 5, deep);
        dash(13, 15, 5, lichen);
        tile(16, 7, 5, 6, silver);
        trail(ink, 5, 5, 10, 4, 28, 10);
        line(9, 3, 28, 9, ink, 2);
        trail(cold, 5, 4, 10, 3, 28, 9);
        dash(5, 4, 3, gold);
        dash(27, 9, 3, gold);
        flames(10, 23);
    });

    discovery("mx_aircraft", () => {
        debris();
        // A swept wing, a sheared-off wing tip and separated tail section.
        poly(ink, 13, 9, 3, 16, 2, 21, 14, 17, 20, 17, 24, 18, 24, 13, 18, 9);
        poly(silver, 14, 10, 4, 17, 4, 19, 15, 15, 23, 16, 23, 14, 18, 10);
        poly(ink, 26, 15, 30, 18, 29, 23, 24, 20);
        line(26, 17, 28, 20, silver, 2);
        poly(ink, 15, 2, 18, 2, 21, 8, 19, 21, 12, 20, 12, 8);
        poly(cold, 16, 3, 19, 8, 18, 19, 14, 18, 14, 8);
        r(14, 8, 5, 2, slate);
        r(17, 11, 2, 5, silver);
        poly(ink, 11, 21, 17, 22, 17, 25, 21, 29, 6, 27, 11, 24);
        trail(silver, 8, 26, 14, 24, 18, 27);
        r(13, 22, 3, 4, rust);
        flames(21, 21);
    });

    discovery("mx_supplydrop", () => {
        oval(16, 26, 12, 3, "#11222bb0");
        for (const x of [4, 11, 20, 27]) {
            const end = x < 16 ? 12 : 19;
            line(x, 12, end, 21, ink, 2);
            line(x, 12, end, 21, cold);
        }
        // Scalloped orange canopy with alternating fabric panels.
        for (let x = -13; x <= 13; x++) {
            const top = 13 - Math.round(Math.sqrt(169 - x * x) * 0.85);
            const bottom = 12 + Math.round(2 * Math.abs(Math.cos(x * Math.PI / 9)));
            r(16 + x, top, 1, bottom - top + 1, ink);
            const seam = Math.abs(x) / 13;
            r(16 + x, top + 1, 1, bottom - top - 1, seam < 0.3 ? amber : seam < 0.7 ? bone : rust);
        }
        for (const [x, y] of [[4, 21], [19, 20], [10, 18]]) {
            tile(x, y, 10, 9, "#975836");
            dash(x + 1, y + 1, 8, gold);
            line(x + 2, y + 2, x + 7, y + 6, "#e0a65c");
            line(x + 7, y + 2, x + 2, y + 6, "#e0a65c");
        }
    });

    // Paint for a north-south road. Turn the footprint for east-west roads,
    // then redraw vertical details in screen space at their new positions.
    function roadDiscovery(id, draw) {
        seed = hash(id);
        add(id, () => uprightFrames(draw() ?? []).slice(0, 2), { rotates: true, directional: true });
        register(tiles.at(-1));
    }

    roadDiscovery("mx_roadblock", () => {
        // Staggered sandbags on the shoulders, with a gate across both lanes.
        for (const [x, y] of [[2, 19], [18, 9]]) {
            for (const [dx, dy] of [[0, 0], [6, 0], [3, -3]]) {
                tile(x + dx, y + dy, 7, 5, "#97825e");
                dash(x + dx + 1, y + dy + 1, 5, "#e0cc92");
            }
        }
        tile(4, 13, 24, 6, bone);
        for (const x of [6, 12, 18, 24]) line(x - 2, 16, x, 14, red, 2);
        for (const x of [5, 26]) {
            tile(x - 2, 12, 5, 8, "#566553");
            r(x - 1, 13, 3, 2, gold);
        }
    });

    roadDiscovery("mx_bandits_block", () => {
        for (const [x, y, end] of [[5, 11, 20], [5, 20, 10]]) {
            line(x - 2, y - 2, 23, end - 2, ink, 6);
            line(x - 1, y - 1, 24, end - 1, "#734531", 4);
            line(x, y, 25, end, "#bb7845");
            oval(x + 1, y + 1, 3, 3, ink);
            oval(x + 1, y + 1, 2, 2, "#e1ab6c");
        }
        trail(ink, 8, 14, 12, 14, 11, 9);
        tile(13, 11, 8, 9, "#982e34");
        line(14, 12, 19, 18, bone);
        line(14, 18, 19, 12, bone);
    });

    function cone(x, y) {
        r(x - 3, y + 2, 6, 2, ink);
        r(x - 2, y, 4, 3, amber);
        r(x - 1, y - 3, 2, 4, red);
        dash(x - 2, y, 4, bone);
    }

    roadDiscovery("mx_roadworks", () => {
        oval(15, 16, 10, 6, "#906346");
        oval(15, 16, 8, 5, "#342e2e");
        for (const x of [7, 21]) tile(x, 10, 4, 12, silver);
        tile(4, 12, 24, 7, bone);
        for (const x of [5, 11, 17, 23]) line(x, 16, x + 2, 13, "#e46b35", 2);
        return [{ x: 25, y: 24, draw: cone }, { x: 6, y: 7, draw: cone }];
    });

    roadDiscovery("mx_minefield", () => {
        const signs = [{ x: 15, y: 10, draw(x, y) {
            tile(x - 2, y, 4, 10, "#af8460");
            tile(x - 8, y - 7, 16, 12, "#b43c34");
            r(x - 4, y - 5, 8, 5, bone);
            r(x - 2, y - 1, 4, 3, bone);
            for (const dx of [-3, 1]) r(x + dx, y - 3, 2, 2, ink);
        } }];
        for (const [x, y] of [[7, 19], [17, 24], [24, 18]]) {
            signs.push({ x, y, draw(a, b) {
                oval(a, b, 5, 3, ink);
                oval(a, b - 1, 4, 2, "#849264");
                dash(a - 1, b - 3, 3, red);
            } });
        }
        return signs;
    });

    // Overhead vehicles can follow the lane without putting wheels in the air.
    function vehicle(x, y, w, h, paint) {
        for (const axle of [y + 3, y + h - 6]) r(x - 1, axle, w + 2, 4, ink);
        tile(x, y, w, h, paint);
        dash(x + 1, y + 1, w - 2, "#ffffff55");
        for (const side of [x + 1, x + w - 3]) {
            dash(side, y + 1, 2, bone);
            dash(side, y + h - 2, 2, red);
        }
        r(x + 1, y + 3, w - 2, 3, deep);
        dash(x + 2, y + 3, w - 4, teal);
        r(x + 2, y + h - 5, w - 4, 2, deep);
    }

    roadDiscovery("mx_prison_bus", () => {
        vehicle(10, 2, 12, 28, "#bb6636");
        for (const x of [11, 18]) {
            r(x, 10, 3, 14, ink);
            for (let y = 11; y < 24; y += 2) dash(x, y, 3, silver);
        }
        r(15, 9, 2, 15, gold);
    });

    roadDiscovery("mx_swat_truck", () => {
        vehicle(9, 4, 14, 24, "#404f63");
        tile(10, 10, 12, 5, ink);
        r(11, 11, 5, 3, red);
        r(16, 11, 5, 3, "#66beff");
        tile(13, 16, 6, 6, slate);
        for (const x of [10, 21]) r(x, 16, 1, 8, silver);
    });

    roadDiscovery("mx_surrounded_vehicle", () => {
        vehicle(11, 7, 10, 18, "#bc7540");
        return [[7, 8], [16, 4], [25, 11], [5, 18], [13, 26], [24, 23]].map(([x, y]) => ({
            x, y, draw(a, b) {
                oval(a, b + 1, 4, 3, ink);
                oval(a, b - 1, 2, 3, "#819360");
                dash(a - 1, b, 3, "#c1d383");
            },
        }));
    });

    roadDiscovery("mx_mayhem", () => {
        debris();
        vehicle(7, 3, 9, 16, rust);
        vehicle(15, 13, 9, 16, slate);
        trail(amber, 21, 12, 20, 8, 23, 10, 26, 6);
        dash(24, 12, 4, gold);
        return [{ x: 15, y: 19, draw: flames }];
    });
}
