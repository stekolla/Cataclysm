import { type Bounds, type CellChange, type Floor, get, type MapDocument, post } from "./api";
import { area, click, create, el, enabled, errMessage, input, onInput, onSubmit, result, show, text } from "./dom";

type ContextHint = { id: string; z: number; bounds: Bounds | null };
type SourceSelection = { id: string; key: string | null; bounds: Bounds };
type Position = [number, number, number];
type RoomOption = { seed: Position; bounds: Bounds; reason: string };
type MapPlacement = { asset: string; at: Position; rotation: number; bounds: Bounds };
type FloorPlate = {
    seed: Position;
    within_scope_bounds: Bounds;
    scoped_cells: number;
    unoccupied_tiles: number;
    door_tiles: Position[];
    open_connections: Position[];
    door_cell_count?: number;
    open_connection_count?: number;
    protected_approaches: number;
    existing_furniture?: [string, number][];
    site_roles?: Record<string, Position[]>;
    assigned_in_this_area: string[];
    authored_fit?: {
        placements?: [string, string, Position, number][];
        other_fitting_activities?: string[];
        search_limited?: string[];
        unavailable?: string;
    };
};
export type MapSpace = {
    name: string;
    purpose: string;
    z: number;
    bounds: Bounds;
    workgroups: number;
    templates?: string[];
    fallback_groups?: number;
    fit?: "pending" | "failed" | null;
    reason?: string | null;
    choices?: RoomOption[];
    preview?: MapPlacement[];
};
export const spaceLabel = ({ name }: MapSpace) => name.charAt(0).toUpperCase() + name.slice(1).replaceAll("_", " ");
export type MapCheckpoint = { id: string; floors: number[]; focus_floor: number; label: string; spaces?: MapSpace[] };
export type RoomPlan = {
    rooms: { name: string; cells: [number, number][] }[];
    approaches: [number, number][];
    preview?: MapPlacement[];
};
export type DraftFloor = Floor & {
    docs: MapDocument[];
    version: number;
    changed?: [number, number][];
    focus?: Bounds | null;
    room_plan?: RoomPlan;
};
type TimelineEntry = {
    id: string;
    kind: "user" | "reply" | "activity" | "result" | "problem";
    text: string;
    view: MapCheckpoint | null;
    details: string[];
    context?: string | null;
};
type ManualCell = Omit<CellChange, "x" | "y"> & { at: [number, number, number] };
type WorkReport = { stage: string; action: string; elapsed: number; steps: string[]; stopping: boolean };
export type LocationDraft = {
    id: string;
    content_id: string | null;
    title: string;
    status: "paused" | "running" | "failed" | "ready" | "saved";
    stage: string;
    version: number;
    floors: number[];
    completed: string[];
    issues: { code: string; message: string }[];
    fixture_choices?: string[];
    findings: { region: string; problem: string; blocking: boolean }[];
    evidence: string[];
    input_tokens: number;
    output_tokens: number;
    calls: number;
    seconds: number;
    protected_edits: number;
    target: boolean;
    has_layout: boolean;
    timeline?: TimelineEntry[];
    spaces?: MapSpace[];
    floor_survey?: FloorPlate[];
    pinned_rooms?: string[];
    work?: WorkReport | null;
    approach?: string | null;
    references?: string[];
    scope?: { id: string; z: number; bounds: Bounds; preserve_architecture: boolean } | null;
};

type EditorConnection = {
    canLeave: () => boolean;
    dirty: () => boolean;
    blocked: () => boolean;
    hasProvider: () => boolean | undefined;
    contextHint: () => ContextHint | undefined;
    sourceSelection: () => SourceSelection | undefined;
    changed: () => void;
    preview: (draft: LocationDraft | undefined, z?: number, checkpoint?: MapCheckpoint) => Promise<void>;
    focusSpace: (space: Pick<MapSpace, "z" | "bounds">, attach: boolean) => void;
    roomPlanVisible: () => boolean | undefined;
    toggleRoomPlan: () => void;
    manual: () => ManualCell[];
    saved: (draft: LocationDraft) => Promise<void>;
};

const stageLabels: Record<string, string> = {
    intent: "Finding the relevant locations and editing scope",
    program: "Planning and fitting the location",
    redevelop: "Mapping rooms and approaches in the existing shell",
    fit_existing: "Fitting furnishings to the room plan",
    fit_program: "Fitting the approved room program",
    semantic_review: "Checking the design against your brief",
    local_edit: "Checking which changes can fit",
    concept: "Planning the location",
    architecture: "Designing the layout",
    furnishing: "Furnishing functional spaces",
    storytelling: "Adding environmental details",
    gameplay: "Placing gameplay and population",
    review: "Reviewing the design",
    compile: "Validating in the game engine",
    revision: "Identifying what should change",
    conversation: "Looking at your message and the current design",
};

