#include "../src/map/map.h"
#include "../src/overmap/overmapbuffer.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "dialogue_test_helpers.h"
#include "faction.h"
#include "fluid_grid.h"
#include "game/creature_iteration.h"
#include "inventory.h"
#include "item.h"
#include "mapgen/mapgen_constructor.h"
#include "mapgen/mapgen_functions.h"
#include "mapgen/mapgendata.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "options.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "state_helpers.h"
#include "type_id.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// Generate the inhabited Tacoma tiles without quests and check that each resident can
/// be reached at a usable spawn and has a path into conversation without accepting work.
TEST_CASE("tacoma_first_visit_residents", "[npc][dialogue][mapgen][tacoma]") {
    const auto static_npcs = override_option("STATIC_NPC", "true");
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    const auto restore_mapgen = restore_on_out_of_scope(disable_mapgen);
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    disable_mapgen = false;
    get_faction_manager().create_if_needed();

    struct resident {
        std::string_view name;
        std::string_view topic;
    };
    const auto agriculture = std::vector<resident>{
        {"Joan Calder", "TALK_RANCH_CROP_OVERSEER_CALVIN"},
        {"Ruth Keene", "TALK_RANCH_FARMER_1_NOTES"},
        {"Dale Voss", "TALK_RANCH_FARMER_2_SHARES"},
        {"Marta Salcedo", "TALK_RANCH_ILL_1_TACOMA"},
    };
    const auto garage = std::vector<resident>{
        {"Calvin Rusk", "TALK_RANCH_FOREMAN_OUTPOST"},
        {"Samir Holt", "TALK_RANCH_CONSTRUCTION_1_EDDIE"},
        {"Eddie Marsh", "TALK_RANCH_CONSTRUCTION_2_SAMIR"},
        {"Nell Harding", "TALK_RANCH_GUARD_WATCH"},
    };
    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    auto& buffer = MAPBUFFER_REGISTRY.get(mapbuffer_registry::primary_dimension_id());
    const auto check_residents =
        [&](const std::string& mapgen, const tripoint_abs_omt& site, const auto& expected) {
            CAPTURE(mapgen);
            auto site_map = mapgen_constructor(buffer);
            site_map
                .reset_scratch_omt(site, ter_id("t_dirt"), furn_id("f_null"), trap_id("tr_null"));
            auto mapgen_data = mapgendata(site_map, mapgendata::dummy_settings);
            REQUIRE(run_mapgen_func(mapgen, mapgen_data));
            const auto residents = overmap.get_npcs_near_omt(site, 0);
            const auto remove_residents = on_out_of_scope([&] {
                for (const auto& person : residents) { overmap.remove_npc(person->getID()); }
            });
            REQUIRE(residents.size() == expected.size());
            for (const auto& entry : expected) {
                CAPTURE(entry.name);
                const auto matches_name = [&](const auto& person) {
                    return person->name.starts_with(entry.name);
                };
                const auto found = std::ranges::find_if(residents, matches_name);
                REQUIRE(found != residents.end());
                const auto local = point_omt_ms(
                    ((*found)->abs_pos() - project_to<coords::ms>(site)).xy().raw());
                CHECK(site_map.ter(local).obj().movecost > 0);
                CHECK(site_map.furn(local).obj().movecost >= 0);
                auto d = dialogue();
                d.alpha = &player;
                d.beta = found->get();
                d.gen_responses(talk_topic(d.beta->chatbin.first_topic));
                CHECK(std::ranges::any_of(d.responses, [&](const auto& response) {
                    return response.success.next_topic.id == entry.topic;
                }));
            }
        };

    check_residents("ranch_camp_57", tripoint_abs_omt(11, 13, 0), agriculture);
    check_residents("ranch_camp_67", tripoint_abs_omt(12, 13, 0), garage);
    check_residents("ranch_camp_49", tripoint_abs_omt(13, 13, 0),
                    std::vector<resident>{{"Rhea Vance", "TALK_RANCH_SCAVENGER_DEPOT"}});
    CHECK(player.get_active_missions().empty());
}

