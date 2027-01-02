// The low four bits are connected N/E/S/W edges. A diagonal matters only
// between two connected edges. This leaves 47 silhouettes out of 256.
{
    function valid(mask) {
        for (let i = 0; i < 4; i++) {
            const pair = (1 << i) | (1 << ((i + 1) % 4));
            if ((mask & (16 << i)) && (mask & pair) !== pair) return false;
        }
        return true;
    }

    // Distance to open ground. Round both projecting points and bays.
    function depth(mask, x, y, radius = 15) {
        const sides = [y, 31 - x, 31 - y, x];
        let d = 32;
        for (let i = 0; i < 4; i++) {
            const j = (i + 1) % 4;
            const a = sides[i], b = sides[j];
            if (!(mask & (1 << i))) {
                d = Math.min(d, a);
                if (!(mask & (1 << j)) && a < radius && b < radius)
                    d = Math.min(d, radius - Math.hypot(radius - a, radius - b));
            } else if ((mask & (1 << j)) && !(mask & (16 << i))) {
                d = Math.min(d, Math.hypot(a, b));
            }
        }
        return d;
    }

    // Keep the displacement periodic at the four joins. Variation fades
    // toward the rim so independently selected sprites meet at the same bank.
    function ripple(x, y, phase) {
        const u = x * Math.PI / 31, v = y * Math.PI / 31;
        return 1.1 * Math.sin(2 * (u + v)) + 0.65 * Math.cos(6 * u - 4 * v)
            + 0.45 * Math.sin(16 * u + 14 * v)
            + 4 * Math.sin(u) * Math.sin(v) * Math.sin(3 * u - 2 * v + phase);
    }

    function reeds(x, y) {
        oval(x, y, 4, 1, "#254c46");
        for (let i = -3; i <= 3; i += 2) {
            const h = 2 + rnd(4);
            r(x + i, y - h, 1, h, i < 0 ? pine : moss);
            if (h > 4) dash(x + i, y - h, 1, "#d6bd7e");
        }
    }

    function wetland(mask, bog) {
        grassland();
        const phase = rnd(628) / 100;
        const patches = [];
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const edge = depth(mask, x, y, (mask & 5) && (mask & 10) ? 30 : 16);
                const noise = ripple(x, y, phase);
                const d = bog
                    ? Math.min(5, edge - 5) + 1.7 * noise + 7 * Math.sin(x / 10) * Math.sin(y / 10) * Math.cos(phase + x / 8)
                    : edge - 7 + noise + 3 * Math.sin(phase) * Math.min(1, x / 6, (31 - x) / 6, y / 6, (31 - y) / 6);
                if (d < -4) continue;
                const color = bog
                    ? d < -1 ? "#566e52" : d < 2 ? "#426659" : d < 8 ? "#30595a" : "#254a53"
                    : d < -2 ? "#697950" : d < 0 ? "#a69b72" : d < 1 ? "#94b7a4"
                    : d < 4 ? "#538f90" : d < 9 ? "#316e80" : d < 16 ? lake : openWater;
                grid[y][x] = color;
                if (x < 5 || x > 25 || y < 7 || y > 25) continue;
                if (d > 3 && !rnd(63)) {
                    dash(x - 2, y - 1, 4 + rnd(5), bog ? "#407173" : "#376c86");
                    if (!rnd(3)) dash(x, y - 2, 2 + rnd(3), bog ? "#64968b" : "#6ca2ad");
                }
                if (Math.abs(d) < 3 && !rnd(bog ? 24 : 100)) patches.push([x, y]);
                if (bog && d > 3 && !rnd(74)) {
                    oval(x, y - 1, 3, 1, "#608464");
                    dash(x - 1, y - 2, 2, "#a2ad76");
                }
            }
        }
        for (const [x, y] of patches) {
            if (bog && rnd(3)) {
                oval(x, y, 6, 4, "#405f45");
                drawCrown(x, y, 5, rnd(5));
            } else reeds(x, y);
        }
    }

    function canopy(mask, dense) {
        grassland();
        const phase = rnd(628) / 100;
        const crowns = [];
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const d = depth(mask, x, y) + ripple(x, y, phase);
                if (d > 3) grid[y][x] = d < 7 ? "#39594b" : dense && d > 10 ? fir : "#304e45";
            }
        }
        // Each shared edge owns whole trees. Adjacent tiles paint the same
        // crowns from opposite sides, even across a change in forest density.
        for (const [bit, x, y, dx, dy] of [
            [1, 0, 0, 1, 0], [2, 32, 0, 0, 1], [4, 0, 32, 1, 0], [8, 0, 0, 0, 1],
        ]) {
            if (!(mask & bit)) continue;
            const positions = mask & (bit << 8)
                ? [[6, 3, 3], [14, 5, 2], [25, 4, 4]]
                : [[10, 5, 2], [21, 4, 3]];
            for (const [along, width, kind] of positions)
                crowns.push([x + dx * along, y + dy * along, width, kind]);
        }
        const count = crowns.length + (dense ? 15 : 9);
        for (let i = 0; i < 100 && crowns.length < count; i++) {
            const x = 4 + rnd(23), y = 5 + rnd(21);
            if (depth(mask, x, y) < 5 + rnd(5)) continue;
            if (crowns.some(([a, b]) => (x - a) ** 2 + (y - b) ** 2 < (dense ? 20 : 31))) continue;
            crowns.push([x, y, Math.min(x, 30 - x, 3 + rnd(4)), y < 7 ? 2 + rnd(4) : rnd(6)]);
        }
        crowns.sort((a, b) => a[1] - b[1]);
        for (const crown of crowns) drawCrown(...crown);
    }

    function fringe(mask) {
        grassland();
        for (let i = 0; i < 32; i++) {
            const x = 4 + rnd(23), y = 4 + rnd(23);
            if (depth(15 ^ mask, x, y) > 5 + rnd(7)) continue;
            if (!rnd(6)) drawCrown(x, y, 3, 3);
            else {
                oval(x, y, 2, 1, "#355647");
                dash(x - 1, y - 1, 2, pine);
            }
        }
    }

    // Preserve the authored center and thin the substrate at exposed sides.
    function margin(mask, key, tint, width) {
        const source = previewFrame(unique.get(key).fg, 0);
        grassland();
        const phase = rnd(628) / 100;
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const d = depth(mask | 240, x, y, 15) - width
                    + ripple(x, y, phase) * 0.75;
                if (d > 0) grid[y][x] = source[y][x];
                else if (d > -2) grid[y][x] = tint;
            }
        }
    }

    function landscape(key, mask, count, draw) {
        const id = `om_${key}_${mask}`;
        if (count === 1) {
            seed = hash(id);
            add(id, draw);
        } else variant([id], count, draw);
        register(tiles.at(-1));
    }
    // Transparent line art stays separate from the terrain underneath.
    const trailShapes = Object.entries(forms).map(([id, mask]) => {
        variant(["om_trail_" + id], 5, () => route(mask, "om_trail"));
        return { id, fg: tiles.pop().fg };
    });
    tiles.push({
        id: "om_trail",
        fg: trailShapes.find((shape) => shape.id === "edge").fg,
        rotates: true,
        multitile: true,
        additional_tiles: trailShapes,
    });
    register(tiles.at(-1));

    // Opposite the renderer's N/E/S/W and diagonal neighbor offsets,
    // then the east and west outer columns, top to bottom.
    const offsets = [[0, 1], [-1, 0], [0, -1], [1, 0], [-1, 1], [-1, -1], [1, -1], [1, 1],
        [2, -1], [2, 0], [2, 1], [-2, -1], [-2, 0], [-2, 1]];
    for (const [group, patch] of [["fungal", fungalPatch], ["migo", miGoPatch], ["slime", slimePatch], ["triffid", triffidPatch]]) {
        offsets.forEach(([x, y], i) => {
            if (group === "slime" && Math.abs(x) > 1) return;
            const slice = patch(x, y);
            for (let mask = 0; mask < 15; mask++) {
                // At least one direction back to the colony must be open.
                const inward = (x > 0 ? 8 : x < 0 ? 2 : 0) | (y > 0 ? 1 : y < 0 ? 4 : 0);
                if ((mask & inward) === inward) continue;
                landscape("fringe_" + group + "_" + i, mask, 1, () => {
                    grid = slice.map((row, v) => row.map((pixel, u) => {
                        if (!pixel || !mask) return pixel;
                        const d = depth(255 ^ mask, u, v, 13) + 1.25 * ripple(u, v, 0);
                        if (d >= 9) return pixel;
                        const opacity = parseInt(pixel.slice(7) || "ff", 16);
                        const alpha = Math.max(1, Math.round(opacity * Math.max(0, d - 1) / 8));
                        return pixel.slice(0, 7) + alpha.toString(16).padStart(2, "0");
                    }));
                });
            }
        });
    }
    // Only soften the sides blocked by buildings, roads or unexplored terrain.
    // Leave clear routes to the adjoining growth untouched.
    for (let mask = 1; mask < 16; mask++) {
        landscape("colony_edge", mask, 1, () => {
            for (let y = 0; y < 32; y++) {
                for (let x = 0; x < 32; x++) {
                    const d = depth(255 ^ mask, x, y, 8) + 0.55 * ripple(x, y, 0);
                    if (d < 3) grid[y][x] = meadow + (d < 0.5 ? "ff" : d < 1.5 ? "bd" : "58");
                }
            }
        });
    }

    // The subterranean rim meets bare rock instead of grass.
    function strata() {
        base("#242f3b", 26);
        for (let i = 0; i < 4; i++) {
            const x = 2 + rnd(25), y = 3 + rnd(26);
            r(x, y, 4, 2, "#192635");
            r(x + 1, y - 2, 3, 3, "#344350");
            dash(x + 1, y - 3, 2, "#506171");
        }
    }
    variant(["om_strata"], 16, strata);
    register(tiles.at(-1));

    add("om_blob_sink", blobSink);
    register(tiles.at(-1));

    // Markers sit above the continuous floor, leaving the edges free to join.
    for (const key of ["mine_down", "mine_finale", "cave_underground",
        "cave_rat", "cave_rat_underground", "spider_pit_under"]) {
        add("om_depth_" + key, () => {
            if (key === "spider_pit_under") {
                for (const [x, y] of [[6, 8], [16, 4], [26, 8], [26, 23], [16, 27], [6, 23]])
                    line(16, 16, x, y, "#82959b");
                trail(silver, 10, 12, 16, 10, 22, 12, 22, 20, 16, 22, 10, 20, 10, 12);
                oval(16, 16, 3, 3, ink);
                dash(15, 16, 2, red);
            } else if (key === "mine_finale") {
                oval(16, 18, 9, 7, deep);
                trail(amber, 9, 20, 13, 15, 18, 18, 22, 11);
                dash(12, 14, 3, gold);
            } else {
                const mine = key === "mine_down";
                panel(10, 9, 12, 15, ink, mine ? "#bd8855" : slate, ink);
                for (const x of [12, 19]) r(x, 10, 1, 13, "#c99864");
                for (let y = 11; y <= 21; y += 3) dash(13, y, 6, mine ? gold : chalk);
                if (key.startsWith("cave_rat")) {
                    oval(23, 21, 4, 3, "#58464a");
                    trail("#c58b78", 23, 22, 26, 24, 25, 26);
                    dash(20, 20, 2, red);
                }
            }
        });
        register(tiles.at(-1));
    }
    function excavation(mask, mine) {
        strata();
        const phase = rnd(628) / 100;
        const edge = (x, y) => depth(mask, x, y, mine ? 9 : 16)
            + ripple(x, y, phase) * (mine ? 0.4 : 1.1);
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const d = edge(x, y);
                if (d < 2) continue;
                grid[y][x] = d < 4 ? "#121e2c" : mine
                    ? d < 6 ? "#735b46" : d < 8 ? "#342e30" : "#524944"
                    : d < 6 ? "#65717a" : d < 8 ? "#34404b" : "#44525c";
            }
        }
        for (let i = 0; i < 16; i++) {
            const x = 4 + rnd(24), y = 4 + rnd(24);
            if (edge(x, y) < 8) continue;
            dash(x, y, 2 + rnd(2), mine ? "#736254" : "#536472");
            dash(x, y + 1, 2, mine ? "#392f2b" : "#293844");
        }
        if (mine) {
            for (const [bit, x, y, dx, dy] of [
                [1, 8, 4, 1, 0], [2, 26, 8, 0, 1], [4, 8, 26, 1, 0], [8, 4, 8, 0, 1],
            ]) {
                if (!(mask & bit)) continue;
                for (const i of [0, 14]) {
                    const u = x + dx * i, v = y + dy * i;
                    tile(u - 1, v - 1, 4, 4, "#975939");
                    dash(u, v, 2, "#e8b064");
                }
            }
        } else {
            for (let i = 0; i < 5; i++) {
                const x = 5 + rnd(22), y = 7 + rnd(20);
                if (edge(x, y) < 8) continue;
                poly("#1b2a38", x - 3, y + 2, x, y - 4, x + 3, y + 2);
                line(x - 2, y, x, y - 4, "#87929b");
            }
        }
    }

    // Below the surface the bank is cut into bedrock. Continue the water
    // across joined sides, including flooded wrecks and platform supports.
    function underwater(mask) {
        strata();
        const phase = rnd(628) / 100;
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const d = depth(mask, x, y) + ripple(x, y, phase);
                if (d < 3) continue;
                grid[y][x] = d < 4 ? "#142635" : d < 6 ? "#475960"
                    : d < 8 ? "#356571" : d < 11 ? "#265365" : "#1b4156";
                if (d > 11 && x > 3 && y > 3 && !rnd(160))
                    dash(x - 2, y - 1, 3, "#29536a");
            }
        }
    }
    variant(["om_lake_silt"], 8, () => {
        for (let i = 0; i < 5; i++) {
            const x = 7 + rnd(16), y = 8 + rnd(16);
            dash(x, y, 3 + rnd(4), "#356578");
            dash(x + 1, y + 1, 3, "#123749");
        }
    });
    register(tiles.at(-1));

    // Procedural labs have no fixed floor plan. Share the perimeter across
    // discovered rooms and mark known stairs without exposing the finale.
    add("om_research_stairs", () => {
        tile(10, 9, 12, 14, deep);
        for (let i = 0; i < 4; i++) dash(12 + i, 11 + i * 3, 8 - i, gold);
    });
    register(tiles.at(-1));
    function research(mask) {
        strata();
        const left = mask & 8 ? 0 : 4, top = mask & 1 ? 0 : 4;
        const width = (mask & 2 ? 32 : 28) - left, height = (mask & 4 ? 32 : 28) - top;
        r(left, top, width, height, "#3c5060");
        for (const [bit, x, y, w, h] of [
            [1, left, top, width, 2], [2, left + width - 2, top, 2, height],
            [4, left, top + height - 2, width, 2], [8, left, top, 2, height],
        ]) if (!(mask & bit)) r(x, y, w, h, "#7c99a6");
        for (const x of [8, 18]) {
            const y = 8 + rnd(4);
            tile(x, y, 6, 12, "#253846");
            for (let i = 0; i < 3; i++) dash(x + 1, y + 2 + i * 3, 4, i ? "#587488" : "#82cebf");
        }
    }

    function pool(mask) {
        strata();
        const phase = rnd(628) / 100;
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const d = depth(mask | 240, x, y, 22) + ripple(x, y, phase);
                if (d > 2) grid[y][x] = d < 4 ? "#433e52" : d < 7 ? blobSkin : blobBlack;
            }
        }
        for (let i = 0; i < 10; i++) {
            const x = 5 + rnd(22), y = 4 + rnd(24);
            if (depth(mask | 240, x, y, 22) < 9) continue;
            blobBead(x, y, 2 + rnd(3));
        }
    }

    for (let mask = 0; mask < 256; mask++) {
        if (!valid(mask)) continue;
        landscape("cavern", mask, 4, () => excavation(mask, false));
        landscape("submerged", mask, mask === 255 ? 12 : 3, () => underwater(mask));
        landscape("drift", mask, 3, () => excavation(mask, true));
        landscape("water", mask, mask === 255 ? 16 : 5, () => wetland(mask, false));
        landscape("bog", mask, mask === 255 ? 20 : 6, () => wetland(mask, true));
        for (let edges = 0; edges < 16; edges++) {
            if (edges & ~mask) continue;
            const key = mask | (edges << 8);
            landscape("wood", key, 2, () => canopy(key, false));
            landscape("dense", key, 2, () => canopy(key, true));
        }
        if (mask >= 16) continue;
        landscape("research", mask, 3, () => research(mask));
        landscape("pool", mask, 4, () => pool(mask));
        landscape("hive", mask, 1, () => {
            grassland();
            const inside = (x, y) => depth(mask | 240, x, y, 25);
            for (let y = 0; y < 32; y++)
                for (let x = 0; x < 32; x++)
                    if (inside(x, y) + ripple(x, y, 0) > 3) grid[y][x] = "#605f46";
            drawHoneycomb((x, y) => inside(x, y) >= 6);
        });
        if (mask) landscape("field", mask, 6, () => fringe(mask));
        for (const [key, source, tint, width] of [
            ["crop", "farmland_straight", "#637049", 3],
            ["hay", "hayfield_straight", "#74724f", 3],
        ]) {
            landscape(key, mask, 1, () => margin(mask, source, tint, width));
        }
    }
}