const LAST_DESIGN = "cataclysm-map-editor-design";

function rememberedDesign(id?: string | null) {
    try {
        if (id === undefined) return localStorage.getItem(LAST_DESIGN);
        if (id === null) localStorage.removeItem(LAST_DESIGN);
        else localStorage.setItem(LAST_DESIGN, id);
    } catch {
        // Opening a saved conversation does not depend on browser storage.
    }
    return null;
}

export class GenerationPanel {
    current?: LocationDraft;
    historical?: { entry: string; view: MapCheckpoint };
    private drafts: LocationDraft[] = [];
    private timer?: ReturnType<typeof setTimeout>;
    private busy = false;
    private draftOptions = "";
    private renderedThread?: string;
    private renderedEntries: string[] = [];
    private stopping = false;
    private submitting = false;
    private statusLost = false;
    private workSteps = "";
    private renderedSpaces = "";
    private pinOptions = "";

    get pending() {
        return this.busy;
    }

    constructor(private editor: EditorConnection) {
        onInput("generation-draft-query", () => this.render());
        onInput("generation-message", () => this.renderControls());
        onSubmit("generation-form", () => this.run(() => this.send()));
        area("generation-message").addEventListener("keydown", event => {
            if (event.key !== "Enter" || event.shiftKey || event.isComposing) return;
            event.preventDefault();
            if (!el<HTMLButtonElement>("generation-send").disabled) this.run(() => this.send());
        });
        el("generation-thread").addEventListener("scroll", () => this.updateScrollButton());
        click("generation-scroll-latest", () => this.scrollToLatest());
        click("generation-current-map", () => this.run(() => this.returnToCurrent()));
        click("generation-cancel", () =>
            this.run(async () => {
                this.stopping = true;
                this.renderWork();
                try {
                    await this.action("cancel");
                } catch (error) {
                    this.stopping = false;
                    throw error;
                }
            }));
        click("generation-resume", () => this.run(() => this.resumeFromButton()));
        click("generation-pin-apply", () => this.run(() => this.pinRoom()));
        el("generation-pin-room").addEventListener("change", () => this.renderControls());
        click("generation-room-plan", () => this.editor.toggleRoomPlan());
        click("generation-save", () => this.saveCurrent());
        click("generation-new", () =>
            this.run(async () => {
                if (!this.editor.canLeave()) return;
                await this.set(undefined);
                this.closeDesigns();
                this.focusEntry();
            }));
        click("generation-unlock", () =>
            this.run(async () => {
                if (window.confirm("Allow future revisions to replace manually edited cells?")) {
                    await this.action("unlock");
                }
            }));
        click("generation-discard", () =>
            this.run(async () => {
                if (this.current && window.confirm("Discard this local draft and its checkpoints?")) {
                    await post(`generation/${this.current.id}/discard`, { version: this.current.version });
                    await this.refresh();
                    await this.set(undefined);
                    this.closeDesigns();
                    this.focusEntry();
                }
            }));
        this.render();
    }

    initialize() {
        this.run(async () => {
            await this.refresh();
            const id = rememberedDesign();
            if (id && this.drafts.some(draft => draft.id === id)) {
                await this.set(await get<LocationDraft>(`generation/${id}`));
            }
        });
    }

    private focusEntry() {
        if (this.current?.status === "saved" || this.editor.hasProvider() === false) {
            el("generation-thread").focus();
        } else el("generation-message").focus();
    }

    private closeDesigns() {
        el<HTMLDetailsElement>("generation-history").open = false;
        input("generation-draft-query").value = "";
        this.renderDesigns();
    }

    private run(work: () => Promise<unknown>) {
        if (this.busy) return;
        this.busy = true;
        text("generation-error", "");
        this.editor.changed();
        void work().catch(error => text("generation-error", errMessage(error))).finally(() => {
            this.busy = false;
            this.editor.changed();
            this.poll();
        });
    }

    private async refresh() {
        this.drafts = await get<LocationDraft[]>("generation");
        this.render();
    }

    private async send() {
        this.submitting = true;
        this.renderWork();
        try {
            await this.sendMessage();
        } finally {
            this.submitting = false;
        }
    }

