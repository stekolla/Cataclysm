{
    // Weather replaces the map within sight. Give each intensity a different silhouette.
    for (let {
        definition: { id },
    } of read("weather_type")) {
        if (id === "null") continue;
        if (owners.has(id)) throw Error("Weather collision " + id);
        add(id, () => {
            const snow = /flurr|snow/.test(id),
                storm = /thunder|lightning/.test(id),
                acid = id.startsWith("acid");
            const count =
                id === "rain" || id === "snowing" || id === "acid_rain"
                    ? 5
                    : id === "heavy_rain" || id === "snowstorm"
                      ? 7
                      : id.startsWith("light")
                        ? 2
                        : 3;
            const hue = acid ? lichen : snow ? cold : blue;
            r(0, 0, 32, 32, storm ? deep : acid ? "#314c44" : snow ? "#345368" : "#25455a");
            if (id === "clear" || id === "sunny") {
                for (let j = 0; j < 8; j++) {
                    let a = (j * Math.PI) / 4;
                    line(
                        15 + Math.cos(a) * 9,
                        15 + Math.sin(a) * 9,
                        15 + Math.cos(a) * 12,
                        15 + Math.sin(a) * 12,
                        gold,
                        2,
                    );
                }
                oval(16, 16, 7, 7, amber);
                oval(15, 15, 6, 6, gold);
                if (id === "clear") oval(19, 12, 6, 6, "#25455a");
                return;
            }
            let y = id === "cloudy" ? 19 : 12;
            for (let [x, h, radius] of [
                [9, 0, 5],
                [15, -3, 7],
                [22, 0, 6],
            ]) {
                oval(x, y + h, radius, radius, deep);
                oval(x, y + h - 1, radius, radius - 1, storm ? slate : acid ? moss : silver);
            }
            dash(8, y + 3, 16, teal);
            if (id === "cloudy") return;
            if (storm) {
                poly(gold, 16, 10, 22, 10, 17, 18, 22, 18, 11, 30, 14, 21, 10, 21);
                if (id === "thunder") for (let x of [6, 26]) line(x, 19, x - 2, 24, teal, 2);
                return;
            }
            for (let n = 0; n < count; n++) {
                let x = 7 + Math.round((n * 19) / (count - 1)),
                    v = 19 + 5 * (n % 2);
                if (snow) {
                    dash(x - 1, v + 1, 3, cold);
                    r(x, v, 1, 3, cold);
                } else line(x, v, x - 1, v + (id.includes("drizzle") ? 1 : 4), hue, 2);
            }
        });
        register(tiles.at(-1));
    }
}
