// The previous Dusk family pilot, reused at original resolution.
// Opaque ink or transparent background on a native, integer grid.
const ink = "081922",
    deep = "122d3b",
    slate = "41677b",
    mist = "b6d0ca";
const moss = "b0c377",
    olive = "658468";
const red = "ff7960",
    copper = "ae553c",
    amber = "ef9b54",
    gold = "ffcf78";
const palette = {
    k: ink,
    d: deep,
    s: slate,
    t: "75b5be",
    u: "a6dfd9",
    c: "d6eae3",
    w: "fff1cc",
    b: mist,
    r: copper,
    a: amber,
    g: gold,
    x: red,
    p: olive,
    m: moss,
    l: "e0ecae",
    h: "334f4f",
    o: "755042",
    v: "253e50",
    j: "c47a50",
};
const ramps = [
    // Highlight, light, midtone, shade, deepest fold.
    ["b6d0ca", "75b5be", "41677b", "253e50", "122d3b"],
    ["f0d99e", "dda56f", "8a5847", "48363b", "27313a"],
    ["eee6cb", "c1c4ac", "788a81", "45565c", "283946"],
    ["cde3de", "859ead", "475b72", "2e3a50", "192b3b"],
    ["d8d4a3", "9eae7e", "5a7362", "334f4f", "1c353e"],
    ["ebb995", "ce846b", "8c4c46", "573840", "302b38"],
    ["cabcd1", "99899f", "655e76", "3d415a", "222d41"],
];
const blank = (width = 32, height = 32, fill = null) =>
    Array.from({ length: height }, () => Array(width).fill(fill));

function stamp(target, x, y, rows, colors) {
    rows.forEach((row, j) => {
        for (const [i, ch] of [...row].entries()) {
            if (ch === " ") continue;
            if (!colors[ch] || target[j + y]?.[i + x] === undefined) {
                throw Error("Unknown ink or coordinate outside sprite for " + ch);
            }
            target[j + y][i + x] = colors[ch];
        }
    });
}

// Base posture from the original Dusk study. Each character names a material role.
const pose = [
    "          kkkkk",
    "         kllmmhkk",
    "        klmmmppphk",
    "       klllmmpmhhk",
    "       klmkkkhhphk",
    "       kkxxkmphhkk",
    "       klpphmpkkktsk",
    "       kllkkhkrkstttk",
    "       klmmkkroktsstsk",
    "    kkkkookksdkttsssdk",
    "  kkllllmmbbttstssdsvdk",
    " klkmmmpkkstsssdssdvddk",
    " kpkpkpk  kkkkdtddvsddk",
    " k k  k     ksttdsstddk",
    "       kkkkktttdkttsvk",
    "     kklllmmbttsksdddk",
    "    kmpmpkkdsskkvddovdk",
    "    kpkkpkkkkvsvkkkddkk",
    "    k   k   ktssdvvdvvk",
    "          kkssvdvkkdvdk",
    "         ktsvdkkk  kdvdk",
    "         ksvvk     ksvvk",
    "        ksvvk       ksvvk",
    "       ksvvk         ksvvk",
    "       kvddk          kddk",
    "      khppk           kddk",
    "     khhkk           khhhk",
    "   kpphkk           khhhk",
    "  kkkkkk           kkkkkk",
];
// Keep the eye and ground line fixed across reach, limp and lunge.
const limp = [
    ...pose.slice(0, 9),
    "          kksdkttsssdk",
    "        kkbbttstssdsvdk",
    "      kllmtssssdssdvddk",
    "    klmmppkkkdtddvsddk",
    "  kkmmppkk  ksttdsstddk",
    "  lmpkkk    kttdkttsvk",
    " kpkpk     ksttsksdddk",
    " kp k     ktskkkvddovdk",
    "  k      kmppksvkkkddkk",
    "        kmpkktsvdvvdvvk",
    "        kpkkssvdvkkdvdk",
    "         ktsvdkkk kdvdk",
    "         ksvvk    ksvdk",
    "         ksvvk   ksvdk",
    "         ksvdk   ksvdk",
    "         kvddk    kddk",
    "        khppk     kddk",
    "       khhhk      khhk",
    "     kpphkk      khhhk",
    "    kkkkkk      kkkkkk",
];
const lunge = [
    ...pose.slice(0, 9),
    " kllllmkkkksdkttsssdk",
    "klkmppmmmmbbttstssdsvdk",
    "kmkkpkkkktstsssdssdvddk",
    "k  k     kkkkdtddvsdddk",
    "            ksttdsstddk",
    "            kttdkttsvk",
    "           ksttsksdddk",
    "          ktskkkvddovdk",
    "        kttskvsvkkkddkk",
    "      kllmpkktsvdvvdvvk",
    "     kmppkksssvdvkkdvdk",
    "     kpk ktsvdkkk  kdvdk",
    "     k  ksvvvk      ksvvk",
    "       ksvvkk        ksvvk",
    "       ksvk           ksvdk",
    "       kvdk            kdddk",
    "       khpk             kddk",
    "      khhhk            khhhk",
    "    kpphhk            khhhk",
    "   kkkkkkk           kkkkkk",
];
const poses = [pose, limp, lunge];
const heads = {
    bare: [],
    hair: [
        [8, 0, ["   kkkkk", "  kjosookk", " kjookkkkkk", "koookk  kok", " kk     kok", "        kk"]],
    ],
    cap: [
        [
            4,
            0,
            [
                "       kkkkkk",
                "     ktttsvssk",
                "    ktsdssdvvk",
                "  kkkkkkkkkkkk",
                " kttttttsskkdk",
                "kkkkkk    kkk",
            ],
        ],
    ],
    long: [
        [
            8,
            0,
            [
                "  kkkkkkk",
                " kbhhhhdkk",
                "khhddhhddkk",
                "khkkkkhddhk",
                "     khddhdk",
                "       hdhdkk",
                "       hdhddk",
                "        dhdk",
                "         dk",
            ],
        ],
    ],
    knit: [
        [
            7,
            0,
            ["    kkkkkk", "  ktttsddkk", " ktssvsdddk", "kbbtttttsssk", "kssvvvvvdddk", "         kk"],
        ],
    ],
};
const clothes = {
    shirt: [],
    vest: [
        [13, 9, ["    gb", "     gs", "     ak", "      ak", "      gg", "       a"]],
        [19, 18, ["gggg", "  ak"]],
    ],
    coat: [
        [18, 10, ["b", "tb", "stb", " stb"]],
        [11, 20, ["   tsvddddvkk", "  ssvvdkdvddk", "  svvdk kdvvk", "  dk       kk"]],
    ],
    suit: [
        [15, 10, ["  wb", "  brw", "   rr", "   r", "  rr", "  r"]],
        [14, 17, ["  b", " b   b"]],
    ],
    bib: [
        [15, 9, ["    sk", "   sdk", "   sk", "  sk", "  sk", " tsvvd", "svvvd", "vdkdd"]],
        [15, 18, [" bbvvv", " ssddk"]],
    ],
    short: [
        [10, 12, ["lmpm", "pphk"]],
        [11, 17, ["mpmk", "phk"]],
        [15, 8, ["  tbb", "  jjj", " oooo"]],
    ],
    hood: [
        [
            14,
            5,
            [
                "   kttk",
                "   ksttk",
                "  kdtsskk",
                "  kdsssvvk",
                "  kkdtsssdk",
                "tttssvddvvk",
                "ssddv   kdk",
                "       kk",
            ],
        ],
    ],
};
function zombie(head, outfit, index, gait) {
    const [b, t, s, v, d] = ramps[index];
    const colors = { ...palette, b, t, s, v, d };
    const result = blank();
    stamp(result, 0, 2, poses[gait], colors);
    for (const [x, y, pixels] of clothes[outfit]) stamp(result, x, y, pixels, colors);
    for (const [x, y, pixels] of heads[head]) stamp(result, x, y, pixels, colors);
    return result;
}
export const shadow = blank();
for (let x = 3; x <= 29; x++) {
    const radius = Math.round(1.9 * Math.sqrt(1 - ((x - 16) / 13) ** 2));
    for (let dy = -radius; dy <= radius; dy++) shadow[29 + dy][x] = ink + "80";
}

