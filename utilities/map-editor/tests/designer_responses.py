"""In-memory Responses streams through the same HTTP and model adapters as the editor."""

import json

import httpx2
from openai import AsyncOpenAI


def decision_prompt(request):
    """Read the fields and labeled images across user messages in a construction request."""
    prompt, images = {"tool_results": []}, []
    for message in request["input"]:
        if message["role"] != "user":
            continue
        content = message["content"]
        if isinstance(content, list):
            images.extend(content[1:])
            content = content[0]["text"]
        fields = json.loads(content)
        prompt["tool_results"].extend(fields.pop("tool_results", []))
        assert not fields.keys() & prompt.keys()
        prompt.update(fields)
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
           input_tokens=500, output_tokens=20, cached=50, reasoning=None):
    status = "failed" if failure else "incomplete" if incomplete else "completed"
    response = {"id": "resp_test", "object": "response", "created_at": 1700000000, "model": "test", "output": []}
    events = [{"type": "response.created", "response": {**response, "status": "in_progress", "output": []}}]
    if reasoning:
        response["output"].append({"type": "reasoning", "id": "rs_test", "encrypted_content": reasoning, "summary": []})
    if calls is None:
        calls = [(tool, payload)] if payload is not None else []
    for i, (name, args) in enumerate(calls):
        response["output"].append({
            "type": "function_call", "id": f"fc_{i}", "call_id": f"call_{i}", "name": name,
            "status": "completed", "arguments": json.dumps(args),
        })
    for i, item in enumerate(response["output"]):
        events.append({"type": "response.output_item.done", "item": item, "output_index": i})
    response["status"] = status
    if input_tokens is not None:
        response["usage"] = {
            "input_tokens": input_tokens, "output_tokens": output_tokens, "total_tokens": input_tokens + output_tokens,
            "input_tokens_details": {"cached_tokens": cached},
        }
    if failure:
        response["error"] = {"code": failure, "message": "private details"}
    if incomplete:
        response["incomplete_details"] = {"reason": incomplete}
    events.append({"type": f"response.{status}", "response": response})
    content = "".join(f"data: {json.dumps({**event, 'sequence_number': i})}\n\n" for i, event in enumerate(events))
    return httpx2.Response(200, headers={"content-type": "text/event-stream"}, content=content)