    private async sendMessage() {
        const composer = area("generation-message");
        const message = composer.value.trim();
        if (message.length < 3 || this.editor.blocked()) return;
        const hint = this.editor.contextHint();
        if (this.current) {
            if (this.editor.dirty()) await this.checkpoint();
            const floors = this.historical?.view.floors ?? this.current.floors;
            const focus = hint && floors.includes(hint.z) ? { z: hint.z, bounds: hint.bounds } : undefined;
            await this.action("message", { message, focus, checkpoint: this.historical?.view.id });
        } else {
            if (this.editor.dirty()) throw new Error("Save or undo the source map edits before starting a design.");
            if (!this.editor.canLeave()) return;
            const selected = this.editor.sourceSelection();
            if (selected?.key === null) {
                throw new Error("Open the location containing these segments before designing an area.");
            }
            await this.set(
                await post<LocationDraft>("generation", {
                    brief: message,
                    target: hint?.bounds ? hint : undefined,
                    context_hint: hint?.bounds ? undefined : hint,
                    map_selection: selected ? { key: selected.key, bounds: selected.bounds } : undefined,
                    provider_consent: true,
                }),
                false,
                true,
            );
        }
        if (composer.value.trim() === message) composer.value = "";
    }

    async data(z: number, id = this.current?.id, checkpoint?: string) {
        if (!id) throw new Error("No draft is open.");
        return get<DraftFloor>(`generation/${id}/floor`, checkpoint ? { z, checkpoint } : { z });
    }

    goToFloor(z: number) {
        this.run(async () => {
            if (this.editor.dirty()) await this.checkpoint();
            if (this.current) await this.editor.preview(this.current, z, this.historical?.view);
        });
    }

    async returnToCurrent() {
        if (!this.historical || !this.current) return;
        const historical = this.historical;
        this.historical = undefined;
        try {
            await this.editor.preview(this.current, historical.view.focus_floor);
            this.focusEntry();
        } catch (error) {
            this.historical = historical;
            throw error;
        } finally {
            this.render();
        }
    }

    private async openCheckpoint(item: TimelineEntry) {
        if (!this.current || !item.view || this.editor.blocked()) return;
        if (this.editor.dirty()) await this.checkpoint();
        const previous = this.historical;
        this.historical = { entry: item.id, view: item.view };
        try {
            await this.editor.preview(this.current, item.view.focus_floor, item.view);
        } catch (error) {
            this.historical = previous;
            throw error;
        }
    }

    private spaces() {
        return (this.historical ? this.historical.view.spaces : this.current?.spaces) ?? [];
    }

    selectedSpace() {
        const hint = this.editor.contextHint();
        const bounds = hint?.bounds;
        return hint && bounds
            ? this.spaces().find(space => space.z === hint.z && space.bounds.every((value, i) => value === bounds[i]))
            : undefined;
    }

    private async openSpace(space: Pick<MapSpace, "z" | "bounds">, attach = true) {
        if (!this.current || this.editor.blocked()) return;
        if (this.editor.contextHint()?.z !== space.z) {
            if (this.editor.dirty()) await this.checkpoint();
            await this.editor.preview(this.current, space.z, this.historical?.view);
        }
        this.editor.focusSpace(space, attach);
    }

    private async action(action: string, fields: Record<string, unknown> = {}) {
        if (!this.current) throw new Error("Open a draft first.");
        await this.set(
            await post<LocationDraft>(`generation/${this.current.id}/${action}`, {
                version: this.current.version,
                ...fields,
            }),
        );
    }

    private async checkpoint() {
        const changes = this.editor.manual();
        if (!changes.length) throw new Error("There are no staged cell edits.");
        await this.action("manual", { changes });
    }

    private async resume() {
        if (this.editor.dirty()) await this.checkpoint();
        await this.action("resume");
    }

    private async resumeFromButton() {
        const rooms = this.current?.fixture_choices ?? [];
        if (!rooms.length) {
            await this.resume();
        } else if (window.confirm(`Try compact furnishings for ${rooms.join(", ")} if no authored layout fits?`)) {
            await this.action("resume", { accept_fixtures: true });
        }
    }

    private async pinRoom() {
        const hint = this.editor.contextHint();
        const room = el<HTMLSelectElement>("generation-pin-room");
        if (!hint?.bounds || !room.value) throw new Error("Select an area and a room to pin there.");
        const focus = { z: hint.z, bounds: hint.bounds };
        const name = room.value;
        if (this.editor.dirty()) await this.checkpoint();
        await this.action("pin-room", { room: name, focus });
        room.value = "";
        this.renderControls();
    }