// One material with sixteen connection masks, derived from get_rotation_and_subtile.
// Join geometry changes. Lit edges and brick faces stay oriented to the same light.
const directions = [
    [0, 1],
    [1, 0],
    [-1, 0],
    [0, -1],
];
export const joins = {
    center: [15],
    corner: [3, 10, 12, 5],
    t_connection: [7, 11, 14, 13],
    edge: [9, 6],
    end_piece: [1, 2, 8, 4],
    unconnected: [0],
};

export const variants = [];
for (const [row, head] of Object.keys(heads).entries()) {
    for (const [column, clothesId] of Object.keys(clothes).entries()) {
        const variant = zombie(
            head,
            clothesId,
            (2 * row + column) % ramps.length,
            (row + column + Math.floor(column / 3)) % poses.length,
        );
        const name = "dusk_zombie_" + head + "_" + clothesId;
        variants.push({ name, variant, head, clothesId });
    }
}

export const font = {
    A: "01110 10001 10001 11111 10001 10001 10001",
    B: "11110 10001 10001 11110 10001 10001 11110",
    C: "01111 10000 10000 10000 10000 10000 01111",
    D: "11110 10001 10001 10001 10001 10001 11110",
    E: "11111 10000 10000 11110 10000 10000 11111",
    F: "11111 10000 10000 11110 10000 10000 10000",
    G: "01111 10000 10000 10111 10001 10001 01110",
    H: "10001 10001 10001 11111 10001 10001 10001",
    I: "11111 00100 00100 00100 00100 00100 11111",
    J: "00111 00010 00010 00010 00010 10010 01100",
    K: "10001 10010 10100 11000 10100 10010 10001",
    L: "10000 10000 10000 10000 10000 10000 11111",
    M: "10001 11011 10101 10101 10001 10001 10001",
    N: "10001 11001 10101 10101 10011 10001 10001",
    O: "01110 10001 10001 10001 10001 10001 01110",
    P: "11110 10001 10001 11110 10000 10000 10000",
    R: "11110 10001 10001 11110 10100 10010 10001",
    S: "01111 10000 10000 01110 00001 00001 11110",
    T: "11111 00100 00100 00100 00100 00100 00100",
    U: "10001 10001 10001 10001 10001 10001 01110",
    V: "10001 10001 10001 10001 10001 01010 00100",
    W: "10001 10001 10001 10101 10101 11011 10001",
    X: "10001 10001 01010 00100 01010 10001 10001",
    Y: "10001 10001 01010 00100 00100 00100 00100",
    Z: "11111 00001 00010 00100 01000 10000 11111",
    "/": "00001 00001 00010 00100 01000 10000 10000",
    1: "00100 01100 00100 00100 00100 00100 11111",
    3: "11110 00001 00001 01110 00001 00001 11110",
    5: "11111 10000 10000 11110 00001 00001 11110",
    6: "01110 10000 10000 11110 10001 10001 01110",
};
