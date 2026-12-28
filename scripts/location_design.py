"""Shared location-design queries over declarations already read by the caller."""

from collections import defaultdict

TYPES = ("location_function", "location_activity", "location_difficulty", "location_role")
PLACEMENTS = ("normal", "variant", "restricted", "internal")
STOCK_PLACEMENTS = ("normal", "component", "restricted", "non_location", "internal")
SELECTABLE_STOCK = ("normal", "restricted")
CONTEXT_INDEPENDENT_STOCK_ROLES = {"clutter", "fixture_contents", "waste"}
ASSETS = ("terrain", "furniture", "item", "item_group", "monstergroup")
ITEM_TYPES = frozenset(
    "AMMO ARMOR BATTERY BIONIC BOOK COMESTIBLE ENGINE GENERIC GUN GUNMOD MAGAZINE "
    "PET_ARMOR TOOL TOOLMOD TOOL_ARMOR WHEEL".split()
)
META = "//design"
TIERS = ("common", "useful", "specialist", "progression")
ENCOUNTERS = {"group", "exact"}
MONSTER_USES = ("background", "location_population", "encounter", "occupant", "scripted", "internal")
HOSTILE_USES = {"location_population", "encounter"}
MONSTER_PLACEMENTS = ("normal", "restricted", "internal")


def names(value):
    if isinstance(value, str):
        return [value]
    return [entry for entry in value if isinstance(entry, str)] if isinstance(value, list) else []


def distinct_names(value):
    return isinstance(value, list) and names(value) == value and all(value) and len(set(value)) == len(value)


def context_independent_stock(data):
    roles = data.get("roles", ())
    return (data.get("placement") == "normal" and data.get("activities") == []
            and "merchandise" not in roles and bool(CONTEXT_INDEPENDENT_STOCK_ROLES.intersection(roles)))


