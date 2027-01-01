"""Convert an inspected site and explicit waypoints into real movement and access checks."""

from collections import deque

DIRECTIONS = {(0, -1): "UP", (1, 0): "RIGHT", (0, 1): "DOWN", (-1, 0): "LEFT"}
CARDS = {"t_card_science": "id_science", "t_card_military": "id_military",
         "t_card_industrial": "id_industrial"}


def _path(tiles, start, goal, adjacent, opened):
    queue = deque([start])
    previous = {start: None}
    while queue:
        point = queue.popleft()
        x, y, z = point
        if point == goal and not adjacent or (
            adjacent and z == goal[2] and abs(x-goal[0]) + abs(y-goal[1]) == 1
        ):
            result = []
            while previous[point]:
                point, key, target = previous[point]
                result.append((key, target))
            return reversed(result)
        moves = [((x + dx, y + dy, z), key) for (dx, dy), key in DIRECTIONS.items()]
        for direction, dz, key in (("up", 1, "<"), ("down", -1, ">")):
            if direction in tiles[point].get("vertical", []):
                moves.append(((x, y, z + dz), key))
        for target, key in moves:
            tile = tiles.get(target)
            if not tile or target in previous:
                continue
            if target not in opened and tile.get("door") != "closed" and not tile["passable"]:
                continue
            previous[target] = point, key, target
            queue.append(target)
    raise ValueError(f"No traversable path from {start} to {goal}. Specify any required reader first.")


def plan_route(sample, route):
    """Only infer a path. The runner must observe every checkpoint including the return."""
    generation = sample["generation"]
    if generation["mode"] != "natural":
        raise ValueError("Gameplay needs a naturally placed site.")
    tiles = {tuple(t["position"]): t for floor in sample["floors"] for t in floor["tiles"]}
    anchors = {a["id"]: tuple(a["position"]) for a in sample.get("site_anchors", []) if a.get("position")}
    start = position = tuple(route["start"])
    if start not in tiles or not tiles[start]["passable"]:
        raise ValueError("Choose a passable arrival square in the site capture.")
    steps = [{"checkpoint": "arrival", "position": list(start)}]
    supplies, inventory, opened, unlocked = {}, {}, set(), set()
    for stop in [*route["via"], {"at": start}]:
        anchor = stop.get("anchor")
        if anchor and anchor not in anchors:
            raise ValueError(f"Unknown quest anchor {anchor}")
        goal = anchors[anchor] if anchor else tuple(stop["at"])
        adjacent = bool(anchor or stop.get("unlock") or stop.get("adjacent"))
        for key, target in _path(tiles, position, goal, adjacent, opened | unlocked):
            if target not in opened and (target in unlocked or tiles[target].get("door") == "closed"):
                steps.append({"key": key})
                opened.add(target)
            steps.append({"key": key})
            position = target
        checkpoint = {"checkpoint": anchor or str(goal), "position": list(position)}
        if anchor:
            checkpoint["tiles"] = [{"position": list(goal), "terrain": tiles[goal]["terrain"],
                                    "furniture": tiles[goal].get("furniture", "f_null")}]
        if door := stop.get("unlock"):
            card = CARDS.get(tiles[goal]["terrain"])
            if not card or tiles[tuple(door)].get("door") != "locked":
                raise ValueError("Select a supported card reader and a locked door.")
            steps.append({**checkpoint, "tiles": [{"position": door, "door": "locked"}]})
            supplies[card] = supplies.get(card, 0) + 1
            steps.extend([{"key": "e"}, {"key": DIRECTIONS[goal[0]-position[0], goal[1]-position[1]]},
                          {"key": "Y", "context": "YESNO"}])
            checkpoint["tiles"] = [{"position": door, "door": "closed"}]
            inventory[card] = inventory.get(card, 0) + 1
            checkpoint["inventory"] = {card: -inventory[card]}
            unlocked.add(tuple(door))
        steps.append(checkpoint)
    for step in steps:
        for card in step.get("inventory", {}):
            step["inventory"][card] += supplies[card]
    steps[0]["inventory"] = supplies
    steps[-1]["checkpoint"] = "return"
    return {"format_version": 1, "seed": generation["seed"], "start": list(start), "supplies": supplies,
            "protect": route.get("protect", False), "steps": steps,
            "site": {"location": generation["location"], "origin": generation["origin"], "segments": sample["segments"]},
            "settings": {key: generation["settings"][key] for key in ("CITY_SIZE", "CITY_SPACING")}}
