#include "avatar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "computer.h"
#include "condition.h"
#include "creature_tracker.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_test_helpers.h"
#include "dimension_info.h"
#include "faction.h"
#include "game.h"
#include "item.h"
#include "json.h"
#include "kill_tracker.h"
#include "map/map.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#include "map/submap.h"
#include "map_helpers.h"
#include "mapgen/mapgen_functions.h"
#include "mission.h"
#include "monster.h"
#include "npc.h"
#include "npctalk.h"
#include "options_helpers.h"
#include "overmap/overmapbuffer.h"
#include "overmap/overmapbuffer_registry.h"
#include "player_helpers.h"
#include "state_helpers.h"

#include <sstream>

#if defined(__EMSCRIPTEN__)
#    include "cached_options.h"
#    include "computer_session.h"
#    include "input.h"
#    include "options.h"
#    include "output.h"

#    include <SDL3/SDL.h>

namespace {
struct mission_browser_ui {
    restore_on_out_of_scope<bool> restore_test_mode{test_mode};
    restore_on_out_of_scope<int> restore_screen_width{TERMX};
    restore_on_out_of_scope<int> restore_screen_height{TERMY};
    restore_on_out_of_scope<text_grid> restore_screen{game_ui::screen};
    on_out_of_scope restore_timeout{[timeout = inp_mngr.get_timeout()] {
        inp_mngr.set_timeout(timeout);
    }};
    on_out_of_scope close_screen{[] { game_ui::shutdown(); }};

    mission_browser_ui() {
        const auto restore_options = restore_on_out_of_scope(get_options());
        game_ui::initialize();
        TERMX = get_terminal_width();
        TERMY = get_terminal_height();
        test_mode = false;
    }
};

void queue_keys(std::initializer_list<const char*> keys) {
    // Text events end the SDL poll so queued keys reach successive input contexts.
    for (const auto* key : keys) {
        SDL_Event event = {};
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.text = key;
        REQUIRE(SDL_PushEvent(&event));
    }
}
} // namespace

/// Exercise the existing mission journal with real keyboard input and a stage destination.
TEST_CASE("mission_journal_selects_the_active_stage_destination", "[wasm][mission]") {
    const auto ui = mission_browser_ui();

    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    auto* acquisition =
        mission::reserve_new(mission_type_id("MISSION_TEST_STAGED_ACQUISITION"), {});
    auto* visit = mission::reserve_new(mission_type_id("MISSION_TEST_NAMED_INTERACTION"), {});
    REQUIRE(acquisition);
    REQUIRE(visit);
    acquisition->assign(player);
    visit->assign(player);
    const auto destination = tripoint_abs_omt(10, 20, 0);
    visit->register_location("workshop", {destination, player.get_dimension()});
    player.set_active_mission(*acquisition);
    CHECK(visit->get_description().find("Ask the engineer") == std::string::npos);

    queue_keys({"j", "\n"});
    g->list_missions();
    CHECK(player.get_active_mission() == visit);
    CHECK(player.get_active_mission_target() == destination);
}

TEST_CASE("mission_interaction_prompts_require_confirmation", "[wasm][mission]") {
    const auto ui = mission_browser_ui();
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_bub_ms(60, 60, 0));

    SECTION("Terminal signal") {
        auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_TERMINAL_SIGNAL"), {});
        REQUIRE(job);
        auto terminal = computer("Workshop terminal", 0);
        terminal.bind_mission_target(*job, "terminal");
        terminal.add_option("Confirm operation", COMPACT_MISSION_SIGNAL, 0);
        job->assign(player);

        queue_keys({" ", "\n", "N", "\x1b"});
        computer_session(terminal).use();
        CHECK(job->stage_is_active("activate"));

        queue_keys({" ", "\n", "Y"});
        computer_session(terminal).use();
        CHECK(job->is_complete({}));
    }
    SECTION("Cancelled download") {
        auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_TERMINAL_DELIVERY"), {});
        REQUIRE(job);
        auto terminal = computer("Workshop terminal", 0);
        terminal.bind_mission_target(*job, "terminal");
        terminal.add_option("Download records", COMPACT_DOWNLOAD_SOFTWARE, 0);
        job->assign(player);
        const auto& usb = player.i_add(item::spawn(itype_id("usb_drive")));

        queue_keys({" ", "\n", "\x1b", " ", "\x1b"});
        computer_session(terminal).use();
        CHECK(job->stage_is_active("read"));
        CHECK(usb.contents.empty());
    }
    SECTION("Cancelled deposit") {
        auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_DEPOSIT"), {});
        REQUIRE(job);
        auto& here = get_map();
        const auto crate = furn_str_id("f_crate_o");
        const auto site = player.bub_pos() + tripoint_east;
        here.furn_set(site, crate.id());
        job->register_fixture(
            "crate", {map_local_to_abs(here, site), player.get_dimension(), crate});
        job->assign(player);
        REQUIRE(mission::examine_fixture(site));
        REQUIRE(job->stage_is_active("deposit"));
        const auto nails = itype_id("nail");
        player.i_add(item::spawn(nails, calendar::turn, 10));

        queue_keys({"N"});
        REQUIRE(mission::examine_fixture(site));
        CHECK(job->stage_is_active("deposit"));
        CHECK(here.i_at(site).empty());
        CHECK(player.charges_of(nails) == 10);
    }
}
#endif

