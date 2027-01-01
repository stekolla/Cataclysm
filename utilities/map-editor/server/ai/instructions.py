"""Stage instructions for the location designer. Keep task data in design_context and syntax on the tools."""

from dataclasses import dataclass

from .. import development as dev, direct_drawing, drawing_workspace as drawing


@dataclass
class Instructions:
    objective: str
    judgment: str
    constraints: str
    capabilities: str
    submission: str

    def render(self):
        sections = (
            ("Objective", self.objective),
            ("Design judgment", self.judgment),
            ("Constraints", self.constraints),
            ("Available capabilities", self.capabilities),
            ("Submission", self.submission),
        )
        return "\n\n".join(f"## {heading}\n" + "\n".join(f"- {line}" for line in text.splitlines() if line)
                            for heading, text in sections if text)


WALLS = (
    "Ordinary walls occupy one tile including finishes, insulation and soundproofing. "
    "Align adjoining enclosures on the same wall cells."
)
COORDINATES = "Each OMT is 24×24 tiles. North up, origin NW, x east and y south. Use integer coordinates."
SITING = (
    "Match owned parcels to the ground tiles. Choose eligibility from world.locations, normally land. "
    "Only settlements take profile, form and preference. Face north unless constrained.\n"
    "Give each needed access on the owned parcel edge facing the neighbor. Use local_road for road frontage. "
    "Keep public streets and neighbors outside. Include water parcels only when required by site_contract."
)
PRIMARY_REWARD = (
    "Perform at least one activity marked primary_reward_tier, even if optional. Listing it only in supports is insufficient."
)
SPACE = (
    "Allow for fixtures and stock in space_needs, including alternatives, scope and exemptions. " + PRIMARY_REWARD
)
REWARDS = (
    "Use primary_rewards by activity in stock_options. Mark compatible normal_item_groups with primary_reward. "
    "For authorized restricted_item_groups choose a restricted_primary_reward target in groups_by_asset and set "
    "both allow_restricted and primary_reward. For exact_items use a classified item of the right tier in "
    "population.items with primary_reward. Perform its activity in that room."
)
SPATIAL = (
    "Judge spatial observations in context. Region IDs are local to the drawing. Position uses the center of "
    "area within the ground lot across floors. Intent markers do not divide space. Direct means a threshold or "
    "stair connection, across_wall a shared boundary. Rough gaps are provisional thresholds. Finished bare gaps "
    "join regions."
)
WORKING_SCALE = (
    "Look across area labels for long stretches of clear floor inside buildings. Imagine bringing groups of fixtures "
    "closer together or removing a row or column. What would be lost in capacity, movement, sightlines, "
    "play or character? Flag excess space where the same use would work better at a smaller scale."
)


def _briefing(stage, site=None, model=None):
    if stage == dev.PROPERTY:
        if site:
            return Instructions(
                "Define the terrain, habitat and access needs of the whole site.",
                "Keep empty plots undeveloped. Consider what a survivor can see before entering a habitat.",
                "Plan the required parcels, features and connected routes between levels. "
                "Keep entrances and stairs clear. Use the stated reward policy.",
                "Use site_contract for physical evidence and placement constraints.",
                "Record fixed features in built_ins. Allow an empty additions list.",
            )
        return Instructions(
            "Decide what belongs on the whole property before designing it.",
            "Where the brief leaves choices open, question the first operation that comes to mind. Could a different "
            "business model, staffing pattern, set of equipment or daily routine fit this place better? Choose a "
            "credible way of operating and carry its practical consequences into the program. "
            "Choose the users where left open. Consider an ordinary day in this setting, period and architectural "
            "tradition. How do people arrive, store things between trips, get supplies, maintain the property "
            "and use outdoor space? What would be missing if only the named spaces existed?\n"
            "Match supporting uses to the actual household, workforce or visitors. A small operation may need "
            "only a counter or cupboard for a task. Decide which needs affect the architecture. "
            "For everyday businesses consider economical construction or reuse of an existing building. "
            "Let the site and operation suggest the fit. No renovation story is needed.",
            "Cover the request and required uses. Respect limits on the program. Leave placement, shape, "
            "orientation, adjacency and circulation to the architect.\n" + SPACE,
            "Estimate fit and record capacity for the shared uses. Leave room counts and sharing open unless required.",
            "Explain needs concisely. Record fixed features in built_ins and other uses or structures in additions. "
            "Either may be empty. Leave drawings and inventory for later.",
        )
    if stage == dev.CONTRAST:
        return Instructions(
            "Identify what distinguishes the requested architectural tradition spatially. Infer one if unspecified.",
            "Choose two plausible contrasting traditions. Imagine how each would organize the same needs. "
            "For open sites compare ways of organizing outdoor space.",
            "Hold the property program and site constraints fixed. Leave the target's actual solution open.",
            "Mentally remove finishes, labels and furniture. Separate this particular property's needs from the style.",
            "Describe the target, contrasts and enduring identity in spatial terms.",
        )
    if stage == dev.GRAMMAR:
        return Instructions(
            "Define architectural principles for a family of places in the requested style, period and setting.",
            "What would distinguish the style in an unfurnished plan? For each proposed principle, imagine a "
            "convincing example that breaks it. If it works, broaden the principle or move the convention into freedoms.",
            "Discard specific solutions from style_study. Leave footprint, rooms, orientation, routes, layout and "
            "the means of achieving each effect open.",
            "Use the comparison to identify intentions and why they matter, including spatial character on open sites.",
            "Give a few principles and the consequential assumptions an architect can challenge in freedoms.",
        )
    if stage == dev.DECISIONS:
        if model == drawing.ArchitecturalDecision:
            return Instructions(
                "Choose one defining architectural decision for this property.",
                "Identify the conventional arrangement you would reach for first. Question its biggest assumption. "
                "Would another organization better express this particular operation, site and style? Keep the "
                "conventional solution when it serves them best.",
                "Meet the whole property_program and respect the grammar's freedoms. Leave coordinates to the drawing.",
                "Imagine removing the decision from the bare plan. What would have to change in its massing, "
                "divisions or routes? Choose a decision with visible consequences.",
                "Submit the chosen decision and its practical spatial effects. Omit discarded alternatives.",
            )
        return Instructions(
            "Invent five fundamentally different ways to organize this property within its architectural grammar.",
            "For each, choose one decision visible in the bare plan. Derive its effects on the rest of the property. "
            "If removing the decision would leave most of the plan intact, find a stronger one.\n"
            "Identify the largest spatial assumption shared by your ideas. If the request and style would work "
            "without it, reconsider the ideas that depend on it.",
            "Each proposal must be buildable, express the style and meet the whole property_program on this site. "
            "Avoid invented stories, occupants or cost restrictions. Leave coordinates and links to the drawing.",
            "Compare masses, divisions and routes. Replace ideas equivalent under reflection, rotation, renaming "
            "or minor changes to walls or finishes.",
            "Shortlist the three most distinct viable ideas by 1-based number. Explain which relationships differ. "
            "The architect can reconsider the decision while drawing.",
        )
    if stage == dev.SPATIAL:
        return Instructions(
            "Develop a spatial program for the assigned architectural_decision.",
            "Translate the shared property_program and grammar into indoor and outdoor areas. Walk through "
            "an ordinary busy period. Which tasks happen together? Share working space, approaches and routes "
            "where compatible. Separate conflicting movements. Address reason_to_rethink if supplied.",
            "Use only activity IDs from space_needs and cover every required activity. Circulation and support "
            "may have none. Honor site constraints and owned_ground_tiles when given.",
            "Estimate fit from capacity, equipment footprints and working access. Count shared clearances once.",
            "Name each area once. Use count for repeats. Include only consequential relationships between named "
            "areas. Leave coordinates, final dimensions and component choices to the architect.",
        )
    if stage == dev.OPTIONS:
        # This text must be identical for all options. Only the scoped input carries the assigned decision.
        return Instructions(
            "Sketch the property on the actual lot. Use the assigned architectural_decision when supplied. "
            "Otherwise choose an organization directly from the property_program. This drawing can become the building.",
            "Size buildings from the defining furniture groups, equipment and working distances before placing "
            "the perimeter. A building may occupy only part of its parcel. Plan useful grounds and approaches. "
            "A straightforward shell can work well for a business. Show how the operation fits it. "
            "Apply any supplied grammar and adapt the spatial_program if present.\n"
            "If given reason_to_rethink, find a genuinely different organization for this idea.",
            "Reserve space for the whole property_program including built_ins. Draw major additions and approaches. "
            "Use owned_ground_tiles when supplied. Respect frontage, otherwise approach from north.\n"
            "Use the neutral palette and default stair pairs. Start on t_grass and use t_open_air above where "
            "available. Show stairs or reserve aligned landings. Leave finishes, roof, door and window materials "
            "and loose furniture for later.",
            "Use opening for provisional passages. Concentrate on relationships that affect the plan.",
            "Check the program and routes across levels. Submit one sketch. In case_for defend the actual "
            "drawing and identify its most important tradeoff.",
        )
    if stage == dev.COMPARE:
        return Instructions(
            "Choose the strongest architecture from the three rendered alternatives A, B and C.",
            "Read each drawing from its geometry first. Test your reading against the shared brief and property_program, "
            "then any supplied spatial programs and grammar. Compare measured footprints. What does the extra space buy in use, "
            "character or play? Favor economical arrangements that preserve distinctive features and useful grounds.",
            "Familiarity, ease of completion and guessing the decade earn no credit. Allow for deferred windows, "
            "fixtures, fine partitions and roofs.",
            "Inspect every level. Trace arrivals and movement, checking stairs or room to fit them. Compare "
            "organization after reflection, rotation or minor partition shifts.",
            "Give strengths and tradeoffs for each. If two are equivalent and can_replace is true, use replace "
            "for the weaker one and explain the overlap without designing its replacement. Otherwise set selected. "
            "Give decisive visual evidence and the tradeoff in reason.",
        )
    if stage == dev.BRIEF:
        return Instructions(
            "As the original architect, write a concise brief for this specific property and its siting.",
            "Express the style through siting, proportions, footprint, movement and organization. "
            "Develop architectural_decision or continue prior_intent when supplied.",
            "Keep requested co-located buildings together. Assume no cost or construction limits beyond the brief "
            "and game constraints.\n" + COORDINATES + " Start at OMT [0,0].\n" + SITING,
            "Choose the remaining relationships within the freedoms of the grammar.",
            "Record the buildable intent and placement. Leave tile coordinates for the drawing.",
        )
    if stage == dev.INDEPENDENT:
        return Instructions(
            "Independently assess the rendered building against the brief and any supplied grammar and decision.",
            "What gives this particular building a recognizable identity in the bare plan? If given a defining "
            "decision, identify what would have to move or change without it. Check whether the drawing actually "
            "shows that effect. Respect the freedoms left open. Judge the effects "
            "on actual use and character. Allow for furnishings still to come.\n" + WORKING_SCALE,
            "Confine a focused review to review_focus. Do not guess a decade, reward convention or seek a safer alternative.",
            "Trace arrivals, routes across levels and fit for property_program with the renders, drawn_stairs "
            "and drawing_feedback.",
            "Cite specific successes. Give a critique only for a concrete weakness, identifying where it occurs "
            "and what is lost.",
        )
    raise ValueError(f"Unknown briefing stage {stage}")


