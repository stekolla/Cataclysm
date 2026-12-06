import { describe, expect, it } from "vitest";
import { Editor, flood, line, placementMarker } from "../src/editor";
import { cell, map } from "./fixture";

describe("editor transactions", () => {
    it("fills matching neighbors across a signed segment boundary and undoes the complete edit", () => {
        const editor = new Editor();
        const west = map("west", [[cell(), cell()], [cell("t_wall"), cell("t_floor", { locked: "Nested mapgen" })]]);
        const east = map("east", [[cell("t_floor", { furniture: "f_desk" }), cell("t_wall")]]);
        editor.setSegments([{ ...west, x: -2, y: 8, label: "West" }, { ...east, x: 0, y: 8, label: "East" }], [
            west,
            east,
        ]);
        const points = flood({ x: -2, y: 8 }, p => editor.read(p), "terrain");
        editor.apply(points.map(p => ({ ...p, terrain: "t_grass" })), "Fill");
        expect(editor.payloads()).toEqual([{
            key: "west",
            revision: "base",
            changes: [{ x: 0, y: 0, terrain: "t_grass" }, { x: 1, y: 0, terrain: "t_grass" }],
        }, { key: "east", revision: "base", changes: [{ x: 0, y: 0, terrain: "t_grass" }] }]);
        expect(editor.read({ x: 0, y: 8 })?.furniture).toBe("f_desk");
        editor.undo();
        expect(editor.dirty).toBe(false);
        editor.redo();
        expect(editor.read({ x: -1, y: 8 })?.terrain).toBe("t_grass");
        expect(editor.read({ x: -1, y: 9 })?.terrain).toBe("t_floor");
    });

    it("marks ranged placements only at their clipped anchor and keeps ownership metadata off the canvas", () => {
        const zone = { kind: "place_items", index: 1, data: { x: [5, -2], y: 5, x2: 7, y2: [4, 3] } };
        expect(placementMarker(zone, { x: 0, y: 3 })).toBe(true);
        expect(placementMarker(zone, { x: 1, y: 3 })).toBe(false);
        expect(placementMarker(zone, { x: 0, y: 4 })).toBe(false);
        for (const kind of ["faction_owner", "faction_owner_character"]) {
            expect(placementMarker({ ...zone, kind }, { x: 0, y: 3 })).toBe(false);
        }
    });

    it("preserves working edits on other layers and positions when accepting an AI delta", () => {
        const editor = new Editor();
        const doc = map();
        editor.setSegments([{ ...doc, x: 0, y: 0, label: doc.id }], [doc]);
        editor.apply(
            [{ x: 0, y: 0, terrain: "t_wall", furniture: "f_desk" }, { x: 1, y: 1, terrain: "t_grass" }],
            "Manual",
        );
        editor.apply([{ x: 0, y: 0, furniture: null }], "Accept AI proposal");
        expect(editor.payload(doc.key).changes).toEqual([{ x: 0, y: 0, terrain: "t_wall" }, {
            x: 1,
            y: 1,
            terrain: "t_grass",
        }]);
        editor.undo();
        expect(editor.read({ x: 0, y: 0 })?.furniture).toBe("f_desk");
    });

    it("moves an indexed placement between source maps and restores it with a single undo", () => {
        const editor = new Editor();
        const npc = { kind: "place_npcs", index: 2, data: { x: 0, y: 0, class: "lab_npc" } };
        const west = map("west", [[cell("t_floor", { placements: [npc] })]]);
        const east = map("east", [[cell()]]);
        editor.setSegments([{ ...west, x: -2, y: 8, label: "West" }, { ...east, x: -1, y: 8, label: "East" }], [
            west,
            east,
        ]);
        editor.placement({ x: -2, y: 8 }, npc, npc.kind, npc.data, { x: -1, y: 8 });
        expect(editor.payload("west").placement_changes).toEqual([{ kind: npc.kind, index: 2 }]);
        expect(editor.payload("east").placement_changes).toEqual([{
            kind: npc.kind,
            data: { ...npc.data, x: 0, y: 0 },
        }]);
        expect(editor.read({ x: -2, y: 8 })?.placements).toEqual([]);
        expect(editor.read({ x: -1, y: 8 })?.placements).toHaveLength(1);
        editor.undo();
        expect(editor.read({ x: -2, y: 8 })?.placements).toEqual([npc]);
        expect(editor.dirty).toBe(false);
    });

    it("joins fast pencil movements without holes along a reverse diagonal", () => {
        expect([...line({ x: 3, y: -3 }, { x: -1, y: 1 })]).toEqual([
            { x: 3, y: -3 },
            { x: 2, y: -2 },
            { x: 1, y: -1 },
            { x: 0, y: 0 },
            { x: -1, y: 1 },
        ]);
    });
});
