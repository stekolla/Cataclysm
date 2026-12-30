#!/usr/bin/env python3
"""Inspect raw Cataclysm: Fault Lines JSON definitions."""

import argparse
import json
import operator
import re
import sys
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

from cata_json import json_paths, read_entries
from data_query_location import LocationIndex
from location_design import (
    ASSETS as DESIGN_ASSETS, HOSTILE_USES, MONSTER_USES, PHYSICAL, PLACEMENTS, SELECTABLE_STOCK, STOCK_PLACEMENTS,
    TIERS, DesignIndex,
)
from mapgen_reuse import KINDS, ContractError, Index as ReuseIndex, describe_layout, report as reuse_report

ROOT = Path(__file__).resolve().parents[1]
MISSING = object()
IDENTITY_FIELDS = ("id", "ident", "abstract")
DIRECTIVES = ("extend", "delete", "relative", "proportional")
ORDERED = {">": operator.gt, ">=": operator.ge, "<": operator.lt, "<=": operator.le}
PROPERTY = r"[^\s.=!<>]+(?:\.[^\s.=!<>]+)*"
JSON_TYPES = {
    type(None): "null",
    bool: "boolean",
    int: "number",
    float: "number",
    str: "string",
    list: "array",
    dict: "object",
}


@dataclass
class Definition:
    source_path: Path
    source_index: int
    data: dict

    @property
    def type(self):
        return self.data.get("type")

    @property
    def identity(self):
        fields = ("id", "name") if self.type == "monstergroup" else IDENTITY_FIELDS
        for key in fields:
            value = self.data.get(key)
            if isinstance(value, (str, list)):
                return key, value
        return None, None

    @property
    def ids(self):
        _, value = self.identity
        if isinstance(value, list):
            return [entry for entry in value if isinstance(entry, str)]
        return [value] if value is not None else []

    @property
    def source(self):
        return {"file": source_file(self.source_path), "index": self.source_index}

    def result(self):
        return {"source": self.source, "definition": self.data}


def source_file(path):
    try:
        return path.relative_to(ROOT).as_posix()
    except ValueError:
        return path.as_posix()


def reject_constant(token):
    raise ValueError(f"{token} is not a JSON value")


def load(paths, *, validate=False):
    files = sorted({path.resolve() for path in json_paths(paths, include_special=True)})
    definitions = []
    failures = 0
    for path in files:
        try:
            entries = read_entries(path, parse_constant=reject_constant)
        except json.JSONDecodeError as error:
            diagnostic(
                f"{source_file(path)}:{error.lineno}:{error.colno}: {error.msg}"
            )
            failures += 1
            continue
        except (OSError, ValueError, RecursionError) as error:
            diagnostic(f"{source_file(path)}: {error}")
            failures += 1
            continue
        if not validate:
            definitions.extend(
                Definition(path, index, entry)
                for index, entry in enumerate(entries)
                if isinstance(entry, dict)
            )
    return definitions, len(files), failures


def diagnostic(message):
    print(message, file=sys.stderr)


def property_value(data, path):
    for part in path.split("."):
        if not isinstance(data, dict) or part not in data:
            return MISSING
        data = data[part]
    return data


def condition(text):
    unary = re.fullmatch(rf"({PROPERTY})\s+(exists|missing)", text)
    if unary:
        path, comparison = unary.groups()
        return path, comparison, None
    binary = re.fullmatch(
        rf"({PROPERTY})(?:\s*(>=|<=|!=|=|>|<)\s*|\s+(contains)\s+)(.+)", text
    )
    if not binary:
        raise argparse.ArgumentTypeError(f"invalid condition: {text!r}")
    path, symbol, word, raw = binary.groups()
    raw = raw.strip()
    try:
        value = json.loads(raw, parse_constant=reject_constant)
    except json.JSONDecodeError:
        if not raw or raw.startswith(('"', "=", "!", ">", "<")):
            raise argparse.ArgumentTypeError(f"invalid comparison value: {text!r}")
        value = raw
    except ValueError as error:
        raise argparse.ArgumentTypeError(str(error)) from error
    if isinstance(value, (dict, list)):
        raise argparse.ArgumentTypeError("comparison values must be JSON primitives")
    return path, symbol or word, value


def json_type(value):
    return JSON_TYPES[type(value)]