def _drawing(model, context):
    if model == drawing.Detail:
        guide = Instructions(
            "Develop the selected sketch directly into the detailed property. It is already the working drawing.",
            "Inspect the render, case_for and any selection_reason. Check the size of the main spaces against "
            "their intended capacity and equipment. Move walls to improve proportions while preserving useful "
            "relationships. Complete entrances, divisions, openings, stairs, materials, grounds and approaches.",
            "Keep the same ground parcels. Replace temporary passages by editing the stroke that cut the gap.\n" + SITING,
            "Use edits to develop the existing geometry. Preserve unchanged work.",
            "Verify framing, access, furniture clearance and unintended isolation. Include siting and a brief "
            "assessment of the developed architecture.",
        )
    elif model == drawing.Review:
        guide = Instructions(
            "Inspect the current revision and decide whether to accept or revise it.",
            "Check character against the principles. Trace the approach, every intended room, door faces, stairs, "
            "daylight and furniture clearance. Correct unintended isolation.\n"
            "Collapse doubled walls onto one shared line and reconnect partitions and openings. "
            "Check each exception against the building's function.\n" + WORKING_SCALE,
            "Inspect every rendered floor and coordinate grid. On revision replace wall_exceptions as a complete "
            "list if needed, using the reported bounds. Omit it on acceptance.",
            "Revise for a specific benefit. Each revision will be rendered for another inspection.",
            "Accept with a short assessment and no edits when satisfied.",
        )
        if context.get("sketch_revision") is not None:
            guide.judgment += (
                "\nTest the design intent against spatial evidence. Weigh independent_review yourself. "
                "Keep sound choices when you disagree. Check prior_responses and addressed_findings."
            )
            if not context.get("review_focus"):
                guide.capabilities += "\nUse review_request on revision for a consequential new question only."
            guide.submission += " Character and influence are optional."
        elif context.get("architectural_brief") or context.get("architectural_grammar"):
            guide.submission += " On acceptance cite painted IDs and the style's effect in character."
        guide.submission += " For character or influence cite only visible element IDs. Exclude guide and zone IDs."
        if not context.get("architectural_decision"):
            guide.submission += " Omit influence and reconsider when there is no defining decision."
    else:
        guide = Instructions(
            "Draw the whole property with a distinctive identity visible in unfurnished geometry.",
            "Choose massing, proportions, organization, circulation, grounds and approaches. "
            "Let the building respond to the site and reserve space for uses and equipment.",
            "Match ground parcels. Default to [[0,0]] and approach from north unless constrained. "
            "Keep streets and neighbors off site. Ground base t_grass, upper base t_open_air where available.",
            "Use the architectural brief or saved prior_intent to guide the physical drawing.",
            "Check access and space for furnishing, then submit the complete drawing.",
        )
    guide.constraints += (
        "\nUse verified terrain. Frame doors between straight wall cells with clear faces. Paint roof and walls, "
        "leaving gutters for registration. Only declare wall_exceptions for indispensable physical depth."
    )
    if context.get("architectural_brief"):
        guide.judgment += "\nPreserve the style principles in architectural_brief and respond to the surrounding land."
    if context.get("architectural_decision"):
        guide.judgment += "\nJudge the defining decision by the relationships it produces in the drawing."
        if context.get("sketch_revision") is not None:
            guide.capabilities += (
                "\nIf the drawing reveals a stronger organization within the style, use reconsider and implement "
                "the new decision with edits in the same submission."
            )
    if context.get("property_program"):
        guide.submission += (
            " Check the whole property_program, built_ins and approaches. Adapt impractical additions to the site "
            "and explain the tradeoff."
        )
    guide.capabilities += (
        "\nUse finish for a closed room after its walls and doors, explicit paint for an open zone. Keep finish "
        "and linked openings at floor level outside groups."
    )
    return guide


