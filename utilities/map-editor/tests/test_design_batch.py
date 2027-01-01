import asyncio
import json
from types import SimpleNamespace

from server.design_batch import run_queue


class DesignSessions:
    def __init__(self):
        self.drafts = {}
        self.runs = {}
        self.started = []
        self.resumed = []

    def list(self):
        return [{"id": key, "content_id": draft.content_id} for key, draft in self.drafts.items()]

    def load(self, ident):
        return self.drafts[ident]

    def start(self, options):
        ident = options.content_id
        self.started.append(ident)
        self.drafts[ident] = SimpleNamespace(
            id=ident, content_id=ident, stage="drawing", version=1, construction_workflow=True, calls=0,
            input_tokens=0, output_tokens=0, seconds=0, stage_usage={}, issues=[],
        )
        self._work(ident, interrupted=len(self.started) == 1)
        return {"id": ident}

    def resume(self, ident, request):
        assert self.drafts[ident].version == request.version
        self.resumed.append(ident)
        self._work(ident)

    def _work(self, ident, *, interrupted=False):
        async def finish():
            draft = self.drafts[ident]
            draft.status = "paused" if interrupted else "ready"
            draft.issues = [{"code": "interrupted", "message": "checkpoint saved"}] if interrupted else []
            draft.calls += 1
            self.runs.pop(ident)

        self.runs[ident] = SimpleNamespace(task=asyncio.create_task(finish()))

    def export(self, ident, version):
        return ident, ident.encode()


def test_queue_resumes_its_interrupted_job_and_reuses_the_ready_export(tmp_path):
    engine = DesignSessions()
    manifest = [{"id": f"site_{i}", "start": {"brief": f"Brief for site {i}", "provider_consent": True}}
                for i in range(2)]
    first = asyncio.run(run_queue(engine, manifest, tmp_path))
    assert [row["status"] for row in first["jobs"]] == ["paused", "ready"]
    second_zip = tmp_path / "site_1.zip"
    ready_file = second_zip.read_bytes()
    # Lose the journal's draft ID to model a stop between draft launch and recording it.
    path = tmp_path / "site_0.json"
    journal = json.loads(path.read_bytes())
    del journal["draft_id"]
    path.write_text(json.dumps(journal))
    second = asyncio.run(run_queue(engine, manifest, tmp_path))
    assert second["ready"] == 2
    assert second["calls"] == 3
    assert engine.resumed == engine.started[:1]
    assert len(engine.started) == 2
    assert second_zip.read_bytes() == ready_file
