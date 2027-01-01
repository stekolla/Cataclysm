// Named sprites are shared by pixel content. Only explicit overrides may split a group.
const owners = new Map(),
    unique = new Map();
let batch = "preview";
function register(entry) {
    for (const key of asList(entry.id)) {
        if (owners.has(key)) throw Error("Duplicate tile " + key);
        owners.set(key, batch);
        unique.set(key, entry);
    }
}
tiles.forEach(register);
function claim(keys, draw, spec = {}) {
    const free = [...new Set(asList(keys))].filter((key) => key && !owners.has(key));
    if (!free.length) return;
    for (const key of free) if (!Object.hasOwn(names, key)) throw Error("No terrain for " + key);
    seed = hash(free[0]);
    add(free, draw, spec);
    register(tiles.at(-1));
}
function replaceArt(keys, draw, spec = {}) {
    for (const key of asList(keys)) {
        if (!owners.has(key)) continue;
        const entry = unique.get(key),
            rest = asList(entry.id).filter((i) => i !== key);
        if (rest.length) entry.id = rest.length === 1 ? rest[0] : rest;
        else tiles.splice(tiles.indexOf(entry), 1);
        owners.delete(key);
        unique.delete(key);
    }
    claim(keys, draw, spec);
}
const heightMasks = new Map();

function roofMask() {
    const mask = blank(32, 32, false);
    function cover(x, y, w, h) {
        for (let j = y; j < y + h; j++) mask[j].fill(true, x, x + w);
    }
    return { mask, cover };
}
function maskEdge(mask) {
    return mask.map((row, y) =>
        row.map((v, x) => v && (!row[x - 1] || !row[x + 1] || !mask[y - 1]?.[x] || !mask[y + 1]?.[x])),
    );
}