/// Open the bar with a still and verify Lou offers the complete drinks selection immediately.
TEST_CASE("tacoma_bar_opening", "[npc][mission][tacoma]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    fluid_grid::load(get_map());
    const auto cleanup = on_out_of_scope([] {
        clear_all_state();
        fluid_grid::clear();
    });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    auto& foreman = spawn_npc(player.bub_pos() + point(2, 0), "ranch_foreman");
    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    const auto bar = player.abs_omt_pos();
    const auto roof = bar + tripoint_rel_omt(0, 0, 1);
    const auto previous_bar = overmap.ter(bar);
    const auto previous_roof = overmap.ter(roof);
    auto visibility = std::vector<std::pair<tripoint_abs_omt, bool>>();
    for (auto z = 0; z <= 1; ++z) {
        for (auto y = -1; y <= 1; ++y) {
            for (auto x = -1; x <= 1; ++x) {
                const auto tile = bar + tripoint_rel_omt(x, y, z);
                visibility.emplace_back(tile, overmap.seen(tile));
            }
        }
    }
    const auto restore_overmap = on_out_of_scope([&] {
        overmap.ter_set(bar, previous_bar);
        overmap.ter_set(roof, previous_roof);
        for (const auto& [tile, seen] : visibility) { overmap.set_seen(tile, seen); }
    });
    overmap.ter_set(bar, oter_id("ranch_camp_51_north"));
    overmap.ter_set(roof, oter_id("ranch_camp_51_z1_north"));

    const auto bar_id = mission_type_id("MISSION_TACOMA_OPEN_BAR");
    auto* opening = mission::reserve_new(bar_id, foreman.getID());
    opening->assign(player);
    CHECK(opening->get_follow_up().is_null());
    CHECK_FALSE(opening->is_complete(foreman.getID()));
    player.i_add(item::spawn("still"));
    player.invalidate_crafting_inventory();
    REQUIRE(opening->is_complete(foreman.getID()));
    opening->wrap_up();
    opening->wrap_up();
    const auto merch = itype_id("FMCNote");
    CHECK(player.charges_of(merch) == 2);
    const auto find_bartenders = [] {
        auto bartenders = std::vector<npc*>();
        load_npcs_for_test();
        for (auto& resident : creature_iteration::all_npcs()) {
            if (resident.chatbin.first_topic == "TALK_RANCH_BARKEEP") {
                bartenders.push_back(&resident);
            }
        }
        return bartenders;
    };
    const auto bartenders = find_bartenders();
    REQUIRE(bartenders.size() == 1);
    auto& bartender = *bartenders.front();
    bartender.shop_restock();
    const auto beer = itype_id("hb_beer");
    const auto brandy = itype_id("brandy");
    CHECK(bartender.chatbin.missions.empty());
    CHECK(bartender.charges_of(beer) >= 7);
    CHECK(bartender.charges_of(brandy) >= 1);
}

