import { Sprite } from "./pixels.mjs";
import { hash } from "./terrain.mjs";

export function plant(ctx, n, v, X, Y) {
    let s = hash(v + 13),
        rnd = (m) => (s = hash(s + 331)) % m;
    let t = new Sprite();
    let g = t.getContext("2d");
    const dark = "112e30",
        shade = "1b4137",
        leaf = "4e7d4d",
        mid = "366346";
    function r(x, y, w, h, k) {
        g.fillStyle = "#" + k;
        g.fillRect(Math.round(x), Math.round(y), w, h);
    }
    function l(a, b, x, y, k, w = 1) {
        let m = Math.ceil(Math.max(Math.abs(x - a), Math.abs(y - b), 1));
        for (let i = 0; i <= m; i++)
            r(a + ((x - a) * i) / m, b + ((y - b) * i) / m, w, w, k);
    }
    function o(x, y, w, h, k) {
        for (let j = -h; j <= h; j++) {
            let a = Math.round(w * Math.sqrt(1 - (j / (h + 0.25)) ** 2));
            r(x - a, y + j, 2 * a + 1, 1, k);
        }
    }
    if (n === 1) {
        o(16, 24, 9, 3, dark);
        function frond(x, y, bx, by, hi, lo) {
            let at = (f) => [
                16 * (1 - f) ** 2 + 2 * f * (1 - f) * bx + x * f * f,
                25 * (1 - f) ** 2 + 2 * f * (1 - f) * by + y * f * f,
            ];
            for (let k = 0; k < 10; k++) {
                let a = at(k / 10),
                    b = at((k + 1) / 10);
                l(...a, ...b, dark, 2);
            }
            for (let i = 2; i <= 8; i += 2) {
                let [a, b] = at(i / 10),
                    [c, d] = at(i / 10 + 0.13),
                    dx = c - a,
                    dy = d - b,
                    len = Math.hypot(dx, dy);
                for (let sign of [-1, 1]) {
                    let m = i === 8 ? 1.6 : 2.8,
                        u = c - (sign * dy * m) / len,
                        z = d + (sign * dx * m) / len;
                    l(a, b + 1, u, z + 1, dark, 2);
                    l(a, b, u, z, sign === 1 ? lo : hi, 2);
                }
            }
            for (let k = 0; k < 10; k++)
                l(...at(k / 10), ...at((k + 1) / 10), hi);
        }
        frond(15 + rnd(3), 2, 14, 10, "a6bb66", "537e46");
        frond(3, 10, 7, 7, "739949", mid);
        frond(28, 9, 24, 6, "83a553", "416c42");
        frond(2, 23, 6, 14, "7fa651", "426f43");
        frond(29, 24, 26, 14, "91ae5e", "497344");
    }
    if (n === 3 || n === 9) {
        let tall = n === 9;
        // Stagger the upper and lower tufts so meadows do not repeat a triangle.
        const clumps = tall
            ? [[8, 21], [22, 20], [15, 27]]
            : [
                  [[8, 15], [23, 18], [14, 28]],
                  [[18, 13], [8, 25], [23, 27]],
                  [[8, 17], [22, 25]],
                  [[23, 14], [13, 20], [7, 29]],
              ][v % 4];
        for (let [a, b] of clumps) {
            a = Math.max(6, Math.min(24, a + rnd(5) - 2));
            b = Math.max(tall ? 20 : 10, b - rnd(5));
            o(a, b, 5, 1, "1c3935");
            for (let j = -3; j <= 3; j++) {
                let h = (tall ? 17 : 9) - rnd(3) - Math.abs(j),
                    x = a + j * (tall ? 2 : 1.7),
                    y = b - h,
                    z = a + j * 0.9;
                l(z, b - 1, x, y, dark, 2);
                l(z, b - 1, x, y, j % 2 ? leaf : mid);
                l(
                    x,
                    y,
                    x + (z - x) * 0.45,
                    y + h * 0.35,
                    j % 2 ? "9baa5a" : "72944e",
                );
                if (tall && Math.abs(j) === 1) {
                    r(x, y - 3, 1, 4, "c5ac62");
                    r(x + 1, y - 2, 1, 2, "998950");
                }
            }
        }
    }
    if (n === 5) {
        o(15, 23, 12, 2, "203d36");
        for (let [x, y, k] of [
            [6, 21, -1],
            [14, 24, 1],
            [24, 22, 1],
        ]) {
            let z = y - 4 - rnd(7);
            for (let [a, b] of [
                [x - 5, z + 2],
                [x + k, z - 2],
                [x + 5, z + 1],
            ]) {
                l(x, y, a, b, dark, 2);
                l(x, y - 1, a, b, "a07646");
                l(x, y - 2, a, b + 2, "755138");
                for (let i of [-1, 1]) {
                    let u = a + i * 2,
                        w = b + rnd(3);
                    o(u, w, 2, 2, shade);
                    o(u, w - 1, 2, 1, mid);
                    r(u - 1, w - 2, 2, 1, i > 0 ? "85a456" : "5c8a4e");
                }
            }
            l(x, y, x + 4, y - 4, "976b42");
            l(x - 3, y - 6, x + 3, y - 3, "795a3c");
            o(x + 4, y - 4, 3, 2, shade);
            r(x + 2, y - 6, 4, 2, "699049");
        }
    }
    if (n === 8) {
        o(16, 26, 12, 2, "142f32");
        function branch(x, y, a, b) {
            l(x, y, a, b, dark, 3);
            l(x, y, a, b, "6e5134", 2);
            l(x, y, a, b, "a07a4a");
        }
        function spray(x, y, w, h, lit) {
            let rim = lit ? "83a758" : "65894b",
                fill = lit ? "537d47" : "3e6743";
            for (let j = -h; j <= h; j++) {
                let len =
                        w -
                        (Math.abs(j) === h ? 3 : Math.abs(j) >= h - 1 ? 1 : 0),
                    a = x - len + rnd(2),
                    b = x + len - rnd(2);
                r(a - 1, y + j, b - a + 3, 2, j > 0 ? "173635" : "1e4238");
                r(
                    a,
                    y + j,
                    b - a + 1,
                    1,
                    j < 0 ? fill : j < h - 1 ? "305a3f" : "234738",
                );
            }
            for (let k = 0; k < 5; k++) {
                let a = x - w + 1 + rnd(w * 2 - 2),
                    b = y - h + rnd(h);
                r(a - 1, b, 3, 2, fill);
                r(a, b - 1, 2, 1, k % 2 ? rim : lit ? "70974c" : "537b47");
            }
        }
        for (let [x, y, a, b] of [
            [12, 25, 5, 14],
            [12, 25, 14, 9],
            [18, 25, 23, 12],
            [18, 25, 27, 17],
            [11, 25, 9, 18],
            [17, 24, 17, 16],
        ])
            branch(x, y, a, b);
        for (let [x, y, w, h, i] of [
            [5, 13, 3, 3, 1],
            [11, 9, 5, 4, 1],
            [22, 13, 4, 4, 0],
            [6, 20, 4, 3, 0],
            [16, 15, 5, 4, 0],
            [26, 20, 4, 3, 1],
            [10, 17, 5, 3, 1],
            [20, 19, 5, 3, 0],
        ])
            spray(x + rnd(3) - 1, y + rnd(2), w, h, i);
    }
    if (n === 6) {
        const palette = [
            ["ac5e3c", "de925a"],
            ["a67a39", "d9a951"],
            ["837741", "baba64"],
            ["914d34", "c97343"],
        ];
        function fallen(x, y, k, rot) {
            const [d, h] = palette[k % 4],
                pattern = [
                    "...x..",
                    "..xX.x",
                    "x.XXxx",
                    "xxXxx.",
                    ".xxx..",
                    "...s..",
                ];
            for (let j = 0; j < 6; j++)
                for (let i = 0; i < 6; i++) {
                    let a = pattern[j][i];
                    if (a === ".") continue;
                    let p = i - 3,
                        q = j - 3,
                        u = [p, q, -p, -q][rot],
                        w = [q, -p, -q, p][rot];
                    r(x + u, y + w + 1, 1, 1, "49332b");
                    r(
                        x + u,
                        y + w,
                        1,
                        1,
                        a === "s" ? "775331" : a === "X" ? h : d,
                    );
                }
        }
        const h = 4;
        o(16, 20, 12, h, "3a302b");
        o(16, 18, 12, h, "66402d");
        o(16, 16, 10, h - 2, "815233");
        for (let i = 0; i < 55; i++) {
            let x = rnd(21) - 10,
                y = rnd(h * 2 - 2) - h + 1;
            if (Math.abs(x) + Math.abs(y) < 13)
                r(15 + x, 18 + y, 2, 1, palette[rnd(4)][0]);
        }
        const places = [
            [4, 11],
            [12, 13],
            [20, 11],
            [26, 15],
            [16, 16],
            [7, 18],
            [23, 19],
            [13, 21],
            [5, 25],
            [26, 25],
        ];
        for (let [x, y] of places)
            fallen(x + rnd(3) - 1, y + rnd(2), (x + y + rnd(2)) % 4, rnd(4));
    }
    ctx.drawImage(t, X, Y);
}
export function specimen(c, n, X, Y, v, input, produce = true) {
    let t = new Sprite();
    let g = t.getContext("2d");
    const dark = "10292c",
        stem = "648344",
        mint = "8aa955";
    function r(x, y, w, h, k) {
        g.fillStyle = "#" + k;
        g.fillRect(Math.round(x), Math.round(y), w, h);
    }
    function l(a, b, x, y, k, w = 1) {
        let m = Math.ceil(Math.max(Math.abs(x - a), Math.abs(y - b), 1));
        for (let i = 0; i <= m; i++)
            r(a + ((x - a) * i) / m, b + ((y - b) * i) / m, w, w, k);
    }
    function o(x, y, w, h, k) {
        for (let j = -h; j <= h; j++) {
            let a = Math.round(w * Math.sqrt(1 - (j / (h + 0.25)) ** 2));
            r(x - a, y + j, 2 * a + 1, 1, k);
        }
    }
    function stamp(x, y, rows, p) {
        rows.split("/").forEach((row, j) =>
            [...row].forEach((s, i) => {
                if (p[s]) r(x + i, y + j, 1, 1, p[s]);
            }),
        );
    }
    function leaf(x, y, d = 1) {
        l(x, y, x + 4 * d, y - 3, "17382d", 3);
        l(x, y - 1, x + 4 * d, y - 4, "4e8048", 2);
        l(x + d, y - 2, x + 4 * d, y - 4, mint);
    }
    function sprig(x, y, a, b) {
        l(x, y, a, b, dark, 2);
        l(x, y - 1, a, b, stem);
    }
    if ([1, 4, 5, 9].includes(n)) {
        plant(g, 8, v, 0, 0);
        if (n === 1 && produce)
            for (let [x, y] of [
                [8, 12],
                [16, 15],
                [21, 10],
                [24, 18],
                [10, 20],
                [13, 8],
            ]) {
                o(x, y, 2, 2, "192a43");
                r(x - 1, y - 1, 3, 3, "6197dd");
                r(x - 1, y - 1, 2, 1, "acd6f1");
            }
        if (n === 4)
            for (let [x, y, d] of [
                [8, 7, -1],
                [21, 9, 1],
                [14, 17, 1],
                [26, 15, -1],
            ]) {
                l(x, y + 5, x + d * 2, y, "342f29", 2);
                l(x, y + 4, x + d * 2, y, "986c43");
                r(x + d * 2, y, 2, 1, "d9af72");
                leaf(x, y + 5, -d);
            }
        if (n === 5 && produce)
            for (let [x, y] of [
                [5, 10],
                [11, 4],
                [20, 8],
                [15, 15],
            ])
                stamp(
                    x,
                    y,
                    ".ddd.d./dhhhrrd/dhrrrhd/drdshrd/drhrssd/.drssd./..ddd..",
                    { d: "512732", r: "da4456", h: "ff9282", s: "952c40" },
                );
        if (n === 9 && produce)
            for (let [x, y] of [
                [4, 12],
                [12, 8],
                [21, 14],
                [12, 18],
            ])
                stamp(
                    x,
                    y,
                    ".gggg./.gdddg./dhrdhrd/drdrdrd/.hrhrd./.drdrd./..hrd../..dd...",
                    { d: "58283a", r: "bf3168", h: "f983ab", g: "7d964a" },
                );
    }
    if (n === 7) {
        o(15, 26, 13, 2, dark);
        for (let x of [7, 21]) {
            l(x, 25, x + 4, 10, "342e27", 3);
            l(x + 1, 24, x + 5, 10, "aa7950");
        }
        l(3, 12, 27, 9, "6a4b33", 2);
        for (let x of [4, 8, 12, 16, 20, 24]) {
            let y = x === 16 ? 9 : 12;
            leaf(x, y, -1);
            leaf(x, y, 1);
            leaf(x + 2, y + 3, -1);
        }
        if (produce) {
            for (let [x, y] of [
                [6, 13],
                [15, 15],
                [25, 11],
            ])
                for (let [a, b] of [
                    [-2, 0],
                    [2, 0],
                    [0, 3],
                    [0, 6],
                ]) {
                    o(x + a, y + b, 2, 2, "29223d");
                    r(x + a - 1, y + b - 1, 3, 3, "895ab6");
                    r(x + a - 1, y + b - 1, 2, 1, "cfa1e6");
                }
        }
    }
    if (n === 12) {
        o(16, 25, 14, 2, dark);
        for (let x of [6, 12, 18, 24]) {
            leaf(x, 22, -1);
            leaf(x, 23, 1);
            leaf(x, 18, x % 4 ? 1 : -1);
        }
        if (produce) {
            for (let [x, y] of [
                [4, 18],
                [13, 15],
                [21, 19],
            ])
                stamp(
                    x,
                    y,
                    ".g.g.g./.dgggd./drrrrrd/drhrhrd/.rrrrd./.drhrd./..drd../...d...",
                    { d: "662b25", r: "ed4937", h: "ffd174", g: "9ebc55" },
                );
        }
    }
    if (n === 6 || n === 11) {
        o(16, 25, 10, 2, dark);
        for (let x of [10, 14, 19, 21]) leaf(x, 24, x < 15 ? -1 : 1);
        for (let [x, y] of n === 6
            ? [
                  [9, 15],
                  [17, 8],
                  [23, 16],
              ]
            : [
                  [7, 12],
                  [15, 7],
                  [23, 11],
                  [16, 16],
              ]) {
            sprig(16, 24, x, y);
            if (n === 11) {
                stamp(
                    x - 4,
                    y - 4,
                    "...ddd.../.dw.w.wd./.dwwwwwd./.wwgggww./dwwgggwwd/.wwgggww./.dwwwwwd./.dw.w.wd./...ddd...",
                    { d: dark, w: "f2ebd5", g: "ecac39" },
                );
            } else if (x === 17) {
                o(x, y, 5, 5, "294543");
                o(x, y, 4, 4, "95aaa0");
                for (let i = 0; i < 12; i++)
                    r(
                        x + Math.cos(i * 0.53) * 3 - 1,
                        y + Math.sin(i * 0.53) * 3 - 1,
                        2,
                        2,
                        "e1e6cd",
                    );
                r(x - 1, y - 1, 2, 2, "e5c67b");
                r(23, 5, 2, 1, "ffffdc");
                r(25, 3, 1, 1, "ffffdc");
            } else {
                o(x, y, 4, 3, "51412c");
                o(x, y - 1, 3, 2, "edab26");
                r(x - 2, y - 3, 5, 2, "ffe261");
                r(x - 3, y - 4, 1, 2, "ffdc51");
                r(x + 2, y - 4, 1, 2, "ffdc51");
            }
        }
    }
    if (n === 8) {
        g.drawImage(input, 0, 0);
        stamp(
            9,
            3,
            ".......d......./......dhd....../...d..dhhd.d.../...dhd.dhhdhd.../d..dhhphhhhd..d/dhddphphphhddhd/.dhhhpphpphhhd./.dpphhggghhppd./..drppgggpprd../...drrppprrd.../.....ddddd.....",
            { d: "422d46", h: "fff0dc", p: "fa94a8", r: "cc6085", g: "f1bf46" },
        );
    }
    if (n === 10) {
        r(4, 25, 22, 2, "1b4955");
        r(7, 26, 12, 1, "70a5aa");
        for (let [x, y] of [
            [6, 19],
            [10, 13],
            [14, 18],
            [18, 11],
            [21, 17],
            [25, 14],
        ]) {
            r(x - 1, y, 4, 25 - y, dark);
            r(x, y, 2, 24 - y, "a08c4b");
            r(x, y, 2, 2, "edca80");
            l(x, 24, x - 3, y + 1, "658a47");
            l(x + 1, 24, x + 3, y + 2, "729956");
        }
    }
    c.drawImage(t, X, Y);
}