/// Reject stages and transition rules that can never be reached through authored routes.
TEST_CASE("mission_definitions_reject_unreachable_routes", "[unit][mission]") {
    const auto load = [](const std::string& transitions) {
        auto text = std::istringstream(
            R"({
                "name": "Route validation",
                "difficulty": 0,
                "value": 0,
                "stages": [
                    {
                        "id": "first",
                        "description": "First stage.",
                        "objectives": { "id": "rock", "goal": "MGOAL_FIND_ITEM", "item": "rock" },
                        "transitions": )"
            + transitions + R"(
                    },
                    {
                        "id": "second",
                        "description": "Second stage.",
                        "objectives": { "id": "stick", "goal": "MGOAL_FIND_ITEM", "item": "stick" }
                    }
                ]
            })");
        auto input = JsonIn(text);
        auto definition = mission_type();
        definition.load(input.get_object(), "test");
    };

    CHECK_THROWS_WITH(load(R"([ { "next_stage": "@complete" } ])"),
                      Catch::Contains("Unreachable mission stage: second"));
    CHECK_THROWS_WITH(
        load(
            R"([ { "next_stage": "second" }, { "completed_objective": "rock", "next_stage": "@complete" } ])"),
        Catch::Contains("Transition in first follows an unconditional transition"));
    CHECK_THROWS_WITH(load(R"([ { "completed_objective": "stick", "next_stage": "@complete" } ])"),
                      Catch::Contains("Transition in first cannot check a future objective"));
    CHECK_THROWS_WITH(
        load(
            R"([ { "condition": { "not": "misspelled_condition" }, "next_stage": "@complete" } ])"),
        Catch::Contains("Unrecognized condition: misspelled_condition"));
    CHECK_NOTHROW(load(R"([ { "completed_objective": "rock", "next_stage": "@complete" } ])"));
}

/// Inspect the designated crate and transfer exactly the requested charges, never by dropping
/// nearby.
TEST_CASE("mission_fixture_delivery_requires_explicit_deposit", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_bub_ms(60, 60, 0));
    auto& here = get_map();
    const auto site = player.abs_omt_pos();
    const auto origin = project_to<coords::ms>(site);
    player.setpos(origin + point_rel_ms(11, 11));
    const auto deposit = abs_to_map_local(here, origin + point_rel_ms(12, 11));
    const auto unrelated = abs_to_map_local(here, origin + point_rel_ms(11, 12));
    const auto crate = furn_str_id("f_crate_o");
    const auto nails = itype_id("nail");
    here.furn_set(unrelated, crate.id());
    auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_DEPOSIT"), {});
    REQUIRE(job);
    auto& overmap = get_overmapbuffer(player.get_dimension());
    const auto terrain = overmap.ter(site);
    const auto restore_terrain = on_out_of_scope([&] { overmap.ter_set(site, terrain); });
    overmap.ter_set(site, oter_str_id("field").id());
    REQUIRE(run_mapgen_update_func("test_mission_deposit", site, job, false));
    REQUIRE(here.furn(deposit) == crate.id());
    job->assign(player);

    CHECK_FALSE(job->use_fixture(unrelated, "identify"));
    REQUIRE(job->use_fixture(deposit, "identify"));
    REQUIRE(job->stage_is_active("deposit"));
    here.add_item(deposit, item::spawn(nails, calendar::turn, 10));
    job->process();
    CHECK_FALSE(job->use_fixture(deposit, "leave_supplies"));
    CHECK(job->stage_is_active("deposit"));

    player.i_add(item::spawn(itype_id("rock")));
    REQUIRE(job->use_fixture(deposit, "leave_marker"));
    CHECK(job->objective_is_complete("leave_marker"));
    CHECK(job->stage_is_active("deposit"));

    player.i_add(item::spawn(nails, calendar::turn, 12));
    CHECK_FALSE(job->use_fixture(unrelated, "leave_supplies"));
    REQUIRE(job->use_fixture(deposit, "leave_supplies"));
    CHECK_FALSE(job->use_fixture(deposit, "leave_supplies"));
    CHECK(job->is_complete({}));
    CHECK(player.charges_of(nails) == 2);
    auto stored = 0;
    for (const auto* subject : here.i_at(deposit)) {
        if (subject->typeId() == nails) { stored += subject->charges; }
    }
    CHECK(stored == 20);
}