/// Meet Rhea before trade is offered, then deliver radios to open her depot without
/// completing any other project. Check that the job is available and paid only once.
TEST_CASE("tacoma_scavenger_depot_introduction", "[npc][mission][tacoma]") {
    const auto restore_turn = restore_on_out_of_scope(calendar::turn);
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    auto& boss = spawn_npc(player.bub_pos() + point(2, 0), "ranch_scavenger_1");
    const auto sewing_kit = itype_id("sewing_kit");
    auto& foreman = spawn_npc(player.bub_pos() + point(4, 0), "ranch_foreman");
    auto d = dialogue();
    d.alpha = &player;
    d.beta = &foreman;
    const auto projects = talk_topic("TALK_RANCH_FOREMAN_PROJECTS");
    const auto find_project = [&](std::string_view text) {
        d.gen_responses(projects);
        return std::ranges::find_if(d.responses, [&](const auto& reply) {
            return reply.truetext.translated().find(text) != std::string::npos;
        });
    };
    CHECK(find_project("radios") == d.responses.end());
    CHECK(find_project("brewing still") == d.responses.end());
    CHECK(find_project("first-aid kits") != d.responses.end());
    const auto decline = find_project("Not right now.");
    REQUIRE(decline != d.responses.end());
    decline->success.apply(d);
    CHECK(player.get_active_missions().empty());
    d.beta = &boss;
    const auto scavenger = talk_topic("TALK_RANCH_SCAVENGER_1");
    const auto can_trade = [&] {
        d.gen_responses(scavenger);
        return std::ranges::any_of(d.responses, [](const auto& reply) {
            return reply.success.next_topic.id == "TALK_RANCH_SCAVENGER_ASK_RESTOCK";
        });
    };
    CHECK_FALSE(can_trade());
    d.gen_responses(talk_topic("TALK_RANCH_SCAVENGER_DEPOT"));
    REQUIRE(d.responses.size() == 1);
    d.responses.front().success.apply(d);
    d.beta = &foreman;
    const auto accept = find_project("radios");
    REQUIRE(accept != d.responses.end());
    accept->success.apply(d);
    const auto assigned = player.get_active_missions();
    REQUIRE(assigned.size() == 1);
    auto& job = *assigned.front();
    CHECK(job.mission_id() == mission_type_id("MISSION_TACOMA_ESTABLISH_SCAVENGERS"));
    CHECK(job.get_npc_id() == foreman.getID());
    CHECK(find_project("radios") == d.responses.end());
    CHECK(find_project("first-aid kits") != d.responses.end());
    d.beta = &boss;
    CHECK_FALSE(can_trade());

    CHECK_FALSE(job.is_complete(foreman.getID()));
    player.i_add(item::spawn("two_way_radio"));
    player.i_add(item::spawn("two_way_radio"));
    player.invalidate_crafting_inventory();
    REQUIRE(job.is_complete(foreman.getID()));

    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    const auto depot = player.abs_omt_pos();
    const auto roof = depot + tripoint_rel_omt(0, 0, 1);
    const auto barn = depot + tripoint_rel_omt(1, 0, 0);
    const auto parking = depot + tripoint_rel_omt(0, 1, 0);
    const auto previous_terrain =
        std::array{overmap.ter(depot), overmap.ter(roof), overmap.ter(barn), overmap.ter(parking)};
    auto visibility = std::vector<std::pair<tripoint_abs_omt, bool>>();
    for (auto z = 0; z <= 1; ++z) {
        for (auto y = -1; y <= 2; ++y) {
            for (auto x = -1; x <= 2; ++x) {
                const auto tile = depot + tripoint_rel_omt(x, y, z);
                visibility.emplace_back(tile, overmap.seen(tile));
            }
        }
    }
    const auto restore_overmap = on_out_of_scope([&] {
        overmap.ter_set(depot, previous_terrain[0]);
        overmap.ter_set(roof, previous_terrain[1]);
        overmap.ter_set(barn, previous_terrain[2]);
        overmap.ter_set(parking, previous_terrain[3]);
        for (const auto& [tile, seen] : visibility) { overmap.set_seen(tile, seen); }
    });
    overmap.ter_set(depot, oter_id("ranch_camp_49_north"));
    overmap.ter_set(roof, oter_id("ranch_camp_49_z1_north"));
    overmap.ter_set(barn, oter_id("ranch_camp_66_north"));
    overmap.ter_set(parking, oter_id("ranch_camp_70_north"));
    job.wrap_up();
    job.wrap_up();
    CHECK(player.charges_of(itype_id("FMCNote")) == 8);
    CHECK_FALSE(player.has_amount(itype_id("two_way_radio"), 1));
    CHECK(can_trade());
    boss.shop_restock();
    CHECK(boss.has_amount(sewing_kit, 1));
    CHECK(boss.has_amount(itype_id("backpack"), 2));
    d.beta = &foreman;
    CHECK(find_project("radios") == d.responses.end());
    CHECK(find_project("brewing still") == d.responses.end());
}

