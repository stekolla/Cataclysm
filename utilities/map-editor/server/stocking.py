"""Deterministic stock suggestions for registered construction plans."""

from collections import defaultdict
from dataclasses import dataclass

from .construction import Construction, placement_cells
from .design import SpatialError, nearby
from .design_evidence import Choices
from .population import (
    MAX_ITEMS, MAX_STOCK, ConstructionPopulation, ExactItem, GroupStock, Stock, TerrainStock,
    exact_item_tile, stock_coverage,
)


@dataclass
class Target:
    space: str
    asset: str
    furnishing: str | None
    activities: tuple
    groups: list
    defaults: list
    rewards: list
    display: bool

    def declaration(self, point, group):
        if self.furnishing:
            return Stock(furnishing=self.furnishing, asset=self.asset, at=point[:2], item_group=group)
        return TerrainStock(space=self.space, at=point[:2], item_group=group)


def release(plan, rooms, allowed):
    """Detach automatic rolls before validating changed furniture. Preserve manual edits."""
    spaces = {a.name: a.space for a in plan.arrangements}
    levels = {s.name: z for z, level in plan.levels() for s in level.spaces}
    retained = []
    for spec in plan.stocking.automatic:
        furniture = isinstance(spec, Stock)
        rows = plan.population.stock if furniture else plan.population.terrain_stock
        if spec not in rows or not spec.at or spec.primary_reward:
            continue
        space = spaces.get(spec.furnishing) if furniture else spec.space
        if ((rooms is not None and space is not None and space not in rooms)
                or (allowed is not None and (*spec.at, levels.get(space)) not in allowed)):
            retained.append(spec)
        else:
            rows.remove(spec)
    plan.stocking.automatic = retained


def candidates(site, choices):
    rooms = {s.name: s for _, level in site.plan.levels() for s in level.spaces}
    targets = {}
    for (space, kind, asset, furnishing), (cells, groups) in choices.stock_candidates(site).items():
        spec = rooms[space]
        activities = (*spec.activities, *spec.supports)
        roles = choices.index.metadata(kind, asset).get("roles", ())
        defaults = []
        if furnishing:
            for activity in activities:
                definition = choices.index.activity(activity)["definition"]
                for role, ids in definition.get("stocking", {}).items():
                    if role in roles:
                        defaults.extend(g for g in ids if g in groups and g not in defaults)
        rewards = sorted((g for g in groups if choices.primary(g, activities)),
                         key=lambda g: defaults.index(g) if g in defaults else len(defaults))
        rewards.extend(g for g in choices.restricted if choices.primary(g, activities)
                       and choices.index.compatible(asset, g, activities, kind=kind,
                                                    function=site.plan.location_function, allow_restricted=True))
        display = any("merchandise" in choices.groups[g]["roles"] for g in defaults)
        if not groups and not rewards:
            continue
        target = Target(space, asset, furnishing, activities, groups, defaults, rewards, display)
        targets.update(dict.fromkeys(sorted(cells), target))
    return targets


def exact_rewards(site, choices, allowed):
    # Exact rewards must match a performed activity. Supporting rooms only qualify for groups.
    by_activity = defaultdict(list)
    for ident in sorted(choices.index.public["item"]):
        meta = choices.index.metadata("item", ident)
        if meta.get("reward_tier") == choices.difficulty["primary_reward_tier"]:
            for activity in choices.reward_sources.intersection(meta.get("activities", ())):
                by_activity[activity].append(ident)
    nested = set().union(*(site.installations[s.model_dump_json()] for s in site.plan.nested))
    options = {}
    for _, level in site.plan.levels():
        for room in level.spaces:
            item = next((by_activity[a][0] for a in room.activities if by_activity[a]), None)
            if item:
                for point in sorted((site.sketch.regions[room.name] & allowed) - nested - site.equipment_cells):
                    if point not in site.furnishings.native and exact_item_tile(site.sketch, point):
                        options[point] = item
    return options


def remaining_slots(site):
    return {True: MAX_STOCK - len(site.plan.population.stock),
            False: MAX_STOCK - len(site.plan.population.terrain_stock)}