// Uses the avatar's mission list, NPC offers and an isolated overmap for actual fallback placement.
TEST_CASE("mission_target_placement_preserves_unavailable_offers", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_abs_ms(480, 480, 0));
    const auto dim = dimension_id("test_mission_floors");
    const auto cleanup = on_out_of_scope([&] {
        MAPBUFFER_REGISTRY.unload_dimension(dim);
        unload_overmapbuffer_dimension(dim);
    });
    auto& buffer = get_overmapbuffer(dim);
    pocket_dimension_data pocket;
    pocket.bounds.boundary_overmap_terrain = oter_str_id("pd_border");
    pocket.bounds.min_bound = {0, 0, -1};
    pocket.bounds.max_bound = {OMAPX - 1, OMAPY - 1, 1};
    buffer.set_pocket_info(pocket);
    auto giver = make_shared_fast<npc>();
    giver->setID(dialogue_test_helpers::allocate_character_id(), true);
    giver->set_dimension(dim);
    const auto origin = project_remain<coords::sm>(player.abs_pos());
    giver->spawn_at_precise(origin.quotient, origin.remainder_tripoint);
    auto job = mission_type_id("MISSION_TEST_TARGET_OFFER")->create(giver->getID());
    buffer.insert_npc(giver);
    const auto remove_giver = on_out_of_scope([&] { buffer.remove_npc(giver->getID()); });
    job.set_dimension(dim);
    giver->add_new_mission(&job);
    giver->chatbin.mission_selected = &job;
    const auto surface = giver->abs_omt_pos() + tripoint_rel_omt(4, 4, 0);
    const auto basement = surface + tripoint_rel_omt(0, 0, -1);
    const auto upstairs = surface + tripoint_rel_omt(0, 0, 1);
    buffer.ter_set(basement, oter_str_id("empty_rock").id());
    buffer.ter_set(upstairs, oter_str_id("open_air").id());

    talk_function::assign_mission(*giver);
    REQUIRE_FALSE(job.is_assigned());
    CHECK_FALSE(job.has_failed());
    CHECK_FALSE(job.has_target());
    CHECK_FALSE(job.variable_equals("started", "yes"));
    CHECK(player.get_active_missions().empty());
    CHECK(player.get_failed_missions().empty());
    REQUIRE(giver->chatbin.missions.size() == 1);
    CHECK(giver->chatbin.missions.front() == &job);
    CHECK(giver->chatbin.missions_assigned.empty());

    SECTION("a terrain type objective can start without a suggested marker") {
        auto hint = mission_type_id("MISSION_TEST_OPTIONAL_MARKER")->create(giver->getID());
        hint.set_dimension(dim);
        hint.assign(player);
        CHECK(hint.in_progress());
        CHECK_FALSE(hint.has_target());
    }
    SECTION("one valid surface tile becomes available") {
        buffer.ter_set(surface, oter_str_id("test_seeded_fallback_ground").id());
        SECTION("retry resolves the basement before running start effects") {
            talk_function::assign_mission(*giver);
            REQUIRE(job.in_progress());
            CHECK(job.get_target() == basement);
            const auto* approach = job.find_location("approach");
            REQUIRE(approach != nullptr);
            CHECK(approach->position == surface);
            CHECK(approach->dimension == dim);
            CHECK(buffer.seen(surface));
            CHECK(job.variable_equals("started", "yes"));
            CHECK(giver->chatbin.missions.empty());
            CHECK(giver->chatbin.missions_assigned.size() == 1);
            CHECK(player.get_active_mission() == &job);
        }
        SECTION("an upper floor uses the same surface origin") {
            mission_target_params params;
            params.mission_pointer = &job;
            params.origin_u = false;
            params.overmap_terrain = "test_seeded_reservation_marker";
            params.overmap_special = overmap_special_id("test_mission_floors");
            params.search_range = 8;
            params.z = 1;
            CHECK(mission_util::assign_mission_target(params) == upstairs);
        }
        for (const auto& point : {surface, basement, upstairs}) {
            CHECK(buffer.overmap_special_at(point) == overmap_special_id("test_mission_floors"));
        }
    }
}

// Resolves a real overmap NPC and checks the resident map and avatar inventory before placement.
TEST_CASE(
    "mission_binds_an_existing_contact_and_avoids_duplicate_items", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_bub_ms(60, 60, 0));
    const auto site = player.abs_omt_pos();
    auto& buffer = get_overmapbuffer(player.get_dimension());
    const auto terrain = buffer.ter(site);
    const auto restore_terrain = on_out_of_scope([&] { buffer.ter_set(site, terrain); });
    buffer.ter_set(site, oter_str_id("field").id());
    auto& here = get_map();
    const auto pos = [&](int x, int y) {
        return abs_to_map_local(here, project_to<coords::ms>(site) + point_rel_ms(x, y));
    };
    auto giver = npc();
    giver.setID(dialogue_test_helpers::allocate_character_id(), true);
    auto job = mission_type_id("MISSION_TEST_EXISTING_NPC")->create(giver.getID());
    auto& neighbor = spawn_npc(pos(26, 8), "test_talker");
    const auto destination = pos(10, 10);
    const auto original_position = pos(15, 15);
    const auto rock = itype_id("rock");

    SECTION("an identical contact on a different tile cannot substitute") {
        job.assign(player);
        CHECK_FALSE(job.is_assigned());
        CHECK(here.i_at(destination).empty());
        return;
    }

    auto& contact = spawn_npc(pos(8, 8), "test_talker");
    bool expect_placement = true;
    SECTION("no specimen remains") {}
    SECTION("the specimen is carried") {
        player.i_add(item::spawn(rock));
        expect_placement = false;
    }
    SECTION("the specimen is elsewhere on the destination tile") {
        here.add_item(original_position, item::spawn(rock));
        expect_placement = false;
    }
    job.assign(player);
    REQUIRE(job.in_progress());
    CHECK(job.get_target() == site);
    // Dialogue can restore lost evidence on the original job without resetting progress.
    auto response = std::istringstream(R"({
        "effect": { "mapgen_update": {
            "mission": "MISSION_TEST_EXISTING_NPC", "unless_item_present": "rock",
            "place_item": [ { "item": "rock", "x": 10, "y": 10, "guaranteed": true } ]
        } }
    })");
    auto json = JsonIn(response);
    auto effect = talk_effect_t();
    effect.load_effect(json.get_object());
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &giver;
    if (expect_placement) {
        REQUIRE(here.i_at(destination).size() == 1);
        here.i_clear(destination);
    }
    for (const auto& action : effect.effects) {
        action(conversation);
        action(conversation);
    }
    REQUIRE(job.in_progress());
    CHECK(job.get_target() == site);
    CHECK_FALSE(job.notify_interaction(neighbor, "contact", "introduce"));
    CHECK(job.notify_interaction(contact, "contact", "introduce"));
    CHECK(here.i_at(destination).size() == (expect_placement ? 1 : 0));
}

