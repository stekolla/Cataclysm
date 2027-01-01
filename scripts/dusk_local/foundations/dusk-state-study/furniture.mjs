// Facing names describe the usable edge. Keep verticals upright, even on west/east frames.
export const facings = ["south", "west", "north", "east"];

const ink = "#081922",
    deep = "#142f3d",
    dark = "#354f5e",
    steel = "#72969c",
    silver = "#adc6c4",
    white = "#e2f0df",
    brass = "#edbc70",
    oak = "#855843",
    honey = "#d9a16d",
    cedar = "#ad7756",
    walnut = "#4d3739",
    enamel = "#89a3a5",
    teal = "#5eb6bb",
    rust = "#bf5345";

export function furniture(id, facing, rect) {
    const front = facing === "south",
        rear = facing === "north",
        side = !front && !rear;
    const r = (x, y, w, h, color) => rect(facing === "west" ? 32 - x - w : x, y, w, h, color);
    function panel(x, y, w, h, face, light, shade) {
        r(x, y, w, h, ink);
        r(x + 1, y + 1, w - 2, h - 2, shade);
        r(x + 1, y + 1, w - 3, h - 3, face);
        r(x + 1, y + 1, w - 3, 1, light);
    }
    function oval(x, y, a, b, color) {
        for (let j = -b; j <= b; j++) {
            let span = Math.round(a * Math.sqrt(1 - (j * j) / (b + 0.4) ** 2));
            r(x - span, y + j, 2 * span + 1, 1, color);
        }
    }
    function metal(x, y, w, h, face = enamel) {
        panel(x, y, w, h, face, silver, dark);
        r(x + 2, y + 2, 1, h - 4, silver);
    }
    function top(x, y, w, h) {
        panel(x, y, w, h, steel, silver, dark);
        r(x + 2, y + 2, w - 4, h - 4, enamel);
    }
    function vent(x, y, w, count) {
        for (let j = 0; j < count; j++) {
            r(x, y + j * 2, w, 1, dark);
            r(x, y + j * 2 + 1, w, 1, silver);
        }
    }
    function pipe(x, y, w, h) {
        r(x, y, w, h, ink);
        r(x, y, w - 1, h - 1, steel);
        if (w > h) r(x, y, w - 1, 1, silver);
        else r(x, y, 1, h - 1, silver);
    }
    function bolt(x, y) {
        r(x, y, 1, 2, silver);
        r(x, y, 1, 1, ink);
    }
    function seat(soft) {
        const face = soft ? "#a6614c" : oak,
            high = soft ? "#dd9970" : honey,
            low = soft ? "#6b3c40" : walnut;
        if (side) {
            for (const x of [5, 23]) r(x, 20, 4, 9, ink);
            panel(5, 6, 22, 17, face, high, low);
            panel(2, 4, 8, 21, face, high, low);
            r(4, 7, 2, 15, low);
            if (soft) panel(3, 13, 25, 16, face, high, low);
        } else {
            if (!soft) for (const x of [5, 23]) r(x, 12, 4, 17, ink);
            panel(4, rear ? 5 : 8, 24, rear ? 20 : 17, face, high, low);
            if (soft) for (const x of [0, 24]) panel(x, rear ? 3 : 10, 8, 18, face, high, low);
            panel(soft ? 1 : 4, rear ? 17 : 1, soft ? 30 : 24, soft ? 12 : 10, face, high, low);
            for (const x of [7, 14, 21]) r(x, rear ? 20 : 5, 2, 3, low);
        }
    }
    function desk() {
        if (side) {
            panel(5, 4, 4, 25, oak, cedar, walnut);
            r(7, 18, 17, 3, walnut);
            panel(13, 17, 14, 12, oak, cedar, walnut);
            panel(3, 2, 25, 16, cedar, honey, walnut);
            r(7, 4, 1, 10, oak);
            r(17, 7, 1, 9, honey);
            r(14, 20, 12, 7, walnut);
            r(15, 20, 10, 6, oak);
            r(4, 17, 22, 2, honey);
            r(25, 19, 3, 10, ink);
            for (let y of [20, 25]) {
                r(26, y - 1, 1, 4, cedar);
                r(27, y, 2, 2, brass);
            }
            return;
        }
        panel(front ? 2 : 26, 16, 4, 14, cedar, honey, walnut);
        panel(front ? 19 : 2, 16, 11, 14, oak, cedar, walnut);
        if (front) {
            r(4, 18, 15, 3, walnut);
            for (const y of [18, 23]) {
                r(20, y, 9, 4, cedar);
                r(22, y + 1, 5, 2, walnut);
                r(22, y + 1, 5, 1, brass);
            }
        } else panel(3, 16, 26, 6, oak, cedar, walnut);
        panel(0, 2, 32, 16, cedar, honey, walnut);
        r(1, 15, 30, 1, honey);
        r(3, 6, 14, 1, oak);
        r(20, 5, 8, 1, honey);
        r(10, 11, 18, 1, oak);
    }
    function cabinet() {
        if (side) {
            panel(7, 0, 17, 31, oak, honey, walnut);
            for (const y of [0, 28]) {
                r(6, y, 19, 3, ink);
                r(7, y + 1, 17, 1, honey);
            }
            r(8, 3, 15, 3, cedar);
            for (const y of [5, 13, 21]) {
                r(23, y, 2, 2, honey);
                r(23, y + 2, 1, 6, walnut);
            }
            for (const y of [12, 20]) {
                r(8, y, 16, 1, walnut);
                r(9, y + 1, 14, 1, cedar);
            }
            for (const x of [10, 20]) for (const y of [9, 16, 24]) r(x, y, 1, 1, honey);
            return;
        }
        panel(1, 1, 30, 30, oak, cedar, walnut);
        r(2, 2, 28, 4, cedar);
        r(3, 2, 26, 1, honey);
        if (rear) {
            r(4, 7, 24, 21, walnut);
            r(5, 8, 22, 19, oak);
            r(15, 8, 1, 19, walnut);
            r(16, 8, 1, 19, cedar);
            for (const y of [13, 21]) {
                r(4, y, 24, 2, walnut);
                r(4, y, 24, 1, cedar);
            }
            for (const y of [9, 17, 25]) for (const x of [6, 25]) r(x, y, 1, 1, honey);
        } else if (id === "f_bookcase") {
            r(3, 6, 26, 24, ink);
            for (const y of [6, 14, 22]) {
                r(4, y + 1, 24, 5, walnut);
                r(3, y + 6, 26, 1, honey);
                r(3, y + 7, 26, 1, oak);
            }
        } else {
            for (const x of [3, 16]) {
                panel(x, 5, 13, 23, oak, cedar, walnut);
                r(x + 2, 8, 9, 16, walnut);
                r(x + 3, 9, 7, 14, oak);
                const grip = x === 3 ? 12 : 18;
                r(grip, 14, 2, 6, ink);
                r(grip, 14, 1, 5, brass);
            }
        }
    }
    function fridge() {
        const indicator = id === "f_fridge_on" ? teal : id === "f_fridge_off" ? dark : rust;
        if (front) {
            top(2, 0, 28, 6);
            for (const [y, h] of [
                [5, 9],
                [14, 17],
            ]) {
                metal(2, y, 28, h);
                r(6, y + 2, 3, h - 4, dark);
                r(6, y + 2, 2, h - 5, white);
            }
            r(21, 8, 3, 2, indicator);
            r(7, 29, 18, 1, dark);
        } else if (side) {
            metal(5, 0, 21, 31, silver);
            r(6, 5, 19, 1, steel);
            r(7, 6, 17, 21, enamel);
            r(7, 27, 17, 2, dark);
            for (const [y, h] of [
                [2, 10],
                [12, 18],
            ]) {
                panel(24, y, 4, h, silver, white, steel);
                r(28, y + 2, 2, h - 4, ink);
                r(28, y + 2, 1, h - 5, white);
            }
            vent(8, 21, 8, 3);
            r(10, 10, 3, 3, indicator);
            r(14, 11, 5, 5, "#e9ca8c");
            r(16, 10, 2, 2, walnut);
        } else {
            metal(3, 0, 26, 31);
            r(4, 4, 24, 1, dark);
            r(4, 5, 23, 1, silver);
            r(6, 7, 20, 21, deep);
            r(6, 22, 20, 7, ink);
            for (let y = 8; y < 21; y += 3) {
                r(8, y, 16, 1, silver);
                r(y % 2 ? 8 : 23, y, 1, 4, steel);
            }
            r(12, 22, 8, 1, dark);
            r(11, 23, 10, 5, dark);
            r(13, 23, 5, 1, steel);
            r(8, 20, 1, 6, rust);
            r(8, 26, 4, 1, brass);
            r(21, 25, 3, 1, brass);
            r(23, 20, 1, 5, rust);
        }
    }
    function laundry() {
        const washer = id === "f_washer",
            lamp = washer ? teal : honey;
        if (front) {
            top(1, 1, 30, 7);
            metal(1, 7, 30, 24);
            r(2, 8, 28, 4, dark);
            r(4, 9, 3, 2, lamp);
            r(20, 9, 7, 1, silver);
            for (const [a, h, color] of [
                [9, 8, ink],
                [8, 7, silver],
                [7, 6, dark],
                [5, 5, deep],
            ])
                oval(16, 21, a, h, color);
            r(12, 19, 3, 1, lamp);
            r(11, 20, 1, 2, lamp);
            r(23, 20, 2, 3, ink);
            return;
        }
        const width = side ? 25 : 28;
        metal(2, 4, width, 26);
        r(3, 5, width - 3, 6, silver);
        r(3, 11, width - 2, 1, dark);
        r(4, 28, width - 4, 1, deep);
        if (side) {
            panel(23, 5, 6, 8, dark, steel, deep);
            r(25, 7, 2, 3, lamp);
            if (washer) {
                panel(25, 14, 4, 12, silver, white, steel);
                r(28, 16, 2, 8, ink);
                r(28, 17, 1, 6, silver);
                for (const x of [6, 11, 16]) {
                    r(x, 15, 2, 10, steel);
                    r(x + 2, 15, 1, 10, silver);
                }
            } else {
                panel(3, 2, 5, 8, dark, silver, steel);
                r(4, 4, 2, 4, steel);
                r(26, 14, 2, 12, dark);
                r(27, 15, 1, 10, silver);
                vent(7, 17, 12, 4);
                r(2, 23, 3, 4, dark);
                r(1, 24, 2, 2, silver);
            }
        } else if (washer) {
            r(5, 13, 13, 5, dark);
            for (const x of [8, 14]) {
                oval(x, 15, 2, 2, ink);
                r(x - 1, 14, 3, 3, x === 8 ? "#ec866a" : "#78d9e5");
                r(x, 15, 1, 1, deep);
            }
            for (const x of [8, 12, 16]) {
                r(x, 20, 1, 6, steel);
                r(x + 1, 20, 1, 6, silver);
            }
            r(21, 13, 5, 5, dark);
            r(22, 14, 3, 3, deep);
            for (const x of [8, 14]) pipe(x - 1, 17, 3, 6);
            pipe(22, 15, 3, 11);
            pipe(14, 24, 10, 3);
            pipe(13, 22, 3, 4);
        } else {
            panel(3, 2, 26, 7, steel, silver, dark);
            r(5, 6, 22, 1, dark);
            vent(6, 14, 11, 3);
            oval(22, 23, 5, 5, dark);
            oval(22, 23, 4, 4, silver);
            oval(22, 23, 3, 3, ink);
        }
    }
    function dishwasher() {
        if (front) {
            top(2, 1, 28, 9);
            metal(2, 9, 28, 22);
            r(3, 10, 26, 5, deep);
            for (const x of [5, 8, 11]) r(x, 12, 2, 1, silver);
            r(18, 11, 5, 2, teal);
            r(25, 11, 2, 2, silver);
            r(4, 15, 24, 1, steel);
            r(9, 16, 14, 3, dark);
            r(10, 16, 12, 1, ink);
            r(10, 18, 12, 1, silver);
            r(5, 28, 22, 2, deep);
            r(6, 20, 10, 7, "#527986");
            for (const x of [7, 10, 13]) {
                r(x, 21, 1, 3, white);
                r(x + 1, 22, 1, 3, white);
            }
            r(7, 25, 8, 1, white);
        } else if (side) {
            metal(1, 4, 28, 26, steel);
            r(2, 5, 26, 6, enamel);
            r(2, 10, 26, 1, silver);
            r(2, 11, 26, 1, ink);
            r(4, 27, 23, 3, ink);
            panel(26, 8, 4, 19, silver, white, steel);
            r(27, 9, 3, 5, deep);
            r(29, 15, 2, 4, ink);
            r(29, 15, 1, 3, silver);
            r(5, 14, 17, 11, dark);
            r(6, 15, 15, 9, steel);
            for (const x of [8, 18]) for (const y of [16, 22]) bolt(x, y);
            r(26, 9, 2, 1, teal);
        } else {
            metal(1, 4, 30, 25, steel);
            r(2, 5, 27, 6, enamel);
            r(2, 11, 28, 1, dark);
            r(2, 12, 28, 1, silver);
            r(3, 24, 26, 6, ink);
            metal(5, 13, 22, 11);
            for (const x of [6, 24]) for (const y of [15, 21]) bolt(x, y);
            r(5, 25, 6, 3, dark);
            r(7, 25, 2, 3, brass);
            r(20, 25, 7, 3, steel);
            r(21, 26, 4, 2, deep);
            pipe(19, 14, 3, 13);
            pipe(11, 14, 10, 3);
            pipe(10, 15, 3, 7);
            r(12, 15, 7, 1, silver);
            r(9, 20, 5, 2, dark);
            r(11, 22, 1, 4, brass);
        }
    }
    function range() {
        const edge = front ? 18 : 24;
        panel(0, 0, 32, 31, steel, silver, dark);
        r(2, 2, 28, edge - 2, "#486676");
        for (const x of side ? [7, 18] : [9, 22])
            for (const y of front ? [5, 13] : [6, 15]) {
                oval(x, y, side ? 4 : 5, 3, ink);
                oval(x, y, 3, 2, steel);
                oval(x, y, 2, 2, deep);
                r(x - 2, y - 3, 4, 1, silver);
            }
        r(1, edge, 30, 1, ink);
        if (front) {
            r(1, 19, 29, 4, enamel);
            for (const x of [4, 9, 21, 26]) {
                r(x, 20, 2, 2, ink);
                r(x, 20, 1, 1, white);
            }
            r(13, 20, 6, 2, deep);
            r(3, 23, 26, 6, ink);
            r(5, 24, 22, 4, dark);
            r(6, 26, 20, 2, deep);
            r(5, 23, 22, 1, silver);
            r(8, 27, 15, 1, steel);
        } else {
            r(1, 25, 30, 4, dark);
            r(2, 25, 28, 1, steel);
            if (side) {
                r(24, 2, 7, 27, deep);
                r(24, 3, 6, 4, enamel);
                for (const y of [8, 12, 17, 21]) r(25, y, 2, 2, silver);
                r(28, 8, 1, 17, white);
            } else for (let x = 6; x < 27; x += 3) r(x, 26, 2, 2, ink);
        }
    }
    switch (id) {
        case "f_oven":
            return range();
        case "f_chair":
        case "f_armchair":
            return seat(id === "f_armchair");
        case "f_cupboard":
        case "f_bookcase":
            return cabinet();
        case "f_desk":
            return desk();
        case "f_fridge":
        case "f_fridge_on":
        case "f_fridge_off":
            return fridge();
        case "f_dryer":
        case "f_washer":
            return laundry();
        case "f_dishwasher":
            return dishwasher();
        default:
            throw Error("No furniture drawing for " + id);
    }
}
