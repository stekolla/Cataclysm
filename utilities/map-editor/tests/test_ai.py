import asyncio
import json
import os
import unittest
from copy import deepcopy
from types import SimpleNamespace
from unittest.mock import patch

from designer_responses import runner_for, stream
from server.ai import assistant, designer
from server.ai.tools import MapTools, ToolError
from server.design import Concept
from server.generation import Budget, Limits


class Repo:
    def __init__(self):
        self.doc = {
            "key": "room",
            "id": "room",
            "revision": "rev",
            "width": 4,
            "height": 3,
            "cells": [
                [{"terrain": "t_floor", "furniture": None, "symbol": "."} for _ in range(4)]
                for _ in range(3)
            ],
            "placements": [{"kind": "npc", "x": 1, "y": 1}],
        }
        self.doc["cells"][2][3]["locked"] = True
        self.validations = []
        self.reject = []

    def document(self, key):
        if key != "room":
            raise ValueError("not safe to reveal")
        return self.doc

    def validate(self, key, revision, changes, placement_changes=()):
        self.validations.append(deepcopy(changes))
        if any(change in self.reject for change in changes):
            raise ValueError("private file path")
        return {"warnings": ["kept source placements"]}

    def maps(self, q="", limit=100):
        return [{"key": "room", "id": "room", "private": "unrelated"}]

    def tiles(self, q="", layer="", limit=100):
        return [self.tile("t_floor"), self.tile("f_desk")][:limit]

    def tile(self, tile_id):
        if tile_id not in ("t_wall", "t_floor", "f_desk"):
            raise ValueError("not safe to reveal")
        return {"id": tile_id, "layer": "terrain" if tile_id.startswith("t_") else "furniture",
                "//design": {"placement": "normal", "roles": [], "contexts": ["universal"]}}


def payload(**updates):
    return {
        "key": "room",
        "revision": "rev",
        "changes": [],
        "selection": None,
        "scope": "map",
        "messages": [{"role": "user", "content": "Please inspect this room."}],
        **updates,
    }


class Call(SimpleNamespace):
    def __init__(self, name, arguments, call_id="call_1"):
        super().__init__(
            name=name, arguments=json.dumps(arguments), call_id=call_id, type="function_call",
        )

    def model_dump(self, *, exclude_none):
        return vars(self)


def completed(*calls, input_tokens=3, output_tokens=5):
    return SimpleNamespace(
        type="response.completed",
        response=SimpleNamespace(
            status="completed", output=calls,
            usage=SimpleNamespace(input_tokens=input_tokens, output_tokens=output_tokens),
        ),
    )


class Stream:
    def __init__(self, events, *, block=None):
        self.events = events
        self.block = block
        self.closed = False

    async def __aenter__(self):
        return self

    async def __aexit__(self, *_):
        self.closed = True

    async def __aiter__(self):
        for event in self.events:
            yield event
        if self.block:
            self.block.set()
            await asyncio.Future()


class Client:
    def __init__(self, *streams):
        self.responses = self
        self.streams = iter(streams)
        self.requests = []
        self.closed = False

    async def __aenter__(self):
        return self

    async def __aexit__(self, *_):
        self.closed = True

    async def create(self, **kwargs):
        self.requests.append(kwargs)
        source = next(self.streams)
        if isinstance(source, Exception):
            raise source
        return source


