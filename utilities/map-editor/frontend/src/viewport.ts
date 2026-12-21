import type { Bounds, CellChange, Point } from "./api";
import { type Editor, placementMarker, pointKey } from "./editor";
import type { RoomPlan } from "./generation";
import { type Display, Renderer } from "./renderer";

export type View = Display & { placements: boolean; grid: boolean; annotations: boolean };
type Frame = {
    editor: Editor;
    renderer: Renderer;
    visible: View;
    selection: Bounds | null;
    hover?: Point;
    focused?: Point;
    segment?: number;
    ghost?: Editor;
    overlays: CellChange[];
    highlight: boolean;
    gesture: Point[];
    checkpoint?: { cells: Point[]; area?: Bounds };
    roomPlan?: RoomPlan;
};

const roomColors = ["#79d3ff", "#deb5ff", "#a9efd1", "#f4a9b4"];

export class Viewport {
    zoom = 1;
    x = 0;
    y = 0;
    private frame: () => Frame;
    private canvas: HTMLCanvasElement;
    private queued = false;
    private fitting = true;
    constructor(canvas: HTMLCanvasElement, frame: () => Frame) {
        this.canvas = canvas;
        this.frame = frame;
        new ResizeObserver(() => {
            if (this.fitting) this.fit();
            else this.request();
        }).observe(canvas);
    }
    get extent() {
        return this.frame().editor.extent ?? [0, 0, 0, 0];
    }
    private size() {
        const { renderer } = this.frame();
        return [this.zoom * renderer.width, this.zoom * renderer.height] as const;
    }
    private coords(clientX: number, clientY: number) {
        const rect = this.canvas.getBoundingClientRect();
        return [clientX - rect.left, clientY - rect.top];
    }
    point(clientX: number, clientY: number): Point {
        const [x, y] = this.coords(clientX, clientY);
        const [w, h] = this.size();
        return { x: this.extent[0] + Math.floor((x - this.x) / w), y: this.extent[1] + Math.floor((y - this.y) / h) };
    }
    fit(area?: Bounds) {
        const [ox, oy] = this.extent;
        const [x1, y1, x2, y2] = area ?? this.extent;
        const { renderer } = this.frame();
        const { clientWidth, clientHeight } = this.canvas;
        const width = (x2 - x1 + 1) * renderer.width;
        const height = (y2 - y1 + 1) * renderer.height;
        this.zoom = Math.min(
            area ? 2 : 6,
            Math.max(.025, Math.min((clientWidth - 24) / width, (clientHeight - 24) / height)),
        );
        this.x = (clientWidth - width * this.zoom) / 2 - (x1 - ox) * renderer.width * this.zoom;
        this.y = (clientHeight - height * this.zoom) / 2 - (y1 - oy) * renderer.height * this.zoom;
        this.fitting = !area;
        this.request();
    }
    preserveCamera(previous: Bounds) {
        const [w, h] = this.size();
        this.pan((this.extent[0] - previous[0]) * w, (this.extent[1] - previous[1]) * h);
    }
    scaleBy(factor: number, event?: MouseEvent) {
        const [x, y] = event
            ? this.coords(event.clientX, event.clientY)
            : [this.canvas.clientWidth / 2, this.canvas.clientHeight / 2];
        const zoom = Math.max(.025, Math.min(16, this.zoom * factor));
        this.x = x + (this.x - x) * zoom / this.zoom;
        this.y = y + (this.y - y) * zoom / this.zoom;
        this.zoom = zoom;
        this.fitting = false;
        this.request();
    }
    pan(x: number, y: number) {
        this.x += x;
        this.y += y;
        this.fitting = false;
        this.request();
    }
    reveal(point: Point) {
        const [w, h] = this.size();
        const x = this.x + (point.x - this.extent[0]) * w;
        const y = this.y + (point.y - this.extent[1]) * h;
        const overflow = (at: number, size: number, total: number) => at < 0 ? -at : Math.min(0, total - at - size);
        const dx = overflow(x, w, this.canvas.clientWidth);
        const dy = overflow(y, h, this.canvas.clientHeight);
        if (dx || dy) this.pan(dx, dy);
    }
    request() {
        if (this.queued) return;
        this.queued = true;
        requestAnimationFrame(() => {
            this.queued = false;
            this.draw();
        });
    }
    private draw() {
        const {
            editor,
            renderer,
            visible,
            overlays,
            highlight,
            gesture,
            hover,
            focused,
            selection,
            segment,
            ghost,
            checkpoint,
            roomPlan,
        } = this.frame();
        const dpr = window.devicePixelRatio || 1;
        const width = Math.floor(this.canvas.clientWidth * dpr);
        const height = Math.floor(this.canvas.clientHeight * dpr);
        if (this.canvas.width !== width) this.canvas.width = width;
        if (this.canvas.height !== height) this.canvas.height = height;
        const ctx = this.canvas.getContext("2d")!;
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, width / dpr, height / dpr);
        if (!editor.extent) return;
        ctx.imageSmoothingEnabled = false;
        ctx.translate(this.x, this.y);
        ctx.scale(this.zoom, this.zoom);
        const w = renderer.width;
        const h = renderer.height;
        const [x0, y0] = this.extent;
        const xy = (p: Point) => [(p.x - x0) * w, (p.y - y0) * h] as const;
        const onScreen = (p: Point) => {
            const [x, y] = xy(p);
            const left = x * this.zoom + this.x;
            const top = y * this.zoom + this.y;
            const margin = 128 * this.zoom;
            return left > -margin && top > -margin && left < width / dpr + margin && top < height / dpr + margin;
        };
        const overlay = new Map(overlays.map(p => [pointKey(p), p]));
        const working = (p: Point) => {
            const cell = editor.read(p);
            const change = overlay.get(pointKey(p));
            return cell && change ? { ...cell, ...change } : cell;
        };
        const points = editor.points().filter(onScreen).sort((a, b) => a.y - b.y || a.x - b.x);
        for (const p of points) renderer.draw(ctx, p, working, ...xy(p), visible);
        if (ghost) {
            ctx.globalAlpha = .26;
            for (const p of ghost.points().filter(onScreen)) {
                renderer.draw(ctx, p, q => ghost.read(q), ...xy(p), visible);
            }
            ctx.globalAlpha = 1;
        }
        ctx.lineWidth = 1 / this.zoom;
        if (roomPlan) {
            roomPlan.rooms.forEach((room, index) => {
                const color = roomColors[index % roomColors.length];
                const region = new Set(room.cells.map(([x, y]) => pointKey({ x, y })));
                ctx.fillStyle = `${color}28`;
                ctx.strokeStyle = color;
                ctx.lineWidth = 1.5 / this.zoom;
                ctx.beginPath();
                for (const [x, y] of room.cells) {
                    if (!onScreen({ x, y })) continue;
                    const [left, top] = xy({ x, y });
                    ctx.fillRect(left, top, w, h);
                    for (
                        const [dx, dy, sx, sy, ex, ey] of [
                            [0, -1, 0, 0, w, 0],
                            [1, 0, w, 0, w, h],
                            [0, 1, 0, h, w, h],
                            [-1, 0, 0, 0, 0, h],
                        ]
                    ) {
                        if (!region.has(pointKey({ x: x + dx, y: y + dy }))) {
                            ctx.moveTo(left + sx, top + sy);
                            ctx.lineTo(left + ex, top + ey);
                        }
                    }
                }
                ctx.stroke();
            });
            ctx.fillStyle = "#ffd08dc0";
            for (const [x, y] of roomPlan.approaches) {
                const [left, top] = xy({ x, y });
                ctx.fillRect(left + w * .32, top + h * .32, w * .36, h * .36);
            }
            ctx.save();
            ctx.strokeStyle = "#eaf8ff";
            ctx.lineWidth = 2 / this.zoom;
            ctx.setLineDash([5 / this.zoom, 3 / this.zoom]);
            for (const { bounds: [x1, y1, x2, y2] } of roomPlan.preview ?? []) {
                const [left, top] = xy({ x: x1, y: y1 });
                ctx.strokeRect(left, top, (x2 - x1 + 1) * w, (y2 - y1 + 1) * h);
            }
            ctx.restore();
        }
        ctx.lineWidth = 1 / this.zoom;
        for (const p of points) {
            const [x, y] = xy(p);
            const cell = working(p);
            if (visible.grid && Math.min(w, h) * this.zoom >= 8) {
                ctx.strokeStyle = "#80939b35";
                ctx.strokeRect(x, y, w, h);
            }
            if (visible.annotations && Math.min(w, h) * this.zoom >= 7 && (cell?.locked || cell?.warnings.length)) {
                const size = Math.min(w * .26, h * .26, 4 / this.zoom);
                ctx.fillStyle = cell.locked ? "#ff988bba" : "#ffd08d85";
                ctx.beginPath();
                ctx.moveTo(x, y);
                ctx.lineTo(x + size, y);
                ctx.lineTo(x, y + size);
                ctx.fill();
            }
            const owner = visible.placements && cell?.placements.length ? editor.owner(p) : undefined;
            if (owner && cell?.placements.some(placement => placementMarker(placement, owner))) {
                const radius = Math.min(Math.min(w, h) * .16, 3 / this.zoom);
                ctx.fillStyle = "#061e2c";
                ctx.beginPath();
                ctx.arc(x + w * .74, y + h * .73, radius, 0, 2 * Math.PI);
                ctx.fill();
                ctx.strokeStyle = "#8cdaff";
                ctx.stroke();
            }
            if (highlight && overlay.has(pointKey(p))) {
                ctx.fillStyle = "#e1a1ff60";
                ctx.fillRect(x, y, w, h);
            }
        }
        if (editor.segments.length > 1) {
            editor.segments.forEach((part, index) => {
                const doc = editor.documents.get(part.key)!;
                ctx.strokeStyle = index === segment ? "#a9efd1" : "#76b6c3";
                ctx.lineWidth = (index === segment ? 2 : 1.25) / this.zoom;
                ctx.strokeRect(...xy(part), doc.width * w, doc.height * h);
            });
        }
        ctx.fillStyle = "#a9efd166";
        for (const point of gesture) ctx.fillRect(...xy(point), w, h);
        if (checkpoint) {
            ctx.fillStyle = "#76d8c058";
            for (const point of checkpoint.cells) ctx.fillRect(...xy(point), w, h);
            if (checkpoint.area) {
                const [x1, y1, x2, y2] = checkpoint.area;
                const frame = [...xy({ x: x1, y: y1 }), (x2 - x1 + 1) * w, (y2 - y1 + 1) * h] as const;
                ctx.fillRect(...frame);
                ctx.strokeStyle = "#a9efd1";
                ctx.lineWidth = 2 / this.zoom;
                ctx.strokeRect(...frame);
            }
        }
        ctx.strokeStyle = "#a9efd1";
        ctx.lineWidth = 2 / this.zoom;
        if (selection) {
            const [x1, y1, x2, y2] = selection;
            ctx.fillStyle = "#a9efd12d";
            ctx.fillRect(...xy({ x: x1, y: y1 }), (x2 - x1 + 1) * w, (y2 - y1 + 1) * h);
            ctx.strokeRect(...xy({ x: x1, y: y1 }), (x2 - x1 + 1) * w, (y2 - y1 + 1) * h);
        }
        if (focused) ctx.strokeRect(...xy(focused), w, h);
        if (hover) {
            ctx.strokeStyle = "#fff";
            ctx.lineWidth = 1 / this.zoom;
            ctx.strokeRect(...xy(hover), w, h);
        }
    }
}
