// The exposed opening and two short glass remnants retain the original jambs.
export function paintShatteredPane({ tile, poly, trail }, x, y, width, height) {
    const right = x + width - 2;
    const bottom = y + height - 2;
    const glass = "#376373";
    const edge = "#79a5aa";
    tile(x, y, width, height, "#132833");
    poly(glass, x + 1, y + 1, x + 7, y + 1, x + 4, y + 5, x + 1, y + 4);
    trail(edge, x + 1, y + 4, x + 4, y + 5, x + 7, y + 1);
    poly(
        glass,
        right - 8, bottom + 1,
        right - 6, bottom - 4,
        right - 3, bottom - 2,
        right + 1, bottom - 6,
        right + 1, bottom + 1,
    );
    trail(edge, right - 8, bottom, right - 6, bottom - 4, right - 3, bottom - 2, right, bottom - 6);
}
