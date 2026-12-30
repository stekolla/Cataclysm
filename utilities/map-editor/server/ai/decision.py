"""One bounded Pydantic AI run per location design decision."""

import asyncio
import os
import time
from collections import Counter
from collections.abc import Callable
from copy import deepcopy
from dataclasses import dataclass, replace
from math import ceil
from struct import unpack_from
from typing import TYPE_CHECKING

from pydantic import ValidationError
from pydantic_ai import (
    Agent,
    BinaryContent,
    CachePoint,
    FunctionToolset,
    ModelRequest,
    ModelResponse,
    ModelRetry,
    RetryModelRequest,
    Tool,
    ToolOutput,
    UsageLimits,
    UserPromptPart,
)
from pydantic_ai.capabilities import AbstractCapability
from pydantic_ai.exceptions import AgentRunError, ModelAPIError, UserError
from pydantic_ai.models.openai import OpenAIResponsesModel
from pydantic_ai.profiles.openai import OpenAIJsonSchemaTransformer
from pydantic_ai.providers.openai import OpenAIProvider

from .. import development
from ..cli import FloorImage
from ..design import Model, SpatialError
from . import design_context
from .assistant import DEFAULT_MODEL, _api_error, _encode

if TYPE_CHECKING:
    from ..generation import Budget
    from ..repository import Repository

# The local editor only contacts the configured model provider.
os.environ.setdefault("PYDANTIC_AI_NO_BANNER", "1")
os.environ.setdefault("PYDANTIC_AI_NO_VERSION_CHECK", "1")


MAX_LOOKUP_CONTEXT_BYTES = 14_000
COMPONENT_OPERATIONS = {"SketchDetail", "StandardDetail", "ReservedArrangement"}
LOOKUP_ACTIONS = {
    "discover_settings": ("Exploring physical settings", "Compared game representations."),
    "find_asset": ("Searching for matching game assets", "Looked up game assets."),
    "inspect_asset": ("Checking game asset properties", "Checked game asset properties."),
    "find_arrangements": ("Looking up station arrangements", "Checked authored arrangements."),
    "view_component": ("Rendering a component", "Inspected the component."),
    "find_layouts": ("Looking up authored layouts", "Found catalog matches."),
    "describe_area": ("Reading the selected map area", "Inspected terrain, furniture, and access in the draft."),
    "inspect_drawing": ("Checking the drawing", "Measured spaces, openings and clearances."),
    "view_furnishing": ("Rendering a furnishing trial", "Inspected a proposed floor."),
    "check_area": ("Checking furniture spacing", "Checked the proposed area."),
    "compare_layout": ("Testing a spatial alternative", "Compared the provisional layout."),
    "study_placement": ("Checking nearby terrain and settlement patterns", "Compared placement definitions."),
    "study_sites": ("Reading authored floor plans", "Compared authored layouts."),
    "find_locations": ("Looking up existing locations", "Searched the location index."),
    "view_reference": ("Rendering a reference floor", "Inspected a reference floor."),
    "compare_tiles": ("Comparing tile appearances", "Compared game tiles."),
    "compare_props": ("Generating native samples", "Compared generated objects."),
    "preview_area": ("Generating the proposed room", "Inspected a generated room."),
    "browse_tiles": ("Browsing related tiles", "Checked matching terrain and furniture."),
    "inspect_location": ("Checking an existing location's floors", "Checked an existing location's floors."),
    "describe_reference": ("Reading a reference location", "Inspected a reference map."),
}


def image_input(image):
    if image.source.startswith("tile samples"):
        label = image.source
    else:
        label = f"{image.source[:1].upper() + image.source[1:]} content, floor {image.z}, inclusive x/y bounds {image.bounds} (north up)."
    if image.source == "native generated" or image.source.startswith("Engine preview"):
        label += " Exterior vehicle view and exposed items. Sealed or adjacent-only contents are hidden."
    elif image.source.startswith("Map "):
        label += " I marks items, M marks monsters, S marks deferred spawns, and V marks vehicles."
    return label, BinaryContent(data=image.png, media_type="image/png", vendor_metadata={"detail": "high"})


def image_tokens(image):
    width, height = unpack_from(">II", image.png, 16)
    # Reserve for image patches with room for model-specific overhead. Reconcile with reported usage.
    return 256 + 3 * ceil(width / 32) * ceil(height / 32)