// Requires the active avatar and resident map used by mission assignment and mapgen updates.
TEST_CASE(
    "required_mission_placement_gates_activation_and_stage_effects",
    "[integration][mission][item_spawn]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_bub_ms(60, 60, 0));
    const override_option loot("ITEM_SPAWNRATE", "2.0");
    const auto site = player.abs_omt_pos();
    auto& overmap = get_overmapbuffer(player.get_dimension());
    const auto terrain = overmap.ter(site);
    const auto restore_terrain = on_out_of_scope([&] { overmap.ter_set(site, terrain); });
    overmap.ter_set(site, oter_str_id("field").id());
    auto& here = get_map();
    const auto pos = [&](int x, int y) {
        return abs_to_map_local(here, project_to<coords::ms>(site) + point_rel_ms(x, y));
    };
    const auto block = [&](const tripoint_bub_ms& p) {
        for (const auto& tile : here.points_in_radius(p, 2)) {
            here.ter_set(tile, ter_id("t_rock"));
        }
    };
    auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_REQUIRED_LOOT"), {});
    REQUIRE(job);
    const auto start = pos(6, 6);
    SECTION("unregistered location") {
        job->assign(player);
        CHECK(job->has_failed());
        CHECK_FALSE(job->variable_equals("started", "yes"));
    }
    SECTION("failed binding releases the target and stops later updates") {
        job->register_location("site", {site, player.get_dimension()});
        block(start);
        job->assign(player);
        CHECK(job->has_failed());
        CHECK_FALSE(job->variable_equals("started", "yes"));
        CHECK(here.i_at(pos(8, 10)).empty());
        CHECK(here.i_at(pos(15, 15)).empty());
        auto replacement = item::spawn("test_mission_signal");
        CHECK(job->bind_item("device", *replacement));
    }
    SECTION("stage failure takes the recovery path once") {
        job->register_location("site", {site, player.get_dimension()});
        block(pos(15, 15));
        job->assign(player);
        REQUIRE(job->variable_equals("started", "yes"));
        CHECK_FALSE(job->variable_equals("ready", "yes"));
        CHECK(here.i_at(pos(18, 18)).empty());
        job->process();
        REQUIRE(job->stage_is_active("recover"));
        job->process();
        CHECK(here.i_at(start).size() == 1);
        CHECK(here.i_at(pos(8, 10)).size() == 1);
    }
    SECTION("overflow preserves one named item across save and load") {
        job->register_location("site", {site, player.get_dimension()});
        here.ter_set(start, ter_id("t_rock"));
        job->assign(player);
        REQUIRE(job->variable_equals("ready", "yes"));
        REQUIRE(here.i_at(start).empty());
        const item* placed = nullptr;
        for (const auto& tile : here.points_in_radius(start, 2)) {
            for (const auto* it : here.i_at(tile)) {
                REQUIRE_FALSE(placed);
                placed = it;
            }
        }
        REQUIRE(placed);
        auto storage = std::stringstream();
        auto output = JsonOut(storage);
        output.start_array();
        job->serialize(output);
        placed->serialize(output);
        output.end_array();
        auto input = JsonIn(storage);
        input.start_array();
        auto restored = mission();
        restored.deserialize(input);
        auto restored_item = item::spawn(input);
        CHECK(input.end_array());
        auto unbound = item::spawn("test_mission_signal");
        REQUIRE(unbound->count_by_charges());
        CHECK_FALSE(unbound->merge_charges(std::move(restored_item), true));
        REQUIRE(restored_item);
        CHECK(restored_item->mission_id == restored.get_id());
        CHECK(restored_item->get_var("mission_target") == "device");
        CHECK(restored.item_activation_objective("device", "transform"));
        const auto message = capture_debugmsg_during([&] {
            CHECK_FALSE(run_mapgen_update_func("test_bind_spawn", site, &restored, false));
        });
        CHECK_FALSE(message.empty());
        auto count = 0;
        for (const auto& tile : here.points_in_radius(start, 2)) {
            count += here.i_at(tile).size();
        }
        CHECK(count == 1);
    }
}

