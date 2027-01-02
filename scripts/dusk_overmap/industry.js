// Industrial sites, services, and visibly distinct facility levels.
const miGoColors = {
    shadow: "#271c31",
    rind: "#52324d",
    shell: "#83455d",
    membrane: "#c46d80",
    vein: "#e99091",
    light: "#ffd0a9",
};

function miGoVein(points, thickness = 1) {
    for (let i = 2; i < points.length; i += 2) {
        const [x, y, x2, y2] = points.slice(i - 2, i + 2);
        line(x - 1, y - 1, x2 - 1, y2 - 1, miGoColors.shadow, thickness + 2);
    }
    for (let i = 2; i < points.length; i += 2) {
        const [x, y, x2, y2] = points.slice(i - 2, i + 2);
        line(x, y, x2, y2, "#95616c", thickness);
    }
}

function miGoPavement() {
    // Fractured concrete under the forward camp marks the former city lot.
    poly("#52616a", 4, 9, 13, 5, 28, 6, 26, 21, 23, 26, 7, 24, 3, 19);
    trail("#344452", 3, 14, 6, 16, 4, 21, 8, 24, 8, 27);
    dash(22, 7, 5, "#abb1a2");
    dash(4, 19, 3, "#abb1a2");
    miGoVein([5, 8, 10, 12, 16, 18, 23, 13, 28, 14]);
}

function miGoPod(x, y, width, height) {
    const { shadow, rind, shell, membrane, vein, light } = miGoColors;
    oval(x + 1, y + 2, width + 1, height, shadow);
    poly(
        rind,
        x - width, y + 1,
        x - Math.round(width * 0.75), y - Math.round(height * 0.7),
        x - 2, y - height,
        x + Math.round(width * 0.6), y - Math.round(height * 0.8),
        x + width, y - 1,
        x + Math.round(width * 0.8), y + Math.round(height * 0.65),
        x + 2, y + height,
        x - Math.round(width * 0.65), y + Math.round(height * 0.8),
    );
    oval(x, y, width - 2, height - 2, shell);
    oval(x - 1, y - 2, width - 3, height - 3, membrane);
    dash(x - 2, y - Math.round(height / 2), 4, vein);
    oval(x, y + 1, Math.max(2, width - 5), height - 4, shadow);
    oval(x, y + 1, Math.max(1, width - 7), height - 5, rind);
    dash(x - 1, y + 1, 2, light);
    for (const dx of [-1, 1]) {
        const rim = x + dx * (width - 2);
        trail(vein, x + dx * 2, y - height + 2, rim, y - 3, rim - dx, y);
        dash(rim - 1, y + 2, 2, shell);
    }
}

function miGoSpire(x, y, width, height) {
    const { shadow, rind, shell, membrane, vein, light } = miGoColors;
    poly(
        shadow,
        x - width, y + 7,
        x - width + 2, y - 1,
        x - 4, y - height + 3,
        x - 1, y - height,
        x + 5, y - height + 4,
        x + 6, y - 4,
        x + width, y + 6,
        x + 2, y + 9,
        x - 6, y + 8,
    );
    poly(shell, x - width + 2, y + 5, x - 4, y - 4, x - 1, y - height + 1, x + 4, y - 7, x + 5, y, x + width - 2, y + 6, x + 1, y + 7);
    poly(membrane, x - 5, y + 3, x - 3, y - 4, x, y - height + 2, x + 3, y - 5, x + 2, y + 5);
    trail(vein, x, y - height + 3, x - 1, y - 4, x - 3, y + 2, x - 6, y + 4);
    oval(x + 1, y - 2, 3, 4, rind);
    oval(x + 1, y - 3, 2, 2, light);
    dash(x - 5, y + 5, 3, vein);
    dash(x + 4, y + 5, 3, vein);
}

function miGoSky() {
    base("#162736", 2);
}

function miGoTowerArt(key, ground, subject, surface = false) {
    replaceArt(
        key,
        () => {
            if (ground) ground();
            const plan = grid;
            return seq(4).map((facing) => {
                // The pad turns with the lot. The veins meet the same world
                // edges in all four facings, and the raised features stay upright.
                const floor = surface ? miGoPatch(0, 0) : null;
                grid = turnSiteGrid(plan, facing).map((row, y) =>
                    floor ? row.map((pixel, x) => blend(floor[y][x], pixel)) : row.slice(),
                );
                subject();
                return grid;
            });
        },
        { rotates: true, directional: true },
    );
}

