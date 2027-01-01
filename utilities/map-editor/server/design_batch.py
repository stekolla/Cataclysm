"""Run independent location briefs using the editor's saved design sessions."""

import asyncio
import fcntl
import json
import re
import time
from contextlib import contextmanager
from pathlib import Path

from .repository import Repository, _stage, digest


def add_command(command):
    parser = command("design-batch", "develop independent briefs and resume interrupted drafts")
    parser.add_argument("--manifest", required=True, type=Path, help="JSON list of named design briefs")
    parser.add_argument("--output", required=True, type=Path, help="directory for queue reports and ready exports")
    parser.add_argument("--retry-failed", action="store_true", help="also retry drafts that reached a failed state")


def _read(path):
    return json.loads(path.read_bytes())


def _write(path, value):
    content = value if isinstance(value, bytes) else (json.dumps(value, indent=2, allow_nan=False) + "\n").encode()
    temporary = _stage(path, content)
    try:
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def _manifest(value):
    if not isinstance(value, list) or not value:
        raise ValueError("Design manifest requires a nonempty list of jobs.")
    names = set()
    for job in value:
        if (not isinstance(job, dict) or not isinstance(job.get("id"), str)
                or not re.fullmatch(r"[a-z][a-z0-9_]{1,63}", job["id"])
                or job.keys() - {"id", "start", "draft_id"} or ("start" in job) == ("draft_id" in job)):
            raise ValueError("Each job requires a safe lowercase ID and either start options or a saved draft_id.")
        if job["id"] in names:
            raise ValueError(f"Duplicate design job {job['id']!r}.")
        names.add(job["id"])
    return value


def _job_key(job):
    return digest(json.dumps(job, sort_keys=True, allow_nan=False).encode())


def _draft_id(engine, record):
    if "draft_id" in record:
        return record["draft_id"]
    # The content ID is persisted before launch. Recover the session if the
    # process stopped after Generation.start stored the draft.
    content_id = record["content_id"]
    matches = [summary["id"] for summary in engine.list() if summary.get("content_id") == content_id]
    if len(matches) > 1:
        raise ValueError(f"Multiple saved drafts have content ID {content_id!r}.")
    return matches[0] if matches else None


def _report(draft):
    stages = {
        name: {"calls": values.calls, "model_seconds": values.model_seconds, "rejections": values.rejections,
               "failures": values.recent_failures, "cached_input_tokens": values.cached_input_tokens,
               "cache_write_tokens": values.cache_write_tokens}
        for name, values in draft.stage_usage.items()
    }
    return {
        "draft_id": draft.id, "status": draft.status, "stage": draft.stage, "issues": draft.issues,
        "usage": {"calls": draft.calls, "input_tokens": draft.input_tokens, "output_tokens": draft.output_tokens,
                  "seconds": draft.seconds, "stages": stages},
    }


async def _job(engine, job, state_file, export, retry_failed):
    from .generation import Resume, Start

    key = _job_key(job)
    record = _read(state_file) if state_file.is_file() else {"id": job["id"], "manifest_fingerprint": key}
    if record["manifest_fingerprint"] != key:
        raise ValueError("This job's brief changed. Use a new job ID or a separate output directory.")
    if (record.get("status") == "ready" and export.is_file()
            and digest(export.read_bytes()) == record.get("export_fingerprint")):
        return record

    explicit = job.get("draft_id")
    options = None
    if explicit is not None:
        record.setdefault("draft_id", explicit)
    else:
        options = Start.model_validate(job["start"])
        if options.mode == "redevelop" or options.target or options.map_selection:
            raise ValueError("Design batch creates construction drafts. Supply draft_id to resume an existing construction.")
        token = digest(f"{state_file}:{key}".encode())[:12]
        content_id = record.setdefault("content_id", options.content_id or f"draft_{job['id'][:24]}_{token}")
    record.pop("error", None)
    _write(state_file, record)
    ident = _draft_id(engine, record)
    draft = engine.load(ident) if ident else None
    if draft is None:
        assert options is not None
        ident = engine.start(options.model_copy(update={"content_id": content_id}))["id"]
    else:
        if not draft.construction_workflow:
            raise ValueError("This saved draft does not have a construction workflow.")
        interrupted = next(iter(draft.issues), {}).get("code") in {"interrupted", "cancelled", "preview_unavailable"}
        can_resume = draft.status in {"paused", "failed"} and interrupted
        if can_resume or (draft.status == "failed" and retry_failed):
            engine.resume(ident, Resume(version=draft.version))
    record["draft_id"] = ident
    _write(state_file, record)
    if run := engine.runs.get(ident):
        await asyncio.shield(run.task)
    draft = engine.load(ident)
    record.update(_report(draft))
    if draft.status == "ready":
        _write(state_file, record)
        _, bundle = await asyncio.to_thread(engine.export, ident, draft.version)
        _write(export, bundle)
        record["export"] = str(export)
        record["export_fingerprint"] = digest(bundle)
    _write(state_file, record)
    return record


async def run_queue(engine, manifest, output, *, retry_failed=False):
    rows = []
    summary_file = output / "summary.json"
    for job in _manifest(manifest):
        start = time.monotonic()
        state = output / (job["id"] + ".json")
        try:
            record = await _job(engine, job, state, output / (job["id"] + ".zip"), retry_failed)
        except (OSError, KeyError, ValueError, RuntimeError) as error:
            saved = _read(state) if state.is_file() else {}
            record = {**saved, "id": job["id"], "status": "blocked", "error": str(error)}
        rows.append({**record, "queue_seconds": round(time.monotonic() - start, 3)})
        summary = {
            "jobs": rows,
            "ready": sum(row["status"] == "ready" for row in rows),
            "calls": sum(row.get("usage", {}).get("calls", 0) for row in rows),
            "input_tokens": sum(row.get("usage", {}).get("input_tokens", 0) for row in rows),
            "output_tokens": sum(row.get("usage", {}).get("output_tokens", 0) for row in rows),
            "cached_input_tokens": sum(
                stage.get("cached_input_tokens", 0)
                for row in rows for stage in row.get("usage", {}).get("stages", {}).values()
            ),
            "design_seconds": round(sum(row.get("usage", {}).get("seconds", 0) for row in rows), 3),
        }
        _write(summary_file, summary)
    return summary


@contextmanager
def _queue_lock(root):
    path = root / "out/location-drafts/.design-batch.lock"
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as error:
            raise ValueError("Another design batch is already running in this checkout.") from error
        yield


def run(args):
    from .cli import _render_server
    from .discovery import require_model
    from .generation import Generation
    from urllib.parse import urlsplit

    root, output = args.root.resolve(), args.output.resolve()
    if output.is_relative_to(root / "data"):
        raise ValueError("Design queue and exports must stay outside game data.")
    jobs = _manifest(_read(args.manifest))
    output.mkdir(parents=True, exist_ok=True)

    async def queue(port):
        engine = Generation(Repository(root), render_port=port)
        try:
            return await run_queue(engine, jobs, output, retry_failed=args.retry_failed)
        finally:
            await engine.shutdown()

    require_model()
    with _queue_lock(root), _render_server(root) as url:
        report = asyncio.run(queue(urlsplit(url).port))
    if report["ready"] != len(jobs):
        raise ValueError(f"Design batch has resumable or blocked jobs. See {output / 'summary.json'}.")
    return report
