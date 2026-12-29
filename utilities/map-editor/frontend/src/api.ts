export type Layer = "terrain" | "furniture";
export type Point = { x: number; y: number };
export type Bounds = [number, number, number, number];
export type CellChange = Point & { terrain?: string; furniture?: string | null };
export type Placement = { kind: string; index?: number; data: Record<string, unknown> };
export type PlacementChange = { kind: string; index?: number; data?: Record<string, unknown> };
export type Cell = {
    visual?: {
        access?: "sealed" | "adjacent" | "exposed";
        item?: string;
        sprite?: string;
        fallback?: string;
        multiple?: boolean;
        part?: string;
        state?: "broken" | "open" | "intact";
        direction?: number;
    };
    terrain: string | null;
    furniture: string | null;
    symbol: string;
    placements: Placement[];
    warnings: string[];
    locked?: string;
};
export type MapEntry = { key: string; id: string; ids: string[]; kind: string; file: string; index: number };
export type MapDocument = MapEntry & {
    revision: string;
    width: number;
    height: number;
    cells: Cell[][];
    warnings: string[];
    placements: Placement[];
    metadata: Record<string, unknown>;
};
export type Save = { key: string; revision: string; changes: CellChange[]; placement_changes?: PlacementChange[] };
export type Tile = {
    id: string;
    layer: Layer;
    name: string;
    description: string;
    flags: string[];
    connect_groups: string[];
    connects_to: string[];
    parent?: string;
};
export type TilesetEntry = { id: string; name: string };
export type Location = { id: string; floors: number[] };
export type Segment = Point & { key: string; label: string };
export type Floor = { segments: Segment[]; warnings: string[] };
export type Preview = { changes: CellChange[]; warnings: string[] };
export type Message = { role: "user" | "assistant"; content: string };
export type Scope = "read" | "selection" | "map";
export type AssistantRequest = Omit<Save, "placement_changes"> & {
    selection: Bounds | null;
    scope: Scope;
    messages: Message[];
    draft?: CellChange[];
    image?: string;
};
export type AssistantEvent = { type: "text"; text: string } | { type: "usage"; input: number; output: number } | {
    type: "proposal";
    changes: CellChange[];
} | { type: "error"; message: string };

async function response(path: string, options?: RequestInit) {
    const result = await fetch(`/api/${path}`, options);
    if (!result.ok) {
        const detail = await result.text();
        let message = detail;
        try {
            const parsed = JSON.parse(detail);
            message = parsed.detail ?? parsed.message ?? detail;
        } catch {
            // Non-JSON errors can be returned by the local server or proxy.
        }
        throw new Error(`${result.status}: ${typeof message === "string" ? message : JSON.stringify(message)}`);
    }
    return result;
}

export async function get<T>(
    path: string,
    params: Record<string, string | number> = {},
    signal?: AbortSignal,
): Promise<T> {
    const query = new URLSearchParams(Object.entries(params).map(([key, value]) => [key, String(value)]));
    return (await response(`${path}${query.size ? `?${query}` : ""}`, { signal })).json();
}

function json(body: unknown, signal?: AbortSignal): RequestInit {
    return { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body), signal };
}

export async function post<T>(path: string, data: unknown = {}): Promise<T> {
    return (await response(path, json(data))).json();
}

export async function assistant(body: AssistantRequest, signal: AbortSignal, onEvent: (event: AssistantEvent) => void) {
    const result = await response("assistant", json(body, signal));
    const reader = result.body?.getReader();
    if (!reader) throw new Error("No assistant response stream.");
    const decoder = new TextDecoder();
    let pending = "";
    try {
        while (true) {
            const { value, done } = await reader.read();
            pending += decoder.decode(value, { stream: !done });
            const lines = pending.split("\n");
            pending = lines.pop()!;
            for (const line of lines) {
                if (line.trim()) onEvent(JSON.parse(line));
            }
            if (done) break;
        }
        if (pending.trim()) onEvent(JSON.parse(pending));
    } finally {
        await reader.cancel().catch(() => {});
        reader.releaseLock();
    }
}
