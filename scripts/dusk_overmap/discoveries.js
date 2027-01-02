// Auto-notes are drawn over the original terrain. Leave the canvas clear
// outside the feature so the same drawing works on grass, roads and woods.
function discovery(ids, draw) {
    seed = hash(asList(ids)[0]);
    add(ids, draw);
    register(tiles.at(-1));
}

{
    discovery("mx_portal mx_portal_in", () => {
        // Offset the two lips of a jagged opening. Let terrain show through
        // the glow, with a few stars visible in the space between the lips.
        const left = [21, 2, 12, 10, 14, 12, 7, 19, 12, 19, 10, 29];
        const right = [21, 2, 20, 10, 24, 11, 18, 18, 20, 20, 10, 29];
        for (let y = 1; y < 31; y++) {
            for (let x = 1; x < 31; x++) {
                const d = Math.hypot(x - 16 + (y - 16) * 0.36, (y - 16) * 0.74);
                if (d < 13) r(x, y, 1, 1, d > 10 ? "#8052ab35" : d > 8 ? "#60348178" : "#321b57cd");
            }
        }
        trail("#a884ef", 3, 11, 9, 14, 7, 15, 12, 16);
        trail("#55c8dc", 19, 17, 26, 17, 24, 20, 29, 22);
        trail("#ca70ca", 10, 23, 5, 24, 3, 27);
        poly("#120e29", ...left, 20, 20, 18, 18, 24, 11, 20, 10);
        trail("#f087d8", ...left);
        trail("#6ce9ea", ...right);
        trail("#fff3ff", 16, 7, 13, 10, 15, 12);
        trail("#dcffff", 22, 12, 17, 18, 19, 20);
        for (const [x, y] of [[5, 8], [16, 14], [14, 20], [26, 7], [24, 24]]) {
            dash(x - 1, y, 3, "#bc9ae9");
            r(x, y - 1, 1, 3, cold);
        }
    });

    discovery("mx_fallen_shed", () => {
        weatheredGround(16, 19, 14, 10, ["#786a4344", "#7662499a", "#51413c"]);
        // Splintered frame, missing rafters and a slipped sheet of tin.
        poly(ink, 5, 22, 6, 10, 14, 5, 25, 11, 24, 23);
        for (const x of [7, 10, 18, 21]) {
            r(x, 12, 2, 10, "#926349");
            r(x, 13, 1, 7, "#c28e5c");
        }
        trail("#e1b272", 5, 11, 14, 5, 24, 11);
        line(9, 11, 21, 11, "#a07752", 2);
        line(6, 20, 10, 15, "#e1b272");
        line(14, 5, 11, 13, "#b78b69");
        poly("#263339", 15, 13, 24, 9, 29, 17, 19, 23);
        for (let i = 0; i < 8; i++) {
            const y = 14 - Math.floor(i / 2);
            line(16 + i, y, 20 + i, y + 7, i % 2 ? "#667175" : "#afa497");
        }
        line(11, 21, 18, 25, "#ce965b", 2);
        line(5, 25, 13, 23, "#9e704b");
        dash(22, 24, 4, "#b5875e");
    });

    discovery("mx_grove", () => {
        weatheredGround(16, 17, 15, 13, ["#25473560", "#203f34ad", "#224434"]);
        for (const [x, y] of [[15, 7], [8, 12], [22, 12], [15, 16], [9, 21], [22, 22]]) {
            r(x, y + 2, 2, 5, "#966643");
            oval(x + 1, y + 1, 6, 5, "#1b3831");
            oval(x, y, 5, 4, "#678345");
            oval(x - 1, y - 1, 4, 3, "#a5b456");
            dash(x - 2, y - 3, 4, "#e2d781");
            dash(x + 2, y, 2, "#c1c769");
        }
    });
    discovery("mx_trees", () => {
        for (const [x, y] of [[12, 10], [20, 13], [7, 18], [14, 22], [24, 22]]) tree(x, y, 1);
    });
    discovery("mx_shrubbery", () => {
        for (const [x, y] of [[9, 10], [19, 8], [23, 16], [14, 17], [7, 21], [19, 24]]) {
            drawCrown(x, y, 3, 3);
            drawCrown(x - 3, y + 1, 2, 4);
            dash(x, y, 2, "#e39667");
        }
    });

    const clumps = [[12, 7], [20, 10], [6, 14], [14, 17], [24, 19], [9, 23], [19, 25]];
    discovery("mx_clearcut", () => {
        weatheredGround(15, 16, 15, 14, ["#82734860", "#80714bc9", "#796343"]);
        for (const [x, y] of clumps) {
            oval(x, y + 2, 4, 2, "#453d34");
            r(x - 2, y, 5, 3, "#965e3d");
            oval(x, y, 3, 1, "#d7ac6e");
            dash(x - 1, y, 2, "#a26e43");
        }
    });
    function tufts(straw, tip) {
        for (const [x, y] of clumps) {
            oval(x, y + 1, 4, 1, "#332e2d90");
            for (let i = -2; i <= 2; i += 2) {
                const h = 3 + rnd(4);
                line(x + i / 2, y, x + i, y - h, straw);
                dash(x + i, y - h, 1, tip);
            }
        }
    }
    discovery("mx_grass", () => tufts("#90aa5e", "#e2d38d"));
    discovery("mx_clay_deposit", () => {
        weatheredGround(16, 16, 14, 12, ["#a6684066", "#9e6246", "#bf7d55"]);
        trail("#773e36", 6, 15, 14, 17, 20, 12, 24, 13);
        trail("#773e36", 14, 17, 16, 20, 14, 25);
        for (const [x, y] of [[10, 11], [16, 8], [19, 19], [8, 20]]) dash(x, y, 4, "#dda06e");
    });

    function snag(x, y, bark, light) {
        oval(x, y, 5, 2, "#27232ac0");
        line(x, y, x - 1, y - 13, bark, 3);
        line(x, y - 6, x - 6, y - 10, bark, 2);
        line(x, y - 4, x + 6, y - 9, bark, 2);
        trail(light, x, y - 1, x - 1, y - 12, x + 2, y - 16);
        trail(light, x, y - 6, x - 6, y - 10, x - 6, y - 13);
        trail(light, x + 1, y - 4, x + 6, y - 9, x + 6, y - 12);
    }
    discovery("mx_dead_vegetation mx_point_dead_vegetation", () => {
        weatheredGround(16, 17, 15, 13, ["#9f854459", "#948054c2", "#736144"]);
        tufts("#c2975a", "#edcd80");
        snag(18, 21, "#493b38", "#d9bb89");
    });
    discovery("mx_burned_ground mx_point_burned_ground", () => {
        weatheredGround(16, 17, 15, 14, ["#302f3266", "#37353add", "#24252e"]);
        snag(13, 21, ink, "#847475");
        for (const [x, y] of clumps) {
            dash(x, y, 3, "#a04932");
            dash(x, y, 1, "#ffa454");
        }
    });
    discovery("mx_mass_grave", () => {
        weatheredGround(16, 17, 14, 12, ["#58423670", "#73533d", "#432f30"]);
        for (const [x, y] of [[10, 13], [21, 12], [16, 21]]) {
            oval(x, y + 1, 5, 2, "#372c2d");
            r(x - 2, y - 8, 5, 10, ink);
            r(x - 5, y - 6, 11, 5, ink);
            r(x - 1, y - 7, 3, 8, "#c6bda1");
            r(x - 4, y - 5, 9, 2, "#e2d6b1");
        }
    });
}
