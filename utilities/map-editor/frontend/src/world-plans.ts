import { get, post } from "./api";
import { create, el, errMessage, input, onChange, option, select, show, text } from "./dom";

type Template = {
    plan: { kind: "world-plan"; template: string };
    purpose: string;
    limitation?: string;
    connections?: string[];
    city_distance?: [number, number];
    extend?: string[];
    shared?: Record<string, [number, number]>;
    weights?: Record<string, number>;
    rotate?: boolean;
};
type Preview = {
    capture: unknown;
    special: unknown;
    sample: {
        segments: number;
        aligned_seams?: number;
        physical_checks?: number;
        water_segments?: number;
        connected_underground?: number;
    };
};

function save(id: string, filename: string, content: unknown) {
    el(id).onclick = () => {
        const link = create("a");
        link.href = URL.createObjectURL(new Blob([JSON.stringify(content, null, 2)], { type: "application/json" }));
        link.download = filename;
        link.click();
        setTimeout(() => URL.revokeObjectURL(link.href), 1000);
    };
}

export function worldPlans(open: (file: File) => Promise<void>) {
    const choices = select("world-template");
    const form = el<HTMLFormElement>("world-form");
    const fields = el<HTMLFieldSetElement>("world-options");
    const parameters = el("world-parameters");
    let catalog: Template[] = [];
    let loading = false;

    function parameter(group: string, name: string, title: string, min: number, max: number, parent = parameters) {
        const label = create("label", title);
        const field = create("input");
        field.type = "number";
        field.min = String(min);
        field.max = String(max);
        field.placeholder = `Default · ${min}–${max}`;
        field.dataset.group = group;
        field.name = name;
        label.append(field);
        parent.append(label);
    }

    function choose() {
        const row = catalog[choices.selectedIndex];
        if (!row) return;
        input("world-id").value = "draft_" + row.plan.template.toLowerCase().replace(/[^a-z0-9_]/g, "_");
        text("world-purpose", [row.purpose, row.limitation].filter(Boolean).join(" "));
        parameters.replaceChildren();
        if (row.city_distance) {
            parameter(
                "distance",
                "min_city_distance",
                "Minimum distance from town (tiles)",
                row.city_distance[0],
                Math.min(180, row.city_distance[1]),
            );
        }
        for (const name of row.connections ?? []) {
            const label = create("label", `Require existing ${name.replaceAll("_", " ")}`);
            label.className = "world-connection";
            const field = create("input");
            field.type = "checkbox";
            field.name = name;
            label.prepend(field);
            parameters.append(label);
        }
        for (const name of row.extend ?? []) {
            parameter("extend", name, `Extra tiles per ${name.replaceAll("_", " ")} approach`, 1, 6);
        }
        for (const [name, bounds] of Object.entries(row.shared ?? {})) {
            if (Array.isArray(bounds) && bounds[1] > bounds[0]) {
                parameter("shared", name, `Fixed ${name}`, bounds[0], bounds[1]);
            }
        }
        if (row.weights && Object.keys(row.weights).length) {
            const details = create("details");
            details.append(create("summary", "Adjust piece weights"));
            for (const [name, weight] of Object.entries(row.weights)) {
                const [phase, piece] = name.split("/");
                parameter(
                    "weights",
                    name,
                    `Phase ${phase} · ${piece.replaceAll("_", " ")} (normally ${weight})`,
                    1,
                    10000,
                    details,
                );
            }
            parameters.append(details);
        }
        select("world-rotation").disabled = row.rotate === false;
        select("world-rotation").value = "0";
    }

    el<HTMLDetailsElement>("world-plans").addEventListener("toggle", async () => {
        if (loading || catalog.length) return;
        loading = true;
        try {
            catalog = await get<Template[]>("world");
            choices.replaceChildren(
                ...catalog.map(row => option(row.plan.template.replaceAll("_", " "), row.plan.template)),
            );
            choose();
            fields.disabled = !catalog.length;
            text("world-status", "");
        } catch (error) {
            text("world-status", errMessage(error));
        } finally {
            loading = false;
        }
    });
    onChange("world-template", choose);
    form.addEventListener("input", () => {
        show("world-downloads", false);
        text("world-status", "");
    });
    form.addEventListener("submit", async event => {
        event.preventDefault();
        const id = input("world-id").value;
        const settings: Record<string, Record<string, number>> = {};
        const existing: string[] = [];
        for (const field of parameters.querySelectorAll("input")) {
            if (field.type === "checkbox") {
                if (field.checked) existing.push(field.name);
            } else if (field.value) {
                (settings[field.dataset.group!] ??= {})[field.name] = field.valueAsNumber;
            }
        }
        const { distance, ...groups } = settings;
        const plan = {
            ...catalog[choices.selectedIndex].plan,
            ...groups,
            ...distance,
            ...(existing.length ? { require_existing: existing } : {}),
        };
        fields.disabled = true;
        show("world-downloads", false);
        text("world-status", "Generating in isolated game data…");
        try {
            const { capture, special, sample } = await post<Preview>("world/preview", {
                plan,
                id,
                seed: input("world-seed").valueAsNumber,
                rotation: Number(select("world-rotation").value),
            });
            await open(new File([JSON.stringify(capture)], `${id}.json`));
            const detail = sample.aligned_seams
                ? `${sample.aligned_seams} internal seams connected`
                : sample.water_segments
                ? "Continuous water"
                : sample.physical_checks
                ? `${sample.physical_checks} physical checks passed`
                : `${sample.connected_underground} underground tiles reachable`;
            text("world-status", `${sample.segments} tiles · ${detail}`);
            save("world-plan", `${id}.plan.json`, plan);
            save("world-native", `${id}.special.json`, [special]);
            save("world-map", `${id}.capture.json`, capture);
            show("world-downloads", true);
        } catch (error) {
            text("world-status", errMessage(error));
        } finally {
            fields.disabled = false;
        }
    });
}
