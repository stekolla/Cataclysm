import asyncio
import json
from contextlib import asynccontextmanager
from copy import deepcopy
from struct import pack
from types import SimpleNamespace

import httpx
import pytest

from designer_responses import callable_tools, decision_prompt, runner_for, stream
from server import (
    arrangements, building_details, design_evidence, development, direct_drawing, furniture_examples,
    planner, settings, shells, siting, structures,
)
from server.ai import decision, design_context, designer
from server.ai.designer import construction_prompt
from server.app import create_app
from server.cli import FloorImage, PNG_HEADER, main
from server.construction import Area, Construction, ConstructionScope, Plan
from server.design import (
    Architecture, Arrangement, Concept, Constraint, Floor, Furnishing, Object, Population, Region, Review,
    Scope, Sketch, SpatialError, Tile, polygon,
)
from server.generation import (
    Acceptance, Budget, Draft, Generation, Intent, Limits, Manual, ManualCell, MapFocus, MapSelection, Message, Reply, Resume,
    Revision, Start, fingerprint, source_scene,
)
from server.generation_content import Target
from server.locations import location
from server.reference_policy import ReferencePolicy, enforce as enforce_reference_policy
from server.repository import ConflictError, Repository


def rect(x1, y1, x2, y2):
    return [(x1, y1), (x2, y1), (x2, y2), (x1, y2)]


def region(name, outline, approach):
    return Region(name=name, purpose=name, z=0, outline=outline, floor="t_floor", wall=None, approach=approach)


def layout():
    return Architecture(
        floors=[Floor(z=0, rows=1, columns=2, base="t_floor")],
        regions=[region("stock", rect(10, 3, 26, 11), (11, 4)),
                 region("office", rect(26, 3, 38, 11), (27, 4))],
        entries=[(0, 4, 0)], reserves=[(24, 4, 0)], surfaces=[], stairs=[], road=None,
    )


def fixture_repo(root, assets=()):
    data = root / "data/json"
    data.mkdir(parents=True)
    (data / "assets.json").write_text(json.dumps([
        {"type": "terrain", "id": "t_floor", "name": "floor", "move_cost": 2,
         "//design": {"contexts": ["universal"]}},
        {"type": "furniture", "id": "f_desk", "name": "desk", "move_cost_mod": -1, "flags": ["FLAT_SURF"],
         "//design": {"contexts": ["universal"], "roles": ["surface"], "placement": "normal"}},
        {"type": "furniture", "id": "f_chair", "name": "chair", "move_cost_mod": 0},
        *assets,
    ]))
    (data / "mapgen").mkdir()
    return Repository(root)


@pytest.fixture
def construction(tmp_path):
    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_wall", "name": "wall", "move_cost": 0},
        {"type": "terrain", "id": "t_paving", "name": "paving", "move_cost": 2,
         "//design": {"contexts": ["universal"], "activities": ["test_support"], "roles": ["surface"]}},
        {"type": "terrain", "id": "t_locked", "name": "locked door", "move_cost": 0, "flags": ["LOCKED"]},
        {"type": "terrain", "id": "t_door_open", "name": "open door", "move_cost": 2, "close": "t_locked"},
    ])
    plan = {
        "title": "Test construction", "base": "t_floor",
        "areas": [{"terrain": "t_paving", "rect": [3, 0, 7, 5]}],
        "boundaries": [{"terrain": "t_wall", "from": [2, 5], "to": [8, 5]}],
        "openings": [{"id": "entry", "terrain": "t_locked", "from": [4, 5], "to": [5, 5], "axis": "ns",
                      "connects": ["front", "inside"]}],
        "spaces": [{"name": "front", "rect": [3, 0, 7, 5], "approach": [3, 3]},
                   {"name": "inside", "rect": [3, 6, 8, 10], "approach": [4, 6]},
                   {"name": "isolated", "rect": [12, 12, 16, 16], "approach": [13, 13]}],
        "routes": [{"connects": ["front", "inside"]}],
    }
    return repo, plan


@pytest.fixture
def designed_site(construction):
    repo, plan = construction
    (repo.root / "data/json/design.json").write_text(json.dumps([
        {"type": "region_settings", "id": "default", "omt_population": {"contexts": {"industrial": {}}}},
        {"type": "location_function", "id": "test_site", "purpose": "Test equipment servicing.",
         "required_activities": ["test_service", "test_support"], "optional_activities": [],
         "population_activities": ["test_service"],
         "placement_context": "industrial", "default_encounter_group": "GROUP_TEST"},
        {"type": "location_role", "id": "surface", "purpose": "Support servicing equipment."},
        {"type": "location_role", "id": "locker", "purpose": "Store equipment in a locker."},
        {"type": "location_activity", "id": "test_service", "purpose": "Test a work surface.",
         "requirements": {"surface": {"minimum": 1, "working_access": 1}},
         "required_stock_roles": [], "suitable_stock_roles": []},
        {"type": "location_activity", "id": "test_support", "purpose": "Test a supporting work surface.",
         "requirements": {"surface": {"minimum": 1, "working_access": 1}},
         "required_stock_roles": [], "suitable_stock_roles": []},
        {"type": "location_difficulty", "id": "test_difficulty", "rank": 1, "additional_population": [0, 4],
         "primary_reward_tier": "useful", "guaranteed_hostiles": False, "encounter_types": ["group", "exact"]},
        {"type": "furniture", "id": "f_test_bench", "move_cost_mod": -1, "flags": ["FLAT_SURF"],
         "//design": {"contexts": ["universal"], "roles": ["surface"], "placement": "variant"}},
        {"type": "item_group", "id": "test_stock", "//design": {
            "roles": ["equipment_stock"], "activities": ["test_service"], "storage_roles": ["surface"],
            "placement": "normal", "reward_tier": "useful"}},
        {"type": "item_group", "id": "incompatible_stock", "//design": {
            "roles": ["equipment_stock"], "activities": ["test_service"], "storage_roles": ["locker"],
            "placement": "normal", "reward_tier": "useful"}},
        {"type": "item_group", "id": "restricted_stock", "//design": {
            "roles": ["equipment_stock"], "activities": ["test_service"], "storage_roles": ["surface"],
            "placement": "restricted", "location_functions": ["test_site"], "reward_tier": "useful"}},
        {"type": "monstergroup", "name": "GROUP_TEST", "//design": {
            "uses": ["location_population", "encounter"], "activities": ["test_service"],
            "contexts": ["industrial"], "minimum_difficulty": "test_difficulty", "placement": "normal"}},
        {"type": "MONSTER", "id": "mon_test"},
    ]))
    repo.refresh()
    plan.update(location_function="test_site", difficulty="test_difficulty")
    plan["spaces"][0]["activities"] = ["test_support"]
    plan["spaces"][1]["activities"] = ["test_service"]
    return repo, plan


def test_physical_site_policies_preserve_evidence_and_limit_population(designed_site):
    from server.stocking import stock_plan

    repo, raw = designed_site
    source = repo.root / "data/json/design.json"
    records = json.loads(source.read_text())
    function = next(r for r in records if r.get("id") == "test_site")
    function.update(required_activities=[], population_activities=[], reward_policy="none",
                    site_requirements=[{"any_of": ["t_paving"], "minimum": 4, "contiguous": True}],
                    population_profile={"mode": "ambient"})
    del function["default_encounter_group"]
    for space in raw["spaces"]:
        space.pop("activities", None)
    source.write_text(json.dumps(records))
    repo.refresh()
    plan = Plan.model_validate(raw)
    development.check_activities(repo.design.resolve("test_site", "test_difficulty"), set(), set())
    site, report = stock_plan(repo, plan)
    assert not report["conflicts"] and not site.design_summary["missing"]
    assert not site.population_objects
    scattered = plan.model_dump(by_alias=True)
    scattered["areas"] = [{"rect": [i, 0, i + 1, 1], "terrain": "t_paving"} for i in (3, 5, 7, 9)]
    with pytest.raises(SpatialError, match="site requirement"):
        Construction(repo, Plan.model_validate(scattered), final=True)

    function.update(default_encounter_group="GROUP_TEST", population_profile={
        "mode": "habitat", "near": ["t_paving"], "radius": 1, "required_monsters": ["mon_test"],
    })
    group = next(r for r in records if r.get("name") == "GROUP_TEST")["//design"]
    group.update(activities=[], placement="restricted")
    difficulty = next(r for r in records if r.get("id") == "test_difficulty")
    source.write_text(json.dumps(records))
    repo.refresh()
    with pytest.raises(ValueError, match="required population"):
        Construction(repo, plan, final=True)
    physical = plan.model_copy(update={"include_encounters": False})
    site, report = stock_plan(repo, physical)
    assert not report["conflicts"] and not site.design_summary["missing"]
    assert site.design_summary["site_coverage"][0]["complete"]
    assert not site.population_objects and not site.design_summary["additional_population"]
    assert "population_profile" not in site.contract["function"]["definition"]
    assert "encounter_types" not in site.contract["difficulty"]["definition"]
    with pytest.raises(SpatialError, match="site requirement"):
        Construction(repo, Plan.model_validate({**scattered, "include_encounters": False}), final=True)
    difficulty["guaranteed_hostiles"] = True
    source.write_text(json.dumps(records))
    repo.refresh()
    with pytest.raises(ValueError, match="not classified"):
        Construction(repo, plan, final=True)
    group["location_functions"] = ["test_site"]
    source.write_text(json.dumps(records))
    repo.refresh()
    habitat = Construction(repo, plan, final=True)
    operations = habitat.population_objects
    assert [op[2]["reserved_population"] for op in operations] == list(range(4))
    assert operations[0][1] == "place_monster" and operations[0][2]["monster"] == "mon_test"
    assert all(op[1] == "place_monsters" and op[2]["monster"] == "GROUP_TEST" for op in operations[1:])
    assert all(2 <= p[0] <= 7 and p[1] < 6 and p not in habitat.sketch.reserved for p, _, _ in operations)
    capture = {"generation": {"seed": 11, "rotation": 0, "origin": [0, 0, 0]},
               "floors": [{"z": 0, "tiles": [
                   {"position": point, "terrain": tile.terrain, "furniture": tile.furniture or "f_null",
                    "passable": habitat.walkable(point)}
                   for point, tile in habitat.sketch.cells.items()
               ]}]}
    with pytest.raises(SpatialError, match="Required encounter spawn evidence is unavailable"):
        habitat.validate_native("test_habitat", {}, samples=[capture])
    with pytest.raises(SpatialError, match="Missing required mon_test"):
        habitat.validate_native("test_habitat", {}, samples=[{**capture, "deferred_spawns": []}])
    habitat.validate_native("test_habitat", {}, samples=[
        {**capture, "deferred_spawns": [{"position": operations[0][0], "id": "mon_test"}]},
    ])
    raw["population"] = {"encounters": [{"space": "front", "monster": "mon_test", "at": [4, 1]}]}
    with pytest.raises(SpatialError, match="profile"):
        Construction(repo, Plan.model_validate(raw), final=True)
    with pytest.raises(SpatialError, match="Location-only"):
        Construction(repo, Plan.model_validate({**raw, "include_encounters": False}), final=True)


def test_span_requires_water_origin_and_one_continuous_surface():
    rules = {"locations": ["lake_shore", "lake_surface"], "span": {
        "surface": ["deck"], "banks": ["grass"], "shallows": ["shallow"], "water": ["deep"]}}
    parcels = [SimpleNamespace(omt=(i, 0), location=location) for i, location in enumerate(rules["locations"])]
    intent = SimpleNamespace(parcels=parcels, neighbors=[])
    with pytest.raises(SpatialError, match="origin"):
        siting.check_placement(intent, rules)
    parcels[0].location, parcels[1].location = parcels[1].location, parcels[0].location
    siting.check_placement(intent, rules)
    cells = {(x, 1, 0): Tile(terrain=t)
             for x, t in enumerate(["deep", "deck", "deck", "deck", "deck", "grass"], 21)}
    cells[24, 0, 0] = Tile(terrain="shallow")
    site = SimpleNamespace(plan=SimpleNamespace(siting=intent), sketch=SimpleNamespace(cells=cells),
                           walkable=lambda p: True, contract={"function": {"definition": {
                               "site_requirements": [{"any_of": ["deck"], "minimum": 3}]}}})
    siting.check_terrain(site, rules)
    site.walkable = lambda p: p != (23, 1, 0)
    with pytest.raises(SpatialError, match="span"):
        siting.check_terrain(site, rules)


def test_network_rejects_interior_obstructions_despite_matching_edges():
    from server.world_design import check_network

    tiles = {(x, y, 0): {"terrain": "t_pavement", "passable": True} for x in range(72) for y in range(6)}
    seams = [{"from": [i, 0, 0], "to": [i+1, 0, 0], "kind": "road", "minimum": 6} for i in range(2)]
    check_network(tiles, seams)
    for y in range(6):
        tiles[32, y, 0]["passable"] = False
    with pytest.raises(SpatialError, match="continuous"):
        check_network(tiles, seams)
    for tile in tiles.values():
        tile.update(terrain="t_railroad_track", passable=True)
    for seam in seams:
        seam.update(kind="rail")
    check_network(tiles, seams)
    tiles[32, 1, 0].update(terrain="t_rock", passable=False)
    with pytest.raises(SpatialError, match="tracks"):
        check_network(tiles, seams)


def test_mutable_edits_preserve_join_contract_and_validate_realized_water():
    from server.world_design import WorldPlan, check_assembly, check_stream, distance_range, mutable

    assert distance_range({"city_distance": [10, -1]}) == [10, 180]
    assert distance_range({"city_distance": [-1, 16]}) == [0, 16]

    source = {"root": "piece", "overmaps": {"piece": {"east": "link"}}, "joins": ["link"],
              "shared": {"depth": [1, 3]}, "phases": [[{"overmap": "piece", "weight": 2, "scale": "depth"}]]}
    plan = WorldPlan(kind="world-plan", template="fixture", shared={"depth": 2}, weights={"0/piece": 9})
    output, _ = mutable(plan, source)
    assert output["phases"][0][0]["weight"] == 9 and output["shared"]["depth"] == [2, 2]
    assert source["phases"][0][0]["weight"] == 2 and source["shared"]["depth"] == [1, 3]
    with pytest.raises(ValueError, match="native range"):
        mutable(plan.model_copy(update={"shared": {"depth": 4}}), source)
    with pytest.raises(ValueError, match="reciprocal"):
        mutable(plan, {**source, "joins": [{"id": "link", "opposite": "unmatched"}]})
    water = {(x, x % 2, 0): {"terrain": "t_water_sh"} for x in range(72)}
    assert check_stream(water)["water_segments"] == 3
    del water[27, 1, 0]
    with pytest.raises(SpatialError, match="stream"):
        check_stream(water)

    # A physical route must reach the distinctive underground feature even on an empty roll.
    tiles = {(0, 0, 0): {"passable": True, "terrain": "down", "vertical": ["down"]},
             (0, 0, -1): {"passable": True, "terrain": "up", "vertical": ["up"]},
             (1, 0, -1): {"passable": True, "terrain": "floor"},
             (2, 0, -1): {"passable": True, "terrain": "pool"}}
    profile = {"kind": "pit", "passage": "pool"}
    assert check_assembly(tiles, {}, profile)["connected_underground"] == 1
    tiles[1, 0, -1]["passable"] = False
    with pytest.raises(SpatialError, match="No route"):
        check_assembly(tiles, {"deferred_spawns": [{"id": "resident", "count": 1}]}, profile)


def test_architecture_draft_can_be_revised_without_painting_space_masks(designed_site, tmp_path, capsys):
    repo, plan = designed_site
    source, native = tmp_path / "plan.json", tmp_path / "compiled.json"
    source.write_text(json.dumps(plan))
    args = ["architecture", "--draft", "--root", str(repo.root), "--id", "test_construction", "--plan", str(source)]
    assert main([*args, "--mapgen-output", str(native)]) == 0
    draft = json.loads(capsys.readouterr().out)
    mapgen = json.loads(native.read_text())[-1]["object"]
    assert [[mapgen["terrain"][symbol] for symbol in row] for row in mapgen["rows"]] == draft["terrain"]
    assert draft["terrain"][4][3] == "t_paving"
    assert draft["terrain"][5][4] == "t_locked"
    assert draft["terrain"][13][13] == "t_floor"
    assert not list((repo.root / "data/json/mapgen").iterdir())

    draft["plan"]["spaces"][2]["approach"] = [14, 14]
    draft["summary"] = {"ignored": True}
    source.write_text(json.dumps(draft))
    revised_native = tmp_path / "revised.json"
    assert main([*args, "--mapgen-output", str(revised_native)]) == 0
    updated = json.loads(capsys.readouterr().out)
    assert updated["plan"]["spaces"][2]["approach"] == [14, 14]
    assert updated["terrain"] == draft["terrain"]
    assert updated["summary"]["spaces"]["isolated"]["squares"]["usable_before_furnishing"] == 16
    assert revised_native.read_bytes() == native.read_bytes()
    assert main([*args, "--location-only"]) == 0
    physical = json.loads(capsys.readouterr().out)
    assert physical["plan"]["include_encounters"] is False
    source.write_text(json.dumps(physical))
    assert main(args) == 0
    assert json.loads(capsys.readouterr().out)["plan"]["include_encounters"] is False


@pytest.mark.parametrize("legacy", [
    [{"type": "mapgen", "om_terrain": "legacy", "object": {}}],
    {"format_version": 1, "generation": {"mode": "forced"}, "floors": []},
])
def test_architecture_summary_requires_authored_construction(construction, tmp_path, capsys, legacy):
    repo, _ = construction
    source = tmp_path / "legacy.json"
    source.write_text(json.dumps(legacy))
    assert main(["architecture", "--root", str(repo.root), "--id", "test_construction", "--plan", str(source)]) == 1
    result = capsys.readouterr()
    assert "Construction authoring information is unavailable" in result.err
    assert not result.out


def test_cropped_floor_render_keeps_signed_arguments_together(tmp_path, monkeypatch):
    from pathlib import Path
    from server import cli

    (tmp_path / "dist").mkdir()
    (tmp_path / "dist/generated.html").touch()
    monkeypatch.setattr(cli, "FRONTEND", tmp_path)

    def render(args, **kwargs):
        assert "--floor=-1" in args and "--crop=-24,1,-21,4" in args
        Path(args[args.index("--output") + 1]).write_bytes(PNG_HEADER + bytes(16))

    monkeypatch.setattr(cli.subprocess, "run", render)
    image, = cli.render_floor_images(tmp_path, tmp_path / "capture.json", {0: (0, 0, 23, 23)},
                                     port=8765, origin=(-1, 0, -1), crop=(0, (0, 1, 3, 4)))
    assert image.z == 0 and image.bounds == (0, 1, 3, 4)


def test_scoped_cli_rejects_route_deletion_before_export_or_native(designed_site, tmp_path, capsys, monkeypatch):
    repo, plan = designed_site
    baseline, candidate, scope, native, capture = (tmp_path / f"{name}.json" for name in
                                                  ("baseline", "candidate", "scope", "native", "capture"))
    approved = Construction(repo, Plan.model_validate(plan)).preview()
    baseline.write_text(json.dumps(approved))
    scope.write_text(json.dumps({"name": "Interior", "regions": [{"z": 0, "rect": [3, 6, 8, 10]}]}))
    plan["routes"].clear()
    candidate.write_text(json.dumps(plan))
    args = ["architecture", "--draft", "--root", str(repo.root), "--id", "test_scoped_site", "--plan", str(candidate)]
    assert main(args) == 0
    assert json.loads(capsys.readouterr().out)["terrain"] == approved["terrain"]
    assert main([*args, "--scope", str(scope)]) == 1
    assert "--baseline and --scope" in capsys.readouterr().err

    def unexpected(*args):
        pytest.fail("Scope violation should stop before compiling or generating native maps.")

    monkeypatch.setattr(Construction, "compile", unexpected)
    monkeypatch.setattr(Construction, "validate_native", unexpected)
    assert main([*args, "--baseline", str(baseline), "--scope", str(scope), "--validate-native",
                 "--mapgen-output", str(native), "--generated-map", str(capture)]) == 1
    result = capsys.readouterr()
    assert "Scope 'Interior': route 'front' to 'inside'" in result.err
    assert not result.out and not native.exists() and not capture.exists()


@pytest.mark.parametrize("obstructed_fixture", [False, True])
def test_design_reports_incomplete_draft_and_enforces_final_requirements(designed_site, obstructed_fixture):
    repo, plan = designed_site
    if obstructed_fixture:
        plan["arrangements"] = [
            {"name": "bench", "space": "inside", "anchors": [[6, 8]],
             "parts": [{"asset": "f_test_bench", "at": [0, 0]}]},
        ]
        plan["boundaries"].extend(
            {"terrain": "t_wall", "from": point, "to": point}
            for point in ([5, 8], [6, 7], [6, 9], [7, 8])
        )
    draft = Construction(repo, Plan.model_validate(plan))
    assert draft.summary()["design"]["activity_coverage"]["inside"]["test_service"]["missing_roles"] == {"surface": 1}
    with pytest.raises(SpatialError, match="needs 1 more surface with working access"):
        Construction(repo, Plan.model_validate(plan), final=True)


@pytest.fixture
def activity_contract(designed_site):
    repo, plan = designed_site
    path = repo.root / "data/json/design.json"
    definitions = json.loads(path.read_text())
    service = next(d for d in definitions if d.get("id") == "test_service")
    service.update(
        requirements={},
        alternative_requirements=[{"any_of": ["locker", "surface"], "minimum": 1, "working_access": 1}],
        required_stock_roles=[{"any_of": ["equipment_stock"], "scope": "space"},
                              {"any_of": ["equipment_stock"], "scope": "location"}],
    )
    function = next(d for d in definitions if d.get("id") == "test_site")
    function["activity_stock_requirements"] = {"test_service": [{"any_of": ["parts"], "scope": "location"}]}
    definitions.extend([
        *({"type": "location_role", "id": role, "purpose": role} for role in ("parts", "equipment_stock", "floor")),
        {"type": "terrain", "id": "t_stock_floor", "move_cost": 2,
         "//design": {"contexts": ["universal"], "roles": ["floor"]}},
        {"type": "furniture", "id": "f_multi_surface", "move_cost_mod": -1, "flags": ["FLAT_SURF"],
         "//design": {"contexts": ["universal"], "roles": ["surface", "locker"], "placement": "normal"}},
        {"type": "item_group", "id": "multi_stock", "//design": {
            "roles": ["equipment_stock", "parts"], "activities": ["test_service"], "terrain_roles": ["floor"],
            "placement": "normal", "reward_tier": "useful"}},
        {"type": "item_group", "id": "unauthorized_stock", "//design": {
            "roles": ["parts"], "activities": ["test_service"], "terrain_roles": ["floor"],
            "placement": "restricted", "reward_tier": "useful"}},
    ])
    path.write_text(json.dumps(definitions))
    repo.refresh()
    plan["spaces"][0]["supports"] = ["test_service"]
    plan["spaces"][2]["activities"] = ["test_service"]
    plan["arrangements"] = [
        {"name": name, "space": name, "anchors": [anchor], "parts": [{"asset": "f_multi_surface", "at": [0, 0]}]}
        for name, anchor in (("inside", [6, 8]), ("isolated", [14, 14]), ("front", [5, 2]))
    ]
    plan["areas"].append({"terrain": "t_stock_floor", "rect": [4, 3, 6, 4]})
    plan["population"] = {
        "stock": [{"furnishing": name, "asset": "f_multi_surface", "item_group": "test_stock"}
                  for name in ("inside", "isolated", "front")],
        "terrain_stock": [{"space": "front", "rect": [4, 3, 5, 3], "item_group": "multi_stock",
                           "primary_reward": True}],
    }
    return repo, plan


def test_activity_contract_uses_alternatives_and_independent_stock_across_spaces(activity_contract):
    repo, plan = activity_contract
    site = Construction(repo, Plan.model_validate(plan), final=True)
    design = site.design_summary
    inside = design["activity_coverage"]["inside"]["test_service"]
    assert inside["alternatives"][0]["count"] == 1
    assert inside["required_stock"][0]["source_space"] == "inside"
    assert set(design["activity_coverage"]["front"]) == {"test_support"}
    equipment, parts = design["location_stock_coverage"]["test_service"]
    assert (equipment["item_group"], parts["item_group"], parts["source_space"]) == (
        "test_stock", "multi_stock", "front",
    )
    assert [r["space"] for r in design["rewards"] if r["primary"]] == ["front"]
    native = json.loads(next(iter(site.compile("test_site_export").values()))[1])[-1]["object"]
    placement, = [p for p in native["place_items"] if p["item"] == "multi_stock"]
    assert (placement["x"], placement["y"], placement["repeat"]) == ([4, 5], 3, 1)
    terrain_stock, = site.summary()["spaces"]["front"]["population"]["terrain_stock"]
    assert (terrain_stock["targets"], terrain_stock["expected_successful_rolls_at_default_rate"]) == (1, 1)

    plan["population"]["stock"].pop()
    incomplete = Construction(repo, Plan.model_validate(plan))
    assert len(incomplete.design_summary["missing"]) == 1
    with pytest.raises(SpatialError, match="location-scoped"):
        Construction(repo, Plan.model_validate(plan), final=True)
    plan["population"]["terrain_stock"][0]["repeat"] = 2
    Construction(repo, Plan.model_validate(plan), final=True)
    plan["population"]["stock"].pop(0)
    with pytest.raises(SpatialError, match="inside.*space-scoped"):
        Construction(repo, Plan.model_validate(plan), final=True)

    service = repo.design.require("location_activity", "test_service")["definition"]
    service["required_stock_roles"][0]["unless_physical_role"] = "locker"
    installed = Construction(repo, Plan.model_validate(plan), final=True)
    covered = installed.design_summary["activity_coverage"]["inside"]["test_service"]
    assert covered["required_stock"][0]["status"] == "installed"


def test_stock_roll_can_supply_the_same_role_to_two_activities(activity_contract):
    repo, plan = activity_contract
    path = repo.root / "data/json/design.json"
    definitions = json.loads(path.read_text())
    support = next(d for d in definitions if d.get("id") == "test_support")
    support["required_stock_roles"] = [{"any_of": ["equipment_stock"], "scope": "location"}]
    multi_stock = next(d for d in definitions if d.get("id") == "multi_stock")
    multi_stock["//design"]["activities"].append("test_support")
    path.write_text(json.dumps(definitions))
    repo.refresh()
    plan["population"]["stock"].pop()
    plan["population"]["terrain_stock"][0]["repeat"] = 2
    site = Construction(repo, Plan.model_validate(plan), final=True)
    shared, = site.design_summary["location_stock_coverage"]["test_support"]
    assert shared["source_space"] == "front" and shared["item_group"] == "multi_stock"
    draft = Draft(id="evidence", provider_consent=True, stage=development.POPULATE, construction_plan=site.plan,
                  location_function=plan["location_function"], difficulty=plan["difficulty"])
    _, context = development.context(repo, draft)
    prompt = construction_prompt(draft.stage, context, development.submission_model(draft))
    assert prompt["stock_choices"]["front"] == context["stock_choices"]["front"]["targets"]
    assert "eligible_encounter_groups" not in prompt and "primary_reward_catalog" not in prompt
    tools = designer.construction_tools(repo, draft.stage, context, set())
    options = tools["stock_options"][2](designer.StockQuery(spaces=["front"]))
    assert list(options["groups_by_asset"]) == ["front"]
    furniture = options["groups_by_asset"]["front"]["f_multi_surface"]
    assert set(furniture["required_groups_by_activity"]) == {"test_service"}
    assert "test_stock" in furniture["required_groups_by_activity"]["test_service"]["equipment_stock"]
    terrain = options["groups_by_asset"]["front"]["t_stock_floor"]
    assert terrain["required_groups_by_activity"]["test_support"] == {"equipment_stock": ["multi_stock"]}
    assert ("primary_reward", "multi_stock", "front") in context["automatic_population"][0]["eligible_because"]


@pytest.mark.parametrize("arrangement", ["enclosed", "contiguous", "shelter"])
def test_physical_arrangements_need_coherent_placement(designed_site, arrangement):
    repo, plan = designed_site
    path = repo.root / "data/json/design.json"
    definitions = json.loads(path.read_text())
    service = next(d for d in definitions if d.get("id") == "test_service")
    service["requirements"]["surface"] = {
        "minimum": 1 if arrangement == "shelter" else 4,
        "working_access": 1 if arrangement == "shelter" else 0,
        "arrangement": arrangement,
    }
    definitions.extend([
        {"type": "terrain", "id": "t_feature", "move_cost": 0,
         "//design": {"contexts": ["universal"], "activities": ["test_service"], "roles": ["surface"]}},
        {"type": "furniture", "id": "f_groundsheet", "move_cost_mod": 0,
         "//design": {"contexts": ["universal"], "roles": ["surface", "ground_covering"], "placement": "normal"}},
        {"type": "furniture", "id": "f_tent_wall", "move_cost_mod": -1, "flags": ["BLOCK_WIND"]},
        {"type": "furniture", "id": "f_tent_door", "move_cost_mod": 0, "close": "f_tent_wall"},
    ])
    path.write_text(json.dumps(definitions))
    repo.refresh()
    plan["spaces"][2]["activities"] = ["test_service"]
    incomplete = deepcopy(plan)
    if arrangement == "enclosed":
        outline = [
            {"terrain": "t_feature", "from": [11, 11], "to": [16, 11]},
            {"terrain": "t_wall", "from": [11, 16], "to": [16, 16]},
            {"terrain": "t_wall", "from": [11, 12], "to": [11, 15]},
            {"terrain": "t_wall", "from": [16, 12], "to": [16, 15]},
        ]
        plan["boundaries"].extend(outline)
        incomplete["boundaries"].extend(outline[:-1])
    elif arrangement == "contiguous":
        wells = [{"terrain": "t_feature", "at": p} for p in ([13, 14], [14, 14], [13, 15], [14, 15])]
        plan["fixtures"] = wells
        incomplete["fixtures"] = [*wells[:3], {"terrain": "t_feature", "at": [15, 12]}]
    else:
        tent = {"name": "tent", "space": "isolated", "anchors": [[14, 14]],
                "parts": [{"asset": "f_groundsheet", "at": [0, 0]}]}
        incomplete["arrangements"] = [deepcopy(tent)]
        tent["parts"].extend([{"asset": "f_tent_door", "at": [-1, 0]},
                              *({"asset": "f_tent_wall", "at": p} for p in ([1, 0], [0, 1], [0, -1]))])
        plan["arrangements"] = [tent]
    for candidate, complete in ((incomplete, False), (plan, True)):
        site = Construction(repo, Plan.model_validate(candidate))
        review = site.design_summary["activity_coverage"]["isolated"]["test_service"]
        assert (not review["missing_roles"]) == complete


@pytest.mark.parametrize(("problem", "diagnostic"), [
    ("encounter", "not eligible as an encounter in 'front'"),
    ("restricted", "explicit function authorization"),
    ("footprint", "outside space 'front'"),
    ("overlap", "Duplicate stock claim"),
    ("incompatible terrain", "cannot stock terrain t_paving at"),
    ("absent support", "no space performs it"),
])
def test_terrain_stock_and_support_keep_existing_restrictions(activity_contract, problem, diagnostic):
    repo, plan = activity_contract
    population = plan["population"]
    terrain_stock = population["terrain_stock"][0]
    if problem == "encounter":
        population["encounters"] = [{"space": "front", "group": "GROUP_TEST", "at": [6, 2], "chance": 50}]
    elif problem == "restricted":
        terrain_stock.update(item_group="unauthorized_stock", allow_restricted=True)
    elif problem == "footprint":
        terrain_stock["rect"] = [4, 3, 8, 3]
        plan["areas"][-1]["rect"] = [4, 3, 9, 4]
    elif problem == "overlap":
        population["terrain_stock"].append({**terrain_stock})
    elif problem == "incompatible terrain":
        plan["areas"][-1]["rect"] = [4, 3, 5, 4]
    else:
        plan["spaces"][1]["activities"] = []
        plan["spaces"][2]["activities"] = []
    with pytest.raises(SpatialError, match=diagnostic):
        Construction(repo, Plan.model_validate(plan))


@pytest.mark.parametrize("variant", ["complete", "incompatible", "restricted", "excessive", "wrong_space", "supplement"])
def test_design_stock_and_encounters_share_the_omt_contract(designed_site, variant):
    repo, plan = designed_site
    plan["spaces"][2]["activities"] = ["test_service"]
    plan["arrangements"] = [
        {"name": "bench", "space": "inside", "anchors": [[6, 8]],
         "parts": [{"asset": "f_test_bench", "at": [0, 0]}]},
        {"name": "second", "space": "isolated", "anchors": [[14, 14]],
         "parts": [{"asset": "f_test_bench", "at": [0, 0]}]},
    ]
    plan["population"] = {
        "stock": [{"furnishing": "bench", "asset": "f_test_bench", "item_group": "test_stock", "primary_reward": True}],
        "encounters": [{"space": "inside", "monster": "mon_test", "at": [7, 8], "chance": 60}],
    }
    if variant == "incompatible":
        plan["population"]["stock"][0]["item_group"] = "incompatible_stock"
        with pytest.raises(SpatialError, match="Incompatible stock"):
            Construction(repo, Plan.model_validate(plan), final=True)
        return
    if variant == "restricted":
        stock = plan["population"]["stock"][0]
        stock["item_group"] = "restricted_stock"
        with pytest.raises(SpatialError, match="Restricted stock needs allow_restricted"):
            Construction(repo, Plan.model_validate(plan), final=True)
        stock["allow_restricted"] = True
    if variant == "excessive":
        plan["population"]["encounters"].append({
            "space": "isolated", "group": "GROUP_TEST", "at": [12, 12], "population": [0, 4],
        })
        with pytest.raises(SpatialError, match="exceeds its additional population allowance"):
            Construction(repo, Plan.model_validate(plan), final=True)
        return
    if variant == "wrong_space":
        plan["population"]["encounters"] = [
            {"space": "front", "group": "GROUP_TEST", "at": [6, 3], "population": [0, 1]},
        ]
        with pytest.raises(SpatialError, match="not eligible as an encounter in 'front'"):
            Construction(repo, Plan.model_validate(plan))
        return
    if variant == "supplement":
        plan["population"]["encounters"] = [
            {"space": "inside", "group": "GROUP_TEST", "at": [7, 8], "population": [0, 2]},
        ]
    site = Construction(repo, Plan.model_validate(plan), final=True)
    summary, = site.summary()["design"]["additional_population"]
    reserved = 2 if variant == "supplement" else 1
    assert summary["authored_maximum"] == reserved
    assert summary["automatic_range"] == (0, 4 - reserved)
    native = json.loads(next(iter(site.compile("test_site_export").values()))[1])[-1]["object"]
    *authored, additional = native["place_monsters"]
    assert [operation["population"] for operation in authored] == ([[0, 2]] if variant == "supplement" else [])
    assert additional["location_difficulty"] == "test_difficulty"
    assert additional["reserved_population"] == reserved
    assert "population" not in additional

    # Opting out changes only the encounter operations. Required stock and rewards still apply.
    plan["include_encounters"] = False
    del plan["population"]["encounters"]
    physical = Construction(repo, Plan.model_validate(plan), final=True)
    assert not physical.population_sources and not physical.additional_population
    compiled = json.loads(next(iter(physical.compile("test_site_export").values()))[1])[-1]["object"]
    assert compiled == {k: v for k, v in native.items() if k not in {"place_monster", "place_monsters"}}
    plan["population"]["stock"][0]["primary_reward"] = False
    with pytest.raises(SpatialError, match="Missing primary reward"):
        Construction(repo, Plan.model_validate(plan), final=True)


def test_scoped_population_revision_uses_the_actual_change(population):
    repo, geometry = population
    base = Plan.model_validate(geometry)
    baseline = Construction(repo, base)
    local = ConstructionScope(name="Encounter", regions=[{"z": 0, "rect": [5, 8, 8, 10]}])
    tile = ConstructionScope(name="Tile", regions=[{"z": 0, "rect": [0, 0, 24, 24]}])
    first, second = base.population.encounters

    def change(**updates):
        return base.model_copy(update={"population": base.population.model_copy(update={
            "encounters": [first.model_copy(update=updates), second],
        })})

    moved = Construction(repo, change(rect=(5, 8, 6, 9), chance=50), revision=(baseline, local))
    assert moved.additional_population == baseline.additional_population
    smaller = change(population=(1, 2))
    with pytest.raises(SpatialError, match=r"automatic population allocation.*\(0, 0\).*floor 0") as rejected:
        Construction(repo, smaller, revision=(baseline, local))
    assert rejected.value.issue["code"] == "population_scope"
    accepted = Construction(repo, smaller, revision=(baseline, tile))
    assert accepted.design_summary["additional_population"][0]["automatic_range"] == (0, 3)
    smaller.population.encounters[1] = second.model_copy(update={"at": (12, 13)})
    with pytest.raises(SpatialError, match="encounter in 'isolated'") as unrelated:
        Construction(repo, smaller, revision=(baseline, local))
    assert unrelated.value.issue["code"] == "scope"


def test_supporting_activity_does_not_qualify_an_omt_for_population(designed_site):
    repo, plan = designed_site
    plan["floors"] = [{
        "z": 0, "tiles": [[0, 0], [1, 0]], "base": plan.pop("base"),
        "spaces": [*plan.pop("spaces"), {
            "name": "annex", "rect": [26, 3, 32, 9], "approach": [28, 4], "activities": ["test_support"],
            "supports": ["test_service"],
        }],
        "fixtures": [{"terrain": "t_paving", "at": [29, 6]}],
        **{field: plan.pop(field) for field in ("areas", "boundaries", "openings")},
    }]
    plan["arrangements"] = [
        {"name": "bench", "space": "inside", "anchors": [[6, 8]],
         "parts": [{"asset": "f_test_bench", "at": [0, 0]}]},
    ]
    design = Construction(repo, Plan.model_validate(plan)).summary()["design"]
    assert design["activity_coverage"]["annex"]["test_support"]["missing_roles"] == {}
    assert [row["omt"] for row in design["additional_population"]] == [(0, 0, 0)]


@pytest.mark.parametrize(("edit", "label", "position"), [
    ("space", "space 'inside'", (3, 9, 0)),
    ("protected", "fixture 't_paving'", (5, 7, 0)),
    ("hidden", "area 't_floor'", (19, 19, 0)),
    ("access", "property-edge access 'walk'", (3, 0, 0)),
])
def test_scope_protects_declarations_and_polygon_boundaries(construction, edit, label, position):
    repo, plan = construction
    plan["access"] = [{"id": "walk", "mode": "pedestrian", "span": [3, 6], "space": "front"}]
    plan["areas"].append({"rect": [19, 19, 20, 20], "terrain": "t_floor"})
    baseline = Construction(repo, Plan.model_validate(plan))
    polygon = [[3, 6], [8, 6], [8, 10], [4, 10], [4, 9], [3, 9]]
    scope = ConstructionScope(name="L-shaped interior", regions=[{"z": 0, "polygon": polygon}], protected=[(5, 7, 0)])
    if edit == "space":
        plan["spaces"][1]["approach"] = [5, 6]
    elif edit == "protected":
        plan["fixtures"] = [{"at": [5, 7], "terrain": "t_paving"}]
    elif edit == "hidden":
        plan["areas"].pop()
    else:
        plan["access"].clear()
    candidate = Construction(repo, Plan.model_validate(plan))
    with pytest.raises(SpatialError, match=label) as error:
        candidate.check_revision(baseline, scope)
    assert error.value.issue["position"] == position


def test_scoped_revision_still_validates_unchanged_routes(construction):
    repo, plan = construction
    plan["routes"].append({"name": "visit", "origin": [12, 12], "spaces": ["isolated"]})
    baseline = Construction(repo, Plan.model_validate(plan))
    scope = ConstructionScope(name="Isolated room", regions=[{"z": 0, "rect": [12, 12, 16, 16]}])
    plan["fixtures"] = [{"terrain": "t_wall", "at": [12, 15]}]
    Construction(repo, Plan.model_validate(plan), revision=(baseline, scope))
    plan["fixtures"][0]["at"] = [12, 12]
    with pytest.raises(SpatialError, match="Route visit origin .* must be on clear floor"):
        Construction(repo, Plan.model_validate(plan), revision=(baseline, scope))


@pytest.mark.parametrize(("changes", "code", "detail"), [
    ({"from": [4, 4], "to": [5, 4]}, "opening", "existing boundary"),
    ({"axis": "ew"}, "opening", "crossing axis"),
    ({"connects": ["front", "isolated"]}, "opening", "declared sides"),
    ({"from": [4, 5], "to": [24, 5]}, "geometry", "outside"),
])
def test_construction_rejects_misplaced_openings(construction, changes, code, detail):
    repo, plan = construction
    plan["openings"][0].update(changes)
    with pytest.raises(SpatialError, match=detail) as exc:
        Construction(repo, Plan.model_validate(plan))
    assert exc.value.issue["code"] == code


def test_construction_infers_opening_faces_and_checks_them_in_revisions(construction):
    repo, plan = construction
    baseline = Construction(repo, Plan.model_validate(plan))
    del plan["openings"][0]["connects"]
    inferred = Construction(repo, Plan.model_validate(plan))
    assert inferred.opening_specs[0].connects == ("front", "inside")
    assert inferred.crossings == baseline.crossings
    scope = ConstructionScope(name="Through the threshold", regions=[{"z": 0, "rect": [4, 5, 5, 6]}])
    inferred.check_revision(baseline, scope)

    # Moving a space boundary can change the effective sides without editing the opening declaration.
    plan["spaces"][0]["name"] = "entry"
    plan["routes"][0]["connects"][0] = "entry"
    with pytest.raises(SpatialError, match="opening.*outside the editable region"):
        Construction(repo, Plan.model_validate(plan), revision=(inferred, scope))


@pytest.mark.parametrize("overlap", ["space", "opening", "fixture"])
def test_construction_rejects_overlapping_assignments(construction, overlap):
    repo, plan = construction
    if overlap == "space":
        plan["spaces"].append({"name": "duplicate floor area", "rect": [6, 2, 8, 4], "approach": [7, 2]})
    elif overlap == "opening":
        plan["openings"].append({**plan["openings"][0], "id": "duplicate opening span"})
    else:
        plan["fixtures"] = [{"terrain": "t_wall", "at": [4, 5]}]
    with pytest.raises(SpatialError, match="overlap"):
        Construction(repo, Plan.model_validate(plan))


def test_construction_checks_final_approaches_and_named_route_domain(construction):
    repo, plan = construction
    plan["fixtures"] = [{"terrain": "t_wall", "at": [5, 4]}]
    with pytest.raises(SpatialError, match="obstructed approach"):
        Construction(repo, Plan.model_validate(plan))
    plan["fixtures"].clear()
    plan["openings"].clear()
    with pytest.raises(SpatialError, match="No geometric route"):
        Construction(repo, Plan.model_validate(plan))


@pytest.mark.parametrize("cells", [[(5, 6)], [(x, 7) for x in range(3, 8)]])
def test_blocked_door_reports_local_moves_without_moving_furniture(construction, cells):
    repo, plan = construction
    plan["spaces"][1]["approach"] = [4, 8]
    plan["arrangements"] = [{"name": "desk", "space": "inside",
                             "anchors": cells, "parts": [{"asset": "f_desk", "at": [0, 0]}]}]
    with pytest.raises(SpatialError, match="Opening entry") as failure:
        Construction(repo, Plan.model_validate(plan))
    issue = failure.value.issue
    assert issue["opening"] == "entry"
    assert ("obstructed" if len(cells) == 1 else "cannot reach") in issue["message"]
    blocker = issue["blockers"][0]
    assert blocker["asset"] == "f_desk" and blocker["at"][:2] in cells
    assert blocker["move_options"]
    for x, y, z in blocker["move_options"]:
        assert z == 0 and (x, y) not in {(4, 4), (5, 4), (4, 6), (5, 6)}
        moved = deepcopy(plan)
        moved["arrangements"][0]["anchors"][cells.index(blocker["at"][:2])] = (x, y)
        Construction(repo, Plan.model_validate(moved))


def test_registration_reports_original_paint_indices_after_corrections():
    from server import direct_drawing

    drawing = direct_drawing.Drawing(title="Test", floors=[{"z": 0, "base": "t_floor", "tiles": [[0, 0]], "paint": [
        {"asset": "f_desk", "cells": [[1, 2]]}, {"asset": "f_desk", "cells": [[2, 2]]},
    ]}])
    rejected = {"corrections": [{"index": 0}, {"index": 1, "value": {"asset": "f_desk", "cells": [[3, 2, 4, 2]]}},
                                {"value": {"asset": "f_desk", "cells": [[4, 2]]}}]}
    blockers = [{"at": (x, 2, 0), "asset": "f_desk"} for x in (3, 4)]
    repairs = direct_drawing.paint_repairs(drawing, rejected, blockers)
    assert [(r["paint_index"], r["correction_index"]) for r in repairs] == [(1, 1), (None, 2)]
    assert repairs[0]["stroke"]["cells"] == [(3, 2, 4, 2)]


def test_registration_checks_new_overlaps_but_preserves_existing_cuts(construction):
    from server import direct_drawing

    repo, _ = construction
    drawing = direct_drawing.Drawing(title="Test", floors=[{"z": 0, "base": "t_floor", "tiles": [[0, 0]], "paint": [
        {"asset": "t_wall", "cells": [[2, 5, 8, 5]]},
        {"asset": "t_locked", "cells": [[4, 5]]},
    ]}])
    labels = direct_drawing.Registration(
        floors=[{"spaces": []}],
        access=[{"id": "entry", "mode": "pedestrian", "span": [4, 4], "space": "front"}],
        corrections=[{"index": 1, "value": {"asset": "t_floor", "cells": [[4, 5]]}}],
    )
    assert not direct_drawing.plan(repo, drawing, labels).floors[0].openings
    labels.corrections.append(direct_drawing.Correction(value={"asset": "t_paving", "cells": [[5, 4, 5, 5]]}))
    with pytest.raises(SpatialError) as collision:
        direct_drawing.plan(repo, drawing, labels)
    assert collision.value.issue["element"] == "correction 1"
    assert collision.value.issue["overwritten_element"] == "paint 0"


def test_construction_preserves_vehicular_width_not_just_path_connectivity(construction):
    repo, plan = construction
    plan["openings"][0]["terrain"] = "t_floor"
    plan["access"] = [{"id": "delivery", "mode": "vehicular", "span": [4, 5], "space": "front", "opening": "entry"}]
    draft = Construction(repo, Plan.model_validate(plan))
    (_, native), = draft.compile("test_delivery").values()
    terrain, special, _ = json.loads(native)
    assert terrain["access_openings"] == [{"side": "north", "range": [4, 5], "mode": "vehicular"}]
    assert "connections" not in special
    plan["fixtures"] = [{"terrain": "t_wall", "at": [5, 2]}]
    with pytest.raises(SpatialError, match="clear aligned lane"):
        Construction(repo, Plan.model_validate(plan))
    plan["access"][0]["mode"] = "pedestrian"
    Construction(repo, Plan.model_validate(plan))
    plan["access"].append({**plan["access"][0], "id": "second walk", "span": [5, 6]})
    with pytest.raises(SpatialError, match="overlaps another"):
        Construction(repo, Plan.model_validate(plan))


def test_open_space_access_compiles_and_round_trips_east_facing_span(construction):
    repo, plan = construction
    plan["spaces"][2].update(rect=[19, 12, 24, 16], approach=[21, 13])
    access = {"id": "driveway", "edge": "east", "mode": "vehicular", "span": [12, 15], "space": "isolated"}
    plan["access"] = [access]
    draft = Construction(repo, Plan.model_validate(plan))
    preview = draft.preview()
    assert preview["plan"]["access"] == [access]
    reloaded = Construction(repo, Plan.model_validate(preview["plan"]))
    (_, native), = reloaded.compile("test_open_driveway").values()
    terrain, special, mapgen = json.loads(native)
    assert terrain["access_openings"] == [{"side": "east", "range": [12, 15], "mode": "vehicular"}]
    assert "connections" not in special
    assert [[mapgen["object"]["terrain"][symbol] for symbol in row]
            for row in mapgen["object"]["rows"]] == preview["terrain"]


def test_open_space_vehicle_access_requires_clear_width_through_approach_depth(construction):
    repo, plan = construction
    plan["access"] = [{"id": "forecourt", "mode": "shared", "span": [3, 6], "space": "front"}]
    plan["fixtures"] = [{"terrain": "t_wall", "at": [6, 4]}]
    Construction(repo, Plan.model_validate(plan))  # Behind the approach depth.
    plan["fixtures"][0]["at"] = [6, 3]
    with pytest.raises(SpatialError, match=r"clear aligned strip at \(6, 3\)"):
        Construction(repo, Plan.model_validate(plan))
    plan["fixtures"].clear()
    plan["access"][0]["span"] = [4, 6]
    with pytest.raises(SpatialError, match="aligned with its span"):
        Construction(repo, Plan.model_validate(plan))


def test_open_pedestrian_access_keeps_opening_and_route_checks_independent(construction):
    repo, plan = construction
    access = {"id": "walk", "mode": "pedestrian", "span": [3, 6], "space": "front", "opening": None}
    plan["access"] = [access]
    plan["fixtures"] = [{"terrain": "t_wall", "at": [6, 3]}]
    Construction(repo, Plan.model_validate(plan))  # Pedestrians can go around the obstacle.
    access["span"] = [3, 7]
    with pytest.raises(SpatialError, match="full edge span"):
        Construction(repo, Plan.model_validate(plan))
    access.update(span=[3, 6], opening="entry", space="isolated")
    with pytest.raises(SpatialError, match="connected named space"):
        Construction(repo, Plan.model_validate(plan))
    access.update(opening=None, space="front")
    plan["openings"].clear()
    with pytest.raises(SpatialError, match="No geometric route from front to inside"):
        Construction(repo, Plan.model_validate(plan))


def fixture_arrangement(name, space, anchor, *parts, **options):
    return {"name": name, "space": space, "anchors": [anchor], "parts": list(parts), **options}


def test_furnishing_replays_rotated_runs_and_local_revisions(construction):
    repo, plan = construction
    plan["spaces"][2]["rect"] = [12, 1, 24, 24]
    plan["arrangements"] = [
        {"name": "repeated run", "space": "isolated", "anchors": [[17, 3], [21, 10]], "rotation": 90,
         "parts": [{"asset": "f_desk", "rect": [0, 0, 1, 2]}]},
        fixture_arrangement("individual placements", "isolated", [13, 15],
                            *({"asset": "f_chair", "at": [i % 6, i // 6]} for i in range(13))),
    ]
    before = Construction(repo, Plan.model_validate(plan)).preview()
    before_cells = {(x, y): f for y, row in enumerate(before["furniture"]) for x, f in enumerate(row) if f}
    run = {(x, y) for x in range(15, 18) for y in (3, 4)} | {
        (x, y) for x in range(19, 22) for y in (10, 11)
    }
    assert {p for p, f in before_cells.items() if f == "f_desk"} == run
    assert sum(f == "f_chair" for f in before_cells.values()) == 13

    before["plan"]["arrangements"][0]["anchors"][0] = [18, 3]
    after = Construction(repo, Plan.model_validate(before["plan"])).preview()
    assert after["terrain"] == before["terrain"]
    assert {(x, y) for y in range(24) for x in range(24)
            if before["furniture"][y][x] != after["furniture"][y][x]} == {(15, 3), (15, 4), (18, 3), (18, 4)}


def test_furnishing_validates_clear_routes_and_all_working_approaches(construction):
    repo, plan = construction
    plan["routes"] = [{"name": "customer", "origin": [3, 0], "spaces": ["front", "inside"]}]
    plan["arrangements"] = [
        fixture_arrangement("desk", "inside", [6, 7], {"asset": "f_desk", "at": [0, 0]},
                            approaches=[{"at": [-1, 0], "purpose": "use desk", "route": "customer"}]),
    ]
    Construction(repo, Plan.model_validate(plan))
    for late, message in (
        (fixture_arrangement("seats across entrance", "front", [3, 2], {"asset": "f_chair", "rect": [0, 0, 3, 0]}),
         "on clear floor"),
        (fixture_arrangement("chair at desk", "inside", [5, 7], {"asset": "f_chair", "at": [0, 0]}),
         "working approach .* obstructed"),
        (fixture_arrangement("second desk", "inside", [6, 7], {"asset": "f_desk", "at": [0, 0]}),
         "overlaps furniture"),
    ):
        with pytest.raises(SpatialError, match=message):
            Construction(repo, Plan.model_validate({**plan, "arrangements": [*plan["arrangements"], late]}))

    plan["arrangements"][0]["approaches"][0]["at"] = [-2, 0]
    with pytest.raises(SpatialError, match="not adjacent"):
        Construction(repo, Plan.model_validate(plan))


@pytest.mark.parametrize(("at", "message"), [
    ([4, 2], "reserved"),
    ([2, 1], "outside the editable space"),
    ([4, 1], "incompatible with placement"),
])
def test_furnishing_rejects_reserved_or_incompatible_tiles(construction, at, message):
    repo, plan = construction
    plan["reserves"] = [[4, 2]]
    plan["areas"].append({"terrain": "t_wall", "rect": [4, 1, 5, 2]})
    plan["arrangements"] = [fixture_arrangement("chair", "front", at, {"asset": "f_chair", "at": [0, 0]})]
    with pytest.raises(SpatialError, match=message):
        Construction(repo, Plan.model_validate(plan))


def test_native_furnishing_is_compiled_once_without_a_static_copy(tmp_path):
    repo = fixture_repo(tmp_path, [
        {"type": "furniture", "id": "f_toilet", "name": "toilet", "move_cost_mod": -1},
        {"type": "furniture", "id": "f_vending_reinforced", "name": "vending", "move_cost_mod": -1},
        {"type": "item_group", "id": "test_vending"},
        {"type": "furniture", "id": "f_sign", "name": "sign", "move_cost_mod": 0},
        {"type": "furniture", "id": "f_test_crop", "name": "crop", "flags": ["PLANT"], "move_cost_mod": 0},
        {"type": "COMESTIBLE", "id": "test_seed", "seed_data": {"fruit": "test_fruit"}},
    ])
    plan = Plan.model_validate({
        "title": "Fixture compilation", "base": "t_floor",
        "spaces": [{"name": "test room", "rect": [0, 0, 5, 5], "approach": [0, 0]}],
        "arrangements": [
            fixture_arrangement("wet fixture", "test room", [1, 1],
                                {"asset": "f_toilet", "at": [0, 0], "native": {"kind": "toilet", "amount": 12}}),
            fixture_arrangement("vending fixture", "test room", [2, 1],
                                {"asset": "f_vending_reinforced", "at": [0, 0],
                                 "native": {"kind": "vending", "item_group": "test_vending", "reinforced": True,
                                            "allow_restricted": True}}),
            fixture_arrangement("crop", "test room", [4, 1], {"asset": "f_test_crop", "at": [0, 0],
                                                              "native": {"kind": "plant", "seed": "test_seed"}}),
            fixture_arrangement("notice", "test room", [3, 3],
                                {"asset": "f_sign", "at": [0, 0],
                                 "native": {"kind": "sign", "signage": "Close valve before servicing."}}),
            fixture_arrangement("dry fixture", "test room", [3, 1], {"asset": "f_toilet", "at": [0, 0]}),
        ],
    })
    draft = Construction(repo, plan)
    (_, native), = draft.compile("test_explicit_fixtures").values()
    compiled = json.loads(native)[-1]["object"]
    preview = draft.preview()
    assert preview["furniture"][1][1:4] == ["f_toilet", "f_vending_reinforced", "f_toilet"]
    assert preview["summary"]["spaces"]["test room"]["population"]["native_fixture_stock"] == [
        {"at": (2, 1, 0), "item_group": "test_vending", "expected_successful_rolls_at_default_rate": None},
    ]
    assert compiled["sealed_item"] == {compiled["rows"][1][4]: {
        "furniture": "f_test_crop", "item": {"item": "test_seed"},
    }}
    assert compiled["rows"][1][4] not in compiled["furniture"]
    plan.arrangements[2].parts[0].native = None
    with pytest.raises(SpatialError, match="needs native"):
        Construction(repo, plan)
    assert compiled["place_signs"] == [{"x": 3, "y": 3, "signage": "Close valve before servicing."}]
    assert compiled["rows"][3][3] not in compiled["furniture"]
    assert compiled["place_toilets"] == [{"x": 1, "y": 1, "amount": 12}]
    assert compiled["place_vendingmachines"] == [{"x": 2, "y": 1, "item_group": "test_vending", "reinforced": True}]
    assert [compiled["furniture"].get(c) for c in compiled["rows"][1][1:4]] == [None, None, "f_toilet"]


@pytest.fixture
def population(designed_site):
    repo, plan = designed_site
    (repo.root / "data/json/population.json").write_text(json.dumps([
        {"type": "GENERIC", "id": "test_note"},
        {"type": "furniture", "id": "f_rack", "name": "rack", "flags": ["PLACE_ITEM"], "move_cost_mod": -1},
        {"type": "location_difficulty", "id": "test_high", "rank": 2, "additional_population": [0, 6],
         "primary_reward_tier": "useful", "guaranteed_hostiles": True, "encounter_types": ["group", "exact"]},
    ]))
    repo.refresh()
    plan["difficulty"] = "test_high"
    plan["spaces"][2]["approach"] = [14, 12]
    plan["spaces"][2]["activities"] = ["test_service"]
    plan["arrangements"] = [
        {"name": "paired desks", "space": "isolated", "anchors": [[12, 14], [14, 14]], "rotation": 90,
         "parts": [{"asset": "f_desk", "rect": [0, -1, 1, -1]}, {"asset": "f_chair", "at": [0, 0]}]},
    ]
    plan["population"] = {
        "stock": [{"furnishing": "paired desks", "asset": "f_desk", "item_group": "test_stock",
                   "chance": 70, "repeat": 2, "each": False}],
        "items": [{"item": "test_note", "at": [13, 14]}],
        "encounters": [{"space": "inside", "rect": [6, 8, 7, 9], "chance": 60, "group": "GROUP_TEST",
                        "population": [1, 4]},
                       {"space": "isolated", "at": [12, 12], "monster": "mon_test"}],
    }
    return repo, plan


def test_encounter_options_rank_page_and_explain_existing_allowance(population):
    repo, plan = population
    groups = [{"type": "monstergroup", "name": f"GROUP_COMMON_{i}", "//design": {
            "uses": ["encounter"], "activities": [], "contexts": ["industrial"],
            "minimum_difficulty": "test_difficulty", "placement": "normal",
        }} for i in range(7)]
    groups.append({"type": "monstergroup", "name": "GROUP_WRONG_ACTIVITY", "//design": {
        "uses": ["encounter"], "activities": ["test_support"], "contexts": ["industrial"],
        "minimum_difficulty": "test_difficulty", "placement": "normal",
    }})
    (repo.root / "data/json/encounter_test.json").write_text(json.dumps(groups))
    repo.refresh()
    site = Construction(repo, Plan.model_validate(plan))
    choices = design_evidence.Choices.for_site(site)
    first = choices.encounter_options(site, ["inside"], group="GROUP_WRONG_ACTIVITY")["inside"]
    assert first["eligible_count"] == 8
    assert first["remaining"] == [{"omt": (0, 0, 0), "remaining_maximum": 1}]
    assert first["matches"][0]["id"] == "GROUP_TEST"
    assert first["next_offset"] == 6
    assert "activity" in first["group_lookup"]["exclusion"]
    last = choices.encounter_options(site, ["inside"], offset=first["next_offset"])["inside"]
    assert [row["id"] for row in last["matches"]] == ["GROUP_COMMON_5", "GROUP_COMMON_6"]
    assert last["next_offset"] is None
    assert choices.design_coverage()["defining_encounters"]["test_service"]["specialized_count"] == 1
    plan["population"]["encounters"][0]["group"] = "GROUP_WRONG_ACTIVITY"
    with pytest.raises(SpatialError, match="group has no matching activity"):
        Construction(repo, Plan.model_validate(plan))


def test_native_review_aggregates_coverage_reward_categories_and_spawn_sources(population):
    repo, plan = population
    (repo.root / "data/json/review_items_test.json").write_text(json.dumps([
        {"type": "GENERIC", "id": "test_signature", "//design": {
            "activities": ["test_service"], "reward_tier": "useful",
        }},
        {"type": "GENERIC", "id": "test_clutter", "//design": {"roles": ["clutter"]}},
    ]))
    repo.refresh()
    plan["population"]["items"].append({"item": "test_signature", "at": [14, 13], "primary_reward": True})
    site = Construction(repo, Plan.model_validate(plan))
    tiles = [
        {"position": point, "terrain": tile.terrain, "furniture": tile.furniture or "f_null",
         "passable": site.walkable(point)}
        for point, tile in site.sketch.cells.items()
    ]
    samples = [
        {"generation": {"seed": seed, "rotation": 0, "origin": [0, 0, 0], "runtime": "content-only"},
         "floors": [{"z": 0, "tiles": tiles}],
         "items": [{"id": "test_clutter", "position": [13, 13, 0], "count": seed},
                   *([{"id": "test_signature", "position": [14, 13, 0]}] if seed == 5 else [])]}
        for seed in range(1, 6)
    ]
    samples[0]["deferred_spawns"] = [
        {"position": [12, 12, 0], "id": "mon_test"},
        {"position": [13, 13, 0], "id": "mon_test", "group": "GROUP_TEST"},
        {"position": [7, 8, 0], "id": "mon_test", "group": "GROUP_TEST"},
    ]
    samples[1]["deferred_spawns"] = []
    evidence, capture = site.validate_native("test_generated", {}, samples=samples)
    assert len(evidence) == len(samples)
    assert capture["generation"] == samples[0]["generation"]
    review = capture["review_samples"]
    assert len(review["samples"]) == 5 and review["coverage"]["deferred_spawns"] == [0, 1]
    assert review["coverage"]["monsters"] == []
    room = review["rooms"]["isolated"]
    assert room["loot"]["clutter"]["total"] == {"samples": 5, "present": 5, "min": 1, "max": 5, "mean": 3}
    assert room["signature_rewards"][0]["matching_items_at_target"]["present"] == 1
    assert room["observed_deferred_spawns"]["total"]["present"] == 1
    assert room["observed_live_monsters"]["total"]["max"] is None
    assert set(room["spawn_source"]["sources"]) == {"authored", "site_allocation"}
    assert review["rooms"]["inside"]["spawn_source"]["sources"]["ambiguous"]["present"] == 1


def test_population_compiles_editable_operations_without_changing_construction(population):
    repo, plan = population
    draft = Construction(repo, Plan.model_validate(plan))
    (_, native), = draft.compile("test_populated_site").values()
    obj = json.loads(native)[-1]["object"]
    baseline = Construction(repo, Plan.model_validate({**plan, "population": {}})).preview()
    preview = draft.preview()
    assert preview["terrain"] == baseline["terrain"]
    assert preview["furniture"] == baseline["furniture"]
    assert obj["place_items"] == [
        {"item": "test_stock", "x": x, "y": [14, 15], "chance": 70, "repeat": 2} for x in (13, 15)
    ]
    assert obj["place_item"] == [{"item": "test_note", "x": 13, "y": 14, "chance": 100}]
    assert obj["place_monster"] == [
        {"monster": "mon_test", "x": 12, "y": 12, "chance": 100, "one_or_none": True,
         "location_difficulty": "test_high", "reserved_population": 4},
    ]
    assert obj["place_monsters"] == [
        {"monster": "GROUP_TEST", "x": [6, 7], "y": [8, 9], "chance": 60, "population": [1, 4],
         "location_difficulty": "test_high", "reserved_population": 0},
        {"monster": "GROUP_TEST", "x": [0, 23], "y": [0, 23],
         "location_difficulty": "test_high", "reserved_population": 5},
    ]

    preview["plan"]["arrangements"][0]["anchors"][0] = [12, 12]
    preview["plan"]["population"]["stock"][0]["each"] = True
    preview["plan"]["population"]["items"][0]["guaranteed"] = True
    with pytest.raises(SpatialError, match="obstructed"):
        Construction(repo, Plan.model_validate(preview["plan"]))
    preview["plan"]["population"]["encounters"].pop()
    revised = Construction(repo, Plan.model_validate(preview["plan"]))
    (_, native), = revised.compile("test_revised_population").values()
    obj = json.loads(native)[-1]["object"]
    assert {(p["x"], p["y"]) for p in obj["place_items"]} == {(13, 12), (13, 13), (15, 14), (15, 15)}
    assert obj["place_item"] == [{"item": "test_note", "x": 13, "y": 14, "chance": 100, "guaranteed": True}]
    preview["plan"]["population"]["items"][0]["chance"] = 50
    with pytest.raises(ValueError, match="100% chance"):
        Plan.model_validate(preview["plan"])


def test_group_encounter_requires_a_design_contract(population):
    repo, plan = population
    del plan["location_function"], plan["difficulty"]
    with pytest.raises(SpatialError, match="group encounter needs a location function and difficulty"):
        Construction(repo, Plan.model_validate(plan))


@pytest.mark.parametrize(("each", "targets", "expected"), [(False, 2, 2.8), (True, 4, 5.6)])
def test_construction_summary_partitions_resolved_population(population, each, targets, expected):
    repo, plan = population
    plan["population"]["stock"][0]["each"] = each
    plan["population"]["items"].append({"item": "test_note", "at": [16, 14], "chance": 35})
    plan["routes"].append({"name": "staff", "origin": [14, 12], "spaces": ["isolated"]})
    plan["arrangements"][0]["approaches"] = [{"at": [-1, -1], "purpose": "use desk", "route": "staff"}]
    plan["reserves"] = [[13, 13], [14, 12], [13, 13]]
    summary = Construction(repo, Plan.model_validate(plan)).preview()["summary"]
    isolated = summary["spaces"]["isolated"]
    assert isolated["squares"] == {
        "usable_before_furnishing": 16, "furnished": 6, "remaining_clear": 10,
        "reserved": 2, "encounter_excluded_clear": 2,
    }
    assert isolated["arrangements"] == [{"name": "paired desks", "instances": 2}]
    assert [(a["at"], a["encounter_excluded"]) for a in isolated["working_approaches"]] == [
        ((13, 13, 0), True), ((15, 13, 0), False),
    ]
    stock, = isolated["population"]["stock"]
    assert (stock["item_group"], stock["targets"], stock["expected_successful_rolls_at_default_rate"]) == (
        "test_stock", targets, expected,
    )
    assert isolated["population"]["exact_items"] == [
        {"item": "test_note", "at": (13, 14, 0), "chance": 100, "guaranteed": False},
    ]
    assert summary["unassigned"]["population"]["exact_items"] == [
        {"item": "test_note", "at": (16, 14, 0), "chance": 35, "guaranteed": False},
    ]
    assert len(summary["location"]["population"]["exact_items"]) == 2
    group, direct = summary["location"]["population"]["encounters"]
    assert group == {"group": "GROUP_TEST", "chance": 60, "x": [6, 7], "y": [8, 9], "z": 0,
                     "population": (1, 4), "expected_spawn_requests_at_default_density": 1.5}
    assert direct == {"monster": "mon_test", "chance": 100, "x": 12, "y": 12, "z": 0,
                      "expected_spawn_requests_at_default_density": 1}


@pytest.mark.parametrize(("edit", "label", "position"), [
    ("move item out", "exact item 'test_note'", (16, 14, 0)),
    ("move item in", "exact item 'test_note'", (16, 14, 0)),
    ("delete item", "exact item 'test_note'", (16, 14, 0)),
    ("stock chance", "stock for 'paired desks'", (15, 14, 0)),
    ("encounter chance", "encounter in 'inside'", (7, 8, 0)),
    ("move furniture", "arrangement 'paired desks'", (14, 14, 0)),
])
def test_scope_checks_previous_and_proposed_placement_footprints(population, edit, label, position):
    repo, plan = population
    if edit in {"move item in", "delete item"}:
        plan["population"]["items"][0]["at"] = [16, 14]
    baseline = Construction(repo, Plan.model_validate(plan))
    scope = ConstructionScope(name="Placement revision", regions=[
        {"z": 0, "rect": [12, 12, 14, 16]}, {"z": 0, "rect": [6, 8, 7, 10]},
    ])
    if edit == "move item out":
        plan["population"]["items"][0]["at"] = [16, 14]
    elif edit == "move item in":
        plan["population"]["items"][0]["at"] = [13, 14]
    elif edit == "delete item":
        plan["population"]["items"].clear()
    elif edit == "stock chance":
        plan["population"]["stock"][0]["chance"] = 30
    elif edit == "encounter chance":
        plan["population"]["encounters"][0]["chance"] = 35
    else:
        plan["arrangements"][0]["anchors"][0] = [12, 13]
    candidate = Construction(repo, Plan.model_validate(plan))
    with pytest.raises(SpatialError, match=label) as error:
        candidate.check_revision(baseline, scope)
    assert error.value.issue["position"] == position


def test_per_instance_stock_target_cannot_cover_a_gap_or_different_asset(population):
    repo, plan = population
    plan["arrangements"][0]["parts"].append({"asset": "f_desk", "at": [1, 0]})
    stock = plan["population"]["stock"][0]
    with pytest.raises(SpatialError, match="nonrectangular"):
        Construction(repo, Plan.model_validate(plan))
    stock["target"] = [0, -1, 1, 0]
    with pytest.raises(SpatialError, match="includes cells without"):
        Construction(repo, Plan.model_validate(plan))
    stock["target"] = [1, -1, 1, 0]
    draft = Construction(repo, Plan.model_validate(plan))
    (_, native), = draft.compile("test_stock_subset").values()
    assert json.loads(native)[-1]["object"]["place_items"] == [
        {"item": "test_stock", "x": [x, x + 1], "y": 15, "chance": 70, "repeat": 2} for x in (12, 14)
    ]
    del stock["target"]
    stock["at"] = [15, 15]
    draft = Construction(repo, Plan.model_validate(plan))
    (_, native), = draft.compile("test_stock_subset").values()
    assert json.loads(native)[-1]["object"]["place_items"] == [
        {"item": "test_stock", "x": 15, "y": 15, "chance": 70, "repeat": 2},
    ]
    stock["at"] = [15, 13]
    with pytest.raises(SpatialError, match="has no f_desk at"):
        Construction(repo, Plan.model_validate(plan))


@pytest.mark.parametrize(("field", "change", "error"), [
    ("stock", {"item_group": "missing"}, "Unknown stocking item group"),
    ("stock", {"asset": "f_chair"}, "not a stock surface"),
    ("stock", {"asset": "f_rack"}, "selects no furniture"),
    ("stock", {}, "Duplicate stock claim"),
    ("encounters", {"rect": [12, 14, 13, 14], "space": "isolated"}, "obstructed"),
    ("encounters", {"rect": [7, 8, 8, 8]}, "outside space 'inside'"),
    ("encounters", {"rect": [4, 5, 5, 6]}, "reserved"),
    ("encounters", {"rect": [6, 8, 6, 8]}, "overlap"),
    ("encounters", {"group": "GROUP_MISSING"}, "Unknown monster group"),
])
def test_population_rejects_invalid_selections_and_candidates(population, field, change, error):
    repo, plan = population
    original = plan["population"][field]
    if not change or error == "overlap":
        original.append({**original[0], **change})
    else:
        original[0].update(change)
    with pytest.raises(SpatialError, match=error):
        Construction(repo, Plan.model_validate(plan))


def test_encounter_avoids_clear_vehicle_access(population):
    repo, plan = population
    plan["access"] = [{"id": "delivery", "space": "front", "span": [3, 5], "mode": "shared"}]
    plan["population"]["encounters"] = [{"space": "front", "at": [4, 2], "monster": "mon_test"}]
    with pytest.raises(SpatialError, match="reserved"):
        Construction(repo, Plan.model_validate(plan))


@pytest.fixture
def multi_level(tmp_path):
    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_wall", "name": "wall", "move_cost": 0},
        {"type": "terrain", "id": "t_open_air", "name": "open air", "move_cost": 2, "flags": ["NO_FLOOR"]},
        {"type": "terrain", "id": "t_up", "name": "up", "move_cost": 2, "flags": ["GOES_UP"]},
        {"type": "terrain", "id": "t_down", "name": "down", "move_cost": 2, "flags": ["GOES_DOWN"]},
        {"type": "furniture", "id": "f_toilet", "name": "toilet", "move_cost_mod": -1},
        {"type": "item_group", "id": "test_stock"},
        {"type": "GENERIC", "id": "test_note"},
        {"type": "MONSTER", "id": "mon_test"},
    ])
    return repo, {
        "title": "Offset basement and sparse roof", "floors": [
            {"z": -1, "tiles": [[1, 0]], "base": "t_floor",
             "spaces": [{"name": "cellar", "rect": [24, 0, 48, 24], "approach": [27, 10]}]},
            {"z": 0, "tiles": [[0, 0], [1, 0]], "base": "t_floor",
             "spaces": [{"name": "hall", "rect": [0, 0, 48, 15], "approach": [2, 3]},
                        {"name": "rear", "rect": [0, 16, 48, 24], "approach": [44, 18]}],
             "boundaries": [{"from": [0, 15], "to": [47, 15], "terrain": "t_wall"}],
             "openings": [{"id": "rear_entry", "from": [23, 15], "to": [24, 15], "terrain": "t_floor",
                           "axis": "ns", "connects": ["hall", "rear"]}]},
            {"z": 1, "tiles": [[0, 0], [0, 1], [1, 1]], "base": "t_open_air",
             "areas": [{"rect": [0, 12, 24, 48], "terrain": "t_floor"}]},
        ],
        "stairs": [{"lower": [30, 10, -1], "upper": [30, 10, 0], "up": "t_up", "down": "t_down",
                    "connects": ["cellar", "hall"]}],
        "routes": [{"name": "delivery", "origin": [27, 10, -1], "spaces": ["cellar", "hall", "rear"]}],
        "access": [{"id": "front", "edge": "north", "omt": [0, 0], "span": [21, 27], "space": "hall",
                    "mode": "pedestrian"}],
        "arrangements": [
            fixture_arrangement("display", "hall", [22, 6], {"asset": "f_desk", "rect": [0, 0, 3, 0]}),
            fixture_arrangement("toilet", "cellar", [34, 15], {
                "asset": "f_toilet", "at": [0, 0], "native": {"kind": "toilet", "amount": 12},
            }),
        ],
        "population": {
            "stock": [{"furnishing": "display", "asset": "f_desk", "item_group": "test_stock"}],
            "items": [{"at": [26, 16, -1], "item": "test_note"}],
            "encounters": [{"space": "cellar", "rect": [33, 7, 34, 8], "monster": "mon_test"}],
        },
    }


def test_multi_level_compiles_rectangles_and_sparse_footprints_in_location_coordinates(multi_level):
    repo, plan = multi_level
    draft = Construction(repo, Plan.model_validate(plan))
    preview = draft.preview()
    cellar, ground, roof = preview["floors"]
    assert cellar["origin"] == (24, 0)
    assert cellar["terrain"][10][6] == "t_up" and ground["terrain"][10][30] == "t_down"
    assert roof["terrain"][0][24] is None
    assert roof["terrain"][0][0] == "t_open_air"
    assert ground["terrain"][15][22:26] == ["t_wall", "t_floor", "t_floor", "t_wall"]
    assert ground["furniture"][6][22:26] == ["f_desk"] * 4
    assert draft.approaches["rear"] in draft.named_reach["delivery"]
    summary = preview["summary"]
    assert summary["spaces"]["cellar"]["z"] == -1
    assert summary["spaces"]["cellar"]["population"]["exact_items"][0]["at"] == (26, 16, -1)
    assert summary["spaces"]["hall"]["squares"]["remaining_clear"] == 716
    assert summary["spaces"]["rear"]["squares"]["remaining_clear"] == 384
    assert summary["unassigned"]["squares"]["remaining_clear"] == 864
    assert summary["location"]["squares"]["usable_before_furnishing"] == 2544
    assert summary["location"]["squares"]["furnished"] == 5

    (path, (_, raw)), = draft.compile("test_multi_level").items()
    entries = json.loads(raw)
    special = next(e for e in entries if e["type"] == "overmap_special")
    assert {tuple(e["point"]) for e in special["overmaps"]} == {
        (1, 0, -1), (0, 0, 0), (1, 0, 0), (0, 0, 1), (0, 1, 1), (1, 1, 1),
    }
    overmaps = {ident: e.get("access_openings") for e in entries if e["type"] == "overmap_terrain" for ident in e["id"]}
    assert overmaps["test_multi_level_z0_0_0"] == [{"side": "north", "range": [21, 23], "mode": "pedestrian"}]
    assert overmaps["test_multi_level_z0_1_0"] == [{"side": "north", "range": [0, 3], "mode": "pedestrian"}]
    basement, store, *roof_maps = [e for e in entries if e["type"] == "mapgen"]
    assert len(roof_maps) == 3 and all(len(e["object"]["rows"]) == 24 for e in roof_maps)
    assert basement["object"]["place_toilets"] == [{"x": 10, "y": 15, "amount": 12}]
    assert basement["object"]["place_item"] == [{"x": 2, "y": 16, "item": "test_note", "chance": 100}]
    assert basement["object"]["place_monster"][0]["x"] == [9, 10]
    assert len(store["object"]["rows"][0]) == 48
    assert [(s["x"], s["y"]) for s in store["object"]["place_items"]] == [(x, 6) for x in range(22, 26)]

    path.write_bytes(raw)
    repo.refresh()
    for z, origins in ((-1, {(24, 0)}), (0, {(0, 0)}), (1, {(0, 0), (0, 24), (24, 24)})):
        floor = location(repo, "test_multi_level", z)
        assert not floor["warnings"]
        assert {(s["x"], s["y"]) for s in floor["segments"]} == origins


def test_dense_rectangular_floor_splits_symbols_and_localizes_stock(multi_level):
    repo, plan = multi_level
    site = Construction(repo, Plan.model_validate(plan))
    for n in range(96):
        site.sketch.cells[n % 48, n // 48, 0] = Tile(terrain=f"t_test_{n}")

    (_, raw), = site.compile("test_dense").values()
    west, east = [e["object"] for e in json.loads(raw)
                  if e["type"] == "mapgen" and e["om_terrain"][0][0].startswith("test_dense_z0_")]
    assert west["terrain"][west["rows"][1][1]] == "t_test_49"
    assert east["terrain"][east["rows"][1][1]] == "t_test_73"
    assert [s["x"] for s in west["place_items"]] == [22, 23]
    assert [s["x"] for s in east["place_items"]] == [0, 1]


def test_multi_level_surface_limit_applies_to_each_floor(multi_level):
    repo, plan = multi_level
    plan["floors"][1]["areas"] = [
        {"rect": [x, y, x + 1, y + 1], "terrain": "t_floor"} for y in range(8) for x in range(16)
    ]
    architecture = Construction(repo, Plan.model_validate(plan)).architecture
    assert len(architecture.surfaces) == 129  # Full ground allowance plus the roof's surface.
    data = architecture.model_dump()
    data["surfaces"][-1]["z"] = 0
    with pytest.raises(ValueError, match="128 surfaces on floor 0"):
        Architecture.model_validate(data)


def test_scope_accepts_internal_stair_and_native_fixture_revisions_across_levels(multi_level):
    repo, original = multi_level
    baseline = Construction(repo, Plan.model_validate(original))
    plan = deepcopy(original)
    plan["stairs"][0].update(lower=[31, 10, -1], upper=[31, 10, 0])
    plan["arrangements"][1]["parts"][0]["native"]["amount"] = 24
    candidate = Construction(repo, Plan.model_validate(plan))
    cellar = {"z": -1, "rect": [24, 0, 48, 24]}
    hall = {"z": 0, "rect": [0, 0, 48, 15]}
    scope = ConstructionScope(name="Hall and cellar", regions=[cellar, hall])
    candidate.check_revision(baseline, scope)
    with pytest.raises(SpatialError, match="stairs"):
        candidate.check_revision(baseline, ConstructionScope(name="Hall only", regions=[hall]))

    plan["floors"][2]["tiles"].append([1, 0])
    with pytest.raises(SpatialError, match=r"occupied overmap tile at \(1, 0, 1\)"):
        Construction(repo, Plan.model_validate(plan)).check_revision(baseline, scope)


def test_stocking_across_a_seam_requires_an_explicit_single_tile_target(multi_level):
    repo, plan = multi_level
    stock = plan["population"]["stock"][0]
    stock["each"] = False
    with pytest.raises(SpatialError, match="crosses an overmap-tile seam"):
        Construction(repo, Plan.model_validate(plan))
    stock["target"] = [2, 0, 3, 0]
    draft = Construction(repo, Plan.model_validate(plan))
    assert [(p, v["x"]) for p, k, v in draft.population_objects if k == "place_items"] == [
        ((24, 6, 0), [24, 25]),
    ]


@pytest.mark.parametrize(("problem", "error"), [
    ("frontage", "internal seam"),
    ("encounter", "crosses an overmap-tile seam"),
    ("stair alignment", "do not align"),
    ("stair capability", "GOES_UP"),
    ("stair landing", "is reserved"),
    ("unowned area", "outside the editable area"),
    ("disconnected floor", "cannot reach cellar"),
])
def test_multi_level_rejects_invalid_geometry_and_native_placements(multi_level, problem, error):
    repo, plan = multi_level
    if problem == "frontage":
        plan["access"][0].update(edge="east", span=[0, 1])
    elif problem == "encounter":
        plan["population"]["encounters"] = [{"space": "hall", "rect": [23, 7, 24, 8], "monster": "mon_test"}]
    elif problem == "stair alignment":
        plan["stairs"][0]["lower"][0] += 1
    elif problem == "stair capability":
        plan["stairs"][0]["up"] = "t_floor"
    elif problem == "stair landing":
        plan["arrangements"].append(
            fixture_arrangement("blocked landing", "cellar", [30, 11], {"asset": "f_chair", "at": [0, 0]}),
        )
    elif problem == "unowned area":
        plan["floors"][2]["areas"].append({"rect": [23, 0, 25, 1], "terrain": "t_floor"})
    elif problem == "disconnected floor":
        plan["stairs"] = []
        plan["routes"][0]["origin"] = [2, 3]
    with pytest.raises(SpatialError, match=error):
        Construction(repo, Plan.model_validate(plan))


def furnishing(name, anchor):
    return Arrangement(name=f"{name} workstation", region=name, purpose="sorting parts", anchor=anchor,
                       objects=[Object(name="bench", kind="furniture", asset="f_desk", offset=None)],
                       constraints=[])


def test_geometry_and_composition_respect_protected_cells(tmp_path):
    sketch = Sketch(fixture_repo(tmp_path))
    arch = layout()
    sketch.architecture(arch)
    assert polygon([(1, 1), (5, 1), (5, 2), (2, 2), (2, 5), (1, 5)]) == {
        (1, 1), (2, 1), (3, 1), (4, 1), (1, 2), (1, 3), (1, 4),
    }
    with pytest.raises(SpatialError, match="crosses"):
        polygon([(1, 1), (5, 1), (5, 4), (2, 4), (2, 0), (1, 0)])
    with pytest.raises(SpatialError, match="No admissible placement"):
        sketch.compose(furnishing("stock", (24, 4)), arch, None, lambda: False)
    result = sketch.compose(furnishing("stock", (24, 5)), arch, None, lambda: False)
    assert result.placed[0].at == (24, 5, 0)


def test_arrangement_enforces_hard_adjacency_and_keeps_approaches_clear(tmp_path):
    sketch = Sketch(fixture_repo(tmp_path))
    arch = layout()
    sketch.architecture(arch)
    arrangement = furnishing("stock", (18, 6)).model_copy(update={
        "objects": [Object(name="bench", kind="furniture", asset="f_desk", offset=(0, 0)),
                    Object(name="shelf", kind="furniture", asset="f_desk", offset=(1, 0))],
        "constraints": [Constraint(subject="bench", relation="adjacent_to", target="shelf", distance=1, required=True),
                        Constraint(subject="bench", relation="accessible_approach", target=None,
                                   distance=2, required=True)],
    })
    result = sketch.compose(arrangement, arch, None, lambda: False)
    assert len(result.clearances) == 2
    assert abs(result.placed[0].at[0] - result.placed[1].at[0]) + abs(
        result.placed[0].at[1] - result.placed[1].at[1]) == 1
    approach = result.clearances[0][:2]
    with pytest.raises(SpatialError, match="No admissible placement"):
        sketch.compose(furnishing("stock", approach), arch, None, lambda: False)


def test_preserved_layout_keeps_each_existing_route_without_joining_locked_areas(tmp_path):
    repo = fixture_repo(tmp_path)
    base = {(x, 0, 0): Tile(terrain="t_floor") for x in (0, 1, 2, 4, 5, 6)}
    architecture = Architecture(
        floors=[], regions=[], surfaces=[], entries=[(0, 0, 0)], reserves=[(2, 0, 0), (4, 0, 0), (6, 0, 0)],
        stairs=[], road=None,
    )
    sketch = Sketch(repo, base)
    sketch.architecture(architecture)
    sketch.check_routes(architecture)
    with pytest.raises(SpatialError, match="cannot be reached"):
        sketch.check_routes(architecture, extra_blocked=[(5, 0, 0)])


@asynccontextmanager
async def provider():
    yield object()


def test_prompt_only_redevelopment_infers_and_enforces_scope(tmp_path):
    asyncio.run(check_inferred_redevelopment(tmp_path))


async def check_inferred_redevelopment(tmp_path):
    repo = fixture_repo(tmp_path)
    source = tmp_path / "data/json/mapgen/workshop.json"
    source.write_text(json.dumps([
        {"type": "overmap_terrain", "id": "workshop_ground"},
        {"type": "overmap_special", "id": "workshop_site",
         "overmaps": [{"point": [0, 0, 0], "overmap": "workshop_ground"}]},
        {"type": "mapgen", "method": "json", "om_terrain": "workshop_ground",
         "object": {"rows": ["." * 24] * 24, "terrain": {".": "t_floor"}}},
    ]))
    original = source.read_bytes()
    repo.refresh()
    target = Target(id="workshop_site", z=0, bounds=(4, 4, 9, 9))
    intent = Intent(content_id=None, target=target, references=[], rationale="Furnish the stock room only.",
                    clarification=None)
    responses = {
        "intent": [intent.model_copy(update={"target": target.model_copy(update={"bounds": (-1, 4, 9, 9)})}),
                   intent],
        "concept": [Concept(title="Workshop stock room", history="Parts storage.", experience="Find components.",
                            requirements=["Keep the architecture intact."])],
        "architecture": [Architecture(floors=[], regions=[region("stock", rect(4, 4, 10, 10), (4, 4))],
                                      surfaces=[], entries=[], reserves=[], stairs=[], road=None)],
        "furnishing": [Furnishing(arrangements=[furnishing("stock", (6, 6))])],
        "storytelling": [Population(placements=[])],
        "gameplay": [Population(placements=[])],
        "review": [Review(findings=[])],
    }

    async def decide(_client, _repo, stage, _model, context, _sketch, _budget):
        if stage == "intent" and len(responses[stage]) == 1:
            assert context["issues"][0]["code"] == "intent"
        if stage == "architecture":
            assert context["scope"]["target"]["bounds"] == target.bounds
        return responses[stage].pop(0)

    def validate(repo, _draft, outputs, _cancelled):
        assert source.read_bytes() == original
        assert set(outputs) == {source}
        return fingerprint(repo.root), ["Test validation evidence."]

    engine = Generation(repo, provider=provider, decide=decide, validate=validate)
    draft = engine.start(Start(brief="Furnish the stock room in the workshop site.", provider_consent=True),
                         semantic=False)
    assert draft["stage"] == "intent"
    await engine.runs[draft["id"]].task
    generated = engine.load(draft["id"])
    assert generated.status == "ready", generated.issues
    assert generated.target == target
    assert generated.summary()["approach"] == intent.rationale
    with pytest.raises(ValueError, match="Confirm"):
        engine.save(generated.id, Acceptance(version=generated.version))
    engine.save(generated.id, Acceptance(version=generated.version, confirm_source=True))
    cells = repo.document("workshop_ground")["cells"]
    assert [(x, y) for y, row in enumerate(cells) for x, cell in enumerate(row) if cell["furniture"]] == [(6, 6)]
    assert {cell["terrain"] for row in cells for cell in row} == {"t_floor"}


def test_draft_revision_keeps_unaffected_scope_manual_edits_and_native_save_gate(tmp_path):
    asyncio.run(check_draft_revision(tmp_path))


async def check_draft_revision(tmp_path):
    repo = fixture_repo(tmp_path, [{"type": "GENERIC", "id": "test_note"}])
    note = {"kind": "item", "asset": "test_note", "at": [32, 6, 0], "chance": 100,
            "rotation": 0, "guaranteed": True}
    with pytest.raises(ValueError, match="exact items"):
        Population(placements=[note | {"kind": "monster"}])
    concept = Concept(title="Repair depot", history="A parts depot.", experience="Find components.",
                      requirements=["A stock room and an office."])
    revised_stock = [region("stock", rect(10, 3, 22, 11), (11, 4)),
                     region("staff", rect(22, 3, 26, 11), (25, 4))]
    original = layout()
    invalid = original.model_copy(update={"entries": [(200, 0, 0)]})
    submissions = {
        "concept": [concept],
        "architecture": [invalid, original,
                         Architecture(floors=[], regions=revised_stock, surfaces=[], entries=[], reserves=[],
                                      stairs=[], road=None)],
        "furnishing": [Furnishing(arrangements=[furnishing("stock", (16, 6)), furnishing("office", (32, 6))]),
                       Furnishing(arrangements=[furnishing("staff", (24, 6))])],
        "storytelling": [Population(placements=[note]), Population(placements=[])],
        "gameplay": [Population(placements=[]), Population(placements=[])],
        "revision": [Scope(regions=["stock"])],
        "review": [Review(findings=[]), Review(findings=[])],
    }
    attempts = []

    async def decide(_client, _repo, stage, _model, context, sketch, budget):
        budget.request(100)
        budget.record(100, 20)
        attempts.append((stage, context["issues"], context.get("rejected_proposal")))
        if context.get("rejected_proposal") is not None:
            assert context["describe_area_reads"] == "rejected_layout"
            assert sketch.passable((24, 4, 0))
        return submissions[stage].pop(0)

    checked = []

    def validate(repo, draft, outputs, _cancelled):
        assert not any(path.exists() for path in outputs)
        checked.append(json.loads(next(iter(outputs.values()))[1]))
        return fingerprint(repo.root), ["Test validation evidence."]

    engine = Generation(repo, provider=provider, decide=decide, validate=validate)
    summary = engine.start(Start(brief="Build a parts depot.", content_id="test_depot", provider_consent=True),
                           semantic=False)
    ident = summary["id"]
    with pytest.raises(ConflictError):
        engine.save(ident, Acceptance(version=summary["version"]))
    await engine.runs[ident].task
    generated = engine.load(ident)
    assert generated.status == "ready", generated.issues
    stage, issues, rejected = next(attempt for attempt in attempts if attempt[1])
    assert stage == "architecture"
    assert issues[0]["code"] == "access"
    assert rejected == invalid.model_dump(mode="json")
    assert all(rejected is None for stage, _, rejected in attempts if stage == "furnishing")
    assert checked[0][2]["om_terrain"] == [["test_depot_z0_0_0", "test_depot_z0_1_0"]]
    before = engine.floor(ident, 0)["docs"][0]["cells"][6][32]

    manual = engine.manual(ident, Manual(version=generated.version, changes=[
        ManualCell(at=(16, 6, 0), furniture="f_chair"),
    ]))
    with pytest.raises(ValueError, match="validation"):
        engine.save(ident, Acceptance(version=manual["version"]))
    reopened = Generation(repo, provider=provider, decide=decide, validate=validate)
    reopened.revise(ident, Revision(version=manual["version"], instructions="Partition a small staff room."))
    await reopened.runs[ident].task
    revision = reopened.load(ident)
    assert revision.status == "ready", revision.issues
    cells = reopened.floor(ident, 0)["docs"][0]["cells"]
    assert cells[6][32] == before
    assert cells[6][16]["furniture"] == "f_chair"
    assert cells[6][24]["furniture"] == "f_desk"
    assert checked[-1][2]["object"]["place_item"] == [
        {"item": "test_note", "x": 32, "y": 6, "chance": 100, "guaranteed": True},
    ]
    assert revision.calls == len(attempts)
    reopened.save(ident, Acceptance(version=revision.version))
    assert (tmp_path / "data/json/mapgen/generated_test_depot.json").is_file()
    assert reopened.load(ident).status == "saved"


def test_cancelled_provider_can_resume_after_restart(tmp_path):
    asyncio.run(check_cancelled_provider(tmp_path))


async def check_cancelled_provider(tmp_path):
    repo = fixture_repo(tmp_path)
    started = asyncio.Event()
    closed = asyncio.Event()

    async def decide(*_args):
        try:
            started.set()
            await asyncio.Event().wait()
        finally:
            closed.set()

    engine = Generation(repo, provider=provider, decide=decide)
    ident = engine.start(Start(brief="Build a depot.", content_id="test_depot", provider_consent=True),
                         semantic=False)["id"]
    task = engine.runs[ident].task
    await asyncio.wait_for(started.wait(), 2)
    work = engine.status(ident)["work"]
    assert work["action"] == "Waiting for the designer"
    stopping = engine.stop(ident)
    assert stopping["status"] == "running"
    assert stopping["work"]["stopping"] is True
    await asyncio.wait_for(task, 2)
    assert closed.is_set()
    restarted = Generation(repo, provider=provider, decide=decide)
    draft = restarted.load(ident)
    assert (draft.status, draft.stage) == ("paused", "concept")
    assert restarted.status(ident)["work"]["action"] == work["action"]
    assert not list((tmp_path / "data/json/mapgen").iterdir())
    restarted.resume(ident, Resume(version=draft.version))
    assert restarted.load(ident).status == "running"
    await restarted.shutdown()


def test_model_coordinate_schemas_use_homogeneous_array_items():
    schema = decision.DesignSchema(Architecture.model_json_schema(), strict=True).walk()
    assert set(schema["required"]) == set(schema["properties"])
    assert "prefixItems" not in json.dumps(schema)
    assert schema["properties"]["stairs"]["items"]["items"]["maxItems"] == 3


def test_location_only_keeps_stock_in_whole_plan_and_edit_tools():
    for model in (development.ArchitecturalRevision, development.Furnishings, development.ConstructionPopulation,
                  development.PopulationEdit, development.FurnishingEdit):
        schema = model.model_json_schema()
        scoped = decision.construction_schema("submit_design", schema, {}, include_encounters=False)
        assert "encounters" not in json.dumps(scoped)
        assert "Encounter" not in scoped.get("$defs", {})
        assert "terrain_stock" in json.dumps(scoped)
        assert "encounters" in json.dumps(schema)


def planning_repo(root, *, authored=False):
    floors = {planner.FLOOR, planner.PAVEMENT, "t_grass"}
    furniture = {asset for recipe in planner.FIXTURES.values() for asset in recipe}
    templates = [{
        "type": "mapgen", "method": "json", "nested_mapgen_id": "fixture_workstation",
        "reuse": {"kind": "furnishings", "activities": sorted(planner.FIXTURES), "host": ["clear", "walkable_floor"],
                  "ports": [{"id": "entry", "direction": "south", "cells": [[1, 2]], "clearance": 1}],
                  "access": [["entry"]]},
        "object": {"mapgensize": [3, 3], "rows": [".D.", "...", "..."], "furniture": {"D": "f_desk"}},
    }] if authored else []
    return fixture_repo(root, [
        *({"type": "terrain", "id": asset, "name": asset, "move_cost": 2} for asset in floors),
        {"type": "terrain", "id": planner.WALL, "name": "Wall", "move_cost": 0},
        {"type": "terrain", "id": planner.DOOR, "name": "Door", "move_cost": 0, "open": planner.FLOOR},
        *({"type": "furniture", "id": asset, "name": asset, "move_cost_mod": -1} for asset in furniture),
        *templates,
    ])


def stock_program():
    def room(name, activity, access="service"):
        return planner.RoomProgram(name=name, purpose=name, activity=activity, access=access,
                                   loading=activity == "dispatch", width=9, depth=7)

    return planner.Program(
        concept=Concept(title="Distribution depot", history="Parts exchange", experience="Track a missing load",
                        requirements=["Keep the stock and dispatch workflows distinct."]),
        rooms=[room("intake", "intake", "public"), room("stock", "storage"),
               room("unassigned", "flex"), room("dispatch", "dispatch")],
        links=[planner.RoomLink(source="stock", destination="dispatch", relation="direct")],
    )


def test_room_program_connects_required_neighbors_and_clear_workstations(tmp_path):
    repo = planning_repo(tmp_path)
    program = stock_program()
    with pytest.raises(SpatialError) as denied:
        planner.plan(repo, program, lambda: False)
    assert denied.value.issue["code"] == "no_layout"
    assert denied.value.issue["fixture_option"]
    arch, composed = planner.plan(repo, program, lambda: False, fixture_rooms={"intake", "stock", "dispatch"})
    sketch = Sketch(repo)
    sketch.architecture(arch)
    planner.restrict_travel(sketch)
    sketch.replay(composed)
    sketch.check_routes(arch)
    common_wall = sketch.regions["stock"] & sketch.regions["dispatch"]
    assert any(sketch.cells[p].terrain == planner.DOOR for p in common_wall)
    access = planner.describe_access(sketch, arch, program.rooms)
    assert all(route["reachable_within_zone"] for route in access["room_routes"])
    assert next(route for route in access["room_routes"] if route["room"] == "dispatch")[
        "reachable_from_freight_apron"]
    assert {frozenset(edge["rooms"]) for edge in access["room_to_room_doors"]} == {
        frozenset(("stock", "dispatch"))}
    assert {comp.spec.region for comp in composed} == {"intake", "stock", "dispatch"}
    assert all(comp.clearances for comp in composed)


def resume_legacy_program(engine, content_id):
    draft = Draft(
        id="a" * 32, brief="Plan a depot.", content_id=content_id, provider_consent=True,
        semantic=True, stage="program",
    )
    engine.store(draft)
    return engine.resume(draft.id, Resume(version=draft.version))["id"]


def test_saved_legacy_program_reuses_proposal_after_each_room_approval(tmp_path):
    async def check():
        repo = planning_repo(tmp_path)
        stock = stock_program()
        program = stock.model_copy(update={"rooms": stock.rooms[:2], "links": []})
        stages = []

        async def decide(_client, _repo, stage, _model, _context, _sketch, _budget):
            stages.append(stage)
            return program if stage == "program" else Review(findings=[])

        def open_engine():
            return Generation(repo, provider=provider, decide=decide,
                              validate=lambda *_: (fingerprint(repo.root), ["Test validation evidence."]))

        engine = open_engine()
        key = resume_legacy_program(engine, "choice_depot")
        await engine.runs[key].task
        offered = []
        for _ in program.rooms:
            engine = open_engine()
            waiting = engine.load(key)
            room, = waiting.fixture_choices()
            offered.append(room)
            assert waiting.pending_program == program and not waiting.compositions
            engine.resume(key, Resume(version=waiting.version, accept_fixtures=True))
            await engine.runs[key].task
        fitted = engine.load(key)
        assert fitted.status == "ready", fitted.issues
        assert set(offered) == {room.name for room in program.rooms}
        assert {group.spec.region for group in fitted.compositions if group.fallback_reasons} == set(offered)
        assert stages == ["program", "semantic_review"]

    asyncio.run(check())


def test_incomplete_fit_is_not_replaced_by_a_compact_offer(tmp_path, monkeypatch):
    repo = planning_repo(tmp_path)
    stock = stock_program()
    program = stock.model_copy(update={"rooms": stock.rooms[:1], "links": []})
    trials = []

    def furnish(*_args, **_kwargs):
        code = "no_fit" if trials else "fit_search_limit"
        trials.append(code)
        raise SpatialError(code, "No placement confirmed.", region=program.rooms[0].name,
                           fixture_option=code == "no_fit")

    monkeypatch.setattr(planner, "furnish", furnish)
    with pytest.raises(SpatialError) as failure:
        planner.plan(repo, program, lambda: False)
    assert "no_fit" in trials
    assert failure.value.issue["code"] == "fit_search_limit"
    assert not failure.value.issue.get("fixture_option")


def test_shell_reuse_preserves_roof_and_irregular_room_without_scene_content(tmp_path):
    repo = planning_repo(tmp_path)
    rows = ["#" * 24 for _ in range(24)]
    floor = {(x, y, 0) for x in range(3, 10) for y in range(4, 12) if x < 8 or y > 6}
    for y in range(4, 12):
        rows[y] = "".join("f" if (x, y) == (3, 4) else "." if (x, y, 0) in floor else "#" for x in range(24))
    rows[3] = "######+" + "#" * 17
    definitions = [
        {"type": "overmap_terrain", "id": ["fixture_shell", "fixture_roof"]},
        {"type": "overmap_special", "id": "test_shell",
         "overmaps": [{"point": [0, 0, z], "overmap": ident}
                      for z, ident in enumerate(("fixture_shell", "fixture_roof"))],
         "site_anchors": [{"id": "entry", "role": "public_access", "omt": [0, 0, 0], "square": [6, 3]}]},
        {"type": "mapgen", "method": "json", "om_terrain": "fixture_shell",
         "object": {"rows": rows, "terrain": {"#": planner.WALL, ".": planner.FLOOR, "f": planner.FLOOR,
                                              "+": planner.DOOR},
                    "furniture": {"f": "f_desk"}, "place_loot": [{"x": 3, "y": 4, "group": "test_loot"}]}},
        {"type": "mapgen", "method": "json", "om_terrain": "fixture_roof",
         "object": {"fill_ter": planner.FLOOR, "rows": ["." * 24] * 24}},
        {"type": "mapgen", "method": "json", "nested_mapgen_id": "covered_fixture",
         "reuse": {"kind": "furnishings", "activities": ["office"], "host": ["clear", "walkable_floor", "interior"],
                   "ports": [{"id": "entry", "direction": "south", "cells": [[1, 2]], "clearance": 1}],
                   "access": [["entry"]]},
         "object": {"mapgensize": [3, 3], "rows": [".d.", "...", "..."], "furniture": {"d": "f_desk"}}},
    ]
    path = tmp_path / "data/json/mapgen/fixture_shell.json"
    path.write_text(json.dumps(definitions))
    repo.refresh()
    stock = stock_program()
    room = stock.rooms[1].model_copy(update={"activity": "office", "width": 4, "depth": 4})
    program = stock.model_copy(update={"rooms": [room], "links": []})
    arch, compositions = shells.fit_shell(repo, "test_shell", program, lambda: False)
    sketch = Sketch(repo)
    sketch.architecture(arch)
    assert sketch.regions[room.name] == floor
    assert sketch.cells[3, 4, 0].furniture is None
    assert {level.z for level in arch.floors} == {0, 1}
    assert [obj.asset for group in compositions for obj in group.placed] == ["covered_fixture"]

    definitions[2]["object"]["place_nested"] = [{"x": 3, "y": 4, "chunks": ["covered_fixture"]}]
    path.write_text(json.dumps(definitions))
    repo.refresh()
    with pytest.raises(SpatialError, match="generated operations"):
        shells.fit_shell(repo, "test_shell", program, lambda: False)


def test_redevelopment_infers_irregular_floor_plate_and_reserves_portal(tmp_path):
    repo = planning_repo(tmp_path)
    cells = {(x, y, 0): Tile(terrain=planner.WALL) for x in range(12) for y in range(12)}
    interior = {(x, y, 0) for x in range(2, 10) for y in range(2, 10) if x < 5 or y >= 5}
    cells.update(dict.fromkeys(interior, Tile(terrain=planner.FLOOR)))
    cells[(5, 4, 0)] = Tile(terrain=planner.DOOR)
    cells[(5, 3, 0)] = Tile(terrain="t_grass")
    protected = (3, 3, 0)
    sketch = Sketch(repo, cells, protected=[protected], allowed=set(cells))
    program = stock_program()
    stock = program.rooms[1]
    assignment = planner.ExistingRoom(room=stock, seed=(2, 2, 0))
    arch, masks = planner.import_rooms(sketch, [assignment], lambda: False)
    sketch.architecture(arch)
    sketch.regions.update(masks)
    sketch.allowed = masks["stock"] - sketch.reserved
    composed = planner.furnish(repo, sketch, arch, [stock], lambda: False, templates={}, fixture_rooms={"stock"})
    assert masks == {"stock": interior}
    assert {(5, 4, 0), (4, 4, 0), (5, 5, 0)} <= sketch.reserved
    changed = {p for comp in composed for obj in comp.placed for p, _ in obj.effect}
    assert changed and changed <= interior - sketch.reserved - {protected}
    assert all(sketch.cells[p].terrain == tile.terrain for p, tile in cells.items())


def test_open_map_selection_resolves_before_ai_and_furnishes_only_selected_cells(tmp_path):
    async def check():
        repo = planning_repo(tmp_path)
        rows = ["#" * 24 for _ in range(24)]
        for y in range(4, 14):
            rows[y] = "####" + "." * 10 + "#" * 10
        rows[3] = "######+" + "#" * 17
        rows[2] = "######." + "#" * 17
        site = {"type": "overmap_special", "id": "office_site",
                "overmaps": [{"point": [1, -1, -1], "overmap": "office_ground"}]}
        definitions = [
            {"type": "overmap_terrain", "id": "office_ground"},
            site,
            {"type": "mapgen", "method": "json", "om_terrain": "office_ground",
             "object": {"rows": rows, "terrain": {"#": planner.WALL, ".": planner.FLOOR, "+": planner.DOOR}}},
        ]
        path = tmp_path / "data/json/mapgen/office.json"
        path.write_text(json.dumps(definitions))
        original = path.read_bytes()
        repo.refresh()
        doc = repo.document("office_ground")
        requested = MapSelection(key=doc["key"], bounds=(4, 4, 13, 13))
        target = Target(id=site["id"], z=-1, bounds=(28, -20, 37, -11))
        program = stock_program()
        staff = program.rooms[2].model_copy(update={"activity": "staff", "purpose": "Office staff area"})
        stages = []

        async def decide(_client, _repo, stage, _model, context, sketch, _budget):
            stages.append(stage)
            assert context["scope"]["target"] == target.model_dump()
            if stage == "redevelop":
                assert (28, -20, -1) in sketch.allowed
                assert (27, -20, -1) not in sketch.allowed
                area, = context["existing_floor_plates"]
                return planner.Redevelopment(concept=program.concept, rooms=[
                    planner.ProposedRoom(room=staff, seed=area["seed"]),
                ])
            assert stage == "semantic_review"
            return Review(findings=[])

        engine = Generation(repo, provider=provider, decide=decide,
                            validate=lambda *_: (fingerprint(repo.root), ["Test validation evidence."]))
        start = Start(brief="Furnish this as an office staff area.", map_selection=requested, provider_consent=True)
        started = engine.start(start)
        assert started["floors"] == [-1] and started["stage"] == "redevelop"
        assert engine.floor(started["id"], -1)["segments"][0]["key"] == doc["key"]
        await engine.runs[started["id"]].task
        assigned = engine.load(started["id"])
        assert assigned.status == "paused" and assigned.stage == "fit_existing"
        assert not assigned.compositions
        engine.resume(assigned.id, Resume(version=assigned.version))
        await engine.runs[assigned.id].task
        waiting = engine.load(assigned.id)
        assert waiting.stage == "fit_attention" and not waiting.compositions
        assert waiting.fixture_choices() == [staff.name]
        assert waiting.fit_issues[0]["code"] == "no_layout"
        with pytest.raises(SpatialError, match="approve a compact alternative"):
            engine.resume(waiting.id, Resume(version=waiting.version))
        engine.resume(waiting.id, Resume(version=waiting.version, accept_fixtures=True))
        await engine.runs[waiting.id].task
        result = engine.load(started["id"])
        assert result.status == "ready", result.issues
        assert stages == ["redevelop", "semantic_review"]
        cells = engine.floor(result.id, -1)["docs"][0]["cells"]
        furnished = {(x, y) for y, row in enumerate(cells) for x, cell in enumerate(row) if cell["furniture"]}
        assert furnished and all(4 <= x <= 13 and 4 <= y <= 13 for x, y in furnished)
        assert all(cell["terrain"] == doc["cells"][y][x]["terrain"]
                   for y, row in enumerate(cells) for x, cell in enumerate(row))
        assert path.read_bytes() == original

        definitions.append({**site, "id": "another_office_site"})
        path.write_text(json.dumps(definitions))
        repo.refresh()
        with pytest.raises(ValueError, match="multiple location placements"):
            engine.start(start)
        assert not engine.runs

    asyncio.run(check())


def test_local_edit_keeps_last_layout_when_native_validation_rejects_patch(tmp_path):
    async def check():
        repo = planning_repo(tmp_path, authored=True)
        program = stock_program()
        validation_status = []

        async def decide(_client, _repo, stage, _model, _context, _sketch, budget):
            budget.request(100)
            budget.record(100, 20)
            return {
                "program": program,
                "semantic_review": Review(findings=[]),
                "local_edit": planner.LocalEdit(tradeoff=None, changes=[
                    planner.Change(room="unassigned", activity="staff", purpose="Break room",
                                   mode="refurnish", stations=1),
                ]),
            }[stage]

        def validate(repo, draft, _outputs, _cancelled):
            if draft.revision:
                validation_status.append(engine.status(draft.id))
                raise SpatialError("native_content", "Rejected candidate.")
            return fingerprint(repo.root), ["Test validation evidence."]

        engine = Generation(repo, provider=provider, decide=decide, validate=validate)
        key = resume_legacy_program(engine, "test_depot")
        await engine.runs[key].task
        original = engine.load(key)
        assert original.status == "ready", original.issues
        engine.revise(key, Revision(version=original.version, instructions="Add a break room."))
        await engine.runs[key].task
        live, = validation_status
        assert (live["status"], live["stage"], live["work"]["stage"]) == ("running", "local_edit", "compile")
        restarted = Generation(repo)
        failed = restarted.load(key)
        assert (failed.status, failed.stage, failed.calls) == ("failed", "local_edit", 4)
        assert failed.issues[0]["code"] == "native_content"
        assert restarted.status(key)["work"]["stage"] == "compile"
        assert failed.rooms == original.rooms
        assert source_scene(repo, failed)[0].cells == source_scene(repo, original)[0].cells

    asyncio.run(check())


def test_resumed_semantic_budget_cannot_spend_previous_allowance_twice():
    published = []
    budget = Budget(Limits(calls=8, tokens=30_000, seconds=300), published.append, (7, 23_000, 2_000, 0, 0),
                    semantic=True)
    assert budget.request(2_000) == 3_000
    assert budget.unreported == 5_000
    budget.record(2_000, 3_000)
    assert budget.unreported == 0
    with pytest.raises(SpatialError, match="Model call limit reached") as stopped:
        budget.request(2_000)
    assert stopped.value.issue["limit"] == "calls"
    assert stopped.value.issue["calls"] == 8
    assert len(published) == 2


def test_construction_budget_reconciles_cache_usage_and_resumes_in_the_same_allowance():
    limits = Limits(tokens=8000)
    budget = Budget(limits, lambda _: None, construction=True)
    budget.stage = development.DETAIL
    assert budget.request(6000) == 2000
    assert budget.budget_tokens == 8000
    budget.record(6000, 500, cached=4000, written=1000)
    assert budget.budget_tokens == 2950  # 1000 ordinary, 200 reads, 1250 writes, 500 output.
    draft = Draft(id="a" * 32, provider_consent=True, construction_workflow=True, stage_usage=budget.stage_usage,
                  calls=budget.calls, input_tokens=budget.input, output_tokens=budget.output)
    saved = Draft.model_validate_json(draft.model_dump_json())
    spent = saved.usage_totals().since(saved.budget_origin)
    resumed = Budget(limits, lambda _: None, spent, construction=True)
    assert resumed.request(1000) == 4050
    resumed.record(1000, 4050)
    with pytest.raises(SpatialError) as stopped:
        resumed.request(1)
    issue = stopped.value.issue
    assert issue["budget_tokens"] == 8000
    assert (issue["input_tokens"], issue["output_tokens"]) == (7000, 4550)
    assert (issue["cached_input_tokens"], issue["cache_write_tokens"]) == (4000, 1000)
    Generation.reset_budget(saved)
    assert not any(saved.usage_totals().since(saved.budget_origin))
    older = saved.model_dump(mode="json")
    older["budget_origin"] = older["budget_origin"][:5]
    older["stage_usage"][development.DETAIL].pop("cache_write_tokens")
    restored = Draft.model_validate(older)
    assert not any(restored.usage_totals().since(restored.budget_origin))


@pytest.mark.parametrize("maximum,occupied,start,resume,expected", [
    (None, 4, {}, None, (72, 700_000, 1200)),
    (4, 3, {}, None, (72, 400_000, 900)),
    (4, 4, {"tokens": 400_000}, None, (72, 400_000, 1200)),
    (None, 4, {"calls": 24}, {"seconds": 900}, (24, 700_000, 900)),
])
def test_first_sketch_sets_the_budget_without_resetting_usage(designed_site, monkeypatch, maximum, occupied,
                                                             start, resume, expected):
    from server import drawing_workspace as workspace

    repo, _ = designed_site
    observed = []

    async def decide(_client, _repo, _stage, model, context, _sketch, budget):
        if model is workspace.SpatialProgram:
            budget.request(100)
            budget.record(100, 20)
            return spatial_program(context["option"])
        limits = budget.limits
        observed.append((limits.calls, limits.tokens, limits.seconds, budget.budget_tokens))
        if context["option"] == "B":
            raise SpatialError("provider", "Stop after checking the second sketch's budget.")
        budget.request(1000)
        budget.record(1000, 200)
        return model(title="First", levels=[{
            "tiles": [(0, 0), (1, 0), (0, 1), (1, 1)][:occupied], "base": "t_paving",
            "elements": [{"op": "block", "id": "box", "rect": [2, 2, 7, 10]}],
        }])

    engine = Generation(repo, provider=provider, decide=decide)
    with monkeypatch.context() as patch:
        patch.setattr(engine, "launch", lambda draft: draft)
        draft = engine.start(Start(location_function="test_site", difficulty="test_difficulty", provider_consent=True,
                                   site_constraints={"max_ground_tiles": maximum}, limits=start))
    assert draft.include_encounters is False
    assert draft.limits.seconds == (1200 if maximum == 4 else 900)
    draft.stage = development.DECISIONS
    development.apply(repo, draft, workspace.Shortlist(ideas=architectural_proposal()["ideas"], shortlist=[4, 1, 2],
                                                       differences="Different circulation."))
    engine.store(draft)

    async def check():
        engine.resume(draft.id, Resume(version=draft.version, limits=resume))
        await engine.runs[draft.id].task

    asyncio.run(check())
    saved = engine.load(draft.id)
    assert len(observed) == 2 and observed[1] == (*expected, 1440), saved.issues
    assert (saved.limits.calls, saved.limits.tokens, saved.limits.seconds) == expected


@pytest.mark.parametrize(("spent", "limit"), [
    ((3, 6_800, 200, 11, 0), "tokens"),
    ((3, 500, 200, 60, 0), "time"),
])
def test_budget_distinguishes_token_and_time_limits(spent, limit):
    budget = Budget(Limits(tokens=8_000, seconds=60), lambda _: None, spent, construction=True)
    budget.stage = development.FURNISH
    with pytest.raises(SpatialError) as stopped:
        budget.request(400)
    issue = stopped.value.issue
    assert (issue["limit"], issue["stage"], issue["calls"]) == (limit, development.FURNISH, 3)
    assert issue["input_tokens"] == spent[1]
    assert issue["output_tokens"] == spent[2]
    if limit == "tokens":
        assert issue["needed_tokens"] > issue["token_limit"] - sum(spent[1:3])
    else:
        assert issue["seconds"] >= issue["time_limit"]


def test_design_conversation_answers_without_editing_and_reopens_older_map_checkpoints(tmp_path, monkeypatch):
    async def check():
        repo = planning_repo(tmp_path, authored=True)
        program = stock_program()
        validation_runs = []
        focus = None
        painted = None

        async def decide(_client, _repo, stage, _model, context, sketch, budget):
            budget.request(100)
            budget.record(100, 20)
            if stage == "conversation":
                if context.get("read_only_checkpoint"):
                    assert context["map_focus"] == focus.model_dump()
                    assert sketch.cells[painted].terrain == baseline[painted[1]][painted[0]]["terrain"]
                    assert context["spaces"] and "verified_circulation" not in context
                    return Reply(answer=None, change="Replace the floor from this checkpoint.")
                if context["message"] == "Why is dispatch on that side?":
                    assert context["verified_circulation"]["room_routes"]
                    assert context["map_focus"] == {"z": 0, "bounds": (0, 0, 1, 1)}
                    return Reply(answer="Dispatch has a direct freight approach.", change=None)
                if context["message"] == "Add a staff area.":
                    assert any(item["text"] == "Dispatch has a direct freight approach."
                               for item in context["conversation"])
                assert context["map_focus"] == focus.model_dump()
                assert painted in sketch.protected
                return Reply(answer=None, change="Add a staff break area in the unassigned room.")
            if stage == "local_edit":
                assert context["map_focus"] == focus.model_dump()
            return {
                "program": program,
                "semantic_review": Review(findings=[]),
                "local_edit": planner.LocalEdit(tradeoff=None, changes=[
                    planner.Change(room="unassigned", activity="staff", purpose="Break room",
                                   mode="refurnish", stations=1),
                ]),
            }[stage]

        def validate(repo, draft, _outputs, _cancelled):
            validation_runs.append(draft.id)
            return fingerprint(repo.root), ["Test validation evidence."]

        engine = Generation(repo, provider=provider, decide=decide, validate=validate)
        key = resume_legacy_program(engine, "test_depot")
        await engine.runs[key].task
        original = engine.load(key)
        initial = next(item.view for item in original.timeline if item.view)
        baseline = engine.floor(key, 0, initial.id)["docs"][0]["cells"]

        engine = Generation(repo, provider=provider, decide=decide, validate=validate)
        monkeypatch.setattr("server.app.Generation", lambda _repo, **_options: engine)
        transport = httpx.ASGITransport(app=create_app(tmp_path))
        async with httpx.AsyncClient(transport=transport, base_url="http://localhost") as client:
            path = f"/api/generation/{key}/message"
            prompt = "Why is dispatch on that side?"
            reply = await client.post(path, json={
                "version": original.version, "message": prompt, "focus": {"z": 0, "bounds": [0, 0, 1, 1]},
            })
            assert reply.status_code == 200, reply.text
            assert reply.json()["status"] == "running"
            invalid = await client.post(path, json={"message": prompt})
            assert invalid.status_code == 422
            assert isinstance(invalid.json()["detail"], str)
            assert prompt not in invalid.text
        if run := engine.runs.get(key):
            await run.task
        answered = engine.load(key)
        assert answered.status == "ready"
        assert answered.validated_output == original.validated_output
        assert answered.timeline[-1].text == "Dispatch has a direct freight approach."
        assert len(validation_runs) == 1
        assert engine.floor(key, 0)["docs"][0]["cells"] == baseline

        sketch, _ = source_scene(repo, answered)
        room = sketch.regions["unassigned"]
        painted = min(p for p in room - sketch.reserved - sketch.occupied if sketch.passable(p))
        xs, ys, _ = zip(*room)
        focus = MapFocus(z=0, bounds=(min(xs), min(ys), max(xs), max(ys)))
        manual = engine.manual(key, Manual(version=answered.version, changes=[
            ManualCell(at=painted, terrain=planner.PAVEMENT),
        ]))
        edited_base = engine.floor(key, 0)["docs"][0]["cells"]
        with pytest.raises(ValueError, match="selected floor"):
            engine.send(key, Message(version=manual["version"], message="Edit this area.", focus=MapFocus(z=4)))

        with pytest.raises(ValueError, match="not part of the design"):
            engine.send(key, Message(version=manual["version"], message="What is this?", focus=focus,
                                     checkpoint="not-a-view"))
        engine.send(key, Message(version=manual["version"], message="Replace the floor here.", focus=focus,
                                 checkpoint=initial.id))
        await engine.runs[key].task
        checkpoint_reply = engine.load(key)
        assert checkpoint_reply.status == "paused"
        assert checkpoint_reply.timeline[-2].context.startswith("Checkpoint / Floor 0")
        assert "read-only" in checkpoint_reply.timeline[-1].text
        assert engine.floor(key, 0)["docs"][0]["cells"] == edited_base

        engine.send(key, Message(version=checkpoint_reply.version, message="Add a staff area.", focus=focus))
        await engine.runs[key].task
        revised = Generation(repo).load(key)
        assert revised.status == "ready", revised.issues
        assert len(validation_runs) == 2
        assert revised.timeline[-3].text == "Add a staff area."
        assert "unassigned" in revised.timeline[-2].text
        view = revised.timeline[-2].view
        changes = engine.floor(key, 0, view.id)
        new_cells = changes["docs"][0]["cells"]
        assert new_cells[painted[1]][painted[0]]["terrain"] == planner.PAVEMENT
        assert changes["changed"]
        assert {tuple(point) for point in changes["changed"]} == {
            (x, y) for y, row in enumerate(new_cells) for x, cell in enumerate(row)
            if any(cell[key] != edited_base[y][x][key] for key in ("terrain", "furniture", "placements"))
        }
        assert all(focus.includes((x, y, 0)) for x, y in changes["changed"])
        assert engine.floor(key, 0, initial.id)["docs"][0]["cells"] == baseline

        focus = MapFocus(z=0, bounds=(0, 0, 1, 1))
        engine.send(key, Message(version=revised.version, message="Refurnish this area.", focus=focus))
        await engine.runs[key].task
        failed = engine.load(key)
        assert failed.status == "failed"
        assert "selected area" in failed.issues[0]["message"]
        assert len(validation_runs) == 2
        assert engine.floor(key, 0)["docs"][0]["cells"] == new_cells
        assert not (tmp_path / "data/json/mapgen/generated_test_depot.json").exists()

    asyncio.run(check())


def site_direction():
    return development.Direction(
        reference_lessons="Two approaches", history_and_identity="Extended", selected=2,
        options=[development.SiteOption(diagram=rows, legend="A and B", tradeoff="Route")
                 for rows in (["AA", "BB"], ["AB", "AB"])],
        rationale="Separate routes", approach_and_reveal="Visible entrance", risk_reward_and_retreat="Rear exit",
    )


def test_site_study_keeps_floor_context_and_skips_duplicate_references():
    row = [{"terrain": "t_floor", "furniture": ident} for ident in (None, "a", "b", "c")] * 2
    row[1] = {"terrain": "t_other", "furniture": "a"}
    repo = SimpleNamespace(
        maps=lambda query, limit: [{"kind": "overmap", "key": "shop", "id": "shop"}],
        document=lambda key: {"id": "shop", "width": 8, "height": 8, "cells": [row] * 8, "placements": [{"kind": "items"}]},
    )
    example, = design_evidence.study_sites(repo, ["shop", "store"])
    assert [example["legend"][c] for c in example["rows"][0]] == ["t_floor", "a", "b", "c"] * 2
    assert example["placements"] == [("items", 1)]
    plan, = design_evidence.study_sites(repo, ["shop"], furnished=False)
    assert set(plan["legend"].values()) == {"t_floor", "t_other"}
    assert "placements" not in plan
    group = design_evidence.studied_group(repo, ["shop"], {}, {"b"})
    assert group["reference"] == "shop" and group["shared_fixtures"] == ["b"]
    assert design_evidence.studied_group(repo, ["shop"], {}, {"missing"}) is None


def test_rejected_scene_can_replace_ids_without_rewriting_or_renaming_groups():
    rejected = {"items": [{"at": [1, 2], "item": "old"}], "arrangements": [
        {"name": "old", "space": "front", "anchors": [[2, 2]], "parts": [{"at": [0, 0], "asset": "f_old"}]},
    ]}
    edit = development.AssetCorrection(replacements={"old": "new", "f_old": "f_desk"})
    scene = edit.apply(development.Scene, rejected)
    assert scene.items[0].item == "new" and scene.items[0].at == (1, 2)
    assert scene.arrangements[0].name == "old" and scene.arrangements[0].parts[0].asset == "f_desk"
    assert rejected["items"][0]["item"] == "old"
    with pytest.raises(SpatialError, match="not found"):
        edit.apply(development.Scene, scene.model_dump())


def test_wall_corners_preserve_diagonally_adjacent_hall(construction):
    repo, _ = construction
    plan = Plan(title="Turn", base="t_paving", spaces=[
        {"name": "room", "rect": [5, 5, 8, 8], "approach": [6, 6]},
        {"name": "hall", "rect": [3, 8, 5, 10], "approach": [4, 8]},
    ])
    development.finish_layout(plan, {name: development.Finish(floor="t_floor", wall="t_wall")
                                     for name in ("room", "hall")})
    cells = Construction(repo, plan).sketch.cells
    assert cells[4, 8, 0].terrain == cells[5, 7, 0].terrain == "t_floor"
    assert cells[4, 7, 0].terrain == cells[5, 8, 0].terrain == "t_wall"


@pytest.mark.parametrize("reason, calls", [("server_error", 2), ("max_messages", 2), ("content_filter", 1)])
def test_unfinished_decision_is_bounded_and_charged(reason, calls):
    run_decision = runner_for(lambda **request: stream(failure=reason, input_tokens=100, output_tokens=5))
    budget = Budget(Limits(), lambda _: None, construction=True)
    context = {"construction_workflow": True, "references": []}
    with pytest.raises(SpatialError, match=reason):
        asyncio.run(designer.decide(run_decision, None, development.REVIEW, development.SiteVerdict,
                                    context, None, budget))
    assert budget.calls == calls and budget.output == 5 * calls and not budget.in_flight


@pytest.fixture
def site_verdict():
    return dict(massing_and_approach="Workshop", largest_voids_and_working_scale="One work bay",
                building_completeness="Service bench", brief_and_observable_evidence="Clear approach", findings=[])


def test_fixture_evidence_is_advisory_and_crops_use_only_spare_tokens(designed_site, site_verdict, monkeypatch):
    repo, geometry, draft, program = study_inputs(designed_site)
    draft.functional_program = program
    draft.construction_plan = Plan.model_validate(geometry)
    draft.stage = development.REVIEW
    warning = {"room": "inside", "z": 0, "at": [6, 8], "fixture": "f_sink", "reason": "No clear approach"}
    monkeypatch.setattr(design_evidence, "fixture_access", lambda site: ([warning], None))
    sketch, context = development.context(repo, draft)
    model = development.submission_model(draft)
    assert model is development.SiteVerdict
    png = PNG_HEADER + b"0" * 8 + pack(">II", 480, 240)
    floor = FloorImage(0, (0, 0, 23, 23), "native generated", png)
    crop = FloorImage(0, (2, 5, 8, 10), "Room detail for inside", png)
    context["_floor_images"] = [floor]
    context["_review_crops"] = [crop]

    def review(tokens, expected_images):
        budget = Budget(Limits(tokens=tokens), lambda _: None, construction=True)

        def respond(**request):
            fields, content = decision_prompt(request)
            assert fields["fixture_access"] == [warning]
            assert len(content) == 2 * expected_images
            assert "Native generated" in content[0]["text"]
            if expected_images == 2:
                assert "Room detail for inside" in content[2]["text"]
            assert request["max_output_tokens"] == 6000
            return stream(site_verdict)

        verdict = asyncio.run(designer.decide(runner_for(respond), repo, draft.stage, model, context, sketch, budget))
        assert budget.calls == 1 and context["_floor_images"] == [floor]
        return verdict

    review(120_000, 2)
    crop.png = PNG_HEADER + b"0" * 8 + pack(">II", 2048, 2048)
    verdict = review(16_000, 1)
    monkeypatch.setattr(design_evidence, "fixture_access", lambda site: ([], None))
    assert "fixture_access" not in development.context(repo, draft)[1]
    development.apply_verdict(draft, context["_site"], verdict)
    assert draft.stage == development.PRESENT and not draft.review_findings


def test_older_draft_keeps_verdict_and_discards_retired_review_fields(site_verdict):
    previous = {**site_verdict, "response_to_blind_read": "Agreed"}
    draft = Draft.model_validate_json(json.dumps({
        "id": "saved", "provider_consent": True,
        "decision": {"stage": development.REVIEW, "impression": None, "rejected": previous},
        "review_history": [{"calls": 5, "impression": {}, "verdict": previous}],
    }))
    assert draft.decision.rejected == site_verdict
    assert draft.review_history[0].verdict.model_dump(exclude_none=True) == site_verdict


def test_truncated_submission_is_discarded_and_missing_usage_stays_reserved(site_verdict, monkeypatch):
    monkeypatch.delenv("MAP_EDITOR_OPENAI_MODEL", raising=False)
    limits = []

    def respond(**request):
        assert request["reasoning"]["effort"] == "medium"
        limits.append(request["max_output_tokens"])
        if len(limits) == 1:
            return stream(failure="server_error")
        if len(limits) == 2:
            return stream({**site_verdict, "massing_and_approach": "Partial"}, incomplete="max_output_tokens")
        return stream(site_verdict, input_tokens=None)

    budget = Budget(Limits(), lambda _: None, construction=True)
    answer = asyncio.run(designer.decide(runner_for(respond), None, development.REVIEW, development.SiteVerdict,
                                         {"construction_workflow": True}, None, budget))
    assert answer.massing_and_approach == "Workshop"
    assert limits == [6000, 6000, 12000]
    assert budget.input == 1000 and budget.output == 40 and budget.unreported > limits[-1]


def test_site_review_rejects_multiple_completed_submissions(site_verdict):
    submission = ("submit_design", site_verdict)
    run_decision = runner_for(lambda **request: stream(calls=[submission, submission]))
    budget = Budget(Limits(), lambda _: None, construction=True)
    with pytest.raises(SpatialError, match="did not submit a usable design"):
        asyncio.run(designer.decide(run_decision, None, development.REVIEW, development.SiteVerdict,
                                    {"construction_workflow": True}, None, budget))
    assert budget.calls == 1 and budget.input == 500 and budget.output == 20


def test_briefing_retries_invalid_arguments_once_without_echoing_private_input():
    from server.drawing_workspace import RoughSketch

    requests = []

    def respond(**request):
        requests.append(request)
        return stream({"title": "Workshop", "levels": [{"z": "private", "base": "t_floor", "elements": []}]})

    budget = Budget(Limits(), lambda _: None, construction=True)
    with pytest.raises(SpatialError, match=r"levels\.0\.z"):
        asyncio.run(designer.decide(runner_for(respond), None, development.OPTIONS, RoughSketch,
                                    {"construction_workflow": True}, None, budget))
    assert len(requests) == 2 and budget.calls == 2
    prompt, _ = decision_prompt(requests[-1])
    assert "levels.0.z" in prompt["validation_error"] and "private" not in str(requests[-1]["input"])


def test_furnisher_can_resume_compare_render_and_select_without_changing_the_shell(construction, monkeypatch):
    from server import drawing_workspace

    monkeypatch.delenv("MAP_EDITOR_OPENAI_MODEL", raising=False)
    repo, _ = construction
    plan = drawing_workspace.Plan(title="Test", levels=[
        {"z": z, "base": "t_floor", "elements": [
            {"op": "shell", "id": "room", "vertices": [[2, 2], [10, 2], [10, 8], [2, 8]]},
            {"op": "opening", "id": "entry", "cells": [[5, 2]], "asset": "t_door_open"},
        ]} for z in (0, 1)
    ])
    draft = Draft(id="test", provider_consent=True, stage=development.DRESS, construction_workflow=True,
                  workspace=drawing_workspace.draw(repo, plan), decision=development.DecisionState(stage=development.DRESS))
    draft.workspace.assessment = "Accepted"
    shell = draft.workspace.model_copy(deep=True)

    def floor(z, x):
        return {"z": z, "paint": [{"asset": "f_desk", "cells": [[x, 3]]}]}

    def render(z, layer, bounds):
        assert z == 0 and bounds == (3, 2, 6, 4)
        cells = layer["docs"][0]["cells"]
        assert cells[3][4]["furniture"] == "f_desk" and cells[3][5]["furniture"] is None
        return FloorImage(z, bounds, "constructed", PNG_HEADER + b"0" * 8 + pack(">II", 64, 48))

    def run(budget):
        context = {**development._drawing_context(repo, draft), "construction_workflow": True,
                   "brief": "Work without reference plans.", "_decision": draft.decision, "_render_reference": render}
        return asyncio.run(designer.decide(runner_for(respond), repo, draft.stage, development.FurnishDrawing,
                                           context, None, budget))

    requests = []

    def respond(**request):
        requests.append(request)
        tools = callable_tools(request)
        assert not tools & {"study_sites", "view_reference", "find_locations"}
        prompt, content = decision_prompt(request)
        if "validation_error" in prompt:
            return stream({"trial": "clear"}, "select_furnishing")
        trials = prompt["furnishing_trials"]
        if not trials:
            assert "select_furnishing" not in tools
            return stream({"save_as": "blocked", "to": [6, 6, 0], "preview": {"floors": [floor(0, 5), floor(1, 3)]}},
                          "inspect_drawing", reasoning="before-pause")
        assert "select_furnishing" in tools
        assert "before-pause" not in str(request)
        assert "preview" not in prompt["tool_results"][0]["arguments"]
        if trials == ["blocked"]:
            assert not prompt["tool_results"][0]["result"]["preview"]["connected"]
            return stream(calls=[
                ("inspect_drawing", {"trial": "blocked", "save_as": "clear", "to": [6, 6, 0],
                                     "preview": {"floors": [floor(0, 4)]}}),
                ("view_furnishing", {"trial": "clear", "z": 0, "bounds": [3, 2, 6, 4]}),
            ], reasoning="after-resume")
        assert "after-resume" in str(request["input"])
        assert prompt["tool_results"][-1]["arguments"]["preview"] == {"floors": [floor(0, 4)]}
        assert trials == ["blocked", "clear"] and prompt["tool_results"][-1]["result"]["preview"]["connected"]
        assert "Furnishing trial clear" in content[-2]["text"] and content[-1]["type"] == "input_image"
        return stream({"trial": "missing"}, "select_furnishing", reasoning="trial-retry", turn=2)

    paused = Budget(Limits(calls=7), lambda _: None, spent=(6, 0, 0, 0, 0), construction=True)
    with pytest.raises(SpatialError, match="call limit"):
        run(paused)
    draft = Draft.model_validate_json(draft.model_dump_json())
    assert draft.decision.lookup_rounds == 1 and list(draft.decision.furnishing_trials) == ["blocked"]
    assert "before-pause" not in draft.model_dump_json()
    resumed = Budget(Limits(), lambda _: None, construction=True)
    result = run(resumed)
    assert resumed.calls == 3 and resumed.stage_usage[""].rejections == 1
    first, after_resume, compared, repaired = requests
    assert first["tools"] == after_resume["tools"] == compared["tools"] == repaired["tools"]
    assert first["input"][:-1] == after_resume["input"][:-2]
    assert after_resume["input"] == compared["input"][:len(after_resume["input"])]
    assert compared["input"] == repaired["input"][:len(compared["input"])]
    assert repaired["input"][-3]["encrypted_content"] == "trial-retry"
    floors = result.model_dump(mode="json", exclude_none=True)["floors"]
    assert sorted(floors, key=lambda part: part["z"]) == [floor(0, 4), floor(1, 3)]
    assert draft.workspace == shell and draft.drawing is None


def test_spatial_trials_are_ordered_checkpointed_and_skipped_on_submission(construction):
    repo, _ = construction
    checkpoint = development.DecisionState(stage=development.FURNISH)
    seen = []

    def trial(query):
        seen.append(query.name)
        return {"name": query.name}

    def respond(**request):
        tools = callable_tools(request)
        if not seen:
            assert tools == {"compare_layout"}
            return stream(calls=[("compare_layout", {"name": name}) for name in ("A", "A", "B")])
        assert "submit_design" in tools and checkpoint.lookup_rounds == 1
        assert [row["result"]["name"] for row in checkpoint.lookups] == ["A", "B"]
        return stream(calls=[("compare_layout", {"name": "C"}),
                             ("submit_design", {"comparison": "Clear entry", "adopt": "B"})])

    context = {"construction_workflow": True, "_trial": trial, "_decision": checkpoint}
    budget = Budget(Limits(), lambda _: None, construction=True)
    answer = asyncio.run(designer.decide(runner_for(respond), repo, development.FURNISH,
                                         development.SpatialChoice, context, None, budget))
    assert answer.adopt == "B" and seen == ["A", "B"] and checkpoint.lookup_rounds == 0
    assert budget.calls == 2 and budget.stage_usage[""].lookups == 2
    assert budget.stage_usage[""].cached_input_tokens == 100


def test_site_intent_follows_plan_and_checks_approach(designed_site):
    repo, geometry = designed_site
    repo.definitions["overmap_location"]["lot"] = {"id": "lot"}
    geometry["access"] = [{"id": "path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    direction = site_direction()
    direction.siting = siting.SiteIntent(
        setting="edge", placement="independent", parcels=[{"omt": [0, 0], "location": "lot"}],
        neighbors=[{"omt": [0, 0], "edge": "north", "outside": "trail", "relationship": "required",
                    "access": "pedestrian"}], setback_and_orientation="face trail",
    )
    draft = Draft(id="test", provider_consent=True, stage=development.ARCHITECTURE, direction=direction,
                  location_function="test_site", difficulty="test_difficulty", construction_workflow=True)
    development.apply(repo, draft, development.ArchitecturalSubmission(**geometry))
    restored = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    plan = restored.construction_plan
    assert plan.siting == direction.siting
    restored.stage = development.SCENE
    _, context = development.context(repo, restored)
    assert context["surroundings"]["north_up"] == [["trail?"], ["[lot]"]]
    face, = context["frontage_observed"]["faces"]
    assert face["first_boundary_depth_counts"] == {5: 7}
    assert face["legend"][face["rows"][0][3]] == "t_paving"
    assert context["frontage_observed"]["display_names"]["t_paving"] == "paving"
    plan.siting.neighbors[0].access = "vehicular"
    with pytest.raises(SpatialError, match="vehicular access"):
        Construction(repo, plan)
    plan.siting.neighbors[0].access = "shared"
    plan.access[0].span = (5, 6)
    plan.access.append(plan.access[0].model_copy(update={"id": "drive", "mode": "vehicular", "span": (3, 4)}))
    Construction(repo, plan)
    plan.siting.neighbors[0].edge = "east"
    plan.siting.parcels.append(siting.Parcel(omt=(1, 0), location="lot"))
    with pytest.raises(SpatialError, match="external face"):
        Construction(repo, plan)


def test_site_exclusions_are_distinct_from_profile_preferences(construction):
    repo, _ = construction
    repo.definitions["overmap_location"]["lot"] = {"id": "lot"}
    repo.definitions["region_settings"]["default"] = {"city": {
        "catalog": {"shop": {"family": "shops", "form": "wide", "preferences": ["vehicle"]}},
        "profiles": [{"id": "dense", "mix": [], "excluded_forms": ["wide"]}],
    }}
    assert "shop" in siting.discover(repo, ["vehicle"])["vehicle"]["catalog"]
    intent = siting.SiteIntent(setting="town", placement="settlement", profile="dense", preference="vehicle",
                               parcels=[{"omt": [0, 0], "location": "lot"}], neighbors=[],
                               setback_and_orientation="face street")
    siting.validate(repo, intent)
    intent.form = "wide"
    with pytest.raises(SpatialError, match="excludes wide"):
        siting.validate(repo, intent)


def test_direction_is_durable_but_alternatives_are_isolated(designed_site):
    repo, _ = designed_site
    draft = Draft(id="test", provider_consent=True, stage=development.DIRECTION, location_function="test_site",
                  difficulty="test_difficulty", construction_workflow=True)
    direction = site_direction()
    development.apply(repo, draft, direction)
    restored = Draft.model_validate_json(draft.model_dump_json())
    assert restored.stage == development.PROGRAM and restored.direction == direction
    _, context = development.context(repo, restored)
    assert context["direction"]["site"] == direction.options[1].model_dump()
    assert "options" not in context["direction"]


def test_drawings_and_traced_walls_use_plan_cells(construction):
    repo, geometry = construction
    drawing = development.Drawing(space="inside", rows=["D.D", ".c."], legend={"D": "f_desk", "c": "f_chair"})
    desks, chair = drawing.patterns()
    assert desks.anchors == [(0, 0), (2, 0)] and chair.anchors == [(1, 1)]
    del drawing.legend["c"]
    with pytest.raises(SpatialError, match="missing legend"):
        list(drawing.patterns())

    room = geometry["spaces"][1]
    del room["rect"]
    room["polygon"] = [[3, 6], [8, 6], [8, 10], [5, 10], [5, 8], [3, 8]]
    plan = Plan.model_validate(geometry)
    development.finish_layout(plan, {"inside": development.Finish(floor="t_floor", wall="t_wall")})
    cells = Construction(repo, Plan.model_validate_json(plan.model_dump_json(by_alias=True))).sketch.cells
    assert cells[4, 5, 0].terrain == "t_locked"
    assert cells[4, 8, 0].terrain == cells[4, 9, 0].terrain == "t_wall"
    assert cells[5, 8, 0].terrain == cells[3, 9, 0].terrain == "t_floor"


def test_asset_descriptions_inherit_independently_of_classification(tmp_path):
    from server.discovery import documents

    repo = fixture_repo(tmp_path, [
        {"type": "TOOL", "abstract": "base_tool", "name": "Pump", "description": "Native text",
         "//design": {"activities": ["repair"], "reward_tier": "common", "description": "Old wording"}},
        {"type": "TOOL", "id": "pump", "copy-from": "base_tool", "//design": {"description": "Air supply"}},
        {"type": "TOOL", "id": "other", "copy-from": "pump", "//design": {"activities": ["assembly"]}},
        {"type": "terrain", "id": "t_panel", "copy-from": "t_floor", "alias": "t_alias",
         "//design": {"description": "Raised platform"}},
        {"type": "furniture", "id": "f_special", "copy-from": "f_desk",
         "//design": {"placement": "restricted", "roles": ["surface"], "description": "A writing surface"}},
        {"type": "furniture", "id": "f_plain", "copy-from": "f_special", "//design": {}},
    ])
    item = designer.inspect_asset(repo, designer.InspectAsset(kind="item", id="pump"))
    assert item["description"] == "Native text"
    assert item["design"] == {"description": "Air supply", "activities": ["repair"], "reward_tier": "common"}
    assert repo.design.metadata("item", "other") == {"description": "Air supply", "activities": ["assembly"]}
    tile = designer.inspect_asset(repo, designer.InspectAsset(kind="terrain", id="t_alias"))
    assert tile["design"] == {"contexts": ["universal"], "description": "Raised platform",
                              "roles": [], "placement": "normal"}
    assert repo.design.metadata("furniture", "f_plain") == {
        "placement": "normal", "roles": [], "contexts": ["universal"], "description": "A writing surface",
    }
    assert ("terrain", "t_panel") in settings.index(repo)["platform"]
    row = next(row for row in documents(repo) if row["id"] == "other")
    for field in ("text", "summary"):
        assert all(row[field].count(term) == 1 for term in ("Air supply", "Native text", "Pump"))
        assert "Old wording" not in row[field]


def test_discovery_filters_before_limits_and_resumes_ranked_pages(tmp_path):
    tiles = [{"type": "furniture", "id": f"f_sample_{i:02}", "name": "sample unit",
              "//design": {"placement": "internal" if i < 12 else "normal", "roles": []}}
             for i in range(28)]
    tiles[-1]["name"] = "sample sample sample"
    tiles[-1]["//design"]["contexts"] = ["commercial"]
    repo = fixture_repo(tmp_path, tiles)
    tools = designer.construction_tools(repo, development.FURNISH, {}, set())
    shown = tools["browse_tiles"][2](designer.Palette(terms=["sample"]))
    assert len(shown) == 10
    query = designer.ClassifiedQuery(kind="furniture", query="sample")
    contract = {"function": {"placement_context": "industrial"}}
    first = designer.find_classified(repo, query, contract)
    query.after = first["next_after"]
    second = designer.find_classified(repo, query, contract)
    ids = [row["id"] for page in (first, second) for row in page["matches"]]
    assert ids[0] == tiles[-1]["id"]
    assert list(shown) == ids[:10]
    assert len(ids) == 16 and set(ids) == {tile["id"] for tile in tiles[12:]}
    assert second["next_after"] is None


@pytest.mark.parametrize("design_phrase", [True, False])
def test_discovery_requires_full_keyword_match_only_for_design_phrases(tmp_path, monkeypatch, design_phrase):
    from server import discovery

    # A native description alone should leave ordinary hybrid ranking intact.
    base = {"type": "furniture", "abstract": "base", "description": "A raised platform."}
    if design_phrase:
        base["//design"] = {"description": "A raised platform for loading."}
    repo = fixture_repo(tmp_path, [
        base,
        {"type": "furniture", "id": "f_complete", "copy-from": "base"},
        {"type": "furniture", "id": "f_partial", "name": "platform"},
        {"type": "furniture", "id": "f_near", "name": "freight dock"},
        {"type": "furniture", "id": "f_related", "name": "loading dock"},
    ])
    encoder = discovery.require_model()
    calls = []

    def embed(queries):
        calls.extend(queries)
        return [[1.0, 0.0] + [0.0] * 382 for _ in queries]

    def documents(texts):
        # The weaker semantic match ranks below the partial keyword hit in broad search.
        vectors = {"complete": [1.0, 0.0], "near": [0.96, 0.28], "related": [0.8, 0.6]}
        return [vectors.get(text.split(".")[0], [0.0, 1.0]) + [0.0] * 382 for text in texts]

    monkeypatch.setattr(encoder, "compute_query_embeddings", embed)
    monkeypatch.setattr(encoder, "compute_source_embeddings", documents)
    monkeypatch.setattr(discovery, "_encoder", lambda: encoder)
    ids = [tile["id"] for tile in repo.tiles("Raised platform", "furniture")]
    assert calls == ["raised platform"]
    assert ids[0] == "f_complete"
    assert set(ids) == {"f_complete", "f_partial", "f_related", "f_near"}
    assert (ids.index("f_related") < ids.index("f_partial")) == design_phrase


def test_fixture_priority_uses_native_id_then_full_display_name(tmp_path, monkeypatch):
    repo = fixture_repo(tmp_path, [
        {"type": "vehicle", "id": "platform", "name": "Rolling base", "parts": [{"x": 0, "y": 0}]},
        {"type": "vehicle", "id": "mobile", "name": {"str": "Platform"}, "parts": [{"x": 0, "y": 0}]},
        {"type": "furniture", "id": "f_base", "name": "PLATFORM"},
        {"type": "furniture", "id": "f_loading", "name": "Loading platform"},
    ])
    hits = [("vehicle", "platform"), ("furniture", "f_base"), ("vehicle", "mobile"), ("furniture", "f_loading")]
    monkeypatch.setattr(repo.discovery, "search", lambda kinds, q: [
        {"kind": kind, "id": ident, "_relevance_score": score}
        for score, (kind, ident) in enumerate(hits, 1)
    ])
    result = designer.find_classified(repo, designer.ClassifiedQuery(query="  Platform  "), None)
    assert [row["id"] for row in result["matches"]] == ["platform", "mobile", "f_base", "f_loading"]


def test_fixture_search_keeps_native_types_filters_and_history(tmp_path):
    repo = fixture_repo(tmp_path, [
        {"type": "furniture", "id": "f_pad", "name": "delivery platform", "//design": {"roles": ["surface"]}},
        {"type": "furniture", "id": "f_fake", "name": "delivery platform", "//design": {"placement": "internal"}},
        {"type": "vehicle", "id": "roller", "name": {"str": "delivery platform"},
         "parts": [{"x": -1, "y": 0}, {"x": 0, "y": 0}]},
        {"type": "vehicle", "id": "empty", "name": "delivery platform", "parts": []},
    ])
    tools = designer.construction_tools(repo, development.FURNISH, {}, set())
    find = tools["find_classified_assets"][2]
    browse = tools["browse_tiles"][2]
    result = find(designer.ClassifiedQuery(query="delivery"))
    matches = {m["kind"]: m for m in result["matches"]}
    assert {m["id"] for m in result["matches"]} == {"f_pad", "roller"}
    assert matches["furniture"]["place_as"] == "furniture"
    cart = matches["vehicle"]
    assert cart["place_as"] == "equipment" and (cart["width"], cart["depth"]) == (1, 2)
    assert cart["bounds_from_pivot_east"] == [-1, 0, 0, 0]
    assert designer.inspect_classified(repo, designer.ExactAsset(kind=cart["kind"], id=cart["id"]))["occupied"] == 2
    assert find(designer.ClassifiedQuery(query="delivery", role="surface"))["matches"] == [matches["furniture"]]
    for kind, match in matches.items():
        assert find(designer.ClassifiedQuery(kind=kind, query="delivery"))["matches"] == [match]
        assert list(browse(designer.Palette(layer=kind, terms=["delivery"]))) == [match["id"]]
    assert [t["id"] for t in repo.tiles("delivery")] == ["f_pad"]
    # A native ID without a usable footprint can still be looked up for inspection.
    assert set(designer.search_assets(repo, designer.FindAsset(kind="vehicle", query="delivery"))) == {"empty", "roller"}
    for tool, response in (
        ("find_classified_assets", result),
        ("browse_tiles", browse(designer.Palette(terms=["delivery"]))),
        ("find_asset", designer.search_assets(repo, designer.FindAsset(query="delivery"))),
    ):
        discovered = {}
        design_context.remember_assets(repo, discovered, {"tool": tool, "arguments": {}, "result": response})
        assert discovered == {"furniture": {"f_pad"}, "vehicle": {"roller"}}


def test_fixture_pagination_distinguishes_shared_ids(tmp_path):
    repo = fixture_repo(tmp_path, [
        {"type": kind, "id": f"unit_{n}", "name": "mobile", "parts": [{"x": 0, "y": 0}]}
        for n in range(7) for kind in ("furniture", "vehicle")
    ])
    query = designer.ClassifiedQuery(query="unit_4")
    first_two = designer.find_classified(repo, query, None)["matches"][:2]
    assert {(m["kind"], m["id"]) for m in first_two} == {("furniture", "unit_4"), ("vehicle", "unit_4")}
    browse = designer.construction_tools(repo, development.FURNISH, {}, set())["browse_tiles"][2]
    result = browse(designer.Palette(terms=["unit_4"]))
    assert {"furniture:unit_4", "vehicle:unit_4"} <= result.keys()
    query = designer.ClassifiedQuery(query="mobile")
    first = designer.find_classified(repo, query, None)
    query.after = first["next_after"]
    second = designer.find_classified(repo, query, None)
    keys = [(m["kind"], m["id"]) for page in (first, second) for m in page["matches"]]
    assert len(first["matches"]) == 12 and second["next_after"] is None
    assert len(keys) == len(set(keys)) == 14


def test_discovery_cache_and_vector_failure(tmp_path, monkeypatch):
    repo = fixture_repo(tmp_path)
    assert repo.tiles() and repo.discovery.table is None

    def unavailable(query):
        raise RuntimeError("offline")

    with monkeypatch.context() as patch:
        patch.setattr(repo.discovery, "_vector", unavailable)
        for term in ("desk", "f_desk"):
            with pytest.raises(RuntimeError, match="Local hybrid search failed"):
                repo.tiles(term)
    assert repo.tiles("desk")[0]["id"] == "f_desk"
    table = repo.discovery.table
    repo.refresh()
    assert repo.tiles("desk")[0]["id"] == "f_desk"
    assert repo.discovery.table.name == table.name and repo.discovery.table.version == table.version
    (tmp_path / "data/json/add.json").write_text(json.dumps([
        {"type": "furniture", "id": "f_new", "copy-from": "f_desk", "description": "adjustable"},
    ]))
    repo.refresh()
    assert repo.tiles("adjustable")[0]["id"] == "f_new"
    assert repo.discovery.table.name != table.name


def test_setting_discovery_uses_repository_and_refreshes(designed_site):
    repo, _ = designed_site
    query = settings.Search(concepts=["test surface", "unrelated"],
                            context="The counter has only two tiles available on the approach side of the entrance. "
                                    "Keep the staff worktop clear.")
    result = settings.search(repo, query, "test_site", ["test_service"])
    assert "f_test_bench" in result["test surface"]["name_or_role_matches"]["furniture"]
    assert "gap" in result["unrelated"]
    repo.refresh()
    assert repo.setting_index is None


def test_setting_intentions_are_scoped_and_recoverable(designed_site):
    repo, geometry, draft, program = study_inputs(designed_site)
    program.intentions = [
        settings.Intent(name="Arrival", space="front", expression="Greet visitors"),
        settings.Intent(name="Workbench", space="inside", expression="Serve from behind the desk"),
        settings.Intent(name="Shared use", space=None, expression="Separate staff and visitors"),
    ]
    program.study.areas = [["front"], ["inside", "isolated"]]
    development.apply(repo, draft, program)
    draft, _ = development.build_study(repo, draft, development.FirstLayout(**geometry))
    draft.stage = development.FURNISH
    draft.pending_areas = program.study.areas.copy()
    _, context = development.context(repo, draft)
    assert [settings.Intent.model_validate(row) for row in context["setting_intentions"]] == [
        program.intentions[0], program.intentions[2],
    ]
    assert "intentions" not in context["program"]
    with pytest.raises(SpatialError, match="active spaces"):
        development.apply(repo, draft, development.ComposeArea(retain=["front"], drop_intentions=["Workbench"]))
    entry = settings.Intent(name="Waiting", space="front", expression="A pause beside the entrance")
    development.apply(repo, draft, development.ComposeArea(retain=["front"], drop_intentions=["Arrival"],
                                                            new_or_changed=[entry]))
    resumed = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    assert resumed.functional_program.intentions == [*program.intentions[1:], entry]
    assert [row["name"] for row in development.context(repo, resumed)[1]["setting_intentions"]] == [
        "Workbench", "Shared use",
    ]
    resumed.stage = development.POPULATE
    assert len(development.context(repo, resumed)[1]["setting_intentions"]) == 3


def test_room_examples_separate_enclosures_and_keep_open_crops(designed_site):
    repo, _ = designed_site
    layout = ["|||||||", "|D.C|.D", "+...|C.", "|||||||"]
    terrain = {"|": "t_wall", "+": "t_locked"}
    furniture = {"C": "f_chair", "D": "f_desk"}
    cells = {(x, y): furniture[c] for y, row in enumerate(layout) for x, c in enumerate(row) if c in furniture}
    rows = [[{"terrain": terrain.get(c, "t_floor")} for c in row] for row in layout]
    rooms = furniture_examples.Rooms()
    rooms.observe(repo, "source", rows, cells, furniture_examples.groups(cells))
    assert rooms.count["f_desk"] == 2 and rooms.backed["f_desk"] == 2
    assert [whole for _, whole, _, _ in rooms.examples] == [True, False]
    sample, = rooms.select(repo, ["f_chair"])["examples"]
    assert sample["room"] == ("|||||", "|B.A|", "+...|", "|||||")
    assert sample["A_onward"] == ["f_chair", "f_desk"]
    assert not rooms.select(repo, ["absent"])


def test_furniture_examples_preserve_connections_and_can_be_placed(designed_site, monkeypatch):
    repo, _ = designed_site
    cells = ["DD...", "CC.D.", "...D.", "....D"]
    legend = {"D": "f_desk", "C": "f_chair"}
    rows = [[{"furniture": legend.get(c), "terrain": "t_floor"} for c in row] for row in cells]
    monkeypatch.setattr(repo, "maps", lambda q, limit: [{"key": "a", "kind": "overmap", "id": "office"}])
    monkeypatch.setattr(repo, "document", lambda key: {"cells": rows})
    sample = furniture_examples.examples(repo, ["office", "shop"], list(legend.values()))["f_desk"]
    assert sample["footprints"] == {"1x2": 2, "1x1": 1}
    assert furniture_examples.inventories(repo, "office") == {frozenset(legend.values()): 1}
    assert not furniture_examples.inventories(repo, "shop")
    drawing = development.StationPlan(space="inside", legend=sample["legend"], stations=[
        development.Station(name="group", at=(1, 1), rows=sample["rows"]),
    ])
    group, = drawing.patterns()
    assert [part.asset for part in group.parts] == ["f_desk", "f_desk", "f_chair", "f_chair"]
    assert group.anchors == [(1, 1)]


def test_station_transform_and_repeat_preserve_local_coordinates():
    stamp = development.Station(name="pair", rows=["AB", "C."], at=(1, 0), mirror=True, turn=90,
                                repeat=2, stride=(3, 0))
    layout = development.StationPlan(space="area", stations=[stamp], legend={"A": "a", "B": "b", "C": "c"})
    assert layout.draw().rows == ["..B..B", ".CA.CA"]
    group, = layout.patterns()
    assert group.place((4, 5)).anchors == [(6, 5), (9, 5)]
    assert [(p.at, p.asset) for p in group.parts] == [((0, 0), "b"), ((-1, 1), "c"), ((0, 1), "a")]
    path = development.StationPlan(space="walk", legend={}, stations=[
        development.Station(name="clear", at=(0, 0), rows=["..."]),
    ])
    study = development.DrawnStudy(operation="repair", compression="shared", visible_evidence="bench",
                                   route_choices="entry", areas=[["walk", "area"]], use_of_land="yard",
                                   composition="compact", strategies=["shed", "yard"], drawings=[path, layout])
    assert study.drawings == [layout] and study.areas == [["walk", "area"]]
    stamp.stride = (5, 0)
    compact = layout.compact()
    assert compact.draw().rows == layout.draw().compact().rows
    assert next(compact.patterns()).name == group.name
    stamp.stride = (1, 0)
    with pytest.raises(SpatialError, match="overlaps"):
        layout.draw()


def test_parallel_runs_require_matching_shapes_and_a_clear_surface():
    cells = {(x, y): "fixture" for x in (0, 2, 4) for y in (0, 1)}
    rows = [[{"terrain": "floor"} for _ in range(5)] for _ in range(2)]
    objects = list(furniture_examples.groups(cells))
    pair = ("fixture", (1, 2, 2, 0))
    assert list(furniture_examples.parallel_runs(rows, cells, objects)) == [pair, pair]
    rows[0][1]["terrain"] = "wall"
    assert list(furniture_examples.parallel_runs(rows, cells, objects)) == [pair]
    cells[3, 1] = "cabinet"
    assert not list(furniture_examples.parallel_runs(rows, cells, list(furniture_examples.groups(cells))))


def test_spatial_trial_is_isolated_and_replayed_on_resume(designed_site):
    repo, geometry = designed_site
    repo.definitions["overmap_location"]["lot"] = {"id": "lot"}
    geometry["access"] = [{"id": "path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    plan = Plan(**geometry, siting=siting.SiteIntent(
        setting="town", placement="independent", parcels=[{"omt": [0, 0], "location": "lot"}],
        neighbors=[], setback_and_orientation="north"))
    draft = Draft(id="test", provider_consent=True, stage=development.FURNISH, location_function="test_site",
                  difficulty="test_difficulty", construction_workflow=True, construction_plan=plan,
                  direction=site_direction(), pending_areas=[["inside"]])
    benches = development.StationPlan(space="inside", legend={"D": "f_desk"}, stations=[
        development.Station(name="bench", at=(1, 2), rows=["D.D"]),
    ])
    settled = draft.model_copy(deep=True)
    development.apply(repo, settled, development.ComposeArea(add=[benches]))
    assert settled.stage == development.POPULATE and not settled.comparing
    settled.pending_areas = [["inside"]]
    group, = settled.construction_plan.arrangements
    shift = development.ComposeArea(retain=["inside"], shifts={group.name: (1, 0)})
    moved = development.compose_area(repo, settled, shift)
    assert moved.arrangements[0].anchors == [(x + 1, y) for x, y in group.anchors]
    assert moved.arrangements[0].parts == group.parts
    removal = development.ComposeArea(retain=["inside"], remove=[group.name])
    assert not development.compose_area(repo, settled, removal).arrangements
    assert settled.construction_plan.arrangements == [group]
    settled.pending_areas = [["front"]]
    removal.retain = ["front"]
    with pytest.raises(SpatialError, match="active spaces"):
        development.compose_area(repo, settled, removal)
    shift.retain = ["front"]
    with pytest.raises(SpatialError, match="active area"):
        development.compose_area(repo, settled, shift)
    development.apply(repo, draft, development.ComposeArea(add=[benches], compare=True))
    assert development.submission_model(draft) is development.SpatialChoice
    draft.decision = development.DecisionState(stage=development.FURNISH)
    _, context = development.context(repo, draft)
    assert "direction" not in context and "program" not in context
    assert draft.construction_plan.arrangements[0].name.endswith("bench")
    draft.decision.lookups.append({"tool": "compare_layout", "arguments": {}, "result": {"error": "invalid"}})
    change = development.Alternative(name="seat", add=[development.StationPlan(
        space="inside", legend={"C": "f_chair"}, stations=[development.Station(name="seat", at=(2, 1), rows=["C"])],
    )])
    result = context["_trial"](change)
    assert result["spaces"]["inside"]["scale"]["furnished"] == 3
    assert len(draft.construction_plan.arrangements) == 1
    with pytest.raises(SpatialError, match="successful trial"):
        development.apply(repo, draft, development.SpatialChoice(comparison="not validated", adopt="seat"))
    assert draft.comparing and draft.composition is None
    draft.decision.lookups.append({"tool": "compare_layout", "arguments": change.model_dump(), "result": result})
    restored = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    choice = development.SpatialChoice(comparison="Access preserved", adopt="seat")
    site = development.apply(repo, restored, choice)
    assert restored.stage == development.POPULATE and not restored.comparing
    assert site.sketch.cells[5, 7, 0].furniture == "f_chair"
    assert site.sketch.cells[4, 8, 0].furniture == "f_desk"


def test_trial_patterns_and_area_checkpoint(designed_site, monkeypatch):
    repo, geometry = designed_site
    geometry["access"] = [{"id": "entry_path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    draft = Draft(id="test", provider_consent=True, stage=development.PROGRAM, location_function="test_site",
                  difficulty="test_difficulty", construction_workflow=True)
    program = development.Program(
        title="Test", identity="Service", occupants="Workers", player_experience="Explore",
        loot="Tools", threats="Threats", site="Lot",
        provisions=[{"need": "Support", "space": "inside", "representation": "Desk and seat",
                     "evidence": ["f_desk", "f_chair", "t_paving"]}],
        spaces=[development.Purpose(name=row["name"], purpose="Equipment", activities=row.get("activities", []),
                                    capacity="Two", relationships="Adjacent", access="service", requirements="Work")
                for row in geometry["spaces"]],
        study=development.Study(
            operation="Service", compression="Two stations", visible_evidence="Equipment", route_choices="Entry",
            areas=[["front", "isolated"], ["inside"]],
            patterns=[development.Pattern(name="stations", space="inside", anchors=[(0, 1)], repeat=2,
                                          stride=(2, 0), parts=[{"asset": "f_desk", "at": [0, 0]}])],
        ),
    )
    overlap = program.model_copy(deep=True)
    overlap.study.patterns[0].stride = (0, 0)
    with pytest.raises(SpatialError, match="overlaps"):
        development.apply(repo, draft, overlap)
    development.apply(repo, draft, program)
    _, context = development.context(repo, draft)
    assert context["trial_fit"]["inside"] == {"minimum_wh": [3, 2], "furniture_cells": 2}
    trial = draft.model_copy(deep=True)
    changed = development.Drawing(space="inside", rows=["....", "DD.."], legend={"D": "f_desk"})
    development.apply(repo, trial, development.FirstLayout(**geometry, redraw=[changed]))
    assert trial.construction_plan.arrangements[0].anchors == [(3, 7), (4, 7)]
    assert trial.functional_program.study.drawings == [changed] and not trial.functional_program.study.patterns
    assert not draft.functional_program.study.drawings
    trial = draft.model_copy(deep=True)
    spaced = development.Drawing(space="inside", rows=[".....", ".....", "D...D"], legend={"D": "f_desk"})
    trial.functional_program.study.patterns = []
    trial.functional_program.study.drawings = [spaced]
    fit = development.trial_fit(repo, trial.functional_program)["inside"]
    assert fit["compact_wh"] == (3, 2) and fit["compact_rows"] == ["...", "D.D"]
    development.apply(repo, trial, development.FirstLayout(**geometry, compact_spaces=["inside"]))
    assert trial.construction_plan.arrangements[0].anchors == [(3, 7), (5, 7)]
    assert spaced.rows == [".....", ".....", "D...D"]
    layout = development.submission_model(draft)(**geometry, shifts={"stations": (1, 1)})
    development.apply(repo, draft, layout)
    assert draft.construction_plan.arrangements[0].anchors == [(4, 8), (6, 8)]
    assert draft.stage == development.POPULATE and not draft.pending_areas
    # A persisted legacy area queue still resumes with its original vocabulary.
    draft.stage = development.FURNISH
    draft.pending_areas = program.study.areas.copy()
    _, context = development.context(repo, draft)
    prompt = construction_prompt(draft.stage, context)
    assert not prompt["provisions"]
    assert prompt["develop_only"] == ["front", "isolated"] and not prompt["arrangements"]
    with pytest.raises(SpatialError, match="only arrangements"):
        development.apply(repo, draft, development.FurnishingFit(arrangements=draft.construction_plan.arrangements))
    development.apply(repo, draft, development.FurnishingFit(arrangements=[]))
    resumed = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    assert resumed.pending_areas == [["inside"]] and resumed.stage == development.FURNISH
    _, resumed_context = development.context(repo, resumed)
    detail, = construction_prompt(resumed.stage, resumed_context)["provisions"]
    assert detail["present"] == ["f_desk"] and detail["unseen"] == ["f_chair", "t_paving"]
    extra = development.Drawing(space="inside", rows=["..c"], legend={"c": "f_chair"})
    area = resumed.model_copy(deep=True)
    area.direction = site_direction()
    assert development.submission_model(area) is development.ComposeArea
    _, editor = development.context(repo, area)
    before = area.model_dump()
    checked = editor["_check_area"](development.ComposeArea(retain=["inside"]))
    assert checked["spaces"]["inside"]["rows_from_minus_one"][3][1:-1] == ".A.A."
    assert checked["spaces"]["inside"]["rows_from_minus_one"][0][1:-1] == "|++||"
    diagonal = development.Drawing(space="inside", rows=[".....", "D....", ".C..."],
                                   legend={"D": "f_desk", "C": "f_chair"})
    check = editor["_check_area"](development.ComposeArea(drawings=[diagonal]))
    assert check["spacing"]["inside"]["corner_touch"] == [["f_desk", 0, 1, "f_chair", 1, 2]]
    joined = diagonal.model_copy(update={"rows": [".....", "DD...", ".C..."]})
    assert not editor["_check_area"](development.ComposeArea(drawings=[joined]))["spacing"]

    async def preview(query):
        assert query.proposal == development.ComposeArea(drawings=[joined])
        return FloorImage(0, (0, 0, 1, 1), "Engine preview", PNG_HEADER + b"0" * 8 + pack(">II", 32, 32))

    def respond(**request):
        prompt, content = decision_prompt(request)
        if not prompt["tool_results"]:
            return stream(calls=[
                ("check_area", {"save_as": "outside", "retain": ["front"]}),
                ("check_area", {"save_as": "joined", "drawings": [joined.model_dump()]}),
                ("preview_area", {"trial": "joined", "space": "inside"}),
            ])
        assert "active space" in prompt["tool_results"][0]["result"]["error"]
        assert prompt["furnishing_trials"] == ["joined"] and content[-1]["type"] == "input_image"
        return stream({"trial": "joined"}, "select_furnishing")

    budget = Budget(Limits(), lambda _: None, construction=True)
    chosen = asyncio.run(designer.decide(runner_for(respond), repo, area.stage, development.ComposeArea,
                                         {**editor, "_preview_area": preview}, None, budget))
    assert chosen == development.ComposeArea(drawings=[joined])
    assert area.model_dump() == before
    with pytest.raises(SpatialError, match="active space"):
        development.apply(repo, area, development.ComposeArea(drawings=[], retain=["front"]))
    outside = development.Drawing(space="inside", rows=[".....p"], legend={"p": "t_paving"})
    with pytest.raises(SpatialError, match="outside"):
        development.apply(repo, area, development.ComposeArea(drawings=[outside]))
    assert area.construction_plan == resumed.construction_plan
    pavement = development.Drawing(space="inside", rows=[".....", "DD pp"], legend={"D": "f_desk", "p": "t_paving"})
    replacement = development.apply(repo, area, development.ComposeArea(drawings=[pavement]))
    assert [a.anchors for a in replacement.plan.arrangements] == [[(3, 7), (4, 7)]]
    assert replacement.plan.areas[-1].rect == (6, 7, 8, 8)
    assert replacement.sketch.cells[7, 7, 0].terrain == "t_paving"
    assert area.stage == development.POPULATE
    _, population_context = development.context(repo, area)
    detail, = construction_prompt(area.stage, population_context)["provisions"]
    assert detail["present"] == ["f_desk", "t_paving"] and detail["unseen"] == ["f_chair"]
    amended = development.edit_submission(repo, resumed, development.FurnishingFitEdit(overlays=[extra]))
    assert [a.anchors for a in amended.arrangements] == [[(4, 8), (6, 8)], [(5, 6)]]
    monkeypatch.setattr(repo.arrangements, "drawing", lambda _: {"rows": ["C"], "legend": {"C": "f_chair"}})
    edit = development.FurnishingEdit(overlays=[{"space": "inside", "stations": [
        {"name": "seat", "layout": "seat_group", "at": [2, 0]},
    ]}])
    layered = development.edit_submission(repo, resumed, edit)
    assert [a.anchors for a in layered.arrangements] == [[(4, 8), (6, 8)], [(5, 6)]]
    assert layered.arrangements[-1].parts[0].asset == "f_chair"
    assert len(resumed.construction_plan.arrangements) == 1
    _, context = development.context(repo, resumed)
    assert context["workspace"]["inside"]["rows_from_nw"][2] == ".F.F."
    assert context["workspace"]["inside"]["scale"] == {"cells": 20, "furnished": 2, "away_from_edges": 2}
    site = development.apply(repo, resumed, development.edit_submission(repo, resumed, development.FurnishingFitEdit()))
    assert resumed.stage == development.POPULATE and not resumed.pending_areas
    assert site.sketch.cells[6, 8, 0].furniture == "f_desk"
    _, context = development.context(repo, resumed)
    lot = design_evidence.lot_evidence(site)
    prompt = construction_prompt(resumed.stage, context)
    assert "lot_evidence" not in prompt
    assert set(prompt["spatial_evidence"]["inside"]) == {"steps_if_unlocked", "clear_steps_from_frontage"}
    assert lot["ground_cells"] == 576 and lot["unnamed_base_cells"] == 576 - 20 - 20 - 16 - 7
    assert context["spatial_evidence"]["inside"]["largest_clear_xyxy"] == (3, 6, 7, 7)
    assert context["spatial_evidence"]["inside"]["footprints"] == {"f_desk": {"1x1": 2}}
    assert context["spatial_evidence"]["front"]["clear_steps_from_frontage"] == 3
    assert context["spatial_evidence"]["inside"]["steps_if_unlocked"] == 6

    population = development.ConstructionPopulation.model_validate({"stock": [
        {"furnishing": "stations", "asset": "f_desk", "at": [4, 8], "item_group": "test_stock", "primary_reward": True},
    ]})
    failure = {**context, "issue": {"code": "population", "position": [4, 8, 0]},
               "rejected_proposal": population.model_dump(mode="json")}
    repair = design_context.repair_prompt(development.ConstructionPopulation, failure)
    assert set(repair["stock_choices"]) == {"inside"} and set(repair["records"]) == {"stock:0"}
    development.apply(repo, resumed, population)
    assert resumed.stage == "compile"
    assert development.SCENE not in resumed.summary()["completed"]
    resumed.stage = development.REVISE
    route = development.submission_model(resumed)(stage=development.SCENE, reason="Revise the grounds")
    development.apply(repo, resumed, route)
    assert resumed.stage == development.SCENE
    _, context = development.context(repo, resumed)
    path, = context["reward_paths"]
    assert path["via"] == [] and path["steps"] > 7  # Detour around the locked opening.
    with monkeypatch.context() as patch:
        enclosed = development.construct(repo, resumed)
        walkable = enclosed.walkable
        patch.setattr(enclosed, "walkable", lambda p: 3 <= p[0] <= 7 and walkable(p))
        locked, = design_evidence.reward_paths(enclosed)
        assert locked["steps"] is None and locked["steps_if_unlocked"] == 7
        assert locked["via"] == ["entry"] and locked["avoiding_first_opening"] == {"steps": None}
        patch.setattr(resumed.construction_plan.openings[0], "terrain", "t_floor")
        shortcut, = design_evidence.reward_paths(development.construct(repo, resumed))
        assert shortcut["via"] == ["entry"] and shortcut["steps"] == 7
        assert shortcut["avoiding_first_opening"] == {"steps": path["steps"], "via": []}
    development.apply(repo, resumed, development.RevisionRoute(stage=development.FURNISH, reason="Adjust workstations"))
    development.apply(repo, resumed, development.Furnishings(arrangements=resumed.construction_plan.arrangements))
    assert resumed.stage == "compile"
    resumed.stage = development.REVISE
    development.apply(repo, resumed, route)
    original = resumed.construction_plan
    scene = development.Scene.model_validate({
        "ground": [{"terrain": "t_paving", "points": [[12, 13]], "rectangles": [[8, 12, 10, 13]]}],
        "arrangements": [{"name": "seating", "space": "isolated", "anchors": [[12, 12]], "stride": [2, 0],
                          "repeat": 2, "parts": [{"asset": "f_chair", "at": [0, 0]}]}],
    })
    scene.arrangements[0].anchors = [(13, 13)]
    with pytest.raises(SpatialError, match="reserved"):
        development.apply(repo, resumed, scene)
    assert resumed.construction_plan == original and len(original.areas) == 1
    scene.arrangements[0].anchors = [(12, 12)]
    site = development.apply(repo, resumed, scene)
    assert resumed.stage == "compile" and resumed.construction_plan.population == population
    assert site.sketch.cells[12, 13, 0].terrain == site.sketch.cells[9, 12, 0].terrain == "t_paving"
    assert site.sketch.cells[14, 12, 0].furniture == "f_chair"
    capture = {"generation": {"origin": [1, 0, 0], "rotation": 0},
               "floors": [{"tiles": [{"position": [28, 8, 0]}, {"position": [29, 8, 0]}]}],
               "items": [{"position": [28, 8, 0], "id": "a"}, {"position": [29, 8, 0], "id": "b"}]}
    details = design_evidence.observed_contents(site, capture)["inside"]
    assert details["item_sites"] == [((4, 8, 0), "f_desk", [("a", 1)]), ((5, 8, 0), "t_floor", [("b", 1)])]

    first = development.Scene.model_validate({"items": [{"at": [5, 8], "item": "a"}]})
    placed = development.develop_scene(original, first)
    moved = development.develop_scene(placed, development.Scene.model_validate({
        "remove_items": [0], "items": [{"at": [4, 8], "item": "a"}],
    }))
    shifted = development.develop_scene(moved, development.Scene(shifts={"stations": (1, 0)}))
    assert shifted.arrangements[0].anchors == [(5, 8), (7, 8)]
    assert shifted.population.stock[0].at == shifted.population.items[0].at == (5, 8)
    assert placed.population.items[0].at == (5, 8)
    assert len(moved.population.items) == 1 and moved.population.items[0].at == (4, 8)
    with pytest.raises(SpatialError, match="indices"):
        development.develop_scene(placed, development.Scene(remove_items=[1]))

    resumed.stage = development.REVIEW
    resumed.repairs = development.MAX_REVIEW_CORRECTIONS
    finding = development.ReviewFinding(severity="significant", issue="Unresolved", correction="Move the bench",
                                        player_test="The bench is accessible",
                                        stage=development.FURNISH)
    with pytest.raises(SpatialError, match="Unresolved"):
        development.apply(repo, resumed, development.Review(findings=[finding]))
    assert resumed.stage == development.REVIEW
    _, context = development.context(repo, resumed)
    assert "review_findings" not in context
    assert context["verify_after_changes"] == ["The bench is accessible"]
    context["direction"] = site_direction().intent()
    review_prompt = construction_prompt(resumed.stage, context)
    assert review_prompt["program"]["identity"] == program.identity
    assert not {"loot", "threats"}.intersection(review_prompt["program"])
    assert "risk_reward_and_retreat" not in review_prompt["direction"]
    resumed.status = "failed"
    resumed.issues = [{"code": "construction_review", "message": "Unresolved"}]
    engine = Generation(repo)
    engine.check = lambda ident, version: resumed.model_copy(deep=True)
    engine.launch = lambda draft: draft
    retry = engine.resume(resumed.id, Resume(version=resumed.version))
    assert retry.stage == development.FURNISH and retry.review_findings == [finding]
    finding.stage = development.SCENE
    with pytest.raises(SpatialError, match="Unresolved"):
        development.apply(repo, resumed, development.Review(findings=[finding]))
    resumed.repairs = development.MAX_REVIEW_CORRECTIONS - 1
    development.apply(repo, resumed, development.Review(findings=[finding]))
    assert resumed.stage == development.SCENE and resumed.repairs == development.MAX_REVIEW_CORRECTIONS
    development.apply(repo, resumed, development.Scene())
    assert resumed.stage == "compile"


def test_repair_checks_report_multiple_conflicts_without_changing_geometry():
    plan = {"spaces": [
        {"rect": [1, 1, 5, 5], "name": "one", "approach": [2, 3]},
        {"rect": [4, 4, 8, 8], "name": "two", "approach": [8, 6]},
    ]}
    outside, overlap = development.spatial_checks(plan)
    assert outside[2][0] == (7, 6, 0)
    assert overlap == ["two", "overlaps", "one", (4, 4, 0)]
    assert plan["spaces"][1]["approach"] == [8, 6]


@pytest.mark.parametrize("choice", ["keep_original", "adopt_candidate", "budget", "invalid", "native", "blocking"])
def test_optional_revision_keeps_validated_fallback_across_checkpoints(designed_site, monkeypatch, choice):
    repo, geometry = designed_site
    geometry["access"] = [{"id": "entry_path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    geometry["arrangements"] = [
        fixture_arrangement("bench", "inside", [6, 8], {"asset": "f_desk", "at": [0, 0]}),
    ]
    geometry["population"] = {"stock": [
        {"furnishing": "bench", "asset": "f_desk", "item_group": "test_stock", "primary_reward": True},
    ]}
    plan = Plan.model_validate(geometry)
    draft = Draft(id="a" * 32, content_id="test_revision", construction_workflow=True, provider_consent=True,
                  stage="compile", construction_plan=plan, location_function=plan.location_function,
                  difficulty=plan.difficulty)
    verdict = dict(massing_and_approach="ok", largest_voids_and_working_scale="ok",
                   building_completeness="ok", brief_and_observable_evidence="ok")

    def validate(repo, draft, outputs, cancelled):
        if choice == "native" and draft.baseline:
            raise SpatialError("native_content", "Candidate failed native generation")
        return fingerprint(repo.root), ["verified"], {
            "generation": {"origin": [0, 0, 0], "rotation": 0}, "revision": draft.construction_revision, "floors": [],
        }

    def render(_root, source, bounds, **options):
        revision = 0 if isinstance(source, dict) else json.loads(source.read_bytes())["revision"]
        return [FloorImage(z, extent, "native generated", bytes([revision])) for z, extent in bounds.items()]

    monkeypatch.setattr("server.generation.render_floor_images", render)

    interrupted = False

    async def decide(client, repo, stage, model, context, sketch, budget):
        nonlocal interrupted
        saved = engine.load(draft.id)
        if stage == development.SCENE:
            if choice == "blocking":
                assert saved.baseline is None
                raise budget.exhausted("tokens")
            assert saved.baseline.plan == plan
            prompt = construction_prompt(stage, context)
            assert list(prompt["records"]) == ["spaces:2"]
            assert "bench" not in json.dumps(prompt)
            if choice == "adopt_candidate" and not interrupted:
                interrupted = True
                raise InterruptedError
            if choice == "budget":
                raise budget.exhausted("tokens")
            if choice == "invalid":
                raise SpatialError("geometry", "Unavailable cell")
            return development.Scene.model_validate({"ground": [{"points": [[12, 13]], "terrain": "t_paving"}]})
        if model == development.TrialVerdict:
            assert [image.png for image in context["_floor_images"]] == [b"\x01", b"\x00"]
            return model(**verdict, findings=[], choice=choice, comparison="Observed effect")
        return development.SiteVerdict(**verdict, findings=[dict(
            severity="blocking" if choice == "blocking" else "significant",
            stage=development.SCENE, issue="Unclear use", region={"z": 0, "rect": [12, 12, 16, 16]},
            correction="Mark a path", player_test="Recognize the activity",
        )])

    async def check():
        engine.launch(draft)
        await engine.runs[draft.id].task
        if interrupted:
            saved = engine.load(draft.id)
            assert saved.issues[0]["code"] == "interrupted"
            engine.resume(saved.id, Resume(version=saved.version))
            await engine.runs[saved.id].task

    engine = Generation(repo, provider=provider, decide=decide, validate=validate)
    asyncio.run(check())
    result = engine.load(draft.id)
    if choice == "blocking":
        assert result.status == "failed" and result.issues[0]["code"] == "budget"
        assert result.baseline is None and result.revision_log[-1].outcome == "required"
        assert result.summary()["review_report"]["blockers"] == ["Unclear use"]
        return
    assert result.status == "ready", result.issues
    assert result.baseline is None
    adopted = choice == "adopt_candidate"
    assert result.revision_log[-1].outcome == ("adopted" if adopted else "abandoned"), result.revision_log
    assert (result.construction_plan != plan) == adopted
    assert json.loads(engine.capture_path(result).read_bytes())["revision"] == int(adopted)
    from io import BytesIO
    from zipfile import ZipFile
    _, archive = engine.export(result.id, result.version)
    with ZipFile(BytesIO(archive)) as bundle:
        report = json.loads(bundle.read("validation.json"))
    assert report == result.summary()["review_report"]
    assert not report["blockers"]
    assert bool(report["warnings"]) != adopted


def test_construction_revisions_coordinate_furnishings_population_and_intent(designed_site):
    repo, geometry = designed_site
    geometry["access"] = [{"id": "entry_path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    geometry["arrangements"] = [
        fixture_arrangement("bench", "inside", [6, 8], {"asset": "f_desk", "at": [0, 0]}),
    ]
    geometry["population"] = {"stock": [
        {"furnishing": "bench", "asset": "f_desk", "item_group": "test_stock", "primary_reward": True},
    ]}
    existing = Plan.model_validate(geometry)
    front = development.Purpose(name="front", purpose="Receive equipment", activities=["test_support"],
                                capacity="One customer", relationships="Outside the workshop",
                                access="public", requirements="Keep the entry path clear.")
    inside = development.Purpose(name="inside", purpose="Rebuild equipment", activities=["test_service"],
                                 capacity="Four mechanics", relationships="Beside parts storage",
                                 access="service", requirements="Keep a working approach around each bench.")
    program = development.Program(title="Workshop", identity="Equipment servicing", occupants="Mechanics",
                                  player_experience="Discover an interrupted repair", loot="Tools and parts",
                                  threats="Wandering threats", site="Service lot", spaces=[front, inside])
    draft = Draft(id="test", provider_consent=True, stage=development.FURNISH, revision="Replace the bench.",
                  construction_plan=existing, functional_program=program,
                  location_function=existing.location_function, difficulty=existing.difficulty)
    arrangement = fixture_arrangement("new_bench", "inside", [6, 8], {"asset": "f_test_bench", "at": [0, 0]})
    refurnish = development.Furnishings.model_validate({"arrangements": [arrangement]})
    with pytest.raises(SpatialError, match="bench"):
        development.apply(repo, draft, refurnish)
    assert draft.construction_plan == existing

    development.apply(repo, draft, refurnish.model_copy(update={"population": development.ConstructionPopulation()}))
    assert draft.stage == development.POPULATE and not draft.construction_plan.population.stock
    with pytest.raises(SpatialError, match="reward"):
        development.apply(repo, draft, development.ConstructionPopulation())
    stock = existing.population.stock[0].model_copy(update={"furnishing": "new_bench", "asset": "f_test_bench"})
    coordinated = development.ConstructionPopulation(stock=[stock])
    draft.stage = development.FURNISH
    development.apply(repo, draft, refurnish.model_copy(update={"population": coordinated}))
    assert draft.stage == "compile" and draft.construction_plan.population == coordinated

    draft.stage = development.ARCHITECTURE
    current = draft.construction_plan
    patch = development.ShellPatch(edits=[{"collection": "reserves", "value": [4, 6]}])
    amended = patch.apply(current.model_dump(by_alias=True), development.ArchitecturalRevision)
    assert amended.reserves[-1] == (4, 6)
    assert amended.population == current.population and amended.arrangements == current.arrangements
    architecture = current.model_dump(mode="json", by_alias=True, exclude={"arrangements", "population"})
    amended = patch.apply(architecture, development.ArchitecturalRevision)
    assert not {"arrangements", "population"} & amended.model_fields_set
    development.apply(repo, draft, development.ArchitecturalRevision.model_validate(architecture))
    assert draft.construction_plan == current and draft.functional_program == program

    draft.stage = development.ARCHITECTURE
    architecture["spaces"][1]["name"] = "repair_bay"
    architecture["openings"][0]["connects"][1] = architecture["routes"][0]["connects"][1] = "repair_bay"
    architecture.update(
        arrangements=[{**arrangement, "space": "repair_bay"}],
        population={},
        program=program.model_dump(mode="json"),
    )
    with pytest.raises(SpatialError, match="constructed spaces.*inside"):
        development.apply(repo, draft, development.ArchitecturalRevision.model_validate(architecture))
    assert draft.construction_plan == current and draft.functional_program == program

    architecture["program"]["spaces"][1].update(name="repair_bay", capacity="Three mechanics")
    development.apply(repo, draft, development.ArchitecturalRevision.model_validate(architecture))
    assert draft.stage == development.POPULATE
    assert not draft.construction_plan.population.stock
    _, context = development.context(repo, draft)
    bay = next(space for space in construction_prompt(draft.stage, context)["working_spaces"]
               if space["name"] == "repair_bay")
    assert bay["intent"]["capacity"] == "Three mechanics" and bay["activities"] == ["test_service"]

    draft.stage = development.ARCHITECTURE
    draft.review_findings = [
        development.ReviewFinding(severity="significant", stage=stage, issue="Needs correction",
                                  correction=correction)
        for stage, correction in [(development.ARCHITECTURE, "Improve the service layout."),
                                  (development.FURNISH, "Improve the bench fit."),
                                  (development.POPULATE, "Improve the stock.")]
    ]
    _, context = development.context(repo, draft)
    assert [finding["stage"] for finding in context["review_findings"]] == [development.ARCHITECTURE]
    development.apply(repo, draft, development.ArchitecturalRevision.model_validate({
        **architecture, "population": coordinated.model_dump(mode="json"),
    }))
    assert draft.stage == development.FURNISH
    with pytest.raises(SpatialError, match="earlier stages") as rejected:
        development.apply(repo, draft, development.RevisionRoute(
            stage=development.POPULATE, reason="Continue with stock.",
        ))
    assert rejected.value.issue["code"] == "design" and draft.stage == development.FURNISH
    development.apply(repo, draft, development.Furnishings(arrangements=draft.construction_plan.arrangements))
    assert draft.stage == development.POPULATE
    development.apply(repo, draft, coordinated)
    assert draft.stage == "compile"


def test_construction_development_resumes_and_validates_scoped_revisions(designed_site, monkeypatch):
    from server.generation import ConstructionLimits

    repo, geometry = designed_site
    repo.definitions["overmap_location"]["lot"] = {"id": "lot"}
    geometry["access"] = [{"id": "entry_path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    geometry["spaces"][0]["supports"] = ["test_service"]
    geometry["floors"] = [
        {"z": 0, "tiles": [[0, 0], [1, 0]], **{key: geometry.pop(key) for key in (
            "base", "spaces", "areas", "boundaries", "openings",
        )}},
        {"z": 1, "tiles": [[1, 0]], "base": "t_floor"},
    ]
    architecture = Plan.model_validate(geometry)
    program = development.Program(
        title="Service shop", identity="A neighborhood service shop.", occupants="Two mechanics.",
        player_experience="Explore from the front to the bench.", loot="Spare equipment.",
        threats="Occasional encounters.", site="A modest lot.",
        spaces=[
            development.Purpose(
                name=space["name"], purpose="Work and storage", activities=space.get("activities", []),
                supports=space.get("supports", []), capacity="One worker", relationships="Near other shop spaces",
                access="service", requirements="Keep the approach clear",
            ) for space in geometry["floors"][0]["spaces"]
        ],
    )
    furnishings = development.Furnishings.model_validate({"arrangements": [
        {"name": "bench", "space": "inside", "anchors": [[6, 8]],
         "parts": [{"asset": "f_desk", "at": [0, 0]}]},
    ]})
    population = development.ConstructionPopulation.model_validate({"stock": [
        {"furnishing": "bench", "asset": "f_desk", "item_group": "test_stock", "primary_reward": True},
    ], "encounters": [{"space": "inside", "group": "GROUP_TEST", "at": [7, 8], "population": [0, 2]}]})
    bounds = {0: (0, 0, 47, 23), 1: (24, 0, 47, 23)}
    capture = {"generation": {"origin": [10, 20, 0], "rotation": 0}, "floors": []}

    # Exercise the Responses adapter with two images, including the uncovered exterior and offset roof.
    async def check_review(repo, model, context, sketch, budget, first):
        findings = [development.ReviewFinding(
            severity="significant", issue="The primary stock appears too consistently.",
            correction="Reduce the chance of the bench stock.", stage=development.POPULATE,
        )] if first else []

        def create(**request):
            prompt, content = decision_prompt(request)
            assert len(content) == 4
            assert "Native generated content, floor 0" in content[0]["text"]
            assert "floor 1, inclusive x/y bounds (24, 0, 47, 23)" in content[2]["text"]
            assert all(part["image_url"].startswith("data:image/png;base64,") for part in content[1::2])
            assert budget.in_flight > request["max_output_tokens"] + sum(
                decision.image_tokens(image) for image in context["_floor_images"]
            )
            assert prompt["program"]["identity"] == program.identity
            return stream(model(findings=findings).model_dump(mode="json"), input_tokens=1000)

        before = budget.calls
        verdict = await designer.decide(runner_for(create), repo, development.REVIEW, model, context, sketch, budget)
        assert budget.calls == before + 1
        return verdict

    async def check():
        reached_furnishing = asyncio.Event()
        calls = []
        validated = []
        rendered = []

        def render(_root, source, extents, *, origin, **_options):
            assert extents == bounds
            assert json.loads(source.read_bytes()) == capture and origin == (10, 20, 0)
            rendered.append(source)
            if len(rendered) in {1, 3}:
                raise SpatialError("rendering", "Chromium executable is missing.")
            png = PNG_HEADER + b"\x00\x00\x00\x0dIHDR" + pack(">II", 480, 240)
            return [FloorImage(z, extent, "native generated", png) for z, extent in extents.items()]

        monkeypatch.setattr("server.generation.render_floor_images", render)

        async def decide(_client, _repo, stage, model, context, sketch, budget):
            assert context["construction_workflow"]
            calls.append(stage)
            if stage == development.REVIEW:
                assert sketch.cells[6, 8, 0].furniture == "f_desk"
                prompt = construction_prompt(stage, context)
                assert not {"current_plan", "contract", "working_spaces"} & prompt.keys()
                assert set(prompt["program"]) == {"identity", "occupants", "player_experience"}
                assert prompt["rooms"][1][0] == "inside" and prompt["rooms"][1][4] == [("f_desk", 1)]
                return await check_review(_repo, model, context, sketch, budget, calls.count(stage) == 1)
            budget.request(100)
            budget.record(100, 20)
            if stage == development.DIRECTION:
                return site_direction()
            if stage == development.PROGRAM and calls.count(stage) == 1:
                return program.model_copy(update={"spaces": program.spaces[1:]})
            if stage == development.ARCHITECTURE:
                assert "Missing required activities" not in str(context["issue"])
                return architecture
            if stage == development.FURNISH:
                assert model == development.FurnishingFit
                spaces = construction_prompt(stage, context)["working_spaces"]
                assert spaces[1]["intent"]["purpose"] == "Work and storage"
                assert spaces[1]["intent"]["capacity"] == "One worker"
                if calls.count(stage) == 1:
                    context["_decision"].lookups = [{"tool": "inspect_asset", "arguments": {"id": "f_desk"},
                                                     "result": {"id": "f_desk"}}]
                    return development.Furnishings(arrangements=[])
                if calls.count(stage) == 2:
                    reached_furnishing.set()
                    await asyncio.Future()
                assert "needs" in context["issue"]["message"]
                assert context["rejected_proposal"] == {"arrangements": []}
                assert context["_decision"].lookups[0]["result"] == {"id": "f_desk"}
                return development.FurnishingEdit(base="rejected", arrangements=furnishings.arrangements)
            if stage == development.POPULATE and not context["revision"]:
                if calls.count(stage) == 1:
                    return population.model_copy(update={"encounters": [
                        development.ConstructionPopulation.model_validate({"encounters": [
                            {"space": "inside", "group": "GROUP_MISSING", "at": [5, 8]},
                        ]}).encounters[0],
                    ]})
                if calls.count(stage) == 2:
                    return development.ConstructionPopulation()
            if stage == "conversation":
                assert context["_native_capture"] == capture
                if "encounter" in context["message"]:
                    return Reply(answer=None, change="Reduce the encounter maximum to one.")
                return Reply(answer=None, change="Reduce the stock chance for the selected bench.")
            if stage == development.REVISE:
                if "encounter" not in context["revision"]:
                    assert context["revision_scope"]["regions"] == [{"z": 0, "rect": [6, 8, 7, 9], "polygon": None}]
                return model(stage=development.POPULATE, reason="Only population declarations need to change.")
            if stage == development.POPULATE and (context["revision"] or context.get("review_findings")):
                if "encounter" in (context["revision"] or ""):
                    accepted = development.ConstructionPopulation.model_validate(context["current_plan"]["population"])
                    return accepted.model_copy(update={
                        "encounters": [accepted.encounters[0].model_copy(update={"population": (0, 1)})],
                    })
                chance = 60 if context["revision"] else 80
                return development.PopulationEdit(remove_population=["stock:0"],
                                                  add_population=development.ConstructionPopulation(stock=[
                                                      population.stock[0].model_copy(update={"chance": chance}),
                                                  ]))
            return {
                development.PROGRAM: program, development.FURNISH: furnishings,
                development.POPULATE: population, development.REVIEW: development.Review(findings=[]),
            }[stage]

        def validate(repo, draft, outputs, _cancelled):
            path, (old, native) = next(iter(outputs.items()))
            assert old is None and not path.exists()
            assert any(definition["type"] == "mapgen" for definition in json.loads(native))
            validated.append(draft.construction_plan)
            return fingerprint(repo.root), ["Test validation evidence."], capture

        engine = Generation(repo, provider=provider, decide=decide, validate=validate)
        # The program-based workflow resumes from an older draft, before direct drawing.
        started = engine.launch(Draft(
            id="a" * 32, content_id="draft_test_site", construction_workflow=True, stage=development.DIRECTION,
            location_function="test_site", difficulty="test_difficulty", provider_consent=True, limits=ConstructionLimits(),
        ))
        ident = started["id"]
        await asyncio.wait_for(reached_furnishing.wait(), 5)
        assert calls[0] == development.DIRECTION
        task = engine.runs[ident].task
        engine.stop(ident)
        await task
        engine = Generation(repo, provider=provider, decide=decide, validate=validate)
        stopped = engine.load(ident)
        assert (stopped.status, stopped.stage) == ("paused", development.FURNISH)
        assert stopped.construction_plan == architecture
        assert stopped.functional_program == program and stopped.architecture is None
        assert (stopped.limits.calls, stopped.limits.tokens, stopped.limits.seconds) == (72, 400_000, 900)
        assert engine.floor(ident, 0)["docs"][0]["cells"][8][6]["furniture"] is None

        engine.resume(ident, Resume(version=stopped.version))
        await engine.runs[ident].task
        failed = engine.load(ident)
        assert (failed.status, failed.stage) == ("failed", development.REVIEW)
        assert failed.issues[0]["message"] == "Chromium executable is missing."
        assert development.REVIEW not in calls and len(validated) == 1
        assert json.loads(engine.native_capture(ident, failed.construction_revision)) == capture
        from io import BytesIO
        from zipfile import ZipFile

        with ZipFile(BytesIO(engine.export(ident, failed.version)[1])) as exported:
            assert exported.namelist() == ["construction-plan.json"]

        engine.resume(ident, Resume(version=failed.version))
        await engine.runs[ident].task
        interrupted_review = engine.load(ident)
        assert (interrupted_review.status, interrupted_review.stage) == ("failed", development.REVIEW)
        assert interrupted_review.repairs == 1
        run = SimpleNamespace(update=lambda *args, **kwargs: None)
        assert (await engine.validate_construction(interrupted_review, lambda: False, None, run))[3] == capture
        assert len(validated) == 2
        engine.resume(ident, Resume(version=interrupted_review.version))
        await engine.runs[ident].task
        ready = engine.load(ident)
        assert ready.status == "ready", ready.issues
        assert ready.repairs == 1
        assert ready.construction_plan.population.stock[0].chance == 80
        assert ready.validated_output and len(validated) == 2
        assert rendered[1] == rendered[0] and rendered[2] != rendered[1]
        assert not rendered[0].exists()
        with pytest.raises(ValueError, match="no current native capture"):
            engine.native_capture(ident, failed.construction_revision)
        assert ready.stage_usage[development.FURNISH].calls == 3
        assert ready.stage_usage[development.FURNISH].rejections == 1
        assert sum(stage.input_tokens for stage in ready.stage_usage.values()) == ready.input_tokens
        baseline = engine.floor(ident, 0)["docs"][0]["cells"]

        engine.send(ident, Message(version=ready.version, message="Reduce stock here.",
                                   focus=MapFocus(z=0, bounds=(6, 8, 6, 8))))
        await engine.runs[ident].task
        revised = engine.load(ident)
        assert revised.status == "ready", revised.issues
        assert revised.construction_plan.population.stock[0].chance == 60
        assert len(validated) == 3
        after = engine.floor(ident, 0)["docs"][0]["cells"]
        assert {(x, y) for y, row in enumerate(after) for x, cell in enumerate(row) if cell != baseline[y][x]} == {(6, 8)}
        assert revised.construction_plan.arrangements == ready.construction_plan.arrangements

        engine.send(ident, Message(version=revised.version, message="Reduce the encounter here.",
                                   focus=MapFocus(z=0, bounds=(7, 8, 7, 8))))
        await engine.runs[ident].task
        blocked = engine.load(ident)
        assert blocked.status == "failed" and blocked.issues[0]["code"] == "population_scope"
        assert "Select the entire affected tile" in blocked.timeline[-1].text
        assert blocked.construction_plan == revised.construction_plan and blocked.attempts == 0
        assert json.loads(engine.native_capture(ident, revised.construction_revision)) == capture
        assert len(validated) == 3
        with pytest.raises(SpatialError, match="allocation"):
            engine.resume(ident, Resume(version=blocked.version))

        engine.send(ident, Message(version=blocked.version, message="Reduce the encounter for this tile.",
                                   focus=MapFocus(z=0, bounds=(0, 0, 23, 23))))
        await engine.runs[ident].task
        revised = engine.load(ident)
        assert revised.status == "ready", revised.issues
        assert revised.construction_plan.population.encounters[0].population == (0, 1)
        assert len(validated) == 4
        name, bundle = engine.export(ident, revised.version)
        with ZipFile(BytesIO(bundle)) as exported:
            assert Plan.model_validate_json(exported.read("construction-plan.json")) == revised.construction_plan
            assert exported.getinfo(f"generated_{name}.json").file_size > 0
            assert json.loads(exported.read("native-capture.json")) == capture
        with pytest.raises(ValueError, match="Production registration"):
            engine.save(ident, Acceptance(version=revised.version))
        (repo.root / "data/json/changed.json").write_text("[]")
        with pytest.raises(ConflictError, match="changed since validation"):
            engine.export(ident, revised.version)

    asyncio.run(check())


def test_function_inference_searches_beyond_prompt_and_handles_offline(tmp_path, monkeypatch):
    functions = [{"type": "location_function", "id": f"site_{i:02}", "placement_context": "commercial",
                  "purpose": "Distribute supplies."} for i in range(30)]
    functions.append({"type": "location_function", "id": "yard", "placement_context": "industrial",
                      "purpose": "Consolidate incoming shipments."})
    repo = fixture_repo(tmp_path, functions)
    draft = Draft(id="choose", stage=development.INFER, construction_workflow=True, provider_consent=True,
                  brief="A yard for incoming shipments")
    context = development.context(repo, draft)[1]
    assert [f["id"] for f in context["available_functions"]] == ["yard"]
    assert len(development.find_functions(repo, "supplies")) == 8
    find = designer.construction_tools(repo, development.INFER, context, set())["find_functions"][2]
    assert find(designer.FunctionQuery(query="site_29"))[0]["id"] == "site_29"
    assert not find(designer.FunctionQuery(query="shipments", context="commercial"))

    def unavailable(*args):
        raise arrangements.DiscoveryError("Offline")

    monkeypatch.setattr(repo.discovery, "rank", unavailable)
    assert development.context(repo, draft)[1]["available_functions"] == context["available_functions"]
    assert not development.find_functions(repo, "A zeppelin")
    with pytest.raises(SpatialError, match="Unclear"):
        development.apply(repo, draft, development.FunctionChoice(explanation="Unclear use."))
    assert draft.location_function is None


def test_area_suggestions_share_one_activity_reservation(tmp_path, monkeypatch):
    from server import drawing_workspace as w

    def unit(name, activity, detail):
        return {
            "type": "mapgen", "nested_mapgen_id": name, "method": "json",
            "reuse": {"kind": "room" if detail else "furnishings", "activities": [activity],
                      "host": ["clear", "walkable_floor"], "access": [["use"]],
                      "ports": [{"id": "use", "direction": "north", "cells": [[1, 0]], "clearance": 1}],
                      **({"detail": "reach_in", "tags": ["other"]} if detail else {})},
            "object": {"mapgensize": [3, 3], "furniture": {"D": "f_desk"},
                       **({"rows": ["#+#", "#D#", "###"], "terrain": {"#": "t_wall", "+": "t_door_c"}}
                          if detail else {"rows": ["...", ".D.", "..."]})},
        }

    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_wall", "name": "wall", "move_cost": 0},
        {"type": "terrain", "id": "t_door_c", "name": "door", "move_cost": 0, "open": "t_floor"},
        *(unit(f"desk{i}", "study", False) for i in range(4)),
        *(unit(f"room{i}", "study", True) for i in range(3)),
        unit("counter", "intake", False), unit("booth", "intake", True),
    ])
    library = repo.arrangements
    program = w.SpatialProgram(areas=[{"name": "Entry", "intent": "Check in", "activities": ["intake"]}])

    def suggest(hits, details=True):
        monkeypatch.setattr(library, "_rank_area", lambda _: hits)
        return library.guidance("study", {"intake"}, set(), include_details=details, program=program)["by_area"]["Entry"]

    assert suggest(["counter"]) == ["counter"]
    assert suggest(["booth"]) == ["booth"]
    assert suggest(["desk0", "desk1", "desk2", "room0", "room1", "counter", "booth"]) == [
        "desk0", "desk1", "counter", "room0", "room1",
    ]
    assert suggest(["booth", "desk0", "counter"], False) == ["desk0", "counter"]


def test_station_library_only_freezes_verified_furniture(tmp_path):
    nest = {
        "type": "mapgen", "nested_mapgen_id": "pair", "method": "json",
        "reuse": {
            "kind": "furnishings", "activities": ["office"], "purpose": "Writing desk.", "tags": ["study"],
            "host": ["clear", "walkable_floor"],
            "ports": [{"id": "use", "direction": "south", "cells": [[0, 1]], "clearance": 1}],
            "access": [["use"]], "capacity": {"seats": 1},
        },
        "object": {"mapgensize": [2, 2], "rows": ["DD", ".C"], "furniture": {"D": "f_desk", "C": "f_chair"}},
    }
    reference = dict(nest, nested_mapgen_id="reference", reuse={"kind": "room", "activities": ["office"]})
    variant = dict(nest, nested_mapgen_id="variable")
    other = dict(variant, object=dict(nest["object"], rows=[".D", ".C"]))
    del other["reuse"]
    repo = fixture_repo(tmp_path, [nest, reference, variant, other])
    library = repo.arrangements
    guide = library.guidance("study", {"office"}, set(), include_details=True)
    assert set(guide["arrangements"]) == {"pair"}
    assert all(value in guide["arrangements"]["pair"] for value in ("2x2", "Writing desk.", "seats=1", "S x0"))
    assert "pair" in library.guidance("other", {"office"}, {"f_desk"}, include_details=True)["arrangements"]
    assert not library.guidance("study", {"other"}, {"f_desk", "f_chair"}, include_details=True)
    assert list(library.suggestions(["office"])["office"]) == ["pair"]
    discovery = settings.search(repo, settings.Search(concepts=["writing desk", "f_chair"]), "office", ["office"])
    for example in discovery.values():
        assert example["station_ids"] == ["pair"]
        assert example["stamp"] == library.drawing("pair")
    inventories = {frozenset(["f_chair"]): 1, frozenset(["f_desk"]): 1}
    assert not library.suggestions([], setting="study", inventories=inventories)
    inventories[frozenset(["f_chair", "f_desk"])] = 1
    assert "pair" in library.suggestions([], setting="study", inventories=inventories)["companions"]
    assert not library.suggestions([], setting="study", inventories=inventories, contract=["office"])
    assert library.search(arrangements.Search(query="f_unknown"))["total"] == 0
    for query in ("study", "writing", "f_chair"):
        request = arrangements.Search(query=query, activity="office")
        assert "pair" in {row["id"] for row in library.search(request)["matches"]}
        match, = library.search(request, stamps_only=True)["matches"]
        assert match["id"] == "pair" and match["capacity"] == {"seats": 1}
    for ident in ("reference", "variable"):
        assert library.search(arrangements.Search(query=ident))["matches"][0]["reference_only"]
        with pytest.raises(SpatialError):
            library.drawing(ident)
    plan = development.StationPlan(space="desk", legend={"A": "f_chair"}, stations=[
        development.Station(name="work", at=(0, 0), layout="pair", turn=90),
        development.Station(name="extra", at=(3, 0), rows=["A"]),
    ])
    frozen = development.StationPlan.model_validate_json(plan.expanded(repo).model_dump_json())
    assert plan.stations[0].layout == "pair" and frozen.stations[0].layout is None
    assert {pos: frozen.legend[key] for s in frozen.stations for pos, key in s.cells()} == {
        (1, 0): "f_desk", (0, 1): "f_chair", (1, 1): "f_desk", (3, 0): "f_chair",
    }
    assert len(list(frozen.patterns())) == 2

    from server import direct_drawing, drawing_workspace

    assert library.search(arrangements.Search(kind="stamp", capacity={"seats": 2}))["total"] == 0
    assert library.search(arrangements.Search(capacity={"seats": 1}), components_only=True)["total"] == 1
    assert library.search(arrangements.Search(fits=(1, 2)))["total"] == 0
    workspace = drawing_workspace.draw(repo, drawing_workspace.Plan(
        title="Study", levels=[{"base": "t_floor", "elements": []}],
    ))
    trial = development.FurnishDrawing(floors=[{
        "z": 0, "arrangements": [{"layout": "pair", "at": [2, 3], "turn": 90, "mirror": True,
                                   "repeat": 2, "stride": [3, 0]}],
        "omit": [[3, 4]], "paint": [{"asset": "f_chair", "cells": [[3, 4]]}],
    }])
    sheet = workspace.furnish(repo, trial.floors).floors[0]
    assert {p: sheet.paint[i].asset for p, i in direct_drawing.layers(repo, sheet)[1].items()} == {
        (2, 3): "f_chair", (3, 3): "f_desk", (3, 4): "f_chair",
        (5, 3): "f_chair", (6, 3): "f_desk", (6, 4): "f_desk",
    }
    assert not workspace.drawing.floors[0].paint
    assert "pair" not in sheet.model_dump_json()
    architecture = drawing_workspace.Plan(title="Corner", levels=[{"base": "t_floor", "elements": [
        {"op": "arrangement", "id": "work", **trial.floors[0].arrangements[0].model_dump()},
    ]}])
    reserved = drawing_workspace.draw(repo, architecture)
    assert "pair" not in reserved.plan.model_dump_json()
    changed = drawing_workspace.Changes(edits=[{"id": "work", "adjust": {"move": [1, 0]}}])
    moved = drawing_workspace.draw(repo, changed.revised(reserved.plan))
    assert [r.at for r in moved.reservations] == [(r.at[0] + 1, r.at[1]) for r in reserved.reservations]
    with pytest.raises(SpatialError, match="disabled"):
        workspace.furnish(repo, trial.floors, allow_components=False)
    trial.floors[0].omit = []
    with pytest.raises(SpatialError, match="omit"):
        workspace.furnish(repo, trial.floors)


def test_detail_editing_fit_and_threshold_access(tmp_path, monkeypatch):
    from server import direct_drawing, drawing_workspace as w

    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_wall", "name": "wall", "move_cost": 0, "flags": ["WALL"]},
        {"type": "terrain", "id": "t_door_c", "name": "door", "move_cost": 0, "open": "t_floor", "flags": ["DOOR"]},
        {"type": "mapgen", "nested_mapgen_id": "unit", "method": "json",
         "reuse": {"kind": "room", "activities": ["office"], "host": ["clear", "walkable_floor"],
                   "detail": "reach_in", "access": [["use"]], "tags": ["industrial"],
                   "ports": [{"id": "use", "direction": "north", "cells": [[1, 0]], "clearance": 1}]},
         "object": {"mapgensize": [3, 3], "rows": ["#D#", "#F#", "###"],
                    "terrain": {"#": "t_wall", "D": "t_door_c"}, "furniture": {"F": "f_desk"}}},
    ])
    contract = {"function": {"placement_context": "industrial"}, "activities": [{"id": "office"}]}
    for stage in (development.PROPERTY, development.OPTIONS, development.DETAIL):
        scale = development._scale(repo, contract, ReferencePolicy(), stage)
        hint = scale["optional_components"]["details"]["unit"]
        assert all(word in hint for word in ("3x3 outer", "1x1 inside", "reach through door", "desk", "door N x1"))
    assert "optional_components" not in development._scale(repo, contract, ReferencePolicy(), development.DRESS)

    async def instructions_for(request):
        return request.instructions

    queries = []

    def rank(kinds, query, eligible):
        queries.append(query)
        assert eligible == ["unit"]
        return [] if "Office" in query else ["unit"]

    with monkeypatch.context() as patch:
        patch.setattr(repo.discovery, "rank", rank)
        program = w.SpatialProgram(
            areas=[{"name": "Office", "activities": ["office"], "count": 3, "intent": "Equipment"},
                   {"name": "Lobby", "intent": "Check in"}],
            relationships=[{"between": ["Office", "Lobby"], "intent": "Direct access"}],
        )
        scale = development._scale(repo, contract, ReferencePolicy(), development.OPTIONS, program=program)
        components = scale["optional_components"]
        assert components["by_area"] == {"Office": ["unit"], "Lobby": ["unit"]}
        assert list(components["details"]) == ["unit"]
        assert "optional_components" not in development._scale(repo, contract, ReferencePolicy(), development.DRESS,
                                                               program=program)
        assert queries == ["Office Equipment Direct access", "Lobby Check in Direct access"]
        _, shared, updates = design_context.prompt_sections(development.OPTIONS, {"site_scale": scale})
        assert "optional_components" not in shared["site_scale"] and updates["optional_components"] == components
        assert scale["optional_components"] == components

        def unavailable(*args):
            raise arrangements.DiscoveryError("Offline")

        patch.setattr(repo.discovery, "rank", unavailable)
        program.areas[0].intent = "New equipment"
        disabled_scale = development._scale(repo, contract, ReferencePolicy(components=False), development.OPTIONS,
                                            program=program)
        assert "optional_components" not in disabled_scale
        fallback = development._scale(repo, contract, ReferencePolicy(), development.OPTIONS, program=program)
        assert fallback["optional_components"] == {"details": components["details"]}
    for enabled in (True, False):
        context = {"construction_workflow": True, "site_scale": scale,
                   "_reference_policy": ReferencePolicy(components=enabled)}
        guide = asyncio.run(designer.decide(instructions_for, repo, development.OPTIONS, w.RoughSketch,
                                            context, None, Budget(Limits(), lambda _: None, construction=True)))
        capabilities = guide.split("## Available capabilities")[1].split("## Submission")[0]
        assert ("op detail" in capabilities) == enabled
        assert ("optional_components" in capabilities) == enabled
        assert "find_arrangements" not in guide

    rough = w.RoughSketch(title="Test", levels=[{"base": "t_floor", "elements": [
        {"id": "unit", "op": "detail", "layout": "unit", "at": [3, 3], "entrance": "east", "repeat": 2},
    ]}])
    # A pre-programming checkpoint can still finish its sketches with the original examples.
    proposals = w.Shortlist(ideas=architectural_proposal()["ideas"], shortlist=[1, 2, 3],
                            differences="Different enclosures.")
    study = Draft(id="study", stage=development.OPTIONS, provider_consent=True, construction_workflow=True,
                  exploration={"proposals": proposals})
    disabled = study.model_copy(deep=True)
    disabled.reference_policy.components = False
    with pytest.raises(SpatialError, match="disabled"):
        development.apply(repo, disabled, rough)
    development.apply(repo, study, rough)
    for side in (4, 5):
        development.apply(repo, study, w.RoughSketch(title="Other", levels=[{"base": "t_floor", "elements": [
            {"op": "block", "id": "box", "rect": [0, 0, side, side]},
        ]}]))
    study = Draft.model_validate_json(study.model_dump_json())
    plan = study.exploration.sketches[0]
    with pytest.raises(SpatialError, match="disabled"):
        w.draw(repo, plan, allow_components=False)
    preview = w.draw(repo, plan, exploring=True)
    assert not preview.reservations and preview.cuts == [(5, 4, 0), (5, 6, 0)]
    terrain, _ = direct_drawing.layers(repo, preview.drawing.floors[0])
    assert terrain[5, 4] == "t_floor" and terrain[5, 5] == "t_wall"
    readings = [{"option": option, "organization": "Centered.", "strength": "Access.", "tradeoff": "Depth."}
                for option in "ABC"]
    development.apply(repo, study, w.SketchComparison(readings=readings, selected="A", reason="Clear access."))
    workspace = study.workspace
    assert study.stage == development.DETAIL and workspace.cuts == preview.cuts
    assert direct_drawing.layers(repo, workspace.drawing.floors[0])[0][5, 4] == "t_door_c"
    assert plan.levels[0].elements[0].op == "detail"
    assert [r.at for r in workspace.reservations] == [(4, 4), (4, 6)]
    assert all(part.op != "detail" for part in workspace.plan.levels[0].elements)
    assert not direct_drawing.layers(repo, workspace.drawing.floors[0])[1]
    draft = Draft(id="test", stage=development.DIRECTION, workspace=workspace, provider_consent=True)
    context = development._drawing_context(repo, draft)
    inspect = context["_inspect_drawing"]

    def render(z, layer, bounds):
        assert bounds == (0, 0, 2, 2)
        cells = layer["docs"][0]["cells"]
        assert cells[0][1]["terrain"] == "t_door_c" and cells[1][1]["furniture"] == "f_desk"
        return FloorImage(z, bounds, "constructed", b"")

    context.update(_render_reference=render, _reference_policy=ReferencePolicy(plans=False))
    tools = designer.construction_tools(repo, draft.stage, context, set())
    assert "view_reference" not in tools
    assert tools["find_arrangements"][2](arrangements.Search(kind="detail"))["total"] == 1
    assert tools["view_component"][2](w.ComponentView(layout="unit")).source == "Component unit"
    assert not designer.construction_tools(repo, development.DRESS, context, set())["find_arrangements"][2](
        arrangements.Search(),
    )["matches"]
    check = inspect(development.DrawingInspection(
        preview={"edits": [{"id": "unit", "adjust": {"move": [0, -1]}}]},
        fit={"floors": [{"z": 0, "paint": [{"asset": "f_chair", "cells": [[6, 3]]}]}]},
    ))
    assert check["fit"]["occupied_door_faces"] == [(6, 3, 0)]
    assert not check["fit"]["invalid_reach_ins"]
    assert draft.workspace == workspace and workspace.reservations[0].at == (4, 4)
    furnished = workspace.furnish(repo, [w.Additions(z=0)])
    sheet = furnished.floors[0]
    labels = direct_drawing.Labels(spaces=[{"name": "aisle", "rect": [6, 2, 8, 9], "approach": [6, 2]}])
    groups = []
    level = direct_drawing.lower(repo, sheet, labels, groups)
    site = Construction(repo, Plan(title="Test", floors=[level], arrangements=groups))
    assert set(site.recesses) == {(5, 4, 0), (5, 6, 0)}
    assert site.recesses.keys() <= site.reachable("aisle", set(site.approaches))
    assert not set(site.recesses.values()) & site.reachable("aisle", set(site.approaches))
    blocked = workspace.furnish(repo, [w.Additions(z=0, paint=[{"asset": "f_chair", "cells": [[6, 4]]}])])
    groups = []
    level = direct_drawing.lower(repo, blocked.floors[0], labels, groups)
    with pytest.raises(SpatialError, match="obstructed approach"):
        Construction(repo, Plan(title="Test", floors=[level], arrangements=groups))


def test_scale_and_component_permissions_are_independent(designed_site):
    from server import drawing_workspace as w

    repo, _ = designed_site
    contract = {"function": {"placement_context": "industrial"}, "activities": [
        {"//design": {"typical_area": {"industrial": {"sample": [7, 11]}, "other": {"unused": [1, 2]}}}},
    ]}
    library = ReferencePolicy()
    assert library.allows("find_arrangements") and library.allows("view_component")
    assert not library.allows("study_sites") and not library.allows("furniture_examples")
    assert library.restrict("No reference plans").use_components
    assert library.restrict("No furnished examples").use_components
    assert not library.restrict("No standard details").use_components
    rules = ReferencePolicy().restrict("No components")
    scale = development._scale(repo, contract, rules, development.DETAIL)
    assert scale["typical_interior_tiles_optional"] == {"sample": [7, 11]}
    assert "optional_components" not in scale
    assert development._scale(repo, contract, rules.restrict("No scale guidance"), development.DETAIL) == development.SITE_SCALE
    for model in (w.RoughSketch, w.Detail, w.Review, development.DrawingInspection, development.FurnishDrawing):
        tool = "inspect_drawing" if model is development.DrawingInspection else "submit_design"
        schema = decision.construction_schema(tool, model.model_json_schema(), {}, components=False)
        assert not any(name in str(schema) for name in (*decision.COMPONENT_OPERATIONS, "arrangements"))
        assert "prefixItems" not in json.dumps(decision.DesignSchema(schema, strict=False).walk())
    state = development.DecisionState(stage=development.DRESS, furnishing_trials={
        "catalog": development.FurnishDrawing(floors=[{"z": 0, "arrangements": [{"layout": "pair", "at": [2, 1]}]}]),
        "original": development.FurnishDrawing(floors=[{"z": 0, "paint": [{"asset": "f_desk", "cells": [[2, 1]]}]}]),
    }, lookups=[{"tool": "inspect_drawing", "arguments": {"save_as": name}, "result": {}}
                for name in ("catalog", "original")])
    state.restrict_references(rules)
    assert list(state.furnishing_trials) == ["original"]
    assert [row["arguments"]["save_as"] for row in state.lookups] == ["original"]


def test_library_fit_hints_preserve_clearance_and_workspace_markers():
    options = {"office": {"pair": ["DD./.C.", {"D": "f_desk", "C": "f_chair"}]}}
    rooms = furniture_examples.Rooms()
    info = {"rows_from_minus_one": ["      ", "  @.. ", " #... ", " DD.. ", "      "], "legend": {"D": "f_desk"}}
    assert arrangements.fits(info, options, rooms)["pair"][0][:3] == [2, 0, 270]
    info["rows_from_minus_one"][3] = " DD.# "
    assert arrangements.fits(info, options, rooms)["pair"][0][:3] == [2, 0, 270]
    info["rows_from_minus_one"][2] = " #### "
    assert not arrangements.fits(info, options, rooms)
    rooms.count["f_desk"] = rooms.backed["f_desk"] = 12
    info["rows_from_minus_one"] = [" ===== ", " ..... ", " ..... ", " ..... ", " ||||| "]
    options = {"office": {"desk": ["D", {"D": "f_desk"}]}}
    positions = arrangements.fits(info, options, rooms)["desk"]
    assert len(positions) == 2 and all(y == 2 for x, y, turn, facing in positions)


def test_structural_contacts_and_jambs_use_finished_terrain(construction):
    repo, geometry = construction
    repo.tile_catalog["t_wall"]["flags"] = ["WALL"]
    repo.tile_catalog["t_locked"]["flags"] = ["LOCKED", "DOOR", "CONNECT_TO_WALL"]
    Construction(repo, Plan(**geometry))
    geometry["boundaries"].append({"from": [9, 6], "to": [9, 9], "terrain": "t_wall"})
    with pytest.raises(SpatialError, match="Diagonal wall contact"):
        Construction(repo, Plan(**geometry))
    geometry["boundaries"][1]["from"] = [9, 5]
    Construction(repo, Plan(**geometry))
    geometry["boundaries"][0]["from"] = [4, 5]
    with pytest.raises(SpatialError, match="framing"):
        Construction(repo, Plan(**geometry))


def test_site_orientation_and_surface_break(construction):
    repo, geometry = construction
    intent = siting.SiteIntent(
        setting="test", placement="settlement", parcels=[{"omt": [0, 0], "location": "land"}],
        neighbors=[{"omt": [0, 0], "edge": "south", "outside": "road", "connection": "local_road",
                    "relationship": "required", "access": "pedestrian"}], setback_and_orientation="street",
    )
    siting.orient(intent, None)
    assert intent.primary_frontage == "north"
    repo.definitions["overmap_location"]["land"] = {}
    with pytest.raises(SpatialError, match="north face"):
        siting.validate(repo, intent)
    intent.primary_frontage = None
    siting.orient(intent, development.SiteConstraints(frontage="south"))
    siting.validate(repo, intent)
    assert intent.primary_frontage == "south"

    repo.tile_catalog["t_paving"]["flags"] = ["ROAD"]
    geometry["access"] = [{"id": "walk", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    for depth, connected in [(5, True), (4, False)]:
        geometry["areas"][0]["rect"][-1] = depth
        site = Construction(repo, Plan(**geometry))
        info = design_evidence.approach_surfaces(site, site.plan.access[0])
        assert info["openings"]["entry"] == {"faces_space_toward": "north", "continuous_surface": connected}


def test_parking_export_clearance_and_scope(tmp_path):
    repo = fixture_repo(tmp_path, [{"type": "terrain", "id": ident, "name": ident, "move_cost": 2}
                                   for ident in ("t_grass", "t_pavement", "t_pavement_y")])
    repo.vehicle_footprints["test"] = {(x, y) for x in range(-3, 3) for y in range(-1, 3)}
    plan = Plan(title="Lot", base="t_grass",
                spaces=[{"name": "lot", "rect": [0, 0, 24, 24], "approach": [5, 2]}],
                access=[{"id": "drive", "mode": "shared", "span": [3, 7], "space": "lot"}],
                parking=[{"at": [0, 5], "entry": "north", "bays": 2, "access": "drive",
                          "vehicles": [{"bay": 0, "prototype": "test", "chance": 100}]}])
    site = Construction(repo, plan)
    assert list(designer.parking_bounds(repo, plan.parking)) == [
        {"access": "drive", "stalls": [0, 5, 10, 10], "aisle": [0, 0, 10, 4], "minimum_drive_width": 4}
    ]
    expected = "y....y....y"
    assert [site.sketch.cells[x, 10, 0].terrain for x in range(11)] == [
        "t_pavement_y" if symbol == "y" else "t_pavement" for symbol in expected]
    assert not site.walkable((2, 6, 0))
    (_, raw), = site.compile("lot_test").values()
    vehicle, = next(d["object"]["place_vehicles"] for d in json.loads(raw) if d["type"] == "mapgen")
    assert vehicle == {"vehicle": "test", "chance": 100, "rotation": 90, "x": 3, "y": 8}
    changed = plan.model_copy(deep=True)
    changed.parking[0].vehicles.clear()
    scope = ConstructionScope(name="bays only", regions=[{"z": 0, "rect": [0, 5, 11, 11]}])
    with pytest.raises(SpatialError, match="parking row"):
        Construction(repo, changed, revision=(site, scope))
    plan.access[0].span = (4, 6)
    with pytest.raises(SpatialError, match="at least 4"):
        Construction(repo, plan)
    plan.access[0].span = (3, 7)
    plan.parking[0].at = (0, 9)
    with pytest.raises(SpatialError, match="clear drive"):
        Construction(repo, plan)
    plan.parking[0].depth = 5
    with pytest.raises(SpatialError, match="needs 4x6"):
        Construction(repo, plan)


def test_marked_parking_requires_rows_and_preserves_road_markings(tmp_path):
    repo = fixture_repo(tmp_path, [{"type": "terrain", "id": ident, "name": ident, "move_cost": 2}
                                   for ident in ("t_pavement", "t_pavement_y", "t_pavement_w")])

    def stripe(x):
        return Area(rect=(x, 5, x + 1, 11), terrain="t_pavement_w")

    # One stripe can divide traffic. Closely spaced stripes can mark a crosswalk.
    drive = {"id": "drive", "mode": "vehicular", "span": [3, 7], "space": "lot"}
    plan = Plan(title="Lot", base="t_pavement", areas=[stripe(x) for x in (1, 3, 5)],
                spaces=[{"name": "lot", "rect": [0, 0, 24, 24], "approach": [5, 2]}], access=[drive])
    Construction(repo, plan)

    for spacing in (3, 5):
        marked = plan.model_copy(update={"areas": [stripe(x) for x in (1, 1 + spacing, 1 + 2 * spacing)]})
        with pytest.raises(SpatialError, match="structured parking row"):
            Construction(repo, marked)
        Construction(repo, marked, restoring=True)

    narrow = Plan(title="Lot", base="t_pavement", spaces=plan.spaces, access=[drive],
                  parking=[{"at": [0, 5], "entry": "north", "bays": 2, "access": "drive", "width": 3}])
    with pytest.raises(SpatialError, match="four clear cells"):
        Construction(repo, narrow)


def test_furnishing_palette_includes_all_matching_options_and_keeps_other_settings_searchable(designed_site):
    repo, _ = designed_site
    fixtures = [{"type": "furniture", "id": f"f_surface_{i}", "copy-from": "f_desk",
                 "//design": {"placement": "normal", "roles": ["surface"],
                              "contexts": ["industrial"], "description": "A steel surface."}} for i in reversed(range(6))]
    fixtures[0]["alias"] = ["f_old_surface"]
    (repo.root / "data/json/surfaces.json").write_text(json.dumps([*fixtures,
        {"type": "furniture", "id": "f_lamp",
         "//design": {"placement": "normal", "roles": [], "contexts": ["industrial"]}},
        {"type": "furniture", "id": "f_locker",
         "//design": {"placement": "normal", "roles": ["locker"], "contexts": ["industrial"]}},
        {"type": "furniture", "id": "f_general", "//design": {"roles": ["surface"]}},
    ]))
    repo.refresh()
    contract = {"function": {"placement_context": "industrial"}, "difficulty": {"primary_reward_tier": "useful"},
                "activities": [repo.design.activity(name)["definition"] for name in ("test_service", "test_support")]}
    choices = design_evidence.Choices(repo, contract)
    ids = ["f_desk", *sorted(tile["id"] for tile in fixtures)]
    ids.insert(1, "f_general")
    assert set(choices.furnishing_palette()) == {"f_chair", "f_lamp", "f_locker", *ids}
    assert list(choices.furnishing_palette(["test_service"])) == ids
    assert list(choices.furnishing_palette(["test_support"])) == ids
    other = design_evidence.Choices(repo, {**contract, "function": {"placement_context": "commercial"}})
    assert set(other.furnishing_palette()) == {"f_chair", "f_desk", "f_general"}
    assert choices.physical_assets(["test_service"], optional=True)["test_service"]["surface"] == ids[2:6]
    assert other.physical_assets(["test_service"], optional=True)["test_service"]["surface"] == ids[:4]
    assert {tile["id"] for tile in repo.tiles("steel", "furniture")} >= set(ids[2:])


def test_specialized_enclosures_are_discoverable_only_for_matching_activities(tmp_path):
    metadata = {"roles": ["containment_barrier"], "activities": ["inspection"]}
    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_partition", "move_cost": 0, "//design": metadata},
        {"type": "terrain", "id": "t_partition_open", "move_cost": 2, "//design": metadata},
    ])
    assert "t_partition" not in design_evidence.building_materials(repo)
    palette = design_evidence.building_materials(repo, {"activities": [{"id": "inspection"}]})
    assert palette["t_partition"].startswith("perimeter |")
    assert "t_partition_open" not in palette


def test_material_samples_preserve_fixture_context_and_source_priority(construction):
    repo, _ = construction
    repo.maps = lambda query, limit: [{"id": query, "key": query, "kind": "overmap"}]
    repo.document = lambda key: {"cells": [[{"terrain": key, "furniture": "bench"}]
                                           * (1 if key == "hardware" else 8)]}
    here = SimpleNamespace(sketch=SimpleNamespace(cells={(1, 2, 0): Tile(terrain="other", furniture="bench")}))
    evidence = design_evidence.material_evidence(repo, "hardware_store", set(), here)
    assert evidence["bench"] == {"source_query": "hardware", "common": [("hardware", 1)], "here": {"other": 1}}


def test_building_observations_count_previews_and_resolve_symbol_stock(construction):
    repo, _ = construction
    repo.tile_catalog["t_wall"]["flags"] = ["WALL"]
    repo.assets["item_group"].add("supplies")
    wall = {"terrain": "t_wall", "furniture": None}
    seat = {"terrain": "t_floor", "furniture": "f_chair"}
    desk = {"terrain": "t_floor", "furniture": "f_desk", "placements": [
        {"kind": "items", "data": [{"item": "supplies"}, {"item": "supplies"}]},
        {"kind": "place_items", "data": {"item": "supplies"}},
    ]}
    observations = building_details.Observations()
    for _ in range(2):
        observations.observe(repo, {"cells": [[wall] * 5, [wall, desk, seat, desk, wall], [wall] * 5]})
    assert observations.stock == {("f_desk", "supplies"): 2}
    assert observations.pockets == {"3: f_chair, f_desk": 2}
    assert list(observations.companions({"f_desk"})) == [("f_desk", "f_chair", 2, 2)]


def test_roof_run_checks_offsets_and_revision_footprint(tmp_path):
    repo = fixture_repo(tmp_path, [{"type": "terrain", "id": ident, "name": ident,
                                    "move_cost": 0 if ident == "t_wall" else 2, "flags": flags}
                                   for ident, flags in [("t_wall", ["WALL"]), ("t_grass", ["PLOWABLE"]),
                                                        ("t_test_roof", ["ROOF"]), ("t_open_air", ["NO_FLOOR"]),
                                                        ("t_gutter", []), ("t_gutter_drop", []),
                                                        ("t_gutter_downspout", [])]])
    plan = Plan(title="Drain", floors=[
        {"z": 0, "base": "t_grass", "tiles": [[0, 0]],
         "boundaries": [{"terrain": "t_wall", "from": [3, 5], "to": [9, 5]}]},
        {"z": 1, "base": "t_open_air", "tiles": [[0, 0]],
         "areas": [{"terrain": "t_test_roof", "rect": [3, 5, 10, 10]}]},
    ], gutters=[{"from": [3, 5], "to": [9, 5], "drop": [7, 5], "outward": "north"}])
    site = Construction(repo, plan)
    assert site.sketch.cells[7, 5, 1].terrain == "t_gutter_drop"
    assert site.sketch.cells[7, 4, 0].terrain == "t_gutter_downspout"
    scope = ConstructionScope(name="roof", regions=[{"z": 1, "rect": [0, 0, 24, 24]}])
    with pytest.raises(SpatialError, match="gutter"):
        Construction(repo, plan.model_copy(update={"gutters": []}), revision=(site, scope))
    plan.gutters[0].outward = "south"
    with pytest.raises(SpatialError, match="exposed roof edge"):
        Construction(repo, plan)


@pytest.fixture
def controlled_entry(construction):
    repo, plan = construction
    repo.tile_catalog["t_handle"] = dict(repo.tile_catalog["t_wall"], id="t_handle", examine_action="controls_gate")
    repo.tile_catalog["t_leaf_open"] = dict(repo.tile_catalog["t_floor"], id="t_leaf_open")
    repo.definitions["gate"]["t_mechanism"] = {
        "door": "t_locked", "floor": "t_leaf_open", "walls": "t_wall", "alias": ["t_handle"],
    }
    repo.tile_catalog["t_mechanism"] = dict(repo.tile_catalog["t_handle"], id="t_mechanism")
    del plan["boundaries"], plan["openings"]
    plan["assemblies"] = [{"from": [2, 5], "along": "east", "wall": "t_wall", "sections": [
        {"terrain": "t_wall", "length": 2},
        {"terrain": "t_locked", "length": 2, "opening": "entry",
         "gate": {"control": "t_handle", "jamb": "low", "sides": ["north"]}},
        {"terrain": "t_wall", "length": 3},
    ]}]
    plan["access"] = [{"id": "drive", "mode": "vehicular", "span": [4, 5], "space": "front", "opening": "entry"}]
    return repo, plan


def test_assembly_persists_as_geometry_and_reports_active_side(controlled_entry):
    repo, raw = controlled_entry
    plan = Plan.model_validate(raw)
    saved = plan.model_dump(by_alias=True, exclude_unset=True)
    assert "assemblies" not in saved and len(saved["boundaries"]) == 3
    site = Construction(repo, Plan.model_validate(saved))
    assert site.controls == {(3, 4, 0): "entry"}
    assert site.openings["entry"] == [(4, 5, 0), (5, 5, 0)]
    assert design_evidence.access(site)["openings"][0]["state"] == "controlled_closed"
    a, b = (4, 4, 0), (4, 6, 0)
    assert design_evidence.approach_paths(site, [a])[0][b] == 2
    # The reverse trip has to go around this short wall.
    assert design_evidence.approach_paths(site, [b])[0][a] > 2

    plan.openings[0].gate.sides = ["south"]
    with pytest.raises(SpatialError, match="closed without a control"):
        Construction(repo, plan)
    plan.openings[0].terrain = "t_leaf_open"
    site = Construction(repo, plan)
    assert design_evidence.access(site)["openings"][0]["state"] == "controlled_open"
    assert design_evidence.approach_paths(site, [a])[0][b] == 2


def test_controls_require_exact_posts_free_handles_and_isolated_runs(controlled_entry):
    repo, raw = controlled_entry
    plan = Plan.model_validate(raw)
    plan.openings[0].gate.sides = ["east"]
    with pytest.raises(SpatialError, match="opening axis"):
        Construction(repo, plan)
    plan.openings[0].gate.sides = ["north"]
    repo.definitions["gate"]["t_mechanism"]["walls"] = ["other"]
    with pytest.raises(SpatialError, match="frame the gate"):
        Construction(repo, plan)
    repo.definitions["gate"]["t_mechanism"]["walls"] = ["t_wall"]
    raw["fixtures"] = [{"at": [3, 4], "terrain": "t_paving"}]
    with pytest.raises(SpatialError, match="move the control"):
        Construction(repo, Plan.model_validate(raw))
    raw["fixtures"] = [{"at": [3, 6], "terrain": "t_leaf_open"}]
    with pytest.raises(SpatialError, match="must operate only"):
        Construction(repo, Plan.model_validate(raw))


def test_vehicle_access_requires_a_usable_transition(construction):
    repo, raw = construction
    raw["access"] = [{"id": "drive", "mode": "vehicular", "span": [4, 5], "space": "front", "opening": "entry"}]
    with pytest.raises(SpatialError, match="clear aligned lane"):
        Construction(repo, Plan.model_validate(raw))
    repo.tile_catalog["t_gate"] = dict(repo.tile_catalog["t_locked"], flags=["DOOR"], open="t_gate_open")
    repo.structural_families["t_gate"] = "gates"
    repo.tile_catalog["t_gate_open"] = dict(repo.tile_catalog["t_floor"], close="t_gate")
    raw["openings"][0]["terrain"] = "t_gate"
    Construction(repo, Plan.model_validate(raw))
    del repo.tile_catalog["t_gate_open"]["close"]
    with pytest.raises(SpatialError, match="clear aligned lane"):
        Construction(repo, Plan.model_validate(raw))


def test_registration_uses_one_native_control_for_a_vehicle_door_bank(controlled_entry):
    repo, raw = controlled_entry
    repo.design.add({}, {"type": "location_activity", "id": "vehicle_service", "requirements": {},
                         "required_stock_roles": [], "suitable_stock_roles": []})
    drawing = direct_drawing.Drawing.model_validate({"title": "Garage", "floors": [
        {"z": 0, "tiles": [[0, 0]], "base": "t_floor", "paint": [
            {"asset": "t_paving", "cells": [[3, 0, 6, 4]]},
            {"asset": "t_wall", "cells": [[2, 5, 8, 5]]},
            {"asset": "t_locked", "cells": [[4, 5, 6, 5]]},
        ]},
    ]})
    registration = direct_drawing.Registration.model_validate({
        "access": [],
        "floors": [{"spaces": raw["spaces"]}],
    })
    ordinary = Construction(repo, direct_drawing.plan(repo, drawing, registration))
    structures.check_intent(ordinary, None)

    floor = registration.floors[0]
    floor.spaces[1].activities = ["vehicle_service"]
    internal = Construction(repo, direct_drawing.plan(repo, drawing, registration))
    structures.check_intent(internal, None)
    repo.tile_catalog["t_paving"]["//design"]["roles"].append("outdoor_ground")
    service = Construction(repo, direct_drawing.plan(repo, drawing, registration))
    with pytest.raises(SpatialError, match="one explicit opening") as error:
        structures.check_intent(service, None)
    assert error.value.issue["footprint"] == [(4, 5, 0), (6, 5, 0)]
    structures.check_intent(service, service.plan)

    gate = Plan.model_validate(raw).openings[0]
    floor.openings = [gate.model_copy(update={"end": (6, 5)})]
    registration.access = Plan.model_validate(raw).access
    site = Construction(repo, direct_drawing.plan(repo, drawing, registration))
    structures.check_intent(site, None)
    assert site.controls == {(3, 4, 0): "entry"}
    assert site.openings["entry"] == [(4, 5, 0), (5, 5, 0), (6, 5, 0)]


def test_wide_passage_intent_only_required_for_new_agent_work(construction):
    repo, raw = construction
    raw["openings"][0].update(terrain="t_floor", to=[6, 5])
    site = Construction(repo, Plan.model_validate(raw))
    structures.check_intent(site, site.plan)
    with pytest.raises(SpatialError, match="specify passage"):
        structures.check_intent(site, None)
    raw["openings"][0]["passage"] = "uncovered"
    structures.check_intent(Construction(repo, Plan.model_validate(raw)), None)


def test_review_distinguishes_missing_runs_and_connected_reader_targets(construction):
    repo, raw = construction
    raw.update(boundaries=[{"from": [2, 5], "to": [3, 5], "terrain": "t_wall"},
                           {"from": [7, 5], "to": [8, 5], "terrain": "t_wall"}], openings=[], routes=[])
    site = Construction(repo, Plan.model_validate(raw))
    assert structures.interfaces(site)["undeclared_clear_spans"] == [[(4, 5, 0), (6, 5, 0)]]
    repo.tile_catalog["t_reader"] = dict(repo.tile_catalog["t_wall"], examine_action="cardreader")
    repo.tile_catalog["t_door_metal_locked"] = repo.tile_catalog["t_locked"]
    raw["fixtures"] = [{"at": [1, 5], "terrain": "t_reader"}]
    raw["boundaries"][0]["to"] = [6, 5]
    raw["openings"] = [{"from": [4, 5], "to": [6, 5], "axis": "ns", "id": "entry",
                        "terrain": "t_door_metal_locked"}]
    site = Construction(repo, Plan.model_validate(raw))
    report = structures.interfaces(site)
    assert "undeclared_clear_spans" not in report
    assert report["card_readers"][0]["unlockable_cells"] == 3
    assert report["card_readers"][0]["openings"] == ["entry"]


def test_structural_search_deduplicates_overlapping_sources(construction):
    repo, _ = construction
    obs = building_details.Observations()
    row = [{"terrain": a, "furniture": None} for a in ("t_wall", "t_locked", "t_locked", "t_wall")]
    obs.structures.observe(repo, {"key": "doc", "id": "sample", "cells": [row]})
    samples = {"family": obs, "selected": obs}
    evidence = structures.profile(repo, samples)
    assert evidence["framed_runs"] == [["t_wall", "t_locked", 2, "t_wall", 1, "sample"]]
    context = {"_building_samples": samples, "_reference_policy": ReferencePolicy(plans=True, furnished_examples=True)}
    tools = designer.construction_tools(repo, development.ARCHITECTURE, context, [])
    schema, _, browse = tools["browse_structures"]
    result = browse(schema(family="security", query="locked"))["matches"]["t_locked"]
    assert result["previews"] == 1
    assert result["adjacent_terrain"] == [("t_wall", 1)]


def study_inputs(designed_site):
    repo, geometry = designed_site
    repo.definitions["overmap_location"]["lot"] = {"id": "lot"}
    geometry["access"] = [{"id": "path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    draft = Draft(id="1" + "0" * 31, provider_consent=True, stage=development.PROGRAM,
                  location_function="test_site", difficulty="test_difficulty", construction_workflow=True,
                  direction=development.SiteBrief(
                      siting=siting.SiteIntent(setting="edge", placement="independent", neighbors=[],
                                              parcels=[{"omt": [0, 0], "location": "lot"}],
                                              setback_and_orientation="face trail"),
                      reference_lessons="reference", history_and_identity="designer argument",
                      approach_and_reveal="entry", risk_reward_and_retreat="back"))
    program = development.Program(
        title="Test", identity="Service", occupants="Workers", player_experience="Explore",
        loot="Tools", threats="Threats", site="Lot",
        spaces=[development.Purpose(name=row["name"], purpose="Equipment", activities=row.get("activities", []),
                                    capacity="Two", relationships="Adjacent", access="service", requirements="Work")
                for row in geometry["spaces"]],
        study=development.Study(operation="Service", compression="Work", visible_evidence="Desk",
                                route_choices="Entry", areas=[["front", "inside", "isolated"]],
                                patterns=[development.Pattern(name="desk", space="inside", anchors=[(0, 1)],
                                                              parts=[{"asset": "f_desk", "at": [0, 0]}])]),
    )
    return repo, geometry, draft, program


def test_drawing_groups_use_local_offsets_and_replay_after_moving_the_anchor(construction):
    from server import direct_drawing, drawing_workspace as workspace

    repo, _ = construction
    source = workspace.Plan(
        title="Test", principles="Test relative geometry.",
        groups=[{"id": "pair", "elements": [
            {"op": "paint", "id": "a", "asset": "t_wall", "cells": [[0, 0, 2, 0]]},
            {"op": "opening", "id": "b", "relative_to": "a", "asset": "t_locked", "cells": [[0, 0]]},
        ]}],
        levels=[{"base": "t_floor", "elements": [
            {"op": "block", "id": "outer", "wall": "t_wall", "floor": "t_floor", "rect": [1, 2, 5, 6]},
            {"op": "transform", "id": "copies", "group": "pair", "relative_to": "outer", "corner": "se",
             "mirror": "x", "at": [1, 0], "count": 2, "step": [4, 0]},
        ]}],
    )
    review = workspace.Review(decision="revise", assessment="Move the anchor.", edits=[
        {"id": "outer", "value": {"op": "block", "id": "outer", "wall": "t_wall", "floor": "t_floor",
                                   "rect": [1, 4, 5, 8]}},
    ])
    for plan, y in ((review.revised(source), 8), (source, 6)):
        cells, _ = direct_drawing.layers(repo, workspace.draw(repo, plan).drawing.floors[0])
        assert cells[6, y] == "t_wall"
        assert {p for p, asset in cells.items() if asset == "t_locked"} == {(8, y), (12, y)}
    with pytest.raises(SpatialError, match="Define outer"):
        workspace.draw(repo, workspace.Review(decision="revise", assessment="Delete.", edits=[
            {"id": "outer"},
        ]).revised(source))


def test_derived_geometry_replays_shared_faces_spans_and_floor_alignment(construction):
    from server import direct_drawing, drawing_workspace as workspace

    repo, _ = construction
    base = {"op": "block", "id": "a", "wall": "t_wall", "floor": "t_floor", "rect": [2, 2, 8, 8]}
    plan = workspace.Plan(title="Test", levels=[
        {"base": "t_floor", "elements": [
            base,
            {**base, "id": "b", "rect": [0, 0, 4, 4],
             "attach": {"to": "a", "side": "east", "align": "center", "gap": -1}},
            {"op": "opening", "id": "link", "asset": "t_locked",
             "cells": [[{"of": "a", "edge": "east"}, {"of": "b", "edge": "center_y"}]]},
            {"op": "paint", "id": "span", "asset": "t_paving",
             "cells": [[{"of": "a", "edge": "west", "offset": 1}, 14, {"of": "b", "edge": "east"}, 14]]},
            {"op": "paint", "id": "end", "asset": "t_paving", "cells": [[0, 0]],
             "attach": {"to": "span", "side": "south", "align": "end", "gap": 2, "offset": -1}},
        ]},
        {"z": 1, "base": "t_floor", "elements": [
            {"op": "paint", "id": "above", "asset": "t_paving",
             "cells": [[{"of": "span", "edge": "center_x", "z": 0}, {"of": "link", "edge": "north", "z": 0}]]},
        ]},
    ])
    edit = workspace.Review(decision="revise", assessment="Move and resize.", edits=[
        {"id": "a", "value": {**base, "rect": [3, 4, 12, 12]}},
    ])
    for source, x, y, start in ((plan, 8, 5, 3), (edit.revised(plan), 12, 8, 4)):
        lower, upper = workspace.draw(repo, source).drawing.floors
        cells, _ = direct_drawing.layers(repo, lower)
        assert cells[x, y] == "t_locked"
        assert [cells[i, y - 1] for i in range(x - 1, x + 2)] == ["t_floor", "t_wall", "t_floor"]
        assert {i for i, j in cells if j == 14} == set(range(start, x + 5))
        assert cells[x + 3, 17] == "t_paving"
        assert upper.paint[0].cells == [((start + x + 4) // 2, y)]


def test_linked_openings_and_enclosed_finishes_follow_a_dimension_change(tmp_path):
    from server import direct_drawing, drawing_workspace as workspace

    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_wall", "move_cost": 0, "flags": ["WALL"]},
        {"type": "terrain", "id": "t_locked", "move_cost": 0, "flags": ["LOCKED"]},
        *[{"type": "terrain", "id": name, "move_cost": 2, "flags": ["FLAT"]}
          for name in ("t_floor_a", "t_floor_b")],
    ])
    source = workspace.Plan(title="Test", levels=[{"base": "t_floor_a", "elements": [
        {"op": "guide", "id": "edge", "rect": [8, 0, 8, 8]},
        {"op": "block", "id": "box", "wall": "t_wall", "floor": "t_floor_a",
         "rect": [2, 2, {"of": "edge", "edge": "east"}, 8]},
        {"op": "on_wall", "id": "entry", "of": "box", "side": "north", "asset": "t_locked"},
        {"op": "paint", "id": "partition", "asset": "t_wall",
         "cells": [[3, 5, {"of": "box", "edge": "east", "offset": -1}, 5]]},
        {"op": "finish", "id": "surface", "asset": "t_floor_b", "at": [3, 3]},
    ]}])
    resized = workspace.Changes(edits=[{"id": "box", "adjust": {"edges": [0, 0, 2, 0]}}]).revised(source)
    for plan, right in ((source, 8), (resized, 10)):
        cells, _ = direct_drawing.layers(repo, workspace.draw(repo, plan).drawing.floors[0])
        assert cells[(right + 2) // 2, 2] == "t_locked"
        assert cells[right - 1, 4] == "t_floor_b" and cells[right - 1, 6] == "t_floor_a"
        assert cells[right, 4] == cells[right - 1, 5] == "t_wall"
    resized.levels[0].elements[-1].at = (0, 0)
    with pytest.raises(SpatialError, match="site edge"):
        workspace.draw(repo, resized)


def test_drawing_references_must_be_unambiguous_and_already_defined(construction):
    from server import drawing_workspace as workspace

    repo, _ = construction
    plan = workspace.Plan(title="Test", levels=[{"base": "t_floor", "elements": [
        {"op": "guide", "id": "a", "rect": [2, 2, 4, 4]},
        {"op": "paint", "id": "b", "asset": "t_paving", "cells": [[{"of": "a", "edge": "east"}, 3]]},
    ]}])
    stroke = plan.levels[0].elements[1]
    stroke.relative_to = "a"
    with pytest.raises(SpatialError, match="without relative_to"):
        workspace.draw(repo, plan)
    stroke.relative_to = None
    edge = stroke.cells[0][0]
    edge.edge = "south"
    with pytest.raises(SpatialError, match="axis"):
        workspace.draw(repo, plan)
    edge.edge = "east"
    plan.levels[0].elements.reverse()
    with pytest.raises(SpatialError, match="Define a"):
        workspace.draw(repo, plan)


def test_polygon_shell_preserves_concavities_openings_and_group_transforms(construction):
    from server import direct_drawing, drawing_workspace as workspace
    from server.spatial_observations import Inspection, Survey

    repo, _ = construction
    vertices = [(0, 0), (7, 0), (7, 3), (4, 3), (4, 6), (0, 6)]
    plan = workspace.Plan(title="Test", groups=[{"id": "unit", "elements": [
        {"op": "polygon", "id": "shell", "vertices": vertices, "wall": "t_wall", "floor": "t_floor"},
        {"op": "opening", "id": "door", "relative_to": "shell", "asset": "t_locked", "cells": [[4, 4]]},
    ]}], levels=[{"base": "t_paving", "elements": [
        {"op": "transform", "id": "first", "group": "unit", "at": [1, 1]},
        {"op": "transform", "id": "second", "group": "unit", "relative_to": "first",
         "corner": "ne", "at": [2, 0], "mirror": "x"},
    ]}])
    rendered = workspace.draw(repo, plan)
    cells, _ = direct_drawing.layers(repo, rendered.drawing.floors[0])
    survey = Survey(repo, rendered)
    for name in ("first", "second"):
        # Each mirrored copy has a 3 by 3 recess outside its footprint.
        assert survey.inspect(Inspection(at=name))["element"]["cells"] == 8 * 7 - 3 * 3
    expected = [
        "########",
        "#......#",
        "#......#",
        "#...####",
        "#...+   ",
        "#...#   ",
        "#####   ",
    ]
    key = {"#": "t_wall", ".": "t_floor", "+": "t_locked", " ": None}
    for y, row in enumerate(expected, 1):
        for x, glyph in enumerate(row):
            assert cells.get((1 + x, y)) == cells.get((17 - x, y)) == key[glyph]
    shell = plan.groups[0].elements[0]
    shell.vertices = [*reversed(vertices), vertices[-1]]
    assert direct_drawing.layers(repo, workspace.draw(repo, plan).drawing.floors[0])[0] == cells
    shell.vertices = [(0, 0), (4, 0), (5, 3), (0, 3)]
    with pytest.raises(SpatialError, match="axis-aligned"):
        workspace.draw(repo, plan)
    shell.vertices = [(0, 0), (1, 0), (1, 4), (0, 4)]
    with pytest.raises(SpatialError, match="interior"):
        workspace.draw(repo, plan)


@pytest.mark.parametrize("operation", ["surface", "paint"])
def test_surfaces_cannot_erase_a_named_boundary(construction, operation):
    from server import drawing_workspace as workspace

    repo, _ = construction
    plan = workspace.Plan(title="Drawing", levels=[{"base": "t_paving", "elements": [
        {"op": "shell", "id": "shell", "rect": [2, 2, 8, 8]},
        {"op": operation, "id": "walk", "asset": "t_paving", "cells": [[4, 0, 4, 2]]},
    ]}])
    with pytest.raises(SpatialError) as collision:
        workspace.draw(repo, plan)
    assert collision.value.issue["position"] == (4, 2, 0)
    assert collision.value.issue["element"] == "walk"
    assert collision.value.issue["overwritten_element"] == "shell"
    plan.levels[0].elements[-1].cells = [(4, 0, 4, 1)]
    # Cut the door before drawing the walk so the moved stroke encounters the door.
    plan.levels[0].elements.insert(1, workspace.WallOpening(op="opening", id="door", of="shell",
                                                           side="north", offset=2, asset="t_locked"))
    workspace.draw(repo, plan)
    moved = workspace.Changes(edits=[{"id": "walk", "adjust": {"move": [0, 1]}}])
    with pytest.raises(SpatialError) as covered:
        workspace.draw(repo, moved.revised(plan))
    assert covered.value.issue["position"] == (4, 2, 0)
    assert covered.value.issue["element"] == "walk"
    assert covered.value.issue["overwritten_element"] == "door"


def test_wall_depth_uses_the_finished_grid_across_tile_seams(tmp_path):
    from server import drawing_workspace as workspace

    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": ident, "move_cost": 0, "flags": ["WALL"]}
        for ident in ("t_wall", "t_brick_wall", "t_rock", "t_fence")
    ])
    plan = workspace.Plan(title="Test", groups=[{"id": "layer", "elements": [
        {"op": "paint", "id": "line", "asset": "t_wall", "cells": [[0, 0, 0, 6]]},
    ]}], levels=[
        {"z": -1, "base": "t_rock", "elements": []},
        {"base": "t_floor", "tiles": [[0, 0], [1, 0]], "elements": [
            {"op": "paint", "id": "shared", "asset": "t_brick_wall", "cells": [[23, 4, 23, 10]]},
            {"op": "transform", "id": "layers", "group": "layer", "at": [22, 4], "count": 2, "step": [2, 0]},
            {"op": "paint", "id": "junction", "asset": "t_wall", "cells": [[6, 5, 12, 5], [9, 3, 9, 7]]},
            {"op": "paint", "id": "post", "asset": "t_wall", "cells": [[3, 3, 4, 4]]},
            {"op": "paint", "id": "fence", "asset": "t_fence", "cells": [[6, 6, 12, 6]]},
        ]},
        {"z": 1, "base": "t_floor", "elements": [
            {"op": "paint", "id": "band", "asset": "t_wall", "cells": [[3, 4, 7, 5]]},
            {"op": "opening", "id": "passage", "asset": "t_floor", "cells": [[5, 4, 5, 5]]},
        ]},
    ])
    drawing = workspace.draw(repo, plan)
    issue, = workspace.inspect(repo, drawing)[0]["errors"]
    assert "z=0" in issue and "[22, 4, 24, 10]" in issue
    accept = workspace.Review(decision="accept", assessment="Ready.")
    with pytest.raises(SpatialError, match="thick wall"):
        drawing.accept(repo, accept, require_character=False)
    assert drawing.assessment is None
    fix = workspace.Review(decision="revise", assessment="Share the central line.", edits=[{"id": "layers"}])
    fixed = workspace.draw(repo, fix.revised(plan))
    fixed.accept(repo, accept, require_character=False)


def test_wall_exception_requires_review_and_matches_only_one_current_span(construction):
    from server import drawing_workspace as workspace

    repo, _ = construction
    draft = Draft(id="test", provider_consent=True, construction_workflow=True, stage=development.DIRECTION)
    plan = workspace.Plan(title="Test", levels=[{"base": "t_floor", "elements": [
        {"op": "paint", "id": "barrier", "asset": "t_wall", "cells": [[2, 4, 4, 5]]},
    ]}])
    development.apply(repo, draft, plan)
    exception = {"z": 0, "rect": [2, 4, 4, 5], "reason": "A breach must penetrate two separate barriers."}
    with pytest.raises(ValueError, match="exact drawing"):
        workspace.Review(decision="accept", assessment="Ready.", wall_exceptions=[exception])
    with pytest.raises(ValueError, match="reason"):
        workspace.WallException(**{**exception, "reason": " "})
    accept = workspace.Review(decision="accept", assessment="Ready.")
    for wrong in ({"z": 1}, {"rect": [0, 0, 23, 23]}):
        development.apply(repo, draft, workspace.Review(
            decision="revise", assessment="Check.", wall_exceptions=[{**exception, **wrong}]))
        with pytest.raises(SpatialError, match="thick wall"):
            development.apply(repo, draft, accept)
        assert draft.stage == development.DIRECTION
    development.apply(repo, draft, workspace.Review(
        decision="revise", assessment="Retain the barrier.", wall_exceptions=[exception]))
    draft = Draft.model_validate_json(draft.model_dump_json())
    development.apply(repo, draft, accept)
    assert draft.stage == development.DRESS
    assert any(exception["reason"] in detail for item in draft.timeline for detail in item.details)


def test_drawing_checks_vertical_access_and_opening_support(tmp_path):
    from server import drawing_workspace as workspace
    from server.spatial_observations import Inspection, Survey

    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_up", "move_cost": 2, "flags": ["GOES_UP"]},
        {"type": "terrain", "id": "t_down", "move_cost": 2, "flags": ["GOES_DOWN"]},
        {"type": "terrain", "id": "t_open_air", "move_cost": 0, "flags": ["NO_FLOOR"]},
    ])
    sketch_schema = decision.construction_schema("submit_design", workspace.RoughSketch.model_json_schema(), {})
    steps = sketch_schema["$defs"]["SketchSteps"]["properties"]
    assert steps["at"]["description"] == workspace.STAIR_RULE
    assert "up" not in steps and "down" not in steps
    plan = workspace.Plan(title="Test", principles="Check stairs.", levels=[
        {"base": "t_floor", "elements": [{"op": "stairs", "id": "steps", "at": [4, 4],
                                         "up": "t_up", "down": "t_down"}]},
        {"z": 1, "base": "t_open_air", "elements": [
            {"op": "paint", "id": "landing", "asset": "t_floor", "cells": [[4, 4, 5, 4]]},
        ]},
    ])
    # The sketch chooses a flight. Detailing chooses its terrain.
    with pytest.raises(ValueError, match="stairs"):
        workspace.RoughSketch.model_validate(plan.model_dump(exclude={"principles", "wall_exceptions"}))
    drawing = workspace.draw(repo, plan)
    feedback, _, bounds = workspace.inspect(repo, drawing)
    assert set(bounds) == {0, 1} and not feedback["errors"] and not feedback["isolated_from_site_edge"]
    assert drawing.stairs[0].upper == (4, 4, 1)
    assert Survey(repo, drawing).inspect(Inspection(at="steps"))["cell"]["paired_with"] == (4, 4, 1)
    duplicate = plan.model_copy(deep=True)
    duplicate.levels[1].elements.append(workspace.Steps(op="stairs", id="return", at=(4, 4), up="t_up", down="t_down"))
    with pytest.raises(SpatialError, match="steps") as conflict:
        workspace.draw(repo, duplicate)
    assert conflict.value.issue["position"] == (4, 4, 1)
    with pytest.raises(SpatialError, match="z=1"):
        workspace.draw(repo, plan.model_copy(update={"levels": plan.levels[:1]}))
    plan.levels[1].elements[0].cells = [(4, 4)]
    assert "landing" in workspace.inspect(repo, workspace.draw(repo, plan))[0]["errors"][0]
    plan.levels[1].elements[0].cells = [(5, 4)]
    with pytest.raises(SpatialError, match="clear floor"):
        workspace.draw(repo, plan)
    plan.levels[1].elements[0].op = "opening"
    with pytest.raises(SpatialError, match="on a wall"):
        workspace.draw(repo, plan)


def architectural_proposal():
    return {
        "grammar": {"principles": "Enclosed work spaces.", "freedoms": "How visitors reach the team."},
        "brief": {
            "siting": {"setting": "Edge", "placement": "independent", "neighbors": [],
                       "parcels": [{"omt": [0, 0], "location": "lot"}], "setback_and_orientation": "Face trail"},
            "history_and_identity": "Occupied by a small team.",
            "design": {"identity": "Test identity", "form": "Compact enclosure", "organization": "Direct access"},
        },
        "ideas": [{"title": f"Title {i}", "decision": f"Arrangement {i}", "anchor": "axis", "consequences": [
            {"id": "box", "derived_from": "axis", "effect": "Center the enclosure on the axis."},
            {"id": "path", "derived_from": "box", "effect": "Meet the enclosure at its midpoint."},
        ]} for i in range(5)],
    }


def test_design_intent_is_optional_in_geometry_but_used_references_must_resolve(construction):
    from server import drawing_workspace as workspace

    repo, _ = construction
    ideas = architectural_proposal()["ideas"]
    draft = Draft(id="test", provider_consent=True, stage=development.DIRECTION, construction_workflow=True,
                  architectural_choice=workspace.DecisionSelection(ideas=ideas, index=0))
    choice = workspace.ArchitecturalDecision(title="Free", decision="Approach from two sides.")
    assert choice.anchor is None and not choice.consequences
    plan = workspace.Plan(title="Test", levels=[{"base": "t_floor", "elements": [
        {"op": "guide", "id": "axis", "rect": [5, 0, 5, 7]},
        {"op": "block", "id": "box", "wall": "t_wall", "floor": "t_floor",
         "rect": [{"of": "axis", "edge": "west", "offset": -2}, 2,
                  {"of": "axis", "edge": "east", "offset": 2}, 7]},
        {"op": "paint", "id": "path", "asset": "t_paving", "relative_to": "box", "cells": [[2, -2, 2, -1]]},
    ]}])
    development.apply(repo, draft, plan)
    # A saved decision with declared dependencies also permits independent geometry.
    detached = workspace.Review(decision="revise", assessment="Disconnect.", edits=[
        {"id": "path", "value": {"op": "paint", "id": "path", "asset": "t_paving", "cells": [[5, 0, 5, 1]]}},
    ])
    development.apply(repo, draft, detached)
    assert draft.workspace.resolved["path"].bounds == (5, 0, 5, 1)
    development.apply(repo, draft, workspace.Review(decision="revise", assessment="Drop.", edits=[{"id": "path"}]))
    assert "path" not in draft.workspace.resolved
    with pytest.raises(SpatialError, match="Define axis"):
        development.apply(repo, draft, workspace.Review(decision="revise", assessment="Drop.", edits=[{"id": "axis"}]))
    assert draft.workspace.revision == 3


@pytest.mark.parametrize("leaf", ["t_windowed_leaf", "t_windowed_leaf_open"])
def test_glazed_door_and_operable_window_use_native_properties(tmp_path, leaf):
    from server import direct_drawing, drawing_workspace as workspace
    from server.spatial_observations import Inspection, Survey

    repo = fixture_repo(tmp_path, [
        {"type": "terrain", "id": "t_wall", "move_cost": 0, "flags": ["WALL"]},
        {"type": "terrain", "id": "t_windowed_leaf", "move_cost": 0, "flags": ["DOOR", "TRANSPARENT"],
         "open": "t_windowed_leaf_open"},
        {"type": "terrain", "id": "t_windowed_leaf_open", "move_cost": 2, "close": "t_windowed_leaf"},
        {"type": "terrain", "id": "t_door_pane", "move_cost": 0, "flags": ["WINDOW"], "open": "t_pane_open"},
        {"type": "terrain", "id": "t_pane_open", "move_cost": 0, "close": "t_door_pane"},
    ])
    plan = workspace.Plan(title="Openings", levels=[{"base": "t_floor", "elements": [
        {"op": "shell", "id": "room", "rect": [2, 2, 9, 8]},
        {"op": "opening", "id": "entry", "of": "room", "side": "west", "asset": leaf},
        {"op": "opening", "id": "light", "of": "room", "side": "east", "asset": "t_door_pane"},
        {"op": "zone", "id": "inside", "at": [4, 5]},
    ]}])
    drawing = workspace.draw(repo, plan)
    survey = Survey(repo, drawing)
    assert survey.inspect(Inspection(at="inside"))["windows"] == [(9, 5, 0)]
    assert survey.inspect(Inspection(to="inside"))["unavoidable_crossings"] == [(2, 5, 0)]
    assert not survey.inspect(Inspection(to="inside", avoid=["entry"]))["connected"]
    lowered = direct_drawing.lower(repo, drawing.drawing.floors[0], direct_drawing.Labels(spaces=[]), [])
    assert [o.terrain for o in lowered.openings] == [leaf]


def test_inspection_disambiguates_element_ids_by_floor(construction):
    from server import drawing_workspace as workspace
    from server.spatial_observations import Inspection, Survey

    repo, _ = construction
    plan = workspace.Plan(title="Levels", levels=[
        {"z": z, "base": "t_floor", "elements": [{"id": "line", "op": "guide", "rect": [2, 3, 7, 3]}]}
        for z in (-1, 0)
    ])
    survey = Survey(repo, workspace.draw(repo, plan))
    with pytest.raises(SpatialError, match="-1:line"):
        survey.inspect(Inspection(at="line"))
    assert survey.inspect(Inspection(at="-1:line"))["element"]["z"] == -1
    assert survey.inspect(Inspection(at="0:line"))["element"]["cells"] == 6


def test_spatial_inspection_distinguishes_intent_walls_and_open_floor(construction):
    from server import drawing_workspace as workspace
    from server.spatial_observations import Inspection, Survey

    repo, _ = construction
    rough = workspace.RoughSketch(title="Geometry", levels=[{"base": "t_paving", "elements": [
        {"op": "shell", "id": "outer", "rect": [2, 2, 22, 10]},
        {"op": "wall", "id": "divider", "span": [12, 3, 12, 9]},
        {"op": "opening", "id": "gap", "of": "divider"},
        {"op": "zone", "id": "one", "at": [4, 5]},
        {"op": "zone", "id": "two", "at": [18, 5]},
        {"op": "zone", "id": "three", "at": [18, 7]},
    ]}])
    drawing = workspace.draw(repo, rough.plan(), exploring=True)
    sketch = Survey(repo, drawing, rough=True)
    west = sketch.inspect(Inspection(at="one"))
    east = sketch.inspect(Inspection(at="two"))
    assert west["position"] == "northwest" and east["position"] == "northeast"
    assert east["id"] == sketch.inspect(Inspection(at="three"))["id"]
    shell = sketch.inspect(Inspection(at="outer"))
    assert {row["id"] for row in shell["regions"]} == {west["id"], east["id"]}
    assert not sketch.inspect(Inspection(at="one", to="two", avoid=["gap"]))["connected"]
    assert east["id"] in west["direct"] and east["id"] in west["across_wall"]
    assert west["openings"] == [{"at": (12, 6, 0), "side": "east", "kind": "sketch_gap",
                                 "other": east["id"], "clear_through": True}]
    # A finished bare passage fills across the gap just as registration does.
    finished = Survey(repo, drawing)
    assert finished.inspect(Inspection(at="one"))["id"] == finished.inspect(Inspection(at="two"))["id"]
    assert finished.inspect(Inspection(at="one", to="two", width=2))["clear_square"] is False


def test_wall_moves_preview_restore_and_clear_routes(construction):
    from server import drawing_workspace as workspace
    from server.spatial_observations import Inspection, Survey

    repo, _ = construction
    plan = workspace.Plan(title="Geometry", levels=[{"base": "t_paving", "elements": [
        {"op": "shell", "id": "outer", "vertices": [[2, 2], [18, 2], [18, 10], [2, 10]]},
        {"op": "wall", "id": "divider", "span": [10, 3, 10, 9]},
        {"op": "opening", "id": "pass", "of": "divider", "asset": "t_door_open"},
        {"op": "opening", "id": "entry", "cells": [[5, 2]], "asset": "t_door_open"},
        {"op": "surface", "id": "approach", "cells": [[5, 0, 5, 1]], "asset": "t_paving"},
    ]}])
    current = workspace.draw(repo, plan)
    survey = Survey(repo, current)
    left, right = survey.owner[4, 4, 0], survey.owner[15, 4, 0]
    route = survey.inspect(Inspection(to=right))
    assert route["connected"] and left in route["unavoidable_regions"]
    assert (10, 6, 0) in route["unavoidable_crossings"]
    assert survey.inspect(Inspection(avoid=[(10, 6, 0)]))["lost_regions_if_blocked"] == [right]
    assert survey.inspect(Inspection(avoid=["pass"]))["lost_regions_if_blocked"] == [right]
    assert survey.inspect(Inspection(at="approach", to="pass"))["connected"]
    assert survey.approaches()[0]["outside_steps_to_edge"]["north"] == 2
    draft = Draft(id="preview", provider_consent=True, stage=development.DIRECTION,
                  construction_workflow=True, workspace=current)
    preview = development._drawing_context(repo, draft)["_inspect_drawing"]
    move = workspace.Changes(edits=[{"id": "divider", "adjust": {"move": [-1, 0]}}])
    result = preview(development.DrawingInspection(at=(9, 6, 0), preview=move))
    assert result["preview"]["cell"]["terrain"] == "t_door_open"
    by_id = preview(development.DrawingInspection(at="pass", radius=1, preview=move))["preview"]
    assert by_id["cell"]["at"] == (9, 6, 0) and by_id["grid"]["origin"] == (8, 5, 0)
    assert survey.inspect(Inspection(at="pass"))["cell"]["at"] == (10, 6, 0)
    assert sorted(r["delta"]["area"] for r in result["changes"]["regions"]) == [-7, 7]
    assert preview(development.DrawingInspection(at=(9, 6, 0)))["cell"]["terrain"] == "t_floor"
    moved = move.revised(plan)
    restore = workspace.Changes(edits=[{"id": "divider", "restore": True}])
    assert restore.revised(moved, plan) == plan
    locked = workspace.Changes(edits=[{"id": "pass", "value": {
        "op": "opening", "id": "pass", "of": "divider", "asset": "t_locked",
    }}])
    result = preview(development.DrawingInspection(to=right, preview=locked))
    assert not result["preview"]["connected"] and result["preview"]["if_unlocked"]
    furniture = development.FurnishingInspection(to=right, preview={"floors": [
        {"z": 0, "paint": [{"asset": "f_desk", "cells": [[11, 6]]}]},
    ]})
    assert not preview(furniture)["preview"]["connected"]
    assert survey.inspect(Inspection(to=right))["connected"]


def spatial_program(name):
    from server.drawing_workspace import SpatialProgram

    return SpatialProgram(areas=[
        {"name": f"Station {name}", "intent": "Two work benches", "activities": ["test_service", "test_support"]},
        {"name": "Entry", "intent": "Walk through"},
    ], relationships=[{"between": ["Entry", f"Station {name}"], "intent": "Keep delivery access clear."}])


def test_spatial_program_validates_names_counts_and_links():
    from server.drawing_workspace import SpatialProgram

    program = spatial_program("A").model_dump()
    for change in ({"name": "entry"}, {"name": "Other"}, {"count": 0}):
        invalid = deepcopy(program)
        invalid["areas"][0].update(change)
        with pytest.raises(ValueError):
            SpatialProgram.model_validate(invalid)


def test_sketch_comparison_can_replace_one_drawing_without_changing_the_others(designed_site):
    from server import drawing_workspace as workspace

    repo, _ = designed_site
    proposals = workspace.Shortlist(ideas=architectural_proposal()["ideas"], shortlist=[4, 1, 2],
                                    differences="Different patterns of circulation.")
    draft = Draft(id="test", provider_consent=True, stage=development.DECISIONS, construction_workflow=True,
                  location_function="test_site", difficulty="test_difficulty")
    development.apply(repo, draft, proposals)
    for activities, message in [([], "Missing required"), (["test_service", "test_support", "bad"], "outside")]:
        invalid = spatial_program("A")
        invalid.areas[0].activities = activities
        with pytest.raises(SpatialError, match=message):
            development.apply(repo, draft, invalid)
        assert not draft.exploration.programs
    development.apply(repo, draft, spatial_program("A"))

    def block(rect, base="t_paving"):
        return workspace.RoughSketch(title="Option", levels=[{"base": base, "elements": [
            {"op": "block", "id": "box", "rect": rect},
        ]}])

    with pytest.raises(SpatialError, match="neutral"):
        development.apply(repo, draft, block([0, 0, 5, 7], "t_locked"))
    draft = Draft.model_validate_json(draft.model_dump_json())
    assert draft.stage == development.OPTIONS and draft.exploration.programs == {"A": spatial_program("A")}
    development.apply(repo, draft, block([0, 0, 5, 7]))
    development.apply(repo, draft, spatial_program("B"))
    with pytest.raises(SpatialError, match="repeats"):
        development.apply(repo, draft, block([3, 5, 10, 10]))
    development.apply(repo, draft, block([2, 2, 7, 10]))
    development.apply(repo, draft, spatial_program("C"))
    development.apply(repo, draft, block([2, 2, 9, 9]))
    assert draft.stage == development.COMPARE
    readings = [{"option": option, "organization": "Centered.", "strength": "Access.", "tradeoff": "Depth."}
                for option in "CBA"]
    redraw = workspace.SketchComparison(readings=readings, replace="B", reason="A and B differ only in length.")
    first, second, third = draft.exploration.sketches
    development.apply(repo, draft, redraw)
    draft = Draft.model_validate_json(draft.model_dump_json())
    assert draft.stage == development.SPATIAL and draft.exploration.pending() == "B"
    assert draft.exploration.programs == {k: spatial_program(k) for k in "AC"}
    context = development.context(repo, draft)[1]
    assert context["reason_to_rethink"] == redraw.reason and "spatial_program" not in context
    development.apply(repo, draft, spatial_program("replacement"))
    development.apply(repo, draft, block([3, 2, 15, 7]))
    assert draft.stage == development.COMPARE
    assert draft.exploration.sketches[::2] == [first, third]
    assert draft.exploration.sketches[1] != second
    with pytest.raises(SpatialError, match="already used"):
        development.apply(repo, draft, redraw)
    development.apply(repo, draft, workspace.SketchComparison(readings=readings, selected="B", reason="Clear path."))
    assert draft.stage == development.DETAIL and draft.sketch_revision == draft.workspace.revision
    assert draft.workspace.plan == draft.exploration.sketches[1]
    assert draft.architectural_decision == proposals.ideas[0]
    winner = spatial_program("replacement").model_dump(exclude_defaults=True)
    for stage in (development.DETAIL, development.DRESS):
        draft.stage = stage
        assert development.context(repo, draft)[1]["spatial_program"] == winner


def test_default_sketch_keeps_the_decision_and_program_without_comparison(designed_site, monkeypatch):
    from server import drawing_workspace as workspace

    repo, _ = designed_site
    draft = Draft(id="test", provider_consent=True, stage=development.PROPERTY, construction_workflow=True,
                  location_function="test_site", difficulty="test_difficulty")
    with monkeypatch.context() as config:
        config.delenv("CATACLYSM_SINGLE_SKETCH", raising=False)
        config.delenv("CATACLYSM_DIRECT_SKETCHES", raising=False)
        development.apply(repo, draft, workspace.PropertyProgram(
            users_and_use="Visitors", requirements="Service", arrivals_and_service="On foot"))
    assert draft.stage == development.CONTRAST
    development.apply(repo, draft, workspace.StyleStudy(target="Test", identity="Workshop", contrasts=[
        {"style": name, "approach": "Shared space", "distinction": "Direct entry"} for name in ("A", "B")
    ]))
    intent = architectural_proposal()
    development.apply(repo, draft, workspace.ArchitecturalGrammar(**intent["grammar"]))
    draft = Draft.model_validate_json(draft.model_dump_json())
    assert development.submission_model(draft) is workspace.ArchitecturalDecision
    decision = workspace.ArchitecturalDecision(title="Service court", decision="Work around a shared court.")
    development.apply(repo, draft, decision)
    program = spatial_program("A")
    assert draft.stage == development.SPATIAL
    development.apply(repo, draft, program)
    assert draft.stage == development.OPTIONS
    development.apply(repo, draft, workspace.RoughSketch(title="Shop", case_for="Direct access.", levels=[
        {"base": "t_paving", "elements": [{"op": "block", "id": "box", "rect": [1, 1, 6, 9]}]},
    ]))
    draft = Draft.model_validate_json(draft.model_dump_json())
    assert draft.stage == development.DETAIL and draft.workspace.plan == draft.exploration.sketches[0]
    assert draft.exploration.comparison is None and draft.architectural_decision == decision
    context = development.context(repo, draft)[1]
    assert context["case_for"] == "Direct access." and "selection_reason" not in context
    assert context["spatial_program"] == program.model_dump(exclude_defaults=True)
    assert context["architectural_grammar"] == intent["grammar"]


def test_direct_sketches_resume_and_redraw_without_a_shortlist(designed_site, monkeypatch):
    from server import drawing_workspace as workspace

    repo, _ = designed_site
    draft = Draft(id="test", provider_consent=True, stage=development.PROPERTY, construction_workflow=True,
                  location_function="test_site", difficulty="test_difficulty")
    program = workspace.PropertyProgram(users_and_use="Visitors", requirements="Service", arrivals_and_service="On foot")
    with monkeypatch.context() as config:
        config.setenv("CATACLYSM_DIRECT_SKETCHES", "1")
        development.apply(repo, draft, program)
    draft = Draft.model_validate_json(draft.model_dump_json())

    def sketch(depth):
        assert draft.stage == development.OPTIONS
        context = development.context(repo, draft)[1]
        assert context["property_program"] == program.model_dump()
        assert not {"architectural_decision", "spatial_program", "architectural_grammar", "proposals"} & context.keys()
        development.apply(repo, draft, workspace.RoughSketch(title="Option", case_for=f"Depth {depth}", levels=[
            {"base": "t_paving", "elements": [{"op": "block", "id": "box", "rect": [1, 1, 6, depth]}]},
        ]))

    for depth in (7, 8, 9):
        sketch(depth)
    assert draft.stage == development.COMPARE
    readings = [{"option": option, "organization": "Centered.", "strength": "Access.", "tradeoff": "Depth."}
                for option in "ABC"]
    development.apply(repo, draft, workspace.SketchComparison(readings=readings, replace="B", reason="Too similar."))
    sketch(11)
    assert all("case_for" not in entry for entry in development.context(repo, draft)[1]["proposals"].values())
    development.apply(repo, draft, workspace.SketchComparison(readings=readings, selected="B", reason="Clear path."))
    assert draft.stage == development.DETAIL and draft.architectural_decision is None
    assert development.context(repo, draft)[1]["case_for"] == "Depth 11"


def test_rejected_detail_keeps_the_call_and_reasoning_for_a_local_correction(construction):
    from server import drawing_workspace as workspace

    repo, _ = construction
    stage = development.DETAIL
    state = development.DecisionState(stage=stage)
    budget = Budget(Limits(), lambda _: None, construction=True)
    png = PNG_HEADER + b"0" * 8 + pack(">II", 64, 48)
    context = {"construction_workflow": True, "brief": "Mark the entrance.", "_decision": state,
               "contract": {"function": {"id": "test_site"}, "activities": []},
               "_history": decision.DecisionHistory(state), "_floor_images": [
                   FloorImage(0, (0, 0, 23, 23), "Unfurnished floor", png),
               ]}
    siting = architectural_proposal()["brief"]["siting"]
    edit = {"id": "mark", "value": {"op": "paint", "id": "mark", "asset": "t_floor", "cells": [[5, 1]]}}
    requests = []

    def create(**request):
        requests.append(request)
        assert request["parallel_tool_calls"]
        if len(requests) == 1:
            assert "patch_detail" not in callable_tools(request)
            return stream({"assessment": "Clear entry.", "siting": siting, "edits": [edit]},
                          written=100, reasoning="detail-reasoning")
        assert "patch_detail" in callable_tools(request)
        assert request["tools"] == requests[0]["tools"]
        assert request["input"][:len(requests[0]["input"])] == requests[0]["input"]
        assert [m["encrypted_content"] for m in request["input"] if m.get("type") == "reasoning"] == ["detail-reasoning"]
        prompt, images = decision_prompt(request)
        assert prompt["validation_error"] == state.issue["message"]
        assert "rejected_proposal" not in prompt and "rejected_proposal" not in prompt["correction"]
        assert sum(item["type"] == "input_image" for item in images) == 1
        return stream({"siting": {**siting, "parcels": [{"omt": [0, 0], "location": "field"}]}},
                      "patch_detail", turn=2)

    def submit():
        return asyncio.run(designer.decide(runner_for(create), repo, stage, workspace.Detail, context, None, budget))

    original = submit()
    state.rejected = original.model_dump(mode="json", by_alias=True, exclude_unset=True)
    state.issue = {"code": "site", "message": "Use an available parcel."}
    context.update(issue=state.issue, rejected_proposal=state.rejected)
    corrected = submit()
    assert corrected.siting.parcels[0].location == "field" and original.siting.parcels[0].location == "lot"
    assert corrected.edits == original.edits and len(requests) == 2
    assert "detail-reasoning" not in state.model_dump_json()
    assert budget.budget_tokens == 970  # 1000 input, 40 output, 100 reads and 100 writes.


def test_workspace_review_and_furnishing_are_separate_durable_decisions(designed_site, monkeypatch):
    from server import direct_drawing, drawing_workspace as workspace, generation
    from server.spatial_observations import Inspection

    repo, _, draft, _ = study_inputs(designed_site)
    monkeypatch.setenv("CATACLYSM_SINGLE_SKETCH", "0")
    monkeypatch.delenv("CATACLYSM_DIRECT_SKETCHES", raising=False)
    monkeypatch.delenv("MAP_EDITOR_OPENAI_MODEL", raising=False)
    repo.design.require("furniture", "f_desk")["definition"]["//design"]["description"] = (
        "An oak writing desk at a service station."
    )
    repo.tile_catalog["f_desk"]["workbench"] = {"multiplier": 1.1}
    monkeypatch.setattr(decision, "MAX_LOOKUP_CONTEXT_BYTES", 1)  # Force eviction after the next search.
    draft.direction = None
    draft.location_function = None
    draft.stage = development.INFER
    development.apply(repo, draft, development.FunctionChoice(location_function="test_site", explanation="Matches."))
    draft.references = ["withhold_until_drawing"]
    draft.brief = "Design a work space. Work without furnished examples or reference plans."
    program = {"users_and_use": "A small repair team.", "requirements": "Equipment service.",
               "arrivals_and_service": "Visitors carry tools on foot.",
               "built_ins": [{"name": "Station", "purpose": "Separate fixed equipment from deliveries."}],
               "additions": [{"name": "Receiving", "purpose": "Leave tools for repair."}]}
    study = {"target": "Test", "identity": "Elongated enclosure", "contrasts": [
        {"style": name, "approach": "Shared space", "distinction": "Direct entry"}
        for name in ("A", "B")
    ]}
    intent = architectural_proposal()
    shortlist = {"ideas": intent["ideas"], "shortlist": [5, 4, 2], "differences": "Which edge controls arrival."}
    with pytest.raises(ValueError):
        workspace.Shortlist.model_validate({**shortlist, "shortlist": [5, 5, 2]})
    with pytest.raises(ValueError, match="distinct"):
        workspace.ArchitecturalDecisions(ideas=[intent["ideas"][0]] * 5)
    png = PNG_HEADER + b"\x00\x00\x00\x0dIHDR" + pack(">II", 480, 480)

    def render(root, floors, bounds, **options):
        assert floors[0]["docs"][0]["cells"][3][3]["terrain"] == "t_floor"
        return [FloorImage(0, bounds[0], "", png)]

    monkeypatch.setattr(generation, "render_floor_images", render)
    budget = Budget(Limits(), lambda _: None, construction=True)
    updated = deepcopy(intent["ideas"][3])
    updated["decision"] = "Let the axis control the approach and enclosure independently."
    updated["consequences"][1].update(derived_from="axis", effect="Follow the axis from the site edge.")
    reading = {"style": "The enclosure supports the intended use.", "organization": "Centered access.",
               "evidence": "A path at the middle.", "critique": "The edge is ambiguous."}

    def mass(rect):
        return {"title": "Test", "levels": [{"base": "t_paving", "elements": [
            {"op": "block", "id": "box", "rect": rect},
        ]}]}

    responses = [
        program,
        study,
        intent["grammar"],
        shortlist,
        mass([1, 2, 8, 9]),
        {"title": "Test", "case_for": "The axis keeps the approach direct.", "levels": [
            {"base": "t_paving", "elements": [
                {"op": "guide", "id": "axis", "rect": [4, 0, 4, 6]},
                {"op": "polygon", "id": "box", "wall": "t_wall", "floor": "t_floor", "relative_to": "axis",
                 "vertices": [[-2, 2], [2, 2], [2, 6], [-2, 6]]},
            ]},
        ]},
        mass([2, 2, 11, 6]),
        {"readings": [{"option": option, "organization": "Centered.", "strength": "Access.", "tradeoff": "Depth."}
                      for option in "ABC"], "selected": "B", "reason": "Clearest entrance."},
        {"assessment": "The approach works.", "siting": intent["brief"]["siting"], "reconsider": updated, "edits": [
            {"id": "path", "value": {"op": "paint", "id": "path", "asset": "t_floor",
             "relative_to": "axis", "cells": [[0, 0, 0, 1]]}},
            {"id": "gap", "value": {"op": "opening", "id": "gap", "asset": "t_locked",
                                    "cells": [[{"of": "path", "edge": "center_x"}, {"of": "box", "edge": "north"}]]}},
        ]},
        reading,
        {"decision": "revise", "assessment": "Improve clarity.", "response_to_review": "Mark the edge.", "edits": [
            {"id": "mark", "value": {"op": "paint", "id": "mark", "asset": "t_floor", "cells": [[5, 1]]}},
        ]},
        {"decision": "accept", "assessment": "Now accessible.",
         "character": {"elements": ["box"], "observed": "Compact walls set back from the edge.",
                       "different_style": "Open the work space to the street."},
         "influence": {"elements": ["box", "path"], "observed": "Direct route.",
                       "without_decision": "Reposition the enclosure and reroute the approach."}},
        {"floors": [{"z": 0, "paint": [{"asset": "f_desk", "cells": [[3, 4]]}]}]},
    ]

    programs, sketches, detailing = [], [], []

    def create(**request):
        prompt, content = decision_prompt(request)
        assert request["input"][0]["role"] == "developer" and "instructions" not in request
        instructions = request["input"][0]["content"]
        assert [line for line in instructions.splitlines() if line.startswith("## ")] == [
            "## Objective", "## Design judgment", "## Constraints", "## Available capabilities", "## Submission",
        ]
        assert "previous_response_id" not in request and "conversation" not in request
        if draft.stage != development.DETAIL:
            assert "first-lookup" not in str(request) and "second-lookup" not in str(request)
        if draft.stage == development.COMPARE:
            assert len([c for c in content if c["type"] == "input_image"]) == 3
            assert all(f"Sketch {letter}" in str(content) for letter in "ABC")
            assert prompt["can_replace"] and "architectural_decision" not in prompt
            assert "The axis keeps the approach direct." not in str(request["input"])
            assert prompt["proposals"]["B"]["intent"] == intent["ideas"][3]["decision"]
            assert prompt["proposals"]["B"]["spatial"]["provisional"]
            assert prompt["proposals"]["B"]["spatial"]["region_count"] == 2
            assert list(prompt["proposals"]) == list("ABC")
            for key, proposal in prompt["proposals"].items():
                assert proposal["spatial_program"] == spatial_program(key).model_dump(mode="json", exclude_defaults=True)
        elif draft.workspace:
            assert content[-1]["type"] == "input_image"
            assert sum(c["type"] == "input_image" for c in content) == 1
            assert "tile samples" not in str(content)
            if draft.stage == development.INDEPENDENT:
                assert [t["name"] for t in request["tools"]] == ["submit_design"]
                assert "discovered_assets" not in prompt and "palette" not in prompt
                assert "secret" not in str(request["input"]) and "withhold_until_drawing" not in str(request["input"])
                assert "grids" not in prompt["drawing_feedback"] and prompt["drawn_stairs"] == []
                assert prompt["brief"] == draft.brief
                assert not draft.workspace.independent
            feedback = prompt["drawing_feedback"]
            assert bool(feedback["isolated_from_site_edge"]) == (draft.workspace.revision == 1)
            assert "unresolved_links" not in feedback and feedback["spatial"]["regions"]
            if draft.workspace.revision == 1:
                assert feedback["spatial"]["provisional"]
            elif draft.stage == development.DRESS:
                assert "resolved" not in feedback and "grids" in feedback
            else:
                assert feedback["resolved"]["path"] == {"bounds": [4, 0, 4, 1], "z": 0}
            if draft.stage == development.DIRECTION:
                assert "since_last_revision" in feedback
                assert "redraw_architecture" not in {t["name"] for t in request["tools"]}
                if draft.workspace.revision == 2:
                    assert prompt["independent_review"] == reading
                else:
                    assert "independent_review" not in prompt
                    assert prompt["addressed_findings"] == [reading["critique"]]
                prior = [] if draft.workspace.revision == 2 else ["Mark the edge."]
                assert prompt.get("prior_responses", []) == prior
        assert prompt.get("property_program") == (
            None if draft.stage in {development.PROPERTY, development.GRAMMAR} else program
        )
        assert prompt.get("style_study") == (study if draft.stage == development.GRAMMAR else None)
        assert prompt["site_scale"]["cells_per_omt"] == [24, 24]
        if draft.stage in {development.PROPERTY, development.CONTRAST, development.GRAMMAR}:
            assert not {"architectural_grammar", "architectural_decision", "world"} & prompt.keys()
            assert prompt["use"]["id"] == "test_site"
        else:
            assert prompt["architectural_grammar"] == intent["grammar"]
        if draft.stage in development.BRIEFING:
            assert [tool["name"] for tool in request["tools"]] == ["submit_design"]
            assert ("palette" in prompt) == (draft.stage == development.OPTIONS)
            assert "withhold_until_drawing" not in str(prompt)
            fields = set(request["tools"][0]["parameters"]["properties"])
            if draft.stage in {development.PROPERTY, development.SPATIAL}:
                assert prompt["space_needs"]["test_service"]["purpose"] == "Test a work surface."
            if draft.stage == development.PROPERTY:
                assert fields == set(program)
                assert prompt["space_needs"]["test_service"]["required"]
                assert prompt["space_needs"]["test_service"]["requirements"]["surface"]["working_access"] == 1
            elif draft.stage == development.CONTRAST:
                assert fields == {"target", "contrasts", "identity"}
            elif draft.stage == development.GRAMMAR:
                assert fields == {"principles", "freedoms"}
            elif draft.stage == development.DECISIONS:
                assert fields == {"ideas", "shortlist", "differences"}
                assert "world" not in prompt and "architectural_decision" not in prompt
            elif draft.stage == development.SPATIAL:
                assert fields == {"areas", "relationships"}
                slot = len(programs)
                assert prompt["option"] == "ABC"[slot]
                assert set(prompt["space_needs"]) == {"test_service", "test_support"}
                assert ("owned_ground_tiles" in prompt) == bool(slot)
                assert prompt["architectural_decision"] == intent["ideas"][shortlist["shortlist"][slot] - 1]
                assert "Station A" not in str(request["input"]) and "sketch-" not in str(request["input"])
                programs.append((request["tools"], request["input"][:-1]))
                assert programs[-1] == programs[0]
                return stream(spatial_program(prompt["option"]).model_dump(mode="json"))
            elif draft.stage == development.OPTIONS:
                assert prompt["spatial_program"] == spatial_program(prompt["option"]).model_dump(
                    mode="json", exclude_defaults=True)
                assert fields == {"title", "case_for", "groups", "levels"}
                assert request["parallel_tool_calls"]
                assert not any(m.get("type") in {"reasoning", "function_call"} for m in request["input"])
                schema = request["tools"][0]["parameters"]["$defs"]
                assert set(schema["SketchDetail"]["properties"]) == {
                    "op", "id", "layout", "at", "entrance", "mirror", "repeat",
                }
                assert "ReservedArrangement" not in schema and "ReservedFixture" not in schema
                assert request["prompt_cache_options"]["mode"] == "explicit"
                prefix = request["input"][:-1]
                assert prefix[-1]["content"][-1]["prompt_cache_breakpoint"] == {"mode": "explicit"}
                assert "architectural_decision" not in json.loads(prefix[-1]["content"][0]["text"])
                sketches.append((request["tools"], prefix))
                assert sketches[-1] == sketches[0]
                assert not {"proposals", "rejected_proposal", "case_for"} & prompt.keys()
                slot = len(draft.exploration.sketches)
                assert prompt["option"] == "ABC"[slot]
                assert prompt["architectural_decision"] == intent["ideas"][shortlist["shortlist"][slot] - 1]
                assert sum(idea["decision"] in str(request["input"]) for idea in intent["ideas"]) == 1
                assert "f_desk" not in prompt["palette"] and "architecture" not in prompt
                return stream(responses.pop(0), reasoning=f"sketch-{slot}")
            elif draft.stage == development.COMPARE:
                assert fields == {"readings", "selected", "replace", "reason"}
        elif draft.stage == development.DETAIL:
            assert "architectural_brief" not in prompt
            assert "lot" in prompt["world"]["locations"]
            assert prompt["case_for"] == "The axis keeps the approach direct."
            assert prompt["selection_reason"] == "Clearest entrance."
            assert prompt["spatial_program"] == spatial_program("B").model_dump(mode="json", exclude_defaults=True)
            assert prompt["selected_sketch"]["option"] == "B" and "proposals" not in prompt
            assert prompt["architectural_decision"] == intent["ideas"][3]
            winner = draft.exploration.sketches[1]
            assert prompt["architecture"] == winner.model_dump(mode="json", exclude_defaults=True)
        else:
            assert prompt["architectural_brief"] == draft.direction.model_dump(mode="json", exclude_none=True)
            assert draft.direction.design.organization == updated["decision"]
            assert prompt["architectural_decision"] == updated
            assert not {"direction", "world", "site_intent"} & prompt.keys()
        assert "Arrangement 0" not in str(prompt) and "Title 0" not in str(prompt)
        tools = callable_tools(request)
        if draft.stage in development.DRAWING_STAGES and prompt["remaining_lookups"]:
            assert {"inspect_drawing", "find_arrangements", "view_component", "compare_tiles"} <= tools
            inspector = next(t for t in request["tools"] if t["name"] == "inspect_drawing")
            assert "preview" in inspector["parameters"]["properties"] and "$defs" not in inspector["parameters"]
        assert not tools.intersection({"study_sites", "view_reference", "find_locations", "study_placement",
                                       "discover_settings", "furniture_examples"})
        assert "physical_assets" not in prompt and "difficulty" not in prompt
        assert ("space_needs" in prompt) == (draft.stage in {development.PROPERTY, development.DETAIL, development.DRESS})
        if draft.stage in {development.DETAIL, development.DIRECTION}:
            submit = next(t for t in request["tools"] if t["name"] == "submit_design")
            assert "reconsider" in submit["parameters"]["properties"]
            assert "t_floor" in prompt["palette"] and "t_locked" not in prompt["palette"]
        if draft.stage == development.DETAIL:
            stable = request["input"][:3]  # Developer, shared property data, drawing and render.
            assert stable[-1]["content"][-1]["type"] == "input_image"
            assert "prompt_cache_breakpoint" in stable[-1]["content"][-1]
            detailing.append((request["tools"], stable))
            assert detailing[-1] == detailing[0]
            if not prompt["tool_results"]:
                return stream({"layer": "terrain", "terms": ["t_locked"]}, "browse_tiles", reasoning="first-lookup")
            if "t_locked" in prompt["tool_results"][-1]["result"]:
                return stream({"layer": "furniture", "terms": ["writing"]}, "browse_tiles",
                              reasoning="second-lookup", turn=2)
            assert [m["encrypted_content"] for m in request["input"] if m.get("type") == "reasoning"] == [
                "first-lookup", "second-lookup",
            ]
            assert tools == {"submit_design"} and request["parallel_tool_calls"]
            assert len(prompt["tool_results"]) == 1 and "f_desk" in prompt["tool_results"][0]["result"]
            assert prompt["discovered_assets"] == {"terrain": ["t_locked"]}
        if draft.stage == development.DIRECTION:
            assert "t_locked" in prompt["discovered_assets"]["terrain"]
            assert not prompt["tool_results"]
        if draft.stage == development.DRESS:
            assert {"fixture_options", "browse_tiles"} <= tools
            assert set(prompt["fixture_palette"]) == {"f_desk", "f_chair"}
            assert all(term in prompt["fixture_palette"]["f_desk"] for term in ("oak", "writing", "service station", "×1.1"))
            assert "f_desk" not in prompt.get("discovered_assets", {}).get("furniture", [])
            assert "architecture" not in prompt and "palette" not in prompt
            submit = next(t for t in request["tools"] if t["name"] == "submit_design")
            assert set(submit["parameters"]["properties"]) == {"floors"}
            assert prompt["architectural_character"]["elements"] == ["box"]
            assert prompt["architectural_character"]["different_style"] == "Open the work space to the street."
            assert prompt["design_effect"]["elements"] == ["box", "path"]
            assert prompt["design_effect"]["without_decision"] == "Reposition the enclosure and reroute the approach."
            blocked = {"floors": [{"z": 0, "paint": [{"asset": "f_desk", "cells": [[4, 2]]}]}]}
            if "validation_error" not in prompt:
                return stream(blocked)
            assert "t_locked" in prompt["validation_error"]
            assert json.loads(request["input"][-2]["arguments"]) == blocked
            assert "rejected_proposal" not in prompt  # The rejected call already carries the drawing.
            assert draft.drawing is None
        return stream(responses.pop(0))

    run_decision = runner_for(create)
    for expected in (workspace.PropertyProgram, workspace.StyleStudy, workspace.ArchitecturalGrammar, workspace.Shortlist,
                     workspace.SpatialProgram, workspace.RoughSketch, workspace.SpatialProgram, workspace.RoughSketch,
                     workspace.SpatialProgram, workspace.RoughSketch, workspace.SketchComparison,
                     workspace.Detail, workspace.IndependentReview, workspace.Review, workspace.Review,
                     development.FurnishDrawing):
        assert development.submission_model(draft) is expected
        sketch, context = development.context(repo, draft)
        if expected is workspace.RoughSketch:
            context["_history"] = decision.DecisionHistory(development.DecisionState(stage=draft.stage))
        context["_render_reference"] = lambda *args: pytest.fail("No tile or component preview was requested")
        if "_sketch_renders" in context:
            asyncio.run(generation.render_alternatives(repo, context, budget))
        if draft.workspace:
            asyncio.run(generation.render_drawing(repo, context, budget))
        if expected is workspace.IndependentReview:
            context["private_notes"] = context["_floor_images"][0].source = "secret"
        budget.stage = draft.stage
        proposal = asyncio.run(designer.decide(run_decision, repo, draft.stage, expected, context, sketch, budget))
        if expected is workspace.Detail:
            selected = draft.exploration.sketches[1]
            assert draft.workspace.plan == selected and draft.sketch_revision == draft.workspace.revision == 1
            paused = draft.model_copy(deep=True)
            paused.stage = "architectural_sketch"
            paused.sketch_revision = None
            paused.workspace.revision = 2
            engine = Generation(repo)
            engine.store(paused)
            monkeypatch.setattr(engine, "launch", lambda saved: saved)
            resumed = engine.resume(paused.id, Resume(version=paused.version))
            assert resumed.stage == development.DETAIL and resumed.sketch_revision == 2
            assert resumed.workspace == paused.workspace
            with pytest.raises(SpatialError, match="element edits"):
                development.apply(repo, draft, selected)
            retained = draft.model_copy(deep=True)
            development.apply(repo, retained, proposal.model_copy(update={"reconsider": None}))
            assert retained.stage == development.INDEPENDENT and retained.reconsidered is None
            invalid = proposal.model_copy(deep=True)
            invalid.siting.parcels[0].location = "invalid"
            with pytest.raises(SpatialError, match="invalid"):
                development.apply(repo, draft, invalid)
            assert draft.stage == development.DETAIL and draft.direction is None
            assert draft.reconsidered is None and draft.workspace.plan == selected
            assert draft.architectural_choice.index == 3
            assert draft.grammar.model_dump() == intent["grammar"]
        if expected is workspace.Review and proposal.decision == "revise":
            focused = draft.model_copy(deep=True)
            question = "Does the modified approach leave clearance?"
            later = focused.architectural_decision.model_copy(update={
                "title": "Marked arrival", "decision": "Use a wider threshold to mark the entrance.",
            })
            with pytest.raises(ValueError, match="drawing edits"):
                workspace.Review(decision="accept", assessment="Changed.", reconsider=later)
            revision = proposal.model_copy(update={"review_request": question, "reconsider": later})
            development.apply(repo, focused, revision)
            focused = Draft.model_validate_json(focused.model_dump_json())
            assert focused.stage == development.INDEPENDENT
            review = development.context(repo, focused)[1]
            assert review["review_focus"] == question
            assert review["architectural_decision"] == later.model_dump()
            assert review["architectural_brief"]["design"]["organization"] == later.decision
            assert focused.exploration.sketches[1] == selected
            development.apply(repo, focused, workspace.IndependentReview(**{**reading, "critique": None}))
            assert focused.stage == development.DIRECTION
            development.apply(repo, focused, workspace.Review(decision="revise", assessment="Move the mark.",
                              edits=[{"id": "mark"}], review_request="Ask again."))
            assert focused.stage == development.DIRECTION
        if expected is workspace.Review and proposal.decision == "accept":
            missing_character = proposal.model_copy(update={"character": None})
            concise = draft.model_copy(deep=True)
            development.apply(repo, concise, workspace.Review(decision="accept", assessment="Ready."))
            assert concise.stage == development.DRESS
            old = draft.model_dump(mode="json", exclude={
                "architectural_choice", "grammar", "direction", "reconsidered", "sketch_revision",
            })
            old["premises"] = {"ideas": [{"title": x["title"], "premise": x["decision"]} for x in intent["ideas"]],
                               "index": 3}
            old["workspace"].pop("resolved")
            old["workspace"].pop("independent")
            legacy = Draft.model_validate_json(json.dumps(old))
            assert legacy.architectural_choice.chosen.premise == "Arrangement 3"
            development.apply(repo, legacy, missing_character.model_copy(update={"influence": None}))
            assert development.submission_model(legacy) is development.FurnishSite
            for field in ("character", "influence"):
                invalid = proposal.model_copy(deep=True)
                getattr(invalid, field).elements = ["invented"]
                with pytest.raises(SpatialError, match="invented"):
                    development.apply(repo, draft, invalid)
            assert draft.workspace.character is None and draft.workspace.assessment is None
        if expected is development.FurnishDrawing:
            assert "spatial_program" not in context  # The architect reconsidered the decision.
            invalid = proposal.model_copy(deep=True)
            invalid.floors[0].paint[0].cells = [(4, 2)]
            with pytest.raises(SpatialError, match="t_locked"):
                development.apply(repo, draft, invalid)
        development.apply(repo, draft, proposal)
        draft = Draft.model_validate_json(draft.model_dump_json())
    usage = budget.stage_usage[development.DRESS]
    assert usage.calls == 2 and usage.rejections == 1
    assert usage.peak_input_tokens == 500 and usage.cached_input_tokens == 100
    assert sum(usage.estimated_input_by_component.values()) == usage.input_tokens
    assert {"schema.submit_design", "context.drawing_feedback", "images", "instructions"} <= set(
        usage.estimated_input_by_component)
    assert draft.architectural_choice.index == 3 and draft.exploration.comparison.selected == "B"
    assert draft.exploration.sketches[1] == selected
    assert draft.workspace.plan.levels[0].elements[:2] == selected.levels[0].elements
    assert draft.workspace.revision == 3 and draft.reconsidered.decision == updated["decision"]
    assert draft.workspace.assessment == "Now accessible."
    assert draft.workspace.character.elements == ["box"]
    _, registration = development.context(repo, draft)
    assert registration["spatial"]["since_furnishing"]["regions"]
    cell = registration["_inspect_drawing"](Inspection(at=(3, 4, 0)))["cell"]
    assert cell["furniture"] == "f_desk" and not cell["clear"]
    assert draft.property_program.model_dump() == program
    assert any("Receiving · Leave tools for repair." in event.details for event in draft.timeline)
    assert any(event.text == intent["grammar"]["principles"] for event in draft.timeline)
    assert any(event.text == "The approach works." and event.context == "Architectural brief" for event in draft.timeline)
    assert any(event.text == draft.workspace.character.observed for event in draft.timeline)
    assert any(draft.workspace.character.different_style in event.details for event in draft.timeline)
    assert any(draft.workspace.influence.without_decision in event.details for event in draft.timeline)
    assert any(event.text == shortlist["differences"] and len(event.details) == 5 for event in draft.timeline)
    assert any(event.context.startswith("Selected sketch B") and len(event.details) == 6 for event in draft.timeline
               if event.context)
    changed = draft.model_copy(deep=True)
    Generation(repo).prepare_revision(changed, "Use a different period.")
    assert changed.stage == development.RESOLVE
    assert changed.property_program is changed.style_study is changed.exploration is None
    assert changed.grammar is changed.architectural_choice is changed.direction is None
    assert changed.reconsidered is changed.sketch_revision is changed.workspace is None
    assert development.submission_model(draft) is direct_drawing.Registration
    assert not direct_drawing.layers(repo, draft.workspace.drawing.floors[0])[1]
    assert (3, 4) in direct_drawing.layers(repo, draft.drawing.floors[0])[1]
    labels = direct_drawing.Registration(
        access=[{"id": "path", "mode": "pedestrian", "span": [3, 5], "space": "front"}],
        floors=[{"spaces": [
            {"name": "front", "rect": [3, 0, 6, 2], "approach": [4, 1], "activities": ["test_support"]},
            {"name": "inside", "approach": [4, 3], "activities": ["test_service"]},
        ]}],
    )
    unbounded = labels.model_copy(deep=True)
    unbounded.floors[0].spaces.pop(0)
    unbounded.floors[0].spaces[0].approach = (4, 1)
    with pytest.raises(SpatialError, match="site edge"):
        development.apply(repo, draft, unbounded)
    site = development.apply(repo, draft, labels)
    assert site.plan.floors[0].spaces[1].rect == (3, 3, 6, 6)
    assert site.plan.siting == draft.direction.siting
    assert site.thresholds == {(4, 2, 0)} and site.sketch.cells[3, 4, 0].furniture == "f_desk"
    assert draft.stage == development.POPULATE


@pytest.fixture
def furnished_registration(designed_site):
    from server import direct_drawing, drawing_workspace as workspace
    from server.spatial_observations import Inspection

    repo, geometry, draft, _ = study_inputs(designed_site)
    repo.design.require("location_activity", "test_service")["definition"]["stocking"] = {"surface": ["test_stock"]}
    draft.stage = development.ARCHITECTURE
    draft.workspace = workspace.draw(repo, workspace.Plan(title="Shop", levels=[{
        "base": "t_paving", "elements": [
            {"op": "shell", "id": "shop", "rect": [2, 5, 8, 10]},
            {"op": "opening", "id": "entry", "asset": "t_locked", "cells": [[4, 5]]},
            {"op": "zone", "id": "work", "at": [3, 7]},
            {"op": "zone", "id": "sales", "at": [6, 8]},
        ],
    }]))
    draft.drawing = draft.workspace.furnish(repo, [workspace.Additions(z=0, paint=[
        {"asset": "f_desk", "cells": [[3, 7]]},
    ])])
    _, context = development.context(repo, draft)
    region = context["_inspect_drawing"](Inspection(at="work"))["id"]
    labels = direct_drawing.Registration(access=geometry["access"], floors=[{"spaces": [
        {"name": "front", "rect": [3, 0, 7, 5], "approach": [3, 3], "activities": ["test_support"]},
        {"name": "inside", "region": region, "activities": ["test_service"]},
    ]}])
    return repo, draft, labels, context


def test_furnished_region_registration(furnished_registration):
    from server.spatial_observations import Inspection, registered_links

    repo, draft, labels, context = furnished_registration
    inspect = context["_inspect_drawing"]
    room = inspect(Inspection(at="work"))
    region = room["id"]
    assert room["registerable"] and inspect(Inspection(at="sales"))["id"] == region
    assert context["spatial"]["regions"][0]["registerable"]
    assert not inspect(Inspection(offset=1))["regions"][0].get("registerable")
    submitted = labels.model_dump(mode="json", by_alias=True, exclude_unset=True)
    manual = development.RegistrationPatch(edits=[{"collection": "spaces", "index": 1, "value": {
        "name": "inside", "approach": [3, 6], "activities": ["test_service"],
    }}]).apply(submitted)
    expected = development.apply(repo, draft.model_copy(deep=True), manual)
    site = development.apply(repo, draft.model_copy(deep=True), labels)
    assert site.plan.floors[0].spaces == expected.plan.floors[0].spaces
    assert site.plan.arrangements == expected.plan.arrangements and site.plan.arrangements[0].space == "inside"
    assert registered_links(site) == registered_links(expected)
    assert site.plan.stocking == expected.plan.stocking
    assert site.plan.population.stock == expected.plan.population.stock
    assert [row.at for row in site.plan.stocking.automatic] == [(3, 7)]

    for invalid, reason in (("R999", "unknown"), (inspect(Inspection(at=(0, 0, 0)))["id"], "not a registerable")):
        bad = labels.model_copy(deep=True)
        bad.floors[0].spaces[1].region = invalid
        with pytest.raises(SpatialError, match=reason):
            development.apply(repo, draft, bad)
    duplicate = labels.model_copy(deep=True)
    duplicate.floors[0].spaces.append(duplicate.floors[0].spaces[1])
    with pytest.raises(SpatialError, match="duplicate region"):
        development.apply(repo, draft, duplicate)

    missing = labels.model_copy(deep=True)
    missing.floors[0].spaces.pop()
    with pytest.raises(SpatialError, match=region):
        development.apply(repo, draft, missing)


def test_region_registration_beyond_first_survey_page(furnished_registration):
    from server import direct_drawing
    from server.spatial_observations import Inspection

    repo, draft, labels, _ = furnished_registration
    # A grid of one-cell rooms pushes the final room past the summary limit.
    walls = [[10, y, 20, y] for y in range(10, 21, 2)] + [[x, 10, x, 20] for x in range(10, 21, 2)]
    draft.drawing.floors[0].paint.extend([
        direct_drawing.Paint(asset="t_floor", cells=[[10, 10, 20, 20]]),
        direct_drawing.Paint(asset="t_wall", cells=walls),
    ])
    _, context = development.context(repo, draft)
    page = context["_inspect_drawing"](Inspection(offset=20))
    room = next(row for row in page["regions"] if row["registerable"])
    assert room["id"] not in {row["id"] for row in context["spatial"]["regions"]}
    labels.floors[0].spaces.append(direct_drawing.RegionLabel(
        region=room["id"], name="Store", activities=["sorting", "packing"], supports=["delivery"],
    ))
    plan = direct_drawing.plan(repo, draft.drawing, labels, survey=context["_survey"])
    store = plan.floors[0].spaces[-1]
    assert store.approach == room["xyxy"][:2]
    assert store.activities == ["sorting", "packing"] and store.supports == ["delivery"]
    repair = design_context.repair_prompt(type(labels), {
        **context, "rejected_proposal": labels.model_dump(mode="json"),
        "issue": {"code": "access", "position": [*store.approach, 0]},
    })
    assert repair["records"]["spaces:2"]["region"] == room["id"]
    assert room["id"] in {row["id"] for row in repair["spatial"]["regions"]}


def test_drawn_equipment_registration_and_correction(furnished_registration):
    from server import drawing_workspace as workspace
    from server.spatial_observations import Survey

    repo, draft, labels, context = furnished_registration
    repo.design.add({}, {"type": "vehicle", "id": "station", "//design": {"roles": ["surface"]}})
    repo.vehicle_footprints["station"] = {(0, 0), (-1, 0)}
    spec = {"prototype": "station", "at": [6, 8], "rotation": 90}
    options = design_evidence.Choices(repo, context["contract"]).equipment_options(["test_service"])
    assert [(v["kind"], v["id"], v["prototype_offsets"]) for v in options] == [
        ("vehicle", "station", [(-1, 0), (0, 0)]),
    ]
    with pytest.raises(SpatialError, match="clear floor"):
        draft.workspace.furnish(repo, [workspace.Additions(z=0, equipment=[spec],
                                                          paint=[{"asset": "f_desk", "cells": [[6, 7]]}])])
    draft.drawing = draft.workspace.furnish(repo, [workspace.Additions(z=0, equipment=[spec])])
    draft = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    survey = Survey.registration(repo, draft.workspace, draft.drawing)
    assert set(survey.equipment) == {(6, 8, 0), (6, 7, 0)}
    assert not survey.walk.intersection(survey.equipment)
    cells = workspace.floor_preview(repo, draft.drawing.floors[0])["docs"][0]["cells"]
    assert all(cells[y][6]["visual"]["direction"] == 90 and not cells[y][6]["furniture"] for y in (7, 8))
    duplicate = development.RegistrationPatch(edits=[{
        "collection": "equipment", "value": {**spec, "space": "inside"},
    }]).apply(labels.model_dump())
    with pytest.raises(SpatialError, match="resubmit"):
        development.apply(repo, draft.model_copy(deep=True), duplicate)
    patch = development.RegistrationPatch(edits=[{"collection": "equipment_corrections",
                                                  "value": {"index": 0, "value": {**spec, "at": [5, 8]}}}])
    revised = patch.apply(labels.model_dump())
    site = development.apply(repo, draft, revised)
    assert site.equipment_cells == {(5, 8, 0), (5, 7, 0)}
    assert not revised.equipment
    assert site.design_summary["activity_coverage"]["inside"]["test_service"]["roles"] == {"surface": 1}
    (_, raw), = site.compile("temporary_shop").values()
    vehicle, = next(d["object"]["place_vehicles"] for d in json.loads(raw) if d["type"] == "mapgen")
    assert (vehicle["vehicle"], vehicle["x"], vehicle["y"], vehicle["status"]) == ("station", 5, 8, 0)


def test_equipment_access_uses_whole_footprint(designed_site):
    repo, geometry = designed_site
    repo.design.add({}, {"type": "vehicle", "id": "station", "//design": {"roles": ["surface", "machine_tool"]}})
    repo.vehicle_footprints["station"] = {(0, 0), (-1, 0)}
    spec = {"space": "inside", "prototype": "station", "at": [7, 9], "rotation": 90, "status": 0}
    rule = {"any_of": ["surface"], "working_access": 2}

    def coverage(**changes):
        site = Construction(repo, Plan(**geometry, equipment=[{**spec, **changes}]))
        return site.physical_coverage("inside", "test_service", rule)

    assert coverage() == {(7, 9, 0)}
    assert not coverage(chance=90)
    assert not coverage(status=1)
    assert not coverage(status=-1)
    geometry["arrangements"] = [{"name": "block", "space": "inside", "anchors": [[6, 8]],
                                 "parts": [{"asset": "f_chair", "rect": [0, 0, 0, 1]}]}]
    assert not coverage()
    # One working tile beside the far end still suffices for the advisory check.
    def warnings(**changes):
        site = Construction(repo, Plan(**geometry, equipment=[{**spec, **changes}]))
        return design_evidence.fixture_access(site)[0]

    assert not warnings()
    geometry["arrangements"].append({"name": "last seat", "space": "inside", "anchors": [[7, 7]],
                                     "parts": [{"asset": "f_chair", "at": [0, 0]}]})
    assert [finding["fixture"] for finding in warnings()] == ["station"]
    assert not warnings(chance=90)


def test_region_registration_respects_installations(furnished_registration, monkeypatch):
    repo, draft, labels, _ = furnished_registration
    repo.vehicle_footprints["cart"] = {(0, 0)}
    layout = SimpleNamespace(kind="furnishings", id="work",
                             placement=SimpleNamespace(host=("clear", "walkable_floor"), alternatives=lambda: [()]))
    repo.arrangements.layouts["work"] = layout
    projection = {(0, 0): (None, "f_desk"), (1, 0): (None, None)}
    monkeypatch.setattr(repo.reuse, "verified", lambda _: ((2, 1), {0: [(projection, {"loot"})]}))
    proposal = development.RegistrationPatch(edits=[
        {"collection": "equipment", "value": {"space": "inside", "prototype": "cart", "at": [3, 6], "rotation": 0}},
        {"collection": "nested", "value": {"space": "inside", "layout": "work", "at": [5, 6]}},
    ]).apply(labels.model_dump())
    site = development.apply(repo, draft, proposal)
    assert site.approaches["inside"] == (6, 6, 0)
    assert (3, 6, 0) in site.equipment_cells
    assert site.sketch.cells[5, 6, 0].furniture == "f_desk"


def test_region_registration_keeps_stairs_connected_for_door_diagnostics(furnished_registration):
    from server import direct_drawing
    from server.spatial_observations import Survey

    repo, draft, labels, _ = furnished_registration
    for name, flag in (("up", "GOES_UP"), ("down", "GOES_DOWN")):
        repo.tile_catalog[name] = {**repo.tile_catalog["t_floor"], "flags": [flag]}
    draft.drawing.floors.append(draft.drawing.floors[0].model_copy(update={"z": 1, "paint": []}))
    survey = Survey.registration(repo, draft.workspace, draft.drawing)
    labels.floors.append(direct_drawing.Labels(z=1, spaces=[
        {"name": "upper", "rect": [3, 6, 8, 10], "approach": [4, 8]},
    ]))
    labels.stairs.append(direct_drawing.Stair(lower=(5, 9, 0), upper=(5, 9, 1), up="up", down="down"))
    labels.corrections.append(direct_drawing.Correction(value={"asset": "f_desk", "cells": [[4, 7, 7, 7]]}))
    plan = direct_drawing.plan(repo, draft.drawing, labels, survey=survey)
    with pytest.raises(SpatialError) as failure:
        Construction(repo, plan)
    assert failure.value.issue["code"] == "access"
    assert failure.value.issue["blockers"][0]["asset"] == "f_desk"
    labels.floors[0].spaces[1].region = survey.owner[4, 8, 1]
    with pytest.raises(SpatialError, match="wrong floor"):
        direct_drawing.plan(repo, draft.drawing, labels, survey=survey)


def test_region_registration_corrections_and_repair(furnished_registration):
    from server import direct_drawing
    from server.spatial_observations import Survey

    repo, draft, labels, context = furnished_registration
    region = labels.floors[0].spaces[1].region
    submitted = labels.model_dump(mode="json", by_alias=True, exclude_unset=True)

    def correct(asset, cells, index=None):
        return development.RegistrationPatch(edits=[{"collection": "corrections", "value": {
            "index": index, "value": {"asset": asset, "cells": cells},
        }}]).apply(submitted)

    # Add an earlier component. The same ID in a fresh survey now denotes a different room.
    extra = correct("t_wall", [[12, 1, 16, 1], [12, 3, 16, 3], [12, 2], [16, 2]])
    changed = direct_drawing.corrected(draft.drawing, extra.corrections)
    assert Survey(repo, draft.workspace, drawing=changed).owner[3, 7, 0] != region
    assert development.apply(repo, draft.model_copy(deep=True), extra).space_at[3, 7, 0] == "inside"
    with pytest.raises(SpatialError, match="spaces:1.*inside.*manual"):
        development.apply(repo, draft, correct("t_wall", [[5, 6, 5, 9]]))

    # Losing a door jamb also merges the room with the exterior. Identify
    # the stale record before suggesting a local doorway repair.
    wall = draft.drawing.floors[0].paint[0]
    with pytest.raises(SpatialError, match="spaces:1.*inside.*manual"):
        development.apply(repo, draft, correct("t_wall", [[2, 5], [4, 5, 8, 5], *wall.cells[1:]], 0))

    stroke = len(draft.drawing.floors[0].paint) - 1
    # The only connected approach is the door face, even with clear floor beyond the desks.
    tight = correct("f_desk", [[3, 6], [5, 6], [3, 7, 7, 7]], stroke)
    plan = direct_drawing.plan(repo, draft.drawing, tight, survey=context["_survey"])
    assert plan.floors[0].spaces[1].approach == (4, 6)
    with pytest.raises(SpatialError, match="inside.*no clear approach.*f_desk"):
        development.apply(repo, draft, correct("f_desk", [[3, 6, 7, 9]], stroke))

    blocked = correct("f_desk", [[4, 6]], stroke)
    with pytest.raises(SpatialError, match="obstructed") as failure:
        development.apply(repo, draft, blocked)
    draft.decision = development.DecisionState(stage=draft.stage, issue=failure.value.issue,
                                               rejected=blocked.model_dump(mode="json", exclude_unset=True))
    resumed = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    _, context = development.context(repo, resumed)
    local = design_context.repair_prompt(type(labels), context)
    assert local["records"]["spaces:1"]["region"] == region
    unnamed = {**context, "issue": {"code": "region", "position": [3, 7, 0]}}
    assert design_context.repair_prompt(type(labels), unnamed)["records"]["spaces:1"]["region"] == region
    assert design_context.repair_prompt(type(labels), {**unnamed, "_survey": None}) is None
    # The cropped exterior cannot establish a complete explicit mask.
    outside = {**context, "issue": {"code": "region", "position": [7, 3, 0]}}
    assert design_context.repair_prompt(type(labels), outside) is None
    assert region in {row["id"] for row in local["spatial"]["regions"]}
    assert local["paint_repairs"][0]["correction_index"] == 0
    assert local["records"]["corrections:0"]["index"] == stroke
    # Keep the original paint visible even when the correction moved it into the crop.
    distant = deepcopy(context["drawing"])
    distant["floors"][0]["paint"][stroke]["cells"] = [[22, 22]]
    moved = design_context.repair_prompt(type(labels), {**context, "drawing": distant})
    assert moved["records"][f"paint:{stroke}"]["cells"] == [[22, 22]]
    repaired = development.RegistrationPatch(edits=[{"collection": "corrections", "index": 0, "value": {
        "index": stroke, "value": {"asset": "f_desk", "cells": [[3, 6]]},
    }}]).apply(resumed.decision.rejected)
    resumed.decision = None
    fixed = development.apply(repo, resumed, repaired)
    assert fixed.approaches["inside"] == (5, 6, 0)
    assert fixed.sketch.cells[3, 6, 0].furniture == "f_desk"
    assert resumed.stage == development.POPULATE


@pytest.mark.parametrize("door", ["t_locked", "t_door_open"])
def test_direct_drawing_replays_through_construction_and_stocking(designed_site, door):
    repo, geometry, draft, _ = study_inputs(designed_site)
    draft.stage = development.DIRECTION
    brief = draft.direction.model_dump(exclude={"composition"})
    draft.direction = None
    brief["drawing"] = {"title": "Shop", "floors": [{"z": 0, "tiles": [[0, 0]], "base": "t_floor", "paint": [
        {"asset": "t_paving", "cells": [[3, 0, 6, 4]]},
        {"asset": "t_wall", "cells": [[2, 5, 8, 5]]},
        {"asset": door, "cells": [[4, 5], [5, 5]]},
        {"asset": "f_desk", "cells": [[5, 6, 6, 6]]},
    ]}]}
    # A pre-workspace draft with rejected paint must remain repairable.
    draft.decision = development.DecisionState(stage=draft.stage, rejected=brief)
    assert development.submission_model(draft) == development.DrawSite
    context = development.context(repo, draft)[1]
    assert "t_floor" in context["palette"]
    assert "browse_tiles" in designer.construction_tools(repo, draft.stage, context, set())
    model = development.submission_model(draft)
    decision.DesignSchema(model.model_json_schema(), strict=False).walk()
    development.apply(repo, draft, model.model_validate(brief))
    draft.decision = None
    resumed = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    assert resumed.stage == development.ARCHITECTURE and not resumed.functional_program
    assert not resumed.studio and not resumed.construction_plan
    assert development.context(repo, resumed)[1]["drawing"]["title"] == "Shop"
    labels = development.submission_model(resumed).model_validate({
        "access": geometry["access"], "floors": [{"spaces": geometry["spaces"]}], "routes": geometry["routes"],
    })
    # Both door leaves need clear faces. Repair one stroke without repainting the building.
    with pytest.raises(SpatialError, match="obstructed") as blocked:
        development.apply(repo, resumed, labels)
    resumed.decision = development.DecisionState(
        stage=resumed.stage, issue=blocked.value.issue, rejected=labels.model_dump(by_alias=True, exclude_unset=True),
    )
    _, context = development.context(repo, resumed)
    context["drawing"]["floors"][0]["paint"].append({"asset": "t_paving", "cells": [[22, 22]]})
    local = design_context.repair_prompt(type(labels), context)
    assert "drawing" not in local and "rejected_proposal" not in local
    assert "paint:4" not in local["records"] and local["records"]["paint:3"]["asset"] == "f_desk"
    assert local["paint_repairs"][0]["paint_index"] == 3
    assert design_context.repair_prompt(type(labels), {**context, "recovery": "Broaden the repair"}) is None
    resumed.decision = None
    patch = development.RegistrationPatch(edits=[{"collection": "corrections", "value": {
        "index": 3, "value": {"asset": "f_desk", "cells": [[5, 8, 6, 8]]},
    }}])
    corrected = patch.apply(labels.model_dump(by_alias=True, exclude_unset=True))
    site = development.apply(repo, resumed, corrected)
    assert resumed.drawing == draft.drawing
    assert resumed.stage == development.POPULATE and not resumed.pending_areas
    assert not {development.PROGRAM, development.CRITIQUE, development.FURNISH} & set(resumed.summary()["completed"])
    assert site.thresholds == {(4, 5, 0), (5, 5, 0)}
    assert all(site.sketch.cells[p].terrain == door for p in site.thresholds)
    assert len(site.boundaries) == 7
    assert site.sketch.cells[6, 4, 0].terrain == "t_paving"
    assert site.sketch.cells[6, 6, 0].furniture is None
    assert {p for p, tile in site.sketch.cells.items() if tile.furniture} == {(5, 8, 0), (6, 8, 0)}
    fixture, = resumed.construction_plan.arrangements
    assert fixture.space == "inside"
    development.apply(repo, resumed, development.ConstructionPopulation.model_validate({"stock": [
        {"furnishing": fixture.name, "asset": "f_desk", "item_group": "test_stock", "primary_reward": True},
    ]}))
    assert resumed.stage == "compile"
    assert development.construct(repo, resumed, final=True).compile("test_direct")
    resumed.stage = development.REVIEW
    assert development.submission_model(resumed) == development.SiteVerdict


def test_independent_sketch_selection_survives_resume(designed_site):
    repo, geometry, draft, program = study_inputs(designed_site)
    draft.stage = development.DIRECTION
    proposal = development.ComposedBrief(**draft.direction.model_dump(exclude={"composition"}), composition={
        "paint": [{"mark": "#", "meaning": "wall", "cells": [[21, 0, 24, 0]]},
                  {"mark": "+", "meaning": "entry", "cells": [[22, 0]]}],
    })
    with pytest.raises(SpatialError, match="outside owned land"):
        development.apply(repo, draft, proposal)
    proposal.composition.paint[0].cells = [[21, 0, 23, 0]]
    development.apply(repo, draft, proposal)
    draft = Draft.model_validate_json(draft.model_dump_json())
    _, context = development.context(repo, draft)
    assert development.submission_model(draft) is development.Composition
    assert not {"sketches", "site_sketch", "direction", "world"}.intersection(context)
    alternate = proposal.composition.model_copy(deep=True)
    alternate.paint[1].cells = [[21, 0]]
    development.apply(repo, draft, alternate)
    draft = Draft.model_validate_json(draft.model_dump_json())
    sketches = development.context(repo, draft)[1]["sketches"]
    assert sketches[0]["panels"][0]["rows"][0].endswith("#+#")
    development.apply(repo, draft, development.submission_model(draft)(
        selected=2, comparison="Side entry", history_and_identity="Old shop",
        approach_and_reveal="Entry", risk_reward_and_retreat="Exit"))
    _, context = development.context(repo, draft)
    sketch = context["site_sketch"]
    assert sketch == sketches[1] and context["alternate_sketch"] == sketches[0]
    assert "composition" not in context["direction"]
    development.apply(repo, draft, program)
    assert development.context(repo, draft)[1]["site_sketch"] == sketch
    development.apply(repo, draft, development.FirstLayout(**geometry))
    assert "site_sketch" not in development.context(repo, draft)[1]


@pytest.mark.parametrize("decision", ["refine", "reconsider"])
def test_architectural_studies_survive_checkpoint_and_commit_only_the_selection(designed_site, decision):
    repo, geometry, draft, program = study_inputs(designed_site)
    development.apply(repo, draft, program)
    first = development.FirstLayout(**geometry)
    extension = development.StudyPatch(
        edits=[{"collection": "spaces", "value": {"name": "porch", "rect": [18, 18, 22, 22], "approach": [19, 19]}}],
        redraw=[development.Drawing(space="porch", rows=["C"], legend={"C": "f_chair"})],
        shifts={"obsolete": None},
    ).apply(dict(first.model_dump(by_alias=True), shifts={"obsolete": [0, 1]}))
    trial, site = development.build_study(repo, draft, extension)
    assert site.sketch.cells[18, 18, 0].furniture == "f_chair"
    assert trial.stage == development.POPULATE and not trial.pending_areas and not draft.pending_areas
    assert development.FURNISH not in trial.summary()["completed"]
    repo.vehicle_footprints["cart"] = {(0, 0)}
    layout = development.StudyPatch(edits=[{"collection": "equipment", "value": {
        "space": "porch", "prototype": "cart", "at": [20, 20], "rotation": 0, "status": 1, "fuel": 0,
        "locked": False}}]).apply(extension.model_dump(by_alias=True))
    fitted, equipped = development.build_study(repo, draft, layout)
    assert fitted.stage == development.POPULATE and (20, 20, 0) in equipped.equipment_cells
    _, incomplete = development.build_study(repo, draft, development.FirstLayout(
        **geometry, redraw=[development.Drawing(space="inside", rows=["C"], legend={"C": "f_chair"})]))
    assert development.unfinished_areas(incomplete, program) == [["inside"]]
    replacement = development.StudyPatch(
        redraw=[development.Drawing(space="inside", rows=[".", "D"], legend={"D": "f_desk"})],
    ).apply(dict(first.model_dump(by_alias=True), shifts={"desk": [1, 0]}))
    _, site = development.build_study(repo, draft, replacement)
    assert site.sketch.cells[3, 7, 0].furniture == "f_desk"
    development.apply(repo, draft, first)
    engine = Generation(repo)
    engine.store(draft)
    draft = engine.load(draft.id)
    assert draft.stage == development.ARCHITECTURE and draft.construction_plan is None
    assert draft.studio.layouts == [first]
    with pytest.raises(SpatialError, match="unchanged"):
        development.apply(repo, draft.model_copy(deep=True), first)

    def alter(right):
        space = dict(geometry["spaces"][1], rect=[3, 6, right, 10])
        return development.StudyPatch(edits=[{"collection": "spaces", "index": 1, "value": space}],
                                      shifts={"desk": [1, 0]}).apply(first.model_dump(by_alias=True))

    development.apply(repo, draft, alter(10))
    assert draft.stage == development.CRITIQUE
    _, context = development.context(repo, draft)
    prompt = construction_prompt(draft.stage, context)
    assert len(prompt["studies"]) == 2 and "designer argument" not in json.dumps(prompt)
    assert all(images[0].png.startswith(PNG_HEADER) for _, _, _, images in context["_render_studies"])
    note = dict(comparison="Room", weakest_relationship="Door", selected=1)
    development.apply(repo, draft, development.ArchitecturalReview(**note, decision=decision, instruction="Resize"))
    assert draft.studio.chosen == 1 and draft.construction_plan is None
    assert draft.studio.reviewed == [[1, 0]]
    engine.store(draft)
    draft = engine.load(draft.id)
    _, context = development.context(repo, draft)
    assert context["study_task"] == decision and ("selected_geometry" in context) == (decision == "refine")
    development.apply(repo, draft, alter(9))
    assert development.submission_model(draft) is development.Selection
    development.apply(repo, draft, development.Selection(**note, decision="accept"))
    assert draft.stage == development.POPULATE and draft.construction_plan.spaces[1].rect == (3, 6, 9, 10)
    assert draft.construction_plan.arrangements[0].anchors == [(4, 7)]
    assert draft.studio.layouts[0].spaces[1].rect == (3, 6, 8, 10)


@pytest.mark.parametrize("stage,tool,payload", [
    (development.ARCHITECTURE, "patch_shell", {"edits": [{"collection": "fixtures",
                                                         "value": {"terrain": "t_paving", "at": [5, 8]}}]}),
    (development.FURNISH, "patch_design", {}),
    (development.POPULATE, "patch_design", {}),
])
def test_optional_patch_context_and_scope(designed_site, stage, tool, payload):
    repo, plan = designed_site
    plan["access"] = [{"id": "path", "mode": "pedestrian", "span": [3, 5], "space": "front"}]
    plan["arrangements"] = [fixture_arrangement("bench", "inside", [6, 8], {"asset": "f_desk", "at": [0, 0]})]
    plan["population"] = {"stock": [
        {"furnishing": "bench", "asset": "f_desk", "item_group": "test_stock", "primary_reward": True},
    ]}
    site = Construction(repo, Plan.model_validate(plan))
    draft = Draft(id="test", provider_consent=True, construction_workflow=True, construction_plan=site.plan,
                  location_function=site.plan.location_function, difficulty=site.plan.difficulty,
                  validated_data="current", validated_output="verified", native_capture_revision=0)
    verdict = development.SiteVerdict(
        massing_and_approach="ok", largest_voids_and_working_scale="ok",
        building_completeness="ok", brief_and_observable_evidence="ok",
        findings=[dict(stage=stage, severity="significant", issue="Fit", correction="Improve bench",
                       player_test="Work at bench", region={"z": 0, "rect": [3, 6, 8, 10]})])
    development.apply_verdict(draft, site, verdict)
    assert draft.stage == stage
    sketch, context = development.context(repo, draft)

    def create(**request):
        available = {entry["name"] for entry in request["tools"]}
        assert tool in available and "submit_design" not in available
        prompt, _ = decision_prompt(request)
        assert set(prompt["records"]) == {"spaces:1", "arrangements:0", "stock:0"}
        assert "current_plan" not in prompt and "isolated" not in str(prompt)
        return stream(payload, tool)

    run_decision = runner_for(create)
    proposal = asyncio.run(designer.decide(run_decision, repo, stage, development.submission_model(draft), context,
                                           sketch, Budget(Limits(), lambda _: None, construction=True)))
    if isinstance(proposal, development.Edit):
        proposal = development.edit_submission(repo, draft, proposal)
    if stage == development.ARCHITECTURE:
        outside = proposal.model_copy(deep=True)
        outside.fixtures[0].at = (13, 12)
        with pytest.raises(SpatialError, match="outside the editable region"):
            development.apply(repo, draft.model_copy(deep=True), outside)
    development.apply(repo, draft, proposal)
    assert draft.construction_plan.population == site.plan.population
    assert draft.stage == ("compile" if stage == development.ARCHITECTURE else development.PRESENT)


def test_independent_study_equipment_and_verified_trial(designed_site):
    repo, geometry, draft, program = study_inputs(designed_site)
    program.intentions = [settings.Intent(name="Extra", space="isolated", expression="A second use")]
    program.study.strategies = ["shared counter", "separate service"]
    program.study.patterns = []
    program.study.drawings = [development.StationPlan(space="inside", legend={"D": "f_desk"}, stations=[
        development.Station(name="desk", rows=["DD"]),
    ])]
    development.apply(repo, draft, program)
    _, first = development.context(repo, draft)
    assert first["strategy"] == "shared counter" and "trial_fit" not in first
    combined = development.FirstLayout(**geometry, assign={"isolated": "inside"}, install={"inside": [[0, 1, 90]]})
    combined.spaces.pop()
    assert development.organize(program, combined).intentions[0].space == "inside"
    assert program.intentions[0].space == "isolated"
    development.apply(repo, draft, combined)
    _, second = development.context(repo, draft)
    assert second["strategy"] == "separate service" and "preceding_spaces" not in second
    assert "_floor_images" not in second and "shared counter" not in json.dumps(
        construction_prompt(draft.stage, second), default=str)
    development.apply(repo, draft, development.FirstLayout(**geometry, install={"inside": [[1, 2]]}))
    draft.decision = development.DecisionState(stage=development.CRITIQUE)
    _, context = development.context(repo, draft)
    trial = development.Trial(study=2, name="narrow", change=development.StudyPatch(
        reshape=[{"operation": "resize", "space": "inside", "edge": "east", "by": -2}]))
    result = context["_test_study"](trial)
    assert result["impact"]["spaces"] == ["inside"]
    # This proposal shrinks the space mask without moving any physical wall or furniture.
    assert result["impact"]["changed_cells"] == 0
    assert draft.studio.layouts[0].spaces[1].rect == (3, 6, 8, 10)
    draft.decision.lookups = [{"tool": "test_study", "arguments": trial.model_dump(mode="json"), "result": result}]
    engine = Generation(repo)
    engine.store(draft)
    draft = engine.load(draft.id)
    note = dict(comparison="Compare", weakest_relationship="Depth", selected=2)
    assessment = dict(strength="Shared", questionable_space="Wide", missed_opportunity="Trim")
    development.apply(repo, draft, development.Comparison(**note, appraisal=[assessment, assessment],
                      decision="refine", instruction="Remove two columns", tested_change="narrow"))
    assert draft.stage == development.CRITIQUE and draft.construction_plan is None
    draft.decision = None
    assert development.context(repo, draft)[1]["verify"] == ["Depth", "Remove two columns"]
    development.apply(repo, draft, development.Verification(
        comparison="Changed", weakest_relationship="Depth", selected=1,
        decision="limited", outcome="outstanding", instruction="Review desk", evidence="One column left",
        unfinished={"inside": "Add desk seating"}))
    assert draft.construction_plan.spaces[1].rect == (3, 6, 6, 10)
    site = development.construct(repo, draft)
    assert all(site.sketch.cells[3, y, 0].furniture == "f_desk" for y in (7, 8))
    assert draft.pending_areas == [["inside"]] and draft.stage == development.FURNISH
    assert development.context(repo, draft)[1]["unfinished"] == {"inside": "Add desk seating"}
    assert "outstanding_architecture" not in development.context(repo, draft)[1]
    scene = draft.model_copy(update={"stage": development.SCENE})
    assert "outstanding_architecture" not in development.context(repo, scene)[1]
    engine.store(draft)
    draft = engine.load(draft.id)
    _, unselected = development.build_study(repo, draft, draft.studio.layouts[1])
    assert unselected.sketch.cells[4, 8, 0].furniture == "f_desk"
    draft.stage = development.ARCHITECTURE
    assert development.submission_model(draft) is development.ShellAdjustment
    edit = development.ShellPatch(edits=[{"collection": "spaces", "value": geometry["spaces"][2]}])
    revised = edit.apply(draft.construction_plan.model_dump(by_alias=True))
    assert "population" not in revised.model_fields_set
    development.apply(repo, draft, revised)
    assert draft.stage == development.FURNISH and len(draft.construction_plan.spaces) == 3
    draft.stage = development.REVIEW
    draft.functional_program.study = None
    assert development.submission_model(draft) is development.FollowupVerdict


def test_shape_changes_trace_masks_and_move_shared_thresholds(construction):
    _, plan = construction
    plan["spaces"][0]["rect"] = [3, 0, 8, 5]
    patch = development.StudyPatch(reshape=[
        {"space": "front", "operation": "partition", "neighbor": "inside", "edge": "south", "by": -1},
        {"space": "isolated", "operation": "cut", "rect": [14, 12, 16, 14]},
    ])
    changed = patch.apply(plan)
    assert changed.spaces[0].rect == (3, 0, 8, 4) and changed.spaces[1].rect == (3, 5, 8, 10)
    assert changed.openings[0].start == (4, 4)
    assert len(polygon(changed.spaces[2].outline())) == 12
    assert plan["openings"][0]["from"] == [4, 5]
    with pytest.raises(ValueError, match="holes"):
        development.StudyPatch(reshape=[{"space": "isolated", "operation": "cut",
                                        "rect": [13, 13, 14, 14]}]).apply(plan)


def test_reference_choices_apply_to_discovery_and_saved_evidence(designed_site):
    repo, geometry = designed_site
    both = ReferencePolicy(plans=True, furnished_examples=True)
    assert both.restrict("Use furnished examples. No garage.").full_plans
    examples = both.restrict("Don’t use existing floor plans.")
    assert examples.allows("furniture_examples") and not examples.allows("study_sites")
    plans = both.restrict("Avoid using any furnished room examples.")
    assert plans.allows("study_sites") and not plans.allows("furniture_examples")
    assert not plans.allows("room_example") and not examples.allows("room_example")
    assert not ReferencePolicy(plans=False).restrict("Use a reference.").full_plans
    draft = Draft(id="test", provider_consent=True, stage=development.FURNISH, location_function="test_site",
                  reference_policy=both,
                  difficulty="test_difficulty", construction_workflow=True, construction_plan=Plan(**geometry),
                  direction=site_direction(), pending_areas=[["inside"]], references=["other"], study_sources=["source"],
                  decision=development.DecisionState(stage=development.FURNISH, room_example={"rows": ["A"]},
                                                     companion_example={"rows": ["B"]}, lookups=[
                      {"tool": "discover_settings", "result": {"authored": "private"}},
                      {"tool": "room_example", "result": {"rows": ["A"]}},
                      {"tool": "inspect_asset", "result": {"id": "f_desk"}},
                  ]))
    _, context = development.context(repo, draft)
    context["_room_example"] = lambda: pytest.fail("No automatic example request")
    tools = designer.construction_tools(repo, draft.stage, context, set())
    assert {"room_example", "discover_settings", "fixture_options"} <= tools.keys()
    assert "example" not in context and "room_references" not in context
    assert "borrow" in decision.construction_schema("submit_design", development.ComposeArea.model_json_schema(), tools)["properties"]
    assert "$defs" not in decision.construction_schema("preview_area", development.AreaPreview.model_json_schema(), tools)
    draft.decision.furnishing_trials = {
        "local": development.ComposeArea(retain=["inside"]),
        "borrowed": development.ComposeArea(borrow=[
            {"space": "inside", "name": "desk", "crop": [0, 0, 1, 1], "at": [0, 0]},
        ]),
    }
    draft.decision.lookups.append({"tool": "check_area", "arguments": {"save_as": "borrowed"}, "result": {}})
    draft.revision = "Work without furnished examples or reference plans."
    resumed = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    enforce_reference_policy(resumed)
    assert resumed.reference_policy == ReferencePolicy(plans=False, furnished_examples=False)
    assert not resumed.references and not resumed.study_sources
    assert resumed.decision.room_example is resumed.decision.companion_example is None
    assert set(resumed.decision.furnishing_trials) == {"local"}
    assert [row["tool"] for row in resumed.decision.lookups] == ["inspect_asset"]
    _, context = development.context(repo, resumed)
    context["_room_example"] = lambda: pytest.fail("Reference request disabled")
    tools = designer.construction_tools(repo, resumed.stage, context, {"other"})
    assert not {"room_example", "study_rooms", "study_groups", "discover_settings",
                "furniture_examples", "describe_reference", "compare_props"} & tools.keys()
    assert {"find_arrangements", "station_options", "fixture_options", "browse_tiles", "check_area"} <= tools.keys()
    schema = decision.construction_schema("submit_design", development.ComposeArea.model_json_schema(), tools)
    assert "borrow" not in schema["properties"] and "nested" in schema["properties"]
    assert "layout" in schema["$defs"]["Station"]["properties"]
    assert "f_desk" in str(tools["fixture_options"][2](designer.ActivityQuery(ids=["test_service"])))


def test_borrowing_and_stock_follow_the_checkpoint(designed_site):
    repo, geometry = designed_site
    draft = Draft(id="test", provider_consent=True, stage=development.FURNISH, location_function="test_site",
                  reference_policy=ReferencePolicy(plans=True, furnished_examples=True),
                  difficulty="test_difficulty", construction_workflow=True, construction_plan=Plan(**geometry),
                  direction=site_direction(), pending_areas=[["inside"], ["front"]],
                  decision=development.DecisionState(stage=development.FURNISH, room_example={
                      "rows": ["..AB", "...."], "legend": {"A": "f_chair", "B": "f_test_bench"},
                  }))
    restored = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    proposal = development.ComposeArea(
        borrow=[{"space": "inside", "name": "writing", "crop": [2, 0, 4, 1], "turn": 90,
                 "mirror": True, "at": [1, 1], "replace": {"B": "f_desk"}}],
        details=[{"space": "inside", "at": [1, 1], "kind": "item_group", "id": "test_stock"}],
    )
    site = development.apply(repo, restored, proposal)
    forbidden = draft.model_copy(update={"brief": "No furnished examples."})
    with pytest.raises(SpatialError, match="No generated example"):
        development.compose_area(repo, forbidden, proposal)
    assert not draft.construction_plan.arrangements
    assert site.sketch.cells[4, 7, 0].furniture == "f_desk"
    assert site.sketch.cells[4, 8, 0].furniture == "f_chair"
    assert development.submission_model(restored) == development.ComposeArea
    assert restored.construction_plan.population.stock[0].at == (4, 7)
    retry = draft.model_copy(deep=True)
    retry.decision.empty_workspace = True
    retry.construction_plan.arrangements = site.plan.arrangements
    kept = development.compose_area(repo, retry, development.ComposeArea(retain=["inside"]))
    assert kept.arrangements == site.plan.arrangements
    replacement = development.compose_area(repo, retry, proposal)
    assert replacement.arrangements == site.plan.arrangements
    assert not retry.construction_plan.population.stock
    restored.decision = None
    development.apply(repo, restored, development.ComposeArea(retain=["front"]))
    assert development.submission_model(restored) == development.PopulationEdit
    edit = development.PopulationEdit(base="accepted")
    assert development.edit_submission(repo, restored, edit).stock == site.plan.population.stock
    proposal.borrow[0].crop = (0, 0, 9, 9)
    with pytest.raises(SpatialError, match="Crop inside"):
        development.compose_area(repo, draft, proposal)


@pytest.mark.parametrize("swap,winner,choice", [(0, "A", "keep_original"), (1, "A", "adopt_candidate"),
                                               (1, "tie", "keep_original")])
def test_room_comparison_keeps_labels_private(monkeypatch, swap, winner, choice):
    async def decide(client, repo, stage, model, context, sketch, budget):
        first, second = context["_floor_images"]
        assert first.source == "Map A" and second.source == "Map B"
        assert first.png == bytes([swap])
        assert context["A"] == [swap] and context["B"] == [1 - swap]
        assert "experiment" not in context
        return model(winner=winner, comparison="Observed", findings=[], massing_and_approach="Built",
                     largest_voids_and_working_scale="Fits",
                     building_completeness="Services", brief_and_observable_evidence="Work")

    monkeypatch.setattr(designer, "decide", decide)
    monkeypatch.setattr(designer.os, "urandom", lambda n: bytes([swap]))
    images = [[FloorImage(0, (0, 0, 1, 1), name, bytes([i]))] for i, name in enumerate(("old", "new"))]
    result = asyncio.run(designer.compare_rooms(None, None, {
        "_compare_rooms": images, "_before_contents": [0], "sampled_contents_by_space": [1],
        "brief": "Test", "experiment": "Can the player work here?",
    }, None, None))
    assert result.choice == choice


def test_native_equipment_pivot_projection_and_occupancy(construction):
    repo, geometry = construction
    repo.vehicle_footprints["cart"] = {(0, 0), (-1, 0)}
    spec = {"space": "inside", "prototype": "cart", "at": [6, 8], "rotation": 90,
            "status": 1, "fuel": 0, "locked": False}
    site = Construction(repo, Plan(**geometry, equipment=[spec]))
    assert site.equipment_cells == {(6, 8, 0), (6, 7, 0)}
    assert not site.walkable((6, 7, 0))
    (_, raw), = site.compile("temporary_shop").values()
    vehicle, = next(d["object"]["place_vehicles"] for d in json.loads(raw) if d["type"] == "mapgen")
    assert vehicle == {"x": 6, "y": 8, "rotation": 90, "vehicle": "cart", "chance": 100,
                       "merge_wrecks": False, "status": 1, "fuel": 0, "locked": False}
    with pytest.raises(SpatialError, match="clear floor"):
        Construction(repo, Plan(**geometry, equipment=[spec, {**spec, "at": [6, 9]}]))
    with pytest.raises(SpatialError, match="clear floor"):
        Construction(repo, Plan(**geometry, equipment=[{**spec, "at": [6, 6]}]))


def test_nested_projection_preserves_native_roll_and_host_surface(construction, monkeypatch):
    repo, geometry = construction
    contract = SimpleNamespace(host=("clear", "walkable_floor"), alternatives=lambda: [()])
    layout = SimpleNamespace(kind="furnishings", placement=contract, id="work")
    repo.arrangements.layouts["work"] = layout
    projection = {(0, 0): (None, "f_desk"), (1, 0): (None, None)}
    monkeypatch.setattr(repo.reuse, "verified", lambda _: ((2, 1), {0: [(projection, {"loot"})]}))
    site = Construction(repo, Plan(**geometry, nested=[{"layout": "work", "space": "front", "at": [4, 1]}]))
    (_, raw), = site.compile("test_host").values()
    obj = next(d["object"] for d in json.loads(raw) if d["type"] == "mapgen")
    assert obj["place_nested"] == [{"x": 4, "y": 1, "chunks": ["work"], "rotation": 0}]
    symbol = obj["rows"][1][4]
    assert obj["terrain"][symbol] == "t_paving" and symbol not in obj["furniture"]
    assert site.sketch.cells[4, 1, 0].furniture == "f_desk"


def test_incompatible_draft_does_not_hide_current_checkpoints(tmp_path):
    engine = Generation(fixture_repo(tmp_path))
    current = Draft(id="1" * 32, brief="Draft", provider_consent=True)
    engine.store(current)
    old = engine.path("2" * 32)
    old.write_text('{"schema_version":0}')
    assert [draft["id"] for draft in engine.list()] == [current.id]
    assert old.read_text() == '{"schema_version":0}'


def test_stock_suggestions_cover_independent_roles_and_preserve_existing_rolls(activity_contract):
    from server.stocking import stock_plan

    repo, data = activity_contract
    data["population"]["stock"] = data["population"]["stock"][:1]
    source = Plan.model_validate(data)
    stocked, report = stock_plan(repo, source)
    assert not report["conflicts"]
    assert len(source.population.stock) == 1
    assert stocked.plan.population.terrain_stock == source.population.terrain_stock
    assert len(stocked.plan.stocking.automatic) == 2
    assert all(s.repeat == 1 and s.chance == 100 for s in stocked.plan.stocking.automatic)
    Construction(repo, stocked.plan, final=True)
    assert stock_plan(repo, stocked.plan)[0].plan == stocked.plan


def test_stock_preview_and_exclusion_survive_resume_and_replacement(designed_site):
    from server.generation import StockAction
    from server.stocking import stock_plan

    repo, data, draft, _ = study_inputs(designed_site)
    activity = repo.design.require("location_activity", "test_service")["definition"]
    activity["stocking"] = {"surface": ["test_stock"]}
    data["arrangements"] = [{"name": "bench", "space": "inside", "anchors": [[5, 8], [6, 8]],
                             "parts": [{"asset": "f_test_bench", "at": [0, 0]}]}]
    draft.construction_plan = Plan.model_validate(data)
    draft.stage = development.POPULATE
    engine = Generation(repo)
    engine.store(draft)
    request = StockAction(version=draft.version, room="inside")
    preview = engine.stock(draft.id, request)
    assert [row["group"] for row in preview["targets"]] == ["test_stock", "test_stock"]
    assert preview["reward_option"]["item_group"] == "test_stock"
    assert not engine.load(draft.id).construction_plan.population.stock
    engine.stock(draft.id, StockAction(version=draft.version, apply=True,
                                       overrides=[{"at": [5, 8, 0], "group": None}]))
    with pytest.raises(ConflictError):
        engine.stock(draft.id, request)
    reopened = Generation(repo).load(draft.id)
    assert development.submission_model(reopened) is development.PopulationEdit
    plan = reopened.construction_plan
    assert plan.stocking.empty == [(5, 8, 0)]
    plan.arrangements[0].anchors.append((7, 8))
    updated, report = stock_plan(repo, plan, overrides={(6, 8, 0): "test_stock"})
    assert [s.at for s in updated.plan.population.stock] == [(6, 8), (7, 8)]
    assert [s.at for s in updated.plan.stocking.automatic] == [(7, 8)]
    assert stock_plan(repo, updated.plan)[0].plan == updated.plan


@pytest.mark.parametrize("preferences", [[], ["test_stock", "test_stock"], ["unavailable"], ["restricted_stock"],
                                         ["incompatible_stock"]])
def test_activity_checks_stock_preferences(designed_site, preferences):
    repo, _ = designed_site
    activity = repo.design.require("location_activity", "test_service")["definition"]
    activity["stocking"] = {"surface": preferences}
    with pytest.raises(ValueError, match="stocking"):
        repo.design.activity("test_service")


def test_stock_search_reserves_the_only_reward_without_granting_it(designed_site):
    from server.stocking import stock_plan

    repo, plan = designed_site
    service = repo.design.require("location_activity", "test_service")["definition"]
    repo.design.add({}, {"type": "location_role", "id": "equipment_stock", "purpose": "Equipment"})
    service["required_stock_roles"] = [{"scope": "space", "any_of": ["equipment_stock"]}]
    service["stocking"] = {"surface": ["test_stock"]}
    repo.design.metadata("item_group", "test_stock").pop("reward_tier")
    repo.design.metadata("item_group", "incompatible_stock")["storage_roles"] = ["surface"]
    plan["arrangements"] = [{"name": "bench", "space": "inside", "anchors": [[5, 8]],
                             "parts": [{"asset": "f_test_bench", "at": [0, 0]}]}]
    site, report = stock_plan(repo, Plan.model_validate(plan))
    assert not report["conflicts"]
    stock, = site.plan.population.stock
    assert stock.item_group == report["reward_option"]["item_group"] == "incompatible_stock"
    assert not stock.primary_reward
    assert len(site.design_summary["missing"]) == 1


def test_required_restricted_stock_is_discoverable_without_automatic_placement(designed_site):
    from server.stocking import stock_plan

    repo, plan = designed_site
    repo.design.add({}, {"type": "location_role", "id": "sealed_goods", "purpose": "Confidential supplies."})
    service = repo.design.require("location_activity", "test_service")["definition"]
    service["required_stock_roles"] = [{"scope": "location", "any_of": ["sealed_goods"]}]
    restricted = repo.design.metadata("item_group", "restricted_stock")
    restricted["roles"] = ["sealed_goods"]
    restricted.pop("reward_tier")
    plan["arrangements"] = [{"name": "bench", "space": "inside", "anchors": [[5, 8]],
                             "parts": [{"asset": "f_test_bench", "at": [0, 0]}]}]
    site, report = stock_plan(repo, Plan.model_validate(plan))
    assert "requires explicit restricted stock" in report["conflicts"][0]
    assert not site.plan.population.stock
    choices = design_evidence.Choices.for_site(site)
    assert choices.stock_fixtures(["test_service"])["test_service"]["sealed_goods"] == ["f_desk"]
    options = choices.stock(site)["inside"]["groups_by_asset"]["f_test_bench"]
    assert options["restricted_groups_by_activity"] == {"test_service": {"sealed_goods": ["restricted_stock"]}}
    assert "restricted_primary_reward" not in options
    restricted["location_functions"] = ["other_site"]
    unauthorized = design_evidence.Choices.for_site(site).stock(site)
    assert "restricted_groups_by_activity" not in unauthorized["inside"]["groups_by_asset"]["f_test_bench"]


def test_primary_reward_sources_apply_to_resolution_suggestions_and_placement(designed_site):
    from server.stocking import stock_plan

    repo, plan = designed_site
    function = repo.design.require("location_function", "test_site")["definition"]
    function["primary_reward_activities"] = ["unrelated"]
    with pytest.raises(ValueError, match="primary reward activities"):
        repo.design.resolve("test_site", "test_difficulty")
    function["primary_reward_activities"] = ["test_support"]
    assert not repo.design.has_primary_reward("test_site", ["test_service"], "industrial", "useful")
    with pytest.raises(ValueError, match="Unsupported difficulty"):
        repo.design.resolve("test_site", "test_difficulty")
    repo.design.add({}, {"type": "TOOL", "id": "test_tool", "//design": {
        "activities": ["test_support"], "reward_tier": "useful",
    }})
    plan["arrangements"] = [{"name": "bench", "space": "inside", "anchors": [[5, 8]],
                             "parts": [{"asset": "f_test_bench", "at": [0, 0]}]}]
    site, report = stock_plan(repo, Plan.model_validate(plan))
    assert report["reward_option"]["item"] == "test_tool"
    choices = design_evidence.Choices.for_site(site)
    assert set(choices.primary_rewards(choices.activities, [])) == {"test_support"}
    plan["population"] = {"stock": [{"furnishing": "bench", "asset": "f_test_bench", "item_group": "test_stock",
                                     "primary_reward": True}]}
    with pytest.raises(SpatialError, match="Primary reward test_stock"):
        Construction(repo, Plan.model_validate(plan))


def test_initial_population_offers_optional_stock_and_retains_explicit_empty(designed_site):
    repo, data, draft, _ = study_inputs(designed_site)
    activity = repo.design.require("location_activity", "test_service")["definition"]
    activity["stocking"] = {"surface": ["test_stock"]}
    data["arrangements"] = [{"name": "bench", "space": "inside", "anchors": [[5, 8], [6, 8]],
                             "parts": [{"asset": "f_test_bench", "at": [0, 0]}]}]
    draft.construction_plan = Plan.model_validate(data)
    draft.stage = development.FURNISH
    development.apply(repo, draft, development.Furnishings(arrangements=draft.construction_plan.arrangements))
    assert draft.stage == development.POPULATE
    assert development.submission_model(draft) is development.PopulationEdit
    first, second = draft.construction_plan.population.stock
    edit = development.PopulationEdit(
        remove_population=["stock:0", "stock:1"], leave_empty=[(*first.at, 0)],
        add_population=development.ConstructionPopulation(stock=[second.model_copy(update={"primary_reward": True})]),
    )
    development.apply(repo, draft, development.edit_submission(repo, draft, edit))
    resumed = Draft.model_validate_json(draft.model_dump_json(by_alias=True))
    assert resumed.construction_plan.stocking.empty == [(*first.at, 0)]
    final = development.construct(repo, resumed, final=True)
    roll, = final.plan.population.stock
    assert roll.primary_reward and roll.at == second.at


def test_room_stock_refresh_stays_local_when_the_last_roll_is_cleared(activity_contract):
    from server.stocking import stock_plan

    repo, data = activity_contract
    service = repo.design.require("location_activity", "test_service")["definition"]
    service["stocking"] = {"surface": ["test_stock"]}
    data["population"]["stock"] = []
    site, report = stock_plan(repo, Plan.model_validate(data), room="inside", overrides={(6, 8, 0): None})
    assert report["conflicts"] and not site.plan.population.stock
    resumed = Plan.model_validate(site.preview()["plan"])
    resumed.arrangements[0].anchors.append((7, 8))
    refreshed, report = stock_plan(repo, resumed, refresh=True)
    assert [s.at for s in refreshed.plan.population.stock] == [(7, 8)]
    assert all(t["space"] == "inside" for t in report["targets"])
    assert "wider location" in report["conflicts"][-1]
    refreshed.plan.stocking.empty.append((7, 8, 0))
    with pytest.raises(SpatialError, match="Remove contents"):
        Construction(repo, refreshed.plan)


def test_stock_display_follows_authored_family_then_rotates(designed_site):
    from server.stocking import stock_plan

    repo, data = designed_site
    repo.design.add({}, {"type": "location_role", "id": "merchandise", "purpose": "Goods"})
    groups = ["test_stock", "incompatible_stock"]
    for group in groups:
        repo.design.metadata("item_group", group).update(roles=["merchandise"], storage_roles=["surface"])
    repo.design.require("location_activity", "test_service")["definition"]["stocking"] = {"surface": groups}
    data["arrangements"] = [{"name": "display", "space": "inside", "anchors": [[3, 8], [4, 8], [5, 8], [7, 8]],
                             "parts": [{"asset": "f_test_bench", "at": [0, 0]}]}]
    site, report = stock_plan(repo, Plan.model_validate(data), overrides={(4, 8, 0): groups[1]})
    assert not report["conflicts"]
    assert [row["group"] for row in report["targets"]] == [groups[1]] * 3 + [groups[0]]
    assert len(site.plan.stocking.automatic) == 3
    assert stock_plan(repo, site.plan)[0].plan == site.plan


def test_stock_search_reassigns_first_choice_to_keep_both_defaults(designed_site):
    from server.design_evidence import Choices
    from server.stocking import Target, allocate

    repo, data = designed_site
    site = Construction(repo, Plan.model_validate(data))
    choices = Choices.for_site(site)
    service = ("test_service",)
    site.stock_requests = [(service[0], "inside", {"any_of": [r]}) for r in ("tools", "parts")]
    choices.groups = {g: {"activities": service, "roles": [r]}
                      for g, r in (("a", "tools"), ("b", "parts"), ("fallback", "parts"))}
    first, second = (5, 8, 0), (6, 8, 0)
    targets = {
        first: Target("inside", "bench", "one", service, ["a", "b"], ["a", "b"], [], False),
        second: Target("inside", "table", "two", service, ["a", "fallback"], ["a"], [], False),
    }
    assert allocate(site, choices, targets, True, {}) == ({first: "b", second: "a"}, [])

@pytest.mark.parametrize("edge", ["north", "east", "south", "west"])
def test_access_property_coordinates_cross_a_seam(edge):
    from server.construction import Access

    horizontal = edge in {"north", "south"}
    site = SimpleNamespace(ground={(1, 1), (2, 1) if horizontal else (1, 2)}, plan=SimpleNamespace(floors=[]))
    local = Access(id="path", edge=edge, mode="pedestrian", space="front", span=(22, 27), omt=(1, 1))
    absolute = local.model_copy(update={"span": (46, 51), "span_space": "property"})
    starts = Construction.access_starts(site, absolute)
    assert len(starts) == 6 and starts == Construction.access_starts(site, local)
    with pytest.raises(SpatialError, match="valid edge span"):
        Construction.access_starts(site, local.model_copy(update={"span": absolute.span}))
