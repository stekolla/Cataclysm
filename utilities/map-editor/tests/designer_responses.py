"""In-memory Responses streams through the same HTTP and model adapters as the editor."""

import json

import httpx2
from openai import AsyncOpenAI


def decision_prompt(request):
    """Read the current fields, lookup evidence and images in a stateless Responses request."""
    prompt, images, pending = {"tool_results": []}, [], {}
    for message in request["input"]:
        kind = message.get("type")
        if kind == "function_call":
            pending[message["call_id"]] = message
            continue
        if kind == "function_call_output":
            call = pending.pop(message["call_id"])
            content = message["output"]
            if isinstance(content, list):
                images.extend(content[1:])
                content = content[0]["text"]
            result = json.loads(content)
            if "error" in result:
                prompt["validation_error"] = result["error"]
            if "result" in result:
                prompt["tool_results"].append({
                    "tool": call["name"], "arguments": json.loads(call["arguments"]), "result": result["result"],
                })
            for key in ("furnishing_trials", "remaining_lookups", "discovered_assets"):
                if key in result:
                    prompt[key] = result[key]
            continue
        if message.get("role") != "user":
            continue
        content = message["content"]
        if isinstance(content, list):
            images.extend(content[1:])
            content = content[0]["text"]
        fields = json.loads(content)
        prompt["tool_results"].extend(fields.pop("tool_results", []))
        assert not fields.keys() & prompt.keys()
        prompt.update(fields)
    assert not pending
    return prompt, images


def callable_tools(request):
    choice = request["tool_choice"]
    if not isinstance(choice, dict):
        return {tool["name"] for tool in request["tools"]}
    if choice["type"] == "function":
        return {choice["name"]}
    assert choice["type"] == "allowed_tools"
    return {tool["name"] for tool in choice["tools"]}


def runner_for(respond):
    def handle(request):
        body = json.loads(request.content)
        assert body["stream"] and body["store"] is False
        return respond(**body)

    async def run(decision):
        http = httpx2.AsyncClient(transport=httpx2.MockTransport(handle))
        async with AsyncOpenAI(api_key="test", base_url="https://example.invalid/v1",
                               max_retries=0, http_client=http) as client:
            return await decision.run(client)

    return run


def stream(payload=None, tool="submit_design", *, calls=None, failure=None, incomplete=None,
           input_tokens=500, output_tokens=20, cached=50, written=0, reasoning=None, turn=1):
    status = "failed" if failure else "incomplete" if incomplete else "completed"
    response = {"id": f"resp_{turn}", "object": "response", "created_at": 1700000000, "model": "test", "output": []}
    events = [{"type": "response.created", "response": {**response, "status": "in_progress", "output": []}}]
    if reasoning:
        response["output"].append({"type": "reasoning", "id": f"rs_{turn}", "encrypted_content": reasoning, "summary": []})
    if calls is None:
        calls = [(tool, payload)] if payload is not None else []
    for i, (name, args) in enumerate(calls):
        response["output"].append({
            "type": "function_call", "id": f"fc_{turn}_{i}", "call_id": f"call_{turn}_{i}", "name": name,
            "status": "completed", "arguments": json.dumps(args),
        })
    for i, item in enumerate(response["output"]):
        events.append({"type": "response.output_item.done", "item": item, "output_index": i})
    response["status"] = status
    if input_tokens is not None:
        response["usage"] = {
            "input_tokens": input_tokens, "output_tokens": output_tokens, "total_tokens": input_tokens + output_tokens,
            "input_tokens_details": {"cached_tokens": cached, "cache_write_tokens": written},
        }
    if failure:
        response["error"] = {"code": failure, "message": "private details"}
    if incomplete:
        response["incomplete_details"] = {"reason": incomplete}
    events.append({"type": f"response.{status}", "response": response})
    content = "".join(f"data: {json.dumps({**event, 'sequence_number': i})}\n\n" for i, event in enumerate(events))
    return httpx2.Response(200, headers={"content-type": "text/event-stream"}, content=content)
