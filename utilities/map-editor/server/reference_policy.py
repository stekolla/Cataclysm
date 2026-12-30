"""Reference permissions for location design. The draft itself is always visible."""

import re

from .design import Model


_SOURCE = (
    r"(?:(?:any|the|a|an|other|existing|supplied|external|authored|pre|built|prebuilt|generated|"
    r"reference|sample|fully|furnished|furniture|furnishing|room|building|house|location|site|floor|"
    r"map|design|example|layout|game|in|provided|previous|prior|visual|of|these|those)\s+){0,8}"
    r"(?P<source>examples?|references?|precedents?|plans?|floorplans?|layouts?|maps?|samples?)\b"
)
_OPT_OUT = re.compile(
    r"\b(?:without|no|avoid|skip|exclude|never|do not|don't|must not|cannot|can't|not using|"
    r"refrain from|independent of)\s+"
    r"(?:(?:please|want|you|to|be|given|using|use|rely|relying|on|consult|consulting|look|looking|"
    r"at|include|including|show|showing|providing|provide|copy|copying|refer|referring|draw|drawing|"
    r"from|access|accessing|pull|pulling|in|see|seeing|view|viewing|read|reading)\s+){0,8}" + _SOURCE
)
_CONTINUATION = re.compile(r"\s*(?:,\s*(?:(?:and|or|nor)\s+)?|(?:and|or|nor|/)\s*)" + _SOURCE)

_PLAN_TOOLS = {"find_locations", "inspect_location", "describe_reference", "study_sites", "view_reference",
               "study_patterns", "study_placement", "discover_settings", "room_example", "study_rooms"}
_EXAMPLE_TOOLS = {"furniture_examples", "study_groups", "compare_props"}
_COMPONENT_TOOLS = {"find_arrangements", "find_layouts", "station_options", "view_component"}
_NO_COMPONENTS = re.compile(r"\b(?:without|no|avoid|skip|exclude|do not use|don't use)\s+"
                            r"(?:(?:any|standard|standardized|reusable|library|architectural|furniture)\s+)*"
                            r"(?:components?|templates?|arrangements?|details?)\b")


class ReferencePolicy(Model):
    plans: bool = True
    furnished_examples: bool = True
    components: bool | None = None
    scale_guidance: bool = True

    @property
    def use_components(self):
        # Older saved jobs excluded the library along with furnished examples.
        return self.furnished_examples if self.components is None else self.components

    def restrict(self, *texts):
        """An explicit exclusion overrides defaults and persists when a job resumes."""
        plans, examples = self.plans, self.furnished_examples
        components, scale = self.components, self.scale_guidance
        for text in texts:
            if not text:
                continue
            text = text.casefold().replace("’", "'").replace("-", " ")
            if _NO_COMPONENTS.search(text):
                components = False
            if re.search(r"\b(?:without|no|skip|avoid|exclude) (?:scale|sizing|size) guidance\b", text):
                scale = False
            if re.search(r"\b(?:reference|example) free\b", text):
                plans = examples = False
                if components:
                    components = False
            for match in _OPT_OUT.finditer(text):
                while match:
                    source = match["source"]
                    if source.startswith(("example", "sample", "reference", "precedent")) or "furnish" in match[0]:
                        examples = False
                        if components:
                            components = False
                    if not source.startswith(("example", "sample")):
                        plans = False
                    match = _CONTINUATION.match(text, match.end())
        return ReferencePolicy(plans=plans, furnished_examples=examples, components=components, scale_guidance=scale)

    @property
    def full_plans(self):
        # Existing site previews and grids can include furniture.
        return self.plans and self.furnished_examples

    def allows(self, tool):
        if tool in _COMPONENT_TOOLS:
            return self.use_components
        if tool in {"discover_settings", "compare_props"} and not self.use_components:
            return False
        if tool in _PLAN_TOOLS:
            return self.full_plans
        if tool in _EXAMPLE_TOOLS:
            return self.furnished_examples
        return True


def for_draft(draft):
    return draft.reference_policy.restrict(
        draft.brief, draft.revision, draft.site_constraints.notes if draft.site_constraints else None,
        draft.turn.message if draft.turn else None,
    )


def enforce(draft):
    """Apply the current request to saved evidence before starting or resuming a decision."""
    policy = draft.reference_policy = for_draft(draft)
    if not policy.full_plans:
        draft.references = []
        draft.study_sources = []
    if draft.decision and (not policy.full_plans or not policy.use_components):
        draft.decision.restrict_references(policy)