    private async chooseRoom(space: MapSpace, choice: RoomOption) {
        if (this.historical || this.current?.status === "running" || this.editor.blocked()) return;
        if (this.editor.dirty()) await this.checkpoint();
        await this.action("pin-room", {
            room: space.name,
            focus: { z: choice.seed[2], bounds: choice.bounds },
            surveyed_seed: choice.seed,
        });
        await this.openSpace({ z: choice.seed[2], bounds: choice.bounds }, false);
    }

    saveCurrent() {
        this.run(async () => {
            if (this.historical || this.editor.blocked() || this.current?.status === "running") return;
            if (this.editor.dirty()) {
                await this.resume();
                return;
            }
            await this.save();
        });
    }

    private async save() {
        const current = this.current;
        if (!current || current.status !== "ready" || this.historical) {
            throw new Error("Open the current validated map before saving.");
        }
        if (
            !window.confirm(
                current.target
                    ? `Save changes back to ${current.content_id}${current.scope ? `, floor ${current.scope.z}` : ""}?`
                    : `Register ${current.content_id} in the checkout as ordinary game JSON?`,
            )
        ) return;
        const saved = await post<LocationDraft>(`generation/${current.id}/save`, {
            version: current.version,
            confirm_source: current.target,
        });
        await this.set(saved);
        await this.editor.saved(saved);
    }

    detach() {
        this.current = undefined;
        this.historical = undefined;
        this.stopping = false;
        this.statusLost = false;
        rememberedDesign(null);
        clearTimeout(this.timer);
        this.editor.changed();
    }

    private async set(next?: LocationDraft, polling = false, keepSource = false) {
        const old = this.current;
        const changedDesign = old?.id !== next?.id;
        if (changedDesign) this.historical = undefined;
        if (changedDesign || next?.status !== "running") this.stopping = false;
        this.statusLost = false;
        this.current = next;
        rememberedDesign(next?.id ?? null);
        if (next) this.drafts = [next, ...this.drafts.filter(draft => draft.id !== next.id)];
        this.editor.changed();
        const latestMap = (draft?: LocationDraft) =>
            draft?.timeline?.reduce<string | undefined>((last, item) => item.view?.id ?? last, undefined);
        if (
            !this.historical
            && (!keepSource || !!next?.floors.length)
            && (changedDesign || old?.has_layout !== next?.has_layout || latestMap(old) !== latestMap(next)
                || old?.floors.join() !== next?.floors.join()
                || (next?.status === "saved" && old?.status !== "saved")
                || (next && !next.timeline && (!polling || old?.stage !== next.stage || old?.status !== next.status)))
        ) await this.editor.preview(next);
        this.poll();
    }

    private poll() {
        clearTimeout(this.timer);
        if (this.current?.status !== "running") return;
        const id = this.current.id;
        this.timer = setTimeout(async () => {
            if (this.busy) return;
            try {
                const next = await get<LocationDraft>(`generation/${id}`, {}, AbortSignal.timeout(5000)).catch(() => {
                    if (!this.busy && this.current?.id === id && this.current.status === "running") {
                        this.statusLost = true;
                        this.renderWork();
                    }
                });
                if (next && !this.busy && this.current?.id === id) await this.set(next, true);
            } catch (error) {
                if (this.current?.id === id) text("generation-error", errMessage(error));
            } finally {
                this.poll();
            }
        }, 1000);
    }

    render() {
        this.renderDesigns();
        this.renderThread();
        this.renderControls();
        this.renderWork();
        this.renderSpaces();
    }

