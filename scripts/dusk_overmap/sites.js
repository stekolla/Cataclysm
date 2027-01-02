// Draw at the scale of the placement, then store each slice facing north.
// Generic landscape and road IDs must continue to work outside this site.
const sitePlacements = read("placements");
const sharedGround = new Set([
    "road",
    "lake_surface",
    "lake_shore",
    "forest",
    "forest_thick",
    "field",
    "special_field",
    "special_forest",
    "special_forest_thick",
    "pond_field",
    "radio_tower",
    "radio_tower_1",
    "park",
    "office_cubical",
    "pwr_sub_s",
    "sub_station",
    "2silos",
    "farm_lot_wire_straight_v_open",
    "farm_lot_wire_turn_h",
    "farm_lot_wire_turn_v",
]);
const sitePieces = new Map();
const siteDrawings = {};
function illustrate(sites, draw, { modules = [], include = () => true, redraw = false } = {}) {
    for (const id of Array.isArray(sites) ? sites : [sites]) {
        if (!Object.hasOwn(sitePlacements, id)) throw Error("Unknown site " + id);
        if (!redraw && Object.hasOwn(siteDrawings, id)) throw Error("Duplicate site " + id);
        const { positions, variants } = sitePlacements[id];
        const z = positions.reduce((v, [, p]) => (Math.abs(p[2]) < Math.abs(v) ? p[2] : v), Infinity);
        const layer = positions.filter(([, p]) => p[2] === z);
        const xx = layer.map(([, p]) => p[0]),
            yy = layer.map(([, p]) => p[1]);
        const x0 = Math.min(...xx),
            y0 = Math.min(...yy);
        const w = 32 * (Math.max(...xx) - x0 + 1),
            h = 32 * (Math.max(...yy) - y0 + 1);
        const counts = new Map();
        const cells = layer.map(([key, [x, y], raw]) => {
            counts.set(key, (counts.get(key) || 0) + 1);
            return {
                key,
                label: names[key],
                x: (x - x0) * 32,
                y: (y - y0) * 32,
                raw,
            };
        });
        seed = hash(id);
        grid = blank(w, h);
        lot(0, 0, w, h);
        const { mask, signs = [], backgrounds } = draw({ w, h, cells, id }) ?? {};
        const sheet = grid;
        const outline = mask && maskEdge(mask);
        const anchor = mask && siteChevron(cells, mask);
        const record = { z, source: batch, painted: [], shared: {}, retained: [] };
        siteDrawings[id] = record;
        // A frontage variant occupies the same slice, possibly with a different facing.
        const pieces = [...cells];
        for (const { point, overmap_variants } of variants) {
            if (!point || point[2] !== z) continue;
            for (const [raw, weight] of overmap_variants) {
                const key = raw.replace(/_(north|east|south|west)$/, "");
                if (weight && (key.endsWith("_frontage") || key.startsWith("FEMA_entrance_"))) {
                    pieces.push({ key, raw, x: (point[0] - x0) * 32, y: (point[1] - y0) * 32 });
                }
            }
        }
        for (const { key, x, y, raw } of pieces) {
            if (
                !include(key) ||
                sharedGround.has(key) ||
                key.startsWith("dirt_road") ||
                key.startsWith("rural_road") ||
                unique.get(key)?.multitile ||
                (counts.get(key) > 1 && !modules.includes(key))
            ) {
                record.retained.push(key);
                continue;
            }
            if (sitePieces.has(key) && (!redraw || sitePieces.get(key) !== id)) {
                record.shared[key] = sitePieces.get(key);
                continue;
            }
            // Undo the authored placement. The renderer rotates the slice back into position.
            const dir = raw.slice(key.length + 1);
            const turns = ["north", "east", "south", "west"].indexOf(dir);
            if (dir && turns < 0) throw Error("Unexpected facing " + raw);
            const slice = (image) => image.slice(y, y + 32).map((row) => row.slice(x, x + 32));
            let part = slice(sheet);
            const frames = backgrounds?.get(key);
            let footprint = mask && slice(mask);
            let edge = outline && slice(outline);
            let localSigns = signs
                // Include adjacent slices when an upright detail spans a seam.
                .filter(({ x: a, y: b, radius = 0 }) =>
                    a + radius >= x && a - radius < x + 32 && b + radius >= y && b - radius < y + 32,
                )
                .map((s) => ({ ...s, x: s.x - x, y: s.y - y }));
            for (let i = 0; i < turns; i++) {
                part = turnSiteGrid(part);
                if (footprint) footprint = turnSiteGrid(footprint);
                if (edge) edge = turnSiteGrid(edge);
                localSigns = localSigns.map((s) => turnSiteSign(s));
            }
            if (footprint)
                heightMasks.set(key, {
                    mask: footprint,
                    outline: edge,
                    chevron: key === anchor,
                });
            if (!frames && part.flat().includes(null)) throw Error("Empty pixel on " + id + " / " + key);
            const rotates = !terrain[key].includes("NO_ROTATE");
            const directional = Boolean(frames || localSigns.length);
            replaceArt(
                [key],
                () => {
                    grid = part;
                    if (!directional) return;
                    return seq(rotates ? 4 : 1).map((facing) => {
                        const background = frames?.[facing];
                        grid = part.map((row, y) =>
                            background ? row.map((pixel, x) => blend(background[y][x], pixel)) : row.slice(),
                        );
                        for (const sign of localSigns) drawSiteSign(sign);
                        part = turnSiteGrid(part);
                        localSigns = localSigns.map((s) => turnSiteSign(s));
                        return grid;
                    });
                },
                { rotates, directional },
            );
            sitePieces.set(key, id);
            record.painted.push(key);
        }
    }
}
function siteChevron(cells, mask) {
    let chosen;
    let mostCovered = 0;
    for (const { key, x, y } of cells) {
        let covered = 0;
        for (let j = y + 5; j < y + 27; j++)
            for (let i = x + 5; i < x + 27; i++) covered += Number(mask[j][i]);
        if (covered > mostCovered) {
            chosen = key;
            mostCovered = covered;
        }
    }
    return chosen;
}
function turnSiteGrid(image, turns = 1) {
    for (let i = 0; i < turns; i++)
        image = image[0].map((_, x) => image.map((row) => row[image[0].length - 1 - x]));
    return image;
}
function turnSiteSign(sign, turns = 1, width = 32, height = 32) {
    let { x, y } = sign;
    for (let i = 0; i < turns; i++) {
        [x, y] = [y, width - 1 - x];
        [width, height] = [height, width];
    }
    return { ...sign, x, y };
}
function drawSiteSign({ x, y, rows, colors, backing = ink, draw }) {
    if (draw) return draw(x, y);
    const w = Math.max(...rows.map((row) => row.length));
    const left = x - Math.floor(w / 2);
    const top = y - Math.floor(rows.length / 2);
    if (backing) r(left - 1, top - 1, w + 2, rows.length + 2, backing);
    for (const [j, row] of rows.entries())
        for (const [i, c] of [...row].entries()) if (colors[c]) r(left + i, top + j, 1, 1, colors[c]);
}
function lot(x, y, w, h, color = lawn) {
    r(x, y, w, h, color);
    for (let n = 0; n < (w * h) / 70; n++)
        r(x + rnd(w - 3), y + rnd(h - 1), 1 + rnd(3), 1 + rnd(2), n % 2 ? "#162d3438" : "#bacfa722");
}
function hall(x, y, w, h, palette = "steel", door = "s") {
    const [fill, light, dark] = inks[palette];
    r(x + 2, y + 3, w, h, "#10283199");
    panel(x, y, w, h, fill, light, dark);
    for (let u = 5; u < w - 4; u += 5) r(x + u, y + 3, 1, h - 8, "#14293942");
    if (h >= 14 && w >= 14) {
        for (let u = 4; u < w - 8; u += 18) {
            panel(x + u, y + 4, 5, 5, slate, silver, deep);
            dash(x + u + 1, y + 6, 3, ink);
        }
    }
    if (door === "s" || door === "n") {
        const a = x + Math.floor(w / 2) - 4,
            b = y + (door === "s" ? h - 3 : 0);
        tile(a, b, 8, 4, slate);
        dash(a + 1, b + 1, 6, light);
    } else if (door === "w" || door === "e") {
        const a = x + (door === "e" ? w - 3 : 0),
            b = y + Math.floor(h / 2) - 4;
        tile(a, b, 4, 8, slate);
        r(a + 1, b + 1, 1, 6, light);
    }
}
function gable(x, y, w, h, palette = "clay") {
    const [face, light, shadow] = inks[palette];
    const mid = Math.floor(h / 2);
    r(x + 2, y + 3, w, h, "#0e2334a8");
    tile(x, y, w, h, face);
    r(x + 1, y + mid, w - 2, h - mid - 1, shadow);
    for (let v = 3; v < h - 1; v += 3) dash(x + 1, y + v, w - 2, "#1426383c");
    for (let u of [x + 1, x + w - 2]) {
        const a = u === x + 1 ? 1 : -1;
        line(u, y + 1, u + a * Math.min(mid, Math.floor(w / 3)), y + mid, light);
        line(u, y + h - 2, u + a * Math.min(mid, Math.floor(w / 3)), y + mid, face);
    }
    dash(x + 1, y + mid, w - 2, light);
    dash(x + 1, y + 1, w - 2, light);
}
function stalls(x, y, w, h) {
    r(x, y, w, h, pave);
    const d = Math.min(9, Math.floor(h * 0.66));
    for (let u = 2; u < w - 1; u += 6) {
        r(x + u, y + 1, 1, d - 1, chalk);
        if (h >= 23) r(x + u, y + h - d, 1, d - 1, chalk);
    }
}
function tank(x, y, radius) {
    oval(x + 2, y + 3, radius, radius, deep);
    oval(x, y, radius, radius, ink);
    oval(x, y, radius - 1, radius - 1, slate);
    oval(x, y - 1, radius - 2, radius - 2, silver);
    oval(x, y - 1, radius - 3, radius - 3, "#839b9c");
    dash(x - Math.floor(radius / 2), y - 2, Math.ceil(radius * 0.7), cold);
}
function fence(x, y, x2, y2) {
    line(x, y, x2, y2, ink, 2);
    line(x, y, x2, y2, "#889e90");
    const n = Math.max(1, Math.round(Math.hypot(x2 - x, y2 - y) / 7));
    for (let i = 0; i <= n; i++) {
        const u = x + ((x2 - x) * i) / n,
            v = y + ((y2 - y) * i) / n;
        r(u - 1, v - 1, 3, 3, deep);
        r(u - 1, v - 1, 2, 2, silver);
    }
}