def equal(left, right):
    return json_type(left) == json_type(right) and left == right


def matches(data, test):
    path, comparison, expected = test
    value = property_value(data, path)
    if comparison == "exists":
        return value is not MISSING
    if comparison == "missing":
        return value is MISSING
    if value is MISSING:
        return False
    if comparison == "=":
        return equal(value, expected)
    if comparison == "!=":
        return not equal(value, expected)
    if comparison == "contains":
        if isinstance(value, list):
            return any(equal(member, expected) for member in value)
        return isinstance(value, str) and isinstance(expected, str) and expected in value
    kind = json_type(value)
    return (
        kind in {"number", "string"}
        and kind == json_type(expected)
        and ORDERED[comparison](value, expected)
    )


def selected(definitions, args):
    return [
        entry
        for entry in definitions
        if (args.type is None or entry.type == args.type)
        and (args.include_abstract or "abstract" not in entry.data)
        and (not args.id or any(identity in args.id for identity in entry.ids))
        and all(matches(entry.data, test) for test in args.where)
    ]


def display_name(value):
    if isinstance(value, dict):
        for key in ("str", "str_sp", "str_pl"):
            if isinstance(value.get(key), str):
                return value[key]
        variants = [
            f"{key}: {display_name(value[key])}"
            for key in ("male", "female")
            if key in value
        ]
        if variants:
            return " / ".join(variants)
    return compact(value)


def compact(value):
    if isinstance(value, str):
        return value.replace("\n", "\\n").replace("\r", "\\r").replace("\t", "\\t")
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"))


def table(rows, columns):
    cells = [
        [
            (display_name if column == "name" else compact)(row[column])
            for column in columns
        ]
        for row in rows
    ]
    lines = [[column.upper() for column in columns], *cells]
    widths = [max(map(len, column)) for column in zip(*lines)]
    for line in lines:
        print("  ".join(cell.ljust(width) for cell, width in zip(line, widths)).rstrip())


def emit(args, rows, columns=None, *, table_rows=None):
    if args.format == "table" and columns is not None:
        table(rows if table_rows is None else table_rows, columns)
    elif args.format == "jsonl":
        for row in rows:
            print(json.dumps(row, ensure_ascii=False))
    else:
        print(json.dumps(rows, ensure_ascii=False, indent=2))


def location(source):
    return f"{source['file']}[{source['index']}]"


def paginate(args, rows):
    shown = rows[args.offset : args.offset + args.limit if args.limit else None]
    if len(shown) < len(rows):
        diagnostic(f"Showing {len(shown)} of {len(rows)} matches.")
        diagnostic("Use --offset or --limit to retrieve additional results.")
    return shown


def project(entry, fields):
    if fields is None:
        return {"id": entry.identity[1], "name": entry.data.get("name")}
    return {
        field: None if (value := property_value(entry.data, field)) is MISSING else value
        for field in fields
    }


def listings(args, entries):
    rows = [
        {"source": entry.source, "definition": project(entry, args.fields)}
        for entry in paginate(args, entries)
    ]
    columns = [*(args.fields or ("id", "name")), "source location"]
    table_rows = [
        {**row["definition"], "source location": location(row["source"])}
        for row in rows
    ]
    emit(args, rows, columns, table_rows=table_rows)


def normalize_group_value(value):
    if isinstance(value, float) and value.is_integer():
        return int(value)
    if isinstance(value, list):
        return [normalize_group_value(member) for member in value]
    if isinstance(value, dict):
        return {key: normalize_group_value(member) for key, member in value.items()}
    return value


def types(args, entries):
    counts = Counter(entry.type for entry in entries if isinstance(entry.type, str))
    rows = [{"type": kind, "count": counts[kind]} for kind in sorted(counts)]
    emit(args, rows, ("type", "count"))


def counts(args, entries):
    if args.group_by is None:
        emit(args, [{"count": len(entries)}], ("count",))
        return
    groups = Counter()
    for entry in entries:
        value = property_value(entry.data, args.group_by)
        members = value if isinstance(value, list) else [value]
        groups.update(
            {
                None
                if member is MISSING
                else json.dumps(normalize_group_value(member), sort_keys=True)
                for member in members
            }
        )
    rows = [
        {
            "value": None if key is None else json.loads(key),
            "missing": key is None,
            "count": groups[key],
        }
        for key in sorted(groups, key=lambda key: (key is None, key))
    ]
    emit(args, rows, ("value", "missing", "count"))


