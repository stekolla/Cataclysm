{
    const seen = new Set();
    for (const entry of tiles)
        for (const key of asList(entry.id)) {
            if (seen.has(key)) throw Error("Duplicate ID: " + key);
            seen.add(key);
        }
    writeFileSync(new URL("entries.json", out), JSON.stringify(tiles, null, 2) + "\n");
    writeFileSync(new URL("../../owners.json", out), JSON.stringify(Object.fromEntries(owners)));
    writeFileSync(new URL("../../illustrations.json", out), JSON.stringify(siteDrawings, null, 2));
    const missing = ids.filter((k) => k && !seen.has(k));
    writeFileSync(
        new URL("../../gaps.json", out),
        JSON.stringify(Object.fromEntries(missing.map((k) => [k, names[k]]))),
    );
    console.log(compiled.size, "images,", seen.size, "keys,", missing.length, "unassigned terrain IDs");
}
