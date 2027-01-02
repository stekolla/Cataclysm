// Rebuild the Dusk paper doll atlases with node scripts/dusk_local/paper_doll.cjs out/paper.
"use strict";

const fs = require("node:fs");
const path = require("node:path");
const zlib = require("node:zlib");

const TILE = 32;
const directions = ["n", "ne", "e", "se", "s", "sw", "w", "nw"];
const poses = ["idle", "stride", "crouch", "prone", "attack"];
const skins = {
    pale: "ffe5cf efbea7 b57f78",
    dark: "ca8961 94573e 613745",
    lighter: "ffdcaf efac82 b06b59",
    light: "ffce9c d99069 9c5545",
    medium: "e8a56e ba704c 783d37",
    pink: "ffd5c0 e69d8b b76060",
    tan: "f9ba7a cb8551 915137",
    olive: "e8b982 be895e 865447",
};
const hairs = {
    black: "536074 313644 192334",
    brown: "ab7046 774333 462933",
    light_brown: "e5ae73 b97c4e 854b37",
    blond: "ffe5a0 e7b359 a46b40",
    platinum: "fff7cb e6d9b0 af9383",
    red: "ffaf60 d45e36 883536",
    gray: "d4d7c8 969d9f 596174",
    white: "ffffea dce0d7 98a4af",
};
const eyes = {
    blue: "63cff4",
    brown: "8a4b29",
    hazel: "bba35c",
    amber: "ffb338",
    gray: "aabec2",
    green: "61d28d",
    red: "e85842",
    violet: "c58efd",
};
// RGB markers replaced by the renderer before applying lighting.
const paletteMarkers = "ff0001 ff0002 ff0003";
const palette = {
    k: "081723",
    w: "fff2d3",
    p: "71909c",
    q: "45677c",
    r: "2c425a",
    u: "b17850",
    v: "684236",
    z: "ffc878",
    b: "422b32",
    T: "c1d5cb",
    G: "758d9b",
    V: "354959",
    R: "eb6847",
    W: "e69954",
    Y: "ffe854",
    O: "ed792d",
    L: "9da677",
    M: "666d4e",
};
const garments = {
    bare: ["a0b4bd 657b83 45585f 253940", null],
    shirt: ["a9e2d4 4a9998 306578 1b3948", ["BBkwwkBk", "BBBkCBBC", "BBBCBCBC", "BBBBBCBC"]],
    leather: [
        "de9967 995339 69372e 412431",
        ["ABkTTkAk", "BAkGkABk", "BBAkABBC", "BGBCBBGC", "CBBCBBCC", "CBCCCCGC"],
    ],
    safety: [
        "b8d4e0 7295a9 486076 2c3949",
        ["YOkBBkOY", "YOkCBkOY", "YYOkFOYY", "wwwwkwww", "OOOOkOOO", "YYYOFOYY", "wwwwkwww"],
    ],
    carrier: [
        "b1bf8c 74895a 475c42 243335",
        ["VkkBBkkV", "VMMMMMMV", "VLLMMMMV", "VMMMMMMV", "VVVVVVVV", "LkkLLkLL", "MkkMMkMM"],
    ],
    lab: [
        "ffffe3 d3e3df 91b1ba 496272",
        ["AAkBBkAA", "BAkBkAAB", "BBAkABBB", "BBBkBBRG", "BBBkBBCB", "BBBkBBBB", "BBCkBBCB"],
    ],
    rain: [
        "fff693 fbc045 d78327 884028",
        ["ABBBBBBA", "BBBOkBBB", "BBBBOBBB", "BBBBOBBB", "AAABOAAA", "BCCBOBCC", "BBBBOBBB"],
    ],
    firefighter: [
        "8b909c 505468 30364a 20273a",
        ["OYkBBkYO", "OYkCBkYO", "OYOkCOYO", "wwwkGwww", "YYYkGYYY", "BBBkGBBB", "YYYkGYYY", "wwwkGwww"],
    ],
    coat: [
        "a9bdd0 657d97 435571 25364d",
        ["ABkCBkAA", "BAkBkAAB", "BBAkABBB", "BBBkBBGB", "BBBkBBCB", "BBBkBBBB", "BBCkBBCB"],
    ],
    steel: [
        "c7dfdc 7b95a6 405872 23334a",
        ["TTkCCkTT", "GTTTTTTG", "TGGGGGGG", "GTGGGGGV", "VGGGGGVV", "kVVVVVVk", "GTGGGGGV"],
    ],
};
const weapons = ["rifle", "spear", "axe", "handgun", "bat", "sword", "shotgun", "hammer", "knife"];

function colorsFor(keys, values) {
    return Object.fromEntries(values.split(" ").map((value, index) => [keys[index], value]));
}

class Sprite {
    constructor(view, wide = false) {
        this.width = wide ? 64 : TILE;
        this.offset = wide ? 16 : 0;
        this.flip = view.flip;
        this.pixels = Buffer.alloc(this.width ** 2 * 4);
    }

    dot(x, y, color) {
        if (!color) {
            return;
        }
        x = (this.flip ? 31 - x : x) + this.offset;
        y += this.offset;
        if (x < 0 || x >= this.width || y < 0 || y >= this.width) {
            throw new Error(`Pixel outside ${this.width}px sprite at ${x}, ${y}`);
        }
        const offset = (y * this.width + x) * 4;
        const rgb = parseInt(color.slice(0, 6), 16);
        this.pixels[offset] = rgb >> 16;
        this.pixels[offset + 1] = rgb >> 8;
        this.pixels[offset + 2] = rgb;
        this.pixels[offset + 3] = color.length === 8 ? parseInt(color.slice(6), 16) : 255;
    }