/// Use the actual item action; failing it or transforming an identical unbound item earns no
/// credit.
TEST_CASE("mission_item_activation_requires_success_and_identity", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_bub_ms(60, 60, 0));
    auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_ACTIVATION"), {});
    REQUIRE(job);
    const auto device_type = itype_id("test_mission_signal");
    const auto transformed_type = itype_id("stick");
    auto signal = item::spawn(device_type);
    REQUIRE(job->bind_item("device", *signal));
    auto& subject = player.i_add(std::move(signal));
    auto& unrelated = player.i_add(item::spawn(device_type));
    job->assign(player);

    player.invoke_item(&unrelated, "transform");
    REQUIRE(unrelated.typeId() == transformed_type);
    CHECK(job->stage_is_active("signal"));

    player.set_underwater(true);
    player.invoke_item(&subject, "transform");
    REQUIRE(subject.typeId() == device_type);
    CHECK(job->stage_is_active("signal"));

    player.set_underwater(false);
    player.invoke_item(&subject, "transform");
    REQUIRE(subject.typeId() == transformed_type);
    CHECK(job->objective_is_complete("activate"));
    CHECK(job->is_complete({}));
}

TEST_CASE("staged_acquisition_progresses_without_consuming_items", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);

    auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_STAGED_ACQUISITION"), {});
    REQUIRE(job != nullptr);
    job->assign(player);
    CHECK(job->variable_equals("route", "undecided"));

    const auto add = [&](const char* id, int quantity = 1) {
        player.i_add(item::spawn(itype_id(id), calendar::turn, quantity));
        player.invalidate_crafting_inventory();
        job->process();
    };
    if (GENERATE(false, true)) {
        add("rag");
        REQUIRE(job->stage_is_active("gather"));
        CHECK(job->objective_is_complete("rag"));
        CHECK_FALSE(job->objective_is_active("rock"));
        add("nail", 10);
        REQUIRE(job->stage_is_active("extra"));
        CHECK(job->variable_equals("route", "extra"));
        add("rag");
        REQUIRE(job->stage_is_active("finish"));
        add("stick");
        CHECK(job->is_complete({}));
        CHECK(player.has_charges(itype_id("rag"), 2));
        return;
    }

    add("nail", 10);
    CHECK(job->in_progress());
    CHECK_FALSE(job->is_complete({}));
    CHECK(job->get_description().find("Completed:") != std::string::npos);
    CHECK(job->variable_equals("supplies_seen", "yes"));

    const auto round_trip = [&] {
        auto storage = std::stringstream();
        auto output = JsonOut(storage);
        job->serialize(output);
        auto input = JsonIn(storage);
        auto restored = mission();
        restored.deserialize(input);
        *job = std::move(restored);
    };
    job->set_variable("supplies_seen", "acknowledged");
    round_trip();
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.mission_context = job;
    const auto matches = [&](const char* json) {
        auto text = std::istringstream(json);
        auto input = JsonIn(text);
        return conditional_t<dialogue>(input.get_object())(conversation);
    };
    CHECK(matches(R"({ "mission_stage_active": "gather" })"));
    CHECK(matches(R"({ "mission_objective_complete": "nails" })"));
    CHECK(matches(R"({ "mission_objective_active": "rock" })"));
    CHECK(matches(R"({ "mission_var": "supplies_seen", "value": "acknowledged" })"));

    // Both alternatives are ready; only the first one may run its completion effect.
    player.i_add(item::spawn(itype_id("rag")));
    add("rock");
    CHECK(job->in_progress());
    CHECK(job->get_description().starts_with("Find a stick."));
    CHECK(job->variable_equals("route", "shortcut"));
    CHECK(job->variable_equals("supplies_seen", "acknowledged"));
    CHECK(job->variable_equals("gathered", "yes"));
    CHECK(job->variable_equals("finishing", "yes"));
    CHECK_FALSE(job->objective_is_active("rag"));
    CHECK_FALSE(job->objective_is_complete("rag"));
    job->set_variable("finishing", "resumed");
    round_trip();
    job->process();
    CHECK(job->stage_is_active("finish"));
    CHECK(job->objective_is_complete("rock"));
    CHECK_FALSE(job->objective_is_complete("rag"));
    CHECK(job->variable_equals("finishing", "resumed"));
    add("stick");
    CHECK(job->is_complete({}));
    CHECK(player.has_charges(itype_id("nail"), 10));
    CHECK(player.has_amount(itype_id("rock"), 1));
}

