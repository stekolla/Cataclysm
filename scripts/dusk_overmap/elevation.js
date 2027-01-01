// Keep surface artwork opaque. Transparent layers restore only the occupied
// silhouette after the renderer has dimmed the entire lot at altitude.
{
    const marker = ["overmap_height_enabled", "overmap_height_chevron"];
    function layer(id, frames, rotates = false) {
        add(
            id,
            () => {
                grid = frames[0];
                return frames;
            },
            { directional: frames.length > 1, rotates },
        );
        register(tiles.at(-1));
    }
    // House variants and their overlays share the same coordinate-based pick.
    const houses = group("house").filter((key) => owners.get(key) === "preview");
    if (houses.length) {
        const frames = unique.get(houses[0]).fg;
        const edges = [],
            roofs = [];
        for (const [i, { sprite, weight }] of frames.entries()) {
            const { mask, cover } = roofMask();
            cover(4, 10, 23, 13);
            if (i % 2) cover(17, 16, 10, 11);
            const edge = maskEdge(mask);
            const image = art.get(sprite);
            roofs.push({
                weight,
                sprite: compileSprite(
                    "house",
                    mask.map((row, y) => row.map((v, x) => (v ? image[y][x] : null))),
                ),
            });
            edges.push({
                weight,
                sprite: compileSprite(
                    "house",
                    edge.map((row) => row.map((v) => (v ? "#ffc052" : null))),
                ),
            });
        }
        for (const [suffix, fg] of [
            ["structure", roofs],
            ["outline", edges],
        ]) {
            const entry = { id: houses.map((key) => key + "_overmap_height_" + suffix), fg, rotates: true };
            tiles.push(entry);
            register(entry);
        }
        marker.push(...houses.map((key) => key + "_overmap_height_chevron"));
    }
    for (const [key, { mask, outline, chevron }] of heightMasks) {
        const prefix = key + "_overmap_height_";
        if (!mask.some((row) => row.some(Boolean))) {
            marker.push(prefix + "ground");
            continue;
        }
        const { fg, rotates } = unique.get(key);
        const frames = Array.isArray(fg) ? fg : [fg];
        const clipped = frames.map((name, d) => {
            const image = art.get(name);
            const area = turnSiteGrid(mask, d);
            return area.map((row, y) => row.map((inside, x) => (inside ? image[y][x] : null)));
        });
        layer(prefix + "structure", clipped, rotates);
        if (outline.some((row) => row.some(Boolean))) {
            const edge = outline.map((row) => row.map((v) => (v ? "#ffc052" : null)));
            layer(prefix + "outline", [edge], rotates);
        }
        if (chevron) marker.push(prefix + "chevron");
    }
    add(marker, () => {
        const rows = ["...W...", "..WWW..", ".WW.WW.", "WW...WW"];
        for (const [y, row] of rows.entries())
            for (const [x, pixel] of [...row].entries())
                if (pixel === "W") {
                    r(12 + x, 14 + y, 3, 1, ink);
                    r(13 + x, 13 + y, 1, 3, ink);
                }
        stamp(rows, 13, 14, { W: "#ffffff", ".": null });
    });
    register(tiles.at(-1));
}