def allocate(site, choices, targets, fixed_reward, exact, limit=3000):
    """Try scarce targets first. Re-score the whole assignment to allow shared or reassigned rolls."""
    requests = site.stock_requests
    options = [[] for _ in requests]
    placements = {}
    for point, target in targets.items():
        for group in target.groups:
            meta = choices.groups[group]
            acts = set(target.activities).intersection(meta["activities"])
            for i, (act, space, rule) in enumerate(requests):
                if (space is None or space == target.space) and act in acts and set(rule["any_of"]) & set(meta["roles"]):
                    rank = target.defaults.index(group) if group in target.defaults else float("inf")
                    options[i].append((rank, point, group))
                    placements[point, group] = dict(space=target.space, at=point, activities=acts,
                                                    roles=meta["roles"], repeat=1, item_group=group)
    for entries in options:
        entries.sort()
    order = sorted(range(len(requests)), key=lambda i: (len({p for _, p, _ in options[i]}), i))
    capacity = remaining_slots(site)
    reward_cells = {p for p, t in targets.items() if t.rewards and capacity[bool(t.furnishing)]}
    # No search can help an out-of-scope request with no existing source.
    attainable = {i for i, entries in enumerate(options)
                  if entries or stock_coverage([requests[i]], site.stock_placements)}
    chosen, best, visited = {}, {}, set()
    score = (-1, False)
    exhausted = False

    def search(previous=-1):
        nonlocal best, score, exhausted
        key = frozenset(chosen.items())
        if key in visited:
            return False
        if len(visited) >= budget or len(chosen) >= 512:
            exhausted = True
            return False
        visited.add(key)
        covered = stock_coverage(requests, [*site.stock_placements, *(placements[k] for k in key)])
        if len(covered) <= previous:
            return False
        reward = bool(fixed_reward or exact.keys() - chosen.keys()
                      or any(g in targets[p].rewards for p, g in key)
                      or any(capacity[bool(targets[p].furnishing)] for p in reward_cells - chosen.keys()))
        if (len(covered), reward) > score:
            score = len(covered), reward
            best = chosen.copy()
        if len(covered) == len(attainable):
            return reward or not (reward_cells or exact)
        # A flexible authored roll can move to a missing role if we cover its current role.
        tried = set()
        for i in sorted(order, key=covered.__contains__):
            for rank, point, group in options[i]:
                if preferred and rank == float("inf"):
                    break
                target = targets[point]
                kind = bool(target.furnishing)
                if point in chosen or not capacity[kind]:
                    continue
                # Equivalent free cells have identical coverage and reward potential.
                option = (target.space, target.asset, kind, point in exact, group)
                if option in tried:
                    continue
                tried.add(option)
                capacity[kind] -= 1
                chosen[point] = group
                if search(len(covered)):
                    return True
                del chosen[point]
                capacity[kind] += 1
                if exhausted:
                    return False
        return False

    # A locally preferred choice can force a later fallback. Try an all-default
    # assignment first, keeping most of the budget for the unrestricted search.
    for preferred in (True, False):
        budget = limit // 4 if preferred else limit
        if preferred and any(not any(rank < float("inf") for rank, _, _ in options[i])
                             and not stock_coverage([requests[i]], site.stock_placements) for i in attainable):
            continue
        exhausted = False
        if search():
            break
        limit -= len(visited)
        visited.clear()
    conflicts = []
    assigned = stock_coverage(requests, [*site.stock_placements, *(placements[k] for k in best.items())])
    for i, (act, space, rule) in enumerate(requests):
        if i in assigned:
            continue
        defined = any(act in meta["activities"] and set(rule["any_of"]).intersection(meta["roles"])
                      for g, meta in choices.groups.items()
                      if choices.index.stock_eligible(g, [act], function=site.plan.location_function))
        explicit = any(act in meta["activities"] and set(rule["any_of"]).intersection(meta["roles"])
                       for meta in choices.restricted.values())
        reason = ("requires explicit restricted stock" if not defined and explicit else
                  "missing definition" if not defined else "search exhausted" if exhausted and i in attainable
                  else "competing targets" if options[i] else "no available target")
        conflicts.append(f"{space or 'location'} / {act} / {' or '.join(rule['any_of'])}: {reason}")
    if exhausted and not conflicts:
        conflicts.append("Reward search exhausted")
    return best, conflicts