TEST_CASE(
    "mission_automatic_report_preserves_followup_and_kill_baseline", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    auto giver = make_shared_fast<npc>();
    giver->setID(dialogue_test_helpers::allocate_character_id(), true);
    const auto origin = project_remain<coords::sm>(player.abs_pos());
    giver->spawn_at_precise(origin.quotient, origin.remainder_tripoint);
    auto& overmap = get_overmapbuffer(player.get_dimension());

    get_faction_manager().create_if_needed();
    auto* faction = giver->get_faction();
    REQUIRE(faction);
    const auto restore_faction = restore_on_out_of_scope(*faction);
    const auto previous_likes = faction->likes_u;
    const auto previous_value = giver->op_of_u.value;
    const auto fail_stage = GENERATE(false, true);

    auto* job =
        mission::reserve_new(mission_type_id("MISSION_TEST_AUTOMATIC_REPORT"), giver->getID());
    REQUIRE(job);
    job->assign(player);
    giver->chatbin.missions_assigned.push_back(job);
    giver->chatbin.mission_selected = job;
    auto& kills = get_kill_tracker();
    auto kill_snapshot = std::stringstream();
    auto kill_output = JsonOut(kill_snapshot);
    kills.serialize(kill_output);
    const auto restore_kills = on_out_of_scope([&] {
        auto input = JsonIn(kill_snapshot);
        kills.clear();
        kills.deserialize(input);
    });
    const auto zombie = mtype_id("mon_zombie");
    kills.add_monster(zombie);
    kills.add_monster(zombie);
    player.i_add(item::spawn(itype_id("rock")));
    player.invalidate_crafting_inventory();
    job->process();
    REQUIRE(job->stage_is_active("hunt"));
    CHECK(giver->chatbin.missions.empty());
    CHECK(faction->likes_u == previous_likes);

    overmap.insert_npc(giver);
    const auto remove_giver = on_out_of_scope([&] { overmap.remove_npc(giver->getID()); });
    if (fail_stage) {
        auto conversation = dialogue();
        conversation.alpha = &player;
        conversation.beta = giver.get();
        conversation.mission_context = job;
        auto source = std::istringstream(R"({"effect":{"mission_fail":true}})");
        auto input = JsonIn(source);
        auto authored = talk_effect_t();
        authored.load_effect(input.get_object());
        authored.apply(conversation);
        mission::process_all();
        REQUIRE(job->has_failed());
        talk_function::release_mission(*giver, *job);
        CHECK(giver->chatbin.missions.empty());
        CHECK(faction->likes_u == previous_likes);
        return;
    }

    kills.add_monster(zombie);
    job->process();
    CHECK(job->stage_is_active("hunt"));
    kills.add_monster(zombie);
    overmap.remove_npc(giver->getID());
    mission::process_all();
    CHECK(job->in_progress());
    CHECK(faction->likes_u == previous_likes);
    overmap.insert_npc(giver);
    mission::process_all();
    CHECK_FALSE(job->in_progress());
    CHECK_FALSE(job->has_failed());
    CHECK(giver->chatbin.missions_assigned.empty());
    REQUIRE(giver->chatbin.missions.size() == 1);
    CHECK(giver->chatbin.missions.front()->mission_id() == job->get_follow_up());
    CHECK(faction->likes_u == previous_likes + 1);
    CHECK(giver->op_of_u.value == previous_value + 1);
    mission::process_all();
    CHECK(giver->chatbin.missions.size() == 1);
    CHECK(faction->likes_u == previous_likes + 1);
}

TEST_CASE("named_mission_targets_remain_instance_specific", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);

    auto engineer = npc();
    auto other_engineer = npc();
    engineer.setID(dialogue_test_helpers::allocate_character_id(), true);
    other_engineer.setID(dialogue_test_helpers::allocate_character_id(), true);
    const auto type = mission_type_id("MISSION_TEST_NAMED_INTERACTION");
    auto* job = mission::reserve_new(type, {});
    auto* other_job = mission::reserve_new(type, {});
    REQUIRE(job != other_job);
    const auto workshop = tripoint_abs_omt(10, 20, 0);
    const auto entrance = player.abs_omt_pos();
    const auto other_dimension = dimension_id("test-instance");
    job->register_npc("engineer", engineer.getID());
    other_job->register_npc("engineer", other_engineer.getID());
    job->register_location("workshop", {workshop, player.get_dimension()});
    job->register_location("entrance", {entrance, other_dimension});
    job->assign(player);
    other_job->assign(player);
    CHECK(job->get_target() == workshop);
    CHECK_FALSE(job->notify_interaction(engineer, "engineer", "inspect"));

    player.i_add(item::spawn(itype_id("rock")));
    player.invalidate_crafting_inventory();
    job->process();
    other_job->process();
    REQUIRE(job->stage_is_active("talk"));
    CHECK(job->get_target() == entrance);
    CHECK(job->get_target_dimension() == other_dimension);
    CHECK(player.get_active_mission_target() == overmap::invalid_tripoint);
    CHECK_FALSE(job->notify_interaction(engineer, "engineer", "wrong_action"));
    CHECK_FALSE(job->notify_interaction(other_engineer, "engineer", "inspect"));

    SECTION("the death of the required NPC prevents the interaction") {
        mission::on_creature_death(engineer);
        job->process();
        other_job->process();
        CHECK(job->has_failed());
        CHECK(other_job->stage_is_active("talk"));
        return;
    }

    auto storage = std::stringstream();
    auto output = JsonOut(storage);
    job->serialize(output);
    auto input = JsonIn(storage);
    auto restored = mission();
    restored.deserialize(input);
    *job = std::move(restored);
    CHECK(job->get_target() == entrance);
    CHECK(job->get_target_dimension() == other_dimension);

    auto response = std::istringstream(
        R"({ "effect": { "mission_interaction": { "target": "engineer", "action": "inspect" } } })");
    auto json = JsonIn(response);
    auto effect = talk_effect_t();
    effect.load_effect(json.get_object());
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &engineer;
    for (const auto& action : effect.effects) { action(conversation); }
    CHECK(job->stage_is_active("leave"));
    CHECK(other_job->stage_is_active("talk"));
    CHECK_FALSE(job->notify_interaction(engineer, "engineer", "inspect"));
    job->process();
    CHECK(job->stage_is_active("leave"));
}