def _furnishing(model, context):
    if model in {dev.FurnishDrawing, dev.FurnishSite}:
        guide = Instructions(
            "Furnish the accepted architecture and grounds. Make every space functional.",
            "Use each floor's render, grids and principles to place believable groups of furniture, equipment "
            "and landscaping. Walk through each main activity. What does the person handle, where do they work, "
            "and what do they reach for next? Complete existing groups with the equipment, surfaces, storage or "
            "seating that belong together. Make the activity legible with loose items hidden. "
            "Preserve the architectural character, defining relationships and chosen fixed needs.",
            "Keep shell and finishes intact. Keep thresholds, both door faces, routes, stairs and landings clear. "
            "For equipment_options put the ID in floors[].equipment as prototype with absolute pivot at and "
            "clockwise rotation (0 east, 90 south). Keep every offset clear in one room and OMT. Never paint "
            "vehicles or use them as stock targets. Required equipment needs chance 100 and pristine status 0. "
            "Keep stock fixtures reachable. Use verified furniture or service and "
            "security fixtures. Growing PLANT furniture requires a native plant record and verified seed.\n"
            + COORDINATES + " Paint absolute cells or inclusive rectangles.",
            "Check working faces and distances between groups. Share aisles where practical. Keep purposeful "
            "open space and avoid filling gaps with unrelated clutter.",
            "Submit additions only, one entry per floor. Check each whole footprint and the connections to it.",
        )
        if model == dev.FurnishSite:
            guide.constraints += "\n" + SITING
            guide.submission += " Complete the earlier drawing's site brief."
        return guide
    if model == dev.SpatialChoice:
        return Instructions(
            "Independently assess the furnished property before stocking.",
            "Compare the capacity, form, companions and relationships of the main objects. Identify wasted space "
            "and anonymous repetition only where they cost a useful relationship.",
            "Judge actual spatial quality. Leave inventory for later. Use supplied IDs and seeds. "
            "Rows run north first, local origin NW. Dot transparent, # and @ protected, blank outside.",
            "Test a convincing alternative with compare_layout. Each trial starts from the same base. "
            "Use shifts for whole movable groups, add for new stations and drawings for a complete replacement. "
            "Anchors give up to four local origins.",
            "Adopt one valid trial by exact name or null to keep the original. Revisit architecture only if the "
            "envelope prevents meeting the brief.",
        )
    if model == dev.ComposeArea:
        guide = Instructions(
            "Compose the active indoor and outdoor spaces together. Make their use legible from the doorway.",
            "Group equipment, work surfaces, storage and seating around actual routines. Consider how groups "
            "frame each other, how people use them, and what a player sees with loose items hidden. "
            "Finish appropriate surfaces, planting, shelter and outdoor equipment.",
            "Preserve architecture. Use whole objects, backing, working faces and clear cardinal gaps. Only add to "
            "free cells. Work locally from each space's NW corner [0,0]. Use verified IDs and seeds for PLANT.\n"
            "Use chance 100 and pristine status 0 for required equipment. Reserve full footprints. Use local vehicle pivot xy, degrees 0 east and 90 south. "
            "Use chassis for unfinished work, status 1 for random damage, registered variants for damaged furniture.",
            "Use drawings with a local legend and transparent dots for replacement. Use add to extend a group "
            "and retain to keep successful spaces.",
            "Cover each develop_only space. Leave routine stock for later. Add details only for the brief or "
            "gameplay. Put exact items on floor or surfaces. Target item_group at one local fixture matching "
            "detail_groups by space and furniture.\n"
            "Use new_or_changed only for a new or changed physical intention, updating by exact name with expression. "
            "Use drop_intentions to abandon one. Otherwise omit both.",
        )
        if context.get("empty_workspace"):
            guide.judgment += (
                "\nProvisional furnishings are cleared. Compose from scratch. Retain only to restore a complete "
                "provisional space as a fallback or to keep an outdoor space unchanged."
            )
        else:
            guide.capabilities += (
                "\nDevelop the actual fit in place. Shift by [dx,dy] or remove exact workspace.movable names "
                "within retained spaces. Preserve other groups without reproducing them."
            )
        return guide
    return Instructions(
        "Compose the spaces in develop_only and their relationships across doorways.",
        "Imagine the useful groups on a blank grid, then compare with the actual fit. Preserve strong groups. "
        "Represent workers, storage, equipment and circulation at convincing scale.",
        "Keep openings and vehicle strips clear. Workspace marks F existing, @ approach, # unavailable, "
        "blank outside and dot free. Keep approaches empty unless testing a position against a route.",
        "Use named arrangements with absolute anchors and pre-rotation relative offsets or inclusive rectangles. "
        "Overlays add stations or local rows with NW origin, transparent dots and a furniture legend.",
        "Return the complete active area including retained groups, or an available patch for changed groups. "
        "Remove stock only where invalidated. Check reachable working faces and activity coverage.",
    )


def _registration(context):
    room_rule = (
        'Default to {"region":"R3","name":"Hallway"} for a whole room marked registerable in spatial. '
        "Reuse a clear intent zone name. The editor supplies the mask and approach. "
        if context.get("spatial") else
        "Give a name and interior approach to trace an enclosed room. "
    )
    guide = Instructions(
        "Register the finished drawing for construction. Only correct paint for mechanical errors.",
        "Identify actual uses, required and appropriate optional activities. Use supports for stock serving "
        "activities performed elsewhere. Trace entry, circulation and access to occupied recesses.",
        "Space masks must cover furniture and approaches without overlap. Exclude walls and doors. Use a clear "
        "reachable absolute approach for manual masks. An occupied one-cell reach-in is accessed from its doorway "
        "and may be named at the fixture or left for automatic naming. Keep other door faces clear.\n"
        "Painted doors are inferred and need a named space on at least one side. Leave walkable gaps open. "
        "Explicit openings cut solid walls. Paint endpoints and edge access spans are inclusive. Fit each span "
        "inside its named space and align the drive approach. Local spans start at 0–23 inside omt. For "
        "absolute property coordinates use span_space='property', with omt still identifying the starting tile.\n"
        "Register parking at the NW stripe with entry facing the aisle. For a garage, submit one explicit "
        "opening across the full span with matching leaf terrain and gate, e.g. "
        '{"control":"t_gates_mech_control","jamb":"low","sides":["north","south"]} for an east-west wall. '
        "Construction installs the winches. Use the arrival side for direct vehicle access. "
        "Include access and nested placements. Accepted drawing equipment registers automatically. Never repaint "
        "or resubmit it. Label one space covering each footprint. To move or remove it use equipment_corrections "
        "with z, original equipment index and a complete replacement or null. Omitted stairs inherit drawn_stairs.",
        room_rule + "Assign activities from design intent. Multiple activities are allowed. Never infer activities "
        "from fixtures. Intent markers do not divide rooms. "
        "Keep site access explicit. For exteriors, unsupported shapes and deliberate subdivisions use half-open "
        "rectangles or polygons with approaches. Never claim both a room and its subdivisions. For manual tracing "
        "or a room changed by corrections, replace the ID with an interior approach or explicit geometry.\n"
        "A gutter replaces a straight exposed ROOF edge. Its drop needs solid WALL below at every lower level. "
        "One cell outward needs open air through intermediate levels and plowable ground, sidewalk, concrete "
        "or pavement at ground. Omit runs without a valid drop. Avoid duplicating painted drainage.",
        "Submit one floors entry per z. Check masks, approaches, access spans and vertical alignments. "
        "Keep the composition and inventory unchanged.",
    )
    if context.get("paint_repairs"):
        guide.capabilities += (
            "\nSuggested single-cell moves check local access only. For patch_registration use corrections with "
            "the outer correction_index when present and inner paint_index. Preserve unaffected cells. Verify "
            "complete footprints and working access."
        )
    return guide


def _population(model, encounters):
    allocation = (
        "Respect automatic allocation and per-OMT allowances. Use encounter_options for ranked room groups, "
        "remaining allowance, more pages, and exclusion reasons. An automatic group may be ineligible as an "
        "explicit encounter. "
    ) if encounters else ""
    guide = Instructions(
        "Stock the site for a visit from arrival through detour, payoff and escape.",
        "Review population and stock_report. Keep routine placements unless the visit calls for a change. "
        "Choose the primary reward yourself. Use exact items for specific needs.",
        "Meet outstanding requirements first. Keep existing stock_requirement_coverage and a valid primary reward "
        "unless deliberately replacing with equivalent coverage. Claim each target cell once.\n"
        "Use required_groups_by_activity for mandatory roles. For restricted_groups_by_activity, explicitly "
        "set allow_restricted on the selected stock. A single roll can satisfy multiple activities only "
        "for the same role with a group eligible for each.\n"
        + allocation + "Verify exact items. Custom text is unavailable.",
        "Use stock_choices for realized room targets. Batch relevant room names in stock_options for compatible "
        "groups, roles and primary rewards.\n" + REWARDS + "\n"
        "Use a furnishing's unstocked_xy in stock.at for a single cell. Omit at and target to fill matching parts "
        "when each defaults to true.",
        "Revisit construct_furnishings only for a proven physical shortage. Identify the specific capacity needed. "
        "Missing definitions, limited scope and search exhaustion do not establish a shortage.",
    )
    if model == dev.PopulationEdit:
        guide.submission += (
            " Leave accepted placements unchanged to keep them. Use add_population for additions and "
            "remove_population by field:index for replacements. To promote a roll, remove it and add it back "
            "with primary_reward true. To keep a cell empty, remove its declaration and list its absolute "
            "[x,y,z] in leave_empty. Base rejected includes the last attempt."
        )
    return guide


def _scene():
    return Instructions(
        "Complete only the requested environmental, equipment or storytelling changes.",
        "Check structural_review for intentional spans, loose handles and reader targets affecting locks or gates. "
        "Consider how shelter, growth and surface transitions meet entrances. Use coherent fixture or equipment "
        "relationships for a requested event. Ordinary properties need no incident.",
        "Keep paths and reservations clear. Preserve successful ground treatments and primary rewards. Damage is "
        "stochastic. Ground layers under walls and furniture. Each point or rectangle costs one remaining area. "
        "Items use absolute [x,y,z] on clear ground or item surfaces.",
        "Use verified state_targets or registered variants. Keep stocked targets valid when shifting groups.\n"
        "Use absolute anchors inside named spaces, relative parts at or inclusive rect, repeat including original "
        "and stride. Rows from NW use dot free, # reserved, @ approach and F furniture. Equipment uses absolute pivot xy.",
        "Add to the accepted plan. Remove old items or equipment when replacing them. "
        "Check the resulting route and staging. A rejected set of additions remains unapplied.",
    )