class MapToolTests(unittest.TestCase):
    def test_failed_mutations_do_not_change_proposal(self):
        repo = Repo()
        repo.reject = [{"x": 1, "y": 0, "terrain": "t_wall"}]
        tools = MapTools(repo, payload(scope="selection", selection=[1, 1, 0, 0]))
        tools.dispatch("paint_tiles", {"changes": [{"x": 0, "y": 0, "furniture": "f_desk"}]})
        original = tools.proposal()
        with self.assertRaisesRegex(ToolError, "outside the active selection"):
            tools.dispatch("fill_region", {"x1": 1, "y1": 1, "x2": 2, "y2": 1, "terrain": "t_wall"})
        with self.assertRaisesRegex(ToolError, "not compatible"):
            tools.dispatch("draw_line", {"x1": 0, "y1": 0, "x2": 1, "y2": 0, "terrain": "t_wall"})
        with self.assertRaisesRegex(ToolError, "not on the requested layer"):
            tools.dispatch("paint_tiles", {"changes": [{"x": 0, "y": 0, "terrain": "f_desk"}]})
        self.assertEqual(tools.proposal(), original)
        self.assertIn({"x": 0, "y": 0, "furniture": "f_desk", "terrain": "t_wall"}, repo.validations[-1])

    def test_draft_scope_is_checked_even_before_tools_are_called(self):
        draft = [{"x": 3, "y": 2, "terrain": "t_wall"}]
        for scope, selection, expected in (
            ("read", None, "read-only"),
            ("selection", [0, 0, 2, 2], "outside the active selection"),
            ("map", None, "locked cell"),
        ):
            with self.subTest(scope=scope), self.assertRaisesRegex(ToolError, expected):
                MapTools(Repo(), payload(scope=scope, selection=selection, draft=draft))

    def test_copy_uses_a_snapshot_and_keeps_source_placements(self):
        repo = Repo()
        tools = MapTools(repo, payload(changes=[{"x": 0, "y": 0, "terrain": "t_wall"}]))
        tools.dispatch("copy_region", {"x1": 0, "y1": 0, "x2": 1, "y2": 0, "x": 1, "y": 0})
        self.assertEqual(tools.proposal(), [{"x": 1, "y": 0, "terrain": "t_wall"}])
        self.assertEqual(tools.dispatch("get_map", {})["placements"], repo.doc["placements"])
        self.assertEqual(tools.dispatch("get_tile", {"x": 1, "y": 0})["terrain"], "t_wall")
        self.assertEqual(
            tools.dispatch("get_tile", {"x": 1, "y": 0, "baseline": True})["terrain"], "t_floor",
        )
        reference = tools.dispatch("inspect_reference_map", {"key": "room"})["region"]
        self.assertEqual(reference["legend"][reference["rows"][0][1]][0], "t_floor")

    def test_replacing_furniture_normalizes_the_empty_tile(self):
        working = [{"x": 0, "y": 0, "furniture": "f_desk"}]
        tools = MapTools(Repo(), payload(changes=working))
        tools.dispatch("replace_tiles", {
            "x1": 0, "y1": 0, "x2": 1, "y2": 0, "layer": "furniture",
            "from": "f_desk", "to": "f_null",
        })
        self.assertEqual(tools.proposal(), [{"x": 0, "y": 0, "furniture": None}])