/// Uses live map terminals and an assigned mission to verify rotated fallback selection
/// and that only a signal whose required Lua effect succeeds earns objective credit.
TEST_CASE("terminal_signal_requires_successful_objective_effect", "[integration][mission][lua]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup_map = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);

    const auto nearest = player.abs_omt_pos();
    const auto alternate = nearest + tripoint_rel_omt(1, 0, 0);
    const auto ruined_pos = project_to<coords::ms>(nearest) + point_rel_ms(14, 5);
    const auto working_pos = project_to<coords::ms>(alternate) + point_rel_ms(18, 14);
    auto& overmaps = get_overmapbuffer(player.get_dimension());
    auto& maps = MAPBUFFER_REGISTRY.get(player.get_dimension());
    const auto previous_nearest = overmaps.ter(nearest);
    const auto previous_alternate = overmaps.ter(alternate);
    REQUIRE_FALSE(maps.has_computer(ruined_pos));
    REQUIRE_FALSE(maps.has_computer(working_pos));
    const auto cleanup_terminals = on_out_of_scope([&] {
        overmaps.ter_set(nearest, previous_nearest);
        overmaps.ter_set(alternate, previous_alternate);
        maps.delete_computer(ruined_pos);
        maps.delete_computer(working_pos);
    });
    overmaps.ter_set(nearest, oter_str_id("s_grocery_north").id());
    overmaps.ter_set(alternate, oter_str_id("s_grocery_east").id());
    auto* destroyed = maps.add_computer(ruined_pos, {.name = "Store terminal"});
    auto* terminal = maps.add_computer(working_pos, {.name = "Store terminal", .security = 3});
    REQUIRE(destroyed);
    REQUIRE(terminal);
    REQUIRE(maps.set_ter(ruined_pos, ter_str_id("t_console_broken").id()));
    terminal->add_option("Unlock inventory", COMPACT_UNLOCK, 0);

    const bool permitted = GENERATE(false, true);
    if (permitted) { player.set_value("test_signal_permitted", "yes"); }
    auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_REQUIRED_TERMINAL_EFFECT"), {});
    REQUIRE(job);
    const auto cleanup = on_out_of_scope([&] {
        if (job->in_progress()) { job->fail(); }
    });
    CHECK_FALSE(terminal->mission_action_available("mission_signal"));
    job->assign(player);
    CHECK(job->get_target() == alternate);
    CHECK_FALSE(destroyed->mission_action_available("mission_signal"));
    REQUIRE(terminal->mission_action_available("mission_signal"));
    CHECK_FALSE(terminal->notify_mission_interaction("unlock"));
    CHECK(terminal->notify_mission_interaction("mission_signal") == permitted);
    CHECK_FALSE(terminal->mission_action_available("mission_signal"));
    job->process();
    CHECK(job->has_failed() == !permitted);
    CHECK_FALSE(job->in_progress());
}

TEST_CASE("terminal_credit_and_delivery_require_the_registered_target", "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    auto engineer = npc();
    auto stranger = npc();
    engineer.setID(dialogue_test_helpers::allocate_character_id(), true);
    stranger.setID(dialogue_test_helpers::allocate_character_id(), true);

    auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_TERMINAL_DELIVERY"), {});
    REQUIRE(job != nullptr);
    job->register_npc("engineer", engineer.getID());
    auto terminal = computer("Workshop terminal", 0);
    terminal.bind_mission_target(*job, "terminal");
    job->assign(player);

    auto unrelated = computer("Other terminal", 0);
    unrelated.set_mission(job->get_id());
    CHECK_FALSE(unrelated.notify_mission_interaction("download_software"));
    CHECK_FALSE(terminal.notify_mission_interaction("other_action"));
    REQUIRE(job->stage_is_active("read"));
    auto storage = std::stringstream();
    auto output = JsonOut(storage);
    terminal.serialize(output);
    auto input = JsonIn(storage);
    auto restored = computer("Restored terminal", 0);
    restored.deserialize(input);
    REQUIRE(restored.notify_mission_interaction("download_software"));
    CHECK_FALSE(restored.notify_mission_interaction("download_software"));
    REQUIRE(job->stage_is_active("supply"));

    auto condition_text = std::istringstream(R"({ "mission_delivery_available": "first" })");
    auto condition_input = JsonIn(condition_text);
    const auto available = conditional_t<dialogue>(condition_input.get_object());
    auto effect_text = std::istringstream(R"({ "effect": { "mission_deliver": "first" } })");
    auto effect_input = JsonIn(effect_text);
    auto delivery = talk_effect_t();
    delivery.load_effect(effect_input.get_object());
    auto conversation = dialogue();
    conversation.alpha = &player;
    conversation.beta = &engineer;
    CHECK_FALSE(available(conversation));
    const auto nails = itype_id("nail");
    player.i_add(item::spawn(nails, calendar::turn, 15));
    job->process();
    CHECK_FALSE(job->objective_is_complete("first"));
    conversation.beta = &stranger;
    CHECK_FALSE(available(conversation));
    CHECK_FALSE(job->deliver_to(stranger, "first"));
    conversation.beta = &engineer;
    REQUIRE(available(conversation));
    for (const auto& action : delivery.effects) { action(conversation); }
    CHECK(job->objective_is_complete("first"));
    CHECK_FALSE(available(conversation));
    CHECK_FALSE(job->deliver_to(engineer, "first"));
    CHECK_FALSE(job->deliver_to(engineer, "second"));
    CHECK(player.charges_of(nails) == 5);
    CHECK(engineer.charges_of(nails) == 10);
    player.i_add(item::spawn(nails, calendar::turn, 5));
    CHECK(job->deliver_to(engineer, "second"));
    CHECK(job->is_complete({}));
    CHECK(player.charges_of(nails) == 0);
    CHECK(engineer.charges_of(nails) == 20);
}

