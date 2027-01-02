// Dusk's approved Stage 2 component drawings. Commands are rasterized by the
// named sprite generator at native pixel resolution.
function hash(value) {
    value = Math.imul(value ^ (value >>> 16), 0x7feb352d);
    value = Math.imul(value ^ (value >>> 15), 0x846ca68b);
    return (value ^ (value >>> 16)) >>> 0;
}

function fixture(g, n, mask, style, reflector = false) {
    let A = style === 1,
        ink = "#091c28",
        slate = "#344f60",
        steel = "#577783",
        light = "#9cb8b4",
        rim = "#c6d2c0",
        shade = "#0a1a288c",
        cedar = "#ac6845",
        wood = "#7e4938",
        honey = "#d99962",
        walnut = "#482f32";
    let r = (a, b, w, h, color) => {
            g.fillStyle = color;
            g.fillRect(a, b, w, h);
        },
        o = (a, b, w, h, color) => {
            for (let i = -h; i <= h; i++) {
                let u = Math.round(w * Math.sqrt(1 - (i / (h + 0.25)) ** 2));
                r(a - u, b + i, 2 * u + 1, 1, color);
            }
        };
    function panel(a, b, w, h) {
        r(a, b, w, h, ink);
        r(a + 1, b + 1, w - 2, h - 2, slate);
        r(a + 1, b + 1, w - 2, 1, light);
        r(a + 1, b + 2, 1, h - 3, steel);
    }
    if (n === 1) {
        let u = A ? 16 : 8,
            z = A ? 16 : 22;
        o(u, 56, 8, 4, ink);
        o(u, 54, 6, 3, slate);
        r(u - 4, 53, 9, 1, light);
        r(u - 4, 10, 8, 45, ink);
        r(u - 3, 11, 4, 42, slate);
        r(u - 3, 11, 1, 40, light);
        panel(u - 5, 45, 10, 6);
        if (!A) {
            panel(u - 4, 6, 8, 8);
            panel(u - 4, 14, 20, 5);
            panel(u - 4, 31, 20, 5);
            r(u - 2, 9, 4, 2, rim);
        }
        let a = A ? 3 : 8;
        panel(z - 8, a, 16, 33);
        r(z - 6, a + 3, 12, 28, "#152735");
        for (let [b, k, hi] of [
            [a + 7, "#cc5141", "#ef8963"],
            [a + 16, "#dc9547", "#f5c16c"],
            [a + 25, "#428268", "#7ba77b"],
        ]) {
            o(z, b, 5, 5, ink);
            o(z, b, 3, 3, k);
            r(z - 2, b - 2, 3, 1, hi);
            r(z - 5, b - 5, 10, 1, steel);
            r(z - 4, b - 5, 6, 1, light);
        }
    } else if (mask & 9) {
        // North/south spans keep their side profile even at a turn. Run
        // the horizontal slats into the side rail at the common post.
        const bench = n === 10;
        const left = bench ? 7 : 11, right = bench ? 25 : 21;
        const top = mask & 8 ? 0 : 4, bottom = mask & 1 ? 32 : 28;
        const height = bottom - top;
        r(left + 2, top + 1, right - left, height, shade);
        r(left, top, right - left, height, ink);
        if (bench) {
            r(8, top, 3, height, walnut);
            r(8, top, 2, height, honey);
            for (let x of [12, 16, 20]) {
                r(x, top, 4, height, walnut);
                r(x, top, 3, height, cedar);
                r(x, top, 1, height, honey);
                r(x + 2, x - 2, 1, 5, wood);
            }
            if (!(mask & 8)) panel(left, top, 18, 4);
            if (!(mask & 1)) panel(left, bottom - 4, 18, 4);
        } else {
            r(12, top, 8, height, steel);
            r(12, top, 2, height, light);
            r(15, top, 2, height, slate);
            r(17, top, 1, height, light);
            if (!(mask & 8)) panel(left, top, 10, 3);
            if (!(mask & 1)) panel(left, bottom - 3, 10, 3);
        }
        for (const [bit, x, width] of [[4, 0, left], [2, right, 32 - right]]) {
            if (!(mask & bit)) continue;
            g.save();
            g.beginPath();
            g.rect(x, 0, width, 32);
            g.clip();
            fixture(g, n, 6, style);
            g.restore();
        }
        if (!bench) {
            panel(12, 11, 8, 9);
            r(15, 14, 2, 2, rim);
            if (reflector) r(13, 13, 5, 4, "#f4b967");
        }
    } else if (n === 10) {
        let left = mask & 4 ? 0 : 1,
            right = mask & 2 ? 32 : 31,
            w = right - left;
        r(left + 1, 22, w, 6, shade);
        for (let a of [mask & 4 ? -2 : 4, mask & 2 ? 30 : 23]) {
            panel(a, 13, 5, 15);
            r(a + 1, 21, 2, 5, steel);
            r(a - 1, 27, 7, 2, ink);
        }
        function slat(b, h) {
            r(left, b, w, h, walnut);
            r(left, b, w, h - 1, cedar);
            r(left, b, w, 1, honey);
            r(left + 6, b + 1, 6, 1, wood);
            r(left + 20, b + 1, 3, 1, honey);
        }
        if (!A) {
            for (let a of [4, 24]) panel(a, 4, 4, 14);
            r(left, 3, w, 10, ink);
            slat(4, 4);
            slat(8, 4);
            r(left, 12, w, 1, ink);
        }
        let y0 = A ? 9 : 14;
        r(left, y0 - 1, w, 24 - y0, ink);
        for (let b = y0; b < 21; b += A ? 4 : 3) slat(b, A ? 4 : 3);
        r(left, 20, w, 2, wood);
        r(left, 22, w, 1, ink);
        for (let a of [left, right - 3]) {
            if ((a === left && mask & 4) || (a !== left && mask & 2)) continue;
            panel(a, y0 - 1, 3, 24 - y0);
            r(a + 1, y0 + 2, 1, 1, rim);
            if (!A) {
                panel(a, 4, 3, 8);
                r(a + 1, 6, 1, 1, rim);
            }
        }
    } else {
        const left = mask & 4 ? 0 : 1,
            end = mask & 2 ? 32 : 31,
            w = end - left;
        r(left, 20, w, 3, shade);
        for (let a of mask ? [13] : [4, 23]) {
            panel(a, 6, 5, 20);
            r(a + 1, 20, 2, 4, steel);
            r(a - 2, 25, 9, 2, ink);
            r(a - 1, 25, 5, 1, slate);
        }
        r(left, 9, w, 11, ink);
        r(left, 10, w, 8, steel);
        r(left, 10, w, 2, light);
        r(left, 13, w, 2, slate);
        r(left, 15, w, 1, light);
        r(left, 18, w, 1, slate);
        for (let a of mask ? [15] : [6, 25]) {
            r(a - 1, 13, 3, 3, ink);
            r(a, 13, 1, 1, rim);
            if (reflector) {
                r(a - 2, 6, 5, 6, ink);
                r(a - 1, 7, 3, 4, "#f4b967");
            }
        }
    }
}
const ink = "#091d28",
    steel = "#52717f",
    silver = "#aac1ba",
    wood = "#97583c",
    honey = "#d49b66",
    brown = "#5a362f",
    gold = "#f8c875";
