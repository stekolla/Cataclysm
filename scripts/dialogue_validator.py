#!/usr/bin/env python3

import argparse
import json
from pathlib import Path

# These topics are reserved for possible future use.
OBSOLETE_TOPICS = {
    "TALK_DENY_GUARD", "TALK_FRIEND_UNCOMFORTABLE", "TALK_USE_ITEM", "TALK_GIVE_ITEM"
}

# Defined or referenced in src/npctalk.cpp.
BUILT_IN_TOPICS = {
    "TALK_NONE", "TALK_DONE", "TALK_TRAIN", "TALK_HOW_MUCH_FURTHER", "TALK_SEDATED"
}
ENGINE_REFERENCES = {
    "TALK_WAKE_UP", "TALK_RADIO", "TALK_MISSION_DESCRIBE_URGENT",
    "TALK_MISSION_DESCRIBE", "TALK_SHELTER", "TALK_SIZE_UP", "TALK_LOOK_AT",
    "TALK_OPINION", "TALK_SHOUT", "TALK_STRANGER_AGGRESSIVE", "TALK_LEADER",
    "TALK_TRAIN_START", "TALK_STOLE_ITEM", "TALK_SEDATED"
}
START_TOPICS = {
    "TALK_RADIO", "TALK_LEADER", "TALK_FRIEND", "TALK_STOLE_ITEM",
    "TALK_MISSION_DESCRIBE_URGENT", "TALK_SEDATED", "TALK_WAKE_UP",
    "TALK_MUG", "TALK_STRANGER_AGGRESSIVE", "TALK_STRANGER_SCARED",
    "TALK_STRANGER_WARY", "TALK_STRANGER_FRIENDLY", "TALK_STRANGER_NEUTRAL",
    "TALK_SHELTER", "TALK_CAMP_OVERSEER"
}
OVERLAYS = {"TALK_SIZE_UP", "TALK_LOOK_AT", "TALK_OPINION", "TALK_SHOUT"}
# Still loadable as npc_chatbin.first_topic by savegame_legacy.cpp.
LEGACY_START_TOPICS = {"TALK_EVAC_MERCHANT_NEW"}


def read_dialogue(directories):
    files = {path for directory in directories for path in Path(directory).rglob("*.json")}
    for path in sorted(files):
        if path == Path("data/json/npcs/TALK_TEST.json"):
            continue
        with path.open(encoding="utf-8") as source:
            for entry in json.load(source):
                yield path, entry


def is_dynamic_line(value):
    if isinstance(value, str):
        return True
    if isinstance(value, list):
        return all(is_dynamic_line(line) for line in value)
    if isinstance(value, dict):
        # The game loader checks which conditions and special line forms are supported.
        return bool(value) and all(
            is_dynamic_line(value[field]) for field in ("yes", "no") if field in value
        ) and ("and" not in value or (
            isinstance(value["and"], list) and is_dynamic_line(value["and"])
        ))
    return False