TEST_CASE(
    "escort_uses_subject_identity_and_branches_only_when_no_alternative_survives",
    "[integration][mission]") {
    auto saved_player = avatar();
    auto& player = get_avatar();
    std::swap(player, saved_player);
    const auto restore_player = on_out_of_scope([&] { std::swap(player, saved_player); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    player.setpos(tripoint_bub_ms(60, 60, 0));
    const auto rendezvous = player.abs_pos();
    const auto destination = player.abs_omt_pos();

    auto guide = make_shared_fast<npc>();
    guide->setID(dialogue_test_helpers::allocate_character_id(), true);
    auto* job = mission::reserve_new(mission_type_id("MISSION_TEST_ESCORT"), {});
    REQUIRE(job != nullptr);
    job->register_npc("guide", guide->getID());
    REQUIRE(job->register_creature("dog"));
    job->register_location("shelter", {destination, player.get_dimension()});
    job->assign(player);

    auto& unrelated = spawn_test_monster("mon_dog", tripoint_bub_ms(61, 60, 0));
    unrelated.friendly = -1;
    job->process();
    REQUIRE(job->stage_is_active("escort"));

    if (GENERATE(false, true)) {
        auto& world = get_overmapbuffer(player.get_dimension());
        const auto adjacent = project_remain<coords::sm>(rendezvous + point_rel_ms(24, 0));
        guide->spawn_at_precise(adjacent.quotient, adjacent.remainder_tripoint);
        world.insert_npc(guide);
        const auto remove_guide = on_out_of_scope([&] { world.remove_npc(guide->getID()); });
        job->process();
        REQUIRE(job->stage_is_active("escort"));

        const auto arrival = project_remain<coords::sm>(rendezvous);
        guide->spawn_at_precise(arrival.quotient, arrival.remainder_tripoint);
        guide->set_dimension(player.get_dimension());
        job->process();
        CHECK(job->objective_is_complete("escort_guide"));
        CHECK(job->is_complete({}));
        return;
    }

    mission::on_creature_death(*guide);
    job->process();
    CHECK_FALSE(job->objective_is_active("escort_guide"));
    REQUIRE(job->objective_is_active("escort_dog"));

    auto storage = std::stringstream();
    auto output = JsonOut(storage);
    job->serialize(output);
    auto input = JsonIn(storage);
    auto restored = mission();
    restored.deserialize(input);
    *job = std::move(restored);
    CHECK_FALSE(job->objective_is_active("escort_guide"));
    job->process();
    REQUIRE(job->stage_is_active("escort"));

    auto& map = get_map();
    map.add_spawn(mtype_id("mon_dog"), 1, tripoint_bub_ms(62, 60, 0),
                  spawn_disposition::SpawnDisp_Friendly, -1, job->get_id(), "NONE", "dog");
    map.spawn_monsters(true);
    auto* creature = g->get_creature_if([&](const Creature& candidate) {
        const auto* mon = candidate.as_monster();
        return mon && mon->mission_id == job->get_id() && mon->mission_target == "dog";
    });
    REQUIRE(creature != nullptr);
    auto& subject = *creature->as_monster();
    SECTION("only an accompanying player and the live subject in the right dimension count") {
        subject.set_dimension(dimension_id("other-instance"));
        job->process();
        REQUIRE(job->stage_is_active("escort"));
        subject.set_dimension(player.get_dimension());
        player.setpos(rendezvous + point_rel_ms(24, 0));
        job->process();
        REQUIRE(job->stage_is_active("escort"));

        auto creature_storage = std::stringstream();
        auto creature_output = JsonOut(creature_storage);
        subject.serialize_for_overmap(creature_output);
        auto creature_input = JsonIn(creature_storage);
        auto saved_subject = monster();
        saved_subject.deserialize(creature_input);
        CHECK(saved_subject.mission_id == job->get_id());
        CHECK(saved_subject.mission_target == "dog");

        player.setpos(rendezvous);
        REQUIRE(player.abs_omt_pos() == destination);
        REQUIRE(project_to<coords::omt>(subject.abs_pos()) == destination);
        REQUIRE(subject.get_dimension() == player.get_dimension());
        REQUIRE_FALSE(subject.is_dead_state());
        REQUIRE(subject.friendly != 0);
        auto& world = get_overmapbuffer(subject.get_dimension());
        const auto submap = project_to<coords::sm>(subject.abs_pos());
        world.despawn_monster(subject);
        map.get_mapbuffer().creature_tracker().remove(subject);
        job->process();
        REQUIRE(job->stage_is_active("escort"));
        world.spawn_monster(submap);
        job->process();
        CHECK(job->objective_is_complete("escort_dog"));
        CHECK(job->is_complete({}));
        CHECK_FALSE(job->variable_equals("outcome", "lost_subjects"));
    }
    SECTION("losing both escort subjects takes the authored failure route") {
        mission::on_creature_death(subject);
        job->process();
        CHECK(job->stage_is_active("recover"));
        CHECK(job->variable_equals("outcome", "lost_subjects"));
        CHECK_FALSE(job->is_complete({}));
    }
}