function fence(c, n, state, m, mask = 6) {
    let metal = n === 2,
        solid = n === 6,
        low = [4, 9, 11].includes(n),
        rope = n === 11;
    function r(x, y, w, h, k) {
        c.fillStyle = k;
        c.fillRect(x, y, w, h);
    }
    function line(a, b, x, y, k, w = 1) {
        let d = Math.max(Math.abs(x - a), Math.abs(y - b), 1);
        for (let i = 0; i <= d; i++)
            r(
                Math.round(a + ((x - a) * i) / d),
                Math.round(b + ((y - b) * i) / d),
                w,
                w,
                k,
            );
    }
    let top = low ? 12 : solid ? 2 : metal ? 3 : 9,
        hi = metal ? silver : honey,
        mid = metal ? steel : wood,
        lo = metal ? "#304654" : brown;
    function post(a, w = 5) {
        r(a, top - 2, w, 30 - top, ink);
        r(a + 1, top - 1, w - 2, 27 - top, mid);
        r(a + 1, top - 1, w - 2, 2, hi);
        r(a + 1, top, 1, 25 - top, hi);
        r(a + w - 2, top + 2, 1, 24 - top, lo);
    }
    function beam(a, b, y, col) {
        r(a, y, b - a + 1, 3, ink);
        r(a, y + 1, b - a + 1, 1, col);
    }
    function panel(a, b, t) {
        if (metal) {
            r(a, t, b - a + 1, 26 - t, "#061d2b85");
            for (let j = t; j < 26; j++)
                for (let i = a; i <= b; i++)
                    if ((i + j) % 8 === 0 || (i - j) % 8 === 0)
                        r(i, j, 1, 1, "#7b9da2");
            beam(a, b, t, silver);
            beam(a, b, 24, steel);
        } else if (solid) {
            r(a, t, b - a + 1, 27 - t, ink);
            for (let i = a; i <= b; i++) {
                let q = (i - a) % 5;
                r(
                    i,
                    t + 1,
                    1,
                    25 - t,
                    q === 0 ? brown : q === 1 ? "#b8754e" : "#86503c",
                );
            }
            beam(a, b, t, honey);
            beam(a, b, 23, wood);
        } else {
            beam(a, b, t + 4, wood);
            beam(a, b, 22, wood);
            for (let k = a + 1; k + 3 <= b; k += 6) {
                r(k, t + 2, 5, 25 - t, ink);
                r(k + 1, t + 1, 3, 25 - t, wood);
                r(k + 2, t, 1, 2, honey);
                r(k + 1, t + 2, 1, 22 - t, honey);
                r(k + 1, t + 1, 3, 1, honey);
            }
        }
    }
    if (low) {
        r(0, 26, 32, 2, "#0a182366");
        for (let j of rope ? [18] : [15, 22]) {
            for (let a = 0; a < 32; a++) {
                let d = rope
                    ? Math.round(
                          3 * Math.sin((Math.abs(a - 16) * Math.PI) / 32),
                      )
                    : 0;
                r(a, j + d, 1, rope ? 4 : 2, ink);
                r(a, j + d, 1, rope ? 2 : 1, rope ? "#d7ac6c" : silver);
            }
            if (n === 4)
                for (let a of [6, 25]) {
                    line(a - 2, j - 2, a + 2, j + 2, "#8da1a8");
                    line(a - 2, j + 2, a + 2, j - 2, "#c5d1c6");
                }
        }
        r(13, 11, 6, 17, ink);
        r(14, 12, 4, 14, rope ? wood : steel);
        r(14, 12, 4, 2, rope ? honey : silver);
    } else if (state) {
        r(0, 25, 5, 4, "#091b2677");
        r(27, 25, 5, 4, "#091b2677");
        if (state === 2) {
            post(0);
            post(27);
            if (m === 2) {
                r(4, 1, 5, 24, ink);
                r(5, 2, 3, 21, mid);
                r(5, 2, 1, 21, hi);
                r(5, 3, 3, 2, gold);
                r(6, 6, 1, 13, lo);
                r(1, 24, 6, 2, steel);
            }
            r(26, top + 7, 4, 3, ink);
            r(26, top + 7, 3, 1, gold);
        } else {
            r(0, 26, 32, 3, "#08182277");
            let t = top + 1;
            panel(4, 27, t);
            function brace(a, b, j, k) {
                line(a, b, j, k, ink, 3);
                line(a, b, j, k, metal ? silver : honey, 2);
            }
            if (m === 2) brace(5, t + 2, 24, 23);
            brace(5, 23, 24, t + 2);
            beam(4, 27, t, hi);
            beam(4, 27, 24, mid);
            post(0);
            post(27);
            for (let j of [t + 3, 21]) {
                r(1, j, 7, 3, ink);
                r(2, j + 1, 5, 1, steel);
            }
            let a = Math.round((t + 24) / 2);
            r(22, a, 9, 5, ink);
            r(23, a + 1, 6, 2, gold);
            if (state === 3) {
                r(20, a - 3, 7, 9, ink);
                r(21, a - 2, 5, 6, silver);
                r(22, a - 1, 3, 4, lo);
                r(18, a + 1, 11, 9, ink);
                r(19, a + 2, 9, 7, gold);
                r(22, a + 3, 3, 3, ink);
                r(23, a + 5, 1, 3, ink);
            }
        }
    } else {
        if (mask & 1 || mask & 8) {
            let y0 = mask & 8 ? 0 : 15;
            r(13, y0, 7, (mask & 1 ? 32 : 20) - y0, ink);
            r(14, y0, 5, (mask & 1 ? 32 : 20) - y0, mid);
            r(14, y0, 1, (mask & 1 ? 32 : 20) - y0, hi);
        }
        if (mask & 6) {
            let a = mask & 4 ? 0 : 16,
                b = mask & 2 ? 31 : 15;
            r(a, 26, b - a + 1, 3, "#08182277");
            panel(a, b, top);
        }
        post(13, 6);
    }
}