class DialogueGraph:
    def __init__(self):
        self.defined = set(BUILT_IN_TOPICS)
        self.referenced = set(ENGINE_REFERENCES)
        self.roots = set(START_TOPICS)
        self.edges = {"TALK_TRAIN": {"TALK_TRAIN_START"}}
        self.malformed = False

    def error(self, path, topic_ids, message):
        self.malformed = True
        print(f"{path}: {', '.join(topic_ids)}: {message}")

    def add_topic(self, path, topic):
        ids = topic.get("id")
        if isinstance(ids, str):
            ids = [ids]
        if not isinstance(ids, list) or not ids or any(not isinstance(i, str) or not i for i in ids):
            self.error(path, ["talk_topic"], "expected a topic ID or an array of topic IDs")
            return
        ids = [i for i in ids if i not in OBSOLETE_TOPICS]
        self.defined.update(ids)
        for topic_id in ids:
            self.edges.setdefault(topic_id, set())
        if "allow_back" in topic and not isinstance(topic["allow_back"], bool):
            self.error(path, ids, "allow_back must be a boolean")
        self.add_responses(path, ids, topic.get("responses", []), repeat=False)
        repeats = topic.get("repeat_responses", [])
        if isinstance(repeats, dict):
            repeats = [repeats]
        if not isinstance(repeats, list):
            self.error(path, ids, "repeat_responses must be an object or an array")
            return
        self.add_responses(
            path, ids, [repeat.get("response") if isinstance(repeat, dict) else None
                        for repeat in repeats], repeat=True
        )

    def add_responses(self, path, ids, responses, repeat):
        if not isinstance(responses, list):
            self.error(path, ids, "responses must be an array")
            return
        for response in responses:
            if not isinstance(response, dict) or not {"text", "truefalsetext"} & response.keys():
                self.error(path, ids, "a response must be an object with text or truefalsetext")
                continue
            if "reply" in response:
                incompatible = sorted({"topic", "success", "failure", "trial"} & response.keys())
                if incompatible:
                    self.error(path, ids, f"reply cannot be combined with {', '.join(incompatible)}")
                if repeat:
                    self.error(path, ids, "reply is not supported in repeat responses")
                if not is_dynamic_line(response["reply"]):
                    self.error(path, ids, "reply must be a dynamic line (string, array or object)")
                continue
            if "trial" in response:
                trial = response["trial"]
                if not isinstance(trial, dict):
                    self.error(path, ids, "trial must be an object")
                elif trial.get("type", "NONE") != "NONE" and "failure" not in response:
                    self.error(path, ids, "a response with a trial requires a failure branch")
            if "topic" in response and "success" not in response:
                self.add_destination(path, ids, response["topic"])
            for branch in ("success", "failure"):
                if branch not in response:
                    continue
                outcome = response[branch]
                if not isinstance(outcome, dict):
                    self.error(path, ids, f"{branch} must be an object")
                elif "topic" in outcome:
                    self.add_destination(path, ids, outcome["topic"])
            if not {"topic", "success", "failure", "effect"} & response.keys():
                self.error(path, ids, "a response requires a topic, branch, effect or reply")

    def add_destination(self, path, ids, destination):
        if isinstance(destination, dict):
            inline_id = destination.get("id")
            if not isinstance(inline_id, str) or not inline_id:
                self.error(path, ids, "an inline topic needs a string ID")
                return
            self.add_topic(path, destination)
            destination = inline_id
        if not isinstance(destination, str) or not destination:
            self.error(path, ids, "a response topic must be an ID or an inline topic")
            return
        self.referenced.add(destination)
        if destination not in {"TALK_NONE", "TALK_DONE"}:
            for parent in ids:
                self.edges[parent].add(destination)

    def report_links(self):
        self.roots.update(LEGACY_START_TOPICS & self.defined)
        self.referenced.update(self.roots & self.defined)
        for topic in sorted(self.referenced - self.defined):
            source = "an NPC chat" if topic in self.roots else "a response"
            print(f"talk topic {topic} referenced in {source} but not defined")
        for topic in sorted(self.defined - self.referenced):
            print(f"talk topic {topic} defined but not referenced in a response")
        for topic in sorted(self.referenced & OBSOLETE_TOPICS):
            print(f"talk topic {topic} referenced despite being listed as obsolete.")

        # Engine Leave makes an outgoing edge to TALK_DONE unnecessary. Reachability still
        # matters: every authored choice must connect to a starting topic.
        pending = list(self.roots)
        reachable = set()
        while pending:
            topic = pending.pop()
            if topic not in reachable and topic in self.defined:
                reachable.add(topic)
                pending.extend(self.edges.get(topic, ()))
        for topic in sorted(self.edges.keys() - reachable - OVERLAYS - {"TALK_DONE"}):
            print(f"no path from a start topic to {topic}")


def main():
    parser = argparse.ArgumentParser(
        description="Check dialogue response definitions, topic links and reachability from NPC chats."
    )
    parser.add_argument("dialogue_json", nargs="+", help="JSON directories to scan recursively")
    args = parser.parse_args()
    graph = DialogueGraph()
    for path, entry in read_dialogue(args.dialogue_json):
        if not isinstance(entry, dict):
            continue
        if entry.get("type") == "npc" and isinstance(entry.get("chat"), str):
            graph.roots.add(entry["chat"])
            graph.referenced.add(entry["chat"])
        elif entry.get("type") == "talk_topic":
            graph.add_topic(path, entry)
    graph.report_links()
    # Link diagnostics have historically been informational. Malformed responses fail validation.
    return int(graph.malformed)


if __name__ == "__main__":
    raise SystemExit(main())