def fill(targets, selected, reserved, placements, claims):
    used = defaultdict(set)
    for placement in placements:
        used[placement["space"]].add(placement["item_group"])
    for point, group in selected.items():
        used[targets[point].space].add(group)
    runs = defaultdict(int)
    visited = set()
    for point, target in sorted(targets.items()):
        if not target.defaults or point in visited:
            continue
        if target.display:
            run, pending = set(), [point]
            while pending:
                p = pending.pop()
                other = targets.get(p)
                if (p in run or not other or other.space != target.space or other.asset != target.asset
                        or other.defaults != target.defaults):
                    continue
                run.add(p)
                pending.extend(nearby(p))
            visited.update(run)
            key = target.space, tuple(target.defaults)
            seeds = [claims[p].item_group if p in claims else selected.get(p) for p in sorted(run)]
            family = next((g for g in seeds if g in target.defaults), target.defaults[runs[key]])
            runs[key] = (target.defaults.index(family) + 1) % len(target.defaults)
            for p in sorted(run - reserved):
                selected.setdefault(p, family)
        elif point not in selected and point not in reserved:
            for group in target.defaults:
                if len(target.defaults) == 1 or group not in used[target.space]:
                    selected[point] = group
                    used[target.space].add(group)
                    break


def propose(site, choices, targets, free, cells, exact, claims):
    """Preserve an authored reward or identify one legal option alongside the mandatory rolls."""
    tier = site.design_summary["primary_reward_tier"]
    if choices.function.get("reward_policy", "required") != "required":
        selected, conflicts = allocate(site, choices, free, None, {})
        if choices.function["reward_policy"] == "optional":
            fill(free, selected, claims.keys(), site.stock_placements, claims)
        return selected, set(selected), conflicts, set(), None
    reward = next((r for r in site.design_summary["rewards"] if r["primary"]), None)
    if not reward:
        for row in site.design_summary["rewards"]:
            point = row["at"]
            if row["tier"] != tier or point not in cells or point in site.furnishings.native:
                continue
            if row["kind"] == "item_group":
                if point not in targets or row["id"] not in targets[point].rewards:
                    continue
            elif not choices.reward_sources.intersection(
                choices.index.metadata("item", row["id"]).get("activities", ()),
                site.design_summary["activity_coverage"].get(row["space"], ()),
            ):
                continue
            reward = row
            break
    items = {} if reward or len(site.plan.population.items) >= MAX_ITEMS else exact_rewards(
        site, choices, cells - exact - claims.keys()
    )
    selected, conflicts = allocate(site, choices, free, reward, items)
    # Preview routine fill before reserving a reward so a secondary cupboard
    # preference or an authored display does not cause an extra copy.
    routine = selected.copy()
    displays = {**free, **{p: targets[p] for p in claims if p in targets}}
    fill(displays, routine, claims.keys(), site.stock_placements, claims)
    reserved = set()
    if not reward:
        # Promote an existing roll, then prefer routine contents over reserving a separate target.
        available = items.keys() - selected.keys()
        slots = remaining_slots(site)
        for p in selected:
            slots[bool(free[p].furnishing)] -= 1
        eligible = (p for p, target in free.items() if target.rewards
                    and (p in selected or slots[bool(target.furnishing)]))

        def priority(point):
            target = free[point]
            return point not in selected, routine.get(point) not in target.rewards, point in routine, point

        for p in sorted(eligible, key=priority):
            target = free[p]
            if p in selected and selected[p] not in target.rewards:
                continue
            if available and routine.get(p) not in target.rewards:
                continue
            group = routine[p] if routine.get(p) in target.rewards else target.rewards[0]
            spec = target.declaration(p, group)
            spec.allow_restricted = group not in target.groups
            reward = {"item_group": group, "at": p, "declaration": spec.model_dump(exclude_defaults=True)}
            if group == routine.get(p):
                selected[p] = group
            else:
                reserved.add(p)
            break
        if not reward and available:
            # Preserve independent fixtures when a bare floor is also suitable.
            point = min(available, key=lambda p: (site.sketch.cells[p].furniture is not None, p))
            reward = {"item": items[point], "at": point}
            reserved.add(point)
        if not reward:
            conflicts.append(f"No available primary reward of tier {tier}")
    for point in reserved:
        routine.pop(point, None)
    return routine, set(selected), conflicts, reserved, reward