function opening(c, n, m) {
    const A = m === 1,
        ink = "#081922",
        wood = "#975c40",
        rim = "#d29160",
        dark = "#492f30",
        steel = "#4c7080",
        silver = "#a2bfb9",
        gold = "#f8c46d",
        glass = "#4d8491",
        glint = "#92c7c6",
        white = "#e1f4de",
        panel = "#723f32";
    function r(x, y, w, h, k) {
        c.fillStyle = k;
        c.fillRect(x, y, w, h);
    }
    function l(a, b, x, y, k, w = 1) {
        let d = Math.max(Math.abs(x - a), Math.abs(y - b), 1);
        for (let i = 0; i <= d; i++)
            r(
                a + Math.round(((x - a) * i) / d),
                b + Math.round(((y - b) * i) / d),
                w,
                w,
                k,
            );
    }
    function frame() {
        r(0, 2, 32, 3, ink);
        r(1, 2, 30, 2, wood);
        r(1, 2, 30, 1, rim);
        for (let a of [0, 28]) {
            r(a, 3, 4, 23, ink);
            r(a + 1, 4, 2, 20, wood);
            r(a + 1, 4, 1, 20, rim);
        }
        r(0, 23, 32, 7, ink);
        r(1, 24, 30, 5, dark);
        r(1, 24, 30, 3, wood);
        r(2, 24, 28, 1, "#e6aa72");
        r(3, 27, 26, 1, panel);
    }
    function pane(a, b, w, h) {
        r(a, b, w, h, ink);
        r(a + 1, b + 1, w - 2, h - 2, glass);
        for (let i = 0; i < Math.min(w - 3, h - 2); i++)
            r(a + 1, b + 1 + i, Math.min(w - 3, h - 2) - i, 1, "#75a6a7");
        l(
            a + w - 2,
            b + 1,
            a + w - Math.min(h, w) + 1,
            b + Math.min(h, w) - 2,
            glint,
        );
    }
    function boards(w) {
        for (let [a, b] of w
            ? A
                ? [
                      [9, 6],
                      [15, 17],
                  ]
                : [
                      [6, 10],
                      [18, 14],
                  ]
            : [
                  [4, 6],
                  [14, 11],
                  [21, 24],
              ]) {
            for (let x = 1; x < 31; x++) {
                let y = Math.round(a + ((b - a) * (x - 1)) / 29);
                r(x, y, 1, 6, ink);
                r(x, y + 1, 1, 4, "#ae6b43");
                r(x, y + 1, 1, 1, "#e6a96d");
                if (x === 4 || x === 26) r(x, y + 2, 2, 2, ink);
                if (x === 4 || x === 26) r(x, y + 2, 1, 1, silver);
            }
        }
    }
    if ([5, 13, 14].includes(n)) {
        let edge = n === 5 ? rim : n === 13 ? glint : silver,
            face = n === 5 ? wood : n === 13 ? glass : steel;
        r(29, 0, 3, 30, ink);
        r(30, 0, 1, 29, edge);
        for (let j = 0; j < 29; j++) {
            let dx = A ? 0 : Math.floor((28 - j) * 0.21);
            r(0, j, 3, 1, ink);
            r(dx, j, 6, 1, ink);
            r(dx + 1, j, 3, 1, face);
            r(dx + 1, j, 1, 1, edge);
        }
        for (let j of [4, 23]) r(0, j, 3, 3, ink);
        let x0 = A ? 4 : 9;
        r(x0, 5, 4, 6, ink);
        r(x0 + 1, 6, 2, 3, n === 5 ? gold : silver);
    } else if (n === 10) {
        c.drawImage("dusk_t_door_c");

        for (let i = 5; i < 27; i++) {
            let a =
                (A ? [8, 12, 10, 5, 8, 10] : [7, 10, 6, 9, 5, 7])[
                    Math.floor((i - 5) / 4)
                ] +
                (i % 4 < 2 ? i % 4 : 3 - (i % 4)) * 2;
            let b =
                (A ? [20, 24, 21, 18, 22, 18] : [22, 19, 25, 21, 24, 22])[
                    Math.floor((i - 5) / 4)
                ] -
                (i % 3);
            r(i, a - 2, 1, b - a + 4, ink);
            c.clearRect(i, a, 1, b - a);
            r(i, a, 1, b - a, "#0b19286e");
            if (i % 4 !== 0) {
                r(i, b + 1, 1, 1, rim);
                r(i, a - 2, 1, 1, "#cc8a54");
            }
        }
        if (!A) {
            l(5, 13, 15, 20, ink, 3);
            l(5, 13, 15, 20, wood, 2);
            l(6, 13, 15, 19, rim);
            l(20, 12, 24, 5, dark);
            r(24, 14, 4, 6, ink);
            r(25, 15, 3, 3, gold);
        }
    } else if (n === 16) {
        c.drawImage("dusk_t_door_c");
        boards(false);
        if (!A) {
            r(22, 15, 6, 5, ink);
            r(23, 16, 4, 2, gold);
        }
    } else {
        if (n === 8 || n === 11) {
            pane(2, 3, 28, 22);
            r(15, 4, 2, 20, dark);
            r(3, 13, 26, 2, dark);
        }
        if (n === 9) {
            if (A) {
                pane(3, 3, 26, 9);
                r(15, 4, 2, 7, dark);
                r(4, 11, 24, 2, wood);
                r(4, 11, 24, 1, rim);
            }
            for (let i = 0; i < 2; i++) {
                let a = i ? 24 : 4;
                r(a, 4, 4, 19, "#914e48");
                r(a + 1, 5, 2, 17, "#d68e69");
                r(a, 13, 4, 2, dark);
                if (!A) {
                    let b = i ? 21 : 7;
                    pane(b, 5, 4, 17);
                    r(b, 13, 4, 1, wood);
                    r(b, 5, 1, 17, rim);
                }
            }
        }
        frame();
        if (n === 15) {
            for (let [x, h, w] of A
                ? [
                      [4, 9, 5],
                      [10, 4, 4],
                      [20, 5, 4],
                      [24, 8, 4],
                  ]
                : [
                      [4, 13, 5],
                      [9, 6, 4],
                      [15, 3, 4],
                      [21, 7, 4],
                      [24, 11, 4],
                  ]) {
                for (let i = 0; i < h; i++)
                    r(
                        x + Math.floor((i * w * 0.54) / h),
                        23 - i,
                        Math.ceil(w * (1 - i / h)),
                        1,
                        glass,
                    );
                l(x, 23, x + Math.floor(w * 0.54), 24 - h, white);
                l(x + 1, 23, x + Math.floor(w * 0.54) + 1, 25 - h, glint);
            }
            if (!A) {
                for (let i = 0; i < 6; i++) r(4, 5 + i, 7 - i, 1, glass);
                l(4, 10, 10, 4, white);
                l(23, 5, 27, 9, glint);
                r(13, 24, 3, 1, white);
                r(18, 25, 2, 1, glint);
            }
        }
        if (n === 4 && !A) {
            r(4, 5, 24, 2, "#261e2288");
            r(4, 7, 2, 16, "#261e2288");
            r(6, 22, 20, 1, wood);
            for (let a of [2, 29]) {
                r(a, 7, 1, 2, ink);
                r(a, 20, 1, 2, ink);
            }
        }
        if (n === 11) {
            for (let a of A ? [6, 12, 18, 24] : [7, 15, 23]) {
                r(a - 1, 3, 4, 21, ink);
                r(a, 4, 2, 19, steel);
                r(a, 4, 1, 19, silver);
            }
            if (!A) {
                r(3, 13, 26, 3, ink);
                r(3, 13, 26, 1, silver);
                r(3, 14, 26, 1, steel);
            }
        }
        if (n === 8) boards(true);
    }
}