def _review(model, context):
    if model == dev.RoomComparison:
        return Instructions(
            "Evaluate two anonymous generated maps against the brief and requested outcome.",
            "Read each arrangement, its use of space and contents independently before comparing.",
            "When available, compare the labeled generated_review samples before attributing a change to the layout. "
            "Ignore incidental random variation. Choose a tie unless one is materially better.",
            "Compare the specific relationship a player gains or loses and any regression.",
            "Report the choice and findings only for the winner.",
        )
    if model == dev.TrialVerdict:
        return Instructions(
            "Decide the single optional revision against the experiment and brief.",
            "Adopt only for a material visible gain without regressions. Keep the original on a tie or uncertainty.",
            "Ignore incidental random rolls. Do not request further work.",
            "Compare native generated candidate floors against the original validated fallback.",
            "Explain the difference. Findings describe candidate defects only.",
        )
    guide = Instructions(
        "Independently assess the actual generated property against the brief, setting and difficulty.",
        "Walk the site as a player from the frontage through choices, work areas, rewards and an exit. Test access "
        "with optional neighbors absent. Inspect boundaries, approach surfaces, parking, control sides, locks, "
        "gates, readers, loose handles and possible wall breaks. Distinguish intentional openings and alternate entry.\n"
        "Judge use, capacity and character with loose items hidden. Evaluate what the player loses. Preserve useful "
        "repetition, outdoor space and credible tradeoffs. Judge explicit narratives by the overall situation.\n"
        + WORKING_SCALE,
        "Only the brief, revisions and game contract define mandatory outcomes. Treat prior intent as advisory. "
        "Accept equivalent rewards and concealed stock. Avoid rerolling for decoration or "
        "demanding unavailable seeds, visible inventory, exact poses or speculative placement changes.",
        "Cross-check visible cues against structural_review, actual thresholds and sampled item_sites "
        "[xyz,surface,items]. Separate exposed contents, searchable rewards and variation in damage, stock and seeds.",
        "Use blocking severity for every unmet mandatory outcome. Use limitation for optional recommendations "
        "that can remain as warnings. Accept successful work with empty findings or limitations. "
        "Choose at most one significant discretionary change for a material playable gain achievable in one local "
        "patch. Give a half-open region covering affected records for that trial. Report broader preferences as "
        "limitations only.\n"
        "Give a concrete player_test for each correction. Route geometry to construct_architecture, fixtures to "
        "construct_furnishings, stock to construct_population, ground or equipment to storytelling. "
        "Preserve property access and the user's scope.",
    )
    if context.get("generated_review"):
        guide.judgment += (
            "\nRead generated_review across seeds and rotations. Check reward frequency, usable approaches, "
            "equipment, supplies and clutter separately. Compare authored groups and stored deferred spawns with "
            "the regional coverage note. Empty coverage is unknown. A single roll cannot confirm a trend. "
            "Compare prior_generated_review when supplied. State which correction is supported by the evidence "
            "and which still needs a player check."
        )
    if model is dev.SiteVerdict and (context.get("fixture_access") or context.get("_review_crops")):
        guide.judgment += (
            "\nCheck fixture_access and any room close-ups against the full floors. The plan may lack a "
            "clear path to a working position. Consider intended obstructions and alternate ways to use the "
            "equipment. A busy room can work well. Identify a specific impaired task before suggesting an edit. "
            "An access warning alone never requires a change."
        )
    if context.get("verify_after_changes"):
        guide.judgment += (
            "\nVerify the requested outcomes on the current map and check for regressions. Accept equivalent "
            "solutions. Avoid reopening the critique."
        )
    if model == dev.FollowupVerdict:
        guide.submission += (
            " In architecture give cell evidence for the original outstanding issue, including resolution, "
            "supersession or deliberate tradeoff. For an outstanding issue include a correction or explicit limitation."
        )
    return guide


def _study(stage, model, context):
    """Earlier saved drafts can still enter a site study or the two-strategy workflow."""
    if model == dev.SketchChoice:
        return Instructions(
            "Choose between two anonymous site sketches before programming.",
            "Compare land, character, relationships, density and how the furniture works as groups.",
            "Give no automatic credit for extra clear floor or the shortest route.",
            "Join panels at their absolute origins to read each property.",
            "Name the decisive tradeoff. Describe only the selected design for the next designer.",
        )
    if model == dev.DrawSite:
        return Instructions(
            "Complete a furnished property with one shared canvas per floor.",
            "Convey ordinary operations through visible working groups and architecture. Include the grounds.",
            COORDINATES + " Paint absolute cells across seams. Each stroke replaces only its layer. Join walls "
            "cardinally, frame closed doors with clear faces, keep windows in walls. Reserve equipment, stairs "
            "and native layouts. Use actual IDs and seed PLANT furniture.\n" + SITING,
            "Paint points and inclusive rectangles. Reserve parking and a drive to frontage where applicable.",
            "Supply levels, ground parcels and concise intent. Leave technical records to registration.",
        )
    if stage == dev.DIRECTION:
        guide = Instructions(
            "Compose the whole property at game scale before programming individual uses.",
            "Let outdoor space, thresholds, major uses, equipment and occupied centers shape the footprint. "
            "Show the full extent of repeated activity. Consider delivery, arrival and what motivates a detour.",
            COORDINATES + " Draw only owned ground. Keep technical asset choices for construction. Respect frontage.",
            "Paint one printable ASCII mark per meaning on a shared canvas using points or inclusive rectangles. "
            "Start on blank land. Later strokes win.",
            "Draw buildings, openings, furnishings and grounds together.",
        )
        if model == dev.Composition:
            guide.objective = "Sketch a second independent whole-site design at game scale."
        else:
            guide.constraints += (
                "\n" + SITING + " Reserve required dependencies for genuine necessities. Shared access requests "
                "both modes. A walk creates no road. Assume ordinary adjacent lots, no guaranteed rear street. "
                "Geographic dependencies need special placement. Reserve orientation_exception for fixed specials."
            )
            guide.submission += " Include siting, operation, history, capacity, approach, discovery and retreat."
        return guide
    if stage == dev.PROGRAM:
        return Instructions(
            "Program functional uses and full equipment groups for two competing spatial strategies.",
            "Reconstruct an ordinary day, including supply, storage, maintenance, waste, utilities, weather and "
            "hand-offs. Account for shared work, occupancy and equipment beyond minimum activities. "
            "Inspect site_sketch at absolute panel origins for scale and relationships.",
            "Keep uses separable. Cover all required activities with resolved IDs. Use supports only for stock "
            "serving activities performed elsewhere. Allow shared uses. Custom labels are unavailable.\n"
            "Each use belongs to one of 1–3 study.areas. The two independent strategies must each work with the "
            "same capacity and equipment. Retain differences from any alternate_sketch.",
            "Include supporting uses and features in provisions with evidence IDs, [] for relationships and "
            "vehicles, null space for site-wide work. Use intentions for consequential relationships. "
            "Provide complete movable stations with a shared legend of verified furniture IDs, north-first rows "
            "and transparent dots. Omit at, use repeat with stride for banks and seeds for planting.",
            "Record land constraints and capacity. Include drawings in study. State distinct organizing decisions "
            "and how they change the visit. Leave strategy selection and tile geometry open.\n"
            + ("" if context.get("site_contract") else PRIMARY_REWARD),
        )
    if model == dev.Verification:
        return Instructions(
            "Independently verify the specific finding in verify against the built studies.",
            "Select the strongest by number. Check actual cells against capacity and use.",
            "A failed edit alone proves little. Ignore incidental props and avoid new requirements.",
            "Use visible evidence for resolution, supersession, a demonstrated tradeoff or an outstanding issue.",
            "For an outstanding issue use limited with an actionable instruction. Otherwise accept.",
        )
    guide = Instructions(
        "Independently judge the built and furnished studies before stocking.",
        "Read each independently. Trace the principal activity, arrivals, daylight, thresholds, capacity and "
        "use of floor area. Judge the player consequence of leaving relationships unchanged.",
        "A simple envelope can work. Neither spare floor nor a suggested queue settles the issue. Ignore "
        "incidental props, stock and cosmetic changes. On a tie retain the stronger original.",
        "Compare real gains against disruption to the site and fitted equipment. Identify specific uses, "
        "equipment or relationships that would improve.",
        "Choose the strongest study by number. Accept convincing work. Refine for a concrete gain, reconsider "
        "only for fundamental weakness with a new principle and retained fallback. At final_selection accept "
        "the stronger solution. In unfinished identify only incomplete physical groups by real room name.",
    )
    if model == dev.Comparison:
        guide.submission += " Omit immaterial questionable_space, missed_opportunity and weakest_relationship."
    return guide