def input_weights(prompt, lookups, instructions, available, context_size, image_cost):
    """Relative request sizes in bytes. Only totals and cached tokens come from the provider."""
    weights = Counter({"instructions": len(instructions.encode())})
    for name, value in prompt.items():
        weights[f"context.{name}"] = len(_encode({name: value}).encode())
    for row in lookups:
        weights[f"lookup.{row['tool']}"] += len(_encode(row).encode())
    for tool in available:
        weights[f"schema.{tool['name']}"] = len(_encode(tool).encode())
    weights["framing"] = max(0, context_size - sum(weights.values()))
    if image_cost:
        weights["images"] = image_cost * 3  # Same text-to-token ratio used by the request budget.
    return weights


def construction_schema(name, schema, handlers, *, components=True):
    # The complete proposal schema is already on submit_design. Keep the original validators
    # for preview and dry-run calls, without publishing three copies of the same definitions.
    proposal = {"type": "object", "properties": {}, "additionalProperties": True,
                "description": "The same arguments as submit_design."}
    if name == "check_area":
        return {**proposal, "properties": {"save_as": schema["properties"]["save_as"]}}
    if (name not in {"inspect_drawing", "preview_area"}
            and "Station" not in schema.get("$defs", {})
            and (components or not (COMPONENT_OPERATIONS | {"Additions"}) & schema.get("$defs", {}).keys())
            and not {"borrow", "nested"} & schema["properties"].keys()):
        return schema
    schema = deepcopy(schema)
    if name == "inspect_drawing" and "preview" in schema["properties"]:
        # Validate previews with the submission models without paying for a second copy of the drawing tools.
        schema.pop("$defs", None)
        schema["properties"]["preview"] = {**proposal, "description": (
            "Provisional floors as in submit_design." if "save_as" in schema["properties"] else
            "Provisional edits, groups, floors or wall_exceptions as in submit_design."
        )}
        if "fit" in schema["properties"]:
            shape = "Temporary {floors:[{z,paint:[{asset,cells}],omit:[[x,y]]"
            if components:
                shape += ",arrangements:[{layout,at,turn,mirror,repeat,stride}]"
            schema["properties"]["fit"] = {**proposal, "description": (
                shape + "}]}. All but z optional. Use absolute coordinates after any preview edits."
            )}
    if name == "preview_area":
        schema.pop("$defs", None)
        schema["properties"]["proposal"] = proposal
    area = "borrow" in schema["properties"]
    if area and "room_example" not in handlers:
        schema["properties"].pop("borrow", None)
        schema.get("$defs", {}).pop("Borrow", None)
    if (area and "find_arrangements" not in handlers or not components) and "nested" in schema["properties"]:
        schema["properties"].pop("nested", None)
        schema.get("$defs", {}).pop("NativeLayout", None)
    if "Station" in schema.get("$defs", {}) and "find_arrangements" not in handlers:
        schema["$defs"]["Station"]["properties"].pop("layout", None)
    if not components:
        definitions = schema.get("$defs", {})
        if "Additions" in definitions:
            definitions["Additions"]["properties"].pop("arrangements", None)
            definitions.pop("Placement", None)
        if removed := COMPONENT_OPERATIONS & definitions.keys():
            for operation in removed:
                definitions.pop(operation)
            refs = {f"#/$defs/{operation}" for operation in removed}
            for key, field in (("Edit", "value"), ("Level", "elements"), ("SketchLevel", "elements")):
                if key in definitions:
                    prop = definitions[key]["properties"][field]
                    union = prop.get("items", prop)["anyOf"]
                    union[:] = [e for e in union if e.get("$ref") not in refs]
    return schema


class DesignSchema(OpenAIJsonSchemaTransformer):
    """Coordinates are fixed-length homogeneous arrays in the Responses tools."""

    def transform(self, schema):
        if items := schema.pop("prefixItems", None):
            if not all(item == items[0] for item in items):
                raise ValueError("Response tools use uniform coordinate tuples.")
            schema["items"] = items[0]
        return super().transform(schema)