function stairs(c, u, j) {
    const ink = "#081823";
    function r(x, y, w, h, k) {
        c.fillStyle = k;
        c.fillRect(x, y, w, h);
    }

    let [dark, mid, face, lit] = j
        ? ["#233946", "#4a6877", "#7396a0", "#c2d9d2"]
        : ["#402632", "#784135", "#bb7549", "#f2b776"];

    r(1, 3, 30, 29, "#07141c80");
    r(2, 1, 28, 29, ink);
    if (!u) {
        r(2, 1, 28, 2, mid);
        r(3, 2, 26, 1, dark);
        r(4, 3, 24, 6, dark);
    }
    for (let i = 0; i < 5; i++) {
        let y = u ? 2 + 5 * i : 10 + 4 * i;
        r(6, y, 20, 4, u ? dark : mid);
        r(6, y, 20, 2, face);
        r(6, y, 20, 1, lit);
        if (!u) r(6, y, 20, 4, "rgba(5,18,26," + (0.85 - 0.2 * i) + ")");
    }
    for (let a of [2, 27]) {
        r(a, 1, 3, 29, u ? mid : dark);
        r(a, 1, 1, 29, u ? lit : mid);
        for (let y of u ? [1, 23] : [1, 26]) {
            r(a - 1, y, 5, 5, ink);
            r(a, y + 1, 3, 3, mid);
            r(a, y + 1, 3, 1, lit);
        }
    }
    if (!u) {
        r(6, 29, 20, 2, face);
        r(6, 29, 20, 1, lit);
    }

    mark(c, 16, 16, u);
}
function slope(c, W, H, u) {
    function r(x, y, w, h, k) {
        c.fillStyle = k;
        c.fillRect(x, y, w, h);
    }
    let [deep, shade, earth, sun, hi] = [
        "#271f24",
        "#422d2a",
        "#74503d",
        "#a77950",
        "#cf9f69",
    ];
    for (let i = 0; i < W; i++) {
        let t = i >> 1,
            dist = Math.min(i, W - i - 1),
            e = Math.max(0, 6 - dist),
            noise = (k) =>
                Math.round(
                    1.4 * Math.sin(t * 0.51 + k) +
                        0.8 * Math.cos(t * 0.29 + k * 2),
                ) +
                (hash(t + 12 * k) % 2);
        let a = 4 + e + noise(1),
            b = H - 5 - e + noise(2),
            h = b - a;
        c.globalAlpha = 0.7;
        r(i, a, 1, h, u ? sun : shade);
        c.globalAlpha = 1;
        let n = H === 64 ? 4 : 2;
        for (let m = 0; m <= n; m++) {
            let y =
                m === 0
                    ? a
                    : m === n
                      ? b
                      : a + Math.round((h * m) / n) + noise(m + 3);
            let end = m === 0 || m === n,
                bright = u ? m === 0 : m === n;
            if (!end && hash((t >> 2) + m * 127) % 3 === 0) continue;
            let thickness = end ? 3 : W > 32 ? 2 : 1,
                q = hash(t + m * 37);
            r(i, y - 1, 1, thickness, bright ? sun : u ? shade : deep);
            r(
                i,
                y + (u ? -1 : thickness - 2),
                1,
                1,
                bright ? hi : end ? earth : u ? sun : earth,
            );
            if (end && q % 4 === 1)
                r(i, y + (u ? -2 : thickness - 1), 1, 1, bright ? sun : shade);
        }
    }
    for (let i = 0; i < W / 3; i++) {
        let p = (hash(i + 88) % (W - 8)) + 4,
            q = (hash(i + 48) % (H - 12)) + 6;

        r(p, q, 2, 1, u ? earth : shade);
        if (i % 3 === 1) {
            r(p, q - 1, 3, 2, shade);
            r(p, q - 1, 2, 1, u ? hi : sun);
        }
    }
}
function logDamage(c, broken) {
    const r = (x, y, width, height, color) => {
        c.fillStyle = color;
        c.fillRect(x, y, width, height);
    };
    for (let i = 0; i < 20; i++) {
        let a = 13 + Math.round(Math.sin(i * 0.72) * 2) + Math.floor(i / 6),
            b = i + 5;
        let w = broken ? [6, 10, 7, 5, 3][i >> 2] : 1;
        r(a - w, b, w + 2, 1, "#301f26");
        r(a - w - 1, b, 1, 1, "#d09153");
        if (broken) {
            r(a - w + 1, b, w, 1, "#181820");
            r(a + 2, b, 2, 1, "#a16a45");
        }
    }
    for (let k of [0, 1, 2, 3, 4, 5]) {
        r(15 + k, 11 - k, 2, 1, "#352327");
        r(15 + k, 12 - k, 1, 1, "#cf9356");
    }
    if (broken) {
        for (let [a, b, w] of [
            [4, 9, 7],
            [15, 16, 10],
            [6, 20, 6],
            [13, 24, 10],
            [3, 26, 6],
            [20, 27, 5],
        ]) {
            r(a, b, w, 2, "#37262b");
            r(a, b, w - 2, 1, "#bc7947");
        }
    }
}