class DesignerTests(unittest.IsolatedAsyncioTestCase):
    async def test_lookup_replays_native_response_and_result_within_one_decision(self):
        opaque = "opaque-reasoning" * 1000
        concept = {
            "title": "Depot", "history": "Stored parts.", "experience": "Explore stockrooms.",
            "requirements": ["A stockroom."],
        }
        requests = []

        def respond(**request):
            requests.append(request)
            if len(requests) == 1:
                return stream({"kind": "furniture", "id": "f_desk"}, "inspect_asset", reasoning=opaque)
            return stream(concept)

        run_decision = runner_for(respond)
        repo = Repo()
        context = {"brief": "Build a depot.", "references": []}
        activities = []
        budget = Budget(Limits(tokens=8000), lambda _: None,
                        progress=lambda action, *, done: activities.append((action, done)))
        with patch.object(designer, "MAX_STAGE_LOOKUPS", 1), patch.dict(
            os.environ, {"MAP_EDITOR_OPENAI_MODEL": assistant.DEFAULT_MODEL},
        ):
            result = await designer.decide(run_decision, repo, "concept", Concept, context, None, budget)

        self.assertEqual(result.model_dump(), concept)
        self.assertEqual(budget.calls, 2)
        self.assertEqual(sum(bool(done) for _, done in activities), 1)
        self.assertEqual(activities[-1], ("Waiting for the designer", None))
        self.assertEqual(requests[1]["tool_choice"], "required")
        self.assertEqual([tool["name"] for tool in requests[1]["tools"]], ["submit_design"])
        self.assertIn("reasoning.encrypted_content", requests[0]["include"])
        self.assertEqual([request["reasoning"]["effort"] for request in requests], ["medium", "medium"])
        self.assertEqual(requests[1]["reasoning"]["context"], "all_turns")
        self.assertNotIn("previous_response_id", requests[1])
        self.assertNotIn("conversation", requests[1])
        initial = requests[0]["input"]
        self.assertEqual(requests[1]["input"][:len(initial)], initial)
        # The adapter may append a developer notice when lookup tools become unavailable.
        reasoning, call, result = [item for item in requests[1]["input"][len(initial):]
                                   if item.get("role") != "developer"]
        self.assertEqual(reasoning["encrypted_content"], opaque)
        self.assertEqual(call["type"], "function_call")
        self.assertEqual(call["name"], "inspect_asset")
        self.assertEqual(json.loads(call["arguments"]), {"kind": "furniture", "id": "f_desk"})
        self.assertEqual(result["type"], "function_call_output")
        self.assertEqual(result["call_id"], call["call_id"])
        self.assertEqual(json.loads(result["output"]), {
            "result": {"id": "f_desk", "design": repo.tile("f_desk")["//design"]}, "remaining_lookups": 0,
        })


class AssistantTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.repo = Repo()
        self.original = deepcopy(self.repo.doc)
        env = patch.dict(
            os.environ, {"OPENAI_API_KEY": "test-secret", "MAP_EDITOR_OPENAI_MODEL": "test-model"},
        )
        env.start()
        self.addCleanup(env.stop)
        mock = patch.object(assistant, "AsyncOpenAI")
        self.sdk = mock.start()
        self.addCleanup(mock.stop)

    async def collect(self, **updates):
        return [event async for event in assistant.stream_assistant(self.repo, payload(**updates))]

    async def test_stream_replays_tool_output_and_emits_diff_against_working_changes(self):
        tool = Call("paint_tiles", {"changes": [
            {"x": 0, "y": 0, "furniture": None}, {"x": 1, "y": 0, "terrain": "t_wall"},
        ]})
        client = Client(
            Stream([completed(tool)]),
            Stream([SimpleNamespace(type="response.output_text.delta", delta="Done."), completed()]),
        )
        self.sdk.return_value = client
        events = await self.collect(
            changes=[{"x": 0, "y": 0, "terrain": "t_wall", "furniture": "f_desk"}],
            draft=[{"x": 1, "y": 0, "terrain": "t_wall", "furniture": "f_desk"}],
        )
        self.assertEqual(events, [
            {"type": "text", "text": "Done."},
            {"type": "usage", "input": 6, "output": 10},
            {"type": "proposal", "changes": [
                {"x": 0, "y": 0, "furniture": None},
                {"x": 1, "y": 0, "terrain": "t_wall", "furniture": "f_desk"},
            ]},
        ])
        self.assertEqual(client.requests[0]["model"], "test-model")
        self.assertFalse(client.requests[0]["store"])
        self.assertTrue(client.requests[0]["stream"])
        self.assertNotIn("input_image", json.dumps(client.requests[0]["input"]))
        output = client.requests[1]["input"][-1]
        self.assertEqual((output["type"], output["call_id"]), ("function_call_output", "call_1"))
        self.assertEqual(json.loads(output["output"])["warnings"], ["kept source placements"])
        self.assertEqual(self.repo.validations[-1][0], {"x": 0, "y": 0, "terrain": "t_wall", "furniture": None})
        self.assertEqual(self.repo.doc, self.original)

    async def test_undo_releases_proposal_but_not_working_changes(self):
        self.sdk.return_value = Client(Stream([completed(Call("reset_draft", {}))]), Stream([completed()]))
        working = [{"x": 0, "y": 0, "terrain": "t_wall"}]
        events = await self.collect(changes=working, draft=[{"x": 1, "y": 0, "furniture": "f_desk"}])
        self.assertEqual(events[-1], {"type": "proposal", "changes": []})
        self.assertEqual(self.repo.validations[-1], working)

    async def test_explicit_image_and_untrusted_mutation_in_read_scope(self):
        mutation = Call("paint_tiles", {"changes": [{"x": 0, "y": 0, "terrain": "t_wall"}]})
        client = Client(Stream([completed(mutation)]), Stream([completed()]))
        self.sdk.return_value = client
        image = "data:image/png;base64,iVBORw0KGgo="
        events = await self.collect(scope="read", image=image)
        self.assertEqual([event["type"] for event in events], ["usage"])
        self.assertEqual(client.requests[0]["input"][-1]["content"][1]["image_url"], image)
        self.assertNotIn("paint_tiles", [tool["name"] for tool in client.requests[0]["tools"]])
        self.assertIn("read-only scope", client.requests[1]["input"][-1]["output"])

    async def test_remote_image_is_rejected_before_contacting_provider(self):
        events = await self.collect(image="https://example.invalid/map.png")
        self.assertEqual(events, [
            {"type": "error", "message": "Attach an inline PNG, JPEG or WebP image."},
        ])
        self.sdk.assert_not_called()

    async def test_tool_limit_discards_partial_proposal(self):
        call = Call("paint_tiles", {"changes": [{"x": 0, "y": 0, "terrain": "t_wall"}]})
        self.sdk.return_value = Client(Stream([completed(call)]), Stream([completed(call)]))
        with patch.object(assistant, "MAX_CALLS", 1):
            events = await self.collect()
        self.assertEqual([event["type"] for event in events], ["usage", "error"])
        self.assertIn("tool call limit", events[-1]["message"])
        self.assertEqual(self.repo.doc, self.original)

    async def test_api_errors_are_sanitized_and_close_client(self):
        import httpx
        from openai import AuthenticationError

        request = httpx.Request("POST", "https://api.openai.com/v1/responses")
        response = httpx.Response(401, request=request)
        client = Client(AuthenticationError("test-secret private request body", response=response, body=None))
        self.sdk.return_value = client
        with self.assertLogs(assistant.__name__, level="WARNING") as logs:
            events = await self.collect()
        self.assertEqual(events, [{
            "type": "error", "message": "AI is unavailable.",
        }])
        self.assertNotIn("test-secret private request body", "\n".join(logs.output))
        self.assertTrue(client.closed)

    async def test_closing_after_text_closes_stream(self):
        source = Stream([SimpleNamespace(type="response.output_text.delta", delta="Reading…")])
        client = Client(source)
        self.sdk.return_value = client
        generator = assistant.stream_assistant(self.repo, payload())
        self.assertEqual(await anext(generator), {"type": "text", "text": "Reading…"})
        await generator.aclose()
        self.assertTrue(source.closed)
        self.assertTrue(client.closed)

    async def test_cancellation_while_waiting_for_stream_closes_client(self):
        started = asyncio.Event()
        source = Stream([], block=started)
        client = Client(source)
        self.sdk.return_value = client
        generator = assistant.stream_assistant(self.repo, payload())
        task = asyncio.create_task(anext(generator))
        await asyncio.wait_for(started.wait(), timeout=2)
        task.cancel()
        with self.assertRaises(asyncio.CancelledError):
            await task
        self.assertTrue(source.closed)
        self.assertTrue(client.closed)