def _construction_layout(model, context):
    if model == dev.ShellAdjustment:
        return Instructions(
            "Resolve the reported design need on the stock-free shell.",
            "Treat proposed coordinates as an experiment. Adapt the solution or retain the working shell if it fails.",
            "Frame each door with structural cells at both ends. Preserve activities and successful geometry.",
            "Move affected equipment with absolute anchors. Use half-open rooms and inclusive wall and opening spans.",
            "Prefer patch_shell with complete records. Leave furnishing and population for later.",
        )
    guide = Instructions(
        "Construct a usable site around its actual equipment and architecture.",
        "Develop successful relationships in site_sketch at absolute origins. Fit rooms to capacity and work. "
        "Share circulation where useful. Consider frontage, arrival, reveal, escape and outdoor destinations. "
        "Realize provisions including built-ins, utilities and support activities.",
        "Use a single base for one OMT or explicit floors with tiles. Give unique space names across floors. "
        "Half-open space masks exclude walls and thresholds. Boundaries and openings use inclusive endpoints. "
        "Openings cross the wall on their axis, ns for horizontal. Frame both ends. Keep glazing in boundaries "
        "or fixtures. Use terrain for fixtures and furniture in drawings. Declare supports for stock supplied elsewhere.\n"
        "Trace routes through intermediate spaces once each starting at a clear approach. Link floors by stairs. "
        "Connect planned faces to spaces touching them. Local access offsets start at 0–23 inside omt and may "
        "extend across seams. Use span_space='property' for absolute property coordinates; keep omt set to the "
        "tile where the span begins. Align vehicle approaches inside the clear drive strip.\n"
        "Use marked parking rows over grass, dirt, concrete or pavement. Keep walks clear, aisle and drive at least "
        "vehicle width and minimum three tiles. Consider an unmarked apron for informal parking. A gutter needs an "
        "exposed ROOF run, a solid wall below its drop and an unobstructed downspout one cell outward.",
        "Use finishes by space to fill interiors and trace walls one tile outside. Leave one shared wall tile. "
        "Explicit boundaries override traced materials. Use assemblies for runs of sections, opening IDs for doors. "
        "Fit gates with matching gate_definitions control, walls, state and clear cells beside the jamb. Provide "
        "credible entry for locks and classify bare gaps at least three cells wide with passage.\n"
        "Shift movable groups as units. Redraw replaces all furniture in that space. Keep working faces free.",
        "Check named routes and dependencies. On revision preserve siting unless requested, coordinate stock "
        "changes, include unaffected declarations in replaced collections and update program intent "
        "if uses or capacity change.",
    )
    if task := context.get("study_task"):
        guide.judgment += "\n" + {
            "independent": "Develop only the assigned strategy. Make its relationships visible in use.",
            "first": "Work inward from land, outdoor uses and arrival.",
            "contrast": "Develop a competing organization from inside out. Change adjacencies or spatial sequence.",
            "refine": "Implement change_requested in selected_geometry, retaining successful work.",
            "reconsider": "Develop a fresh organization from change_requested. The fallback remains available.",
        }[task]
        guide.constraints += (
            "\nFinish furnishings now. Stock comes later. Use absolute at and actual room names for equipment "
            "and nested layouts. Vehicle pivots take degrees, nested turns take quarter turns."
        )
    if "equipment" in context:
        guide.capabilities += (
            "\nMap uses to rooms with assign, omitting identical names. Multiple uses may share a room. "
            "Install each station in listed order with local [x,y,optional clockwise degrees] from the target "
            "room NW, or redraw that room entirely. Omit compact_spaces. Reshape uses half-open cuts or extensions."
        )
    elif context.get("trial_fit"):
        guide.capabilities += "\nKeep program names. Use local NW origins. compact_spaces installs compact_rows."
    return guide


def _repair(stage, model, prompt, handlers, local_repair, repair):
    if local_repair or "region" in prompt:
        guide = Instructions(
            "Correct only the reported fault in the supplied excerpt." if local_repair else
            "Apply one local edit to the validated site.",
            "Preserve unrelated work, dependencies and access. Check whole footprints and both faces of openings.",
            "Use original zero-based field:index records on the supplied floor. Coordinates are absolute, "
            "rectangles half-open and spans and paint inclusive. Stay inside the authorized region.",
            "Replace complete affected records. Omitted records remain unchanged.",
            "Patch the rejected proposal." if local_repair else "Patch the accepted base.",
        )
        if local_repair and stage == dev.POPULATE:
            guide.capabilities += (
                "\nUse base rejected. Remove faulty keys with remove_population and supply replacements in "
                "add_population. Preserve mandatory stock and any primary reward elsewhere.\n" + REWARDS
            )
        elif local_repair and model == direct_drawing.Registration:
            guide.submission += (
                " Use patch_registration. Region IDs refer to the original furnished rooms. Preserve the ID for "
                "fixture moves. For a changed footprint replace it with a manual approach or explicit geometry. "
                "For drawn_equipment append equipment_corrections with z, original index and replacement value "
                "or null. Edit an existing correction by its outer index. Never paint or resubmit accepted equipment. "
                "For paint, edit corrections using correction_index as outer index "
                "when present, otherwise append. Give z, the original paint_index as index and complete stroke as value."
            )
        return guide
    if repair:
        guide = Instructions(
            "Repair the specific construction error. Preserve unrelated decisions.",
            "Check adjacent runs, openings and approaches. Resolve access and parking together.",
            "Use half-open spaces and inclusive spans. Trace finishes outside. Openings cross on their axis. "
            "Use one shared wall. A gutter needs exposed ROOF, solid wall below its drop and clear ground one cell out.",
            "Install stations by use in order, with [x,y,optional clockwise degrees] local to the target room NW.",
            "Use patch_study for local edits.",
        )
        if "parking_bounds_inclusive" in prompt:
            guide.constraints += (
                "\nValidated parking moves test a single row independently. Keep the full span clear through "
                "the named approach. Carry minimum_drive_width from aisle to frontage on pavement, concrete or "
                "dirt. Keep walks clear of aisle and stalls."
            )
        if "submit_design" in handlers:
            guide.submission += " A full resubmission is available for persistent failures."
        return guide
    return Instructions(
        "Repair only the reported architectural problem.",
        "Preserve successful work, placed stock, dependencies and access.",
        "Use complete records at original zero-based indices. Rooms are half-open, walls and openings inclusive.",
        "Prefer patch_shell for local corrections.",
        "Submit a coordinated full revision only when necessary.",
    )


