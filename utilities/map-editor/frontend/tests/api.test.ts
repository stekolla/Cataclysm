import { afterEach, expect, it, vi } from "vitest";
import { assistant } from "../src/api";

afterEach(() => vi.unstubAllGlobals());

it("parses assistant NDJSON across split UTF-8 characters and a final unterminated line", async () => {
    const signal = new AbortController().signal;
    const bytes = new TextEncoder().encode(
        "{\"type\":\"text\",\"text\":\"Café\"}\n{\"type\":\"proposal\",\"changes\":[]}",
    );
    const split = bytes.indexOf(0xc3) + 1;
    const body = new ReadableStream({
        start(controller) {
            controller.enqueue(bytes.slice(0, split));
            controller.enqueue(bytes.slice(split));
            controller.close();
        },
    });
    const fetch = vi.fn(() => Promise.resolve(new Response(body)));
    vi.stubGlobal("fetch", fetch);
    const onEvent = vi.fn();
    await assistant(
        {
            key: "test",
            revision: "rev",
            changes: [],
            scope: "map",
            selection: null,
            messages: [{ role: "user", content: "test" }],
        },
        signal,
        onEvent,
    );
    expect(onEvent.mock.calls).toEqual([[{ type: "text", text: "Café" }], [{ type: "proposal", changes: [] }]]);
    expect(fetch).toHaveBeenCalledWith("/api/assistant", expect.objectContaining({ signal }));
});
