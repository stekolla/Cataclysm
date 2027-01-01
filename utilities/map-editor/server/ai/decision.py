"""One bounded Pydantic AI conversation per location design decision."""

import asyncio
import os
import time
from collections import Counter
from collections.abc import Callable
from copy import deepcopy
from dataclasses import dataclass, field, replace
from math import ceil
from struct import unpack_from
from typing import TYPE_CHECKING

from pydantic import ValidationError
from pydantic_ai import (
    Agent,
    BinaryContent,
    CachePoint,
    FunctionToolset,
    ModelMessage,
    ModelRequest,
    ModelResponse,
    ModelRetry,
    RetryModelRequest,
    Tool,
    ToolCallPart,
    ToolOutput,
    ToolReturn,
    ToolReturnPart,
    UsageLimits,
    UserPromptPart,
)
from pydantic_ai.capabilities import AbstractCapability
from pydantic_ai.exceptions import AgentRunError, ModelAPIError, UserError
from pydantic_ai.models.openai import OpenAIResponsesModel
from pydantic_ai.profiles.openai import OpenAIJsonSchemaTransformer
from pydantic_ai.providers.openai import OpenAIProvider
from pydantic_ai.run import AgentRunResult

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
    "browse_tiles": ("Browsing terrain and fixtures", "Checked matching terrain, furniture and equipment."),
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
    elif image.source.startswith("Annotated "):
        label += " I marks items, M marks monsters, S marks deferred spawns, and V marks vehicles."
    return label, BinaryContent(data=image.png, media_type="image/png", vendor_metadata={"detail": "high"})


def image_tokens(image):
    data = image.data if isinstance(image, BinaryContent) else image.png
    width, height = unpack_from(">II", data, 16)
    # Reserve for image patches with room for model-specific overhead. Reconcile with reported usage.
    return 256 + 3 * ceil(width / 32) * ceil(height / 32)


def input_weights(prompt, messages, instructions, available):
    """Estimate the actual history sent, including replayed outputs and native tool images."""
    weights = Counter({"instructions": len(instructions.encode()), "framing": 512})
    context_size = 0
    for message in messages:
        if isinstance(message, ModelResponse):
            # Use metered generation size for reasoning, never the length of an opaque encrypted blob.
            arguments = sum(len(c.args_as_json_str().encode()) for c in message.tool_calls)
            weights["history"] += max(arguments, message.usage.output_tokens * 3)
            continue
        for part in message.parts:
            if isinstance(part, ToolReturnPart):
                key = f"lookup.{part.tool_name}"
                items = part.content_items(mode="str") if part.files else [part.model_response_str()]
            elif isinstance(part, UserPromptPart):
                key = None
                items = [part.content] if isinstance(part.content, str) else part.content
            else:
                continue
            for item in items:
                if isinstance(item, BinaryContent):
                    weights["images"] += image_tokens(item) * 3
                elif isinstance(item, str):
                    if key:
                        weights[key] += len(item.encode())
                    else:
                        context_size += len(item.encode())
    for name, value in prompt.items():
        weights[f"context.{name}"] = len(_encode({name: value}).encode())
    context_estimate = sum(size for key, size in weights.items() if key.startswith("context."))
    weights["framing"] += max(0, context_size - context_estimate)
    for tool in available:
        weights[f"schema.{tool['name']}"] = len(_encode(tool).encode())
    return weights


def construction_schema(name, schema, handlers, *, components=True, include_encounters=True):
    # The complete proposal schema is already on submit_design. Keep the original validators
    # for preview and dry-run calls, without publishing three copies of the same definitions.
    proposal = {"type": "object", "properties": {}, "additionalProperties": True,
                "description": "The same arguments as submit_design."}
    if name == "check_area":
        return {**proposal, "properties": {"save_as": schema["properties"]["save_as"]}}
    if not include_encounters:
        # The same stock declarations appear in full plans, furnishing revisions and patches.
        schema = deepcopy(schema)
        definitions = schema.get("$defs", {})
        definitions.pop("Encounter", None)
        for record in (schema, *definitions.values()):
            properties = record.get("properties", {})
            properties.pop("encounters", None)
            if removal := properties.get("remove_population"):
                removal["items"]["pattern"] = r"^(stock|terrain_stock|items):[0-9]{1,3}$"
            kind = properties.get("kind", {})
            if "monstergroup" in kind.get("enum", ()):
                kind["enum"].remove("monstergroup")
                properties.pop("use", None)
            if "monster" in kind.get("enum", ()):
                kind["enum"].remove("monster")
    if (name not in {"inspect_drawing", "preview_area"}
            and "Station" not in schema.get("$defs", {})
            and (components or not (COMPONENT_OPERATIONS | {"Additions"}) & schema.get("$defs", {}).keys())
            and not {"borrow", "nested"} & schema["properties"].keys()):
        return schema
    if include_encounters:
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


