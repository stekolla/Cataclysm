// Standalone buildings and the existing fixed and modular mobile home parks.
{
    const asphalt = "#344553";
    const gravel = "#a29778";
    const verge = "#526652";

    function lotTexture() {
        r(0, 0, 32, 32, meadow);
        for (let index = 0; index < 20; index++) {
            const x = rnd(32);
            const y = rnd(32);
            r(x, y, 2, 1, index % 2 ? "#77906b80" : "#344c4270");
        }
    }

    function mobileHome(x, y, width, height, color) {
        r(x + 1, y + 2, width + 1, height, deep);
        panel(x, y, width, height, inks[color][0], inks[color][1], inks[color][2]);
        r(x + 3, y + 3, 2, height - 6, inks[color][1]);
        r(x + 7, y + 3, 1, height - 6, inks[color][2]);
        r(x + width - 5, y + 3, 2, 2, slate);
    }

    function parking(x, y, width, height) {
        r(x, y, width, height, asphalt);
        for (let column = x + 2; column < x + width - 1; column += 5) {
            r(column, y + 1, 1, Math.min(6, height - 2), chalk);
        }
    }

    // The five trailers share a continuous lane. Only the middle tile leads north.
    replaceArt(
        ["trailerparksmall0", "trailerparksmall0_roof"],
        () => {
            lotTexture();
            r(0, 12, 32, 8, asphalt);
            r(2, 10, 7, 14, gravel);
            mobileHome(8, 2, 22, 9, "sea");
            mobileHome(8, 21, 22, 9, "sand");
            dash(0, 12, 32, "#adb2a2");
            dash(0, 19, 32, "#adb2a2");
        },
        { rotates: true },
    );
    replaceArt(
        ["trailerparksmall1", "trailerparksmall1_roof"],
        () => {
            lotTexture();
            r(0, 12, 32, 8, asphalt);
            dash(0, 12, 32, "#adb2a2");
            dash(0, 19, 32, "#adb2a2");
            r(9, 0, 10, 15, asphalt);
            r(8, 1, 1, 9, chalk);
            r(19, 1, 1, 9, chalk);
            r(24, 5, 4, 6, gravel);
            panel(22, 1, 8, 10, "#5d7f7d", "#bfd0ae", deep);
            r(2, 19, 7, 6, gravel);
            mobileHome(8, 21, 22, 9, "brick");
        },
        { rotates: true },
    );
    replaceArt(
        ["trailerparksmall2", "trailerparksmall2_roof"],
        () => {
            lotTexture();
            r(0, 12, 32, 8, asphalt);
            dash(0, 12, 32, "#adb2a2");
            dash(0, 19, 32, "#adb2a2");
            r(23, 9, 7, 14, gravel);
            mobileHome(2, 2, 22, 9, "smoke");
            mobileHome(2, 21, 22, 9, "clay");
        },
        { rotates: true },
    );

    claim(
        ["prefab", "prefab_roof"],
        () => {
            lotTexture();
            r(11, 0, 6, 16, gravel);
            r(11, 8, 11, 8, gravel);
            mobileHome(5, 12, 23, 11, "sea");
            return pineFrames([25, 25]);
        },
        { rotates: true, directional: true },
    );

    // A north-facing internal road is vertical. Its west/east parkways attach
    // to individual home lots without inheriting the external road markings.
    function parkRoad(mask) {
        lotTexture();
        function roadBand(halfWidth, color) {
            const first = 16 - halfWidth;
            const width = halfWidth * 2;
            r(first, first, width, width, color);
            if (mask & 1) {
                r(first, 16, width, 16, color);
            }
            if (mask & 2) {
                r(16, first, 16, width, color);
            }
            if (mask & 4) {
                r(0, first, 16, width, color);
            }
            if (mask & 8) {
                r(first, 0, width, 16, color);
            }
        }
        roadBand(7, deep);
        roadBand(6, gravel);
        roadBand(5, asphalt);
    }

    for (const [id, mask, parkways] of [
        ["trailer_road", 9, 0],
        ["trailer_road_1parkway", 9, 1],
        ["trailer_road_2parkway", 9, 2],
        ["trailer_road_turn", 5, 0],
        ["trailer_road_3way", 7, 0],
        ["trailer_hub_11", 6, 0],
        ["trailer_hub_01", 15, 0],
    ]) {
        replaceArt(
            [id],
            () => {
                parkRoad(mask);
                if (parkways > 0) {
                    r(0, 10, 10, 4, gravel);
                }
                if (parkways > 1) {
                    r(22, 19, 10, 4, gravel);
                }
                if (id === "trailer_hub_01") {
                    panel(2, 3, 11, 6, "#526a63", chalk, deep);
                    dash(4, 5, 7, gold);
                    r(5, 9, 1, 2, ink);
                    r(9, 9, 1, 2, ink);
                }
            },
            { rotates: true },
        );
    }

    replaceArt(
        ["trailer_hub_00"],
        () => {
            lotTexture();
            parking(5, 7, 22, 18);
            r(19, 20, 7, 12, asphalt);
        },
        { rotates: true },
    );
    claim(
        ["trailer_hub_10", "trailer_hub_10_roof"],
        () => {
            lotTexture();
            r(9, 0, 14, 10, gravel);
            roof(5, 9, 22, 13, "sand");
            r(11, 21, 9, 4, "#9a7457");
            return pineFrames([6, 25], [25, 25]);
        },
        { rotates: true, directional: true },
    );

    for (const [id, x, y] of [
        ["trailer_caravan_00", 0, 0],
        ["trailer_caravan_10", 1, 0],
        ["trailer_caravan_01", 0, 1],
        ["trailer_caravan_11", 1, 1],
    ]) {
        claim(
            [id],
            () => {
                lotTexture();
                at(-32 * x, -32 * y, () => {
                    r(6, 2, 52, 60, asphalt);
                    r(26, 2, 12, 36, "#47585e");
                    r(26, 0, 12, 6, gravel);
                    for (let row = 8; row < 60; row += 9) {
                        r(8, row, 17, 1, chalk);
                        r(39, row, 17, 1, chalk);
                    }
                    r(3, 11, 3, 21, ink);
                    r(58, 35, 3, 21, ink);
                });
            },
            { rotates: true },
        );
    }

    for (const [id, index, service, color] of [
        ["trailer_commercial_00", 0, "laundry", "sea"],
        ["trailer_commercial_10", 1, "market", "sun"],
        ["trailer_public_00", 0, "waste", "smoke"],
        ["trailer_public_10", 1, "pavilion", "pine"],
    ]) {
        replaceArt(
            [id, id + "_roof"],
            () => {
                lotTexture();
                at(-32 * index, 0, () => {
                    r(7, 10, 45, 7, gravel);
                    r(10, 0, 11, 12, gravel);
                });
                if (service === "waste") {
                    r(4, 16, 23, 12, asphalt);
                    for (const x of [7, 14, 21]) {
                        panel(x, 20, 5, 6, inks[color][0], inks[color][1], deep);
                    }
                } else {
                    roof(5, 17, 22, 12, color);
                    if (service === "laundry") {
                        for (const x of [10, 16, 22]) {
                            oval(x, 22, 2, 2, deep);
                            dash(x - 1, 21, 3, teal);
                        }
                    } else if (service === "market") {
                        for (let x = 7; x < 25; x += 3) {
                            r(x, 16, 3, 3, x % 2 ? rust : chalk);
                        }
                    } else {
                        r(7, 26, 2, 4, ink);
                        r(23, 26, 2, 4, ink);
                    }
                }
            },
            { rotates: true },
        );
    }

    // Roof details and awnings give each visible storefront type a consistent
    // silhouette while letting variants of the same destination share the art.
    const storefronts = [
        ["brick", 23, ["antique store", "pawn shop", "thrift store"], "cabinet"],
        ["brick", 24, ["abandoned storefront", "looted building"], "boarded"],
        ["clay", 25, ["bakery", "candy shop", "icecream shop", "teashop"], "cup"],
        ["plum", 24, ["clothing store", "salon", "sex shop"], "awning"],
        [
            "steel",
            24,
            ["electronics store", "gaming store", "internet cafe", "LAN center", "arcade"],
            "screen",
        ],
        ["sun", 23, ["butcher shop"], "awning"],
        ["grape", 22, ["art gallery", "craft shop", "jewelry store", "music store"], "glass"],
        ["smoke", 26, ["furniture store", "home improvement store"], "bays"],
        ["sand", 25, ["dollar store", "small market", "convenience store", "grocery store"], "market"],
        ["sea", 22, ["liquor store", "head shop", "dispensary", "smoking lounge"], "glass"],
        ["pine", 25, ["gardening supply", "gardening store"], "nursery"],
        ["night", 24, ["gun store", "hunting supply store", "mil. surplus"], "grate"],
        ["denim", 25, ["bike shop", "sporting goods store", "dive shop", "tire shop"], "bays"],
        ["plum", 23, ["pet supply store", "animal pound", "animal shelter"], "yard"],
        ["linen", 24, ["laundromat"], "laundry"],
        ["brick", 25, ["bar", "strip club", "music venue", "gambling hall"], "sign"],
        [
            "sun",
            22,
            ["restaurant", "pizza parlor", "fast food restaurant", "coffee shop", "roadside snack bar"],
            "meal",
        ],
        ["brick", 24, ["bookstore", "library"], "book"],
        ["smoke", 24, ["hardware store", "garage", "garage - gas station"], "tool"],
        ["sea", 23, ["pharmacy", "veterinarian clinic", "doctor's office"], "med"],
        ["sand", 25, ["bank", "post office", "small office", "office", "office building"], "columns"],
        ["clay", 24, ["daycare center", "community building", "mortuary", "public washroom"], "garden"],
        ["steel", 27, ["bowling alley", "boxing gym", "fitness gym", "dojo"], "sport"],
    ];

    function storefront(color, width, sign) {
        const left = Math.floor((32 - width) / 2);
        const [face, light, shadow] = inks[color];
        base(pave);
        r(0, 1, 32, 7, "#757e7c");
        dash(0, 6, 32, chalk);
        r(left + 2, 26, width - 4, 6, asphalt);
        panel(left, 10, width, 19, face, light, shadow);
        for (let x = left + 4; x < left + width - 4; x += 6) {
            r(x, 13, 4, 4, deep);
            dash(x, 13, 4, light);
        }
        switch (sign) {
            case "med":
            case "book":
            case "tool":
            case "meal":
                return uprightFrames([{ x: 16, y: 20, draw: (x, y) => badge(x, y, sign, shadow) }]);
            case "market":
            case "awning":
                for (let x = left + 1; x < left + width - 2; x += 3) {
                    r(x, 8, 3, 5, x % 2 ? light : bone);
                    dash(x, 12, 3, x % 2 ? shadow : slate);
                }
                break;
            case "laundry":
                for (const x of [9, 16, 23]) {
                    oval(x, 22, 3, 3, ink);
                    oval(x, 22, 2, 2, teal);
                    dash(x - 1, 22, 2, light);
                }
                break;
            case "bays":
            case "grate":
                for (const x of [8, 18]) {
                    r(x, 20, 7, 7, deep);
                    for (let y = 21; y < 27; y += 2) {
                        dash(x + 1, y, 5, sign === "bays" ? light : slate);
                    }
                }
                break;
            case "screen":
                panel(10, 17, 12, 9, deep, light, ink);
                dash(13, 20, 6, blue);
                r(15, 25, 2, 2, silver);
                break;
            case "columns":
                for (const x of [9, 14, 19]) {
                    r(x, 18, 2, 9, bone);
                }
                dash(7, 17, 17, light);
                break;
            case "glass":
                panel(10, 18, 12, 8, "#57939b", blue, slate);
                line(13, 22, 17, 18, cold);
                break;
            case "yard":
            case "garden":
            case "nursery":
                panel(6, 18, 20, 9, "#658053", lichen, deep);
                for (let x = 9; x < 24; x += 4) {
                    r(x, 20, 2, 5, moss);
                }
                break;
            case "sport":
                dash(9, 21, 15, bone);
                r(8, 18, 3, 7, bone);
                r(22, 18, 3, 7, bone);
                break;
            case "cup":
                r(12, 19, 8, 7, deep);
                dash(15, 16, 2, chalk);
                r(19, 20, 3, 3, light);
                dash(13, 20, 6, bone);
                break;
            case "boarded":
                for (const x of [6, 13, 20]) {
                    line(x, 24, x + 5, 18, gravel, 2);
                }
                break;
            case "cabinet":
                panel(10, 18, 12, 8, "#926d57", amber, deep);
                r(15, 19, 1, 6, ink);
                break;
            case "sign":
                panel(8, 19, 16, 6, darkSign, light, deep);
                for (let x = 10; x < 23; x += 3) {
                    dash(x, 21, 2, amber);
                }
                break;
        }
    }

    function claimStorefront(keys, color, width, sign) {
        claim(keys, () => storefront(color, width, sign), {
            rotates: true,
            directional: ["med", "book", "tool", "meal"].includes(sign),
        });
    }

    const darkSign = "#43405b";
    function visibleName(id) {
        return names[id]?.toLowerCase().replace(/[, ]+((upper )?roof|\d+(st|nd|rd|th) floor).*$/u, "");
    }

    function standaloneIds(labels) {
        return ids.filter(
            (id) =>
                !/^(?:trailer|necropolis|urban_|mall_|urbanmall|central_lab|industrial_center|aft_|afs_)/u.test(
                    id,
                ) &&
                !/(?:_b(?:_|$)|_under|basement)/u.test(id) &&
                labels.includes(visibleName(id)),
        );
    }

    for (const [color, width, labels, sign] of storefronts) {
        const keys = standaloneIds(labels);
        if (keys.length) {
            claimStorefront(keys, color, width, sign);
        }
    }

    // Both families face north. The pharmacy's light parapet and medical sign
    // distinguish its compact shape from the grocery's long striped awning.
    // Keep each roof ID aligned with the outline of its matching floor.
    function pharmacy(stepped) {
        base(pave);
        r(0, 0, 32, 7, "#8a9591");
        const top = stepped ? 9 : 5;
        if (stepped) panel(2, 4, 12, 14, "#497f83", silver, "#264b55");
        panel(2, top, 28, 29 - top, "#497f83", silver, "#264b55");
        panel(10, top - 2, 12, 11, "#1b5255", teal, "#16333e");
        r(14, top, 4, 7, bone);
        r(12, top + 2, 8, 3, bone);
        for (const x of stepped ? [7, 23] : [6, 23]) {
            panel(x, 17, 4, 4, slate, silver, deep);
        }
    }

    function grocery(sideWing) {
        base("#657273");
        r(0, 0, 32, sideWing ? 10 : 8, "#7d8781");
        const top = sideWing ? 9 : 6;
        const left = sideWing ? 4 : 3;
        if (sideWing) panel(1, 17, 10, 9, "#967557", "#dfb780", "#685140");
        panel(left, top, 28 - left, 30 - top, "#967557", "#dfb780", "#685140");
        for (let y = top + 9; y < 26; y += 3) {
            dash(left + 3, y, 23 - left, "#b29168");
        }
        r(left + 1, top - 3, 25 - left, 6, ink);
        for (let x = left + 2; x < 25; x += 3) {
            const stripe = (x - left - 2) % 6 ? "#d7d7b0" : "#80a06b";
            r(x, top - 2, 3, 4, stripe);
        }
        dash(left + 3, top + 2, 22 - left, "#516b4b");
    }

    for (const [keys, draw] of [
        [["s_pharm", "s_pharm_roof"], () => pharmacy(false)],
        [["s_pharm_1", "s_pharm_roof_1"], () => pharmacy(true)],
        [["s_grocery", "s_grocery_roof"], () => grocery(true)],
        [["s_grocery_1", "s_grocery_roof_1"], () => grocery(false)],
    ]) {
        replaceArt(keys, draw, { rotates: true });
    }

    claim(
        standaloneIds(["fuel station", "gas station"]),
        () => {
            base(pave);
            r(4, 0, 24, 25, asphalt);
            for (const x of [10, 21]) {
                r(x, 10, 2, 8, gold);
            }
            panel(5, 11, 22, 7, "#ab5f4e", amber, ink);
            dash(7, 14, 18, bone);
            panel(9, 23, 17, 7, "#60828a", blue, deep);
        },
        { rotates: true },
    );

    function cabinArt(color) {
        base();
        weatheredGround(15, 17, 14, 12, ["#50664f", "#606a52", "#746e54"]);
        r(14, 0, 4, 11, gravel);
        roof(6, 10, 20, 14, color);
        r(11, 9, 10, 3, gravel);
    }

    claim(
        standaloneIds(["cabin", "rural house", "hunting lodge"]),
        () => {
            cabinArt("clay");
            return pineFrames([7, 18], [24, 24, 1]);
        },
        { rotates: true, directional: true },
    );
    claim(
        standaloneIds(["riverside dwelling", "swamp shack"]),
        () => {
            base();
            weatheredGround(16, 16, 14, 12, ["#4e6652", "#506650", "#696e56"]);
            oval(8, 23, 5, 3, "#396060");
            oval(23, 25, 6, 3, "#396060");
            dash(5, 23, 6, "#61908a");
            dash(24, 25, 3, "#61908a");
            for (const [x, y] of [
                [5, 23],
                [9, 25],
                [25, 27],
                [28, 24],
            ]) {
                r(x, y - 2, 1, 3, moss);
            }
            r(14, 0, 4, 15, "#9b8766");
            for (const y of [3, 7, 11]) dash(14, y, 4, "#665640");
            roof(5, 9, 22, 14, "sand");
            tile(12, 7, 8, 4, "#786952");
            dash(13, 8, 6, gold);
            return pineFrames([7, 7], [24, 7, 1]);
        },
        { rotates: true, directional: true },
    );
    claim(
        standaloneIds(["ruined cabin", "incomplete cabin", "outbuilding"]),
        () => {
            cabinArt("clay");
            poly(ink, 14, 12, 22, 11, 20, 16, 23, 19, 18, 20, 15, 16);
            line(14, 14, 19, 19, "#a88360");
            dash(16, 21, 4, "#a88360");
            return pineFrames([7, 20], [24, 24, 1]);
        },
        { rotates: true, directional: true },
    );

    const civic = [
        ["brick", "church", ["church", "church steeple", "chapel"]],
        ["denim", "police", ["police station", "state police station"]],
        ["brick", "fire", ["fire station"]],
    ];
    for (const [color, form, labels] of civic) {
        claim(
            standaloneIds(labels),
            () => {
                base(form === "church" ? lawn : pave);
                if (form === "church") {
                    r(13, 0, 6, 7, gravel);
                    roof(8, 9, 16, 20, color);
                    roof(4, 14, 24, 7, color);
                    panel(11, 5, 11, 9, "#816c59", amber, deep);
                    r(15, 6, 2, 6, bone);
                    dash(13, 8, 6, bone);
                } else {
                    r(3, 0, 26, 11, asphalt);
                    panel(3, 11, 26, 18, inks[color][0], inks[color][1], deep);
                    for (const x of [6, 14, 22]) {
                        r(x, 9, 5, 6, ink);
                        dash(x + 1, 10, 3, bone);
                    }
                    if (form === "fire") {
                        stripe(9, 25, 14, amber);
                    } else {
                        poly(bone, 16, 16, 21, 18, 20, 23, 16, 26, 12, 23, 11, 18);
                        poly(slate, 16, 18, 19, 19, 18, 22, 16, 24, 14, 22, 13, 19);
                    }
                }
            },
            { rotates: true },
        );
    }

    function stripe(x, y, width, color) {
        for (let offset = 0; offset < width; offset += 2) {
            dash(x + offset, y, 1, color);
        }
    }

    claim(
        standaloneIds([
            "public space",
            "public art piece",
            "private park",
            "public garden",
            "community garden",
        ]),
        () => {
            lotTexture();
            r(13, 0, 6, 32, gravel);
            dash(0, 15, 32, gravel);
            r(0, 16, 32, 3, gravel);
            oval(16, 17, 5, 5, deep);
            oval(16, 17, 4, 3, teal);
            dash(15, 16, 3, blue);
            return pineFrames([6, 8, 1], [25, 8, 1], [6, 25, 1], [25, 25, 1]);
        },
        { rotates: true, directional: true },
    );
    claim(
        standaloneIds(["pool"]),
        () => {
            base(pave);
            panel(5, 7, 22, 20, "#39878d", "#bfe3cd", deep);
            for (let y = 10; y < 25; y += 4) {
                dash(8, y, 16, teal);
            }
            r(11, 3, 7, 3, gravel);
            r(14, 5, 2, 7, bone);
        },
        { rotates: true },
    );
    claim(
        standaloneIds(["small cemetery", "cemetery"]),
        () => {
            lotTexture();
            r(14, 0, 4, 32, gravel);
            for (const x of [4, 9, 21, 26]) {
                for (const y of [5, 12, 19, 26]) {
                    r(x, y, 3, 3, deep);
                    dash(x, y, 3, silver);
                }
            }
        },
        { rotates: true },
    );
    claim(
        standaloneIds(["skate park", "paintball field", "shooting range"]),
        () => {
            lotTexture();
            panel(4, 5, 24, 23, pave, gravel, deep);
            for (const x of [6, 20]) {
                panel(x, 8, 6, 16, slate, chalk, deep);
            }
            dash(13, 16, 6, gold);
        },
        { rotates: true },
    );

    for (const [id, x, y, roofId] of [
        ["rv_park_1", 0, 0],
        ["rv_park_2", 1, 0],
        ["rv_park_3", 0, 1, "rv_park_roof_1"],
        ["rv_park_4", 1, 1, "rv_park_roof_2"],
    ]) {
        const keys = roofId ? [id, roofId] : [id];
        replaceArt(
            keys,
            () => {
                lotTexture();
                at(-32 * x, -32 * y, () => {
                    // The north driveway leads into the rectangular camper court.
                    r(23, 0, 17, 54, asphalt);
                    r(4, 10, 56, 32, asphalt);
                    r(8, 14, 48, 24, gravel);
                    for (const column of [11, 21, 41, 51]) {
                        r(column, 16, 1, 7, bone);
                        r(column, 29, 1, 7, bone);
                        dash(column, 23, 4, slate);
                    }
                    roof(5, 47, 15, 13, "sand");
                    panel(34, 47, 8, 11, "#8d9280", chalk, deep);
                });
                if (roofId) return pineFrames([x ? 25 : 6, 26]);
            },
            { rotates: true, directional: Boolean(roofId) },
        );
    }

    function plaza() {
        r(0, 1, 192, 52, asphalt);
        r(72, 0, 12, 19, asphalt);
        for (let column = 6; column < 159; column += 7) {
            if (column < 68 || column > 85) {
                r(column, 6, 1, 8, chalk);
                r(column, 27, 1, 8, chalk);
            }
        }
        const colors = ["stone", "smoke", "sand", "steel", "stone"];
        for (const [index, color] of colors.entries()) {
            const x = 32 * index;
            roof(x + 1, 34, 31, 27, color);
            dash(x + 2, 35, 28, inks[color][2]);
            r(x + 6, 40, 4, 4, deep);
            r(x + 21, 42, 4, 3, deep);
        }
        panel(162, 2, 27, 59, "#65777f", chalk, deep);
        r(163, 11, 14, 7, "#495f68");
        for (let y = 20; y < 56; y += 7) {
            dash(166, y, 20, "#526970");
        }
    }

    for (const [rowIndex, row] of ["a", "b"].entries()) {
        for (let column = 0; column < 6; column++) {
            replaceArt(
                ["s_shoppingplaza_" + row + (column + 1)],
                () => {
                    lotTexture();
                    at(-32 * column, -32 * rowIndex, plaza);
                },
                { rotates: true },
            );
        }
    }

    for (const [keys, color, width, sign] of [
        [["lancenter", "lancenter_1", "lancenter_roof", "lancenter_roof_1"], "steel", 25, "screen"],
        [["s_robotics_service", "s_robotics_service_roof"], "smoke", 26, "bays"],
        [["s_robotics_showroom", "s_robotics_showroom_roof"], "sea", 26, "glass"],
        [["cs_car_dealership", "cs_car_dealership_roof"], "denim", 25, "bays"],
        [["cs_car_showroom", "cs_car_showroom_2ndfloor", "cs_car_showroom_roof"], "smoke", 27, "glass"],
        [["roadstop", "roadstop_roof"], "sand", 19, "garden"],
        [["roadstop_b", "roadstop_b_roof"], "sun", 19, "meal"],
        [["s_vfw", "s_vfw_roof"], "clay", 25, "columns"],
        [["museum", "museum_roof"], "linen", 27, "columns"],
        [["afs_augmentation_clinic_n1"], "sea", 26, "med"],
        [["afs_augmentation_clinic_n2", "afs_augmentation_clinic_n3"], "sea", 23, "glass"],
        [["afs_augmentation_clinic_n4"], "sea", 18, "glass"],
    ]) {
        claimStorefront(keys, color, width, sign);
    }

    const shelterGround = ["lmoe", "lmoe_roof"];
    claim(
        shelterGround,
        () => {
            base();
            weatheredGround(16, 18, 13, 11, ["#536852", "#5a6c56", "#69725a"]);
            line(15, 2, 14, 15, "#776e57", 3);
            panel(9, 13, 14, 11, "#637777", "#aeb6a0", deep);
            tile(12, 16, 8, 6, "#294548");
            for (const y of [17, 19]) dash(13, y, 6, "#9eae9d");
            dash(12, 13, 8, "#bdae88");
            return pineFrames([7, 8], [24, 8, 1], [7, 24]);
        },
        { rotates: true, directional: true },
    );

    // Shared ordinary rooms reveal no details of what may occupy them.
    for (const [keys, color, walls] of [
        [["lmoe_under", "lmoe_under_empty", "lmoe_under_safe"], "#576b6b", "#91a499"],
        [["cabin_strange_b", "pawn_pf_under"], "#665b56", "#a29582"],
    ]) {
        claim(
            keys,
            () => {
                base("#283843");
                panel(6, 7, 21, 19, color, walls, deep);
                r(12, 10, 2, 11, walls);
                dash(13, 17, 10, walls);
                r(15, 8, 5, 7, asphalt);
                for (let y = 9; y < 15; y += 2) {
                    dash(16, y, 3, chalk);
                }
            },
            { rotates: true },
        );
    }

    for (const [key, commercial, driveway, gated] of [
        ["emptycommerciallot", true, false, false],
        ["emptycommerciallot_gate", true, true, true],
        ["emptycommerciallot_open", true, true, false],
        ["emptyresidentiallot", false, false, false],
        ["emptyresidentiallot_drive", false, true, true],
        ["emptyresidentiallot_open", false, true, false],
    ]) {
        claim(
            [key],
            () => {
                lotTexture();
                r(2, 4, 28, 24, commercial ? "#64706e" : "#5c6956");
                r(1, 3, 1, 26, deep);
                r(30, 3, 1, 26, deep);
                if (driveway) {
                    r(11, 0, 10, 12, gravel);
                    if (gated) {
                        dash(10, 5, 12, slate);
                        dash(10, 6, 12, chalk);
                    }
                } else {
                    dash(1, 3, 30, slate);
                }
                if (commercial) {
                    parking(4, 18, 24, 9);
                } else {
                    tree(23, 23);
                    tree(6, 18);
                }
            },
            { rotates: true },
        );
    }

    claim(
        ["derelict_property"],
        () => {
            lotTexture();
            r(3, 2, 25, 7, gravel);
            panel(4, 10, 24, 15, "#63595b", "#b6a599", deep);
            r(18, 10, 6, 5, verge);
            r(9, 17, 9, 4, ink);
            tree(7, 28, 1);
            tree(25, 23);
        },
        { rotates: true },
    );
    claim(
        ["cs_gardening_allotment", "cs_gardening_allotment_roof"],
        () => {
            lotTexture();
            r(15, 0, 2, 32, gravel);
            r(0, 14, 32, 3, gravel);
            for (const x of [3, 19]) {
                for (const y of [4, 20]) {
                    r(x, y, 10, 8, "#6e5848");
                    for (let column = x + 1; column < x + 9; column += 2) {
                        r(column, y + 1, 1, 6, moss);
                    }
                }
            }
        },
        { rotates: true },
    );
    claim(
        ["homelesscamp"],
        () => {
            lotTexture();
            r(13, 0, 5, 23, gravel);
            for (const [x, y, col] of [
                [3, 7, "stone"],
                [20, 10, "sea"],
                [5, 22, "clay"],
            ]) {
                roof(x, y, 8, 6, col);
            }
            oval(16, 23, 3, 2, asphalt);
            return pineFrames([25, 25]);
        },
        { rotates: true, directional: true },
    );
    claim(
        ["pavilion", "pavilion_1", "pavilion_roof", "pavilion_roof_1"],
        () => {
            lotTexture();
            r(12, 0, 8, 15, gravel);
            panel(6, 9, 20, 16, "#547976", chalk, deep);
            dash(7, 17, 18, inks.sea[1]);
            return pineFrames([25, 25]);
        },
        { rotates: true, directional: true },
    );
    for (const [key, mask] of [
        ["s_vfw_north_walk", 9],
        ["s_vfw_east_walk", 6],
    ]) {
        claim(
            [key],
            () => {
                lotTexture();
                if (mask === 9) {
                    r(12, 0, 8, 32, gravel);
                    r(10, 0, 2, 32, deep);
                } else {
                    r(0, 12, 32, 8, gravel);
                    r(0, 10, 32, 2, deep);
                }
            },
            { rotates: true },
        );
    }
}