def fields(args, entries):
    counts = Counter()
    value_types = defaultdict(set)
    for entry in entries:
        counts.update(entry.data.keys())
        for key, value in entry.data.items():
            value_types[key].add(json_type(value))
    rows = [
        {
            "field": key,
            "present": counts[key],
            "total": len(entries),
            "value_types": sorted(value_types[key]),
        }
        for key in sorted(counts)
    ]
    table_rows = [
        {
            "field": row["field"],
            "present": f"{row['present']}/{row['total']}",
            "value types": ", ".join(row["value_types"]),
        }
        for row in rows
    ]
    emit(args, rows, ("field", "present", "value types"), table_rows=table_rows)


def strings(value, path=""):
    if isinstance(value, dict):
        for key, child in value.items():
            if key.isidentifier():
                child_path = f"{path}.{key}" if path else key
            else:
                child_path = f"{path}[{json.dumps(key, ensure_ascii=False)}]"
            yield from strings(child, child_path)
    elif isinstance(value, list):
        for index, child in enumerate(value):
            yield from strings(child, f"{path}[{index}]")
    elif isinstance(value, str):
        yield path, value


def references(args, entries):
    sought = set(args.id)
    seen = set()
    rows = []
    for entry in entries:
        primary, identity = entry.identity
        contents = entry.data
        if primary and not args.include_primary:
            contents = {key: value for key, value in contents.items() if key != primary}
        for path, value in strings(contents):
            if value in sought:
                seen.add(value)
                rows.append(
                    {
                        "source": entry.source,
                        "type": entry.type,
                        "id": identity,
                        "path": path,
                        "value": value,
                    }
                )
    shown = paginate(args, rows)
    table_rows = [{**row, "source": location(row["source"])} for row in shown]
    emit(args, shown, ("source", "type", "id", "path", "value"), table_rows=table_rows)
    return missing_ids(args.id, seen, "reference")


def missing_ids(requested, seen, kind):
    missing = [identity for identity in requested if identity not in seen]
    for identity in missing:
        diagnostic(f"No {kind} found for {identity!r}.")
    return 3 if missing else 0


def report_duplicates(identity, matches):
    if len(matches) > 1:
        diagnostic(f"ID {identity!r} is not unique: {len(matches)} definitions.")


def retrieve(args, entries):
    seen = set()
    for identity in args.id:
        matching = [entry for entry in entries if identity in entry.ids]
        if matching:
            seen.add(identity)
            report_duplicates(identity, matching)
    rows = [entry.result() for entry in entries]
    table_rows = [{**row, "source": location(row["source"])} for row in rows]
    emit(args, rows, ("source", "definition"), table_rows=table_rows)
    return missing_ids(args.id, seen, "definition")


def trace(entry, by_id):
    chain = []
    visited = set()
    while True:
        location_key = (entry.source_path, entry.source_index)
        visited.add(location_key)
        chain.append(
            {
                "source": entry.source,
                "id": entry.identity[1],
                "abstract": "abstract" in entry.data,
                "copy-from": entry.data.get("copy-from"),
                "fields": sorted(entry.data),
                "directives": {
                    key: entry.data[key] for key in DIRECTIVES if key in entry.data
                },
            }
        )
        if "copy-from" not in entry.data:
            return {"chain": chain}
        parent = entry.data["copy-from"]
        if not isinstance(parent, str):
            return {"chain": chain, "issue": "invalid copy-from", "parent": parent}
        candidates = by_id.get(parent, [])
        if not candidates:
            return {"chain": chain, "issue": "missing parent", "parent": parent}
        if len(candidates) > 1:
            return {
                "chain": chain,
                "issue": "ambiguous parent",
                "parent": parent,
                "candidates": [candidate.source for candidate in candidates],
            }
        entry = candidates[0]
        if (entry.source_path, entry.source_index) in visited:
            return {
                "chain": chain,
                "issue": "inheritance cycle",
                "parent": parent,
                "candidates": [entry.source],
            }


