"""Make surgical edits to JSON using the standard decoder for token boundaries."""

import json
from collections import defaultdict


class JsonSource:
    def __init__(self, text):
        self.text = text
        self.decoder = json.JSONDecoder()
        self.root = self.whitespace(0)
        self.changes = []
        self.additions = defaultdict(dict)
        self.scans = {}

    def whitespace(self, pos):
        while pos < len(self.text) and self.text[pos] in " \t\r\n":
            pos += 1
        return pos

    def members(self, pos):
        if pos in self.scans:
            return self.scans[pos]
        opening = self.text[pos]
        if opening not in "{[":
            raise ValueError("Expected a JSON container.")
        closing = "}" if opening == "{" else "]"
        cursor = self.whitespace(pos + 1)
        values = {}
        while self.text[cursor] != closing:
            start = cursor
            if opening == "{":
                key, cursor = self.decoder.raw_decode(self.text, cursor)
                cursor = self.whitespace(self.whitespace(cursor) + 1)
            else:
                key = len(values)
            _, end = self.decoder.raw_decode(self.text, cursor)
            values[key] = (cursor, end, start)
            cursor = self.whitespace(end)
            if self.text[cursor] != closing:
                cursor = self.whitespace(cursor + 1)
        self.scans[pos] = values, cursor
        return self.scans[pos]

    def start(self, path):
        pos = self.root
        for key in path:
            pos = self.members(pos)[0][key][0]
        return pos

    def replace(self, path, value):
        start, end, _ = self.members(self.start(path[:-1]))[0][path[-1]]
        self.changes.append((start, end, self.encode(value, self.indent(start))))

    def add(self, path, values):
        self.additions[path].update(values)

    def indent(self, pos):
        start = self.text.rfind("\n", 0, pos) + 1
        line = self.text[start:pos]
        return line[: len(line) - len(line.lstrip(" \t"))]

    @property
    def eol(self):
        return "\r\n" if "\r\n" in self.text else "\n"

    def encode(self, value, indent, multiline=False):
        if isinstance(value, list) and (
            (multiline and len(value) > 1)
            or any(isinstance(item, str) and len(item) > 20 for item in value)
        ):
            eol = self.eol
            inner = indent + "  "
            return "[" + eol + ("," + eol).join(inner + self.encode(item, inner) for item in value) + eol + indent + "]"
        if isinstance(value, list):
            return "[ " + ", ".join(self.encode(item, indent) for item in value) + " ]" if value else "[]"
        if isinstance(value, dict):
            if multiline and value:
                inner = indent + "  "
                fields = [
                    f"{inner}{self.encode(k, inner)}: {self.encode(v, inner, k in {'object', 'rows'})}"
                    for k, v in value.items()
                ]
                return "{" + self.eol + ("," + self.eol).join(fields) + self.eol + indent + "}"
            return "{ " + ", ".join(f"{self.encode(k, indent)}: {self.encode(v, indent)}" for k, v in value.items()) + " }" if value else "{}"
        return json.dumps(value, ensure_ascii=False, allow_nan=False)

    def finish(self):
        for path, additions in self.additions.items():
            start = self.start(path)
            fields, close = self.members(start)
            if fields.keys() & additions.keys():
                raise ValueError("Cannot insert existing JSON keys.")
            last = max((end for _, end, _ in fields.values()), default=start + 1)
            if "\n" in self.text[start:close] or not path:
                indent = self.indent(next(iter(fields.values()))[2]) if fields else self.indent(close) + "  "
                # If a field spans lines but the entire object starts on the same line as its
                # first field, use the closing delimiter's indentation.
                if fields and "\n" not in self.text[start:next(iter(fields.values()))[2]]:
                    indent = self.indent(close) + "  "
                gap = self.eol + indent
            else:
                indent, gap = self.indent(start), " "
            items = [self.encode(value, indent, multiline=not path) if self.text[start] == "[" else
                     f"{self.encode(key, indent)}: {self.encode(value, indent, multiline=key == 'rows')}"
                     for key, value in additions.items()]
            insert = ("," if fields else "") + gap + ("," + gap).join(items)
            if last == close:
                insert += self.eol + self.indent(close) if "\n" in gap else " "
            self.changes.append((last, last, insert))
        text = self.text
        for start, end, replacement in sorted(self.changes, reverse=True):
            text = text[:start] + replacement + text[end:]
        json.loads(text)
        return text