    private renderSpaces() {
        const spaces = this.spaces();
        const pinned = this.historical ? [] : this.current?.pinned_rooms ?? [];
        const survey = this.historical ? [] : this.current?.floor_survey ?? [];
        const key = JSON.stringify([this.current?.id, this.historical?.view.id, spaces, pinned, survey]);
        if (key !== this.renderedSpaces) {
            this.renderedSpaces = key;
            const buttons = spaces.map(space => {
                const label = spaceLabel(space);
                const note = space.fit === "failed" ? " · Needs a fit" : pinned.includes(space.name) ? " · Pinned" : "";
                const button = create("button", `⌖ ${label}${note}`);
                button.type = "button";
                button.setAttribute("aria-label", `Locate ${label} on floor ${space.z}`);
                button.title = [
                    space.purpose,
                    `Floor ${space.z}`,
                    space.fit === "pending" ? "Awaiting furnishing" : "",
                    space.fit === "failed" ? "Could not furnish" : "",
                    ...(space.templates ?? []),
                    space.fallback_groups ? `${space.fallback_groups} compact fixture group(s)` : "",
                ].filter(Boolean).join(" · ");
                button.addEventListener("click", () => this.run(() => this.openSpace(space)));
                if (!space.reason && !space.preview?.length && !space.choices?.length) return button;
                const card = create("div");
                card.className = "space-evidence";
                card.append(button);
                if (space.reason && !space.choices?.length) card.append(create("p", space.reason));
                if (space.choices?.length) {
                    card.append(create("p", "Choose an area before fitting furnishings."));
                    for (const [index, choice] of space.choices.entries()) {
                        const locate = this.locator(`Locate option ${index + 1}`, choice.seed[2], choice.bounds);
                        const select = create("button", `Use option ${index + 1}`);
                        select.type = "button";
                        select.dataset.roomChoice = "";
                        select.addEventListener("click", () => this.run(() => this.chooseRoom(space, choice)));
                        const row = create("div");
                        row.append(create("p", choice.reason), locate);
                        if (!this.historical) row.append(select);
                        card.append(row);
                    }
                } else {
                    for (const placement of space.preview ?? []) {
                        const [x, y, z] = placement.at;
                        card.append(
                            this.locator(
                                `${placement.asset} · ${x}, ${y} · ${placement.rotation}°`,
                                z,
                                placement.bounds,
                            ),
                        );
                    }
                }
                return card;
            });
            const container = el("generation-space-links");
            container.replaceChildren(...buttons.slice(0, 3));
            if (buttons.length > 3) {
                const more = create("details");
                const rest = create("div");
                rest.className = "space-links";
                rest.append(...buttons.slice(3));
                more.append(create("summary", `${buttons.length - 3} more spaces`), rest);
                container.append(more);
            }
            const floor = el("generation-survey");
            floor.replaceChildren(create("summary", `Floor survey · ${survey.length} areas`));
            for (const plate of survey) {
                const [x, y, z] = plate.seed;
                const entry = create("div");
                entry.className = "space-evidence";
                entry.append(this.locator(`Area at ${x}, ${y}`, z, plate.within_scope_bounds));
                entry.append(
                    create(
                        "p",
                        `${plate.unoccupied_tiles} clear of ${plate.scoped_cells} cells · `
                            + `${plate.door_cell_count ?? plate.door_tiles.length} doorway cells · `
                            + `${plate.open_connection_count ?? plate.open_connections.length} open links · `
                            + `${plate.protected_approaches} approach cells to preserve`,
                    ),
                );
                if (plate.existing_furniture?.length) {
                    const furnishings = plate.existing_furniture.map(([id, count]) =>
                        `${count} ${id.replace(/^f_/, "").replaceAll("_", " ")}`
                    );
                    entry.append(create("p", `Existing furniture: ${furnishings.join(", ")}`));
                }
                for (const [role, positions] of Object.entries(plate.site_roles ?? {})) {
                    for (const [x, y, z] of positions) {
                        entry.append(
                            this.locator(`Authored ${role.replaceAll("_", " ")} · ${x}, ${y}`, z, [x, y, x, y]),
                        );
                    }
                }
                if (plate.assigned_in_this_area.length) {
                    entry.append(create("p", `Assigned: ${plate.assigned_in_this_area.join(", ")}`));
                }
                const fit = plate.authored_fit;
                const fits = [
                    ...(fit?.placements ?? []).map(([activity]) => activity),
                    ...(fit?.other_fitting_activities ?? []),
                ];
                if (fits.length) entry.append(create("p", `One group fits: ${fits.join(", ")}`));
                if (fit?.search_limited?.length) {
                    entry.append(create("p", `Search incomplete: ${fit.search_limited.join(", ")}`));
                }
                if (fit?.unavailable) entry.append(create("p", fit.unavailable));
                floor.append(entry);
            }
        }
        for (
            const button of el("generation-spaces").querySelectorAll<HTMLButtonElement>(
                "button:not(#generation-room-plan)",
            )
        ) {
            button.disabled = this.busy || this.editor.blocked()
                || button.hasAttribute("data-room-choice") && this.current?.status === "running";
        }
        show("generation-spaces", !!spaces.length || !!survey.length);
        show("generation-survey", !!survey.length);
        const overlay = this.editor.roomPlanVisible();
        show("generation-room-plan", overlay !== undefined);
        el("generation-room-plan").setAttribute("aria-pressed", String(overlay === true));
        show("generation-room-legend", overlay === true);
    }