function damagedLogWall(c, broken) {
    // These damage states use the established horizontal log wall silhouette.
    timber(c, true, 6);
    logDamage(c, broken);
}

function wall(c, n, m) {
    function r(a, b, w, h, k) {
        c.fillStyle = k;
        c.fillRect(a, b, w, h);
    }
    let ink = "#0c1d2b",
        rim = "#91adb3",
        steel = "#425663",
        pale = "#c2dad5";
    if (n === 4 || n === 6) {
        function plane(a, b, w, h) {
            c.save();
            c.beginPath();
            c.rect(a, b, w, h);
            c.clip();
            if (n === 4) {
                r(0, 0, 32, 32, "#808785");
                for (let i = 0; i < 24; i++)
                    r(
                        hash(i) % 32,
                        hash(i + 17) % 32,
                        1 + (i % 2),
                        1,
                        i % 2 ? "#71797a" : "#959a91",
                    );
                for (let x of [1, 29])
                    for (let y of [7, 15, 25]) r(x, y, 1, 1, "#535f64");
                if (m & 6) r(0, 17, 32, 1, "#515e64");
            } else {
                r(0, 0, 32, 32, "#32313a");
                for (let l = 0; l < 6; l++) {
                    let offset = [0, 5, 8, 2, 6, 1][l];
                    for (let i = -1; i < 4; i++) {
                        let X = offset + i * 11,
                            Y = l * 6 - 2,
                            w = 9 + ((i + l) % 2);
                        let shade = [
                            "#777674",
                            "#63656a",
                            "#827c70",
                            "#595c63",
                        ][(i + 4 + l * 3) % 4];
                        r(X + 1, Y, w - 2, 5, shade);
                        r(X, Y + 1, w, 3, shade);
                        r(X + 1, Y, w - 3, 1, "#9e9887");
                        r(X, Y + 4, 2, 1, "#41444c");
                    }
                }
            }
            c.restore();
        }
        // Use the same cap footprint on all sixteen joins. A south
        // continuation replaces only the central section of the face.
        const left = m & 4 ? 0 : 7, right = m & 2 ? 32 : 25;
        const top = m & 8 ? 0 : 5, bottom = m & 1 ? 32 : 18;
        r(6, top - 2, 20, bottom - top + 2, ink);
        r(left - 1, 3, right - left + 2, 25, ink);
        plane(left, 5, right - left, 13);
        plane(7, top, 18, bottom - top);
        r(7, top, 1, 5 - top, rim);
        if (!(m & 8)) r(left, 5, right - left, 1, rim);
        if (m & 4) r(0, 5, 7, 1, rim);
        if (m & 2) r(25, 5, 7, 1, rim);
        function face(x, width) {
            if (width <= 0) return;
            if (n === 6) {
                plane(x, 18, width, 9);
                r(x, 18, width, 9, "#101a328c");
            } else {
                r(x, 18, width, 9, "#596265");
                r(x, 19, width, 1, "#686f6f");
                r(x, 25, width, 2, "#485459");
            }
            r(x, 18, width, 1, "#282433");
        }
        if (m & 1) {
            face(left, 6 - left);
            face(26, right - 26);
        } else face(left, right - left);
    } else if (n === 5) {
        const left = m & 4 ? 0 : 10, right = m & 2 ? 32 : 22;
        const top = m & 8 ? 0 : 4, bottom = m & 1 ? 32 : 29;
        function mesh(x, y, w, h) {
            r(x, y, w, h, "#2d4246");
            for (let i = x; i < x + w; i += 3) r(i, y, 1, h, "#586d66");
            for (let i = y; i < y + h; i += 3) r(x, i, w, 1, "#485c5a");
        }
        mesh(left, 4, right - left, 25);
        mesh(10, top, 12, bottom - top);
        for (const [bit, y] of [[8, 4], [1, 24]]) {
            const rail = (x, w) => {
                r(x, y, w, 5, ink);
                r(x, y + 1, w, 2, "#8c7353");
                r(x, y + 1, w, 1, "#c6a679");
            };
            if (m & bit) {
                rail(left, 10 - left);
                rail(22, right - 22);
            } else rail(left, right - left);
        }
        for (const [bit, x] of [[4, 9], [2, 19]]) {
            if (m & bit && !(m & 9)) continue;
            r(x, top, 4, bottom - top, ink);
            r(x + 1, top, 2, bottom - top, "#a38a61");
        }
        if (m === 6) {
            r(0, 4, 4, 24, ink);
            r(1, 5, 2, 22, "#a38a61");
        }
    } else {
        r(0, 28, 32, 2, "#0a1a2655");
        if (n === 7) {
            r(0, 4, 32, 4, ink);
            r(0, 5, 32, 1, rim);
            r(0, 25, 32, 4, ink);
            r(0, 26, 32, 1, steel);
            for (let i = 2; i < 32; i += 8) {
                r(i, 6, 4, 21, ink);
                r(i + 1, 7, 2, 19, steel);
                r(i + 1, 7, 1, 18, rim);
            }
            r(0, 10, 32, 3, ink);
            r(0, 11, 32, 1, "#627785");
            for (let i = 3; i < 32; i += 8) r(i, 11, 1, 1, pale);
        } else {
            r(0, 4, 32, 24, "#4187908c");
            r(0, 4, 32, 2, ink);
            r(0, 5, 32, 1, pale);
            for (let i = 0; i < 20; i++) {
                r(22 - i, 6 + i, 4, 1, "#96d8dd9e");
                r(29 - i, 6 + i, 1, 1, "#b5ebeb");
            }
            r(0, 6, 1, 20, "#a4d2d3");
            r(0, 26, 32, 3, ink);
            r(0, 26, 32, 1, rim);
        }
    }
}

