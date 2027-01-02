{
    function watch(x, y) {
        tile(x - 5, y - 5, 11, 11, slate);
        panel(x - 4, y - 4, 9, 9, "#797d6a", bone, deep);
        dash(x - 2, y, 5, ink);
    }
    function wall(x, y, X, Y) {
        line(x - 2, y - 2, X - 2, Y - 2, ink, 5);
        line(x - 1, y - 1, X - 1, Y - 1, "#828878", 3);
        line(x - 1, y - 1, X - 1, Y - 1, "#b6bdaa");
        const count = Math.floor(Math.hypot(X - x, Y - y) / 7);
        for (let i = 1; i < count; i++)
            r(x + ((X - x) * i) / count - 1, y + ((Y - y) * i) / count - 1, 2, 2, deep);
    }
    function compound(x, y, w, h, gap) {
        const mid = x + w / 2;
        wall(x, y, x + w, y);
        wall(x, y, x, y + h);
        wall(x + w, y, x + w, y + h);
        wall(x, y + h, mid - gap, y + h);
        wall(mid + gap, y + h, x + w, y + h);
        for (const u of [x, x + w]) for (const v of [y, y + h]) watch(u, v);
        for (const u of [mid - gap, mid + gap]) r(u - 2, y + h - 3, 4, 7, deep);
    }
    function tent(x, y, color) {
        r(x + 1, y + 2, 16, 10, "#132c37a8");
        tile(x, y, 16, 10, color);
        r(x + 1, y + 6, 14, 3, "#17233164");
        dash(x + 2, y + 4, 12, chalk);
        for (let u of [x + 2, x + 12]) r(u, y + 1, 1, 8, deep);
        r(x + 6, y + 7, 4, 3, ink);
    }
    illustrate("overmap_special/Alcatraz Prison", () => {
        lot(0, 0, 224, 160, lake);
        poly("#708985", 33, 89, 50, 47, 73, 35, 153, 38, 183, 49, 189, 83, 176, 114, 105, 126, 56, 116);
        poly("#646951", 37, 87, 54, 49, 74, 38, 153, 41, 180, 52, 185, 83, 173, 112, 105, 123, 58, 113);
        r(146, 50, 45, 7, "#ae9772");
        r(188, 47, 3, 14, deep);
        r(126, 53, 30, 28, pave);
        r(58, 47, 41, 27, pave);
        hall(111, 47, 46, 13, "smoke", "e");
        hall(159, 49, 12, 21, "forest", "");
        compound(56, 68, 108, 42, 8);
        for (let x = 65; x <= 138; x += 23) {
            hall(x, 74, 20, 28, "stone");
            for (let y = 80; y < 99; y += 5) dash(x + 3, y, 14, deep);
        }
        r(67, 84, 86, 5, ink);
        dash(68, 85, 84, silver);
        dash(68, 86, 84, slate);
        for (let i = 0; i < 6; i++) dash(61, 50 + i * 2, 30, "#8b9589");
        r(105, 101, 10, 20, tar);
        hall(115, 103, 14, 9, "brick", "w");
    });
    illustrate("overmap_special/Bastion Fort", () => {
        lot(0, 0, 64, 64, "#455547");
        for (const [x, y] of [
            [4, 4],
            [60, 4],
            [60, 60],
            [4, 60],
        ]) {
            const dx = x === 4 ? 1 : -1,
                dy = y === 4 ? 1 : -1;
            poly(ink, x, y, x + 17 * dx, y + 3 * dy, x + 12 * dx, y + 12 * dy, x + 3 * dx, y + 17 * dy);
            poly("#91866e", x + 2 * dx, y + 2 * dy, x + 15 * dx, y + 4 * dy, x + 4 * dx, y + 15 * dy);
        }
        r(28, 36, 8, 28, "#9b865f");
        compound(12, 11, 40, 42, 5);
        for (const x of [16, 40]) gable(x, 16, 9, 30, "stone");
        gable(20, 13, 24, 9, "clay");
        for (const x of [23, 35]) watch(x + 3, 51);
        return {
            signs: [
                {
                    x: 32,
                    y: 32,
                    radius: 7,
                    draw(x, y) {
                        r(x - 1, y - 6, 2, 12, ink);
                        r(x + 1, y - 6, 7, 4, red);
                    },
                },
            ],
        };
    });
    illustrate(
        "overmap_special/evac_center",
        () => {
            for (const x of [16, 463]) fence(x, 16, x, 463);
            fence(16, 16, 463, 16);
            fence(16, 463, 225, 463);
            fence(255, 463, 463, 463);
            r(231, 301, 18, 179, ink);
            r(233, 301, 14, 179, tar);
            for (let y = 307; y < 480; y += 8) r(239, y, 2, 4, gold);
            for (const x of [215, 253]) hall(x, 455, 13, 15, "pine", "");
            lot(167, 167, 146, 146, pave);
            for (let x = 170; x < 311; x += 7) {
                r(x, 170, 1, 12, chalk);
                if (Math.abs(x - 240) > 15) r(x, 297, 1, 13, chalk);
            }
            for (let y = 188; y < 289; y += 7) for (const x of [170, 297]) dash(x, y, 13, chalk);
            r(185, 185, 110, 110, tar);
            lot(192, 192, 96, 96, "#757c73");
            hall(194, 194, 92, 36, "smoke");
            for (let x = 200; x < 279; x += 11) {
                tile(x, 203, 7, 16, deep);
                r(x + 1, 204, 4, 13, teal);
            }
            hall(202, 226, 76, 39, "steel");
            for (const x of [194, 260]) {
                gable(x, 256, 26, 31, "clay");
                dash(x + 3, 279, 20, bone);
            }
            r(228, 263, 24, 25, pave);
            for (let y = 270; y < 287; y += 4) dash(230, y, 20, chalk);
            hall(222, 252, 36, 15, "brick");
            return {
                signs: [{ x: 240, y: 241, radius: 7, draw: (x, y) => badge(x, y, "home", "#397f87") }],
            };
        },
        {
            modules: [
                "refctr_fence_N",
                "refctr_fence_S",
                "refctr_fence_E",
                "refctr_fence_W",
                "refctr_road",
            ],
        },
    );
    illustrate(["overmap_special/FEMA_camp", "overmap_special/Military Camp"], ({ id }) => {
        const fema = id.endsWith("FEMA_camp");
        lot(0, 0, 96, 96, fema ? "#776d54" : "#495640");
        r(42, 7, 12, 89, tar);
        r(7, 40, 82, 9, tar);
        for (let y = 12; y < 91; y += 8) r(47, y, 2, 4, chalk);
        for (const x of [6, 89]) fence(x, 6, x, 90);
        fence(6, 6, 89, 6);
        fence(6, 90, 39, 90);
        fence(57, 90, 89, 90);
        if (fema) {
            for (let x of [11, 28, 52, 69])
                for (let y of [10, 26, 53, 69]) {
                    tile(x, y, 15, 11, "#877c60");
                    dash(x + 1, y + 1, 13, "#fff0c8");
                    r(x + 1, y + 2, 13, 4, "#d4b981");
                    dash(x + 1, y + 6, 13, "#776043");
                    r(x + 6, y + 7, 3, 4, ink);
                }
            for (let x of [8, 49]) for (let y of [5, 49]) dash(x, y, 38, "#ff893f");
            hall(35, 72, 26, 15, "smoke");
            for (const x of [9, 21, 69, 81]) tank(x + 2, 83, 4);
            for (let x of [39, 54]) r(x, 80, 2, 12, "#ff893f");
            tile(41, 76, 13, 13, medicalGreen);
            r(46, 78, 3, 9, "#ffffff");
            r(43, 81, 9, 3, "#ffffff");
            tile(44, 89, 9, 4, gold);
        } else {
            for (const x of [6, 89]) for (const y of [6, 90]) watch(x, y);
            for (const x of [13, 61]) for (const y of [12, 27]) gable(x, y, 23, 11, "forest");
            for (const y of [53, 67]) for (const x of [8, 25]) tent(x, y, "#79845c");
            hall(59, 52, 24, 30, "pine", "w");
            for (let i = 62; i < 80; i += 4) r(i, 64, 2, 12, slate);
            for (const x of [35, 57]) hall(x, 82, 9, 11, "sand", "");
        }
    });
    illustrate("overmap_special/mil_barracks", () => {
        stalls(1, 32, 30, 32);
        r(13, 28, 6, 36, tar);
        gable(1, 4, 30, 22, "forest");
        for (let x = 4; x < 28; x += 5) tile(x, 16, 4, 7, slate);
    });
    illustrate("overmap_special/military helipad", () => {
        lot(6, 0, 52, 64, pave);
        fence(4, 4, 4, 60);
        fence(59, 4, 59, 60);
        hall(19, 2, 37, 17, "pine");
        tank(12, 10, 6);
        oval(32, 41, 20, 20, deep);
        oval(32, 41, 18, 18, chalk);
        oval(32, 41, 16, 16, slate);
        for (const x of [11, 52]) for (const y of [22, 60]) pip(x, y, amber);
        return {
            signs: [
                {
                    x: 32,
                    y: 41,
                    radius: 9,
                    draw(x, y) {
                        for (const dx of [-8, 4]) r(x + dx, y - 9, 4, 19, bone);
                        r(x - 4, y - 1, 10, 4, bone);
                    },
                },
            ],
        };
    });
    illustrate("overmap_special/shooting range", () => {
        gable(1, 2, 30, 13, "clay");
        for (let x of [5, 15, 25]) {
            r(x - 3, 16, 8, 42, "#81795a");
            r(x - 3, 16, 8, 4, deep);
            dash(x - 2, 17, 6, silver);
            oval(x + 1, 52, 3, 3, bone);
            oval(x + 1, 52, 1, 1, rust);
        }
        r(2, 58, 29, 4, "#4e4134");
    });
    function pod(x, y, radius) {
        oval(x + 1, y + 2, radius, radius, ink);
        oval(x, y, radius, radius, "#693d59");
        oval(x, y - 1, radius - 2, radius - 2, "#b5696b");
        oval(x - 1, y - 1, radius - 4, radius - 4, "#693d59");
        dash(x - 2, y - 2, 3, gold);
    }
    illustrate("overmap_special/Mi-Go Encampment", () => {
        miGoGround(0, 0, 64, 32);
        for (let y of [6, 16, 25]) {
            line(16, 16, 53, y, ink, 4);
            line(16, 16, 53, y, "#a25a68", 2);
            pod(53, y, 5);
        }
        pod(15, 15, 13);
        pod(33, 16, 8);
    });
    illustrate("overmap_special/Migoship", () => {
        lot(0, 0, 64, 96, "#162736");
        poly(ink, 32, 2, 55, 18, 62, 55, 48, 82, 32, 94, 16, 82, 2, 55, 9, 18);
        poly("#422f46", 32, 5, 52, 20, 59, 54, 45, 81, 32, 90, 19, 81, 5, 54, 12, 20);
        for (const x of [19, 45]) {
            for (let y = 22; y <= 74; y += 13) {
                line(32, 40, x, y, "#aa736e", 4);
                pod(x, y, 9);
            }
        }
        for (let y of [16, 36, 56, 76]) pod(32, y, y === 36 ? 14 : 10);
    });
}