def inheritance(args, entries):
    by_id = defaultdict(list)
    for entry in entries:
        for identity in dict.fromkeys(entry.ids):
            by_id[identity].append(entry)

    rows = []
    for identity in args.id:
        matching = by_id.get(identity, [])
        report_duplicates(identity, matching)
        for entry in matching:
            row = {"id": identity, **trace(entry, by_id)}
            rows.append(row)
            if "issue" in row:
                diagnostic(f"{identity!r}: {row['issue']} ({row['parent']!r}).")
    table_rows = [
        {
            "id": row["id"],
            "chain": " -> ".join(location(level["source"]) for level in row["chain"]),
            "raw declarations": row["chain"],
            "issue": row.get("issue"),
            "parent": row.get("parent"),
            "candidates": row.get("candidates"),
        }
        for row in rows
    ]
    emit(
        args, rows, ("id", "chain", "raw declarations", "issue", "parent", "candidates"),
        table_rows=table_rows,
    )
    return missing_ids(args.id, by_id, "definition")


def nonnegative(text):
    number = int(text)
    if number < 0:
        raise argparse.ArgumentTypeError("must be nonnegative")
    return number


def field_list(text):
    names = [part.strip() for part in text.split(",")]
    if not all(re.fullmatch(PROPERTY, name) for name in names):
        raise argparse.ArgumentTypeError("expected comma-separated property paths")
    return list(dict.fromkeys(names))


def locations(args, entries):
    index = LocationIndex(entries)
    roots = index.all_locations() if args.all else index.lookup(args.location_id)
    if args.format == "table":
        for root in roots:
            row = index.report(root)
            print(f"{row['id']} ({row['type']}): {row['registration']['status']}")
            for route in row["registration"]["paths"]:
                region = route.get("region")
                weight = (
                    f" (family {route['family']}, weight {route['weight']}, urban {route['urban_weight']})"
                    if "weight" in route else ""
                )
                print(
                    f"  placement: {route['kind']}: {route['field']}"
                    + (f" in {region}" if region else "") + weight
                )
            if not args.all:
                for node in row["definitions"]:
                    for item in node["declarations"]:
                        details = {key: value for key, value in item.items() if key != "source"}
                        print(
                            f"  {node['type']} {node['id']}  {location(item['source'])}"
                            + (f" {compact(details)}" if details else "")
                        )
                for edge in row["relationships"]:
                    origin, target = edge["from"], edge["to"]
                    details = {
                        key: value for key, value in edge.items()
                        if key not in ("from", "to", "kind", "field", "source")
                    }
                    source = f"  {location(edge['source'])}" if "source" in edge else ""
                    print(
                        f"  {origin['id']} --{edge['kind']} ({edge['field']})--> "
                        f"{target['type']} {target['id']}"
                        + (f" {compact(details)}" if details else "") + source
                    )
            for finding in row["findings"]:
                source = f"  {location(finding['source'])}" if "source" in finding else ""
                field = f" ({finding['field']})" if "field" in finding else ""
                print(f"  {finding['severity']}: {finding['message']}{field}{source}")
            yield row
    else:
        rows = (index.report(root) for root in roots)
        if args.format == "jsonl":
            for row in rows:
                emit(args, [row])
                yield row
        else:
            rows = list(rows)
            emit(args, rows)
            yield from rows


def location_query(args, entries):
    found = failed = False
    for row in locations(args, entries):
        found = True
        failed |= any(item["severity"] == "error" for item in row["findings"])
    if not found and not args.all:
        diagnostic(f"No location definition or registration for {args.location_id!r}.")
        return 3
    return int(args.location_command == "validate" and failed)


def nested_query(args, entries):
    try:
        index = ReuseIndex((f"{source_file(entry.source_path)}#{entry.source_index}", entry.data) for entry in entries)
        layouts = [
            layout for layout in index.catalog
            if (args.id is None or layout.id == args.id)
            and (args.activity is None or args.activity in layout.activities)
            and (args.kind is None or layout.kind == args.kind)
        ]
    except ContractError as error:
        diagnostic(str(error))
        return 1
    if args.id is not None and not layouts:
        diagnostic(f"No matching cataloged layout for {args.id}")
        return 1
    rows = []
    for layout in layouts:
        row = describe_layout(layout)
        if layout.placement is not None:
            row.update(reuse_report(layout.placement, index))
        rows.append(row)
    columns = ("id", "kind", "status", "authored_footprints", "reason", "sources")
    emit(args, rows, columns, table_rows=[{key: row.get(key) for key in columns} for row in rows])
    return int(args.check and any(row["status"] not in {"verified", "reference_only"} for row in rows))


