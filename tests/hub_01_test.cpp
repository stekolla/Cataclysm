#include "avatar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "dialogue.h"
#include "faction.h"
#include "map/mapbuffer_registry.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_functions.h"
#include "mapgen/mapgendata.h"
#include "npc.h"
#include "options_helpers.h"
#include "overmap/omdata.h"
#include "overmap/overmapbuffer.h"
#include "player_helpers.h"
#include "state_helpers.h"
#include "type_id.h"

#include <algorithm>
#include <array>
#include <set>
#include <string>

/// Generate each principal floor in two orientations and verify the staffing and clinic
/// furniture exist before Light Retrieval, on usable and unshared tiles. Check that the
/// displayed names identify each person's role, including staff with generated names.
TEST_CASE("hub_01_fresh_interior_population", "[integration][mapgen][hub_01]") {
    const auto quarter_turns = GENERATE(0, 1);
    const auto static_npcs = override_option("STATIC_NPC", "true");
    const auto restore_mapgen = restore_on_out_of_scope(disable_mapgen);
    disable_mapgen = false;
    get_faction_manager().create_if_needed();
    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    auto& buffer = MAPBUFFER_REGISTRY.get(mapbuffer_registry::primary_dimension_id());
    auto site = mapgen_constructor(buffer);
    auto named = std::set<std::string>{};
    constexpr auto floors = std::array{"exe", "hab", "res"};
    constexpr auto totals = std::array{13, 12, 24};
    constexpr auto guards = std::array{4, 1, 3};

    for (auto floor = 0; floor < static_cast<int>(floors.size()); ++floor) {
        auto total = 0;
        auto guard_total = 0;
        for (const auto row : {'a', 'b'}) {
            for (auto col = 0; col < 4; ++col) {
                const auto key =
                    std::string("robofachq_") + floors[floor] + "_" + row + std::to_string(col);
                CAPTURE(key);
                const auto location = tripoint_abs_omt(12 + col, 13 + (row - 'a'), -2 - floor);
                site.reset_scratch_omt(
                    location, ter_id("t_rock"), furn_id("f_null"), trap_id("tr_null"));
                REQUIRE(overmap.get_npcs_near_omt(location, 0).empty());
                const auto remove_actors = on_out_of_scope([&] {
                    for (const auto& actor : overmap.get_npcs_near_omt(location, 0)) {
                        actor->get_faction()->remove_member(actor->getID());
                        overmap.remove_npc(actor->getID());
                    }
                });
                const auto base = mapgendata(site, mapgendata::dummy_settings);
                const auto terrain = oter_id(key + (quarter_turns == 0 ? "_north" : "_east"));
                REQUIRE(terrain.is_valid());
                auto dat = mapgendata(base, terrain);
                REQUIRE(run_mapgen_func(key, dat));
                auto occupied = std::set<point_omt_ms>{};
                for (const auto& actor : overmap.get_npcs_near_omt(location, 0)) {
                    CAPTURE(actor->idz);
                    ++total;
                    const auto& definition = string_id<npc_template>(actor->idz).obj();
                    CHECK_FALSE(definition.name_suffix.empty());
                    CHECK(actor->name.ends_with(", " + definition.name_suffix.translated()));
                    const auto tile = project_remain<coords::omt>(actor->abs_pos()).remainder;
                    CHECK(occupied.insert(tile).second);
                    CHECK(site.passable(tile));
                    CHECK_FALSE(site.has_furn(tile));
                    CHECK(site.ter(tile) != ter_id("t_elevator"));
                    if (actor->idz == "hub_security") {
                        ++guard_total;
                    } else if (!actor->idz.starts_with("hub_generic_")) {
                        CHECK(named.insert(actor->idz).second);
                    }
                    if (actor->idz == "hub_director_cohen") {
                        const auto behind_desk =
                            point_omt_ms(9, 20).rotate(quarter_turns, {24, 24});
                        const auto desk = point_omt_ms(8, 21).rotate(quarter_turns, {24, 24});
                        CHECK(tile == behind_desk);
                        CHECK(site.furn(desk) == furn_id("f_desk"));
                        CHECK(actor->is_wearing(itype_id("robofac_jumpsuit")));
                        CHECK(actor->is_wearing(itype_id("coat_lab")));
                        CHECK(actor->primary_weapon().is_null());
                    } else if (actor->idz == "hub_tomas_novak") {
                        CHECK(actor->is_wearing(itype_id("jeans")));
                        CHECK_FALSE(actor->is_wearing(itype_id("tool_belt")));
                        CHECK(actor->primary_weapon().is_null());
                    } else if (actor->idz == "hub_rachel_bennett") {
                        CHECK(actor->name
                              == "Rachel Bennett, Receptionist and communications coordinator");
                        CHECK(actor->is_wearing(itype_id("dress_shoes")));
                        CHECK(actor->amount_of(itype_id("pen")) == 1);
                    }
                }
                if (row == 'a' && col == 1) {
                    const auto cabin = point_omt_ms(17, 20).rotate(quarter_turns, {24, 24});
                    CHECK(site.ter(cabin) == ter_id("t_elevator"));
                    CHECK(site.furn(cabin)->light_emitted > 0);
                }
                if (key == "robofachq_hab_b1") {
                    const auto bedroom = point_omt_ms(2, 18).rotate(quarter_turns, {24, 24});
                    CHECK(site.ter(bedroom)->light_emitted > 0);
                }
                if (key == "robofachq_res_b0") {
                    const auto couch = point_omt_ms(15, 6).rotate(quarter_turns, {24, 24});
                    CHECK(site.furn(couch) == furn_id("f_autodoc_couch"));
                }
            }
        }
        CHECK(total == totals[floor]);
        CHECK(guard_total == guards[floor]);
    }
    CHECK(named.size() == 38);
}