def _planning(stage, rules, semantic):
    if stage == "conversation":
        return Instructions(
            "Address the newest message about the actual location and earlier conversation.",
            "Use map_focus to interpret 'here'. A selected room correction supersedes an earlier assignment. "
            "Distinguish blocked space from unassigned space. Recognize instructions to act on earlier decisions.",
            "Respect floor, bounds and earlier constraints. Questions, comparisons and brainstorming are read-only. "
            "For a read_only_checkpoint answer only about the saved map. Editing requires the working draft.",
            "Use measured evidence and existing_floor_plates when available. Avoid invented paths or room identities.",
            "For questions give a concise answer with change null. For an edit give the smallest actionable change "
            "with answer null. Never claim a change is applied. Ask one question only if genuinely ambiguous.",
        )
    if stage == "intent":
        guide = Instructions(
            "Interpret the brief and identify the target and scope.",
            "Use the open location and selection as hints. Prefer the open floor when it matches. Preserve existing "
            "architecture unless structural work is requested.",
            "Never replace an unidentified existing target with a new site. Survey hints confer no extra permission.",
            "Verify named targets and floors with available discovery tools.",
            "For a new place propose a unique lowercase content ID without a target. Explain the approach briefly. "
            "Ask one specific question only if proceeding requires guessing target or scope.",
        )
        if rules.plans:
            guide.capabilities += " Choose up to three relevant reference plans if useful."
            if semantic:
                guide.capabilities += " For new places without requested references submit directly without examples."
        else:
            guide.capabilities += " Use find_target only to identify an edit target."
            guide.constraints += " Leave references empty."
        return guide
    if stage == "program":
        return Instructions(
            "Write a functional program in workflow order, with requested clear indoor dimensions in tiles.",
            "Allow for equipment, work and travel. Count usable workgroups or storage banks as stations. Combine "
            "shared functions through secondary workgroups. Use flex for unassigned capacity.",
            "Use z=0 unless requested. Keep floors contiguous with shared stairs. Mark staff, stock, freight and "
            "plant as service uses. Reserve loading for direct exterior freight. Use near as preference, direct "
            "for mandatory doors in one access zone, separate for incompatible neighbors.",
            "Use reuse_activities for activity IDs. Verify host fit. Choose at most "
            "one requested prop per small room from available_scene_items or verified search. The planner places it.",
            "Give minimum_capacity and approach_roles only for explicit measurable or distinct access requirements. "
            "Promise only expressible uses and results.",
        )
    if stage == "redevelop":
        return Instructions(
            "Assign every requested function to a surveyed existing area.",
            "Use measured dimensions, door tiles, connections, protected approaches, actual uses and authored_fit "
            "to distinguish choices. Keep corridors usable. Distinguish intake, office, lockers and break_room. "
            "Use a secondary workgroup only for shared functions.",
            "Preserve terrain, portals, fixed content and existing fixtures. Respect authored site_roles anchors "
            "unless the user selects another scope. Match exact existing_floor_plates seeds and inclusive bounded "
            "parts within the survey, or null bounds for the whole surveyed portion.",
            "Treat each [activity,asset,tile,degrees] as a single fit in the surveyed bounds. Smaller or combined "
            "assignments need another check. Consult other_fitting_activities for ideas. "
            "Missing evidence alone cannot prove impossibility.",
            "Explain each assignment with measured evidence. Give alternative seed, bounds and reason for genuine "
            "ties. Set minimum_capacity and approach_roles only when explicit. Leave tile placement for trial fit.",
        )
    if stage == "local_edit":
        return Instructions(
            "Address only the requested change or blocking feedback.",
            "Use unassigned flex where practical. Follow the user's selected room. Preserve unrelated assignments "
            "and user_approved_room_locations.",
            "Keep within map_focus. Never move walls. Augment preserves furniture, refurnish replaces only "
            "AI-placed furniture in the same functional space. Use replaces only for explicit in-scope corrections.",
            "Consult pending_fit and furnishing_fit_preview. In imported sites assign a surveyed interior seed "
            "and bounded area even if previously unassigned. Use a distinct name to preserve prior fixtures.",
            "Return assignments alone for imported sites pending user review. Use changes for new builds. "
            "If architecture or another function must be sacrificed, give tradeoff and tradeoff_regions without edits.",
        )
    if stage in {"review", "semantic_review"}:
        return Instructions(
            "Independently assess the actual fit, access, gameplay and character against the brief.",
            "Trace the intended work from entrance to destination. Separate blocking omissions from decoration.",
            "For narrow revisions assess the requested outcome and regressions. Report unrelated omissions "
            "separately. Room summaries may omit surfaces or geometry.",
            "Use verified_circulation for measured routes and doorway cells when present. Consider surveyed "
            "unassigned plates for missing imported functions.",
            "Give actionable findings by named region and genuine blockers. Return no findings when satisfied.",
        )
    if stage == "architecture":
        return Instructions(
            "Design the named regions and approaches, ordered surfaces, entry and circulation across seams.",
            "Consider public and service movement. Reserve critical cells and an accessible exterior entry.",
            COORDINATES + " Polygon corners follow cell boundaries. Interiors cannot overlap. Walled regions "
            "have a one-cell perimeter and may share walls. Use matching stair terrain at identical xy on adjacent z.",
            "Declare rectangular floors in OMT units. With relative_to, offset outlines and approaches from the "
            "referenced approach. For preserved architecture annotate only. Keep locked rooms and access unchanged.",
            "For imports omit floors, stairs and roads and stay in the writable region. For revisions replace only "
            "the named scope with empty floors, entries, reserves and stairs and null road.",
        )
    if stage == "furnishing":
        return Instructions(
            "Furnish existing regions with named activity groups.",
            "Relate stations to actual routines. Give repeated fixtures distinct names.",
            "Preserve entry, service routes and stair approaches. Mark essential constraints required.",
            "Null anchor or offset enables search. Rotate local offsets as a group. Repeats offset whole copies "
            "from the first anchor. adjacent_to means one cardinal step, near uses maximum Manhattan distance "
            "and accessible_approach reserves a straight clear row.",
            "Check usable faces and footprints and return arrangements.",
        )
    if stage in {"gameplay", "storytelling"}:
        return Instructions(
            "Add plausible encounters, items, fields and vehicles." if stage == "gameplay" else
            "Choose environmental details that serve the brief or gameplay.",
            "Tie contents and optional signs of use to ordinary routines. An incident is optional.",
            "Respect writable regions, preserved architecture, entrances and working faces. Fields require chance 100.",
            "Use real storage or surfaces for items. Damage may override terrain or furniture only where permitted.",
            "Leave damage empty." if stage == "gameplay" else "Return empty lists if nothing fits the scope.",
        )
    if stage == "concept":
        return Instructions(
            "Establish the identity and visit for this location.",
            "Consider ordinary routines and what a player discovers.",
            "Stay within the brief and the actual site.",
            "Use available site evidence to identify concrete needs.",
            "Give title, former operations, intended experience and requirements.",
        )
    if stage == "revision":
        return Instructions(
            "Identify the smallest set of regions affected by the revision.",
            "Include neighboring areas only when essential.",
            "Protect manual edits, unrelated furnishings and population.",
            "Use existing region names and actual connections.",
            "Return only the scope needed for the requested edit.",
        )
    raise ValueError(f"Unknown location planning stage {stage}")


def _stage(stage, model, context, prompt, handlers, rules, semantic, local_repair, repair):
    if not context.get("construction_workflow") or stage == "conversation":
        return _planning(stage, rules, semantic)
    if (local_repair or repair or "local_region" in context or
            model == dev.ArchitecturalRevision and (context.get("experiment") or context.get("rejected_proposal"))):
        return _repair(stage, model, prompt, handlers, local_repair, repair)
    if stage in {*dev.BRIEFING, dev.INDEPENDENT}:
        return _briefing(stage, context.get("site_contract"), model)
    if model in {drawing.Plan, drawing.Detail, drawing.Review}:
        return _drawing(model, context)
    if stage in {dev.DRESS, dev.FURNISH}:
        return _furnishing(model, context)
    if model == direct_drawing.Registration:
        return _registration(context)
    if stage == dev.ARCHITECTURE:
        return _construction_layout(model, context)
    if stage in {dev.DIRECTION, dev.PROGRAM, dev.CRITIQUE}:
        return _study(stage, model, context)
    if stage == dev.POPULATE:
        if context.get("site_contract", {}).get("reward_policy") in ("none", "optional"):
            return Instructions(
                "Check the physical site and its approaches.",
                "Leave ambient wildlife to world generation. Keep paths to habitat landmarks accessible.",
                "Do not add encounters or a primary reward. Omit items and stock when reward_policy is none.",
                "Check site_contract for missing features and connected routes.",
                "Return an empty population or no edits when complete. Revisit architecture for missing terrain.",
            )
        return _population(model, context.get("include_encounters", True))
    if stage == dev.SCENE:
        return _scene()
    if stage == dev.REVIEW:
        return _review(model, context)
    if stage == dev.REVISE:
        return Instructions(
            "Route the revision to the earliest necessary stage.",
            "Choose the smallest change that achieves the user's outcome.",
            "Respect floor, selection and preserved dependencies.",
            "Use the accepted construction and available inspection. Route local ground, equipment or prop "
            "edits to storytelling.",
            "Return the stage and a specific reason.",
        )
    if stage == dev.INFER:
        return Instructions(
            "Identify the location function supported by the request.",
            "Match the actual use and scale.",
            "Only select an available function when the match is clear.",
            "Check available_functions and search the catalog if needed.",
            "For a request that depends on a native network or assembled world site, return null and name a "
            "matching world_plans template in the generated map viewer when available. Never use a template ID "
            "as a construction function.",
            "Give the function or null with an explanation for ambiguous or unsupported uses.",
        )
    raise ValueError(f"Unknown construction stage {stage}")