    private locator(label: string, z: number, bounds: Bounds) {
        const button = create("button", label);
        button.type = "button";
        button.addEventListener("click", () => this.run(() => this.openSpace({ z, bounds }, false)));
        return button;
    }

    private updateScrollButton() {
        const thread = el("generation-thread");
        show(
            "generation-scroll-latest",
            thread.clientHeight > 0 && thread.scrollHeight - thread.clientHeight - thread.scrollTop > 45,
        );
    }

    private scrollToLatest() {
        const thread = el("generation-thread");
        thread.scrollTop = thread.scrollHeight;
        this.updateScrollButton();
    }

    private renderDesigns() {
        const draft = this.current;
        const query = input("generation-draft-query").value.trim().toLowerCase();
        const entries = this.drafts.filter(item => item.title.toLowerCase().includes(query));
        const options = JSON.stringify([draft?.id, ...entries.map(item => [item.id, item.title, item.status])]);
        if (options !== this.draftOptions) {
            this.draftOptions = options;
            el("generation-drafts").replaceChildren(...entries.map(item => {
                const detail =
                    ({
                        failed: "Needs attention",
                        ready: "Ready to save",
                        saved: "Saved",
                        running: "Working",
                        paused: "Paused",
                    })[item.status];
                return result(item.title, detail, item.id === draft?.id, () =>
                    this.run(async () => {
                        if (!this.editor.canLeave()) return;
                        await this.set(await get<LocationDraft>(`generation/${item.id}`));
                        this.closeDesigns();
                        this.focusEntry();
                    }));
            }));
        }
        show("generation-history-filter", this.drafts.length > 5);
    }

    private renderThread() {
        const draft = this.current;
        const items = [...draft?.timeline ?? []];
        if (draft && !items.some(item => item.kind !== "user") && draft.has_layout && draft.status !== "running") {
            items.push({
                id: "existing",
                kind: "activity",
                text: "The map shows this design’s last available draft.",
                view: null,
                details: [],
            });
        }
        if (draft?.status === "ready" && !items.some(item => item.kind === "result")) {
            items.push({
                id: "existing-validation",
                kind: "result",
                text: "The draft passed validation. Nothing has been saved to the game.",
                view: null,
                details: draft.evidence,
            });
        }
        if (draft?.status === "failed" && !items.some(item => item.kind === "problem")) {
            const issue = draft.issues[0];
            items.push({
                id: "existing-problem",
                kind: "problem",
                text: issue?.code === "brief" ? issue.message : "I couldn’t finish the last request.",
                view: null,
                details: issue && issue.code !== "brief" ? [issue.message] : [],
            });
        }
        const list = el("generation-timeline");
        const thread = el("generation-thread");
        const sameThread = this.renderedThread === draft?.id;
        const follow = !sameThread || thread.scrollHeight - thread.clientHeight - thread.scrollTop < 45;
        const ids = items.map(item => item.id);
        const common = sameThread && this.renderedEntries.every((id, i) => ids[i] === id);
        if (!common || ids.length !== this.renderedEntries.length) {
            if (!common) list.replaceChildren();
            list.append(...items.slice(common ? this.renderedEntries.length : 0).map(item => this.makeEntry(item)));
            this.renderedThread = draft?.id;
            this.renderedEntries = ids;
            requestAnimationFrame(() => {
                if (follow) this.scrollToLatest();
                else this.updateScrollButton();
            });
        }
        for (const button of list.querySelectorAll<HTMLButtonElement>("[data-checkpoint-entry]")) {
            button.setAttribute("aria-pressed", String(button.dataset.checkpointEntry === this.historical?.entry));
        }
    }