/// The elevator menu uses the overmap terrain name at the shaft. Check both surface
/// shafts and the underground destinations without opening the interactive menu.
TEST_CASE("hub_01_elevator_destinations_have_distinct_floor_names", "[data][hub_01]") {
    const auto suffix = GENERATE("_north", "_east");
    const auto [shaft, name] = GENERATE(table<std::string, std::string>({
        {"robofachq_surface_entrance", "Hub 01 — Surface"},
        {"robofachq_surface_car_entrance", "Hub 01 — Surface"},
        {"robofachq_exe_a1", "Hub 01 — Administration"},
        {"robofachq_hab_a1", "Hub 01 — Habitation"},
        {"robofachq_res_a1", "Hub 01 — Research"},
        {"robofachq_ai_a1", "Hub 01 — Mainframe"},
        {"robofachq_aiutl_a1", "Hub 01 — Utilities"},
    }));
    CAPTURE(shaft, suffix);
    const auto terrain = oter_id(shaft + suffix);
    REQUIRE(terrain.is_valid());
    CHECK(terrain->get_name() == name);
}

/// Spawn staff and guards through the real load hooks on both sides of clearance.
/// An attack on one Hub member then makes the others hostile through normal reputation.
TEST_CASE("hub_01_staff_reputation_is_independent_of_clearance", "[integration][hub_01]") {
    const auto restore_mapgen = restore_on_out_of_scope(disable_mapgen);
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto& player_character = get_avatar();
    const auto flag = std::string("npctalk_var_dialogue_intercom_completed_robofac_intercom_3");
    const auto previous = player_character.get_value(flag);
    const auto restore_clearance = on_out_of_scope([&] {
        if (previous.empty()) {
            player_character.remove_value(flag);
        } else {
            player_character.set_value(flag, previous);
        }
    });
    const auto hub_id = faction_id("robofac");
    auto defaults = faction_manager();
    const auto* fresh = defaults.get(hub_id);
    auto* hub = get_faction_manager().get(hub_id);
    REQUIRE(fresh != nullptr);
    REQUIRE(hub != nullptr);
    const auto restore_likes = restore_on_out_of_scope(hub->likes_u);
    const auto restore_respect = restore_on_out_of_scope(hub->respects_u);
    hub->likes_u = fresh->likes_u;
    hub->respects_u = fresh->respects_u;
    CHECK(hub->likes_u == 0);

    player_character.remove_value(flag);
    auto& staff = spawn_npc(tripoint_bub_ms{48, 50, 0}, "hub_rachel_bennett");
    auto& guard = spawn_npc(tripoint_bub_ms{49, 50, 0}, "hub_security");
    CHECK_FALSE(staff.guaranteed_hostile());
    CHECK_FALSE(guard.guaranteed_hostile());

    player_character.set_value(flag, "yes");
    auto& rourke = spawn_npc(tripoint_bub_ms{51, 50, 0}, "hub_security_head");
    CHECK_FALSE(staff.guaranteed_hostile());
    CHECK_FALSE(guard.guaranteed_hostile());
    CHECK_FALSE(rourke.guaranteed_hostile());
    CHECK(staff.get_fac_id() == hub_id);
    CHECK(guard.get_fac_id() == hub_id);
    CHECK(rourke.get_fac_id() == hub_id);

    guard.on_attacked(player_character);
    CHECK(staff.guaranteed_hostile());
    CHECK(rourke.guaranteed_hostile());
}

/// Reception recognizes the voice on the first visit and offers orientation without a quest.
TEST_CASE("hub_01_reception_remembers_the_first_visit", "[data][dialogue][hub_01]") {
    auto player_character = avatar();
    auto receptionist = npc();
    auto conversation = dialogue();
    conversation.alpha = &player_character;
    conversation.beta = &receptionist;
    const auto& definition = string_id<npc_template>("hub_rachel_bennett").obj();
    const auto topic = talk_topic(definition.guy->chatbin.first_topic);
    CHECK(conversation.dynamic_line(topic).find("intercom") != std::string::npos);
    conversation.apply_speaker_effects(topic);
    CHECK(conversation.dynamic_line(topic).find("Looking for somebody?") != std::string::npos);
    conversation.gen_responses(topic);
    CHECK(std::ranges::any_of(conversation.responses, [](const auto& response) {
        return response.success.next_topic.id == "TALK_HUB_RACHEL_BENNETT_DIRECTORY";
    }));
}