def design_query(args, entries):
    index = DesignIndex()
    for entry in entries:
        index.add(entry.source, entry.data)
    try:
        if args.design_command == "validate":
            findings = index.findings()
            emit(args, findings)
            return int(bool(findings))
        if args.design_command == "resolve":
            rows = [index.resolve(args.function, args.difficulty, include_encounters=not args.location_only)]
        elif args.design_command == "functions":
            rows = [index.resolve(ident)["function"] for ident in sorted(index.public["location_function"])]
        elif args.design_command == "activities":
            rows = [index.activity(ident) for ident in sorted(index.public["location_activity"])]
        elif args.design_command == "roles":
            rows = [index.role(ident) for ident in sorted(index.public["location_role"])]
        elif args.design_command == "difficulties":
            rows = [index.difficulty(ident) for ident in sorted(index.public["location_difficulty"])]
        else:
            if args.activity:
                activity = index.activity(args.activity)["definition"]
            placement_filter = None
            if args.design_command == "assets":
                for role in (args.role, args.storage_role, args.terrain_role):
                    if role:
                        index.role(role)
                placement_filter = args.placement
                stock_filter = args.storage_role or args.terrain_role or (
                    set(placement_filter or ()) - set(PLACEMENTS)
                )
                kind = args.kind or ("item_group" if stock_filter else "furniture" if placement_filter else None)
                if stock_filter and kind != "item_group":
                    raise ValueError("--storage-role, --terrain-role and stock-only placements require item groups.")
                if placement_filter and (kind not in (*PHYSICAL, "item_group") or not set(placement_filter) <=
                                         set(STOCK_PLACEMENTS if kind == "item_group" else PLACEMENTS)):
                    raise ValueError(f"Invalid placement filter for {kind!r}.")
                kinds = (kind,) if kind else DESIGN_ASSETS
                if args.context:
                    index.context(args.context)
                    if kind and kind not in PHYSICAL:
                        raise ValueError("--context requires furniture, vehicle or terrain.")
                    kinds = (kind,) if kind else PHYSICAL
            elif args.design_command == "stock":
                placement_filter = args.placement
                if (args.furniture is None) == (args.terrain is None):
                    raise ValueError("Supply either a furniture ID or --terrain ID.")
                target_kind, target = ("terrain", args.terrain) if args.terrain else ("furniture", args.furniture)
                if target not in index.public[target_kind]:
                    raise ValueError(f"Unknown {target_kind} {target!r}.")
                if args.role:
                    index.role(args.role)
                if args.function:
                    extra_stock = index.function_stock_requirements(args.function).get(args.activity, [])
                    activity = {**activity, "required_stock_roles": [*activity["required_stock_roles"], *extra_stock]}
                kinds = ("item_group",)
            else:
                context = args.context
                if args.function:
                    function = index.resolve(args.function)["function"]["definition"]
                    if context is not None and context != function["placement_context"]:
                        raise ValueError(f"Context {context!r} conflicts with location function {args.function!r}.")
                    context = function["placement_context"]
                if context is None:
                    raise ValueError("Supply --context or --function for monster discovery.")
                index.context(context)
                if args.use in HOSTILE_USES and args.difficulty is None:
                    raise ValueError(f"--difficulty is required for {args.use} discovery.")
                if args.difficulty is not None:
                    index.difficulty(args.difficulty)
                kinds = ("monstergroup",)
            matches = []
            desired_stock = set()
            if args.activity and args.design_command != "monsters":
                desired_stock.update(activity["suitable_stock_roles"])
                desired_stock.update(role for rule in activity["required_stock_roles"] for role in rule["any_of"])
            for kind in kinds:
                if args.design_command == "assets" and args.context:
                    candidates = index.context_tiles(kind, args.context)
                else:
                    candidates = ((ident, index.metadata(kind, ident)) for ident in sorted(index.public[kind]))
                for ident, meta in candidates:
                    if args.search and not index.matches_name(kind, ident, args.search):
                        continue
                    priority = 0
                    if args.design_command == "stock":
                        verified = index.stock_matches(
                            ident, role=args.role, placements=placement_filter or ("normal",), tier=args.tier
                        ) and index.compatible(
                            target, ident, [args.activity], kind=target_kind, function=args.function,
                            allow_restricted="restricted" in (placement_filter or ()),
                        )
                    elif args.design_command == "monsters":
                        verified = index.monster_matches(
                            ident, use=args.use, context=context, difficulty=args.difficulty, function=args.function,
                            activities=[args.activity] if args.activity else None, specialized=bool(args.activity),
                        )
                        if args.use == "location_population" and not meta.get("activities"):
                            priority = 1 if ident in {"GROUP_VANILLA", "GROUP_VANILLA_NO_DOG_CHILD"} else 2
                    elif kind == "item_group":
                        verified = index.stock_matches(
                            ident, activity=args.activity, role=args.role, storage_role=args.storage_role,
                            terrain_role=args.terrain_role, placements=placement_filter or ("normal",), tier=args.tier,
                        )
                    else:
                        verified = index.suitable(kind, ident, activity=args.activity, role=args.role,
                                                  placements=placement_filter or ("normal",))
                        verified = verified and (not args.tier or args.tier == meta.get("reward_tier"))
                    if kind == "item_group" and desired_stock:
                        priority = int(not desired_stock.intersection(meta.get("roles", ())))
                    if verified or (kind != "monstergroup" and args.include_unclassified
                                    and not index.classified(meta) and not placement_filter):
                        matches.append((not verified, priority, kind, ident))
            rows = [
                {"status": "unclassified" if unclassified else "verified", **index.describe(kind, ident)}
                for unclassified, _, kind, ident in sorted(matches)[args.offset:args.offset + args.limit]
            ]
    except (KeyError, ValueError) as error:
        diagnostic(str(error))
        return 1
    emit(args, rows)