    stamp(x, y, rows, colors = palette) {
        rows.forEach((row, j) => [...row].forEach((letter, i) => this.dot(x + i, y + j, colors[letter])));
    }

    segment(a, b, radius, color) {
        const steps = Math.max(Math.abs(b[0] - a[0]), Math.abs(b[1] - a[1]), 1);
        for (let i = 0; i <= steps; i++) {
            const x = Math.round(a[0] + ((b[0] - a[0]) * i) / steps);
            const y = Math.round(a[1] + ((b[1] - a[1]) * i) / steps);
            for (let u = -radius; u <= radius; u++) {
                for (let v = -radius; v <= radius; v++) {
                    if (u * u + v * v <= radius * radius + 1) {
                        this.dot(x + u, y + v, color);
                    }
                }
            }
        }
    }
}

function viewFor(direction, pose) {
    const flip = ["sw", "w", "nw"].includes(direction);
    const side = direction === "e" || direction === "w";
    const diagonal = direction.length === 2;
    const north = direction.startsWith("n");
    const stride = pose === "stride";
    const crouch = pose === "crouch";
    const prone = pose === "prone";
    const attack = pose === "attack";
    const head = prone
        ? side
            ? [14, 12]
            : north
              ? [diagonal ? 14 : 10, 6]
              : [10, 15]
        : [diagonal ? 11 : 10, crouch ? 5 : stride && !side ? 1 : 0];
    if (side && attack) {
        head[0]++;
    }
    const hip = prone ? (side ? [12, 24] : north ? [13, 21] : [14, 17]) : [15, crouch ? 23 : 20];
    let feet;
    if (prone) {
        feet = side
            ? [
                  [4, 23],
                  [3, 28],
              ]
            : north
              ? [
                    [diagonal ? 4 : 8, 26],
                    [19, 27],
                ]
              : [
                    [diagonal ? 3 : 10, diagonal ? 16 : 10],
                    [diagonal ? 10 : 19, 10],
                ];
    } else if (stride || attack) {
        feet = side
            ? [
                  [7, 28],
                  [21, 28],
              ]
            : [
                  [9, north ? 27 : 28],
                  [21, north ? 28 : 26],
              ];
    } else {
        feet = [
            [crouch ? 8 : 11, 28],
            [crouch ? 22 : 18, 28],
        ];
    }
    const y = head[1];
    const shoulders = prone
        ? side
            ? [
                  [19, 22],
                  [21, 25],
              ]
            : [
                  [head[0], y + 8],
                  [head[0] + 10, y + 8],
              ]
        : [
              [11, y + 12],
              [20, y + 12],
          ];
    const down = crouch ? 4 : 0;
    let hands;
    if (prone) {
        hands = side
            ? [
                  [22, 25],
                  [26, 27],
              ]
            : north
              ? [
                    [13, y + 6],
                    [23, y + 5],
                ]
              : [
                    [13, 27],
                    [23, 27],
                ];
    } else if (side) {
        hands = [
            [attack ? 19 : 16, (attack ? 16 : 20) + down],
            [attack ? 24 : 21, (attack ? 16 : 19) + down],
        ];
    } else if (north) {
        hands = [
            [12, 17 + down],
            [attack ? 23 : 22, (attack ? 12 : 17) + down],
        ];
    } else {
        // The right hand appears to screen left when facing the viewer.
        hands = [
            [attack ? 14 : 13, 19 + down],
            [21, (attack ? 17 : 18) + down],
        ];
    }
    return { flip, side, diagonal, north, stride, crouch, prone, attack, head, hip, feet, shoulders, hands };
}

function base(view) {
    const sprite = new Sprite(view);
    const { feet, hip, crouch, prone, north, side } = view;
    const shadow = { x: "08172278" };
    if (prone) {
        sprite.stamp(
            1,
            28,
            [
                " xxxxxxxxxxxxxxxxxxxxxxxxxxx",
                "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx",
                "  xxxxxxxxxxxxxxxxxxxxxxxxxx",
            ],
            shadow,
        );
    } else {
        sprite.stamp(6, 29, ["xxxxxxxxxxxxxxxxxxxxx", "xxxxxxxxxxxxxxxxxxxxx", "   xxxxxxxxxxxxxxx"], shadow);
    }
    for (let i = 1; i >= 0; i--) {
        const [x, y] = feet[i];
        const start = [hip[0] + (i ? 3 : -3), hip[1]];
        const knee = [
            Math.round((start[0] + x) / 2) + (crouch ? (i ? 3 : -3) : 0),
            prone ? Math.round((start[1] + y) / 2) : y - 4,
        ];
        const end = [x, y];
        sprite.segment(start, knee, 2, palette.k);
        sprite.segment(knee, end, 2, palette.k);
        sprite.segment(start, knee, 1, palette.q);
        sprite.segment(knee, end, 1, palette.r);
        sprite.segment([start[0] - 1, start[1]], [knee[0] - 1, knee[1]], 0, palette.p);
        const boot =
            !north && side
                ? ["  kuuvk", " kvvvvk", "kuuuuvk", "kkkkkkk"]
                : [" kuuvk ", "kvvvvk", north ? "kvuvvk" : "kuuuuk", "kkkkkk"];
        sprite.stamp(x - 3, y, boot);
    }
    return sprite;
}