function mark(c, x, y, up) {
    for (const border of [1, 0]) {
        c.fillStyle = border ? "#081823" : up ? "#ffd281" : "#9ddde0";
        for (let step = 0; step < 9; ++step) {
            const width = step < 5 ? step : 1;
            c.fillRect(
                x - width - border,
                y + (up ? 1 : -1) * (step - 4) - border,
                2 * width + 1 + 2 * border,
                1 + 2 * border,
            );
        }
    }
}

function ladder(c, up, down) {
    const rect = (x, y, w, h, color) => {
        c.fillStyle = color;
        c.fillRect(x, y, w, h);
    };
    if (down) {
        rect(1, 2, 30, 29, "#081823");
        rect(2, 3, 28, 27, "#38505c");
        rect(2, 3, 28, 2, "#a5c2c4");
        rect(5, 6, 22, 21, "#081823");
        rect(5, 6, 22, 4, "#203340");
        rect(3, 27, 26, 2, "#729198");
        for (const x of [2, 27])
            for (const y of [5, 25]) rect(x, y, 2, 2, "#a5c2c4");
    }
    const top = up ? 0 : 2;
    const base = down ? 26 : 30;
    for (const x of [7, 22]) {
        rect(x, top, 4, base - top, "#081823");
        rect(x + 1, top + 1, 2, base - top - 1, "#648693");
        rect(x + 1, top + 1, 1, base - top - 1, "#a5c2c4");
    }
    for (let y = top + 4; y < base - 2; y += 6) {
        rect(10, y, 13, 4, "#081823");
        rect(10, y + 1, 13, 2, "#38505c");
        rect(10, y + 1, 13, 1, "#a5c2c4");
    }
    if (down) {
        for (let i = 0; i < 3; ++i) {
            rect(
                7,
                base - 12 + i * 4,
                19,
                4,
                `rgba(4,17,24,${0.2 + i * 0.24})`,
            );
        }
    }
    if (up) mark(c, 16, down ? 6 : 13, true);
    if (down) mark(c, 16, 20, false);
}