class DesignIndex:
    def __init__(self):
        self.records = defaultdict(lambda: defaultdict(list))
        self.public = defaultdict(set)
        self.regions = {}

    def add(self, source, definition):
        kind = definition.get("type")
        if kind == "region_settings" and "id" in definition:
            self.regions[definition["id"]] = {"source": source, "definition": definition}
        if kind in ITEM_TYPES:
            kind = "item"
        if kind not in (*TYPES, *ASSETS, "MONSTER"):
            return
        ident = definition.get("id", definition.get("abstract"))
        if ident is None and kind == "monstergroup":
            ident = definition.get("name")
        for name in dict.fromkeys(names(ident) + names(definition.get("alias"))):
            self.records[kind][name].append({"source": source, "definition": definition})
            if "abstract" not in definition:
                self.public[kind].add(name)

    def require(self, kind, ident):
        values = self.records[kind].get(ident, ())
        if len(values) != 1:
            raise ValueError(f"Expected one {kind} {ident!r}, found {len(values)}.")
        return values[0]

    def context(self, ident):
        region = self.regions.get("default", {})
        contexts = region.get("definition", {}).get("omt_population", {}).get("contexts", {})
        if not isinstance(ident, str) or ident not in contexts:
            raise ValueError(f"Unknown population context {ident!r}.")
        return {"id": ident, "source": region["source"], "definition": contexts[ident]}

    def activity(self, ident):
        row = self.require("location_activity", ident)
        data = row["definition"]
        if "furniture_activity" in data:
            parent_id = data["furniture_activity"]
            if not isinstance(parent_id, str) or parent_id == ident:
                raise ValueError(f"Invalid furniture activity for location activity {ident!r}.")
            parent = self.require("location_activity", parent_id)["definition"]
            if "furniture_activity" in parent:
                raise ValueError(f"Furniture activity {parent_id!r} cannot itself have a furniture activity.")
            data = {field: parent[field] for field in ("requirements", "suitable_roles") if field in parent} | data
            row = {**row, "definition": data}
        requirements = data.get("requirements")
        if not isinstance(requirements, dict) or any(
            not isinstance(rule, dict) or type(rule.get("minimum")) is not int or rule["minimum"] < 1
            or type(rule.get("working_access")) is not int or not 0 <= rule["working_access"] <= 4
            for rule in requirements.values()
        ):
            raise ValueError(f"Invalid requirements for location activity {ident!r}.")
        suitable = data.get("suitable_roles", [])
        if not distinct_names(suitable):
            raise ValueError(f"Invalid suitable roles for location activity {ident!r}.")
        for role in (*requirements, *suitable):
            self.role(role)
        return row

    def role(self, ident):
        row = self.require("location_role", ident)
        purpose = row["definition"].get("purpose")
        if not isinstance(purpose, str) or not purpose.strip():
            raise ValueError(f"Missing purpose for location role {ident!r}.")
        return row

    def difficulty(self, ident):
        row = self.require("location_difficulty", ident)
        data = row["definition"]
        bounds = data.get("additional_population")
        types = data.get("encounter_types")
        if (type(data.get("rank")) is not int or data["rank"] < 0
                or data.get("primary_reward_tier") not in TIERS
                or type(data.get("guaranteed_hostiles")) is not bool
                or not distinct_names(types) or not set(types) <= ENCOUNTERS
                or not isinstance(bounds, list) or len(bounds) != 2
                or any(type(n) is not int for n in bounds)
                or not 0 <= bounds[0] <= bounds[1] <= 2_147_483_647
                or (bounds[0] > 0 and not data["guaranteed_hostiles"])
                or (bounds[1] > 0 and "group" not in types)):
            raise ValueError(f"Invalid location difficulty {ident!r}.")
        return row

    def ancestry(self, kind, ident, seen=()):
        if ident in seen:
            return []
        chain = []
        for row in self.records[kind].get(ident, ()):
            parent = row["definition"].get("copy-from")
            chain.extend([row, *self.ancestry(kind, parent, (*seen, ident))])
        return chain

    def metadata(self, kind, ident):
        rows = self.records[kind].get(ident, ())
        if len(rows) != 1:
            # Multiple additive native group declarations are valid. Only explicit,
            # consistent classifications on those declarations can classify the group.
            declared = [row["definition"][META] for row in rows if META in row["definition"]]
            if not declared:
                return {}
            if (kind in {"item_group", "monstergroup"} and len(declared) != len(rows)
                    or any(m != declared[0] for m in declared)):
                raise ValueError(f"Conflicting {META} annotations on {kind} {ident!r}.")
            meta = declared[0]
        else:
            meta = next((row["definition"][META] for row in self.ancestry(kind, ident)
                         if META in row["definition"]), {})
        if not isinstance(meta, dict):
            raise ValueError(f"Expected an object for {META} on {kind} {ident!r}.")
        return meta

    def suitable(self, kind, ident, *, activity=None, role=None, placements=()):
        if kind == "item_group":
            return self.stock_matches(ident, activity=activity, role=role, placements=placements or ("normal",))
        meta = self.metadata(kind, ident)
        if not meta:
            return False
        if kind == "monstergroup":
            self.validate_monster(ident, meta)
            if (meta["placement"] != "normal" or "location_functions" in meta
                    or {"scripted", "internal"}.intersection(meta["uses"])):
                return False
        roles = meta.get("roles", ())
        if role and role not in roles:
            return False
        if kind == "furniture":
            placement = meta.get("placement")
            if placement not in PLACEMENTS or (placements and placement not in placements):
                return False
            if placement == "internal" and (activity or not placements):
                return False
        if not activity or activity in meta.get("activities", ()):
            return True
        if kind != "furniture":
            return False
        definition = self.activity(activity)["definition"]
        if definition.get("furniture_activity") in meta.get("activities", ()):
            return True
        if meta.get("activities") != []:
            return False
        if role:
            return True
        return bool(set(roles).intersection(definition["requirements"])
                    or set(roles).intersection(definition.get("suitable_roles", ())))

    def stock_matches(self, ident, *, activity=None, role=None, storage_role=None, terrain_role=None,
                      placements=("normal",), tier=None):
        data = self.metadata("item_group", ident)
        return (
            data.get("placement") in placements
            and (not role or role in data.get("roles", ()))
            and (not storage_role or storage_role in data.get("storage_roles", ()))
            and (not terrain_role or terrain_role in data.get("terrain_roles", ()))
            and (not tier or tier == data.get("reward_tier"))
            and (not activity or activity in data.get("activities", ()) or context_independent_stock(data))
        )

    def compatible(self, furniture, group, activities, *, function=None, allow_restricted=False):
        stock = self.metadata("item_group", group)
        eligible = SELECTABLE_STOCK if allow_restricted else ("normal",)
        if stock.get("placement") not in eligible:
            return False
        if "location_functions" in stock and function not in stock["location_functions"]:
            return False
        applicable = context_independent_stock(stock) or set(activities).intersection(stock.get("activities", ()))
        return bool(applicable) and any(
            self.suitable("furniture", furniture, role=role) for role in stock.get("storage_roles", ())
        )

    def matches_name(self, kind, ident, search):
        text = search.casefold()
        if text in ident.casefold():
            return True
        for row in self.ancestry(kind, ident):
            name = row["definition"].get("name")
            labels = name.values() if isinstance(name, dict) else (name,)
            if any(isinstance(label, str) and text in label.casefold() for label in labels):
                return True
        return False

    def resolve(self, function, difficulty=None):
        result = self.require("location_function", function)
        data = result["definition"]
        if not isinstance(data.get("purpose"), str) or not data["purpose"].strip():
            raise ValueError(f"Missing purpose for location function {function!r}.")
        required, optional = data.get("required_activities"), data.get("optional_activities")
        if (not required or not distinct_names(required) or not distinct_names(optional)
                or set(required) & set(optional)):
            raise ValueError(f"Invalid required or optional activities for {function!r}.")
        defining = data.get("population_activities")
        if not defining or not distinct_names(defining) or set(defining) - set((*required, *optional)):
            raise ValueError(f"Expected nonempty population activities declared by {function!r}.")
        context = data.get("placement_context")
        placement = self.context(context)
        region = self.regions["default"]["definition"]
        role = data.get("settlement_role")
        catalog = region.get("city", {}).get("catalog", {})
        if role is not None and not any(entry.get("role") == role for entry in catalog.values()):
            raise ValueError(f"Unknown settlement catalog role {role!r} for {function!r}.")
        group = data.get("default_encounter_group")
        if not isinstance(group, str):
            raise ValueError(f"Missing default encounter group for {function!r}.")
        minimum = self.metadata("monstergroup", group).get("minimum_difficulty")
        if not self.monster_matches(group, use="location_population", context=context, difficulty=minimum,
                                    function=function):
            raise ValueError(f"Default population group {group!r} is not classified for {context!r} in {function!r}.")
        activities = [self.activity(ident) for ident in (*required, *optional)]
        if any(not activity["definition"]["requirements"] for activity in activities[:len(required)]):
            raise ValueError(f"Required activities must have physical requirements for {function!r}.")
        preset = self.difficulty(difficulty) if difficulty else None
        if (preset and preset["definition"]["additional_population"][1] > 0
                and not self.monster_matches(group, use="location_population", context=context,
                                             difficulty=difficulty, function=function)):
            raise ValueError(f"Default population group {group!r} is not permitted at {difficulty!r} difficulty.")
        return {
            "function": result, "activities": activities, "placement_context": placement,
            **({"difficulty": preset} if preset else {}),
        }

    def monster_matches(self, ident, *, use, context, difficulty=None, activities=None, function=None,
                        specialized=False):
        meta = self.metadata("monstergroup", ident)
        if ident not in self.public["monstergroup"]:
            return False
        self.validate_monster(ident, meta)
        uses = meta["uses"]
        if (use not in uses or {"internal", "scripted"}.intersection(uses)
                or context not in meta.get("contexts", ()) or meta.get("placement") not in {"normal", "restricted"}):
            return False
        functions = meta.get("location_functions")
        if (meta["placement"] == "restricted" or functions is not None) and function not in (functions or ()):
            return False
        tags = meta.get("activities", ())
        if use == "location_population" and function is not None:
            defining = self.require("location_function", function)["definition"]["population_activities"]
            if tags and not set(defining).intersection(tags):
                return False
        if activities is not None and (tags or specialized) and not set(activities).intersection(tags):
            return False
        if use in HOSTILE_USES:
            minimum = meta.get("minimum_difficulty")
            if not difficulty or not minimum:
                return False
            preset = self.difficulty(difficulty)["definition"]
            return ("group" in preset["encounter_types"] and preset["additional_population"][1] > 0
                    and self.difficulty(minimum)["definition"]["rank"] <= preset["rank"])
        return True

    def findings(self):
        errors = []

        def check(kind, ident, validate):
            try:
                validate(ident)
            except ValueError as error:
                errors.append({"kind": kind, "id": ident, "message": str(error),
                               "sources": [row["source"] for row in self.records[kind][ident]]})

        for kind, validate in zip(TYPES, (self.resolve, self.activity, self.difficulty, self.role), strict=True):
            for ident in sorted(self.public[kind]):
                check(kind, ident, validate)
        for kind in ASSETS:
            for ident, rows in sorted(self.records[kind].items()):
                if (kind in {"furniture", "item_group", "monstergroup"} and ident in self.public[kind]
                        or any(META in row["definition"] for row in rows)):
                    check(kind, ident, lambda name: self.validate_metadata(kind, name))
        return errors

    def validate_metadata(self, kind, ident):
        data = self.metadata(kind, ident)
        if kind == "item_group":
            self.validate_stock(ident, data)
            return
        if kind == "monstergroup":
            self.validate_monster(ident, data)
            return
        activities = data.get("activities")
        if not distinct_names(activities) or (kind not in {"furniture", "terrain"} and not activities):
            raise ValueError("Expected activities (nonempty except for generic furniture and terrain).")
        for activity in activities:
            self.activity(activity)
        field = "roles" if kind in ("terrain", "furniture") else None
        if field:
            empty_variant = kind == "furniture" and data.get("placement") == "variant"
            if not distinct_names(data.get(field)) or (not data[field] and not empty_variant):
                raise ValueError(f"Expected {field} (nonempty except for nonfunctional variants).")
            for role in data[field]:
                self.role(role)
        if kind == "furniture":
            placement = data.get("placement")
            if placement not in PLACEMENTS:
                raise ValueError("Expected a known furniture placement classification.")
            if ("internal" in data["roles"]) != (placement == "internal") or (
                placement == "internal" and (data["roles"] != ["internal"] or activities)
            ):
                raise ValueError("Internal furniture must have only the internal role and no activities.")
            if activities and not data["roles"]:
                raise ValueError("Furniture without a functional role cannot support activities.")
        if "reward_tier" in data and data["reward_tier"] not in TIERS:
            raise ValueError("Expected a known reward tier.")

    def validate_monster(self, ident, data):
        if any(META not in row["definition"] for row in self.records["monstergroup"][ident]):
            raise ValueError(f"Every native declaration must have explicit {META} metadata.")
        unknown = set(data) - {"uses", "activities", "contexts", "minimum_difficulty", "placement", "location_functions"}
        if unknown:
            raise ValueError(f"Unknown monster group design fields: {', '.join(sorted(unknown))}.")
        uses = data.get("uses")
        placement = data.get("placement")
        if not uses or not distinct_names(uses) or not set(uses) <= set(MONSTER_USES):
            raise ValueError("Expected a nonempty list of distinct, known monster group uses.")
        if placement not in MONSTER_PLACEMENTS:
            raise ValueError("Expected a known monster group placement.")
        if "internal" in uses and (uses != ["internal"] or placement != "internal"):
            raise ValueError("Internal use requires internal placement and cannot be combined with other uses.")
        if placement == "internal" and set(uses) - {"internal", "scripted"}:
            raise ValueError("Internal placement conflicts with a selectable monster group use.")
        if set(uses) <= {"internal", "scripted"} and (
            data.get("activities") or "location_functions" in data
        ):
            raise ValueError("Internal and scripted-only groups cannot have activity or function associations.")
        for field, resolve in (
            ("contexts", self.context), ("activities", self.activity),
            ("location_functions", lambda name: self.require("location_function", name)),
        ):
            values = data.get(field, [])
            if not distinct_names(values) or (field == "location_functions" and field in data and not values):
                raise ValueError(f"Expected distinct monster group {field}.")
            for value in values:
                resolve(value)
        if set(uses) - {"internal", "scripted"} and not data.get("contexts"):
            raise ValueError("Expected nonempty contexts for selectable monster group uses.")
        if HOSTILE_USES.intersection(uses):
            minimum = self.difficulty(data.get("minimum_difficulty"))["definition"]
            if minimum["additional_population"][1] == 0:
                raise ValueError("Hostile minimum difficulty must allow additional population.")
        elif "minimum_difficulty" in data:
            raise ValueError("Only hostile uses can specify minimum difficulty.")

    def validate_stock(self, ident, data):
        if any(META not in row["definition"] for row in self.records["item_group"][ident]):
            raise ValueError(f"Every native declaration must have explicit {META} metadata.")
        unknown = set(data) - {"roles", "activities", "storage_roles", "terrain_roles", "placement",
                               "reward_tier", "location_functions"}
        if unknown:
            raise ValueError(f"Unknown item group design fields: {', '.join(sorted(unknown))}.")
        placement = data.get("placement")
        if placement not in STOCK_PLACEMENTS:
            raise ValueError("Expected a known item group placement classification.")
        activities = data.get("activities")
        if not distinct_names(activities):
            raise ValueError("Expected an item group activity list.")
        for activity in activities:
            self.activity(activity)
        roles = data.get("roles")
        if not distinct_names(roles) or (not roles and placement != "internal"):
            raise ValueError("Expected item group roles (nonempty except for internal groups).")
        for role in roles:
            self.role(role)
        target_fields = ("storage_roles", "terrain_roles")
        has_target = False
        for field in target_fields:
            targets = data.get(field, [])
            if not distinct_names(targets):
                raise ValueError(f"Expected a list of compatible {field}.")
            for target in targets:
                self.role(target)
            has_target = has_target or bool(targets)
        if placement in SELECTABLE_STOCK:
            if not has_target:
                raise ValueError("Independently selectable stock must declare a compatible target.")
            if not activities and not context_independent_stock(data):
                raise ValueError("Only ordinary incidental stock and fixture contents can omit activities.")
            if "merchandise" in roles and "retail" in activities:
                raise ValueError("Merchandise requires a specific activity, not just generic retail.")
        elif has_target or "reward_tier" in data or "location_functions" in data:
            raise ValueError("Non-selectable groups cannot declare targets, reward tiers or location restrictions.")
        if "reward_tier" in data and (
            data["reward_tier"] not in TIERS or not activities or "waste" in roles
            or set(roles) <= {"clutter", "fixture_contents"}
        ):
            raise ValueError("Expected a known reward tier for non-incidental, activity-specific stock.")
        if "location_functions" in data:
            functions = data["location_functions"]
            if not functions or not distinct_names(functions) or not activities:
                raise ValueError("Expected explicit activities and a nonempty location function restriction.")
            for function in functions:
                self.require("location_function", function)

    def describe(self, kind, ident):
        chain = self.ancestry(kind, ident)
        result = {"id": ident, "kind": kind, "design": self.metadata(kind, ident), "declarations": chain}
        seen = set()
        contents = []

        def visit(category, name, rows):
            if (category, name) in seen:
                return
            seen.add((category, name))
            if (category, name) != (kind, ident):
                contents.append({"kind": category, "id": name, "declarations": rows})
            for row in rows:
                for child_kind, child in group_references(category, row["definition"]):
                    visit(child_kind, child, self.ancestry(child_kind, child))

        visit(kind, ident, chain)
        if kind in {"item_group", "monstergroup"}:
            result["contents"] = contents
        return result