const sideTorso = [
    "   kkkkkkk",
    "  kABkkkBk",
    " kABBCkzCBk",
    " kBBCCBBCBk",
    " kBBBCBBCBk",
    " kCCBCBFCBk",
    "  kFCBCCCFFk",
    "  kCBCCBkCCk",
    "  kBBCCBkBCk",
    "  kCCFFFCFFk",
    "  kvvvvzzvvk",
    "  krrqrrrkk",
];
const frontTorso = [
    "  kkkkkkkkkk",
    " kABAkddkAABk",
    "kAABBkzzkBBBCk",
    "kABBBCBBCCBBCk",
    "kABBBCBBCBBBCk",
    "kCBBBCzBCBBBCk",
    " kBBBCBBCBBCk",
    " kBBBCzBCBBCk",
    " kBBCBBCCBBCk",
    " kvvvvvzzvvvk",
    " kBBBBCCBBBCk",
    "  kCCCCCCCCk",
];
const sideCoats = {
    idle: [
        8,
        19,
        [
            "    kvvvvzzvvk",
            "   kABCFCkBBCk",
            "   kABCFCkBBCk",
            "  kABBCFk kBCk",
            "  kABCCFk kCCk",
            " kABCCFk  kCFk",
            " kBCCFk    kk",
            "kBCFFk",
            " kkkk",
        ],
    ],
    stride: [
        4,
        19,
        [
            "        kvvvvzzvvk",
            "      kkABBFFkBBCk",
            "    kkABBCCFk kBCk",
            "  kkABBCCFFk  kCCk",
            " kABBCCFFkk    kCFk",
            "kABCCFFkk      kkk",
            "kCCFFkk",
            " kkkk",
        ],
    ],
    crouch: [
        5,
        23,
        [
            "       kvvvvzzvvk",
            "      kABCCFk",
            "    kkABCCFk",
            "  kkABCCFFk",
            " kABCCFFkk",
            "kBCCFFkk",
            " kkkkk",
        ],
    ],
};

function clothing(view, name) {
    const [tones, chest] = garments[name];
    const color = { ...palette, ...colorsFor("ABCF", tones) };
    const sprite = new Sprite(view);
    const { side, north, prone, diagonal, stride, crouch, shoulders, hands, hip } = view;
    const top = shoulders[0][1] - 3;
    const long = ["lab", "rain", "coat"].includes(name);
    function sleeve(index) {
        const start = shoulders[index];
        const end = hands[index];
        const elbow = [
            index ? Math.max(start[0], end[0]) + 1 : Math.min(start[0], end[0]) - 1,
            Math.min(28, Math.max(end[1], start[1]) + (prone ? 1 : 2)),
        ];
        for (const [radius, tone] of [
            [2, "k"],
            [1, index ? "C" : "B"],
        ]) {
            sprite.segment(start, elbow, radius, color[tone]);
            sprite.segment(elbow, end, radius, color[tone]);
        }
        sprite.segment([start[0] - 1, start[1]], [elbow[0] - 1, elbow[1]], 0, color[index ? "B" : "A"]);
        if (name === "steel") {
            sprite.stamp(
                start[0] - 3,
                start[1] - 1,
                ["  kkkk", " kTTTGk", "kTGGGGk", "kGGGGVk", " kVVVk"],
                color,
            );
        }
        if (name === "firefighter") {
            sprite.stamp(elbow[0] - 1, elbow[1] - 1, ["YYY", "www"], color);
        }
    }
    sleeve(1);
    if (long && !prone) {
        const [x, y, rows] = sideCoats[crouch ? "crouch" : stride ? "stride" : "idle"];
        sprite.stamp(x + (diagonal ? 1 : 0), y, rows, color);
    }
    if (prone) {
        sprite.stamp(
            hip[0] - 6,
            Math.min(top + (side ? 3 : 4), hip[1] - 3),
            [
                "  kkkkkkkkkkk",
                " kAAABBBBBBBk",
                "kABBBBBCBCCBCk",
                "kABBBCBCCCBBCk",
                "kBBBCCBCBCCFCk",
                " kCCCCBCFFFFk",
                "  kkkkkkkkkk",
            ],
            color,
        );
    } else {
        let x = side ? 10 : diagonal ? 10 : 9;
        sprite.stamp(x, top, side ? sideTorso : frontTorso, color);
        if (chest && !north) {
            sprite.stamp(side ? 13 : 12, top + 3, chest, color);
        }
        if (name === "rain") {
            sprite.stamp(
                8,
                top - 1,
                ["   kAAAB", "  kABBBC", " kABBCCC", "kABBBCCF", " kBCCFFk", "  kkkk"],
                color,
            );
        }
    }
    if (name === "firefighter" && !prone) {
        for (const [x, y] of view.feet) {
            sprite.stamp(x - 2, y - 3, ["YYYY", "wwww"], color);
        }
    }
    sleeve(0);
    return sprite;
}

const faceEast = [
    "    kkkkkkk",
    "   klllllllk",
    "  kllllllllk",
    " kllmlllllmk",
    " klmmlllmmlk",
    " klmdmbbllbbk",
    " kmmlweklwek",
    " klmdmkkllkkk",
    "  kdmlmlmlmlk",
    "   kdmmmlmmk",
    "    kdmmbbmk",
    "     kdmllk",
    "      kkkk",
];
const faceSouth = [
    "   kkkkkk",
    "  kllllllk",
    " kllllllllk",
    " klmllllmlk",
    " kmbbmmbbmk",
    "kmlweklwekmk",
    "kdmkkllkkmdk",
    " kdmmlldmdk",
    "  kmlbbmlk",
    "  kdmllmdk",
    "   kddddk",
    "    kkkk",
];
const faceNorth = [
    "   kkkkkk",
    "  kllllllk",
    " kllllllllk",
    " klmllllmlk",
    " klmllllmlk",
    " kmlllllmmk",
    "kmlllllmmmkm",
    "kdmmmlmmmdk",
    " kkmmmmmmkk",
    "  kkdmmddk",
    "    kddkk",
];
const faceThreeQuarter = [
    "mmmbbmmbbk",
    "mlmweklwek",
    "mdmlkmlkkk",
    "ddmlllmllk",
    " kdmmlbbmk",
    "  kdmmmlk",
    "   kkkkk",
];

