"""Shared location-design queries over declarations already read by the caller."""

from collections import defaultdict

TYPES = ("location_function", "location_activity", "location_difficulty", "location_role")
PLACEMENTS = ("normal", "variant", "restricted", "internal")
ASSETS = ("terrain", "furniture", "item", "item_group", "monstergroup")
ITEM_TYPES = frozenset(
    "AMMO ARMOR BATTERY BIONIC BOOK COMESTIBLE ENGINE GENERIC GUN GUNMOD MAGAZINE "
    "PET_ARMOR TOOL TOOLMOD TOOL_ARMOR WHEEL".split()
)
META = "//design"
TIERS = ("common", "useful", "specialist", "progression")
ENCOUNTERS = {"group", "exact"}


def names(value):
    if isinstance(value, str):
        return [value]
    return [entry for entry in value if isinstance(entry, str)] if isinstance(value, list) else []


def distinct_names(value):
    return isinstance(value, list) and names(value) == value and all(value) and len(set(value)) == len(value)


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
        requirements = data.get("requirements")
        if not isinstance(requirements, dict) or not requirements or any(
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
            if any(m != declared[0] for m in declared):
                raise ValueError(f"Conflicting {META} annotations on {kind} {ident!r}.")
            meta = declared[0]
        else:
            meta = next((row["definition"][META] for row in self.ancestry(kind, ident)
                         if META in row["definition"]), {})
        if not isinstance(meta, dict):
            raise ValueError(f"Expected an object for {META} on {kind} {ident!r}.")
        return meta

    def suitable(self, kind, ident, *, activity=None, role=None, placements=()):
        meta = self.metadata(kind, ident)
        if not meta:
            return False
        roles = meta.get("roles", meta.get("storage_roles", ()))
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
        if kind != "furniture" or meta.get("activities") != []:
            return False
        if role:
            return True
        definition = self.activity(activity)["definition"]
        return bool(set(roles).intersection(definition["requirements"])
                    or set(roles).intersection(definition.get("suitable_roles", ())))

    def compatible(self, furniture, group, activities):
        stock = self.metadata("item_group", group)
        return any(
            self.suitable("furniture", furniture, activity=activity, role=role)
            for activity in set(activities).intersection(stock.get("activities", ()))
            for role in stock.get("storage_roles", ())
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
        meta = self.metadata("monstergroup", group)
        if (group not in self.public["monstergroup"] or meta.get("purpose") != "location_encounter"
                or context not in meta.get("contexts", ())):
            raise ValueError(f"Default encounter group {group!r} is not classified for {context!r} in {function!r}.")
        self.difficulty(meta.get("minimum_difficulty"))
        activities = [self.activity(ident) for ident in (*required, *optional)]
        preset = self.difficulty(difficulty) if difficulty else None
        if (preset and preset["definition"]["additional_population"][1] > 0
                and not self.monster_matches(group, context, difficulty)):
            raise ValueError(f"Default encounter group {group!r} is not permitted at {difficulty!r} difficulty.")
        return {
            "function": result, "activities": activities, "placement_context": placement,
            **({"difficulty": preset} if preset else {}),
        }

    def monster_matches(self, ident, context, difficulty):
        meta = self.metadata("monstergroup", ident)
        minimum = meta.get("minimum_difficulty")
        preset = self.difficulty(difficulty)["definition"]
        return bool(
            "group" in preset["encounter_types"]
            and preset["additional_population"][1] > 0
            and meta.get("purpose") == "location_encounter" and context in meta.get("contexts", ())
            and minimum is not None
            and self.difficulty(minimum)["definition"]["rank"] <= preset["rank"]
        )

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
                if (kind == "furniture" and ident in self.public[kind]
                        or any(META in row["definition"] for row in rows)):
                    check(kind, ident, lambda name: self.validate_metadata(kind, name))
        return errors

    def validate_metadata(self, kind, ident):
        data = self.metadata(kind, ident)
        if kind == "monstergroup":
            contexts = data.get("contexts")
            if (data.get("purpose") not in {"background", "location_encounter", "wildlife"}
                    or not contexts or not distinct_names(contexts)):
                raise ValueError("Expected a monster group purpose and nonempty contexts.")
            for context in contexts:
                self.context(context)
            self.difficulty(data.get("minimum_difficulty"))
            return
        activities = data.get("activities")
        if not distinct_names(activities) or (kind != "furniture" and not activities):
            raise ValueError("Expected activities (nonempty except for generic furniture).")
        for activity in activities:
            self.activity(activity)
        field = "storage_roles" if kind == "item_group" else "roles" if kind in ("terrain", "furniture") else None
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
        if (kind == "item_group" or "reward_tier" in data) and data.get("reward_tier") not in TIERS:
            raise ValueError("Expected a known reward tier.")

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
