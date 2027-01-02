{
    const rotating = { rotates: true };
    // Fixed roads and drains don't receive the linear terrain's subtile mask.
    // Use their neighbors in the same placement, then undo the placement facing.
    const masks = new Map();
    for (const { positions } of Object.values(read("placements"))) {
        const cells = new Map(positions.filter(([, p]) => p).map(([k, p]) => [String(p), k]));
        for (const [k, p, raw] of positions) {
            if (!p || owners.has(k) || !["road", "sewer"].includes(names[k])) continue;
            const [x, y, z] = p,
                turn = Math.max(0, ["north", "east", "south", "west"].indexOf(raw.split("_").pop()));
            let m = 0;
            for (const [i, [a, b]] of [
                [0, -1],
                [1, 0],
                [0, 1],
                [-1, 0],
            ].entries()) {
                let other = cells.get(String([x + a, y + b, z]));
                if (names[other] === names[k]) m |= [8, 2, 1, 4][(i + 4 - turn) % 4];
            }
            if (!masks.has(k)) masks.set(k, new Set());
            masks.get(k).add(m);
        }
    }
    for (let k of group("road", "sewer")) {
        if (owners.has(k)) continue;
        let options = masks.get(k),
            m = options?.size === 1 ? [...options][0] : 0;
        if ([1, 8].includes(m)) m = 9;
        if ([2, 4].includes(m)) m = 6;
        claim([k], () => route(m || 9, names[k]), rotating);
    }
    for (let y = 0; y < 6; y++)
        for (let x = 0; x < 8; x++) {
            let id = "speedway_" + x + "_" + y;
            if (names[id] !== "speedway") continue;
            replaceArt(
                [id],
                () => {
                    base(meadow);
                    for (let i = 0; i < 32; i++)
                        for (let j = 0; j < 32; j++) {
                            let u = x * 32 + i,
                                v = y * 32 + j;
                            let distance = Math.hypot(
                                Math.max(0, Math.abs(u - 127.5) - 64),
                                Math.max(0, Math.abs(v - 95.5) - 32),
                            );
                            let d = Math.abs(distance - 48);
                            if (d < 12)
                                r(
                                    i,
                                    j,
                                    1,
                                    1,
                                    d > 10
                                        ? ink
                                        : d > 8
                                          ? ((u + v) >> 3) % 2
                                              ? bone
                                              : rust
                                          : d < 1
                                            ? chalk
                                            : tar,
                                );
                        }
                },
                rotating,
            );
        }
    claim(
        group("bleachers"),
        () => {
            base();
            for (let y = 4; y < 29; y += 5) {
                r(0, y, 32, 4, deep);
                dash(0, y, 32, silver);
                dash(0, y + 1, 32, slate);
            }
        },
        rotating,
    );
    for (let y = 0; y < 3; y++)
        for (let x = 0; x < 5; x++) {
            replaceArt(
                ["football_field_" + "abc"[y] + (x + 1)],
                () => {
                    base(lawn);
                    at(-x * 32, -y * 32, () => {
                        r(5, 8, 150, 80, chalk);
                        r(7, 10, 146, 76, "#477658");
                        for (let i of [7, 140]) r(i, 10, 13, 76, slate);
                        for (let i = 20; i <= 140; i += 12) {
                            r(i, 10, 1, 76, cold);
                            for (let j of [34, 60])
                                for (let n = 2; n < 12; n += 3) dash(n + i, j, 1, silver);
                        }
                        for (let i of [11, 148]) {
                            r(i, 41, 2, 14, gold);
                            dash(i - 2, 47, 6, gold);
                        }
                        oval(80, 48, 10, 8, ink);
                        oval(80, 48, 8, 6, rust);
                        dash(76, 48, 9, bone);
                    });
                },
                rotating,
            );
        }
    const matching = (pattern) => ids.filter((i) => pattern.test(names[i]));
    function cellarRoom(kind, up, down) {
        base("#242f3b", 22);
        for (const [x, y, width] of [[2, 6, 4], [25, 24, 4], [7, 28, 6], [21, 2, 5]]) {
            dash(x, y, width, "#344350");
            dash(x, y + 1, width, "#192635");
        }

        // Show a cutaway chamber against the rock with stairs inset into
        // its wall. A basement label alone does not imply a known route.
        const rough = kind === "farm";
        const wide = kind === "public";
        const x = wide ? 4 : rough ? 7 : 6;
        const y = rough ? 7 : 5;
        const width = 32 - 2 * x;
        const height = 32 - 2 * y;
        const floor = rough ? "#514739" : "#3c4851";
        const wall = rough ? "#897965" : "#74818b";
        panel(x, y, width, height, floor, wall, "#182530");
        dash(x + 2, y + 2, width - 4, rough ? "#5c5247" : "#505e69");
        for (let j = y + 5; j < y + height - 3; j += 4)
            dash(x + 3, j, width - 7, rough ? "#5c5247" : "#45545f");

        if (wide) {
            r(14, 8, 2, 7, "#78858b");
            r(14, 20, 2, 6, "#78858b");
            panel(20, 9, 5, 13, "#586069", "#7d838c", "#343940");
        } else {
            panel(x + 3, y + 4, 5, 10, "#6d6255", "#9d8b73", "#3e3935");
            tile(x + 4, y + height - 7, 5, 4, rough ? "#817450" : "#6e7777");
        }
        if (up) {
            const u = wide ? 9 : 18;
            r(u - 1, 7, 7, 10, "#283641");
            for (const j of [8, 10, 12, 14]) dash(u, j, 5, j < 11 ? chalk : "#7f969e");
        }
        if (down) {
            r(17, 18, 7, 7, ink);
            for (const j of [19, 21, 23]) dash(18, j, 5, j === 19 ? "#7f969e" : "#516873");
        }
    }
    const cellarGroups = new Map();
    for (const key of matching(/basement|cellar/)) {
        if (owners.has(key)) continue;
        const label = names[key];
        const institutional = label !== "basement" || /^(urban_|retirement_community_b_|necropolis_b_)/.test(key);
        const kind = /farm|cellar/.test(label) ? "farm" : institutional ? "public" : "home";
        const flags = terrain[key],
            up = flags.includes("KNOWN_UP"),
            down = flags.includes("KNOWN_DOWN"),
            rotates = !flags.includes("NO_ROTATE");
        const signature = [kind, up, down, rotates].join("/");
        if (!cellarGroups.has(signature))
            cellarGroups.set(signature, { kind, up, down, rotates, keys: [] });
        cellarGroups.get(signature).keys.push(key);
    }
    for (const { kind, up, down, rotates, keys } of cellarGroups.values())
        claim(keys, () => cellarRoom(kind, up, down), { rotates });

    claim(matching(/park underground|lost level/), () => {
        base("#1d3140");
        panel(4, 4, 24, 24, slate, "#70929b", deep);
        r(8, 8, 16, 16, tar);
        for (let j = 0; j < 4; j++) dash(10 + j * 2, 11 + j * 3, 11 - j * 2, silver);
    });
    claim(group("prison", "island prison"), () => {
        base(pave);
        for (let y = 3; y < 30; y += 7) {
            r(1, y, 30, 5, deep);
            for (let x = 3; x < 30; x += 5) r(x, y, 2, 5, slate);
        }
    });
    claim(
        matching(/parking|^lot$/),
        () => {
            base(pave);
            for (let x = 3; x < 32; x += 7) for (let y of [1, 22]) r(x, y, 1, 9, chalk);
        },
        rotating,
    );
    claim(
        matching(/subway|open sewer|sewer\?/),
        () => {
            base(deep);
            r(10, 0, 12, 32, tar);
            for (let y = 1; y < 32; y += 4) dash(11, y, 10, sandColor());
            for (let x of [13, 18]) r(x, 0, 1, 32, silver);
            panel(3, 9, 26, 15, slate, blue, ink);
            for (let y = 12; y < 21; y += 3) dash(9, y, 14, gold);
        },
        rotating,
    );
    function sandColor() {
        return "#b08a5a";
    }
    claim(matching(/triffid|vibrant field/), () => {
        base(fir);
        for (let i = 0; i < 9; i++) {
            let a = (i * 2 * Math.PI) / 9;
            line(15, 15, 15 + 16 * Math.cos(a), 15 + 16 * Math.sin(a), pine, 3);
        }
        oval(16, 16, 7, 7, ink);
        oval(16, 16, 5, 5, "#bf664b");
        oval(16, 16, 2, 2, gold);
    });
    claim(
        group("marina", "dock", "boat rental"),
        () => {
            water();
            r(13, 0, 6, 32, ink);
            r(14, 0, 4, 32, "#b48b69");
            for (let y of [6, 21]) {
                r(2, y, 28, 4, ink);
                r(3, y + 1, 26, 2, "#c09c7b");
            }
        },
        rotating,
    );
    claim(
        matching(/golf course|community park$|^park$|courtyard|^plaza$/),
        () => {
            base(meadow);
            r(13, 0, 6, 32, "#948974");
            r(0, 13, 32, 6, "#948974");
            oval(7, 25, 4, 3, teal);
            const paths = grid;
            return seq(4).map((facing) => {
                grid = turnSiteGrid(paths, facing).map((row) => row.slice());
                for (const anchor of [
                    { x: 8, y: 10, type: 0 },
                    { x: 23, y: 23, type: 1 },
                ]) {
                    const { x, y, type } = turnSiteSign(anchor, facing);
                    tree(x, y, type);
                }
                return grid;
            });
        },
        { rotates: true, directional: true },
    );
    claim(
        group("baseball field", "stadium field"),
        () => {
            base(meadow);
            poly("#b79061", 1, 16, 16, 2, 31, 16, 16, 30);
            poly(lawn, 5, 16, 16, 6, 27, 16, 16, 26);
            for (let [x, y] of [
                [15, 2],
                [15, 27],
                [2, 15],
                [27, 15],
            ])
                r(x, y, 3, 3, bone);
        },
        rotating,
    );
    claim(matching(/drive-in theater|miniature railway|luna park|^zoo$/), () => {
        base();
        oval(16, 15, 13, 13, ink);
        oval(16, 15, 11, 11, amber);
        oval(16, 15, 9, 9, lawn);
        for (let i = 0; i < 8; i++) {
            let a = (i * Math.PI) / 4;
            line(15, 14, 15 + Math.cos(a) * 12, 14 + Math.sin(a) * 12, silver, 2);
        }
        oval(16, 15, 4, 4, rust);
    });
    claim(
        matching(/mansion|private resort|farm house/),
        () => {
            base(lawn);
            r(13, 0, 6, 32, sandColor());
            roof(1, 6, 30, 18, "clay");
            roof(9, 12, 14, 15, "brick");
            dash(12, 6, 8, gold);
        },
        rotating,
    );
    claim(
        matching(/mall|megastore|superstore|convention center|airport terminal|railroad station/),
        () => {
            base(pave);
            panel(1, 2, 30, 28, slate, silver, deep);
            for (let x = 4; x < 26; x += 8) panel(x, 8, 7, 13, teal, cold, deep);
            for (let i = 4; i < 29; i += 6) dash(i, 4, 4, gold);
        },
        rotating,
    );
    claim(
        matching(/office tower|dense urban|projects|apartment|tower|hotel|motel/),
        () => {
            base(pave);
            panel(2, 2, 28, 28, slate, silver, deep);
            for (let y = 6; y < 28; y += 5) dash(5, y, 21, teal);
            panel(10, 10, 12, 12, pave, blue, ink);
            r(13, 13, 4, 4, deep);
        },
        rotating,
    );
    for (let n of [
        "police station",
        "fire station",
        "hospital",
        "school",
        "regional school",
        "retirement community entrance",
    ]) {
        claim(group(n), () => {
            base(pave);
            panel(2, 4, 28, 24, slate, silver, deep);
            badge(
                16,
                16,
                n === "hospital" ? "med" : n.includes("school") ? "book" : "home",
                n === "hospital" ? medicalGreen : n.startsWith("police") ? slate : rust,
            );
        });
    }
}
{
    claim("shelter_under shelter_vandal_under", () => {
        base(deep);
        panel(3, 3, 26, 26, slate, silver, ink);
        badge(16, 16, "home", "#25798a");
    });
    claim(
        group("landscaping supply co", "landscaping supply co roof", "zoo pavilion"),
        () => {
            base();
            roof(5, 6, 22, 14, "pine");
            return pineFrames([5, 26, 1], [15, 26, 1], [25, 26, 1]);
        },
        { rotates: true, directional: true },
    );
    claim("omt_obsolete", () => {
        base(meadow);
        for (let x = 0; x < 32; x += 4) line(x, 14 + rnd(6), x + 5, 12 + rnd(6), "#8d556e", 3);
    });
    claim("pd_border", () => base("#192838", 0));
    claim("mapgen-test test debug_ramps", () => {
        base(deep);
        for (let i = 0; i < 4; i++) r(4 + i * 6, 22 - i * 5, 6, 4, gold);
    });
    claim(group("crater", "cavern", "mound of dirt"), () => {
        base("#4e5248");
        oval(16, 16, 14, 11, "#756656");
        oval(16, 15, 12, 9, deep);
        oval(16, 14, 9, 7, ink);
    });
}
claim(
    "car_corner_aban1",
    () => {
        base();
        r(5, 0, 9, 23, pave);
        r(5, 14, 27, 9, pave);
        tree(24, 9);
        tree(6, 28);
    },
    { rotates: true },
);
replaceArt(
    ["school_1_3"],
    () => {
        base(pave);
        for (let x = 3; x < 32; x += 6) r(x, 1, 1, 13, chalk);
        r(0, 21, 32, 5, tar);
        dash(1, 22, 28, slate);
    },
    { rotates: true },
);
