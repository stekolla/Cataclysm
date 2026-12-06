import { create } from "./dom";
import { type GeneratedMap, MAX_EXPORT_BYTES, OMT_SIZE, type Position } from "./generated";

type Event = {
    sequence: number;
    position: Position;
    category: string;
    value: string;
    previous?: string;
    operation?: string;
    source_path?: string;
    source_offset?: number;
    palette?: string;
    symbol?: string;
    group?: string;
    mapgen?: string[];
    offset?: number[];
    rotation?: number;
    nested_rotation?: number;
    count?: number;
    charges?: number;
    storage?: string;
    container?: string;
};
type Trace = {
    generation: Record<string, unknown>;
    artifact?: Record<string, unknown>;
    byPosition: Map<string, Event[]>;
    dropped: number;
};

const categories = ["terrain", "furniture", "loot", "encounters"];
const record = (value: unknown): value is Record<string, unknown> =>
    !!value && typeof value === "object" && !Array.isArray(value);
const integer = (value: unknown): value is number => typeof value === "number" && Number.isSafeInteger(value);
const coordinate = (value: unknown): value is Position =>
    Array.isArray(value) && value.length === 3 && value.every(integer);
const shortString = (value: unknown): value is string => typeof value === "string" && value.length <= 4096;

export function parseTrace(source: string): Trace {
    if (source.length > MAX_EXPORT_BYTES) throw new Error("Trace exceeds 32 MiB.");
    const raw: unknown = JSON.parse(source);
    if (
        !record(raw) || raw.format_version !== 1 || !record(raw.generation)
        || !coordinate(raw.generation.origin) || !integer(raw.dropped) || raw.dropped < 0
        || !Array.isArray(raw.events) || raw.events.length > 20_000
    ) {
        throw new Error("Expected a version 1 mapgen trace of at most 20,000 events.");
    }
    const byPosition = new Map<string, Event[]>();
    let lastSequence = 0;
    for (const event of raw.events as unknown[]) {
        if (
            !record(event) || !coordinate(event.position) || !integer(event.sequence) || event.sequence <= lastSequence
            || !shortString(event.category) || !categories.includes(event.category) || !shortString(event.value)
            || ["previous", "operation", "source_path", "palette", "symbol", "group", "storage", "container"].some(
                field => event[field] !== undefined && !shortString(event[field])
            )
            || ["source_offset", "rotation", "nested_rotation", "count", "charges"].some(field =>
                event[field] !== undefined && !integer(event[field])
            )
            || (event.mapgen !== undefined
                && (!Array.isArray(event.mapgen) || event.mapgen.length > 16 || !event.mapgen.every(shortString)))
            || (event.offset !== undefined
                && (!Array.isArray(event.offset) || event.offset.length !== 2 || !event.offset.every(integer)))
        ) {
            throw new Error("Invalid or out-of-order mapgen trace event.");
        }
        lastSequence = event.sequence;
        const key = event.position.join(",");
        const events = byPosition.get(key) ?? [];
        if (!events.length) byPosition.set(key, events);
        events.push(event as Event);
    }
    const artifact = record(raw.artifact_identity) ? raw.artifact_identity : undefined;
    return { generation: raw.generation, artifact, byPosition, dropped: raw.dropped };
}

export function matchesTrace(map: GeneratedMap, trace: Trace): boolean {
    const a = map.generation;
    const b = trace.generation;
    if (!map.origin || !coordinate(b.origin) || !map.origin.every((n, i) => n === (b.origin as Position)[i])) {
        return false;
    }
    if (
        ["location", "mode", "runtime", "dimension", "revision", "seed", "rotation", "turn"].some(field =>
            a[field] !== b[field]
        )
    ) {
        return false;
    }
    for (
        const [component, field] of [["native_inspector", "artifact_fingerprint"], ["game_data", "input_fingerprint"]]
    ) {
        const left = map.artifact?.[component];
        const right = trace.artifact?.[component];
        if (record(left) && record(right) && left[field] !== right[field]) return false;
    }
    const aSettings = a.settings;
    const bSettings = b.settings;
    return record(aSettings) && record(bSettings)
        && Object.keys(aSettings).length === Object.keys(bSettings).length
        && Object.entries(aSettings).every(([key, value]) => bSettings[key] === value);
}

export function reproduceTrace(map: GeneratedMap, [x, y, z]: Position): string | undefined {
    const { location, mode, rotation, seed, runtime } = map.generation;
    if (
        mode !== "forced" || runtime !== "native" || typeof location !== "string" || !map.origin
        || !integer(seed) || !integer(rotation)
    ) return;
    const [ox, oy, oz] = map.origin;
    const quotedId = `'${location.replaceAll("'", "'\\''")}'`;
    return `./game-inspect explain ${quotedId} --seed ${seed} --rotation ${rotation} --at=${x - ox * OMT_SIZE},${
        y - oy * OMT_SIZE
    },${z - oz}`;
}

function eventDescription(event: Event): string {
    const {
        category,
        previous,
        value,
        operation,
        mapgen,
        palette,
        symbol,
        source_path,
        source_offset,
        group,
        offset,
        rotation,
        nested_rotation,
        count,
        charges,
        storage,
        container,
    } = event;
    return [
        `${category}: ${previous === undefined ? value : `${previous} → ${value}`} ${
            count === undefined ? "" : `× ${count}`
        }`.trim(),
        operation,
        mapgen?.join(" → "),
        palette && `palette ${palette}`,
        symbol === undefined ? undefined : `symbol ${JSON.stringify(symbol)}`,
        source_path && `${source_path}${source_offset === undefined ? "" : ` (byte ${source_offset})`}`,
        group && `group ${group}`,
        offset && `offset ${offset.join(",")}`,
        nested_rotation && `nested rotation ${nested_rotation}°`,
        rotation && `later rotation ${rotation}°`,
        charges === undefined ? undefined : `${charges} charges`,
        storage && (container ? `${storage}: ${container}` : storage),
    ].filter(Boolean).join(" · ");
}

export function provenanceDetails(map: GeneratedMap, at: Position, trace?: Trace): HTMLElement | undefined {
    const events = trace?.byPosition.get(at.join(",")) ?? [];
    const reproduce = reproduceTrace(map, at);
    if (!trace && !reproduce) return;
    const section = create("section");
    section.append(create("h4", "Generation history"));
    if (trace) {
        section.append(
            create(
                "p",
                [
                    events.length
                        ? "Recorded operations (partial attribution)."
                        : "No recorded operations for this square.",
                    trace.dropped ? `${trace.dropped} events dropped at the capture limit.` : "",
                ].filter(Boolean).join(" "),
            ),
        );
        if (events.length) {
            const list = create("ol");
            for (const event of events.slice(0, 100)) {
                const line = create("li", eventDescription(event));
                line.value = event.sequence;
                list.append(line);
            }
            section.append(list);
            if (events.length > 100) {
                section.append(create("p", `${events.length - 100} further events in the trace file.`));
            }
        }
    }
    if (!events.length && reproduce) section.append(create("code", reproduce));
    return section;
}
