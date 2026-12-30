// Dusk at the lake. Use the same deterministic glyph field at any viewport size.
// The homepage and the game's SDL texture both draw from this composition.
function drawDusk(canvas, width, height, scale = 1) {
    canvas.width = Math.round(width * scale);
    canvas.height = Math.round(height * scale);
    const ctx = canvas.getContext("2d");
    ctx.scale(scale, scale);

    function noise(x, y = 1, z = 0) {
        const n = Math.sin(x * 157.7 + y * 31.139 + z * 405.7) * 38795.72;
        return n - Math.floor(n);
    }
    const pick = (chars, n) => chars[Math.floor(n * chars.length)];
    const rows = height < 350 ? 58 : 75;
    const dy = height / rows;
    const cols = Math.ceil(width / (dy * .67));
    const dx = width / cols;
    const water = Math.round(rows * .792);
    const sunX = Math.floor(cols * .738);
    const sunY = Math.round(rows * .604);
    const radius = Math.min(height * .093, width * .075);
    const cabin = Math.floor(cols * .261);
    const shadow = "#051019";
    ctx.font = `bold ${dy * 1.06}px Menlo, Consolas, "Liberation Mono", monospace`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";

    function block(x, y, w, h, color) {
        ctx.fillStyle = color;
        ctx.fillRect(Math.round(x) * dx, Math.round(y) * dy, w * dx, h * dy);
    }

    function put(x, y, char, ink, background) {
        x = Math.round(x);
        y = Math.round(y);
        if (x < 0 || x >= cols || y < 0 || y >= rows) return;
        if (background) {
            ctx.fillStyle = background;
            ctx.fillRect(x * dx, y * dy, dx + .65, dy + .65);
        }
        if (char !== " ") {
            ctx.fillStyle = ink;
            ctx.fillText(char, (x + .5) * dx, (y + .55) * dy, dx * 1.2);
        }
    }

    function glow(x, y, size, color) {
        const cx = x * dx, cy = y * dy;
        const light = ctx.createRadialGradient(cx, cy, 0, cx, cy, size);
        light.addColorStop(0, color);
        light.addColorStop(1, "#ffcc6600");
        ctx.fillStyle = light;
        ctx.fillRect(cx - size, cy - size, 2 * size, 2 * size);
    }

    function pine(x, base, tall, ink, edge) {
        block(x, base - tall, .58, tall, ink);
        for (let j = 0; j < tall; j++) {
            const span = j * .25 * (1 + (j % 4) * .13) + .3;
            for (let i = -Math.floor(span); i <= span; i++) {
                const n = noise(x + i, j, base);
                if (Math.abs(i) > .72 * span && n < .33) continue;
                put(x + i, base - tall + j, pick("vYV^*#/", n), n > .58 ? edge : ink, ink);
            }
        }
        put(x, base - tall - 1, "^", edge);
    }

    // A few broken bands of cloud cut across the low sun.
    const sky = ctx.createLinearGradient(0, 0, 0, height);
    for (const [stop, color] of [
        [0, "#07131e"], [.32, "#0c1f30"], [.44, "#173347"], [.54, "#3e5363"],
        [.63, "#a9685b"], [.70, "#e49a5e"], [.8, "#233847"], [1, "#091922"],
    ]) sky.addColorStop(stop, color);
    ctx.fillStyle = sky;
    ctx.fillRect(0, 0, width, height);
    glow(sunX, sunY, radius * 2.35, "#ffa959a8");
    for (let y = 0; y < water; y++) {
        const t = y / rows;
        for (let x = 0; x < cols; x++) {
            const dist = Math.hypot((x - sunX) * dx, (y - sunY) * dy) / radius;
            const n = noise(x, y);
            if (dist < 1) {
                put(x, y, dist < .98 ? pick("#%@@&", n) : ":", "#fff2ba88", "#ffda92");
            } else if (t < .49 && n > .985) {
                put(x, y, n > .999 ? "+" : n > .997 ? "*" : ".", n > .996 ? "#e3efed" : "#83a3ae");
            } else if (t > .15 && n > .33) {
                put(x, y, pick("  .:'", n), "#eacbb520");
            }
            if (t < .39 || t > .71 || (dist < 1 && t < .61)) continue;
            const cloud = Math.sin(x * .09 + y * .75) + Math.sin(x * .035 - y * .89)
                + Math.cos(x * .14 + y * 1.7) + n * .8;
            if (cloud > 2) {
                put(x, y, cloud > 2.6 ? "=" : "-", t > .43 ? "#ffc58ba1" : "#a6b7bc6b",
                    dist < 1 ? "#ad6557ab" : "#13294332");
            }
        }
    }

    // Receding ridges, treeline and two interrupted columns of reflected light.
    const ridges = ["#535663", "#323e4c", "#182d3c"];
    ridges.forEach((color, level) => {
        for (let x = 0; x < cols; x++) {
            const distance = Math.abs(x / cols - .738);
            const rise = Math.min(.21, .18 * distance + .034 * Math.sin(x * .11 + level * 5)
                + .034 * Math.sin(x * .041 + 1.5 * level) + .009 * Math.cos(x * .25));
            const top = Math.floor(water - rows * (.108 - level * .033 + rise) + noise(x, level) * 1.75);
            block(x, top, 1.12, water - top + 1, color);
            for (let y = top; y <= water; y++) {
                if (noise(x, y, level) > .24) put(x, y, pick(".,-=*x", noise(x, y)), "#a8aba533");
            }
        }
    });
    for (let x = 0; x < cols; x++) {
        const edge = Math.min(x, cols - x) / cols;
        const span = .044 + Math.max(0, .25 - edge) * .27 + .014 * Math.sin(x * .24);
        if (x % 2 === 0) pine(x, water, 2 + Math.floor((noise(x, 15) * .7 + .34) * rows * span), "#0b202a", "#233946");
        for (let y = water; y < rows; y++) {
            const n = noise(x, y), depth = y - water;
            const lit = Math.abs(x - sunX) < radius / dx * .47 + depth * .4 + n * 6 && n > .23 + depth * .016;
            const porch = Math.abs(x - cabin) < 5 + depth * .6 && n > .5 + depth * .022;
            const ink = porch ? "#f9b467" : lit ? (n > .6 ? "#ffb36c" : "#c78867") : n > .76 ? "#426477" : "#244553";
            const lake = (lit || porch) && n > .52 ? (porch ? "#80564a" : "#9f6c5e") : "#132d3c";
            put(x, y, n > .39 ? pick("-_.~=:", n) : " ", ink, lake);
        }
    }

    // A cabin with a smoking chimney, three warm windows and a jetty.
    const base = water + 2;
    const w = Math.round(Math.min(cols * .13, rows * .47));
    const h = Math.round(w * .26);
    const left = cabin - Math.floor(w * .45);
    const peak = base - h - Math.ceil(h * .94);
    for (let x = 0; x < cabin + w; x++) {
        const d = Math.abs(x - cabin - w) / cols;
        const bank = base + Math.round(d * 13 + .8 * Math.sin(x * .12) + noise(x));
        block(x, water - 1, 1.15, bank - water + 2, shadow);
        if (x % 3 === 0 && Math.abs(x - cabin) > w * .37) {
            pine(x, bank, Math.round(rows * (.04 + d * noise(x, 19) * .91)), shadow, "#18333d");
        }
    }
    block(left, base - h, w, h + 1, "#11222c");
    for (let j = 0; j < h; j++) {
        for (let i = 0; i < w; i++) put(left + i, base - j, "=", j % 2 ? "#192735" : "#24313c");
    }
    for (let y = peak; y <= base - h; y++) {
        const slope = (y - peak + 1) / (base - h - peak + 1);
        const start = left + w * (.24 - .3 * slope);
        block(start, y, w * (.54 + .56 * slope), 1.2, "#091820");
        put(start, y, "/", "#596065");
        for (let i = 0; i < w * .48; i++) put(left + w * .26 + i, y, i % 2 ? "." : "/", "#1b2b33");
    }
    block(left + w * .75, peak - 2, 2, 3, "#071922");
    for (let i = 0; i < 8; i++) {
        put(left + w * .75 + Math.sin(i * .82) * 2 + i * .24, peak - 3 - i, pick("~,'*", noise(i)), "#d9c5ab67");
    }
    for (const offset of [.13, .49, .79]) {
        const x = left + Math.round(w * offset);
        glow(x + 1, base - h * .53, h * .85 * dy, "#f2a45099");
        block(x, base - h * .76, Math.max(1, w * .115), Math.max(1, h * .41), "#fdd18f");
        put(x + 1, base - h * .58, "+", "#b66b43");
    }
    block(left + Math.round(w * .33), base - h * .8, w * .11, h * .8, "#071721");
    block(left + w - 2, base + 1, cols * .1, .56, shadow);
    for (const post of [.035, .09]) block(left + w - 2 + cols * post, base, 1, 3, shadow);

    for (let i = 0; i < cols * .13; i++) {
        for (const side of [0, 1]) {
            const x = side ? cols - i - 1 : i;
            const bottom = rows * (.89 + i / cols * .94);
            block(x, bottom, 1.2, Math.max(0, rows - bottom), shadow);
            if (i % 3 === 0) {
                const rise = (.14 + noise(i, 12 + side) * .57) * (1 - i / (cols * .15));
                pine(x, bottom + 1, Math.max(2, Math.floor(rows * rise)), shadow, "#0d2530");
            }
        }
    }
    const mist = ctx.createLinearGradient(0, height * .86, 0, height);
    mist.addColorStop(0, "#09192200");
    mist.addColorStop(1, "#091922");
    ctx.fillStyle = mist;
    ctx.fillRect(0, 0, width, height);

    // The wordmark is a 63 × 7 grid. Weather it with fixed gaps, never per-frame noise.
    const letters = {
        C: ["011110", "110011", "110000", "110000", "110000", "110011", "011110"],
        A: ["011110", "110011", "110011", "111111", "110011", "110011", "110011"],
        T: ["111111", "111111", "001100", "001100", "001100", "001100", "001100"],
        L: ["110000", "110000", "110000", "110000", "110000", "110000", "111111"],
        Y: ["110011", "110011", "110011", "011110", "001100", "001100", "001100"],
        S: ["011111", "110000", "110000", "011110", "000011", "000011", "111110"],
        M: ["1100011", "1110111", "1111111", "1111111", "1101011", "1100011", "1100011"],
    };
    const logoWidth = Math.min(width * .86, Math.max(width * .55, 460), height * 1.19, 860);
    const logoHeight = logoWidth / 8;
    const top = height * .1;
    const sx = logoWidth / 63, sy = logoHeight / 7;
    ctx.translate(Math.round((width - logoWidth) / 2), Math.round(top));
    const frost = ctx.createLinearGradient(0, 0, 0, logoHeight);
    frost.addColorStop(0, "#f1fcf4");
    frost.addColorStop(.65, "#c6e9e4");
    frost.addColorStop(1, "#98c4c8");
    ctx.fillStyle = frost;
    let start = 0;
    for (const letter of "CATACLYSM") {
        const glyph = letters[letter];
        glyph.forEach((line, y) => {
            for (let x = 0; x < line.length; x++) {
                if (line[x] === "0") continue;
                const x0 = Math.round((start + x) * sx), y0 = Math.round(y * sy);
                ctx.fillRect(x0, y0, Math.round((start + x + 1) * sx) - x0, Math.round((y + 1) * sy) - y0);
            }
        });
        start += glyph[0].length + 1;
    }
    for (let i = 1; i < 28; i++) {
        ctx.fillStyle = i % 4 === 0 ? "#06192129" : "#06192112";
        ctx.fillRect(0, i * logoHeight / 28, logoWidth, logoHeight / 138);
    }
    ctx.fillStyle = "#091922aa";
    for (let i = 0; i < 205; i++) {
        ctx.fillRect(logoWidth * noise(i, 12), logoHeight * noise(i, 22), sx * (noise(i, 97) * .4 + .02), sy * .085);
    }

    const font = logoWidth * .059;
    const center = logoHeight + font * .92;
    ctx.fillStyle = "#ffb263";
    ctx.font = `bold ${font}px Menlo, Consolas, "Liberation Mono", monospace`;
    const title = "FAULT LINES";
    const spacing = font * .93;
    for (let i = 0; i < title.length; i++) {
        ctx.fillText(title[i], logoWidth / 2 + (i - (title.length - 1) / 2) * spacing, center);
    }
    const rule = (logoWidth - title.length * spacing) / 2 - .5 * font;
    ctx.fillStyle = "#ffb263bd";
    for (const x of [0, logoWidth - rule]) {
        for (const y of [-.08, .08]) ctx.fillRect(x, center + y * font, rule, Math.max(1, font * .04));
    }
    return top + center + font * .5;
}
