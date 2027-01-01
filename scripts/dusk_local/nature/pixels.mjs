// Small integer raster used by the nature painters. Coordinates are clipped to one tile.
const SIDE = 32;
export class Sprite {
    data = new Uint8Array(SIDE * SIDE * 4);
    fillStyle = "#000000";
    origin = [0, 0];
    factor = [1, 1];

    getContext() {
        return this;
    }

    translate(x, y) {
        this.origin[0] += x * this.factor[0];
        this.origin[1] += y * this.factor[1];
    }

    scale(x, y) {
        this.factor[0] *= x;
        this.factor[1] *= y;
    }

    pixel(x, y, red, green, blue, alpha) {
        if (x < 0 || x >= SIDE || y < 0 || y >= SIDE || !alpha) return;
        const position = 4 * (y * SIDE + x);
        if (alpha === 255 || !this.data[position + 3]) {
            this.data.set([red, green, blue, alpha], position);
            return;
        }
        const overlap = this.data[position + 3] * (1 - alpha / 255);
        for (const [i, channel] of [red, green, blue].entries()) {
            this.data[position + i] = Math.round(
                (alpha * channel + overlap * this.data[position + i]) /
                    (alpha + overlap),
            );
        }
        this.data[position + 3] = Math.round(alpha + overlap);
    }

    fillRect(x, y, width, height) {
        if (width <= 0 || height <= 0) return;
        const left = Math.round(x * this.factor[0] + this.origin[0]);
        const top = Math.round(y * this.factor[1] + this.origin[1]);
        const right = Math.round((x + width) * this.factor[0] + this.origin[0]);
        const bottom = Math.round(
            (y + height) * this.factor[1] + this.origin[1],
        );
        const color = this.fillStyle.slice(1);
        const channels = [0, 2, 4, 6].map((i) =>
            i < color.length ? parseInt(color.slice(i, i + 2), 16) : 255,
        );
        for (let row = top; row < bottom; row++) {
            for (let col = left; col < right; col++)
                this.pixel(col, row, ...channels);
        }
    }

    drawImage(image, x, y) {
        for (let row = 0; row < SIDE; row++) {
            for (let col = 0; col < SIDE; col++) {
                const offset = 4 * (row * SIDE + col);
                this.pixel(
                    x + col,
                    y + row,
                    ...image.data.slice(offset, offset + 4),
                );
            }
        }
    }
}
