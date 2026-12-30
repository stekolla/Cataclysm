"""Explore named furnishing alternatives on one accepted drawing or active set of rooms."""

import asyncio
from collections.abc import Callable
from dataclasses import dataclass

from pydantic import StrictInt

from .. import development as dev
from .. import drawing_workspace
from ..design import Model, Name, SpatialError
from .decision import Decision


class Selection(Model):
    trial: Name


class View(Selection):
    z: StrictInt
    bounds: tuple[StrictInt, StrictInt, StrictInt, StrictInt] | None = None


class AreaCheck(dev.ComposeArea):
    save_as: Name | None = None


@dataclass(kw_only=True, repr=False)
class Furnisher(Decision):
    """Only the selected additions leave this run. A paused run keeps its named trials."""

    check: Callable
    render: Callable | None

    def __post_init__(self):
        self.trials = self.checkpoint.furnishing_trials if self.checkpoint else {}
        self.prompt["furnishing_trials"] = list(self.trials)
        self.instructions += (
            " Decide which uncertainties warrant a search, spatial test or visual comparison. "
            f"Keep up to {dev.MAX_FURNISHING_TRIALS} alternatives with save_as. Use a fresh name for each revision. "
            "Choose a saved trial with select_furnishing or submit directly with submit_design."
        )
        self.handlers["select_furnishing"] = (Selection, "Submit a checked furnishing trial by name.", None)
        if self.model is dev.FurnishDrawing:
            self.instructions += (
                " Use inspect_drawing with preview and save_as to test additions. Check routes between doors, "
                "fixtures and work areas. Give trial to inspect a saved alternative or combine it with preview "
                "to replace just the listed floors."
            )
            schema, description, self.measure = self.handlers["inspect_drawing"]
            self.handlers["inspect_drawing"] = (schema, description, self.inspect)
            if self.render:
                self.handlers["view_furnishing"] = (
                    View, "Render one trial floor with furniture. Optional bounds are inclusive [x,y,right,bottom].",
                    self.view,
                )
        else:
            self.instructions += " Use save_as in check_area to keep the checked proposal for these active spaces."
            self.handlers["check_area"] = (AreaCheck, self.handlers["check_area"][1], self.check_area)
            if self.render and "preview_area" in self.handlers:
                self.handlers["preview_area"] = (
                    dev.AreaPreview, "Render a trial, proposal or current space. Seed 29 checks variation.",
                    self.preview_area,
                )

    async def prepare_output_tools(self, ctx, tool_defs):
        if not self.trials:
            tool_defs = [t for t in tool_defs if t.name != "select_furnishing"]
        return await super().prepare_output_tools(ctx, tool_defs)

    def trial(self, name):
        if not isinstance(self.trials.get(name), self.model):
            raise SpatialError("design", "Choose an existing name from furnishing_trials.")
        return self.trials[name]

    async def measure_trial(self, name, proposal, measure, query):
        if name and (name in self.trials or len(self.trials) >= dev.MAX_FURNISHING_TRIALS):
            raise SpatialError("design", "Use a new trial name within the trial limit.")
        result = await asyncio.to_thread(measure, query)
        if name:
            self.trials[name] = proposal
            self.prompt["furnishing_trials"].append(name)
        return result

    async def inspect(self, query):
        proposal = query.preview
        if query.save_as and not proposal:
            raise SpatialError("design", "Supply a preview to save a trial.")
        if query.trial:
            base = self.trial(query.trial)
            if proposal:
                replaced = {part.z for part in proposal.floors}
                proposal = dev.FurnishDrawing(
                    floors=[part for part in base.floors if part.z not in replaced] + proposal.floors,
                )
            else:
                proposal = base
        inspection = query.model_copy(update={"preview": proposal})
        return await self.measure_trial(query.save_as, proposal, self.measure, inspection)

    async def check_area(self, query):
        proposal = dev.ComposeArea.model_validate(query.model_dump(by_alias=True, exclude_unset=True, exclude={"save_as"}))
        return await self.measure_trial(query.save_as, proposal, self.check, proposal)

    async def preview_area(self, query):
        if query.trial:
            if query.proposal:
                raise SpatialError("design", "Choose either a saved trial or a new proposal.")
            query = query.model_copy(update={"proposal": self.trial(query.trial)})
        return await self.render(query)

    def view(self, query):
        drawing = self.check(self.trial(query.trial))
        sheet = next((s for s in drawing.floors if s.z == query.z), None)
        if sheet is None:
            raise SpatialError("query", "Choose a floor in the accepted drawing.")
        extent = drawing_workspace.floor_bounds(sheet)
        x, y, right, bottom = query.bounds or extent
        if not (extent[0] <= x <= right <= extent[2] and extent[1] <= y <= bottom <= extent[3]):
            raise SpatialError("query", "Keep the crop inside the trial floor.")
        image = self.render(sheet.z, drawing_workspace.floor_preview(self.repo, sheet), query.bounds or extent)
        image.source = f"Furnishing trial {query.trial}"
        return image

    def validate(self, result):
        proposal = self.trial(result.trial) if isinstance(result, Selection) else self.resolve(result)
        if isinstance(proposal, self.model):
            self.check(proposal)
        return proposal