function head(view) {
    const sprite = new Sprite(view);
    const ink = { ...palette, ...colorsFor("lmd", paletteMarkers), e: eyes.brown };
    const [x, y] = view.head;
    sprite.stamp(x, y, view.side ? faceEast : view.north ? faceNorth : faceSouth, ink);
    if (!view.side && view.diagonal && !view.north) {
        sprite.stamp(x + 1, y + 4, faceThreeQuarter, ink);
    }
    if (view.north && view.diagonal) {
        sprite.stamp(x + 9, y + 4, ["lmk", "mmk", "mek", "mlk", "mdk", "kk"], ink);
    }
    for (const [u, v] of view.hands) {
        sprite.stamp(u - 1, v - 1, ["klmk", "kmdk", " kk"], ink);
    }
    return sprite;
}

function irises(view) {
    const sprite = new Sprite(view);
    const [x, y] = view.head;
    const positions = view.side
        ? [
              [7, 6],
              [11, 6],
          ]
        : view.north
          ? view.diagonal
              ? [[10, 6]]
              : []
          : view.diagonal
            ? [
                  [5, 5],
                  [9, 5],
              ]
            : [
                  [4, 5],
                  [8, 5],
              ];
    for (const [u, v] of positions) {
        sprite.dot(x + u, y + v, "ff0001");
    }
    return sprite;
}

const hairPatterns = {
    short: ["    kkkkkkk", "   khhhhjjjk", "  khhjjjjjjsk", " khjjsssssjjk", " kjjs     jsk", " kjs       k"],
    parted: [
        "   kkkkkkkk",
        "  khhhhhhjjk",
        " khhjjjshjjjk",
        " khjjsk kjjsk",
        " kjsk     ksk",
        "  kk       k",
    ],
    afro: [
        "    kkk  kkk",
        "  kkhhhkkhhjk",
        " khhjjhhjjjjsk",
        " kjjjjjjjjjssk",
        "kjsjssksjsskssk",
        " kjsk      ksk",
        "  k         k",
    ],
    mohawk: ["      kk", "     khhk", "    khhjk", "   khjjsk", "   ksjsk", "   kksk"],
};
const ponytail = ["    kkkk", "   khhjsk", "  khjjsk", "  kjjsk", " khjsk", "kjjsk", "kjsk", " k"];

function hair(view, style) {
    const sprite = new Sprite(view);
    const [x, y] = view.head;
    const ink = { ...palette, ...colorsFor("hjs", paletteMarkers) };
    if (view.north) {
        sprite.stamp(
            x,
            y,
            [
                "   kkkkkk",
                "  khhhhjjk",
                " khhjjjjjsk",
                " khjjjjjjsk",
                " kjjjjssjsk",
                " kjjssssssk",
                "k jsssssss k",
                "k sjjssjjs k",
                " kksssssskk",
            ],
            ink,
        );
        if (style === "afro" || style === "mohawk") {
            sprite.stamp(x - 1, y, hairPatterns[style], ink);
        }
    } else {
        if (style === "long") {
            sprite.stamp(
                x - 2,
                y + 4,
                [
                    "  khjjk   kjjsk",
                    " khjjjk   kjjsk",
                    " kkjjsk   kjjsk",
                    "khjjssk   kjjsk",
                    "kssjssk   kjjsk",
                    "kkkkkkk   kkkkk",
                ],
                ink,
            );
        }
        sprite.stamp(x - (style === "afro" ? 1 : 0), y, hairPatterns[style] ?? hairPatterns.short, ink);
    }
    if (style === "ponytail" || (view.north && style === "long")) {
        sprite.stamp(
            x + (view.north ? 0 : -3),
            y + (view.north ? 5 : 3),
            view.north ? ["    kkk", "   khjjk", "   kzzzk", "   khjjk", ...ponytail.slice(3)] : ponytail,
            ink,
        );
    }
    return sprite;
}

function beard(view, style) {
    const sprite = new Sprite(view);
    if (!view.north) {
        const [x, y] = view.head;
        const ink = { ...palette, ...colorsFor("hjs", paletteMarkers) };
        const patterns = {
            full: [" kjs", "  kjshjjsk", "  kjs  ssk", "   kjhjssk", "    ksssk", "     kkk"],
            mustache: ["   jhjhj ", "  kjs sjk"],
            goatee: ["    jsj", "   kjsjk", "    kkk"],
        };
        sprite.stamp(x + (view.side ? 2 : 0), y + (style === "full" ? 8 : 9), patterns[style], ink);
    }
    return sprite;
}