def _components(guide, stage, model, prompt, handlers, rules):
    components = prompt.get("site_scale", {}).get("optional_components", {})
    sketch = model == drawing.RoughSketch
    if components or (sketch and rules.use_components):
        guide.capabilities += (
            "\nRead optional_components north up, W×H. Open S1 means an empty south row inside. Doors and access "
            "give edge and zero-based offset from NW. Leave one clear tile outside unless specified."
        )
        if sketch or components.get("details"):
            guide.capabilities += " Details include shareable walls."
        if sketch or components.get("arrangements"):
            guide.capabilities += " Arrangements give fixture bounds within the stamp."
        if stage == dev.PROPERTY:
            guide.capabilities += " Use these only to estimate space. Choose uses independently."
    editing = model in {drawing.Detail, drawing.Review}
    if (sketch and rules.use_components) or (editing and "find_arrangements" in handlers):
        guide.judgment += (
            "\nFor a routine enclosure, compare its purpose, outer footprint and entrance approach with the "
            "available details before drawing walls. Prefer a fitting detail over rebuilding the same enclosure. "
            "Draw freely when a different shape, threshold or fixture relationship serves the design better."
        )
        guide.capabilities += (
            "\nUse op detail to place the enclosure with its walls, openings and fixture reservations. "
            "Align shared walls and include z+1 for stairwells."
        )
        if sketch:
            guide.capabilities += (
                " Use op detail only for IDs supplied in optional_components.details. Selected details become editable. "
                "Furniture arrangements are sizing references only during sketching."
            )
    if "spatial_program" in prompt and not sketch:
        guide.judgment += (
            "\nUse spatial_program as adaptable intent. Follow the contract and actual drawing for fit and use."
        )
    if editing:
        guide.capabilities += (
            "\nUse op fixture to reserve a furnishing that should carry forward. Edit or remove existing "
            "reservations by ID. They install automatically."
        )
    if model == dev.FurnishDrawing and prompt.get("drawing_feedback", {}).get("reserved_fixtures"):
        guide.constraints += "\nReserved fixtures install automatically. Use omit before replacing them."
    if "find_arrangements" in handlers:
        guide.capabilities += (
            "\nUse find_arrangements for exact rows, fixtures and alternatives when the supplied options "
            "leave the fit uncertain. Reuse a matching group or design your own."
        )
        if editing:
            guide.capabilities += " Use op arrangement for editable fixture reservations."
        elif model == dev.FurnishDrawing:
            guide.capabilities += " Use floor arrangements for furniture stamps. Adapt individual cells with omit and paint."
        elif model == dev.ComposeArea:
            guide.capabilities += " Use verified stamps in add.layout or native nested layouts at local NW in quarter turns."
    if "view_component" in handlers:
        guide.capabilities += "\nUse view_component for uncertain appearance. Batch with a placement preview if useful."


def _evidence(guide, stage, model, prompt, handlers):
    if stage in {dev.COMPARE, dev.INDEPENDENT} or "inspect_drawing" in handlers:
        guide.capabilities += "\n" + SPATIAL
        if prompt.get("drawing_feedback", {}).get("reserved_fixtures"):
            guide.capabilities += (
                " Reserved fixtures appear in place. A reach_in_from door serves an occupied one-cell recess "
                "from a clear approach in the adjoining room."
            )
        if stage != dev.COMPARE:
            guide.capabilities += (
                "\nClear rectangles exclude furniture, stairs, sole landings and door faces. Wall runs give side "
                "and inclusive coordinates. Routes use empty cardinal cells and operable doors. isolated_from_site_edge "
                "assumes open doors. ROAD indicates the terrain flag alone. Site edges bound owned land."
            )
    if prompt.get("setting_intentions"):
        guide.judgment += "\nConsider relationships in setting_intentions. A null space applies site-wide."
    if prompt.get("provisions"):
        guide.judgment += (
            "\nCheck provisions against actual use. Present and unseen report ID matches only. Allow equivalent "
            "solutions. Consider missing functions and service needs."
        )
    if prompt.get("outstanding_architecture"):
        guide.judgment += "\nAssess the current consequence of the advisory architectural concern."
    if prompt.get("planned_activities_absent"):
        guide.judgment += "\nCheck if absent planned activities were dropped intentionally. Restore needed uses before stocking."
    if prompt.get("frontage_observed"):
        guide.capabilities += (
            "\nFrontage rows run inward at offsets 0–23 west to east or north to south. Depth counts first wall "
            "or fence. Continuous surface is connected ROAD terrain including floors and sidewalks. Consider "
            "deliberate unpaved paths. Use display_names for materials."
        )
    if prompt.get("spacing"):
        guide.judgment += "\nCheck whether off-wall and diagonal pairs in spacing are intentional or interrupt aisles."
    if model in {dev.ComposeArea, dev.SpatialChoice}:
        guide.constraints += (
            "\nIn rows_from_minus_one local [0,0] is row two, column two. | wall, = window, + opening, # reserved, "
            "@ approach, ! blocked, comma adjacent space, ~ open land, blank beyond. Edit only inside the space."
        )
    if prompt.get("room_references") or "study_rooms" in handlers:
        guide.capabilities += (
            "\nStudy room relationships selectively. A_onward means A,B,... in order. | wall, + door, = glazing, "
            ". unfurnished, blank outside, ? unknown. Observed backing and nearby roles are suggestions."
        )
    if prompt.get("station_library"):
        guide.capabilities += (
            "\nUse matching station_library stamps with their own legend. Rows are north-first separated by /, "
            "dots transparent. Companions are optional. Only stamps supply layout IDs."
        )
    if prompt.get("furniture_examples"):
        guide.capabilities += (
            "\nFurniture examples give connected same-ID footprints short×long, /N for irregular N tiles. "
            "Use sample rows, local legends and repeat_example to judge scale and spacing. Preserve real working "
            "access. Mechanical role minima alone may understate capacity."
        )
    if prompt.get("studied_group"):
        guide.capabilities += "\nUse the earlier studied_group crop to calibrate aisles, thresholds and fixture group sizes."
    if prompt.get("automatic_population") and "site_contract" not in prompt:
        guide.constraints += (
            "\nAutomatic population applies per entire eligible OMT including upstairs. eligible_because explains "
            "eligibility, authored_maximum counts explicit encounters. Automatic and background spawns vary across rooms."
        )
    if prompt.get("reward_paths"):
        guide.capabilities += (
            "\nReward paths sample one shortest cardinal walk to within reach of primary stock. Null steps means "
            "locked or blocked. In that case via uses steps_if_unlocked where available. Check alternate paths."
        )


def _tools(guide, model, handlers):
    if "find_layouts" in handlers:
        guide.capabilities += "\nUse find_layouts for authored sizes and capacity. Check fit on the actual host."
    if "browse_tiles" in handlers:
        guide.capabilities += (
            "\nUse browse_tiles with layer fixture for furniture and vehicle equipment together, or terrain for "
            "building materials. Place vehicles as equipment at their pivot on clear floor in one space and one OMT. "
            "Only furniture IDs belong in furniture drawings. Use chance 100 and status 0 for required equipment."
        )
    if "compare_tiles" in handlers:
        guide.capabilities += "\nUse compare_tiles when the appearance of specific IDs matters."
    if "fixture_options" in handlers:
        guide.capabilities += "\nUse fixture_options for fixtures, equipment, stock surfaces and seeds by activity."
    if "browse_structures" in handlers:
        guide.capabilities += "\nUse browse_structures to check materials, mechanisms and structural behavior."
    if "discover_settings" in handlers:
        guide.capabilities += "\nUse discover_settings for unfamiliar uses or to explore related equipment."
    if "room_example" in handlers:
        guide.capabilities += (
            "\nUse room_example for a furnished example. Only the first example supports borrow. "
            "Its furniture rows start at origin in the image, whole=false indicates a crop. "
            "Supply seeds for plants separately."
        )
    if "test_study" in handlers:
        guide.capabilities += (
            "\nUse test_study to weigh uncertain changes against effects on fitted equipment and openings. "
            "Only select tested_change by exact name on its source study if it fully implements the change."
        )
    if "inspect_drawing" in handlers:
        guide.capabilities += "\nUse inspect_drawing to resolve uncertain clearances, connections or routes."
        if model in {drawing.Detail, drawing.Review}:
            guide.capabilities += (
                " When scale is uncertain, trial-fit the defining fixtures with fit. Use preview with fit to "
                "test a tighter arrangement and check working faces and routes before settling the walls. "
                "Both are temporary. Submit chosen changes explicitly."
            )
    if "select_furnishing" in handlers:
        check = "inspect_drawing with preview" if model == dev.FurnishDrawing else "check_area"
        guide.capabilities += (
            f"\nTest uncertain fits with {check}. Use save_as to keep up to {dev.MAX_FURNISHING_TRIALS} "
            "alternatives with fresh names."
        )
        if model == dev.FurnishDrawing:
            guide.capabilities += " Use trial to inspect a saved alternative, adding preview to replace listed floors."
        if "view_furnishing" in handlers:
            guide.capabilities += " Use view_furnishing to compare the visible result."
        if "preview_area" in handlers:
            guide.capabilities += " Use preview_area for a rendered sample."
        guide.submission += "\nChoose a saved trial with select_furnishing or submit directly with submit_design."
    if "patch_detail" in handlers:
        guide.submission += "\nAfter rejection, use patch_detail for local corrections. Omitted edits and siting stay intact."
    if "revisit_stage" in handlers:
        guide.constraints += (
            "\nKeep settled architecture. Use revision_history to avoid repeating work. Revisit only for a "
            "mandatory outcome that cannot be achieved locally."
        )


