// Small event scenes on transparent ground. Keep the long diagonals readable
// over both north-south and east-west roads without turning the signs.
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

    discovery("mx_roadblock", () => {
        // Staggered sandbags flank a striped checkpoint arm.
        for (const [x, y] of [[3, 20], [17, 14]]) {
            for (const [dx, dy] of [[0, 0], [6, 0], [3, -3]]) {
                tile(x + dx, y + dy, 7, 5, "#97825e");
                dash(x + dx + 1, y + dy + 1, 5, "#e0cc92");
            }
        }
        line(5, 17, 23, 6, ink, 5);
        for (let i = 0; i <= 18; i++)
            r(6 + i, 18 - Math.round(i * 11 / 18), 2, 3, i % 6 < 3 ? red : bone);
        for (const [x, y] of [[6, 18], [25, 7]]) {
            tile(x - 2, y - 3, 5, 8, "#566553");
            r(x - 1, y - 2, 3, 2, gold);
        }
    });

    discovery("mx_bandits_block", () => {
        for (const [x, y, end] of [[5, 7, 24], [5, 23, 6]]) {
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

    discovery("mx_roadworks", () => {
        oval(14, 16, 10, 6, "#906346");
        oval(14, 16, 8, 5, "#342e2e");
        for (const x of [6, 19]) tile(x, 9, 4, 15, silver);
        tile(3, 12, 23, 7, bone);
        for (const x of [4, 10, 16, 22]) line(x, 16, x + 2, 13, "#e46b35", 2);
        for (const [x, y] of [[23, 23], [5, 6]]) {
            r(x, y, 6, 2, ink);
            r(x + 1, y - 2, 4, 3, amber);
            r(x + 2, y - 5, 2, 4, red);
            dash(x + 1, y - 2, 4, bone);
        }
    });

    discovery("mx_minefield", () => {
        for (const [x, y] of [[7, 19], [17, 24], [24, 17]]) {
            oval(x, y, 5, 3, ink);
            oval(x, y - 1, 4, 2, "#849264");
            dash(x - 1, y - 3, 3, red);
        }
        tile(13, 10, 4, 11, "#af8460");
        tile(7, 3, 16, 12, "#b43c34");
        r(11, 5, 8, 5, bone);
        r(13, 9, 4, 3, bone);
        for (const x of [12, 16]) r(x, 7, 2, 2, ink);
    });

    // Side profiles keep the barred windows, lights and damaged hoods visible.
    function wheels(x, y, span) {
        for (const u of [x, x + span]) {
            oval(u, y, 3, 3, ink);
            oval(u, y, 1, 1, silver);
        }
    }

    discovery("mx_prison_bus", () => {
        tile(2, 8, 25, 14, "#bb6636");
        dash(3, 9, 23, gold);
        r(3, 11, 22, 5, ink);
        for (let x = 4; x < 20; x += 2) r(x, 11, 1, 5, silver);
        r(21, 11, 4, 4, slate);
        tile(25, 15, 5, 7, amber);
        dash(3, 17, 22, ink);
        dash(3, 19, 22, gold);
        wheels(8, 22, 15);
    });

    discovery("mx_swat_truck", () => {
        tile(3, 8, 18, 14, "#404f63");
        tile(19, 10, 7, 12, slate);
        tile(24, 15, 6, 7, "#404f63");
        dash(4, 9, 15, silver);
        for (const x of [5, 9, 13]) r(x, 12, 3, 2, ink);
        r(20, 11, 4, 4, blue);
        dash(4, 17, 24, cold);
        tile(14, 5, 10, 4, ink);
        r(15, 6, 4, 2, red);
        r(19, 6, 4, 2, "#66beff");
        wheels(8, 22, 15);
    });

    function sedan(x, y, paint) {
        tile(x + 3, y, 11, 7, paint);
        r(x + 4, y + 1, 9, 4, deep);
        r(x + 8, y + 1, 1, 4, silver);
        tile(x, y + 5, 18, 6, paint);
        dash(x + 1, y + 6, 16, "#ffffff60");
        dash(x + 15, y + 7, 2, gold);
        wheels(x + 4, y + 10, 9);
    }

    discovery("mx_surrounded_vehicle", () => {
        for (const [x, y] of [[8, 7], [18, 6], [26, 12], [5, 17], [13, 24], [24, 24]]) {
            oval(x, y + 1, 4, 3, ink);
            oval(x, y - 1, 2, 3, "#819360");
            dash(x - 1, y, 3, "#c1d383");
        }
        sedan(7, 10, "#bc7540");
    });

    discovery("mx_mayhem", () => {
        debris();
        sedan(3, 7, rust);
        sedan(11, 15, slate);
        trail(amber, 21, 12, 20, 8, 23, 10, 26, 6);
        dash(24, 12, 4, gold);
        flames(15, 19);
    });
}
