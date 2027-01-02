const lowerLevels = new Map();
{
    // Reduce exterior mapgen geometry to two-pixel blocks. Ignore furniture,
    // spawns, traps and room contents. Use the first authored layout
    // as a reference when a site has multiple possible interiors.
    const palettes = new Map(read("palette").map((o) => [o.definition.id, o.definition]));
    const layouts = new Map(),
        places = read("placements"),
        context = new Map();
    for (const [site, info] of Object.entries(places)) {
        const layers = new Map();
        for (const [key, pos] of info.positions)
            if (pos) {
                if (!layers.has(pos[2])) layers.set(pos[2], new Set());
                layers.get(pos[2]).add(key);
            }
        for (const [z, keys] of layers)
            if (keys.size > 1)
                for (const key of keys) {
                    if (!context.has(key)) context.set(key, { site, z });
                }
    }
    function palette(keys, depth = 0) {
        const terrain = {};
        for (const id of keys || []) {
            const p = palettes.get(id);
            if (!p) continue;
            if (depth < 8) Object.assign(terrain, palette(p.palettes, depth + 1));
            Object.assign(terrain, p.terrain);
        }
        return terrain;
    }
    function material(value) {
        while (Array.isArray(value)) value = value[0];
        if (typeof value !== "string") return "?";
        if (/open_air/.test(value)) return " ";
        if (/water|sewage|pool/.test(value)) return "~";
        if (/fence|railing|guardrail/.test(value)) return "|";
        if (/pavement|asphalt|sidewalk|concrete$|driveway/.test(value)) return "=";
        if (
            /floor|wall|window|door|roof|linoleum|carpet|tiles|stairs|rock_floor|metal_grate/.test(
                value,
            )
        )
            return "#";
        if (/tree|shrub/.test(value)) return "T";
        return ".";
    }
    for (const { definition: d } of read("mapgen")) {
        let rows = d["object.rows"],
            keys = d.om_terrain;
        if (!rows?.length || !keys) continue;
        const nested = Array.isArray(keys[0]);
        const layout = nested ? keys : [[Array.isArray(keys) ? keys[0] : keys]];
        const lookup = { ...palette(d["object.palettes"]), ...d["object.terrain"] };
        // A flat list supplies aliases for one map. A grid supplies separate
        // 24-cell slices. Keep native facings so the game can turn the pieces.
        const slices = nested ? keys : asList(keys).map((key) => [key]);
        for (const [j, band] of slices.entries()) {
            for (const [i, key] of band.entries()) {
                if (lowerLevels.has(key) || !terrain[key]) continue;
                const facility = /^(?:mil_base_tunnels_|central_lab_|necropolis_[bcd]_)/.test(key);
                if (!facility && !(context.get(key)?.z < 0)) continue;
                const y = nested ? j * 24 : 0;
                const cells = rows.slice(y, y + 24).map((line) => [...line].slice(i * 24, i * 24 + 24));
                if (cells.length === 24 && cells.every((row) => row.length === 24))
                    lowerLevels.set(key, { cells, lookup, fill: d["object.fill_ter"], palettes: d["object.palettes"] ?? [] });
            }
        }
        const fall = material(d["object.fill_ter"]);
        const symbols = Object.fromEntries(Object.entries(lookup).map(([k, v]) => [k, material(v)]));
        for (const [y, row] of layout.entries())
            for (const [x, key] of row.entries()) {
                if (!context.has(key)) continue;
                const mask = rows
                    .slice(y * 24, y * 24 + 24)
                    .map((line) =>
                        [...line].slice(x * 24, x * 24 + 24).map((ch) => symbols[ch] ?? fall),
                    );
                if (mask.length !== 24 || mask.some((r) => r.length !== 24)) continue;
                if (!layouts.has(key)) layouts.set(key, mask);
            }
    }
    const masks = new Map();
    for (const [key, mask] of layouts) {
        if (!mask || owners.has(key) || !key || key.startsWith("trailer") || key === "prefab") continue;
        const label = names[key];
        if (
            /^(?:road|forest|house|open air|river|field|basement|solid rock|bee hive|sewer|subway|lake|fence|parking lot|park|grass|dirt road|minefield)$|runway|shore|orchard|trail|perimeter|tunnel|railroad track|rural road|bridge|underground|cave/.test(
                label,
            )
        )
            continue;
        const { site, z } = context.get(key);
        // Avoid turning room plans or secret basements into readable maps.
        if (z < 0 || /hidden|lab_stairs|secret/.test(key)) continue;
        const blocks = blank(16, 16);
        for (let j = 0; j < 16; j++)
            for (let i = 0; i < 16; i++) {
                const votes = {};
                for (let y = 0; y < 3; y++)
                    for (let x = 0; x < 3; x++) {
                        const ch = mask[Math.floor((3 * j + y) / 2)][Math.floor((3 * i + x) / 2)];
                        votes[ch] = (votes[ch] || 0) + 1;
                    }
                blocks[j][i] =
                    votes["#"] >= 4
                        ? "#"
                        : votes["~"] >= 4
                          ? "~"
                          : votes["|"] >= 3
                            ? "|"
                            : votes["="] >= 4
                              ? "="
                              : votes["T"] >= 4
                                ? "T"
                                : ".";
            }
        // Close little holes from furniture palettes and omit isolated bits of wall.
        const smooth = blocks.map((row, y) =>
            row.map((v, x) => {
                const neighbors = blocks
                    .slice(Math.max(0, y - 1), y + 2)
                    .flatMap((r) => r.slice(Math.max(0, x - 1), x + 2));
                const n = neighbors.filter((c) => c === "#").length;
                if (n >= neighbors.length * 0.55) return "#";
                if (v === "#" && n <= neighbors.length * 0.45) return ".";
                return v;
            }),
        );
        // The campus perimeter and yards share the building label. Preserve
        // their open ground and fence lines even when there is no roof.
        if (
            key.startsWith("military_technology_development_center_ground_") ||
            smooth.flat().filter((v) => v === "#").length >= 12
        )
            masks.set(key, smooth);
        else if (z >= 1 && mask.flat().filter((v) => v === " ").length > 400)
            claim([key], () => base("#162736", 2));
    }
    const adjacency = new Map();
    for (const { positions } of Object.values(places)) {
        const coords = new Map(
            positions
                .filter(([k, p, raw]) => p && raw === k + "_north")
                .map(([k, p]) => [String(p), k]),
        );
        for (const [point, k] of coords)
            if (masks.has(k)) {
                const [x, y, z] = point.split(",").map(Number);
                adjacency.set(
                    k,
                    [
                        [0, -1],
                        [1, 0],
                        [0, 1],
                        [-1, 0],
                    ].map(([a, b]) => masks.get(coords.get(String([x + a, y + b, z])))),
                );
            }
    }
    for (const [key, mask] of masks) {
        const label = names[key],
            { site } = context.get(key);
        const waterSite = /carrier|oil_platform|cargoship|shipwreck|marina|island/.test(
            site.toLowerCase(),
        );
        const pal = /school|mansion|cathedral|church|hotel|motel|apartment/.test(label)
            ? "clay"
            : /farm|barn|ranch|camp/.test(label)
              ? "brick"
              : /military|prison|bunker/.test(label)
                ? "pine"
                : /mall|hospital|clinic|sports|station/.test(label)
                  ? "sea"
                  : cycle(["steel", "smoke", "denim", "stone"], hash(site));
        const [face, light, shade] = inks[pal];
        const [up, right, down, left] = adjacency.get(key) || [];
        function isRoof(x, y) {
            if (x < 0) return left?.[y][15] === "#";
            if (x > 15) return right?.[y][0] === "#";
            if (y < 0) return up?.[15][x] === "#";
            if (y > 15) return down?.[0][x] === "#";
            return mask[y][x] === "#";
        }
        claim(
            [key],
            () => {
                base(waterSite ? lake : lawn, 8);
                for (let y = 0; y < 16; y++)
                    for (let x = 0; x < 16; x++) {
                        const a = x * 2,
                            b = y * 2,
                            t = mask[y][x];
                        if (t === "#") {
                            r(a, b, 2, 2, face);
                            if (y % 4 === 0) dash(a, b, 2, "#19293833");
                            if (!isRoof(x, y - 1)) {
                                dash(a, b, 2, ink);
                                dash(a, b + 1, 2, light);
                            }
                            if (!isRoof(x - 1, y)) r(a, b, 1, 2, ink);
                            if (!isRoof(x + 1, y)) r(a + 1, b, 1, 2, deep);
                            if (!isRoof(x, y + 1)) {
                                dash(a, b, 2, shade);
                                dash(a, b + 1, 2, ink);
                            }
                        } else if (t === "=") r(a, b, 2, 2, pave);
                        else if (t === "~") r(a, b, 2, 2, lake);
                        else if (t === "|") r(a, b, 2, 2, silver);
                        else if (t === "T") r(a, b, 2, 2, pine);
                    }
                // Skylights and rooftop machinery scale with uninterrupted roof area.
                for (const y of [4, 11])
                    for (const x of [4, 11]) {
                        if (
                            rnd(3) === 0 &&
                            mask
                                .slice(y - 3, y + 3)
                                .every((row) => row.slice(x - 3, x + 3).every((v) => v === "#"))
                        ) {
                            if ((x + y) % 2) {
                                panel(2 * x - 4, 2 * y - 3, 8, 6, slate, silver, deep);
                                dash(2 * x - 2, 2 * y, 4, ink);
                            } else {
                                r(x * 2 - 4, y * 2 - 2, 8, 4, ink);
                                dash(x * 2 - 3, y * 2 - 1, 6, teal);
                            }
                        }
                    }
                if (label === "regional school" && key === "school_1_5") badge(16, 16, "book", rust);
                if (key === "mall_a_50") badge(16, 16, "food", slate);
            },
            { rotates: true },
        );
    }
}