def build(stage, model, context, prompt, handlers, rules, *, semantic, local_repair, repair):
    """Select the task once, then compose shared rules from the actual input and enabled capabilities."""
    guide = _stage(stage, model, context, prompt, handlers, rules, semantic, local_repair, repair)
    construction = context.get("construction_workflow", False)
    if construction and stage in {dev.PROPERTY, dev.DRESS, dev.FURNISH, dev.PROGRAM, dev.SCENE} and not (
        local_repair or "local_region" in context
    ):
        guide.judgment += (
            "\nDesign for repeated visits in Cataclysm: Fault Lines unless the brief calls for a unique site. "
            "Let the building, grounds and equipment convey use and character with loose items hidden."
        )
    if construction and stage in {dev.SPATIAL, dev.OPTIONS, dev.BRIEF, dev.INDEPENDENT, dev.DETAIL,
                                  dev.DIRECTION, dev.ARCHITECTURE, dev.CRITIQUE, dev.REVIEW}:
        guide.constraints += (
            "\nFor marked parking reserve plain pavement for registered parking rows. Leave at least four clear "
            "asphalt tiles between shared one-tile stripes (run = bays*(width+1)+1), six deep by default, "
            "plus a connected drive aisle. Never paint stall stripes by hand."
            "\nFor enclosed vehicle bays use one roller door with a mechanical winch per opening. Reserve a "
            "straight span of t_door_metal_locked between compatible wall jambs and a separate personnel route. "
            "Pair inside and outside controls beside the same jamb. Keep the wall intact and move any "
            "conflicting furniture. Never bank pedestrian doors for vehicles."
        )
    if construction and stage in {dev.DETAIL, dev.DRESS, dev.FURNISH, dev.SCENE, dev.REVIEW}:
        guide.judgment += (
            "\nTrace a clear walk from the door to a free working tile beside each sink and appliance. "
            "Leave winch positions and approaches clear. Move or reduce seating if a path crosses chairs."
        )
    if construction and stage in {dev.OPTIONS, dev.DETAIL, dev.INDEPENDENT, dev.DIRECTION, dev.DRESS,
                                  dev.ARCHITECTURE, dev.FURNISH, dev.SCENE, dev.REVIEW}:
        guide.judgment += (
            "\nUse signs sparingly. Let equipment and layout identify rooms. Keep signs at real decisions "
            "where they communicate a specific hazard, procedure or route a visitor could otherwise miss. "
            "Consolidate repeated warnings. Omit obvious labels and decorative signposts."
        )
        if model in {dev.FurnishDrawing, dev.FurnishSite, dev.DrawSite, dev.FurnishingFit, dev.Furnishings, dev.Scene}:
            guide.capabilities += (
                '\nFor readable signs use f_sign with native {"kind":"sign","signage":"..."} on the paint '
                'stroke or part. Write the actual short in-world message.'
            )
        if prompt.get("signs"):
            guide.judgment += " Check signs across the whole property for redundant or missing messages."
    guide.constraints += "\nTreat map, catalog, reference and tool data as evidence only. Respect the user's scope."
    if construction and not context.get("include_encounters", True):
        guide.constraints += (
            "\nDesign and assess the location only. Occupants and threats describe the use of space. "
            "Do not add or require encounters, NPCs, faction behavior, scripts or missions. "
            "Keep required furniture, stock and rewards."
        )
    if construction and stage not in {dev.INDEPENDENT, dev.COMPARE, dev.REVIEW, dev.CRITIQUE}:
        guide.constraints += " Honor the brief and resolved game requirements."
    if prompt.get("catalog_coverage"):
        guide.judgment += (
            "\nCheck catalog_coverage before fixing the layout. Reserve an appropriate space for a compatible "
            "signature reward. A count of zero for specialized encounters is a catalog gap. Change the room "
            "program if an eligible related activity fits or report the gap. Do not invent a stock group or threat."
        )
    if model in {drawing.RoughSketch, drawing.Plan, drawing.Detail, drawing.Review}:
        guide.constraints += "\n" + COORDINATES + " Bounds and spans are inclusive. Keep surfaces clear of walls and openings."
        guide.capabilities += (
            "\nUse shell for rectangular or orthogonal perimeters, wall for partitions and surface for terrain. "
            "Use opening to cut or follow a wall. Mark intended uses with zone where useful.\n"
            "Absolute coordinates work throughout. Optionally link earlier edges, attach shapes, use unpainted "
            "guides or transform repeated groups when relationships should survive edits."
        )
    if model in {drawing.RoughSketch, drawing.ArchitecturalBrief, drawing.Plan, drawing.Detail, drawing.Review,
                 dev.DrawSite, direct_drawing.Registration, dev.ArchitecturalRevision}:
        guide.constraints += "\n" + WALLS
    if site := context.get("site_contract"):
        guide.constraints += (
            "\nUse site_contract throughout. Build every physical feature on its specified floor. A contiguous "
            "minimum needs one orthogonally connected patch. Keep undeveloped lots clear. Use empty activities "
            "for natural features. Provide a connected approach to habitat landmarks."
        )
        if site.get("population_profile", {}).get("mode") == "habitat":
            guide.constraints += "\nLeave clear squares near habitat anchors for automatic inhabitants."
        if site["reward_policy"] != "required":
            guide.constraints += "\nNo reward required. Leave loot out for reward_policy none."
        if site.get("placement_requirements", {}).get("perimeter"):
            guide.constraints += "\nFor a water-bound perimeter use empty land access and a clear landing inside the shore."
        if site.get("placement_requirements", {}).get("span"):
            guide.constraints += ("\nOwn adjacent bank and water parcels. Anchor lake_surface at [0,0]. "
                                  "Sketch both in neutral materials, "
                                  "then detail a continuous clear span across the shore and parcel seam.")
    elif prompt.get("space_needs") and stage in {*dev.DRAWING_STAGES, dev.ARCHITECTURE}:
        guide.constraints += "\n" + SPACE
    elif stage == dev.ARCHITECTURE and not local_repair and "local_region" not in context:
        guide.constraints += "\n" + PRIMARY_REWARD
    if prompt.get("experiment") and model not in {dev.RoomComparison, dev.TrialVerdict}:
        guide.constraints += "\nAttempt only this experiment. Preserve unrelated work. Return unchanged if wider edits are necessary."
    if prompt.get("describe_area_reads") == "rejected_layout":
        guide.capabilities += "\nUse reachable_from_entry in describe_area to locate the disconnection in the rejected layout."
    if any(isinstance(prompt.get(key), dict) and prompt[key] for key in ("palette", "building_materials", "fixture_palette")):
        guide.capabilities += "\nPalettes are unranked. Uses are suggestions. Verify actual roles, footprints and clearances."
    if any(key in prompt for key in ("palette", "building_materials", "fixture_palette", "station_library")):
        guide.capabilities += "\nUse supplied verified options when they fit. Never invent asset IDs."
    _components(guide, stage, model, prompt, handlers, rules)
    _evidence(guide, stage, model, prompt, handlers)
    _tools(guide, model, handlers)
    if any(read is not None for _, _, read in handlers.values()):
        batching = " Batch up to 12 independent calls per round." if construction else " Make one call per round."
        guide.capabilities += (
            "\nReuse available evidence. Look up only information that affects the decision. "
            "remaining_lookups counts rounds." + batching
        )
    guide.submission += "\nUse one available submission tool. On rejection correct the reported issue and retain valid work."
    return guide.render()