function timber(c, log, mask) {
    const east = mask & 2,
        west = mask & 4,
        south = mask & 1,
        north = mask & 8;
    const left = west ? 0 : east ? 10 : 5;
    const end = east ? 32 : west ? 22 : 27;
    const width = end - left;
    const r = (x, y, w, h, color) => {
        c.fillStyle = color;
        c.fillRect(x, y, w, h);
    };
    if (north || south) {
        const y = north ? 0 : 12;
        const bottom = south ? 32 : 21;
        r(5, y, 22, bottom - y, "#261b23");
        r(7, y, 18, bottom - y, log ? "#965736" : "#bc8151");
        for (const x of [9, 15, 21]) {
            r(x, y, 2, bottom - y, log ? "#68392b" : "#65382b");
            r(x + 2, y, 1, bottom - y, log ? "#c6834b" : "#dda368");
        }
    }
    if (!(east || west) && (north || south)) return;
    r(left, 3, width, 26, "#261b23");
    if (log) {
        for (const y of [4, 12, 20]) {
            const face = y === 20;
            r(left, y, width, 7, face ? "#542f2b" : "#754133");
            r(left, y + 1, width, 4, face ? "#734031" : "#995939");
            r(left, y + 1, width, 1, face ? "#ac6941" : "#cd8851");
            r(left, y + 6, width, 1, face ? "#402630" : "#512c26");
            const knot = Math.min(
                end - 5,
                Math.max(left + 1, y === 12 ? 5 : 20),
            );
            r(knot, y + 3, 4, 1, "#68392b");
            r(knot + 1, y + 2, 2, 1, "#673d30");
            for (const x of [west ? null : left, east ? null : end - 7]) {
                if (x === null) continue;
                r(x, y, 7, 7, "#261b23");
                r(x + 1, y + 1, 5, 5, "#d49054");
                r(x + 2, y + 2, 3, 3, "#945536");
                r(x + 3, y + 3, 1, 1, "#efb771");
            }
        }
    } else {
        r(left, 4, width, 14, "#bc8151");
        r(left, 18, width, 10, "#895338");
        for (let x = left; x < end; x += 8) {
            r(x, 4, 1, 24, "#65382b");
            r(x + 1, 4, 1, 14, "#dda368");
            r(x + 1, 18, 1, 9, "#a16a44");
            r(x + 4, 8, 1, 4, "#aa6c44");
            r(x + 4, 19, 1, 1, "#261b23");
        }
        r(left, 4, width, 2, "#e6b478");
        r(left, 16, width, 2, "#633f32");
        r(left, 16, width, 1, "#da985a");
    }
}