class DesignModel(OpenAIResponsesModel):
    """Stream a decision without relying on provider-side conversation state."""

    def _process_provider_details(self, response):
        # The usual finish reason loses a bare 'incomplete'. A failed stream can still be billable.
        reason = response.error.code if response.error else getattr(response.incomplete_details, "reason", None)
        return {"status": response.status, "reason": reason, "metered": response.usage is not None}

    async def request(self, messages, model_settings, model_request_parameters):
        async with self.request_stream(messages, model_settings, model_request_parameters) as stream:
            try:
                async for _ in stream:
                    pass
            except ModelAPIError:
                if (stream.provider_details or {}).get("status") != "failed":
                    raise
                return ModelResponse(parts=[], usage=stream.usage, provider_details=stream.provider_details)
            return stream.get()


@dataclass(kw_only=True, repr=False)
class Decision(AbstractCapability):
    """Own the context and limits of a single decision, including its lookup rounds."""

    repo: "Repository"
    budget: "Budget"
    stage: str
    model: type[Model]
    construction: bool
    checkpoint: development.DecisionState | None
    instructions: str
    prompt: dict
    images: list[FloorImage]
    lookups: list[dict]
    discovered: dict
    lookup_limit: int
    handlers: dict[str, tuple[type[Model], str, Callable | None]]
    components: bool
    resolve: Callable[[Model], Model]

    def tool(self, name, schema, description, read):
        async def lookup(query: schema):
            args = query.model_dump(mode="json", exclude_unset=True)
            if self.construction:
                if any(row["tool"] == name and row.get("arguments") == args
                       and not (isinstance(row["result"], dict) and "error" in row["result"]) for row in self.lookups):
                    return
                self.budget.decision_activity(lookups=1)
            action, done = LOOKUP_ACTIONS.get(name, ("Checking design requirements", "Checked design requirements."))
            self.budget.progress(action)
            try:
                output = await read(query) if asyncio.iscoroutinefunction(read) else await asyncio.to_thread(read, query)
            except ValueError as error:
                if isinstance(error, SpatialError):
                    code = error.issue["code"]
                    if code == "budget" or code == "rendering" and self.stage == development.REVIEW:
                        raise
                output = {"error": str(error)[:1000]}
            self.budget.progress(action, done=done)
            if isinstance(output, FloorImage):
                self.crops.append(output)
                return
            if name == "study_sites" and isinstance(output, list):
                while len(output) > 1 and len(_encode(output)) > 12_000:
                    output.pop()
            if name == "room_example" and isinstance(output, tuple):
                output, images = output
                self.crops.extend(images)
            if len(_encode(output)) > 12_000:
                output = {"error": "Result too large. Narrow your query."}
            if args.get("save_as"):
                # Only the checkpoint needs the full trial. Keep the query and its evidence for the next round.
                args = {k: v for k, v in args.items() if k != "preview" and (name != "check_area" or k == "save_as")}
            row = {"tool": name, "arguments": args, "result": output}
            if self.construction:
                design_context.remember_assets(self.repo, self.discovered, row)
            self.lookups.append(row)

        return Tool(lookup, name=name, description=description, sequential=True, strict=not self.construction)

    def compact(self, tools):
        if not self.construction:
            return tools
        return [replace(t, parameters_json_schema=construction_schema(
            t.name, t.parameters_json_schema, self.handlers, components=self.components,
        )) for t in tools]

    async def prepare_tools(self, ctx, tool_defs):
        # Declare only this decision's tools, but keep their schemas stable across lookup rounds.
        limit = self.lookup_limit if self.construction else self.remaining
        return self.compact(tool_defs) if limit else []

    async def prepare_output_tools(self, ctx, tool_defs):
        return self.compact(tool_defs)

    def can_call(self, name):
        if self.handlers[name][2] is not None:
            return bool(self.remaining)
        return not (self.model == development.SpatialChoice and self.remaining and not self.lookups)

    def feedback(self, error):
        if isinstance(error, ValidationError):
            errors = error.errors(include_input=False, include_url=False, include_context=False)
            self.issue = "; ".join(f"{'.'.join(map(str, e['loc']))}: {e['msg']}" for e in errors)[:1000]
        else:
            self.issue = str(error)[:1000]
        if self.construction:
            self.budget.decision_activity(failure=self.issue)
        raise ModelRetry(self.issue)

    async def on_output_validate_error(self, ctx, *, output_context, output, error):
        self.feedback(error)

    async def on_tool_validate_error(self, ctx, *, call, tool_def, args, error):
        self.feedback(error)

    def prompt_parts(self, prompt):
        """Rebuild just this decision's bounded history, with the changing state last."""
        if not self.construction:
            yield {**prompt, "tool_results": self.lookups, "remaining_lookups": self.remaining}, [
                *self.images, *self.detail,
            ], False
            return
        reference, working, updates = design_context.prompt_sections(self.stage, prompt)
        if reference:
            yield reference, [], True
        if working or self.images:
            yield working, self.images, True
        # Preserve the prior round's boundary when appending a batch. Eviction can only
        # invalidate the lookup suffix. At most four explicit breakpoints per request.
        if self.lookups and (not self.lookup_ends or self.lookup_ends[-1] is not self.lookups[-1]):
            self.lookup_ends = [*self.lookup_ends[-1:], self.lookups[-1]]
        for row in self.lookups:
            yield {"tool_results": [row]}, [], any(row is end for end in self.lookup_ends)
        yield {**updates, "remaining_lookups": self.remaining}, self.detail, False

    async def prepare_model_request(self, ctx, request_context):
        if self.crops:
            self.detail, self.crops = self.crops, []
        while self.construction and len(self.lookups) > 1 and len(_encode(self.lookups)) > MAX_LOOKUP_CONTEXT_BYTES:
            self.lookups.pop(0)
        if self.pending and self.checkpoint:
            self.checkpoint.lookup_rounds += 1
            self.checkpoint.lookups = list(self.lookups)
            self.budget.publish(self.budget)
        self.pending = False
        available = request_context.model_request_parameters.tool_defs
        remaining = self.remaining
        prompt = design_context.with_discoveries(self.repo, self.stage, self.prompt, self.discovered, self.lookups)
        if self.issue:
            prompt = {**prompt, "validation_error": self.issue}
        parts = []
        size = image_cost = 0
        for fields, images, cache in self.prompt_parts(prompt):
            text = _encode(fields)
            content = [text]
            size += len(text.encode())
            for image in images:
                label, binary = image_input(image)
                content.extend((label, binary))
                size += len(label.encode())
                image_cost += image_tokens(image)
            if cache and self.explicit_cache:
                content.append(CachePoint())
            parts.append(UserPromptPart(content if len(content) > 1 else text))
        request_context.messages = [ModelRequest(parts=parts)]
        tools = [{"type": "function", "name": t.name, "description": t.description, "strict": t.strict,
                  "parameters": t.parameters_json_schema} for t in available.values()]
        if self.construction or self.budget.semantic:
            size += len(self.instructions.encode()) + len(_encode(tools).encode()) + 512
        self.estimate = size // 3 + image_cost if self.construction else size
        self.weights = input_weights(prompt, self.lookups, self.instructions, tools, size, image_cost)
        maximum = self.budget.request(self.estimate, output_limit=self.output_limit)
        request_context.model_settings = {
            "openai_store": False, "max_tokens": maximum, "openai_reasoning_effort": self.effort,
            "parallel_tool_calls": self.construction and bool(remaining),
        }
        if self.explicit_cache and len(parts) > 1:
            request_context.model_settings["openai_prompt_cache_options"] = {"mode": "explicit"}
        allowed = [name for name in available if self.can_call(name)]
        if len(allowed) != len(available):
            request_context.model_settings["tool_choice"] = allowed
        self.budget.progress("Waiting for the designer")
        return request_context

    async def wrap_model_request(self, ctx, *, request_context, handler):
        started = time.monotonic()
        try:
            return await handler(request_context)
        finally:
            if self.construction:
                self.budget.decision_activity(model_seconds=time.monotonic() - started)

    async def after_model_request(self, ctx, *, request_context, response):
        info = response.provider_details or {}
        if info.get("metered"):
            u = response.usage
            self.budget.record(u.input_tokens, u.output_tokens, cached=u.cache_read_tokens, components=self.weights)
        if info.get("status") != "completed":
            reason = info.get("reason") or info.get("status")
            if self.construction and reason == "max_output_tokens":
                if request_context.model_settings["max_tokens"] < self.output_limit:
                    raise self.budget.exhausted("tokens", needed_tokens=self.estimate + self.output_limit)
                if not self.extended:
                    self.extended = True
                    self.output_limit *= 2
                    raise RetryModelRequest()
            if (self.construction and not self.interrupted
                    and reason in {"server_error", "timeout", "max_messages", "incomplete"}):
                self.interrupted = True
                self.budget.decision_activity(failure=f"Interrupted response ({reason}).")
                if self.effort:
                    self.effort = "low"
                raise RetryModelRequest()
            raise SpatialError("provider", f"Unfinished response ({reason or 'stream ended'}).")

        available = request_context.model_request_parameters.tool_defs
        calls = response.tool_calls
        if not calls or len(calls) > (12 if self.construction else 1) or any(
            c.tool_name not in available or not self.can_call(c.tool_name) for c in calls
        ):
            self.feedback("Use only available tools within the batch limit.")
        outputs = [call for call in calls if self.handlers[call.tool_name][2] is None]
        if len(outputs) > 1:
            raise SpatialError("design", f"The {self.stage} stage did not submit a usable design. Choose one submission.")
        if any(len(c.args_as_json_str()) > (192_000 if self.construction and c in outputs else 64_000) for c in calls):
            raise SpatialError("provider", "Tool arguments exceeded the limit.")
        self.issue = None
        self.pending = not outputs
        if self.pending:
            self.remaining = max(0, self.remaining - 1)
        return replace(response, parts=outputs) if outputs else response

    def validate(self, result):
        return self.resolve(result)

    async def run(self, client):
        self.crops, self.detail, self.issue = [], [], None
        self.lookup_ends = []
        self.extended = self.interrupted = False
        self.remaining = max(0, self.lookup_limit - (self.checkpoint.lookup_rounds if self.checkpoint else 0))
        self.pending = False
        self.output_limit = 12_000 if self.construction and self.stage in {
            *development.DRAWING_STAGES, development.OPTIONS, development.PROGRAM, development.ARCHITECTURE,
            development.FURNISH, development.POPULATE, development.SCENE,
        } else 6000
        active_model = os.environ.get("MAP_EDITOR_OPENAI_MODEL") or DEFAULT_MODEL
        self.effort = None
        if self.construction and active_model == DEFAULT_MODEL:
            self.effort = "medium" if self.stage in {
                *development.BRIEFING, *development.DRAWING_STAGES, development.INDEPENDENT, development.PROGRAM,
                development.ARCHITECTURE, development.FURNISH, development.SCENE, development.CRITIQUE, development.REVIEW,
            } else "low"
        backend = DesignModel(active_model, provider=OpenAIProvider(openai_client=client), profile={
            "json_schema_transformer": DesignSchema,
            "openai_supports_encrypted_reasoning_content": False,
            "openai_responses_supports_reasoning_context": False,
            "openai_responses_stable_instructions_as_input": self.construction,
            **({"openai_system_prompt_role": "developer"} if self.construction else {}),
        })
        self.explicit_cache = self.construction and backend.profile.get("openai_supports_prompt_cache_breakpoints", False)
        tools, outputs = [], []
        for name, (schema, description, read) in self.handlers.items():
            if read is None:
                outputs.append(ToolOutput(schema, name=name, description=description, strict=not self.construction))
            else:
                tools.append(self.tool(name, schema, description, read))
        agent = Agent(backend, name=f"location_{self.stage}", instructions=self.instructions,
                      toolsets=[FunctionToolset(tools)], output_type=outputs, capabilities=[self])

        @agent.output_validator
        async def validate(result):
            try:
                resolved = await asyncio.to_thread(self.validate, result)
            except ValueError as error:
                if self.construction and isinstance(result, self.model):
                    rejected = result.model_dump(mode="json", by_alias=True, exclude_unset=True)
                    self.prompt["rejected_proposal"] = rejected
                    if self.checkpoint:
                        self.checkpoint.rejected = rejected
                        if isinstance(error, SpatialError):
                            self.checkpoint.issue = error.issue
                self.feedback(error)
            if self.checkpoint:
                self.checkpoint.lookup_rounds = 0
            return resolved

        try:
            limits = UsageLimits(request_limit=self.remaining + 4)  # Final answer, repair, interruption and extension.
            return (await agent.run(usage_limits=limits)).output
        except (AgentRunError, UserError) as error:
            if self.issue and not isinstance(error, ModelAPIError):
                raise SpatialError("design", self.issue) from error
            raise SpatialError("provider", _api_error(error)) from error