const headgearPalette = {
    ...palette,
    O: "ffbd52",
    D: "bd562b",
    R: "ed7245",
    P: "9e3840",
    Y: "ffdb76",
    Z: "9c6b32",
    L: "bdd692",
    M: "718c5c",
    X: "384e45",
    I: "bdd6db",
    U: "698598",
    N: "36475e",
    b: "193040",
    c: "72ccd7",
    t: "e0fffa",
    V: "72537c",
    F: "bf86a4",
    G: "463253",
};
const headgearPatterns = {
    cap: [
        0,
        0,
        [
            "   kkkkkkk",
            "  kORRRRRRk",
            " kRRRRPPRRRk",
            " kPPPPPPPPkkkkkk",
            " kkkkkkkOOOOORRRk",
            "         kkkkkkk",
        ],
    ],
    glasses: [3, 5, [" kkkkkkkkkkkk", "  NUUUkkUUUUk", "  kcwNkktcNkk", "   kkk  kkk"]],
    sunglasses: [2, 5, ["  kkkkkkkkkk", " kNbbbkNbbbk", "  kbbbbbbbk", "   kkk kkk"]],
    hard_hat: [
        0,
        0,
        [
            "    kkkkkkk",
            "  kkYYYOYOOkk",
            " kYYOYOOYOOOOk",
            " kOOOOOOOZOOOk",
            "kZYYYYYYYYYYYYkkk",
            " kZZZZZZZZZZZZZk",
            "  kkk",
        ],
    ],
    gas_mask: [
        1,
        4,
        [
            " kkk  kkkkkkk",
            "  NUkktcckctck",
            "  kNNkNcckNcck",
            "    kUkNNUNNk",
            "   kIUNUUUUk",
            "   kUkkNUkNNk",
            "   kNNkUUkGUk",
            "    kkkNNkkk",
            "       kk",
        ],
    ],
    knit: [
        0,
        0,
        ["   kkkkkkkk", "  kFFFVVVVVk", " kFVFVVGVGVVk", "kFFFFFVVVVVVVk", "kVVVVVVVGGGGGk", " kkkkkkkkkkkk"],
    ],
    helmet: [
        0,
        0,
        [
            "    kkkkkkk",
            "  kkIRRRRRRkk",
            " kIRRRPPPPPRRk",
            "kIRRPPNNNNNNNNk",
            "kRRPNNttcccccbk",
            "kRPNItcccbbbbbk",
            "kPPNUccbbbbbbbk",
            "kPPUNbbbbbbbbNk",
            "kPRRNNNNNNNNNk",
            " kPRRRRRPPNNNk",
            " kPPRRRRPPPPPk",
            "  kPPPPPNNRRk",
            "   kkkkkkkkk",
        ],
    ],
    combat: [
        0,
        0,
        [
            "  kkkkkkkkk",
            " kLLLMMMMMMkk",
            "kLLMMMMMMMMMXk",
            "kMMMMMXXXXXXXk",
            "kXXLXXXkNNNNNNk",
            "kXXXMkkItcccccNk",
            " kXXMkNcccbbccNk",
            "  kXkkkNNNNNNNk",
            "    Nk",
            "     Nk",
            "      Nk",
            "       k",
        ],
    ],
    bandana: [1, 8, [" kkkkkkkkk", " kPPPRRRRPk", " kRRPPPPPPPk", " kPRRPPPPPk", " kPPkRRPPk", "  k  kkkk"]],
    mask: [2, 7, ["  kkkkkkk", " kIIUIUIk", " kUIUIUIk", "  kUUUUk", "   kkkk"]],
};
const rearHeadgear = {
    cap: ["   kkkkkkk", "  kORRRRRRk", " kRRRRPPRRRk", "kPPPPPPPPPPPk", " kPPPPPkkPPk", "  kkkkk  kk"],
    helmet: [
        "   kkkkkkk",
        "  kIRRRRRRk",
        " kIRRPPPPPRk",
        "kIRRPPPPPPPRk",
        "kRRRPPPPPRRRk",
        "kRRPPPPPPPRRk",
        "kPPPPPPPPPPPk",
        "kPPNNNNNNNPPk",
        " kPPPPPPPPPk",
        "  kPPPPPPRk",
        "    kkkkk",
    ],
    combat: [
        "  kkkkkkkkk",
        " kLLLMMMMMMk",
        "kLLMMMMMMMMMk",
        "kMMMMMXXXXXXk",
        "kXXLXXXXXXXXk",
        "kXXXMMMMMXXXk",
        " kXXXXXXXXXk",
        "  kkkkkkkkk",
    ],
};

function headgear(view, name) {
    const sprite = new Sprite(view);
    const [x, y] = view.head;
    let [u, v, rows] = headgearPatterns[name];
    if (view.north) {
        if (rearHeadgear[name]) {
            rows = rearHeadgear[name];
        } else if (["bandana", "mask", "gas_mask", "glasses", "sunglasses"].includes(name)) {
            rows = view.diagonal ? [" kkkkk", " kNUUk", "  kkk"] : [" kkkkkkkkk", "  kkkkkkk"];
            u = view.diagonal ? 6 : 1;
            v = 6;
        }
    }
    if (!view.side && !view.north) {
        // Front-facing eyes sit one row higher than the side-view eyes.
        if (["knit", "cap", "hard_hat"].includes(name)) {
            rows = [rows[0], ...rows.slice(2)];
        } else if (["glasses", "sunglasses"].includes(name)) {
            v -= 2;
            u = view.diagonal ? 1 : 0;
        }
    }
    sprite.stamp(x + u - (view.side ? 0 : 1), y + v, rows, headgearPalette);
    return sprite;
}

const dayPack = [
    "  kkkkk",
    " kAAABBk",
    "kABBBBCk",
    "kBBuBBCk",
    "kCCzCCFk",
    "kCBvBCFk",
    "kABBBBCk",
    "kBBCCCFk",
    "kCCFFFk",
    " kkkkk",
];
const largePack = [
    "  kkkkkkkk",
    " kTTGGTTGGk",
    "kGkkGGkkGGk",
    "kABBBBBBBFk",
    "kAAuBBBuBCk",
    "kBBzCCCzCCk",
    "kCCvCCCvCFk",
    "kCBBBBBBCFk",
    "kCABBBBBCFk",
    "kCBCCCCCFFk",
    "kABBBBBBCFk",
    "kBBCzuBBCFk",
    "kBCCvuCCCFk",
    "kCCCCCCFFTk",
    " kFFFFFFkTk",
    "  kkkkkkkk",
];
const pronePack = [
    "  kkkkkkkkkk",
    " kTGTTTTGGTTk",
    "kABBBuBBuBBBCk",
    "kBBCCzCCzCCCFk",
    "kCABBBBBBCBCFk",
    "kCCCFFCCCFFFk",
    " kCCCCCCCCCFk",
    "  kkkkkkkkkk",
];
const packPalette = { ...palette, A: "b6c486", B: "798954", C: "465f41", F: "253a33", T: "a0b5b6" };