{
    const gravel = "#626c65";
    const concrete = "#566773";
    const steel = "#647d86";
    const pipe = "#91a99f";
    const asphalt = "#304454";
    const brick = "#885d47";
    const earth = "#6c6555";
    const subsoil = "#283543";

    function flatRoof(x, y, width, height, color = steel) {
        r(x + 2, y + 2, width, height, "#1c333c");
        panel(x, y, width, height, color, silver, deep);
        for (let seam = x + 4; seam < x + width - 3; seam += 5) {
            r(seam, y + 3, 1, height - 7, "#334b5b");
        }
    }

    function vent(x, y) {
        panel(x, y, 6, 6, asphalt, teal, ink);
        dash(x + 2, y + 2, 2, silver);
    }

    function tanks(x, y, radius, color) {
        oval(x + 1, y + 2, radius + 1, radius, ink);
        oval(x, y, radius, radius, color);
        oval(x - 1, y - 1, radius - 2, radius - 2, pipe);
        dash(x - radius + 2, y - 1, radius, silver);
        dash(x, y + radius, 3, deep);
    }

    function bollards(x, y, count) {
        for (let i = 0; i < count; i++) {
            r(x + 4 * i, y, 2, 2, ink);
            dash(x + 4 * i, y, 2, amber);
        }
    }

    function roofOfFactory(color, chimney = true) {
        flatRoof(3, 6, 25, 22, color);
        for (let x of [6, 13, 20]) {
            r(x, 9, 4, 10, deep);
            r(x, 9, 2, 8, teal);
        }
        if (chimney) {
            r(23, 5, 5, 8, ink);
            r(24, 5, 3, 7, brick);
            dash(24, 5, 3, gold);
        }
        r(11, 23, 9, 5, asphalt);
        bollards(11, 28, 3);
    }

    function loadingShed(color, rows) {
        flatRoof(3, 5, 26, 22, color);
        for (let x = 5; x < 26; x += 7) {
            r(x, 19, 6, 7, deep);
            dash(x + 1, 20, 4, pipe);
            dash(x + 1, 22, 4, asphalt);
        }
        for (let row = 0; row < rows; row++) {
            dash(6, 9 + 3 * row, 19, pipe);
        }
        r(3, 27, 26, 2, earth);
        bollards(6, 27, 6);
    }

    function compoundFence(x = 2, y = 2, w = 28, h = 27) {
        r(x, y, 1, h, deep);
        r(x + w - 1, y, 1, h, deep);
        dash(x, y, w, deep);
        dash(x, y + h, 10, deep);
        dash(x + w - 10, y + h, 10, deep);
        for (let post = x + 2; post < x + w; post += 4) {
            dash(post, y, 2, pipe);
            if (post < 11 || post > 21) dash(post, y + h, 2, pipe);
        }
        for (let post = y + 3; post < y + h; post += 4) {
            dash(x, post, 1, pipe);
            dash(x + w - 1, post, 1, pipe);
        }
    }

    function industrialYard() {
        base(gravel);
        r(2, 9, 28, 23, concrete);
        r(12, 22, 8, 10, asphalt);
        compoundFence();
    }

    function electricalBanks() {
        for (let x of [6, 12, 18, 24]) {
            r(x, 7, 3, 17, deep);
            for (let y = 9; y < 23; y += 4) {
                dash(x, y, 4, pipe);
            }
        }
        dash(5, 13, 22, ochre);
        dash(5, 20, 22, ochre);
        for (let x of [5, 18]) {
            panel(x, 24, 7, 5, concrete, cold, deep);
        }
    }

    const ochre = "#a8895c";

    function shortBuilding(color = steel) {
        flatRoof(4, 7, 23, 20, color);
        vent(7, 10);
        vent(19, 10);
        r(13, 23, 6, 7, asphalt);
        dash(13, 23, 6, ochre);
    }

    function serviceBlock(color = steel) {
        industrialYard();
        shortBuilding(color);
        for (let x of [7, 21]) r(x, 26, 4, 3, pipe);
    }

    function securityDoor() {
        r(10, 18, 12, 10, ink);
        r(12, 20, 8, 7, steel);
        dash(12, 20, 8, silver);
        bollards(9, 27, 4);
    }

    function towerShadow() {
        poly("#223545", 12, 11, 22, 11, 31, 28, 31, 31, 25, 31, 13, 22);
    }

    function radioMast(color = rust) {
        base("#3b5750");
        r(12, 21, 9, 11, asphalt);
        towerShadow();
        panel(10, 8, 12, 14, concrete, silver, deep);
        line(11, 20, 16, 6, ink);
        line(21, 20, 16, 6, ink);
        line(14, 15, 18, 15, color);
        line(13, 19, 20, 19, pipe);
        r(16, 3, 1, 16, pipe);
        dash(15, 3, 3, red);
    }

    function bunkerFloor(accent, role) {
        base(subsoil, 18);
        r(1, 2, 30, 28, ink);
        r(2, 3, 28, 26, concrete);
        r(2, 3, 28, 2, pipe);
        r(13, 0, 6, 32, ink);
        r(14, 0, 4, 32, asphalt);
        dash(2, 18, 12, ink);
        dash(18, 18, 12, ink);
        dash(6, 18, 3, ochre);
        dash(23, 18, 3, ochre);
        for (let x of [5, 20]) {
            switch (role) {
                case "medical":
                    medicalSign(x + 3, 11, 7, 5, 1);
                    break;
                case "power":
                    tanks(x + 3, 11, 3, accent);
                    dash(x, 23, 7, accent);
                    break;
                case "stairs":
                    r(x, 6, 8, 10, deep);
                    for (let y = 8; y < 15; y += 2) dash(x + 1, y, 6, pipe);
                    break;
                case "housing":
                    panel(x, 8, 7, 4, earth, silver, ink);
                    panel(x, 13, 7, 4, earth, silver, ink);
                    break;
                default:
                    panel(x, 8, 7, 7, deep, accent, ink);
                    dash(x + 2, 10, 3, accent);
                    dash(x + 2, 12, 2, pipe);
            }
            r(x, 23, 7, 4, asphalt);
            dash(x + 1, 23, 4, accent);
        }
    }

    const nameOf = (id) => String(names[id] ?? "").toLowerCase();
    const matchName = (pattern) => ids.filter((id) => pattern.test(nameOf(id)));
    function family(pattern, draw, spec = { rotates: true }) {
        claim(
            matchName(pattern),
            () => {
                seed = 12041;
                draw();
            },
            spec,
        );
    }

    // Processing and storage use roof details that read when the road and lot are hidden.
    family(/^(?:abandoned )?(?:warehouse|small warehouse|warehouse - loading bay)(?: roof)?$/, () => {
        industrialYard();
        loadingShed("#715e55", 2);
    });
    family(/^(?:small |large )?storage units(?: roof)?$/, () => {
        base(concrete);
        for (let y of [3, 21]) {
            flatRoof(2, y, 28, 9, steel);
            for (let x of [5, 11, 17, 23]) {
                r(x, y + 4, 4, 4, asphalt);
                dash(x, y + 4, 4, ochre);
            }
        }
        dash(2, 16, 28, chalk);
    });
    family(/(?:light industry|public works|industrial workshop|hoist works|construction site)/, () => {
        industrialYard();
        roofOfFactory("#696960");
    });
    family(/(?:steel mill|textile mill|lumbermill|lumberyard)/, () => {
        industrialYard();
        flatRoof(2, 3, 25, 23, brick);
        for (let y of [7, 14, 21]) {
            dash(4, y, 20, pipe);
            dash(6, y + 1, 17, asphalt);
        }
        for (let y of [8, 18]) tanks(27, y, 3, rust);
        bollards(6, 29, 6);
    });
    family(/(?:logistics depot|robot recycling facility|robotics manufacturing plant)/, () => {
        industrialYard();
        loadingShed("#51747b", 2);
        vent(15, 5);
    });
    family(/(?:irradiation plant|hazardous waste sarcophagus|toxic waste dump)/, () => {
        base(gravel);
        compoundFence();
        flatRoof(6, 6, 21, 17, "#837558");
        for (let offset = 0; offset < 6; offset++) {
            dash(8 + offset * 3, 8, 2, gold);
            dash(8 + offset * 3, 20, 2, ochre);
        }
        panel(11, 10, 11, 10, asphalt, pipe, deep);
        for (let p of [
            [14, 12],
            [17, 12],
            [15, 16],
        ])
            oval(...p, 1, 1, gold);
        r(15, 14, 2, 2, amber);
    });
    family(/^(?:industrial center|motor pool lot|yard|weigh station|alder weigh station)$/, () => {
        base(gravel);
        for (let y of [3, 10, 22]) {
            r(3, y, 22, 5, asphalt);
            dash(4, y, 20, pipe);
            bollards(6, y + 3, 5);
        }
    });
    family(/(?:^| )(?:junkyard|scrap yard|dumpsite|dump|landfill)(?: roof)?$/, () => {
        base(earth);
        r(12, 15, 9, 17, gravel);
        compoundFence();
        for (let p of [
            [5, 6],
            [16, 5],
            [23, 10],
            [5, 15],
            [21, 23],
        ]) {
            const [x, y] = p;
            r(x, y, 5, 4, deep);
            dash(x + 1, y, 3, rust);
            dash(x + 2, y + 2, 2, pipe);
        }
    });

    // Equipment silhouettes keep nearby utilities distinct.
    family(/power substation/, () => {
        industrialYard();
        electricalBanks();
    });
    family(/^sewage treatment plant - underground$/, () => {
        bunkerFloor(teal, "power");
    });
    family(/(?:sewage treatment plant|pump station)/, () => {
        industrialYard();
        flatRoof(4, 19, 23, 8);
        for (let x of [9, 23]) {
            tanks(x, 11, 6, steel);
            oval(x, 11, 4, 3, "#416e71");
            dash(x - 2, 10, 3, teal);
            r(x - 1, 15, 2, 5, pipe);
        }
    });
    family(/^(?:dam|dam \(.+\)|dam passthrough)$/, () => {
        water();
        r(0, 9, 32, 14, deep);
        r(0, 11, 32, 10, steel);
        dash(0, 11, 32, pipe);
        dash(0, 20, 32, asphalt);
        for (let x of [3, 11, 19, 27]) {
            r(x, 12, 2, 8, chalk);
            dash(x - 1, 16, 4, ink);
        }
    });
    family(/^(?:municipal reactor|reactor room|nuclear plant)$/, () => {
        industrialYard();
        flatRoof(3, 4, 25, 23);
        tanks(15, 14, 8, asphalt);
        oval(15, 14, 4, 4, "#6f8686");
        r(14, 20, 3, 7, teal);
        bollards(6, 28, 5);
    });
    family(/^local power plant(?: roof)?$/, () => {
        industrialYard();
        flatRoof(4, 6, 24, 22, "#798681");
        for (let x of [6, 14, 22]) {
            r(x, 10, 4, 13, deep);
            r(x, 10, 2, 12, pipe);
        }
        tanks(24, 8, 3, rust);
        bollards(6, 27, 6);
    });
    family(/^(?:recycle center|orchard processing)(?: roof)?$/, () => {
        industrialYard();
        flatRoof(3, 5, 26, 16, "#627867");
        for (let x of [6, 14, 22]) {
            panel(x, 19, 6, 7, "#6e7a61", pipe, deep);
        }
    });
    family(/^(?:reactor control|waste storage|utilities)$/, () => {
        bunkerFloor(gold, "power");
    });
    family(/solar farm/, () => {
        base();
        for (let y of [4, 12, 20]) {
            for (let x of [3, 12, 21]) {
                panel(x, y, 8, 6, "#335b7c", teal, ink);
                dash(x + 2, y + 2, 4, slate);
            }
        }
        panel(23, 27, 7, 4, gravel, pipe, deep);
    });
    family(/wind turbine/, () => {
        base();
        line(15, 15, 27, 28, "#29464f", 3);
        for (let tip of [
            [16, 2],
            [28, 23],
            [3, 22],
        ]) {
            line(16, 15, ...tip, pipe, 2);
            line(16, 15, ...tip, cold, 1);
        }
        oval(16, 15, 3, 3, ink);
        oval(16, 14, 2, 2, silver);
    });
    family(/water tower/, () => {
        base();
        towerShadow();
        line(10, 14, 8, 26, slate, 2);
        line(20, 14, 22, 26, slate, 2);
        dash(10, 22, 11, pipe);
        tanks(15, 12, 8, slate);
        oval(14, 11, 4, 4, teal);
    });
    family(/radio tower|radio station|transmission tower/, () => radioMast());
    family(/(?:fire lookout tower|control tower|lighthouse)/, () => {
        base(gravel);
        towerShadow();
        panel(8, 6, 16, 15, asphalt, cold, deep);
        r(10, 8, 12, 4, teal);
        r(12, 7, 2, 7, pipe);
        r(17, 7, 2, 7, pipe);
        dash(13, 16, 6, ochre);
        r(14, 20, 4, 12, asphalt);
    });
    family(/^(?:silo|silo cap|fuel storage)$/, () => {
        base(earth);
        flatRoof(4, 17, 24, 8, brick);
        tanks(9, 11, 5, slate);
        tanks(22, 11, 5, slate);
        r(9, 15, 2, 4, pipe);
        r(22, 15, 2, 4, pipe);
    });

    // Military features use roofs, courtyard shapes, and surface cues.
    family(
        /^(?:military blacksite|military outpost|military bunker|survivor's bunker|wooden fort|bastion fort)(?: roof)?$/,
        () => {
            industrialYard();
            flatRoof(7, 7, 18, 15, "#747666");
            securityDoor();
            panel(3, 3, 5, 6, concrete, silver, deep);
            panel(24, 3, 5, 6, concrete, silver, deep);
        },
    );
    family(/(?:military camp|fema refugee camp|refugee center|survivor's camp)/, () => {
        base(earth);
        compoundFence();
        r(13, 4, 6, 28, concrete);
        for (let x of [5, 21]) {
            for (let y of [6, 17]) {
                poly(ink, x, y + 3, x + 4, y, x + 8, y + 3, x + 8, y + 8, x, y + 8);
                r(x + 1, y + 3, 6, 4, "#859280");
                dash(x + 2, y + 2, 4, pipe);
                r(x + 3, y + 6, 2, 2, ochre);
            }
        }
    });
    family(/barracks/, () => {
        base(gravel);
        r(14, 0, 4, 32, concrete);
        for (let x of [3, 20]) {
            flatRoof(x, 4, 9, 23, earth);
            for (let y of [7, 13, 19]) dash(x + 2, y, 5, pipe);
        }
    });
    family(/military base - infirmary/, () => {
        industrialYard();
        shortBuilding("#70958d");
        r(14, 11, 4, 11, cold);
        r(11, 14, 10, 4, cold);
    });
    family(/^(?:military )?heli(?:copter )?pad$/, () => {
        base(gravel);
        oval(16, 16, 13, 13, deep);
        oval(16, 16, 12, 12, pipe);
        oval(16, 16, 10, 10, asphalt);
        r(11, 10, 3, 12, cold);
        r(18, 10, 3, 12, cold);
        dash(14, 15, 4, cold);
    });
    family(/(?:fuel depot|fuel yard)/, () => {
        industrialYard();
        r(5, 9, 22, 13, concrete);
        for (let x of [9, 21]) tanks(x, 15, 5, brick);
        r(5, 21, 22, 2, ochre);
        vent(12, 23);
    });
    family(
        /(?:military base - (?:armory|command center|communications center|warehouse|motor pool)|automated logistics depot roof)/,
        () => {
            industrialYard();
            loadingShed("#687260", 2);
        },
    );
    family(/(?:military base - mess hall|cafeteria|dormitories)/, () => {
        serviceBlock(earth);
    });

    // Preserve the footprint from mapgen at sites where a repeated building
    // symbol would hide bends, dead ends and rooms larger than a single tile.
    for (const { definition: layout } of read("mapgen")) {
        const placement = layout.om_terrain;
        const key = Array.isArray(placement) && placement.length === 1 ? placement[0] : placement;
        if (typeof key !== "string") continue;
        const military = key.startsWith("mil_base_tunnels_");
        const lab = /^central_lab_(?:core_(?:center|corner|edge)|up(?:_corner)?|down(?:_center|_corner)?)$/.test(key);
        if (!military && !lab) continue;
        const rows = layout["object.rows"]?.map((row) => [...row]);
        if (rows?.length !== 24 || rows.some((row) => row.length !== 24)) continue;
        replaceArt(
            key,
            () => {
                base("#242f3b", 18);
                const rock = military ? "@" : "-";
                const wall = military ? "/" : "|";
                const floor = military ? "#48525b" : "#425463";
                const trim = military ? "#778585" : "#829baa";
                for (let y = 0; y < 32; y++) {
                    for (let x = 0; x < 32; x++) {
                        const cell = rows[Math.floor((y * 24) / 32)][Math.floor((x * 24) / 32)];
                        if (cell === rock) continue;
                        if (cell === wall) r(x, y, 1, 1, trim);
                        else if (cell === "<" || cell === ">") r(x, y, 1, 1, amber);
                        else if (military && cell === "i") r(x, y, 1, 1, "#6f8e8d");
                        else r(x, y, 1, 1, floor);
                    }
                }
            },
            { rotates: true },
        );
    }

    // Rack and room colors aid navigation once underground terrain is visible.
    family(/(?:^vault - (?:passage|transition bay)|military base - tunnel|distorted hallway)/, () => {
        base(subsoil);
        r(0, 11, 32, 10, ink);
        r(0, 12, 32, 8, asphalt);
        dash(0, 13, 32, pipe);
        dash(0, 18, 32, slate);
        r(12, 10, 8, 12, asphalt);
        dash(14, 14, 4, amber);
    });
    family(
        /(?:stairs|elevator|ventilation shaft|access shaft|mine shaft|missile silo|mine tunnels$|^mine$|sewage treatment plant - underground|military bunker basement)/,
        () => {
            bunkerFloor(ochre, "stairs");
        },
    );
    family(
        /(?:^vault - (?:housing|living bays|slum housing|suites)|^lab residential zone|hub 01 — habitation)/,
        () => {
            bunkerFloor(ochre, "housing");
        },
    );
    family(/(?:^vault - hospital|^lab health clinic)/, () => {
        bunkerFloor(teal, "medical");
    });
    family(
        /(?:^vault - (?:utilities|maint\. bay|robotics bay|light industry)|hub 01 — utilities|^lab maintenance zone)/,
        () => {
            bunkerFloor(teal, "power");
        },
    );
    family(
        /^(?:research facility|applied physics research campus|biomedical research institute|advanced materials laboratory|military technology development center|precision electronics and photonics plant) basement$/,
        () => {
            bunkerFloor(teal, "research");
        },
    );
    family(/^lab$/, () => {
        industrialYard();
        flatRoof(5, 6, 22, 20);
        panel(10, 10, 13, 8, deep, teal, ink);
        r(14, 23, 5, 9, concrete);
        bollards(11, 24, 3);
    });
    // Only mark services explicitly named on the overmap. Keep icons upright.
    for (const [pattern, symbol, color] of [
        [/^vault - (?:armory|police station|jail)|^lab security zone/, "shield", rust],
        [
            /^vault - (?:school|library|offices|courthouse|conference room)|^hub 01 — administration/,
            "book",
            slate,
        ],
        [/^vault - kitchen/, "meal", brick],
        [/^vault - motor pool/, "tool", steel],
        [/^vault - quartermasters|^lab cargo zone/, "crate", earth],
        [/^vault - gym|^lab recreation zone/, "ball", teal],
        [
            /^vault - (?:entrance|visitor center|subway access)|^central lab - access bay|^sunken lab entrance/,
            "gate",
            steel,
        ],
        [
            /^vault - (?:control|communications)|^central lab - (?:melchior|core|central processing)|^hub 01 — mainframe/,
            "chip",
            asphalt,
        ],
        [/^central lab - superportal|^distorted science lab/, "portal", "#784566"],
    ])
        family(
            pattern,
            () => {
                bunkerFloor(color, "research");
                badge(16, 16, symbol, color);
            },
            { rotates: false },
        );
    family(
        /(?:^vault -|hub 01|^lab |^central lab|^science lab|^physics lab|^distorted science lab|^sunken lab entrance)/,
        () => {
            bunkerFloor(teal, "research");
        },
    );
    family(
        /(?:^research facility|research campus|research institute|advanced materials laboratory|military technology development center|electronics and photonics plant|^data center|chemistry lab|science train depot|central train depot|trans-coast logistics)/,
        () => {
            industrialYard();
            flatRoof(4, 5, 24, 22, "#647884");
            panel(9, 8, 14, 11, "#394f63", blue, deep);
            for (let x of [11, 14, 17, 20]) r(x, 10, 1, 6, teal);
            dash(11, 20, 10, pipe);
            bollards(8, 27, 5);
        },
    );
    family(/(?:office tower|large office tower|apartment tower)/, () => {
        base(concrete);
        flatRoof(3, 3, 24, 23, "#667689");
        panel(7, 6, 18, 15, asphalt, teal, deep);
        for (let y of [9, 12, 15, 18]) dash(9, y, 14, slate);
        vent(8, 21);
        r(15, 26, 5, 6, asphalt);
    });
    family(
        /^(?:parking garage|tower parking|hotel parking|railroad station parking lot|commercial airport parking|marina parking)$/,
        () => {
            base(concrete);
            for (let y of [4, 23]) {
                dash(0, y, 32, asphalt);
                for (let x = 1; x < 32; x += 6) r(x, y, 1, 7, chalk);
            }
            for (let x = 3; x < 30; x += 8) dash(x, 16, 4, ochre);
        },
    );
    family(/^collapsed tower$/, () => {
        base(concrete);
        poly(ink, 3, 2, 21, 2, 19, 12, 14, 10, 11, 20, 3, 19);
        poly(steel, 4, 4, 19, 4, 18, 10, 12, 8, 10, 18, 4, 17);
        for (let i = 0; i < 36; i++) {
            const x = rnd(28);
            const y = rnd(30);
            dash(x, y, 2 + rnd(3), i % 2 ? pipe : earth);
        }
    });
    family(/(?:^security building|^entrance gate|^perimeter wall)/, () => {
        industrialYard();
        for (let x of [4, 20]) panel(x, 8, 9, 11, concrete, pipe, deep);
        dash(2, 20, 28, deep);
        bollards(10, 20, 4);
    });

    family(
        /^(?:commercial airport terminal|commercial airport hangar|military airfield|private airport|small hangar)(?: roof)?$/,
        () => {
            base(concrete);
            r(2, 19, 28, 13, asphalt);
            flatRoof(3, 4, 26, 17, steel);
            for (let x of [5, 13, 21]) {
                r(x, 14, 6, 6, deep);
                dash(x, 14, 6, silver);
            }
            for (let x of [5, 13, 21]) dash(x, 24, 5, gold);
        },
    );
    family(/^freshwater research station$/, () => {
        water();
        panel(4, 5, 24, 24, concrete, pipe, deep);
        flatRoof(7, 7, 18, 15, "#577b80");
        vent(17, 9);
        r(11, 21, 9, 8, asphalt);
        dash(13, 24, 5, silver);
    });
    family(/^lost level$/, () => {
        bunkerFloor("#ad7aa0", "research");
        for (let x of [3, 22]) {
            r(x, 6, 6, 2, "#d4b4cb");
            r(x, 22, 6, 2, "#946083");
        }
    });
    family(/^lmoe shelter$/, () => {
        base("#4f574d");
        oval(16, 16, 13, 11, "#354644");
        panel(8, 10, 16, 11, earth, pipe, deep);
        r(13, 17, 7, 10, asphalt);
        dash(14, 19, 5, pipe);
    });
    family(/^augmentation clinic$/, () => {
        industrialYard();
        shortBuilding(steel);
        oval(16, 16, 6, 5, deep);
        r(12, 15, 8, 2, bone);
        r(15, 12, 2, 8, bone);
    });
    family(/^(?:robotics showroom|robotics service center)(?: roof)?$/, () => {
        base(concrete);
        flatRoof(3, 5, 26, 20, "#577a7d");
        for (let x of [7, 14, 21]) {
            panel(x, 10, 5, 8, slate, teal, ink);
        }
        r(12, 24, 8, 8, asphalt);
        dash(13, 24, 6, ochre);
    });
    family(/^(?:billboard|serving area interface)$/, () => {
        base();
        r(8, 15, 2, 9, asphalt);
        r(22, 15, 2, 9, asphalt);
        panel(5, 8, 22, 9, brick, chalk, deep);
        dash(8, 11, 14, pipe);
    });
    family(/^derelict property$/, () => {
        base();
        poly(ink, 4, 10, 12, 4, 25, 9, 27, 24, 18, 19, 9, 25);
        poly(earth, 6, 11, 12, 6, 24, 10, 23, 21, 16, 17, 9, 23);
        line(6, 19, 21, 11, brick, 2);
        r(12, 21, 4, 11, gravel);
    });
    family(/^fence$/, () => {
        base();
        dash(0, 14, 32, asphalt);
        dash(0, 16, 32, asphalt);
        for (let x of [2, 9, 16, 23, 30]) r(x, 13, 2, 5, pipe);
    });

    // Unusual surface forms use locally visible landmarks.
    miGoTowerArt("mi-go_scout_tower_1", null, () => miGoSpire(16, 17, 10, 14), true);
    miGoTowerArt("mi-go_scout_tower_2", miGoSky, () => miGoSpire(16, 17, 9, 12));
    miGoTowerArt("mi-go_scout_tower_3", miGoSky, () => miGoSpire(16, 16, 8, 11));
    miGoTowerArt("mi-go_scout_tower_4", miGoSky, () => miGoPod(16, 15, 9, 9));
    miGoTowerArt("mi-go_forward_camp_1", miGoPavement, () => {
        miGoPod(8, 20, 5, 5);
        miGoPod(24, 19, 5, 5);
        miGoSpire(16, 16, 8, 11);
    }, true);
    miGoTowerArt("mi-go_forward_camp_2", miGoSky, () => miGoSpire(16, 17, 8, 12));
    miGoTowerArt("mi-go_forward_camp_3", miGoSky, () => {
        oval(16, 16, 10, 7, miGoColors.rind);
        miGoPod(16, 15, 8, 6);
        for (const x of [7, 16, 25]) r(x, 18, 1, 3, miGoColors.light);
    });
    miGoTowerArt("mi-go_camp2-1", miGoSky, () => miGoSpire(16, 16, 11, 13));
    miGoTowerArt("mi-go_camp2-2", miGoSky, () => {
        oval(16, 17, 12, 8, miGoColors.shadow);
        oval(16, 16, 11, 7, miGoColors.membrane);
        oval(16, 16, 8, 5, miGoColors.rind);
        for (const [x, y] of [[7, 15], [16, 11], [25, 15], [16, 21]]) dash(x - 1, y, 3, miGoColors.light);
    });
    family(/(?:lesser incursion|hellmouth|^rift$)/, () => {
        base(gravel);
        poly(
            ink,
            8,
            0,
            16,
            7,
            13,
            11,
            25,
            18,
            20,
            25,
            24,
            32,
            17,
            32,
            15,
            24,
            18,
            19,
            7,
            12,
            9,
            8,
            3,
            0,
        );
        trail("#bb7665", 6, 0, 12, 8, 10, 11, 21, 18, 18, 25, 20, 31);
        dash(20, 18, 2, gold);
    });
    family(/(?:strange temple|standing stones)/, () => {
        base();
        oval(16, 16, 13, 12, earth);
        for (let p of [
            [8, 7],
            [21, 7],
            [6, 17],
            [24, 17],
            [11, 23],
            [20, 23],
        ]) {
            panel(p[0], p[1], 4, 5, steel, chalk, deep);
        }
        panel(13, 11, 7, 10, concrete, pipe, deep);
        dash(15, 13, 3, gold);
    });
    family(/(?:moonshine still|smokehouse|sugar house)(?: roof)?$/, () => {
        base();
        flatRoof(4, 8, 25, 16, earth);
        vent(22, 7);
        tanks(7, 23, 3, rust);
        r(14, 22, 5, 10, gravel);
    });
    family(/(?:oil platform)/, () => {
        water();
        panel(3, 4, 26, 24, gravel, pipe, deep);
        tanks(15, 11, 5, slate);
        vent(7, 18);
        vent(20, 18);
        dash(3, 25, 26, rust);
    });
    family(/(?:shipwreck|sunken ship|sunken cargo ship|river barge|aircraft carrier)/, () => {
        water();
        poly(ink, 2, 5, 26, 5, 30, 15, 26, 26, 2, 26);
        poly("#685c56", 3, 7, 25, 7, 28, 15, 25, 24, 3, 24);
        for (let y of [8, 16]) panel(8, y, 10, 7, rust, pipe, deep);
        dash(3, 23, 20, chalk);
    });
    family(/(?:crashed airliner|^airliner)/, () => {
        base();
        line(6, 24, 23, 8, ink, 5);
        line(7, 24, 24, 7, steel, 3);
        line(10, 10, 25, 23, ink, 4);
        line(10, 10, 25, 23, pipe, 2);
        dash(20, 9, 3, cold);
        dash(8, 23, 5, rust);
    });
}