/// Follow Tacoma's story dialogue from introduction to resolution, including alternate
/// outcomes, missing evidence, and safeguards against taking a second reward.
TEST_CASE("tacoma_story_dialogue", "[npc][mission][tacoma]") {
    auto& player = get_avatar();
    auto previous_avatar = avatar();
    std::swap(player, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(player, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    player.setID(dialogue_test_helpers::allocate_character_id(), true);
    get_faction_manager().create_if_needed();
    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    const auto location = player.abs_omt_pos();
    const auto target = location + point_rel_omt(1, 0);
    const auto regional_target = location + point_rel_omt(8, 0);
    const auto old_terrain = overmap.ter(target);
    const auto old_regional_terrain = overmap.ter(regional_target);
    auto visibility = std::vector<std::pair<tripoint_abs_omt, bool>>();
    for (const auto& center : {target, regional_target}) {
        for (auto y = -1; y <= 1; ++y) {
            for (auto x = -1; x <= 1; ++x) {
                const auto tile = center + point_rel_omt(x, y);
                visibility.emplace_back(tile, overmap.seen(tile));
            }
        }
    }
    const auto restore_overmap = on_out_of_scope([&] {
        overmap.ter_set(target, old_terrain);
        overmap.ter_set(regional_target, old_regional_terrain);
        for (const auto& [tile, seen] : visibility) { overmap.set_seen(tile, seen); }
    });

    auto d = dialogue();
    d.alpha = &player;
    const auto find_reply = [&](const char* topic, std::string_view text) {
        d.gen_responses(talk_topic(topic));
        return std::ranges::find_if(d.responses, [&](const auto& reply) {
            return reply.truetext.translated().starts_with(text);
        });
    };
    const auto speak = [&](const char* topic, std::string_view text) {
        const auto response = find_reply(topic, text);
        REQUIRE(response != d.responses.end());
        return response->success.apply(d).id;
    };

    /// Visit Lou before and after the other stories to check that the bar reflects
    /// completed events and opens follow-ups without interrupting normal trade.
    SECTION("One More Night reflects settlement history") {
        auto& lou = spawn_npc(player.bub_pos() + point(2, 0), "ranch_bartender");
        auto& patron = spawn_npc(player.bub_pos() + point(3, 0), "tacoma_bar_patron");
        auto& eddie = spawn_npc(player.bub_pos() + point(4, 0), "ranch_construction_2");
        d.beta = &patron;
        CHECK(find_reply("TALK_TACOMA_BAR_PATRON", "Do you come here") == d.responses.end());
        d.beta = &lou;
        const auto crews = speak("TALK_RANCH_BARKEEP", "What's it like");
        const auto night = speak(crews.c_str(), "I can stay");
        const auto marta = speak(night.c_str(), "How's Marta");
        const auto dale = speak(night.c_str(), "Has Dale");
        const auto fence = speak(night.c_str(), "Does Eddie");
        const auto well = speak(night.c_str(), "What has changed");
        const auto line = [&](const auto& topic) { return d.dynamic_line(talk_topic(topic)); };
        CHECK(line(marta).find("hot water") != std::string::npos);
        CHECK(line(dale).find("radio") != std::string::npos);
        CHECK(line(fence).find("fetched her a better chair") != std::string::npos);
        CHECK(line(well).find("borrowing rinse water") != std::string::npos);

        player.set_value("npctalk_var_tacoma_grain_withdrawn", "yes");
        player.set_value("npctalk_var_tacoma_share_terms", "split");
        player.set_value("npctalk_var_tacoma_west_fence_resolution", "told_samir");
        player.set_value("npctalk_var_tacoma_well_open", "yes");
        CHECK(line(marta).find("two bowls of soup") != std::string::npos);
        CHECK(line(dale).find("one sack home") != std::string::npos);
        CHECK(line(fence).find("west fence didn't rattle") != std::string::npos);
        CHECK(line(well).find("first bucket up from the well") != std::string::npos);
        player.set_value("npctalk_var_tacoma_share_terms", "reserve");
        CHECK(line(dale).find("crew would draw up its own reserve list") != std::string::npos);
        CHECK(find_reply("TALK_RANCH_BARKEEP", "Let me see what you keep") != d.responses.end());

        d.beta = &patron;
        CHECK(find_reply("TALK_TACOMA_BAR_PATRON", "Do you come here") != d.responses.end());
        CHECK(find_reply("TALK_TACOMA_BAR_PATRON", "What would it cost") != d.responses.end());
        CHECK(find_reply("TALK_SCAVENGER_MERC", "Do you come here") == d.responses.end());
        d.beta = &eddie;
        CHECK(find_reply("TALK_RANCH_CONSTRUCTION_2", "Lou told me") != d.responses.end());
    }

    SECTION("Marta's illness") {
        auto& marta = spawn_npc(player.bub_pos() + point(2, 0), "ranch_ill_1");
        auto& calvin = spawn_npc(player.bub_pos() + point(3, 0), "ranch_foreman");
        overmap.ter_set(target, oter_id("ranch_camp_62_north"));
        d.beta = &marta;
        const auto sickness = speak("TALK_RANCH_ILL_1_TACOMA", "Why haven't you");
        speak(sickness.c_str(), "I wasn't going");
        CHECK(player.get_active_missions().empty());
        speak(sickness.c_str(), "I'll ask around");
        const auto jobs = player.get_active_missions();
        REQUIRE(jobs.size() == 1);
        CHECK(jobs.front()->get_target() == target);
        d.beta = &calvin;
        CHECK(find_reply("TALK_RANCH_FOREMAN", "The receiving ledger") == d.responses.end());
        player.i_add(item::spawn("tacoma_grain_manifest"));
        const auto ledgers = speak("TALK_RANCH_FOREMAN", "The receiving ledger");
        const auto disclose = GENERATE("Tell everyone", "Tell the cooks");
        speak(ledgers.c_str(), disclose);
        CHECK(player.get_active_missions().empty());
        CHECK(player.charges_of(itype_id("FMCNote")) == 6);
        CHECK_FALSE(player.has_amount(itype_id("tacoma_grain_manifest"), 1));
        CHECK(calvin.has_amount(itype_id("tacoma_grain_manifest"), 1));
        CHECK(find_reply("TALK_RANCH_FOREMAN", "The receiving ledger") == d.responses.end());
        d.beta = &marta;
        CHECK(find_reply("TALK_RANCH_ILL_1_TACOMA", "Why haven't you") == d.responses.end());
    }

    SECTION("Eddie's brace") {
        auto& eddie = spawn_npc(player.bub_pos() + point(2, 0), "ranch_construction_2");
        overmap.ter_set(target, oter_id("ranch_camp_64_north"));
        d.beta = &eddie;
        const auto secret = speak("TALK_RANCH_CONSTRUCTION_2_EXPERIENCE", "Is there something");
        speak(secret.c_str(), "Mark it");
        const auto jobs = player.get_active_missions();
        REQUIRE(jobs.size() == 1);
        REQUIRE(jobs.front()->get_target() == target);
        jobs.front()->process();
        CHECK(jobs.front()->in_progress());
        player.setpos(player.bub_pos() + point(24, 0));
        REQUIRE(player.abs_omt_pos() == target);
        jobs.front()->process();
        CHECK_FALSE(jobs.front()->in_progress());
        const auto brace = speak("TALK_RANCH_CONSTRUCTION_2", "I went out");
        CHECK(find_reply(brace.c_str(), "We can seat") == d.responses.end());
        const auto help = GENERATE(false, true);
        if (help) { player.set_skill_level(skill_id("fabrication"), 2); }
        speak(brace.c_str(), help ? "We can seat" : "Tell Samir");
        CHECK(player.charges_of(itype_id("FMCNote")) == (help ? 3 : 2));
        CHECK(find_reply("TALK_RANCH_CONSTRUCTION_2", "I went out") == d.responses.end());
        CHECK(find_reply("TALK_RANCH_CONSTRUCTION_2", "Is the brace holding") != d.responses.end());
    }

    SECTION("Ruth's seed tin") {
        auto& ruth = spawn_npc(player.bub_pos() + point(2, 0), "ranch_farmer_1");
        overmap.ter_set(target, oter_id("keene_smallholding_north"));
        d.beta = &ruth;
        const auto offer = speak("TALK_RANCH_FARMER_1_GRANDFATHER", "Do you think");
        speak(offer.c_str(), "Show me on the map");
        const auto jobs = player.get_active_missions();
        REQUIRE(jobs.size() == 1);
        CHECK(jobs.front()->get_target() == target);
        CHECK(find_reply("TALK_RANCH_FARMER_1", "I found your grandfather") == d.responses.end());
        player.i_add(item::spawn("tacoma_keene_seeds"));
        const auto turn_in = speak("TALK_RANCH_FARMER_1", "I found your grandfather");
        const auto records = GENERATE(false, true);
        if (records) { player.i_add(item::spawn("tacoma_keene_records")); }
        speak(turn_in.c_str(), records ? "His planting book" : "Keep the tin");
        CHECK(player.get_active_missions().empty());
        CHECK_FALSE(player.has_amount(itype_id("tacoma_keene_seeds"), 1));
        CHECK_FALSE(player.has_amount(itype_id("tacoma_keene_records"), 1));
        CHECK(ruth.has_amount(itype_id("tacoma_keene_seeds"), 1));
        CHECK(ruth.has_amount(itype_id("tacoma_keene_records"), 1) == records);
        CHECK(player.charges_of(itype_id("tacoma_keene_bean_seed")) == 10);
        CHECK(find_reply("TALK_RANCH_FARMER_1_GRANDFATHER", "Do you think") == d.responses.end());
    }
    SECTION("Barton evidence can be reported with or without the survivor's account") {
        auto& rhea = spawn_npc(player.bub_pos() + point(2, 0), "ranch_scavenger_1");
        auto& lyle = spawn_npc(player.bub_pos() + point(3, 0), "tacoma_lyle");
        overmap.ter_set(regional_target, oter_id("tacoma_hoist_works_north"));
        d.beta = &rhea;
        CHECK(find_reply("TALK_RANCH_SCAVENGER_1_RISK", "Is somebody") == d.responses.end());
        player.set_value("npctalk_var_tacoma_depot_open", "yes");
        const auto offer = speak("TALK_RANCH_SCAVENGER_1_RISK", "Is somebody");
        speak(offer.c_str(), "Mark Barton");
        REQUIRE(player.get_active_missions().size() == 1);
        CHECK(player.get_active_missions().front()->get_target() == regional_target);
        CHECK(find_reply("TALK_RANCH_SCAVENGER_1", "I have the foreman's") == d.responses.end());
        player.i_add(item::spawn("tacoma_hoist_docket"));
        const auto confront = GENERATE(false, true);
        if (confront) {
            d.beta = &lyle;
            const auto statement = speak("TALK_TACOMA_LYLE", "Your note says");
            speak(statement.c_str(), "I'll tell her");
        }
        d.beta = &rhea;
        const auto report = speak("TALK_RANCH_SCAVENGER_1", "I have the foreman's");
        CHECK((find_reply(report.c_str(), "Let him give") != d.responses.end()) == confront);
        const auto trust = rhea.op_of_u.trust;
        speak(report.c_str(), confront ? "Let him give" : "File the docket");
        CHECK(player.get_active_missions().empty());
        CHECK(rhea.op_of_u.trust == trust + (confront ? 2 : 1));
        CHECK(player.amount_of(itype_id("tacoma_barton_goggles")) == 1);
        CHECK(find_reply("TALK_RANCH_SCAVENGER_1", "I have the foreman's") == d.responses.end());
    }

    SECTION("Calvin requires all three tallies before offering harvest terms") {
        auto& dale = spawn_npc(player.bub_pos() + point(2, 0), "ranch_farmer_2");
        auto& joan = spawn_npc(player.bub_pos() + point(3, 0), "ranch_crop_overseer");
        auto& calvin = spawn_npc(player.bub_pos() + point(4, 0), "ranch_foreman");
        auto& owen = spawn_npc(player.bub_pos() + point(5, 0), "evac_merchant");
        overmap.ter_set(target, oter_id("ranch_camp_67_north"));
        player.set_value("npctalk_var_tacoma_fields_prepared", "yes");
        d.beta = &dale;
        const auto complaint = speak("TALK_RANCH_FARMER_2_SHARES", "Has anything");
        speak(complaint.c_str(), "I'll ask Joan");
        d.beta = &joan;
        const auto field = speak("TALK_RANCH_CROP_OVERSEER", "Dale says");
        speak(field.c_str(), "I'll take a copy");
        d.beta = &calvin;
        const auto costs = speak("TALK_RANCH_FOREMAN", "Can I see what");
        speak(costs.c_str(), "I'll put that");
        CHECK(find_reply("TALK_RANCH_FOREMAN", "I can account") == d.responses.end());
        d.beta = &owen;
        const auto receipt = speak("TALK_EVAC_MERCHANT", "What does Tacoma owe");
        speak(receipt.c_str(), "I need a copy");
        d.beta = &calvin;
        const auto terms = speak("TALK_RANCH_FOREMAN", "I can account");
        const auto split = GENERATE(false, true);
        speak(terms.c_str(), split ? "Set aside one" : "Keep both");
        CHECK(find_reply("TALK_RANCH_FOREMAN", "I can account") == d.responses.end());
        d.beta = &dale;
        CHECK(find_reply("TALK_RANCH_FARMER_2", "How did that harvest") != d.responses.end());
    }

    SECTION("Owen restocks Tacoma staples only after the Alder agreement") {
        const auto restore_turn = restore_on_out_of_scope(calendar::turn);
        auto& joan = spawn_npc(player.bub_pos() + point(2, 0), "ranch_crop_overseer");
        auto& calvin = spawn_npc(player.bub_pos() + point(3, 0), "ranch_foreman");
        auto& inez = spawn_npc(player.bub_pos() + point(4, 0), "tacoma_gate_keeper");
        auto& owen = spawn_npc(player.bub_pos() + point(5, 0), "evac_merchant");
        overmap.ter_set(regional_target, oter_id("tacoma_weigh_station_north"));
        player.set_value("npctalk_var_tacoma_fields_prepared", "yes");
        owen.shop_restock();
        const auto wheat = itype_id("seed_wheat");
        CHECK(owen.charges_of(wheat) == 0);
        d.beta = &joan;
        const auto lead = speak("TALK_RANCH_CROP_OVERSEER", "Are the new rows");
        speak(lead.c_str(), "I'll ask Calvin");
        d.beta = &calvin;
        const auto offer = speak("TALK_RANCH_FOREMAN", "Joan says there is");
        speak(offer.c_str(), "Mark Alder");
        REQUIRE(player.get_active_missions().size() == 1);
        CHECK(player.get_active_missions().front()->get_target() == regional_target);
        d.beta = &owen;
        CHECK(find_reply("TALK_EVAC_MERCHANT", "Inez can open") == d.responses.end());
        d.beta = &inez;
        const auto terms = speak("TALK_TACOMA_ROUTE_KEEPER", "Tacoma wants");
        speak(terms.c_str(), "Tacoma can supply");
        d.beta = &owen;
        const auto agree = speak("TALK_EVAC_MERCHANT", "Inez can open");
        speak(agree.c_str(), "Confirm the trial");
        CHECK(player.get_active_missions().empty());
        CHECK(find_reply("TALK_EVAC_MERCHANT", "Inez can open") == d.responses.end());
        owen.shop_restock();
        CHECK(owen.charges_of(wheat) == 0);
        calendar::turn += 3_days * get_option<float>("RESTOCK_DELAY_MULT");
        owen.shop_restock();
        CHECK(owen.charges_of(wheat) == 8);
        CHECK(owen.has_amount(itype_id("crowbar"), 1));
        CHECK(joan.myclass == npc_class_id("NC_TACOMA_CROP_MERCHANT"));
    }
}