    private renderWork() {
        const draft = this.current;
        if (!draft && !this.submitting) {
            show("generation-work", false);
            return;
        }
        const work = draft?.work;
        const stage = stageLabels[work?.stage ?? draft?.stage ?? ""] ?? "Preparing the draft";
        const issue = draft?.issues[0]?.code;
        const running = draft?.status === "running";
        const fixtureChoice = !!draft?.fixture_choices?.length;
        const stopping = running && (this.stopping || !!work?.stopping);
        const submitting = this.submitting && !running;
        const state = submitting ? "running" : this.statusLost && running ? "offline" : draft?.status;
        let label: string;
        let description: string;
        if (submitting) {
            label = "Sending request";
            description = "Waiting for the editor to start the run.";
        } else if (running) {
            label = this.statusLost ? "Status unavailable" : stopping ? "Stopping…" : stage;
            description = this.statusLost
                ? "Reconnecting to the editor."
                : stopping
                ? "Keeping the last available map."
                : "";
        } else if (draft?.status === "paused") {
            label = issue === "cancelled"
                ? "Stopped"
                : issue === "interrupted"
                ? "Interrupted"
                : draft.stage === "fit_existing"
                ? "Review room assignments"
                : fixtureChoice
                ? "Choose how to furnish the rooms"
                : issue === "manual"
                ? "Direct edits kept"
                : "Paused";
            description = draft.stage === "fit_existing"
                ? this.historical
                    ? "Return to the working draft to fit furnishings."
                    : "Pin a room to the right area or fit the current plan."
                : fixtureChoice
                ? "See why the authored layouts did not fit. Approve compact furnishings or revise the plan."
                : issue === "manual"
                ? "Validate the draft before saving."
                : this.historical
                ? "Return to the working draft to resume."
                : draft.has_layout
                ? "The last draft is still available."
                : "Nothing was saved to the game.";
        } else if (draft?.status === "failed") {
            label = draft.stage === "fit_attention"
                ? "Some rooms need a new plan"
                : issue === "brief"
                ? "Waiting for your answer"
                : draft.has_layout
                ? "Incomplete draft"
                : "Couldn’t finish";
            description = draft.stage === "fit_attention"
                ? fixtureChoice
                    ? "Approve compact furnishings, pin another area, or revise what needs to fit."
                    : "Pin a room to another area or revise what needs to fit."
                : issue === "brief"
                ? "See the conversation for what the designer needs."
                : draft.has_layout
                ? "Nothing was saved to the game."
                : "No new layout was applied.";
        } else if (draft?.status === "saved") {
            label = "Saved";
            description = "Written to game data.";
        } else {
            label = this.editor.dirty() ? "Edits need validation" : "Ready to save";
            description = "Nothing has been written to game data.";
        }
        el("generation-work").dataset.state = state ?? "running";
        for (const [id, value] of [["generation-state", label], ["generation-progress", description]]) {
            if (el(id).textContent !== value) text(id, value);
        }
        show("generation-progress", !!description);
        const elapsed = work && running ? work.elapsed : undefined;
        show("generation-elapsed", elapsed !== undefined);
        if (elapsed !== undefined) {
            text("generation-elapsed", elapsed < 60 ? `${elapsed}s` : `${Math.floor(elapsed / 60)}m ${elapsed % 60}s`);
            el("generation-elapsed").title = this.statusLost ? "Last reported run time" : "Elapsed time";
        }
        const steps = submitting ? [] : work?.steps ?? [];
        const key = JSON.stringify(steps);
        if (this.workSteps !== key) {
            this.workSteps = key;
            el("generation-work-steps").replaceChildren(...steps.map(step => create("li", step)));
        }
        const action = running && !this.statusLost && !stopping ? work?.action : undefined;
        if (el("generation-work-action").textContent !== (action ?? "")) text("generation-work-action", action ?? "");
        show("generation-work-action", !!action);
        show("generation-work-details", !!steps.length || !!action);
        show("generation-cancel", !!running);
        text("generation-cancel", stopping ? "Stopping…" : "Stop");
        enabled("generation-cancel", !!running && !this.busy && !stopping);
        show("generation-work", true);
    }

    private makeEntry(item: TimelineEntry) {
        const row = create("li");
        row.className = "design-entry";
        row.dataset.kind = item.kind;
        const author = create("span", item.kind === "user" ? "You: " : "Designer: ");
        author.className = "sr-only";
        row.append(author);
        if (item.context) {
            const context = create("small", item.context);
            context.className = "message-context";
            row.append(context);
        }
        const foldDiagnostic = item.kind === "problem" && !item.details.length && item.text.length > 220
            && !this.current?.issues.some(issue => issue.code === "brief" && issue.message === item.text);
        const detailsText = foldDiagnostic ? [item.text] : item.details;
        row.append(
            create(
                item.kind === "problem" ? "strong" : "p",
                foldDiagnostic ? "The designer couldn’t complete this request." : item.text,
            ),
        );
        if (item.view) {
            const button = create("button", item.view.label);
            button.type = "button";
            button.dataset.checkpointEntry = item.id;
            button.addEventListener("click", () => this.run(() => this.openCheckpoint(item)));
            row.append(button);
        }
        if (detailsText.length) {
            const details = create("details");
            const list = create("ul");
            list.append(...detailsText.map(detail => create("li", detail)));
            details.append(
                create(
                    "summary",
                    item.kind === "problem"
                        ? "What happened"
                        : item.kind === "result"
                        ? "Validation details"
                        : "Room details",
                ),
                list,
            );
            row.append(details);
        }
        return row;
    }