function pack(view, size) {
    const sprite = new Sprite(view);
    const large = size === "large";
    const { north, side, diagonal, prone, head } = view;
    if (prone) {
        sprite.stamp(
            side ? 4 : north ? 8 : 7,
            side ? 15 : north ? 15 : 11,
            large
                ? pronePack
                : [
                      "  kkkkkkk",
                      " kAAABBBCk",
                      "kABBBBvBCk",
                      "kBBCCCzCCk",
                      "kCCCCFvCFk",
                      " kFFFFFFk",
                      "  kkkkkk",
                  ],
            packPalette,
        );
    } else {
        const y = head[1] + (large ? 7 : 10);
        if (north) {
            const x = diagonal ? 6 : 10;
            sprite.stamp(x, y, large ? largePack : dayPack, packPalette);
        } else {
            // Limit the pack's near edge to the back and leave the garment visible.
            if (side || diagonal) {
                const rows = (large ? largePack : dayPack).map((row) => row.slice(0, large ? 8 : 6));
                const trimmed = rows.map((row) => (row.endsWith("k") ? row : row + "k"));
                sprite.stamp(large ? 3 : 5, y, trimmed, packPalette);
            }
            sprite.stamp(side || diagonal ? 11 : 10, head[1] + 10, [
                " kk",
                " kuz",
                " kvuk",
                "  kvk",
                "  kvk",
                "  kvk",
                "  kvk",
                " kzk",
                " kvk",
            ]);
            if (!side && !diagonal) {
                sprite.stamp(20, head[1] + 10, ["kk", "uvk", "kvk", "kvk", "kvk", "kvk", "kzk", "kvk"]);
            }
        }
    }
    return sprite;
}

function grip(view) {
    return view.hands[view.north ? 1 : 0];
}