def group_references(kind, definition):
    def reference(category, value):
        if isinstance(value, list) and value and isinstance(value[0], str):
            value = value[0]
        if isinstance(value, str):
            yield category, value

    def item_entries(entries, default=None):
        for entry in entries:
            if isinstance(entry, dict):
                for key in ("item", "group", "container-item", "container-group", "ammo-item", "ammo-group",
                            "contents-item", "contents-group"):
                    category = "item_group" if key.endswith("group") else "item"
                    if key.startswith("contents-"):
                        yield from ((category, ident) for ident in names(entry.get(key)))
                    else:
                        yield from reference(category, entry.get(key))
                for key in ("collection", "distribution", "entries"):
                    yield from item_entries(entry.get(key, ()))
            elif default:
                yield from reference(default, entry)

    if kind == "item_group":
        default = "item" if definition.get("subtype", "old") == "old" else None
        for field, category in (("items", "item"), ("groups", "item_group"), ("entries", default)):
            yield from item_entries(definition.get(field, ()), category)
    elif kind == "monstergroup":
        yield from reference("MONSTER", definition.get("default"))
        yield from reference("monstergroup", definition.get("new_monster_group_id"))
        for entry in definition.get("monsters", ()):
            yield from reference("MONSTER", entry.get("monster"))
            yield from reference("monstergroup", entry.get("monster_group"))