def stock_plan(repo, source, *, room=None, overrides=None, revision=None, refresh=False):
    """Build and validate a new draft without mutating the input or generating any native loot."""
    plan = source.model_copy(deep=True)
    if not plan.location_function or not plan.difficulty:
        raise SpatialError("design", "Register a function and difficulty before stocking.")
    allowed = None
    if revision:
        guard = revision[1].guard(revision[0].sketch)
        allowed = guard.allowed - guard.protected
    rooms = {room} if room else None
    if refresh:
        rooms = set(plan.stocking.rooms) if plan.stocking.rooms and plan.stocking.rooms != "all" else None
    elif room is None:
        plan.stocking.rooms = "all"
    elif plan.stocking.rooms != "all":
        plan.stocking.rooms = sorted({*plan.stocking.rooms, room})
    release(plan, rooms, allowed)
    site = Construction(repo, plan, revision=revision)
    if room is not None and room not in site.sketch.regions:
        raise SpatialError("population", f"Unknown room {room!r}.")
    choices = Choices.for_site(site)
    cells = {p for p, space in site.space_at.items() if rooms is None or space in rooms}
    if allowed is not None:
        cells &= allowed
    targets = {p: t for p, t in candidates(site, choices).items() if p in cells}
    empty = set(plan.stocking.empty)
    exact = {op[0] for spec, op in site.population_operations if isinstance(spec, ExactItem)}
    claims = {p: spec for spec, op in site.population_operations if isinstance(spec, GroupStock)
              for p in placement_cells(op)}
    locked = exact | {p for p, spec in claims.items() if not spec.at or spec.primary_reward}
    for point, group in (overrides or {}).items():
        if point not in targets or point in locked:
            raise SpatialError("population", f"No editable single-cell stock target at {point}.")
        target = targets[point]
        rows = plan.population.stock if target.furnishing else plan.population.terrain_stock
        if previous := claims.pop(point, None):
            rows.remove(previous)
        empty.discard(point)
        if group is None:
            empty.add(point)
        elif group:
            if group not in target.groups:
                raise SpatialError("population", f"Invalid replacement {group} at {point}.")
            claims[point] = target.declaration(point, group)
            rows.append(claims[point])
    plan.stocking.empty = sorted(empty)
    if overrides:
        site = Construction(repo, plan, revision=revision)
    free = {p: t for p, t in targets.items() if p not in claims and p not in exact and p not in empty}
    selected, required, conflicts, reserved, reward = propose(
        site, choices, targets, free, cells - empty, exact, claims
    )
    slots = remaining_slots(site)
    if reward and "declaration" in reward and reward["at"] in reserved:
        slots[bool(free[reward["at"]].furnishing)] -= 1
    for p, group in sorted(selected.items(), key=lambda pair: (pair[0] not in required, pair[0])):
        target = free[p]
        spec = target.declaration(p, group)
        rows = plan.population.stock if target.furnishing else plan.population.terrain_stock
        if not slots[bool(target.furnishing)]:
            message = "Stock declaration limit reached"
            if message not in conflicts:
                conflicts.append(message)
            del selected[p]
            continue
        slots[bool(target.furnishing)] -= 1
        rows.append(spec)
        plan.stocking.automatic.append(spec.model_copy())
    plan.population = ConstructionPopulation.model_validate(plan.population.model_dump())
    result = Construction(repo, plan, revision=revision)
    if conflicts and (rooms is not None or revision):
        conflicts.append("Check the wider location for additional targets.")
    preview = []
    for p, target in sorted(targets.items(), key=lambda pair: (pair[1].space, pair[0])):
        # Ordinary floor clutter can be legal on every square. Only list terrain involved in the proposal.
        if not target.furnishing and p not in claims and p not in selected and p not in empty and p not in reserved:
            continue
        if target.groups or p in claims:
            preview.append({
                "at": p, "space": target.space, "asset": target.asset,
                "group": claims[p].item_group if p in claims else selected.get(p),
                "authored": p in claims, "locked": p in locked, "empty": p in empty, "options": target.groups,
            })
    return result, {"conflicts": conflicts, "reward_option": reward, "targets": preview}
