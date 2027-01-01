import { Sprite } from "./pixels.mjs";

export function hash(n) {
    n = Math.imul(n ^ (n >>> 16), 0x7feb352d);
    n = Math.imul(n ^ (n >>> 15), 0x846ca68b);
    return (n ^ (n >>> 16)) >>> 0;
}
export function ground(c, id, v) {
    let n = hash(id * 171 + v),
        R = (m) => (n = hash(n + 67)) % m;
    function r(x, y, w, h, col) {
        c.fillStyle = "#" + col;
        c.fillRect(x, y, w, h);
    }
    function grass(x, y, d) {
        let a = d ? "9d8a59" : "547960",
            b = d ? "6f704d" : "3b6656";
        r(x - 3, y, 7, 1, d ? "41483d" : "203f40");
        for (let j = -1; j <= 1; j++) {
            let h = 2 + R(4);
            r(x + j * 2, y - h, 1, h, b);
            r(x + j * 3, y - h - 1, 1, 2, a);
        }
    }
    function flecks(k, a, b) {
        for (let i = 0; i < k; i++) {
            let x = R(28),
                y = R(31);
            r(x, y, 1 + R(3), 1, a);
            if (R(2)) r(x + 2, y - 1, 2, 1, b);
        }
    }
    if (id === 9 || id === 4) {
        let d = id === 4;
        r(
            0,
            0,
            32,
            32,
            d
                ? ["555941", "575b44", "545840"][v % 3]
                : ["2c5048", "2e5149", "2c4f46", "2d5146"][v % 4],
        );
        flecks(6, d ? "484f3f" : "244840", d ? "77704c" : "406355");
        if (v % 3 === 1) grass(5 + R(22), 9 + R(21), d);
        if (d)
            for (let i = 0; i < 3; i++) {
                let x = R(28),
                    y = R(29);
                r(x, y, 3, 1, "87794e");
                r(x + 3, y - 1, 1, 1, "87794e");
            }
    }
    if (id === 6) {
        r(0, 0, 32, 32, "773d41");
        for (let y = 0; y < 32; y += 2)
            for (let x = y % 4; x < 32; x += 4) r(x, y, 2, 1, "87484a");
        flecks(9, "6a393e", "934d4c");
    }
    if (id === 2) {
        r(0, 0, 32, 32, "493e39");
        flecks(9, "393439", "604b3c");
        if (v % 4 !== 0) {
            let x = 1 + R(8),
                y = 3 + R(22),
                w = 13 + R(10);
            for (let j = 0; j < 6; j++) {
                let l = Math.abs(j - 3) * 2 + R(3);
                r(
                    x + l,
                    y + j,
                    Math.max(2, w - l - R(4)),
                    1,
                    j === 0 ? "342f30" : j === 5 ? "70523e" : "35474a",
                );
            }
            r(x + 4, y + 2, 6 + R(5), 1, "668182");
            r(x + 7, y + 1, 4, 1, "517078");
            r(x + 3, y + 6, 6, 1, "362f2e");
            r(x + 11, y + 3, 3, 1, "506768");
        }
    }
    if (id === 8) {
        r(0, 0, 32, 32, "48595e");
        flecks(13, "405258", "536268");
        if (v % 4 === 0) {
            let x = 3 + R(13),
                y = 5 + R(20);
            r(x, y, 9, 1, "415458");
            r(x + 3, y + 1, 10, 1, "415458");
            r(x + 2, y + 2, 5, 1, "516065");
        }
    }
}
export function relief(c, n, X, Y, m, v = 0) {
    const t = new Sprite();
    const g = t.getContext("2d"),
        rich = m === 2;
    let s = hash(v + 42);
    const R = (a) => (s = hash(s + 329)) % a;
    function r(x, y, w, h, k) {
        g.fillStyle = "#" + k;
        g.fillRect(Math.round(x), Math.round(y), w, h);
    }
    function l(a, b, x, y, k, w = 1) {
        let d = Math.max(Math.abs(a - x), Math.abs(b - y), 1);
        for (let i = 0; i <= d; i++)
            r(a + ((x - a) * i) / d, b + ((y - b) * i) / d, w, w, k);
    }
    function o(x, y, w, h, k) {
        for (let j = -h; j <= h; j++) {
            let a = Math.round(w * Math.sqrt(1 - (j / (h + 0.25)) ** 2));
            r(x - a, y + j, 2 * a + 1, 1, k);
        }
    }
    function p(k, ...xy) {
        for (let y = 0; y < 32; y++) {
            let cross = [];
            for (let i = 0; i < xy.length; i += 2) {
                let j = (i + 2) % xy.length,
                    a = xy[i + 1],
                    b = xy[j + 1];
                if ((a <= y && b > y) || (b <= y && a > y))
                    cross.push(
                        Math.round(
                            xy[i] + ((y - a) * (xy[j] - xy[i])) / (b - a),
                        ),
                    );
            }
            cross.sort((a, b) => a - b);
            for (let i = 0; i < cross.length; i += 2)
                r(cross[i], y, 1 + cross[i + 1] - cross[i], 1, k);
        }
    }
    const ink = "10242c",
        shadow = "15252b99";
    if ([1, 6, 10].includes(n)) {
        const [edge, dark, mid, light, hi] = {
            1: ["382e2b", "573c32", "80573f", "a77955", "c3966c"],
            6: ["614832", "967347", "c4a064", "dbb873", "f2d692"],
            10: ["492f2c", "783f31", "a65a3c", "c57950", "df9b6a"],
        }[n];
        let a = 14 + R(5);
        o(16, 24, 14, 4, shadow);
        p(
            edge,
            1,
            23,
            4,
            20,
            5,
            16,
            a - 4,
            10,
            a,
            9,
            a + 5,
            10,
            25,
            16,
            27,
            20,
            30,
            23,
            27,
            26,
            21,
            26,
            18,
            28,
            6,
            26,
            2,
            25,
        );
        p(
            dark,
            2,
            23,
            6,
            16,
            a - 3,
            10,
            a + 4,
            11,
            24,
            16,
            28,
            23,
            24,
            25,
            17,
            26,
            7,
            25,
        );
        p(
            mid,
            3,
            22,
            6,
            16,
            a - 3,
            10,
            a + 4,
            11,
            22,
            15,
            20,
            17,
            25,
            22,
            16,
            21,
            11,
            24,
            7,
            23,
        );
        p(
            light,
            5,
            21,
            7,
            16,
            a - 3,
            10,
            a + 3,
            11,
            18,
            13,
            13,
            14,
            12,
            17,
            8,
            18,
        );
        r(a - 3, 11, 5, 1, hi);
        if (n === 6) {
            l(10, 19, 15, 17, light);
            l(15, 17, 21, 17, light);
            r(5, 22, 6, 1, light);
            r(12, 22, 5, 1, mid);
        }
        if (n === 10) {
            l(20, 13, 16, 16, dark);
            l(16, 16, 17, 18, dark);
            l(16, 16, 12, 16, dark);
            r(13, 17, 3, 1, light);
            r(21, 21, 4, 2, dark);
        }
        for (let i = 0; i < (rich ? 30 : n === 1 ? 9 : 3); i++) {
            let y = 14 + R(11),
                x = 8 + R(14);
            r(x, y, 1 + R(2), 1, R(2) ? dark : light);
        }
        for (let i = 0; i < (rich ? 13 : 4); i++) {
            let x = 2 + R(27),
                y = 24 + R(5);
            r(x, y, 2, 2, dark);
            r(x, y, 2, 1, mid);
        }
        if (rich) {
            for (let [x, y] of [
                [4, 21],
                [15, 19],
                [22, 24],
                [6, 26],
            ]) {
                o(x, y, 2, 1, edge);
                r(x - 1, y - 1, 3, 1, light);
                r(x, y - 2, 2, 1, hi);
            }
        }
    } else if ([2, 4, 7, 9, 11].includes(n)) {
        const shallow = n === 7;
        o(16, 17, 15, 11, "352929");
        o(16, 16, 14, 10, "956747");
        o(16, 17, 13, 10, "382729");
        o(16, 17, 12, 9, "694332");
        for (let x = 5; x <= 27; x += 3) {
            let y = 9 + Math.floor((x - 16) ** 2 / 23);
            r(x, y, 2, 3 + R(3), "50332a");
            r(x, y, 2, 1, "a06d48");
        }
        o(16, 20, 12, 7, shallow ? "58382d" : "10202a");
        o(16, 21, 10, 5, shallow ? "936345" : "08141e");
        if (shallow) {
            r(10, 20, 4, 1, "b58959");
            r(17, 18, 4, 1, "af7f59");
            r(18, 22, 3, 1, "714935");
        }
        for (let [x, y] of [
            [3, 14],
            [8, 8],
            [21, 7],
            [28, 12],
            [7, 25],
            [17, 27],
            [24, 26],
        ]) {
            r(x, y, 3, 2, "583a30");
            r(x, y - 1, 2, 1, "a47951");
        }
        if (rich)
            for (let i = 0; i < 30; i++) {
                let a = R(100) * 0.0628,
                    x = 15 + 14 * Math.cos(a),
                    y = 16 + 11 * Math.sin(a);
                r(x, y, 2, 2, "47302c");
                r(x, y, 2, 1, R(2) ? "c09266" : "93603f");
            }
        if (n === 4) {
            for (let i = 0; i < 5; i++) {
                let x = 4 + i * 5,
                    y = 6 + (i % 2);
                r(x, y, 5, 22, ink);
                r(x + 1, y + 1, 4, 19, i % 2 ? "b27246" : "935533");
                r(x + 1, y + 1, 1, 18, "d5995c");
                r(x + 2, y + 3, 1, 1, ink);
                r(x + 2, y + 17, 1, 1, ink);
                if (rich) r(x + 3, y + 6 + R(4), 1, 7, "6c4432");
            }
        }
        if (n === 9) {
            for (let [x, y, a] of [
                [6, 19, 1],
                [11, 20, 3],
                [17, 18, 1],
                [21, 20, 4],
                [14, 24, -3],
                [19, 24, 2],
                [8, 23, -2],
            ]) {
                p("55939f", x - 2, y, x + a, y - 9, x + 2, y);
                l(x - 1, y - 2, x + a, y - 8, "c4faf3");
                r(x + a, y - 8, 1, 2, "ffffff");
            }
        }
        if (n === 11) {
            for (let [x, y] of [
                [9, 20],
                [16, 18],
                [23, 20],
                [13, 25],
                [20, 24],
            ]) {
                r(x - 2, y - 7, 5, 8, ink);
                r(x - 1, y - 6, 3, 6, "8e5132");
                r(x - 1, y - 6, 1, 5, "c17a41");
                p("ffcf87", x - 1, y - 5, x, y - 12, x + 1, y - 5);
                l(x, y - 10, x + 1, y - 6, "d59456");
            }
        }
    } else if (n === 3 || n === 12) {
        o(16, 26, 12, 2, shadow);
        g.translate(3, 5);
        g.scale(0.8, 0.8);
        p(ink, 3, 21, 6, 13, 11, 9, 21, 8, 27, 14, 29, 22, 24, 26, 7, 26);
        p("405767", 5, 21, 7, 14, 13, 10, 20, 9, 26, 15, 27, 21, 23, 24, 8, 24);
        p("708d93", 6, 20, 8, 14, 13, 10, 20, 9, 23, 13, 18, 16, 12, 16);
        l(9, 13, 13, 10, "a5b5ac");
        r(13, 10, 6, 1, "a5b5ac");
        p("2f4050", 19, 22, 24, 15, 26, 17, 26, 22, 23, 24, 14, 24);
        if (n === 12) {
            p(
                "674434",
                5,
                20,
                10,
                18,
                15,
                20,
                19,
                17,
                25,
                18,
                23,
                23,
                19,
                25,
                8,
                24,
            );
            r(8, 20, 5, 1, "ae7c51");
            r(18, 19, 4, 1, "ae7c51");
            o(5, 26, 4, 1, "49312b");
            r(3, 25, 4, 1, "a17449");
        } else {
            r(6, 24, 7, 2, "577046");
            l(8, 24, 6, 20, "94a957");
            l(7, 24, 11, 21, "78934d");
            r(22, 24, 3, 1, "476444");
            l(22, 24, 25, 21, "718c4a");
        }
        if (rich) {
            l(19, 10, 16, 14, "344555");
            l(16, 14, 18, 17, "344555");
            l(16, 14, 12, 14, "344555");
            for (let i = 0; i < 12; i++)
                r(5 + R(22), 25 + R(4), 2, 1, R(2) ? "7b8e88" : "344555");
        }
    } else if (n === 5) {
        o(15, 23, 14, 4, shadow);
        o(15, 20, 12, 5, "63412d");
        o(15, 17, 9, 4, "875430");
        for (let j = 0; j < (rich ? 30 : 17); j++) {
            let y = 13 + R(13),
                x = 4 + R(18) + (y < 16 ? 2 : 0),
                dy = R(6) - 3;
            l(x, y, x + 4, y + dy, "523123", 3);
            l(x, y, x + 3, y + dy, ["d7a065", "ac6c39", "efc282"][j % 3], 2);
            r(x, y, 2, 1, "e7b476");
        }
    }
    c.drawImage(t, X, Y);
}