    private renderControls() {
        const draft = this.current;
        const provider = this.editor.hasProvider();
        const noProvider = !draft && provider === false;
        const running = draft?.status === "running";
        const saved = draft?.status === "saved";
        const dirty = this.editor.dirty();
        const historical = !!this.historical;
        const available = !running && !saved && !this.busy && !this.editor.blocked();
        const mutable = available && !historical;
        const clarification = draft?.issues.some(issue => issue.code === "brief");
        const validating = draft && ["compile", "done"].includes(draft.stage);
        const fitting = draft?.stage === "fit_existing";
        const fixtureChoice = !!draft?.fixture_choices?.length;
        text("generation-title", draft?.title ?? "Location designer");
        show("generation-welcome", !draft);
        show("generation-availability", noProvider);
        show("generation-current-map", historical);
        show("generation-form", provider !== false && !saved);
        const hint = this.editor.contextHint();
        const selected = !draft ? this.editor.sourceSelection() : undefined;
        const b = hint?.bounds ?? selected?.bounds;
        const space = this.selectedSpace();
        const scope = draft?.scope;
        const selection = hint?.bounds;
        const canPin = !historical && !saved && !!draft?.target && !!scope?.preserve_architecture && hint?.z === scope.z
            && !!selection && selection[0] >= scope.bounds[0] && selection[1] >= scope.bounds[1]
            && selection[2] <= scope.bounds[2] && selection[3] <= scope.bounds[3];
        const rooms = canPin ? (draft?.spaces ?? []) : [];
        const pin = el<HTMLSelectElement>("generation-pin-room");
        const options = JSON.stringify([draft?.id, rooms.map(room => room.name)]);
        if (options !== this.pinOptions) {
            this.pinOptions = options;
            pin.replaceChildren(
                new Option("Assign a room to selection…", ""),
                ...rooms.map(room => new Option(spaceLabel(room), room.name)),
            );
        }
        show("generation-pin", !!rooms.length);
        pin.disabled = !mutable;
        enabled("generation-pin-apply", mutable && !!rooms.length && !!pin.value);
        const context = [
            historical ? "Read-only checkpoint" : draft?.has_layout ? "Working draft" : "Source map",
            hint ? `${!draft ? `${hint.id} · ` : ""}Floor ${hint.z}` : selected?.id,
            space ? spaceLabel(space) : b ? `Selection · ${b[2] - b[0] + 1} × ${b[3] - b[1] + 1} cells` : "",
        ].filter(Boolean).join(" · ");
        text("generation-context", context);
        show("generation-context", !!hint || !!selected || !!draft);
        const composer = area("generation-message");
        composer.placeholder = historical
            ? "Ask about this checkpoint…"
            : draft
            ? clarification
                ? "Reply to the designer’s question…"
                : draft.status === "failed"
                ? "Ask what’s missing or describe a change…"
                : "Ask about this map or describe a change…"
            : "Describe a place to build or change…";
        show(
            "generation-resume",
            !!draft && !running && !saved && !historical && !clarification
                && (fixtureChoice
                    || draft.stage !== "fit_attention"
                        && (dirty || draft.status === "paused"
                            || draft.status === "failed" && (!!validating || fitting))),
        );
        show("generation-save", draft?.status === "ready" && !historical && !dirty);
        show("generation-discard", !!draft && !running && !saved);
        show("generation-unlock", !historical && !saved && (draft?.protected_edits ?? 0) > 0);
        enabled("generation-send", available && provider === true && composer.value.trim().length >= 3);
        enabled(
            "generation-resume",
            mutable && (!fixtureChoice || !dirty) && (provider === true || !!validating)
                && !draft?.spaces?.some(space => space.choices?.length),
        );
        text(
            "generation-resume",
            fixtureChoice
                ? "Try compact furnishings"
                : fitting
                ? "Fit furnishings"
                : validating
                ? "Validate draft"
                : "Resume",
        );
        enabled("generation-unlock", mutable && !!draft?.protected_edits && !dirty);
        enabled("generation-save", mutable && draft?.status === "ready" && !dirty);
        enabled("generation-discard", !running && !saved && !this.busy && !dirty);
        enabled("generation-new", !this.busy && !this.editor.blocked());
    }
}
