import { hash } from "./terrain.mjs";

const palettes = {
    water_sh: ["#2c626e", "#214c59", "#518f94", "#8ebfbc"],
    water_dp: ["#193955", "#112c41", "#2d536a", "#5b879d"],
    water_moving_sh: ["#2c626e", "#244f60", "#519497", "#9fc8bc"],
    water_moving_dp: ["#193955", "#0f283f", "#335f7b", "#86b2b2"],
    water_murky: ["#375552", "#254442", "#526f57", "#8ea573"],
    swater_sh: ["#327381", "#215666", "#6bafb2", "#adcfc8"],
    swater_dp: ["#1b4563", "#102d49", "#4391a2", "#94c4ce"],
    water_pool_shallow: ["#31738c", "#255972", "#5298a9", "#87c3c4"],
    water_pool: ["#23506f", "#1d4360", "#3d778f", "#78a9b5"],
    sewage: ["#393f38", "#262f2c", "#626847", "#919455"],
};

export function water(ctx, name, variant) {
    const [surface, shade, ripple, glint] = palettes[name];
    const moving = name.includes("moving");
    const brackish = name === "water_murky" || name === "sewage";
    const salt = name.startsWith("swater");
    // Fix the ripple source positions across animation frames.
    let seed = hash(
        [...name].reduce((sum, char) => sum + char.charCodeAt(0), 0) +
            (moving ? 0 : variant),
    );
    const random = (n) => (seed = hash(seed + 325)) % n;
    function rect(x, y, w, h, color) {
        ctx.fillStyle = color;
        ctx.fillRect(x, y, w, h);
    }
    rect(0, 0, 32, 32, surface);
    if (name.includes("pool")) {
        for (let i of [0, 16]) {
            rect(i, 0, 1, 32, "#071c3128");
            rect(0, i, 32, 1, "#071c3128");
        }
    }
    for (let i = 0; i < (moving ? 3 : 2); i++) {
        const x = 1 + random(16) + (moving ? variant : 0);
        const y = moving ? 4 + i * 10 + random(6) : 4 + i * 13 + random(11);
        const w = 6 + random(8);
        rect(x, y, w, 1, shade);
        rect(x + 1, y - 1, w - 3, 1, ripple);
        if (moving || salt) {
            rect(x + w - 3, y - 2, 4, 1, ripple);
            rect(x + w, y - 3, 3, 1, glint);
        } else if (i === variant % 2) {
            rect(x + 2, y - 1, 3, 1, glint + "80");
        }
    }
    if (brackish) {
        for (let i = 0; i < 3; i++) {
            const x = random(24),
                y = random(26);
            rect(x, y, 5 + random(6), 3, ripple + "70");
            rect(x + 1, y - 1, 4 + random(4), 2, ripple + "68");
            rect(x + 1, y + 1, 4, 2, shade);
            rect(x + 2, y, 2, 1, glint);
        }
    }
}

const shoreSides = {
    corner: ["north", "west"],
    t_connection: ["north"],
    edge: ["west", "east"],
    end_piece: ["north", "west", "east"],
    unconnected: ["north", "west", "east", "south"],
};

export function shore(ctx, shape) {
    for (const side of shoreSides[shape]) {
        for (let i = 0; i < 32; i++) {
            // Keep a broken waterline just inside the blended bank. Avoid a
            // bright repeating scallop around every single-cell channel.
            const bump = Math.round(
                Math.sin((i * Math.PI) / 31) * (1 + Math.sin(i * 0.41)),
            );
            const start = 2 + bump;
            const bands = ["#193c4648", "#17394263", "#4b857f54", "#57909528"];
            if (i < 3 || i > 28 || hash(9 + (i >> 2)) % 4 === 0) continue;
            for (let j = 0; j < bands.length; j++) {
                const d = start + j;
                const x = side === "west" ? d : side === "east" ? 31 - d : i;
                const y = side === "north" ? d : side === "south" ? 31 - d : i;
                ctx.fillStyle = bands[j];
                if (j === 2 && hash(i + 33) % 6 === 0)
                    ctx.fillStyle = "#8cb0a262";
                ctx.fillRect(x, y, 1, 1);
            }
        }
    }
}
