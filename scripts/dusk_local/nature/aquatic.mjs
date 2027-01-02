// Lake plants grow over the rendered bed, and a lodge can straddle a bank.
// Keep both silhouettes transparent outside their immediate footprint.
import { hash } from "./terrain.mjs";

export function aquatic(ctx, shape, variant, connections) {
    const ink = "#102f39";
    const shaded = "#295344";
    const leaf = "#437b59";
    const light = "#77a263";
    function pixel(x, y, color, w = 1, h = 1) {
        ctx.fillStyle = color;
        ctx.fillRect(x, y, w, h);
    }
    function line(x, y, a, b, color, width = 1) {
        const steps = Math.max(Math.abs(a - x), Math.abs(b - y), 1);
        for (let i = 0; i <= steps; i++) {
            pixel(
                Math.round(x + (a - x) * i / steps),
                Math.round(y + (b - y) * i / steps),
                color, width, width,
            );
        }
    }
    function oval(x, y, w, h, color) {
        for (let dy = -h; dy <= h; dy++) {
            const dx = Math.round(w * Math.sqrt(1 - (dy / h) ** 2));
            pixel(x - dx, y + dy, color, 2 * dx + 1);
        }
    }

    if (shape === "liverwort") {
        // Lobed mats spread along the lake bed.
        for (const [x, y, w] of [[9, 18, 6], [15, 14, 7], [21, 18, 7], [15, 22, 6]]) {
            oval(x, y + 1, w, 3, ink);
            oval(x, y, w, 3, shaded);
            oval(x - 1, y - 1, w - 2, 2, leaf);
            line(x + 2, y + 1, x - 1, y - 2, light);
        }
    } else if (shape === "eelgrass") {
        // Long bent blades converge at a fine root tuft.
        oval(15, 26, 9, 2, ink);
        for (const [base, elbow, tip, y] of [
            [10, 7, 4, 13], [13, 11, 11, 8], [16, 16, 20, 5],
            [18, 21, 25, 9], [21, 24, 28, 16],
        ]) {
            line(base, 25, elbow, y + 7, ink, 3);
            line(elbow, y + 7, tip, y, ink, 3);
            line(base + 1, 25, elbow + 1, y + 7, shaded, 2);
            line(elbow + 1, y + 7, tip + 1, y, leaf, 2);
            line(elbow + 1, y + 6, tip + 1, y, light);
        }
    } else if (shape === "hornwort") {
        // Needle whorls give the stems a feathery silhouette.
        oval(16, 26, 9, 2, ink);
        for (const [base, tip, y] of [[10, 7, 11], [16, 18, 6], [21, 24, 12]]) {
            line(base, 25, tip, y, ink, 3);
            line(base + 1, 25, tip + 1, y, leaf, 2);
            for (let n = y + 2; n < 23; n += 4) {
                const x = Math.round(tip + (base - tip) * (n - y) / (25 - y));
                line(x, n + 1, x - 4, n - 2, shaded);
                line(x, n, x - 3, n - 3, light);
                line(x + 1, n, x + 5, n - 2, leaf);
                line(x + 1, n + 1, x + 4, n, shaded);
            }
        }
    } else if (shape === "detritus") {
        // Low, waterlogged fragments and silt with gaps between them.
        for (const [x, y, w] of [[8, 15, 4], [17, 15, 5], [24, 19, 4], [12, 22, 6]]) {
            oval(x, y + 1, w, 2, "#253f39");
            line(x - w, y, x + w - 1, y + 1, "#55624b");
            pixel(x - 2, y, "#757859", 2);
        }
        line(5, 20, 16, 11, "#4b4537");
        line(6, 19, 16, 11, "#716850");
        line(18, 25, 28, 16, "#4b4537");
        line(21, 22, 28, 16, "#716850");
    } else if (shape === "dam") {
        // Tangled bark, packed mud and forked sticks distinguish the dam
        // from sawn wall courses. Vary twig angles within the same footprint.
        const arms = [[1, 16, 31], [2, 31, 18], [4, 0, 18], [8, 16, 0]];
        for (const [bit, edgeX, edgeY] of arms) {
            if (!(connections & bit)) continue;
            const horizontal = bit === 2 || bit === 4;
            const length = horizontal ? Math.abs(edgeX - 16) + 1 : Math.abs(edgeY - 18) + 1;
            const x = Math.min(edgeX, 16);
            const y = Math.min(edgeY, 18);
            pixel(horizontal ? x : 11, horizontal ? 13 : y, "#48382e",
                  horizontal ? length : 11, horizontal ? 11 : length);
            pixel(horizontal ? x : 13, horizontal ? 15 : y, "#654733",
                  horizontal ? length : 7, horizontal ? 7 : length);
            for (const offset of [-2, 1, 3]) {
                const startX = horizontal ? 16 : 16 + offset;
                const startY = horizontal ? 18 + offset : 18;
                line(startX, startY,
                     horizontal ? edgeX : startX,
                     horizontal ? startY : edgeY,
                     offset === 1 ? "#8f6446" : "#55402e");
            }
        }
        oval(16, 23, 14, 4, "#22342c");
        oval(16, 21, 14, 5, "#48382e");
        oval(16, 17, 12, 5, "#514233");
        const sticks = [
            [2, 21, 13, 12], [20, 13, 29, 21], [7, 11, 25, 20],
            [28, 14, 9, 22], [4, 17, 23, 24], [13, 9, 21, 20],
            [7, 23, 24, 16], [9, 12, 15, 17], [25, 12, 19, 16],
        ];
        for (const [i, [x, y, a, b]] of sticks.entries()) {
            const offset = hash(17 * i + variant) % 3 - 1;
            line(x, y, a, b + offset, "#332a25", 3);
            line(x, y, a, b + offset, "#77503b", 2);
            line(x, y, a, b + offset, i % 2 ? "#a47a52" : "#8f6446");
            pixel(x, y, "#b0895b");
        }
        pixel(9, 22, "#575c3d", 3, 2);
        pixel(21, 23, "#5f6543", 4, 1);
    } else throw Error("Unknown aquatic drawing " + shape);
}
