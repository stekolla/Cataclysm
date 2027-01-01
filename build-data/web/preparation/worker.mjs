import { makePreparer } from "./prepare.mjs";

let workload;
let prepare;
self.onmessage = async ({ data: { request, kind, batch, fault } }) => {
    if (kind !== workload) {
        workload = kind;
        prepare = makePreparer(kind);
    }
    try {
        if (fault === "worker-error") throw Error("Injected worker failure");
        const output = [];
        for (const { index, bytes } of batch) {
            output.push({ index, bytes: await prepare(bytes) });
        }
        self.postMessage({
            request: fault === "worker-stale" ? request - 1 : request,
            output,
        }, output.map(entry => entry.bytes));
    } catch (error) {
        self.postMessage({ request, error: error.message });
    }
};
self.postMessage({ ready: true });
