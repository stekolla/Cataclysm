"""Shared location-design queries over declarations already read by the caller."""

from collections import defaultdict
from itertools import chain

TYPES = ("location_function", "location_activity", "location_difficulty", "location_role")
PLACEMENTS = ("normal", "variant", "restricted", "internal")
STOCK_PLACEMENTS = ("normal", "component", "restricted", "non_location", "internal")
SELECTABLE_STOCK = ("normal", "restricted")
CONTEXT_INDEPENDENT_STOCK_ROLES = {"clutter", "fixture_contents", "waste"}
PHYSICAL = ("terrain", "furniture", "vehicle")
ASSETS = (*PHYSICAL, "item", "item_group", "monstergroup")
ITEM_TYPES = frozenset(
    "AMMO ARMOR BATTERY BIONIC BIONIC_ITEM BOOK COMESTIBLE CONTAINER ENGINE FUEL GENERIC GUN GUNMOD MAGAZINE "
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


def stock_surface(kind, flags):
    return not {"NOITEM", "DESTROY_ITEM"}.intersection(flags) and (
        kind == "terrain" or kind == "furniture" and bool({"PLACE_ITEM", "FLAT_SURF"}.intersection(flags))
    )


def context_independent_stock(data):
    roles = data.get("roles", ())
    return (data.get("placement") == "normal" and data.get("activities") == []
            and "merchandise" not in roles and bool(CONTEXT_INDEPENDENT_STOCK_ROLES.intersection(roles)))


def physical_requirements(definition):
    for role, rule in definition["requirements"].items():
        yield {"any_of": [role], **rule}
    yield from definition["alternative_requirements"]


def physical_roles(definition, *, optional=True):
    """Ordered physical capabilities for validation or discovery, including inherited alternatives."""
    roles = dict.fromkeys(role for rule in physical_requirements(definition) for role in rule["any_of"])
    if optional:
        roles.update(dict.fromkeys(definition["suitable_roles"]))
    return roles.keys()


class DesignIndex:
    def __init__(self):
        self.records = defaultdict(lambda: defaultdict(list))
        self.public = defaultdict(set)
        self.regions = {}

    def add(self, source, definition):
        kind = definition.get("type")
        if kind == "region_settings" and "id" in definition:
            self.regions[definition["id"]] = {"source": source, "definition": definition}
        if kind in ("overmap_location", "overmap_connection"):
            self.public[kind].update(names(definition.get("id")))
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
        meta = data.get(META, {})
        if not isinstance(meta, dict):
            raise ValueError(f"Expected design metadata for {ident!r}.")
        areas = meta.get("typical_area", {})
        if not isinstance(areas, dict):
            raise ValueError(f"Expected typical_area by placement context for {ident!r}.")
        for context, examples in areas.items():
            self.context(context)
            if not isinstance(examples, dict) or not all(
                name.strip() and isinstance(bounds, list) and len(bounds) == 2
                and all(type(n) is int for n in bounds) and 0 < bounds[0] <= bounds[1]
                for name, bounds in examples.items()
            ):
                raise ValueError(f"Invalid typical interior areas for {ident!r} in {context!r}.")
        if "furniture_activity" in data:
            parent_id = data["furniture_activity"]
            if not isinstance(parent_id, str) or parent_id == ident:
                raise ValueError(f"Invalid furniture activity for location activity {ident!r}.")
            parent = self.require("location_activity", parent_id)["definition"]
            if "furniture_activity" in parent:
                raise ValueError(f"Furniture activity {parent_id!r} cannot itself have a furniture activity.")
            own_physical = "requirements" in data or "alternative_requirements" in data
            inherited = {} if own_physical else {
                field: parent.get(field, default)
                for field, default in (("requirements", {}), ("alternative_requirements", []))
            }
            suitable = data.get("suitable_roles", [])
            parent_suitable = parent.get("suitable_roles", [])
            if not distinct_names(suitable) or not distinct_names(parent_suitable):
                raise ValueError(f"Invalid suitable roles for location activity {ident!r}.")
            data = inherited | data | {"suitable_roles": list(dict.fromkeys(parent_suitable + suitable))}
        requirements = data.get("requirements", {} if "alternative_requirements" in data else None)
        alternatives = data.get("alternative_requirements", [])
        if not isinstance(requirements, dict) or not isinstance(alternatives, list):
            raise ValueError(f"Invalid requirements for location activity {ident!r}.")
        for rule, alternative in chain(((rule, False) for rule in requirements.values()),
                                       ((rule, True) for rule in alternatives)):
            fields = {"minimum", "working_access", "arrangement"} | ({"any_of"} if alternative else set())
            if (not isinstance(rule, dict) or rule.keys() - fields
                    or type(rule.get("minimum")) is not int or rule["minimum"] < 1
                    or type(rule.get("working_access")) is not int or not 0 <= rule["working_access"] <= 4
                    or ("arrangement" in rule and rule["arrangement"] not in ("enclosed", "contiguous", "shelter"))
                    or (alternative and (not distinct_names(rule.get("any_of")) or len(rule["any_of"]) < 2))):
                raise ValueError(f"Invalid physical requirement for location activity {ident!r}: {rule!r}.")
        suitable = data.get("suitable_roles", [])
        if not distinct_names(suitable):
            raise ValueError(f"Invalid suitable roles for location activity {ident!r}.")
        stock = data.get("suitable_stock_roles")
        if not distinct_names(stock):
            raise ValueError(f"Invalid suitable stock roles for location activity {ident!r}.")
        required_stock = data.get("required_stock_roles")
        self.validate_stock_requirements(required_stock, ident)
        preferences = data.get("stocking", {})
        if not isinstance(preferences, dict):
            raise ValueError(f"Expected stocking by furniture role for {ident!r}.")
        targets = set(requirements).union(suitable, *(rule["any_of"] for rule in alternatives))
        for role, groups in preferences.items():
            if role not in targets:
                raise ValueError(f"Unsupported stocking role {role!r} for {ident!r}.")
            if not groups or not distinct_names(groups):
                raise ValueError(f"Expected distinct stocking preferences for {ident}/{role}.")
            for group in groups:
                if group not in self.public["item_group"] or not self.stock_matches(
                    group, activity=ident, storage_role=role,
                ):
                    raise ValueError(f"Incompatible stocking preference {group!r} for {ident}/{role}.")
        for role in (*requirements, *suitable, *stock, *(role for rule in alternatives for role in rule["any_of"])):
            self.role(role)
        return {**row, "definition": {
            **data, "requirements": requirements, "alternative_requirements": alternatives, "suitable_roles": suitable,
            "required_stock_roles": required_stock, "suitable_stock_roles": stock,
        }}

    def validate_stock_requirements(self, rules, owner):
        if not isinstance(rules, list):
            raise ValueError(f"Expected a list of stock requirements for {owner!r}.")
        for rule in rules:
            if (not isinstance(rule, dict) or rule.keys() - {"any_of", "scope", "unless_physical_role"}
                    or not distinct_names(rule.get("any_of")) or not rule["any_of"]
                    or rule.get("scope") not in ("space", "location")
                    or ("unless_physical_role" in rule and (
                        rule["scope"] != "space" or not isinstance(rule["unless_physical_role"], str)
                    ))):
                raise ValueError(f"Invalid stock requirement for {owner!r}: {rule!r}.")
            for role in rule["any_of"]:
                self.role(role)
            if "unless_physical_role" in rule:
                self.role(rule["unless_physical_role"])

    def function_stock_requirements(self, function):
        data = self.require("location_function", function)["definition"]
        extra_stock = data.get("activity_stock_requirements", {})
        declared = set(names(data.get("required_activities")) + names(data.get("optional_activities")))
        if not isinstance(extra_stock, dict) or extra_stock.keys() - declared:
            raise ValueError(f"Invalid activity stock requirements for {function!r}: expected declared activities.")
        for activity, rules in extra_stock.items():
            self.validate_stock_requirements(rules, f"{function}/{activity}")
        return extra_stock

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

    def resolved(self, kind, ident):
        data = {}
        for row in reversed(self.ancestry(kind, ident)):
            raw = row["definition"]
            data.update(raw)
            if kind in ("terrain", "furniture"):
                flags = set(data.get("flags", ()))
                flags.update(raw.get("extend", {}).get("flags", ()))
                flags.difference_update(raw.get("delete", {}).get("flags", ()))
                data["flags"] = sorted(flags)
        return data

    @staticmethod
    def classified(meta):
        return bool(meta.keys() - {"description"})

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
        elif kind in ("item", *PHYSICAL):
            # Prose and classification inherit independently. An explicit empty
            # object still replaces the classification and must be validated.
            classification = None
            prose = {}
            for row in self.ancestry(kind, ident):
                if META not in row["definition"]:
                    continue
                annotation = row["definition"][META]
                if not isinstance(annotation, dict):
                    raise ValueError(f"Expected an object for {META} on {kind} {ident!r}.")
                if "description" in annotation and not prose:
                    description = annotation["description"]
                    if not isinstance(description, str) or not description.strip():
                        raise ValueError(f"Expected a nonblank design description on {kind} {ident!r}.")
                    prose["description"] = description
                if classification is None and annotation.keys() != {"description"}:
                    classification = annotation
                if classification is not None and prose:
                    break
            if kind == "item" and classification == {}:
                raise ValueError("Expected distinct activities, nonempty for items.")
            meta = (classification or {}) | prose
        else:
            meta = next((row["definition"][META] for row in self.ancestry(kind, ident)
                         if META in row["definition"]), {})
        if not isinstance(meta, dict):
            raise ValueError(f"Expected an object for {META} on {kind} {ident!r}.")
        if kind in PHYSICAL:
            contexts = [] if meta.get("placement") == "internal" else ["universal"]
            return {"placement": "normal", "roles": [], "contexts": contexts} | meta
        return meta

    def declared_tiles(self, kind):
        for ident in sorted(self.public[kind]):
            if any(ident in names(row["definition"].get("id")) for row in self.records[kind][ident]):
                meta = self.metadata(kind, ident)
                if meta["placement"] != "internal":
                    yield ident, meta

    def context_tiles(self, kind, context, *, normal_only=False):
        """Only declared IDs enter a palette. Aliases and other contexts remain available to explicit lookups."""
        for ident, meta in self.declared_tiles(kind):
            if normal_only and meta["placement"] != "normal":
                continue
            contexts = meta["contexts"]
            if contexts == ["universal"] or ("universal" not in contexts and context in contexts):
                yield ident, meta

    def suitable(self, kind, ident, *, activity=None, role=None, placements=()):
        if kind == "item_group":
            return self.stock_matches(ident, activity=activity, role=role, placements=placements or ("normal",))
        meta = self.metadata(kind, ident)
        if ident not in self.public[kind] or not self.classified(meta):
            return False
        if kind == "monstergroup":
            self.validate_monster(ident, meta)
            if (meta["placement"] != "normal" or "location_functions" in meta
                    or {"scripted", "internal"}.intersection(meta["uses"])):
                return False
        roles = meta.get("roles", ())
        if role and role not in roles:
            return False
        if kind in PHYSICAL and meta["placement"] == "internal":
            return False
        if kind in ("furniture", "vehicle"):
            placement = meta["placement"]
            if placement not in PLACEMENTS or (placements and placement not in placements):
                return False
            if not activity:
                return True
            supported = physical_roles(self.activity(activity)["definition"])
            return role in supported if role else bool(supported & roles)
        if kind == "terrain" and meta["placement"] not in (placements or ("normal", "restricted")):
            return False
        if not activity or activity in meta.get("activities", ()):
            return True
        if kind != "terrain":
            return False
        definition = self.activity(activity)["definition"]
        if meta.get("activities"):
            return definition.get("furniture_activity") in meta["activities"]
        return bool(physical_roles(definition) & roles)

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

    def stock_eligible(self, group, activities, *, function=None, allow_restricted=False):
        stock = self.metadata("item_group", group)
        eligible = SELECTABLE_STOCK if allow_restricted else ("normal",)
        if stock.get("placement") not in eligible:
            return False
        functions = stock.get("location_functions")
        if ((functions is not None or stock["placement"] == "restricted") and function not in (functions or ())):
            return False
        return context_independent_stock(stock) or bool(set(activities).intersection(stock.get("activities", ())))

    def compatible(self, target, group, activities, *, kind="furniture", function=None, allow_restricted=False):
        if kind not in ("terrain", "furniture"):
            return False
        field = "storage_roles" if kind == "furniture" else "terrain_roles"
        return self.stock_eligible(group, activities, function=function, allow_restricted=allow_restricted) and any(
            self.suitable(kind, target, role=role) for role in self.metadata("item_group", group).get(field, ())
        )

    def has_primary_reward(self, function, activities, context, tier):
        return bool(self.primary_reward_activities(function, activities, context, tier))

    def primary_reward_activities(self, function, activities, context, tier):
        """Find feasible activities before construction checks actual placements."""
        activities = set(activities)
        if function:
            sources = self.require("location_function", function)["definition"].get("primary_reward_activities")
            if sources is not None:
                activities.intersection_update(sources)
        matches = set()
        targets = {}
        for group in self.public["item_group"]:
            stock = self.metadata("item_group", group)
            if stock.get("reward_tier") != tier:
                continue
            candidates = activities.intersection(stock.get("activities", ())) - matches
            if not candidates or not self.stock_eligible(
                group, candidates, function=function, allow_restricted=True,
            ):
                continue
            for kind, field in (("furniture", "storage_roles"), ("terrain", "terrain_roles")):
                if not stock.get(field):
                    continue
                if kind not in targets:
                    targets[kind] = {
                        role for target, meta in self.declared_tiles(kind)
                        if meta["roles"] and self.suitable(kind, target)
                        and stock_surface(kind, self.resolved(kind, target)["flags"])
                        for role in meta["roles"]
                    }
                if targets[kind].intersection(stock[field]):
                    matches.update(candidates)
                    break
        for item in self.public["item"]:
            meta = self.metadata("item", item)
            if meta.get("reward_tier") == tier:
                matches.update(activities.intersection(meta.get("activities", ())))
        return matches

    def descriptions(self, kind, ident):
        native = self.resolved(kind, ident).get("description")
        labels = native.values() if isinstance(native, dict) else (native,)
        return [s for s in (*labels, self.metadata(kind, ident).get("description")) if isinstance(s, str)]

    def matches_name(self, kind, ident, search):
        text = search.casefold()
        if text in ident.casefold():
            return True
        for row in self.ancestry(kind, ident):
            name = row["definition"].get("name")
            labels = name.values() if isinstance(name, dict) else (name,)
            if any(isinstance(label, str) and text in label.casefold() for label in labels):
                return True
        if kind in ("item", *PHYSICAL):
            return any(text in label.casefold() for label in self.descriptions(kind, ident))
        return False

    def validate_placement(self, function, rules):
        if (not isinstance(rules, dict) or rules.keys() - {"locations", "connections", "perimeter", "span"}
                or not rules.get("locations")):
            raise ValueError(f"Invalid placement requirements for {function!r}.")
        for field, kind in (("locations", "overmap_location"), ("connections", "overmap_connection")):
            values = rules.get(field, [])
            if (not distinct_names(values) or not set(values) <= self.public[kind]
                    or field == "connections" and not set(values) <= {"local_road", "local_railroad", "forest_trail"}):
                raise ValueError(f"Invalid {field} for {function!r}.")
        if "perimeter" in rules:
            tiles = rules["perimeter"]
            if not tiles or not distinct_names(tiles) or not set(tiles) <= self.public["terrain"]:
                raise ValueError(f"Invalid perimeter for {function!r}.")
        if "span" in rules:
            span = rules["span"]
            if (not isinstance(span, dict) or span.keys() != {"surface", "banks", "water", "shallows"}
                    or len(rules["locations"]) != 2 or any(not ids or not distinct_names(ids)
                    or not set(ids) <= self.public["terrain"] for ids in span.values())):
                raise ValueError(f"Invalid span for {function!r}.")

    def validate_site(self, data, preset, *, include_encounters):
        """Physical requirements and rewards apply even when encounter design is deferred."""
        function = data["id"]
        rules = data.get("site_requirements")
        profile = data.get("population_profile")
        if (not isinstance(rules, list) or not rules
                or data.get("reward_policy") not in ("required", "optional", "none")
                or type(data.get("vacant", False)) is not bool):
            raise ValueError(f"Expected site requirements and explicit policies for {function!r}.")
        assets = set()
        for rule in rules:
            if (not isinstance(rule, dict) or rule.keys() - {"minimum", "maximum", "any_of", "contiguous", "z"}
                    or type(rule.get("minimum")) is not int or rule["minimum"] < 1
                    or type(rule.get("maximum", 0)) is not int or rule.get("maximum", rule["minimum"]) < rule["minimum"]
                    or type(rule.get("contiguous", False)) is not bool or type(rule.get("z", 0)) is not int
                    or not distinct_names(rule.get("any_of")) or not rule["any_of"]):
                raise ValueError(f"Invalid physical site requirement for {function!r}: {rule!r}.")
            assets.update(rule["any_of"])
        for asset in assets:
            if not any(asset in self.public[kind] and self.metadata(kind, asset).get("placement") in
                       {"normal", "restricted", "variant"} for kind in ("terrain", "furniture")):
                raise ValueError(f"Unknown or internal site asset {asset!r} for {function!r}.")
        if data.get("vacant") and (data["reward_policy"] != "none" or data["required_activities"]):
            raise ValueError(f"Incompatible vacant site policy for {function!r}.")
        if not include_encounters:
            return
        if not isinstance(profile, dict):
            raise ValueError(f"Expected a population profile for {function!r}.")
        group = data.get("default_encounter_group")
        if profile == {"mode": "ambient"}:
            if group is not None:
                raise ValueError(f"Incompatible ambient or vacant site policy for {function!r}.")
            return
        near = profile.get("near")
        monsters = profile.get("required_monsters", [])
        if (profile.get("mode") != "habitat" or data.get("vacant")
                or profile.keys() - {"mode", "near", "radius", "required_monsters"}
                or not distinct_names(near) or not near or not set(near) <= assets
                or type(profile.get("radius")) is not int or not 1 <= profile["radius"] <= 8
                or not isinstance(monsters, list) or names(monsters) != monsters
                or not set(monsters) <= self.public["MONSTER"]
                or not (group or monsters)):
            raise ValueError(f"Invalid habitat or required monsters for {function!r}.")
        if preset and (not preset["guaranteed_hostiles"] or monsters and "exact" not in preset["encounter_types"]
                       or len(monsters) + bool(group) > preset["additional_population"][1]):
            raise ValueError(f"Difficulty {preset['id']!r} cannot support the required population for {function!r}.")

    def resolve(self, function, difficulty=None, *, include_encounters=True):
        result = self.require("location_function", function)
        data = result["definition"]
        if not isinstance(data.get("purpose"), str) or not data["purpose"].strip():
            raise ValueError(f"Missing purpose for location function {function!r}.")
        required, optional = data.get("required_activities"), data.get("optional_activities")
        site = "site_requirements" in data
        preset = self.difficulty(difficulty) if difficulty else None
        if (not (required or site) or not distinct_names(required) or not distinct_names(optional)
                or set(required) & set(optional)):
            raise ValueError(f"Invalid required or optional activities for {function!r}.")
        if site or {"population_profile", "reward_policy", "vacant"} & data.keys():
            self.validate_site(data, preset["definition"] if preset else None, include_encounters=include_encounters)
        needs_reward = data.get("reward_policy", "required") == "required"
        declared = set(required + optional)
        reward_sources = data.get("primary_reward_activities", required + optional)
        if (needs_reward and not reward_sources or not distinct_names(reward_sources) or set(reward_sources) - declared):
            raise ValueError(f"Expected primary reward activities declared by {function!r}.")
        defining = data.get("population_activities")
        if include_encounters and (not defining and not site or not distinct_names(defining)
                                   or set(defining) - declared or site and defining):
            raise ValueError(f"Expected nonempty population activities declared by {function!r}.")
        context = data.get("placement_context")
        placement = self.context(context)
        if "placement_requirements" in data:
            self.validate_placement(function, data["placement_requirements"])
            if not site and "span" in data["placement_requirements"]:
                raise ValueError(f"A span requires site evidence for {function!r}.")
        region = self.regions["default"]["definition"]
        role = data.get("settlement_role")
        catalog = region.get("city", {}).get("catalog", {})
        if role is not None and not any(entry.get("role") == role for entry in catalog.values()):
            raise ValueError(f"Unknown settlement catalog role {role!r} for {function!r}.")
        group = data.get("default_encounter_group") if include_encounters else None
        if include_encounters and (not site or group is not None) and not isinstance(group, str):
            raise ValueError(f"Missing default encounter group for {function!r}.")
        if group is not None:
            minimum = self.metadata("monstergroup", group).get("minimum_difficulty")
            if not self.monster_matches(group, use="location_population", context=context, difficulty=minimum,
                                        function=function):
                raise ValueError(f"Default population group {group!r} is not classified for {context!r} in {function!r}.")
        activities = [self.activity(ident) for ident in (*required, *optional)]
        extra_stock = self.function_stock_requirements(function)
        for row in activities:
            definition = row["definition"]
            if definition["id"] in extra_stock:
                row["definition"] = {**definition, "required_stock_roles": [
                    *definition["required_stock_roles"], *extra_stock[definition["id"]],
                ]}
        if any(not any(physical_requirements(row["definition"])) for row in activities[:len(required)]):
            raise ValueError(f"Required activities must have physical requirements for {function!r}.")
        if (group is not None and preset and preset["definition"]["additional_population"][1] > 0
                and not self.monster_matches(group, use="location_population", context=context,
                                             difficulty=difficulty, function=function)):
            raise ValueError(f"Default population group {group!r} is not permitted at {difficulty!r} difficulty.")
        if preset and data.get("reward_policy") != "none":
            tier = preset["definition"]["primary_reward_tier"]
            rewards = self.primary_reward_activities(function, declared, context, tier)
            if not rewards and needs_reward:
                raise ValueError(
                    f"Unsupported difficulty {difficulty!r} for {function!r}. No {tier!r} primary reward "
                    "matches its activities as an exact item or eligible stock on a compatible target."
                )
            for row in activities:
                if row["definition"]["id"] in rewards:
                    row["definition"]["primary_reward_tier"] = tier
        if not include_encounters:
            # Keep habitat landmarks for access checks without exposing spawn instructions.
            physical = {k: v for k, v in data.items() if k not in {
                "population_activities", "population_profile", "default_encounter_group",
            }}
            profile = data.get("population_profile")
            if isinstance(profile, dict) and profile.get("near"):
                physical["site_landmarks"] = profile["near"]
            result = {**result, "definition": physical}
            if preset:
                preset = {**preset, "definition": {k: v for k, v in preset["definition"].items() if k not in {
                    "additional_population", "encounter_types", "guaranteed_hostiles",
                }}}
        return {
            "function": result, "activities": activities, "placement_context": placement,
            **({"difficulty": preset} if preset else {}),
        }

    def monster_matches(self, ident, *, use, context, difficulty=None, activities=None, function=None,
                        specialized=False):
        return self.monster_exclusion(ident, use=use, context=context, difficulty=difficulty, activities=activities,
                                      function=function, specialized=specialized) is None

    def monster_exclusion(self, ident, *, use, context, difficulty=None, activities=None, function=None,
                          specialized=False):
        if ident not in self.public["monstergroup"]:
            return "unknown group"
        meta = self.metadata("monstergroup", ident)
        self.validate_monster(ident, meta)
        uses = meta["uses"]
        if (use not in uses or {"internal", "scripted"}.intersection(uses)
                or meta.get("placement") not in {"normal", "restricted"}):
            return f"unavailable for {use} placement"
        if context not in meta.get("contexts", ()):
            return f"setting {context} is outside the allowed contexts"
        functions = meta.get("location_functions")
        if (meta["placement"] == "restricted" or functions is not None) and function not in (functions or ()):
            return f"not authorized for function {function}"
        tags = meta.get("activities", ())
        if use == "location_population" and function is not None:
            defining = self.require("location_function", function)["definition"]["population_activities"]
            if tags and not set(defining).intersection(tags):
                return "group activities differ from the function's population activities"
        if activities is not None and (tags or specialized) and not set(activities).intersection(tags):
            return "group has no matching activity"
        if use in HOSTILE_USES:
            minimum = meta.get("minimum_difficulty")
            if not difficulty or not minimum:
                return "no comparable difficulty is specified"
            preset = self.difficulty(difficulty)["definition"]
            if "group" not in preset["encounter_types"] or preset["additional_population"][1] <= 0:
                return f"{difficulty} has no group encounter allowance"
            if self.difficulty(minimum)["definition"]["rank"] > preset["rank"]:
                return f"requires {minimum} difficulty or higher"
        return None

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
                if (kind in {*PHYSICAL, "item_group", "monstergroup"} and ident in self.public[kind]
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
        if kind == "item" and data.keys() == {"description"}:
            return
        if kind in ("furniture", "vehicle") and "activities" in data:
            raise ValueError("Furniture and vehicles use roles and contexts. Declare activities on the location function.")
        activities = data.get("activities", [])
        if not distinct_names(activities) or (kind == "item" and not activities):
            raise ValueError("Expected distinct activities, nonempty for items.")
        for activity in activities:
            self.activity(activity)
        if kind in PHYSICAL:
            unknown = data.keys() - {"description", "placement", "roles", "contexts", "activities"}
            if unknown:
                raise ValueError(f"Unknown tile design fields: {sorted(unknown)}.")
            roles = data["roles"]
            if not distinct_names(roles):
                raise ValueError("Expected a list of distinct physical roles.")
            for role in roles:
                self.role(role)
            placement = data["placement"]
            if placement not in PLACEMENTS:
                raise ValueError("Expected a known tile placement classification.")
            contexts = data.get("contexts")
            if not distinct_names(contexts) or (not contexts and placement != "internal"):
                raise ValueError("Expected distinct placement contexts or ['universal'].")
            if placement == "internal" and (roles or contexts or activities):
                raise ValueError("Internal tiles cannot have roles, contexts or activities.")
            if contexts != ["universal"]:
                for context in contexts:
                    self.context(context)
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