@dataclass(repr=False)
class DecisionHistory:
    """Native history for one live decision. Never attach it to a serializable draft."""

    checkpoint: development.DecisionState | None = None
    messages: list[ModelMessage] = field(default_factory=list)
    result: AgentRunResult | None = None
    fields: dict = field(default_factory=dict)
    images: list[FloorImage] = field(default_factory=list)
    lookups: list[dict] = field(default_factory=list)
    expired: list[dict] = field(default_factory=list)
    saved_count: int = 0
    resume_text: str | None = None
    image_round: tuple[int, int] | None = None
    attempt: int = 0


@dataclass(kw_only=True, repr=False)
class Decision(AbstractCapability):
    """Own the context and limits of a single decision, including its lookup rounds."""

    repo: "Repository"
    budget: "Budget"
    stage: str
    model: type[Model]
    construction: bool
    checkpoint: development.DecisionState | None
    instructions: str = field(init=False)
    prompt: dict
    images: list[FloorImage]
    lookups: list[dict]
    discovered: dict
    lookup_limit: int
    handlers: dict[str, tuple[type[Model], str, Callable | None]]
    components: bool
    resolve: Callable[[Model], Model]
    include_encounters: bool = True
    review_crops: list[FloorImage] = field(default_factory=list)
    history: DecisionHistory = field(default_factory=DecisionHistory)
    disabled: set[str] = field(default_factory=set)

    def tool(self, name, schema, description, read):
        async def lookup(query: schema):
            if not self.pending:
                # An invalid submission can fall through to sibling calls under end_strategy="early".
                return {"skipped": "Submit separately from lookups.", "remaining_lookups": self.remaining}
            args = query.model_dump(mode="json", exclude_unset=True)
            if self.construction:
                if any(row["tool"] == name and row.get("arguments") == args
                       and not (isinstance(row["result"], dict) and "error" in row["result"]) for row in self.lookups):
                    return {"already_supplied": True, "remaining_lookups": self.remaining}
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
            images = []
            if isinstance(output, FloorImage):
                images, output = [output], None
            if name == "study_sites" and isinstance(output, list):
                while len(output) > 1 and len(_encode(output)) > 12_000:
                    output.pop()
            if name == "room_example" and isinstance(output, tuple):
                output, images = output
            if len(_encode(output)) > 12_000:
                output = {"error": "Result too large. Narrow your query."}
            if args.get("save_as"):
                # Pydantic AI retains the original call. Avoid duplicating full trials in the saved lookup log.
                args = {k: v for k, v in args.items() if k != "preview" and (name != "check_area" or k == "save_as")}
            payload = {"remaining_lookups": self.remaining}
            metadata = {}
            if output is not None:
                row = {"tool": name, "arguments": args, "result": output}
                if self.construction:
                    design_context.remember_assets(self.repo, self.discovered, row)
                metadata["index"] = len(self.history.expired) + len(self.lookups)
                self.lookups.append(row)
                payload["result"] = output
            if "furnishing_trials" in self.prompt:
                payload["furnishing_trials"] = self.prompt["furnishing_trials"]
            content = _encode(payload)
            if images:
                self.history.image_round = (self.history.attempt, self.remaining)
                metadata["image_round"] = self.history.image_round
                content = [content, *(item for image in images for item in image_input(image))]
            return ToolReturn(return_value=content, metadata=metadata)

        return Tool(lookup, name=name, description=description, sequential=True, strict=not self.construction)

    def compact(self, tools):
        if not self.construction:
            return tools
        return [replace(t, parameters_json_schema=construction_schema(
            t.name, t.parameters_json_schema, self.handlers, components=self.components,
            include_encounters=self.include_encounters,
        )) for t in tools]

    async def prepare_tools(self, ctx, tool_defs):
        # Declare only this decision's tools, but keep their schemas stable across lookup rounds.
        limit = self.lookup_limit if self.construction else self.remaining
        return self.compact(tool_defs) if limit else []

    async def prepare_output_tools(self, ctx, tool_defs):
        return self.compact(tool_defs)

    def can_call(self, name):
        if name in self.disabled:
            return False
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
        if isinstance(error, ValidationError) and output_context.tool_call:
            self.invalid_calls.add(output_context.tool_call.tool_call_id)
        self.feedback(error)

    async def on_tool_validate_error(self, ctx, *, call, tool_def, args, error):
        if isinstance(error, ValidationError):
            self.invalid_calls.add(call.tool_call_id)
        self.feedback(error)

    def initial_input(self):
        """Seed just this decision. The option-specific fields stay after the reusable prefix."""
        history = self.history
        if history.messages:
            # Keep earlier lookups, reasoning and images in place. Append only the correction.
            issue = history.checkpoint.issue
            feedback = {"error": issue["message"], **{k: v for k, v in issue.items() if k != "message"},
                        "remaining_lookups": self.remaining}
            changes = {k: v for k, v in self.prompt.items() if k != "issue" and v != history.fields.get(k)}
            if history.result is not None:
                # The completed output call already contains the rejected proposal.
                changes.pop("rejected_proposal", None)
                messages = history.result.all_messages(output_tool_return_content=_encode(feedback))
                history.result = None
            else:
                # Native validation ran out of retries without a usable output call.
                # Continue at the last complete request, never replay an unpaired call.
                messages = history.messages
                changes["validation_error"] = feedback
            history.fields.update(changes)
            history.attempt += 1
            # A narrow checkpoint repair can be widened after repeated failures.
            current = [_encode({"correction": changes, "task": "Correct the rejected submission. Keep valid work."})]
            if self.images and self.images != history.images:
                for image in self.images:
                    current.extend(image_input(image))
                history.images = self.images
            return messages, current
        prompt = design_context.with_discoveries(self.repo, self.stage, self.prompt, self.discovered, self.lookups)
        history.fields = prompt.copy()
        history.images = self.images
        if "furnishing_trials" in prompt:
            history.fields["furnishing_trials"] = list(prompt["furnishing_trials"])
        reference, working, updates = design_context.prompt_sections(self.stage, prompt)
        parts = []
        for fields, images in ((reference, []), (working, self.images)):
            if fields or images:
                content = [_encode(fields)]
                for image in images:
                    content.extend(image_input(image))
                if self.explicit_cache:
                    content.append(CachePoint())
                parts.append(UserPromptPart(content if len(content) > 1 else content[0]))
        # A checkpoint holds only the permitted evidence, never a previous run's assistant messages.
        history.saved_count = len(self.lookups)
        if history.saved_count:
            history.resume_text = _encode({"tool_results": self.lookups})
            parts.append(UserPromptPart(history.resume_text))
        return ([ModelRequest(parts=parts)] if parts else None), _encode({**updates, "remaining_lookups": self.remaining})

    def trim_result(self, part):
        """Keep the native result paired with its call even after its bulky evidence expires."""
        info = part.metadata or {}
        index = info.get("index")
        if index is not None and index < len(self.history.expired):
            return replace(part, content={"expired": True, "discovered_assets": self.history.expired[index]}, metadata=None)
        if "image_round" in info and info["image_round"] != self.history.image_round:
            return replace(part, content=part.content[0], metadata={"index": index})
        return part

    async def process_history(self, ctx, messages):
        # Let the agent retain model responses (including encrypted reasoning), calls and retries in order.
        # Trim evidence only, never split a turn or copy the conversation into the draft.
        history = self.history
        old_count = len(history.expired)
        while self.construction and len(self.lookups) > 1 and len(_encode(self.lookups)) > MAX_LOOKUP_CONTEXT_BYTES:
            row = self.lookups.pop(0)
            ids = {}
            design_context.remember_assets(self.repo, ids, row)
            history.expired.append(design_context.remaining_assets(
                self.repo, self.stage, history.fields, ids, self.lookups,
            ))
        if not self.invalid_calls and history.image_round is None and old_count == len(history.expired):
            return messages
        updated = []
        for message in messages:
            parts = []
            changed = False
            for part in message.parts:
                original = part
                if isinstance(part, ToolReturnPart):
                    part = self.trim_result(part)
                elif isinstance(part, ToolCallPart) and part.tool_call_id in self.invalid_calls:
                    # Validation errors identify the field. Do not echo arbitrary malformed input.
                    part = replace(part, args={})
                elif (isinstance(part, UserPromptPart) and old_count < history.saved_count
                      and old_count != len(history.expired) and part.content == history.resume_text):
                    count = max(0, history.saved_count - len(history.expired))
                    history.resume_text = _encode({"tool_results": self.lookups[:count],
                                                   "prior_assets": history.expired[:history.saved_count]})
                    part = replace(part, content=history.resume_text)
                changed |= part is not original
                parts.append(part)
            updated.append(replace(message, parts=parts) if changed else message)
        self.invalid_calls.clear()
        return updated

    async def prepare_model_request(self, ctx, request_context):
        if self.history.checkpoint is not None:
            self.history.messages = list(request_context.messages)
            self.history.lookups = self.lookups
        if self.pending and self.checkpoint:
            self.checkpoint.lookup_rounds += 1
            self.checkpoint.lookups = list(self.lookups)
            self.budget.publish(self.budget)
        self.pending = False
        available = request_context.model_request_parameters.tool_defs
        tools = [{"type": "function", "name": t.name, "description": t.description, "strict": t.strict,
                  "parameters": t.parameters_json_schema} for t in available.values()]
        # Add details to this request only. Drop the lowest priority view first to
        # preserve the output allowance, full floors and text even on a retry.
        crops = self.review_crops
        while True:
            messages = request_context.messages
            if crops:
                content = [_encode({"room_views": "Details from the same floors."})]
                for image in crops:
                    content.extend(image_input(image))
                messages = [*messages, ModelRequest(parts=[UserPromptPart(content)])]
            self.weights = input_weights(self.history.fields, messages, self.instructions, tools)
            size = sum(self.weights.values())
            self.estimate = size // 3 if self.construction else size
            if not crops or self.estimate + self.output_limit <= self.budget.limits.tokens - self.budget.budget_tokens:
                request_context.messages = messages
                break
            crops = crops[:-1]
        maximum = self.budget.request(self.estimate, output_limit=self.output_limit)
        request_context.model_settings = {
            "openai_store": False, "max_tokens": maximum,
            # Keep the prefix stable. tool_choice below closes exhausted lookups.
            "parallel_tool_calls": self.construction,
        }
        if self.explicit_cache:
            # Keep the marked shared prefix. Native tool results also benefit from the implicit end marker.
            mode = "implicit" if self.lookup_limit else "explicit"
            request_context.model_settings["openai_prompt_cache_options"] = {"mode": mode}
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
            self.budget.record(u.input_tokens, u.output_tokens, cached=u.cache_read_tokens,
                               written=u.cache_write_tokens, components=self.weights)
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
        # Agent's early end strategy skips lookups submitted alongside a final answer.
        # Dropping response parts here would also discard the reasoning preceding a rejected answer.
        return response

    def validate(self, result):
        return self.resolve(result)

    async def run(self, client):
        self.issue = None
        self.invalid_calls = set()
        if self.history.messages:
            self.lookups = self.history.lookups
        self.extended = self.interrupted = False
        self.remaining = max(0, self.lookup_limit - (self.checkpoint.lookup_rounds if self.checkpoint else 0))
        self.pending = False
        self.output_limit = 12_000 if self.construction and self.stage in {
            *development.DRAWING_STAGES, development.OPTIONS, development.PROGRAM, development.ARCHITECTURE,
            development.FURNISH, development.POPULATE, development.SCENE,
        } else 6000
        active_model = os.environ.get("MAP_EDITOR_OPENAI_MODEL") or DEFAULT_MODEL
        backend = DesignModel(
            active_model, provider=OpenAIProvider(openai_client=client), settings={"thinking": "medium"},
            profile={
                "json_schema_transformer": DesignSchema,
                # Keep native per-model encrypted reasoning and reasoning context support.
                "openai_responses_stable_instructions_as_input": True,
                "openai_system_prompt_role": "developer",
            },
        )
        self.explicit_cache = self.construction and backend.profile.get("openai_supports_prompt_cache_breakpoints", False)
        tools, outputs = [], []
        for name, (schema, description, read) in self.handlers.items():
            if read is None:
                outputs.append(ToolOutput(schema, name=name, description=description, strict=not self.construction))
            else:
                tools.append(self.tool(name, schema, description, read))
        agent = Agent(backend, name=f"location_{self.stage}", instructions=self.instructions, end_strategy="early",
                      toolsets=[FunctionToolset(tools)], output_type=outputs, capabilities=[self])

        @agent.output_validator
        async def validate(result):
            try:
                resolved = await asyncio.to_thread(self.validate, result)
            except ValueError as error:
                if self.construction and self.checkpoint and isinstance(result, self.model):
                    self.checkpoint.rejected = result.model_dump(mode="json", by_alias=True, exclude_unset=True)
                    if isinstance(error, SpatialError):
                        self.checkpoint.issue = error.issue
                self.feedback(error)
            if self.checkpoint:
                self.checkpoint.lookup_rounds = 0
            return resolved

        try:
            limits = UsageLimits(request_limit=self.remaining + 4)  # Final answer, repair, interruption and extension.
            history, current = self.initial_input()
            result = await agent.run(current, message_history=history, usage_limits=limits)
            if self.history.checkpoint is not None:
                self.history.result = result
            return result.output
        except (AgentRunError, UserError) as error:
            if self.issue and not isinstance(error, ModelAPIError):
                raise SpatialError("design", self.issue) from error
            raise SpatialError("provider", _api_error(error)) from error