function weapon(view, name, extended) {
    const sprite = new Sprite(view, extended);
    const small = name === "handgun" || name === "knife";
    const firearm = ["handgun", "rifle", "shotgun"].includes(name);
    const [gripX, gripY] = grip(view);
    let a, b;
    if (extended) {
        const slant = view.diagonal ? (view.north ? -1 : 1) : 0;
        if (view.side || view.diagonal) {
            a = [gripX - (small ? 1 : 7), gripY - 2 * slant];
            b = [
                Math.min(43, gripX + (small ? 10 : name === "spear" ? 29 : 23)),
                slant
                    ? Math.max(-11, Math.min(41, gripY + slant * (small ? 9 : 23)))
                    : gripY - (firearm ? 1 : 3),
            ];
        } else {
            const sign = view.north ? -1 : 1;
            a = [gripX - 1, gripY - sign * (small ? 1 : 5)];
            b = [gripX + 3, Math.max(-11, Math.min(41, gripY + sign * (small ? 8 : 23)))];
        }
    } else if (view.prone) {
        a = small ? [gripX - 2, gripY] : [Math.max(3, gripX - 14), view.side || !view.north ? 26 : 24];
        b = view.north ? [28, small ? 11 : 6] : view.side ? [29, small ? 24 : 22] : [27, small ? 23 : 29];
    } else if (firearm) {
        a = small ? [gripX - 1, gripY - 1] : [Math.max(5, gripX - 12), gripY - 4];
        b = [Math.min(small ? 25 : 29, gripX + 12), Math.min(27, gripY + (view.north ? -8 : 1))];
    } else if (name === "knife") {
        a = [gripX - 2, gripY + 3];
        b = [gripX + 5, gripY - 5];
    } else {
        a = [Math.max(3, gripX - 12), Math.min(28, gripY + 5)];
        b = [Math.min(28, gripX + 12), Math.max(6, gripY - 11)];
    }
    const [x, y] = a;
    const [u, v] = b;
    const length = Math.hypot(u - x, v - y);
    try {
        drawTool(
            { x, y, u, v, len: length, name },
            (px, py, color) => {
                // Foreshortened weapons stay within their own tile, including the outline.
                if (extended || (px >= 0 && px < TILE && py >= 0 && py < TILE)) {
                    sprite.dot(px, py, color);
                }
            },
            palette,
        );
    } catch (error) {
        throw new Error(`Drawing ${name} from ${a} to ${b}`, { cause: error });
    }
    return sprite;
}
function drawTool({ x, y, u, v, len, name }, dot, colors) {
    const co = (u - x) / len,
        si = (v - y) / len;
    const pigment = {
        ...colors,
        L: "e7f3e6",
        M: "83afbb",
        N: "48697d",
        a: "d59450",
        o: "854830",
        c: "ef5c39",
        i: "273847",
    };
    let L = Math.round(len),
        bar = Array.from({ length: 11 }, () => Array(L + 1).fill(" "));
    function mark(t, w, str) {
        for (let [i, p] of [...str].entries())
            if (t + i >= 0 && t + i <= L && p !== " ") bar[w + 5][t + i] = p;
    }
    if (name === "knife") {
        mark(0, 0, "ooo");
        mark(2, -1, "NN");
        mark(3, 0, "L".repeat(Math.max(0, L - 2)));
        mark(4, 1, "M".repeat(Math.max(0, L - 4)));
    } else if (name === "handgun") {
        mark(0, -2, "NTTTTTTTTTM");
        mark(0, -1, "GGGGGGGGGGV");
        mark(0, 0, "VNNNN");
        mark(0, 1, "oo");
        mark(0, 2, "oo");
        mark(1, -3, "G");
        mark(9, -3, "G");
    } else if (name === "bat") {
        mark(0, 0, "a".repeat(L + 1));
        mark(0, 1, "o".repeat(L));
        mark(0, 0, "MM");
        mark(2, 0, "bbb");
        mark(9, -1, "W".repeat(Math.max(0, L - 9)));
        mark(10, 1, "u".repeat(Math.max(0, L - 10)));
        mark(L - 7, -1, "zzzzzzz");
    } else if (name === "sword") {
        mark(0, 0, "zoooo");
        for (let w = -3; w <= 3; w++) mark(5, w, "zW");
        mark(7, -1, "L".repeat(Math.max(0, L - 7)));
        mark(7, 0, "M".repeat(Math.max(0, L - 6)));
        mark(7, 1, "N".repeat(Math.max(0, L - 9)));
    } else if (name === "shotgun") {
        mark(0, 0, "aaaaaa");
        mark(0, 1, "oooo");
        mark(0, 2, "oo");
        mark(5, 0, "MMMMM");
        mark(5, 1, "NNNNN");
        mark(8, -1, "G".repeat(Math.max(0, L - 7)));
        mark(10, 0, "V".repeat(Math.max(0, L - 10)));
        mark(10, 1, "WWWWWW");
        mark(10, 2, "oooooo");
        mark(L - 1, -2, "G");
    } else if (name === "hammer") {
        mark(0, 0, "a".repeat(Math.max(0, L - 2)));
        mark(0, 1, "o".repeat(Math.max(0, L - 2)));
        for (let w = -4; w <= 4; w++) mark(L - 5, w, Math.abs(w) === 4 ? "TTTTTT" : "TGGVVN");
        mark(L - 4, 0, "MuuVN");
    } else if (name === "rifle") {
        mark(0, -1, "W".repeat(6));
        mark(0, 0, "u".repeat(7));
        mark(0, 1, "ooo");
        mark(0, 2, "o");
        mark(4, -1, "M".repeat(Math.max(0, L - 9)));
        mark(4, 0, "N".repeat(Math.max(0, L - 3)));
        mark(L - 5, 0, "TTTTMM");
        mark(L - 2, -1, "N");
        mark(6, -2, "iNMMNi");
        mark(6, -3, "GTTTG");
        mark(6, 1, "i iNNN");
        mark(6, 2, "o   NN");
        mark(9, 3, " NN");
        mark(12, 0, "WWWW");
        mark(12, 1, "ooo");
    } else {
        mark(0, 0, "a".repeat(Math.max(0, L - 4)));
        mark(0, 1, "o".repeat(Math.max(0, L - 5)));
        mark(0, 0, "MM");
        for (let d of [L - 9, L - 8, L - 7]) {
            mark(d, 0, "c");
            mark(d, 1, "b");
        }
        mark(L - 6, 0, name === "axe" ? "NMM" : "MLLLLLM");
        mark(L - 6, 1, name === "axe" ? "NNM" : "NNMMM");
        mark(L - 5, -1, name === "axe" ? "NM" : "MTTT");
        if (name === "axe") {
            mark(L - 7, -2, "NM");
            mark(L - 7, -3, "M");
            mark(L - 6, 0, "NMM");
            mark(L - 5, -1, "NN");
            mark(L - 7, 1, "NMMMT");
            mark(L - 8, 2, "NMMMTL");
            mark(L - 8, 3, "MNMMTL");
            mark(L - 9, 4, "MMMTL");
            mark(L - 10, 5, "MTL");
        }
    }
    let pixels = [];
    for (let j = Math.min(y, v) - 7; j <= Math.max(y, v) + 7; j++)
        for (let i = Math.min(x, u) - 7; i <= Math.max(x, u) + 7; i++) {
            let t = Math.round((i - x) * co + (j - y) * si),
                w = Math.round((j - y) * co - (i - x) * si);
            let z = bar[w + 5]?.[t];
            if (z && z !== " ") pixels.push([i, j, z]);
        }
    for (let [i, j] of pixels)
        for (let [p, q] of [
            [-1, 0],
            [1, 0],
            [0, -1],
            [0, 1],
        ])
            dot(i + p, j + q, colors.k);
    for (let [i, j, z] of pixels) dot(i, j, pigment[z]);
}

function playerMarker() {
    const sprite = new Sprite({ flip: false });
    const colors = { k: "081922", g: "ffcf78", a: "f79c51" };
    sprite.stamp(2, 26, ["kkk", "kgk", "kgk", "kgkkkkk", "kaaaaak", "kkkkkkk"], colors);
    sprite.stamp(23, 26, ["    kkk", "    kgk", "    kgk", "kkkkkgk", "kaaaaak", "kkkkkkk"], colors);
    return sprite;
}

function crc32(bytes) {
    let crc = 0xffffffff;
    for (const byte of bytes) {
        crc ^= byte;
        for (let bit = 0; bit < 8; bit++) {
            crc = (crc >>> 1) ^ (crc & 1 ? 0xedb88320 : 0);
        }
    }
    return (crc ^ 0xffffffff) >>> 0;
}

function chunk(type, payload) {
    const data = Buffer.concat([Buffer.from(type, "ascii"), payload]);
    const header = Buffer.alloc(4);
    const checksum = Buffer.alloc(4);
    header.writeUInt32BE(payload.length);
    checksum.writeUInt32BE(crc32(data));
    return Buffer.concat([header, data, checksum]);
}