def parser():
    root = argparse.ArgumentParser(
        description=__doc__,
        epilog="Example: python3 scripts/data_query.py fields --type profession",
    )
    commands = root.add_subparsers(dest="command", required=True)
    for name, help_text, handler in (
        ("types", "count definitions by JSON type", types),
        ("list", "list definition IDs and names", listings),
        ("get", "retrieve complete raw definitions", retrieve),
        ("find", "filter raw definitions by property", listings),
        ("count", "count definitions or group by property", counts),
        ("fields", "show field frequency and JSON value types", fields),
        ("refs", "find exact JSON string references", references),
        ("inheritance", "trace raw copy-from declarations", inheritance),
        ("validate", "check JSON syntax", None),
    ):
        command = commands.add_parser(name, help=help_text, description=help_text)
        command.set_defaults(
            handler=handler, type=None, id=[], where=[], include_abstract=True
        )
        command.add_argument(
            "--path",
            action="append",
            type=Path,
            help="search this file or directory (repeatable)",
        )
        command.add_argument(
            "--format",
            choices=("table", "json", "jsonl"),
            default="json" if name in {"get", "inheritance"} else "table",
        )
        if name not in {"types", "validate"}:
            command.add_argument(
                "--type",
                required=name not in {"refs", "get", "count"},
                help="definition type",
            )
        if name in {"list", "find", "get", "count", "refs", "inheritance"}:
            command.add_argument(
                "--id", action="append", required=name in {"get", "refs", "inheritance"}
            )
        if name in {"list", "find", "count", "fields"}:
            command.add_argument("--include-abstract", action="store_true", default=False)
        if name in {"find", "count"}:
            command.add_argument(
                "--where",
                action="append",
                type=condition,
                required=name == "find",
                help="repeatable condition, e.g. 'points<0' or 'name.str exists'",
            )
        if name in {"list", "find"}:
            command.add_argument(
                "--fields", type=field_list, help="comma-separated property paths"
            )
        if name in {"list", "find", "refs"}:
            command.add_argument(
                "--limit", type=nonnegative, default=100, help="0 shows all results"
            )
            command.add_argument("--offset", type=nonnegative, default=0)
        if name == "count":
            command.add_argument("--group-by", help="group by this property path")
        if name == "refs":
            command.add_argument("--include-primary", action="store_true")
    location_parser = commands.add_parser("location", help="inspect static location registration")
    location_commands = location_parser.add_subparsers(dest="location_command", required=True)
    for name in ("trace", "validate"):
        command = location_commands.add_parser(name)
        command.set_defaults(handler=location_query, all=False)
        if name == "validate":
            target = command.add_mutually_exclusive_group(required=True)
            target.add_argument("location_id", nargs="?")
            target.add_argument("--all", action="store_true", help="audit all location candidates")
        else:
            command.add_argument("location_id")
        command.add_argument("--path", action="append", type=Path,
                             help="search this file or directory (repeatable)")
        output = command.add_mutually_exclusive_group()
        output.add_argument("--format", choices=("table", "json", "jsonl"), default="table")
        output.add_argument("--json", action="store_const", const="json", dest="format")
    nested = commands.add_parser("nested", help="inspect and validate nested mapgen reuse contracts")
    nested.set_defaults(handler=nested_query)
    nested.add_argument("--id")
    nested.add_argument("--kind", choices=sorted(KINDS))
    nested.add_argument("--activity")
    nested.add_argument("--path", action="append", type=Path)
    nested.add_argument("--format", choices=("table", "json", "jsonl"), default="table")
    nested.add_argument("--check", action="store_true", help="fail for invalid catalog entries or placement contracts")
    design = commands.add_parser("design", help="discover location design contracts and suitable native assets")
    queries = design.add_subparsers(dest="design_command", required=True)
    for name in ("functions", "activities", "roles", "difficulties", "resolve", "assets", "stock", "monsters", "validate"):
        query = queries.add_parser(name)
        query.set_defaults(handler=design_query, activity=None)
        query.add_argument("--path", action="append", type=Path)
        query.add_argument("--format", choices=("json", "jsonl"), default="json")
        if name == "resolve":
            query.add_argument("function")
            query.add_argument("--difficulty")
            query.add_argument("--location-only", action="store_true", help="resolve without encounter requirements")
        if name in {"assets", "stock", "monsters"}:
            query.add_argument("--search", help="filter by asset ID, name, design description or tile term substring")
            query.add_argument("--include-unclassified", action="store_true")
            query.add_argument("--limit", type=nonnegative, default=25)
            query.add_argument("--offset", type=nonnegative, default=0)
        if name == "assets":
            query.add_argument("--kind", choices=DESIGN_ASSETS)
            query.add_argument("--context", help="tile placement context, including universal tiles and excluding aliases")
            query.add_argument("--activity")
            query.add_argument("--role")
            query.add_argument("--storage-role", help="compatible furniture role for item groups")
            query.add_argument("--terrain-role", help="compatible terrain role for item groups")
            query.add_argument("--placement", action="append", choices=tuple(dict.fromkeys((*PLACEMENTS, *STOCK_PLACEMENTS))),
                               help="terrain, furniture, vehicle or item group placement to include (repeatable; default: normal)")
            query.add_argument("--tier", choices=TIERS)
        elif name == "stock":
            query.add_argument("furniture", nargs="?")
            query.add_argument("--terrain", help="compatible native terrain ID instead of furniture")
            query.add_argument("--activity", required=True)
            query.add_argument("--role", help="filter by item group stock role")
            query.add_argument("--function", help="location function for stock with function restrictions")
            query.add_argument("--placement", action="append", choices=SELECTABLE_STOCK,
                               help="stock placement to include (repeatable; default: normal)")
            query.add_argument("--tier", choices=TIERS)
        elif name == "monsters":
            query.add_argument("--use", choices=MONSTER_USES, default="encounter")
            query.add_argument("--context")
            query.add_argument("--activity")
            query.add_argument("--function", help="derive context and allow groups explicitly associated with this function")
            query.add_argument("--difficulty", help="required for encounters and default location populations")
    return root


def main(argv=None):
    args = parser().parse_args(argv)
    validate = args.command == "validate"
    try:
        entries, total, failures = load(args.path or [ROOT / "data/json"], validate=validate)
    except (OSError, ValueError, RuntimeError) as error:
        diagnostic(str(error))
        return 1
    if validate:
        emit(args, [{"files": total, "failed": failures}], ("files", "failed"))
    if failures:
        return 1
    if not validate:
        # Reference IDs are match values, and inheritance needs every candidate parent.
        if args.command == "refs":
            entries = [
                entry for entry in entries if args.type is None or entry.type == args.type
            ]
        elif args.command == "inheritance":
            entries = [entry for entry in entries if entry.type == args.type]
        elif args.command not in {"location", "nested", "design"}:
            entries = selected(entries, args)
        return args.handler(args, entries) or 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