function relief(c, mask, up) {
    if (!mask) {
        slope(c, 32, 32, up);
        mark(c, 16, 16, up);
        return;
    }

    // Match a common profile on both sides of every tile boundary. At corners
    // and junctions the two arms merge into a single continuous weathered bank.
    const west = mask & 4,
        east = mask & 2,
        north = mask & 8,
        south = mask & 1;
    const top = up ? "#c79a65" : "#6d5144";
    const face = up ? "#a17952" : "#46332f";
    const shade = up ? "#76533c" : "#281f24";
    const bottom = up ? "#624433" : "#a57951";
    for (let y = 0; y < 32; ++y) {
        for (let x = 0; x < 32; ++x) {
            const atHorizontal =
                (west || east) && (west || x >= 5) && (east || x < 27);
            const atVertical =
                (north || south) && (north || y >= 5) && (south || y < 27);
            const line = (along, across, available) => {
                const taper = 2 * (1 - Math.cos((along * Math.PI) / 16));
                return available && across >= 6 + taper && across < 26 - taper;
            };
            const h = line(x, y, atHorizontal),
                v = line(y, x, atVertical);
            if (!h && !v) continue;
            const cross = h ? y : x;
            const limit = h ? x : y;
            const edge = 6 + 2 * (1 - Math.cos((limit * Math.PI) / 16));
            const fleck =
                limit > 0 && limit < 31 && hash(x + y * 32) % 21 === 0;
            let color = face;
            if (!h || !v) {
                if (cross - edge < 2) color = top;
                else if (32 - edge - cross < 2) color = bottom;
                else if (cross > 16 && cross < 20 && limit % 9 > 2)
                    color = shade;
            }
            c.fillStyle = fleck ? shade : color;
            c.fillRect(x, y, 1, 1);
        }
    }
    mark(c, 16, 16, up);
}

function capture() {
    const commands = [];
    return {
        commands,
        fillStyle: "#000000",
        globalAlpha: 1,
        fillRect(x, y, w, h) {
            commands.push([
                "rect",
                x,
                y,
                w,
                h,
                this.fillStyle,
                this.globalAlpha,
            ]);
        },
        clearRect(...args) {
            commands.push(["clear", ...args]);
        },
        drawImage(name) {
            commands.push(["image", name]);
        },
        save() {
            commands.push(["save"]);
        },
        restore() {
            commands.push(["restore"]);
        },
        beginPath() {},
        rect(...args) {
            this.pendingClip = args;
        },
        clip() {
            commands.push(["clip", ...this.pendingClip]);
        },
        translate(...args) {
            commands.push(["translate", ...args]);
        },
        rotate(radians) {
            commands.push(["rotate", Math.round(radians / (Math.PI / 2))]);
        },
    };
}

const draw = {
    fixture, fence, opening, stairs, relief, wall, timber, ladder, damagedLogWall,
    logDamage,
};
const jobs = JSON.parse(
    await new Promise((resolve, reject) => {
        let input = "";
        process.stdin.setEncoding("utf8");
        process.stdin.on("data", (chunk) => {
            input += chunk;
        });
        process.stdin.on("end", () => resolve(input));
        process.stdin.on("error", reject);
    }),
);
process.stdout.write(
    JSON.stringify(
        jobs.map(([name, ...args]) => {
            const context = capture();
            draw[name](context, ...args);
            return context.commands;
        }),
    ),
);