function writeAtlas(filename, sprites) {
    const size = sprites[0].width;
    const columns = Math.min(1024 / size, sprites.length);
    const width = columns * size;
    const height = Math.ceil(sprites.length / columns) * size;
    const stride = width * 4 + 1; // PNG's leading filter byte for each row.
    const rows = Buffer.alloc(stride * height);
    sprites.forEach(({ pixels }, index) => {
        const x = (index % columns) * size * 4 + 1;
        const y = Math.floor(index / columns) * size;
        for (let row = 0; row < size; row++) {
            pixels.copy(rows, (y + row) * stride + x, row * size * 4, (row + 1) * size * 4);
        }
    });
    const header = Buffer.alloc(13);
    header.writeUInt32BE(width, 0);
    header.writeUInt32BE(height, 4);
    header[8] = 8; // 8 bits per channel.
    header[9] = 6; // RGBA.
    fs.writeFileSync(
        filename,
        Buffer.concat([
            Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
            chunk("IHDR", header),
            chunk("IDAT", zlib.deflateSync(rows, { level: 9 })),
            chunk("IEND", Buffer.alloc(0)),
        ]),
    );
}

// Move a weapon's visible pixels to the frame origin. Its pose still chooses
// the original shape and clipping, while the pivot restores the original placement.
function weaponPivot(sprite, view) {
    const { width, pixels } = sprite;
    let left = width;
    let top = width;
    for (let y = 0; y < width; y++) {
        for (let x = 0; x < width; x++) {
            if (pixels[(y * width + x) * 4 + 3]) {
                left = Math.min(left, x);
                top = Math.min(top, y);
            }
        }
    }
    if (left === width) {
        throw new Error("Empty weapon frame");
    }
    const trimmed = Buffer.alloc(pixels.length);
    for (let y = top; y < width; y++) {
        pixels.copy(trimmed, (y - top) * width * 4, (y * width + left) * 4, (y + 1) * width * 4);
    }
    sprite.pixels = trimmed;
    const [x, y] = grip(view);
    const screenX = view.flip ? TILE - 1 - x : x;
    return [screenX - (left - sprite.offset), y - (top - sprite.offset)];
}

function paletteTable(colors) {
    return Object.fromEntries(
        Object.entries(colors).map(([name, value]) => [name, value.split(" ").map((hex) => parseInt(hex, 16))]),
    );
}

function generate(directory) {
    const frames = {};
    const grips = {};
    const atlases = [
        { file: "paper_actors.png", sprites: [], indexes: new Map() },
        { file: "paper_attacks.png", sprites: [], indexes: new Map() },
    ];
    function add(id, sprite, pivot = []) {
        if (!sprite.pixels.some((value) => value !== 0)) {
            return;
        }
        const sheet = sprite.offset ? 1 : 0;
        const { indexes, sprites } = atlases[sheet];
        const key = sprite.pixels.toString("base64");
        if (!indexes.has(key)) {
            indexes.set(key, sprites.length);
            sprites.push(sprite);
        }
        frames[id] = [sheet, indexes.get(key), ...pivot];
    }
    add("paper_player_marker", playerMarker());
    for (const direction of directions) {
        for (const pose of poses) {
            const view = viewFor(direction, pose);
            const suffix = `${direction}_${pose}`;
            const part = (layer, sprite) => add(`paper_${layer}_${suffix}`, sprite);
            try {
                part("base_default", base(view));
                for (const name of Object.keys(garments)) {
                    part(`clothes_${name}`, clothing(view, name));
                }
                part("head", head(view));
                part("eyes", irises(view));
                for (const style of ["short", "parted", "ponytail", "afro", "long", "mohawk"]) {
                    part(`hair_${style}`, hair(view, style));
                }
                for (const style of ["full", "mustache", "goatee"]) {
                    part(`beard_${style}`, beard(view, style));
                }
                for (const name of Object.keys(headgearPatterns)) {
                    part(`headgear_${name}`, headgear(view, name));
                }
                for (const size of ["day", "large"]) {
                    part(`pack_${size}`, pack(view, size));
                }
                const [x, y] = grip(view);
                const attachment = [view.flip ? TILE - 1 - x : x, y];
                grips[suffix] = attachment;
                if (view.crouch || view.prone) {
                    grips[`${suffix}_attack`] = attachment;
                }
                for (const weaponName of weapons) {
                    const id = `paper_weapon_${weaponName}_${suffix}`;
                    const held = weapon(view, weaponName, view.attack);
                    add(id, held, weaponPivot(held, view));
                    if (view.crouch || view.prone) {
                        const extended = weapon(view, weaponName, true);
                        add(`${id}_attack`, extended, weaponPivot(extended, view));
                    }
                }
            } catch (error) {
                throw new Error(`Generating ${direction} ${pose}`, { cause: error });
            }
        }
    }
    fs.mkdirSync(directory, { recursive: true });
    const sheets = atlases.map(({ file, sprites }) => {
        writeAtlas(path.join(directory, file), sprites);
        return { file, size: sprites[0].width };
    });
    const palettes = { skin: paletteTable(skins), hair: paletteTable(hairs), eyes: paletteTable(eyes) };
    fs.writeFileSync(path.join(directory, "manifest.json"), JSON.stringify({ sheets, palettes, frames, grips }));
    console.log(
        `Packed ${Object.keys(frames).length} layers from ${atlases.reduce((n, atlas) => n + atlas.sprites.length, 0)} distinct sprites.`,
    );
}

generate(process.argv[2] ?? "out/paper");
