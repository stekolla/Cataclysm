#include "../src/map/map.h"
#include "../src/overmap/overmapbuffer.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "dialogue_test_helpers.h"
#include "faction.h"
#include "game.h"
#include "inventory.h"
#include "item.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "player_helpers.h"
#include "state_helpers.h"
#include "type_id.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

auto find_authored_reply(dialogue& d, std::string_view menu, std::string_view text)
    -> const talk_response* {
    d.gen_responses(talk_topic(std::string(menu)));
    const auto response = std::ranges::find_if(d.responses, [&](const auto& response) {
        return response.reply && response.truetext.translated() == text;
    });
    return response == d.responses.end() ? nullptr : &*response;
}

auto authored_reply_line(dialogue& d, std::string_view menu, std::string_view text) -> std::string {
    const auto response = find_authored_reply(d, menu, text);
    REQUIRE(response);
    return (*response->reply)(d);
}

} // namespace

/// Spawn each staff member to verify their fixed name and the mission chain in their work menu.
TEST_CASE("refugee_center_staff_offer_their_own_work", "[npc_talk][mission]") {
    struct staff_missions {
        const char* npc_id;
        const char* name;
        const char* first_offer;
        mission_type_id follow_up = mission_type_id::NULL_ID();
        const char* side_offer = nullptr;
        mission_type_id final_offer = mission_type_id::NULL_ID();
    };
    const auto expected = GENERATE(
        staff_missions{
            .npc_id = "evac_merchant",
            .name = "Owen Mercer, Merchant",
            .first_offer = "MISSION_FREE_MERCHANTS_EVAC_2",
            .follow_up = mission_type_id("MISSION_FREE_MERCHANTS_EVAC_3")},
        staff_missions{
            .npc_id = "evac_broker",
            .name = "Ruth Calder, Quartermaster",
            .first_offer = "MISSION_BROKER_CANNING_POT",
            .follow_up = mission_type_id("MISSION_FREE_MERCHANTS_EVAC_5"),
            .side_offer = "MISSION_BROKER_COFFEE",
            .final_offer = mission_type_id("MISSION_BROKER_1")},
        staff_missions{
            .npc_id = "evac_security_chief",
            .name = "Milton Lang, Security Chief",
            .first_offer = "MISSION_FREE_MERCHANTS_EVAC_1",
            .follow_up = mission_type_id("MISSION_EVAC_SECURITY_RADIO_CHECK"),
            .final_offer = mission_type_id("MISSION_EVAC_SECURITY_APPROACH")},
        staff_missions{
            .npc_id = "evac_maintenance_lead",
            .name = "Mara Velez, Maintenance Lead",
            .first_offer = "MISSION_EVAC_MAINTENANCE_SUPPLIES",
            .follow_up = mission_type_id("MISSION_EVAC_MAINTENANCE_PUMP"),
            .side_offer = "MISSION_EVAC_MAINTENANCE_KETTLE",
            .final_offer = mission_type_id("MISSION_FREE_MERCHANTS_EVAC_4")});
    CAPTURE(expected.npc_id);
    g->faction_manager_ptr->create_if_needed();
    auto staff = npc();
    staff.load_npc_template(string_id<npc_template>(expected.npc_id));
    const auto remove_staff = on_out_of_scope([&staff] {
        if (auto* staff_faction = staff.get_faction()) {
            staff_faction->remove_member(staff.getID());
        }
    });

    auto d = dialogue();
    auto speaker = avatar();
    CHECK(staff.name == expected.name);
    d.alpha = &speaker;
    d.beta = &staff;
    const auto root = talk_topic(staff.chatbin.first_topic);
    if (root.id == "TALK_EVAC_MERCHANT") {
        auto window = dialogue_window();
        d.add_topic(root);
        d.initialize_navigation(0);
        d.prepare_responses(window, root, true);
        REQUIRE(d.responses.size() == 1);
        const auto intro = d.responses.front().create_option_line(d, 'a');
        REQUIRE(d.select_response(window, root, 0, intro.text).action == dialogue_action::stay);
        d.prepare_responses(window, root, false);
    } else {
        d.gen_responses(root);
    }
    REQUIRE(std::ranges::any_of(d.responses, [](const auto& response) {
        return response.success.next_topic.id == "TALK_MISSION_LIST";
    }));

    REQUIRE(staff.chatbin.missions.size() == (expected.side_offer == nullptr ? 1 : 2));
    d.add_topic("TALK_MISSION_LIST");
    if (expected.side_offer == nullptr) {
        REQUIRE(d.topic_stack.back().id == "TALK_MISSION_OFFER");
        const auto* offered = staff.chatbin.mission_selected;
        REQUIRE(offered != nullptr);
        CHECK(offered->get_type().id == mission_type_id(expected.first_offer));
        CHECK(offered->get_follow_up() == expected.follow_up);
        CHECK_FALSE(offered->is_assigned());
        CHECK(d.dynamic_line(d.topic_stack.back())
              == offered->dialogue_for_topic("TALK_MISSION_OFFER"));
    } else {
        REQUIRE(d.topic_stack.back().id == "TALK_MISSION_LIST");
    }
    d.gen_responses(d.topic_stack.back());
    const auto check_offer = [&](const auto& id, const auto& follow_up) {
        const auto response = std::ranges::find_if(d.responses, [&](const auto& candidate) {
            return candidate.mission_selected != nullptr
                && candidate.mission_selected->get_type().id == id;
        });
        REQUIRE(response != d.responses.end());
        const auto& offered = *response->mission_selected;
        CHECK(offered.get_npc_id() == staff.getID());
        CHECK(offered.get_follow_up() == follow_up);
    };
    if (expected.side_offer != nullptr) {
        check_offer(mission_type_id(expected.first_offer), expected.follow_up);
        check_offer(mission_type_id(expected.side_offer), mission_type_id::NULL_ID());
    }
    if (!expected.final_offer.is_null()) {
        REQUIRE(expected.follow_up.is_valid());
        REQUIRE(expected.final_offer.is_valid());
        CHECK(expected.follow_up->follow_up == expected.final_offer);
        CHECK(expected.final_offer->follow_up.is_null());
    }
}

/// Deliver the actual supplies and collect explicit rewards through each refugee's mission chain.
TEST_CASE("refugee_center_supply_mission_rewards", "[npc_talk][refugee_center]") {
    struct delivery {
        const char* mission_id;
        const char* item_id;
        int quantity;
        int reward;
    };
    const auto npc_id = GENERATE(
        "refugee_JennyForcette", "refugee_UyenTran", "refugee_DracoDune", "refugee_FatimaalJadir",
        "refugee_VanessaToby", "refugee_DanaNunez", "refugee_BorisBorichenko");
    const auto name = std::string_view(npc_id);
    auto jobs = std::vector<delivery>();
    if (name == "refugee_JennyForcette") {
        jobs =
            {{.mission_id = "MISSION_REFUGEE_Jenny_GET_MOTOR",
              .item_id = "motor",
              .quantity = 1,
              .reward = 4},
             {.mission_id = "MISSION_REFUGEE_Jenny_GET_TANK",
              .item_id = "metal_tank",
              .quantity = 1,
              .reward = 5}};
    } else if (name == "refugee_UyenTran") {
        jobs = {
            {.mission_id = "MISSION_REFUGEE_Uyen_1",
             .item_id = "disinfectant",
             .quantity = 50,
             .reward = 8},
            {.mission_id = "MISSION_REFUGEE_Uyen_2",
             .item_id = "bandages",
             .quantity = 30,
             .reward = 7},
            {.mission_id = "MISSION_REFUGEE_Uyen_3",
             .item_id = "prozac",
             .quantity = 60,
             .reward = 5}};
    } else if (name == "refugee_DracoDune") {
        jobs = {
            {.mission_id = "MISSION_REFUGEE_Draco_GET_GUITAR",
             .item_id = "acoustic_guitar",
             .quantity = 1,
             .reward = 0}};
    } else if (name == "refugee_FatimaalJadir") {
        jobs = {
            {.mission_id = "MISSION_REFUGEE_Fatima_1",
             .item_id = "holybook_quran",
             .quantity = 1,
             .reward = 5}};
    } else if (name == "refugee_DanaNunez") {
        jobs = {
            {.mission_id = "MISSION_REFUGEE_Dana_Sourdough",
             .item_id = "landough_calrisean",
             .quantity = 1,
             .reward = 0}};
    } else if (name == "refugee_BorisBorichenko") {
        jobs = {
            {.mission_id = "MISSION_REFUGEE_Boris_CLEANUP",
             .item_id = "",
             .quantity = 0,
             .reward = 5},
            {.mission_id = "MISSION_REFUGEE_Boris_WORKSPACE",
             .item_id = "circsaw_off",
             .quantity = 1,
             .reward = 5},
            {.mission_id = "MISSION_REFUGEE_Boris_LAPTOP",
             .item_id = "laptop_boris",
             .quantity = 1,
             .reward = 5}};
    } else {
        jobs = {
            {.mission_id = "MISSION_REFUGEE_Vanessa_1",
             .item_id = "survivor_hairtrimmer",
             .quantity = 1,
             .reward = 0}};
    }

    auto& u = get_avatar();
    auto previous_avatar = avatar();
    std::swap(u, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(u, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    u.setID(g->assign_npc_id(), true);
    g->faction_manager_ptr->create_if_needed();
    const auto giver_id =
        get_map().place_npc(u.bub_pos() + point(5, 0), string_id<npc_template>(npc_id), true);
    g->load_npcs();
    auto* giver = g->find_npc(giver_id);
    REQUIRE(giver != nullptr);
    auto* faction = giver->get_faction();
    REQUIRE(faction != nullptr);
    const auto restore_likes = restore_on_out_of_scope(faction->likes_u);
    const auto restore_respect = restore_on_out_of_scope(faction->respects_u);
    const auto restore_power = restore_on_out_of_scope(faction->power);
    auto d = dialogue();
    d.alpha = &u;
    d.beta = giver;
    const auto merch = itype_id("FMCNote");

    const auto find_response = [&](const auto& next) {
        return std::ranges::find_if(d.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == next;
        });
    };
    if (name == "refugee_BorisBorichenko") {
        const auto work = talk_topic("TALK_REFUGEE_Boris_Work1");
        const auto next = "TALK_REFUGEE_Boris_Work2";
        d.gen_responses(work);
        CHECK(find_response(next) == d.responses.end());
        u.set_value("npctalk_var_mission_flag_FMShopkeep_Mission1", "yes");
        d.gen_responses(work);
        CHECK(find_response(next) != d.responses.end());
    }

    for (const auto& delivery : jobs) {
        CAPTURE(delivery.mission_id);
        REQUIRE(giver->chatbin.missions.size() == 1);
        auto* job = giver->chatbin.missions.front();
        REQUIRE(job->get_type().id == mission_type_id(delivery.mission_id));
        giver->chatbin.mission_selected = job;
        // Item placement quests need a known target outside the crafting inventory radius.
        const auto target = u.abs_omt_pos() + point_rel_omt(6, 0);
        const auto previous_terrain = ACTIVE_OVERMAP_BUFFER.ter(target);
        const auto restore_terrain = on_out_of_scope([&] {
            ACTIVE_OVERMAP_BUFFER.ter_set(target, previous_terrain);
        });
        if (std::string_view(delivery.item_id) == "landough_calrisean") {
            ACTIVE_OVERMAP_BUFFER.ter_set(target, oter_id("bakery_north"));
        } else if (std::string_view(delivery.item_id) == "laptop_boris") {
            ACTIVE_OVERMAP_BUFFER.ter_set(target, oter_id("shelter_2_vandal_north"));
        }
        talk_function::assign_mission(*giver);
        CHECK_FALSE(job->is_complete(giver_id));
        if (delivery.quantity == 0) {
            const auto recruit =
                [&](const auto& menu, const auto& accept, const auto& recruit_npc) {
                    auto volunteer = npc();
                    volunteer.load_npc_template(string_id<npc_template>(recruit_npc));
                    const auto restore_talker = on_out_of_scope([&] {
                        d.beta = giver;
                        if (auto* volunteer_faction = volunteer.get_faction()) {
                            volunteer_faction->remove_member(volunteer.getID());
                        }
                    });
                    d.beta = &volunteer;
                    d.gen_responses(talk_topic(menu));
                    const auto reply = find_response(accept);
                    REQUIRE(reply != d.responses.end());
                    CHECK(reply->success.apply(d).id == accept);
                    d.apply_speaker_effects(talk_topic(accept));
                    d.gen_responses(talk_topic(menu));
                    CHECK(find_response(accept) == d.responses.end());
                };
            recruit("TALK_REFUGEE_Aleesha_1_firstmeet", "TALK_REFUGEE_Accept_Boris_Mission_1",
                    "refugee_AleeshaSeward");
            recruit("TALK_REFUGEE_Garry_1_firstmeet", "TALK_REFUGEE_Accept_Boris_Mission_1",
                    "refugee_GarryVilleneuve");
            recruit("TALK_OLD_GUARD_REP", "TALK_OLD_GUARD_REP_Accept_Boris_Mission_1",
                    "old_guard_rep");
            CHECK_FALSE(job->is_complete(giver_id));

            auto merchant = npc();
            merchant.load_npc_template(string_id<npc_template>("evac_merchant"));
            const auto restore_talker = on_out_of_scope([&] {
                d.beta = giver;
                if (auto* merchant_faction = merchant.get_faction()) {
                    merchant_faction->remove_member(merchant.getID());
                }
            });
            d.beta = &merchant;
            const auto offer = "TALK_EVAC_MERCHANT_Boris_Mission_1";
            const auto merchant_menu = talk_topic("TALK_EVAC_MERCHANT");
            d.gen_responses(merchant_menu);
            CHECK(find_response(offer) == d.responses.end());
            const auto introduction = std::ranges::find_if(d.responses, [](const auto& reply) {
                return reply.truetext.translated() == "I heard this was a refugee center.";
            });
            REQUIRE(introduction != d.responses.end());
            introduction->success.apply(d);
            d.gen_responses(merchant_menu);
            REQUIRE(find_response(offer) != d.responses.end());
            d.apply_speaker_effects(talk_topic(offer));
            d.gen_responses(talk_topic(offer));
            const auto decline = find_response("TALK_NONE");
            REQUIRE(decline != d.responses.end());
            CHECK(decline->success.apply(d).id == "TALK_NONE");
            d.gen_responses(merchant_menu);
            CHECK(find_response(offer) != d.responses.end());
            u.i_add(item::spawn(merch, calendar::turn, 5));
            d.gen_responses(talk_topic(offer));
            const auto hire = find_response("TALK_EVAC_MERCHANT_Boris_Mission_1b");
            REQUIRE(hire != d.responses.end());
            const auto before_payment = u.charges_of(merch);
            CHECK(hire->success.apply(d).id == "TALK_EVAC_MERCHANT_Boris_Mission_1b");
            CHECK(u.charges_of(merch) == before_payment - 5);
            d.gen_responses(merchant_menu);
            CHECK(find_response(offer) == d.responses.end());
        } else {
            const auto supply = itype_id(delivery.item_id);
            REQUIRE(supply.is_valid());
            if (item::count_by_charges(supply)) {
                u.i_add(item::spawn(supply, calendar::turn, delivery.quantity));
            } else {
                REQUIRE(delivery.quantity == 1);
                u.i_add(item::spawn(supply));
            }
        }
        u.invalidate_crafting_inventory();
        REQUIRE(job->is_complete(giver_id));
        const auto before = u.charges_of(merch);
        d.gen_responses(talk_topic("TALK_MISSION_INQUIRE"));
        const auto report = std::ranges::find_if(d.responses, [](const auto& reply) {
            return reply.success.next_topic.id == "TALK_MISSION_SUCCESS";
        });
        REQUIRE(report != d.responses.end());
        CHECK(report->success.apply(d).id == "TALK_MISSION_SUCCESS");
        talk_function::mission_success(*giver);
        CHECK(u.charges_of(merch) == before + delivery.reward);
        CHECK_FALSE(job->in_progress());
        CHECK_FALSE(job->has_generic_rewards());
        d.gen_responses(talk_topic("TALK_MISSION_SUCCESS"));
        REQUIRE(d.responses.size() == 1);
        CHECK(d.responses.front().success.apply(d).id == "TALK_NONE");

        if (name == "refugee_DanaNunez") {
            const auto revival = efftype_id("dana_sourdough_revival");
            CHECK(giver->get_effect(revival).get_duration() == 14_days);
        }
        if (name == "refugee_JennyForcette") {
            const auto project_line = [&] {
                return authored_reply_line(
                    d, "TALK_REFUGEE_JENNY_Project1", "Tell me more about your project.");
            };
            const auto project = project_line();
            if (delivery.reward == 4) {
                CHECK(project.find("still need a 60-liter metal tank") != std::string::npos);
            } else {
                CHECK(project.find("start building a prototype") != std::string::npos);
                u.remove_value("npctalk_var_mission_completed_Jenny_mission_3");
                CHECK(project_line() == project);
            }
        }
    }
    CHECK(giver->chatbin.missions.empty());

    if (name == "refugee_UyenTran") {
        d.gen_responses(talk_topic("TALK_REFUGEE_Uyen_Background"));
        REQUIRE(find_response("TALK_REFUGEE_Uyen_Teach") != d.responses.end());
        d.apply_speaker_effects(talk_topic("TALK_REFUGEE_Uyen_Teach"));
        d.gen_responses(talk_topic("TALK_REFUGEE_Uyen_Teach"));
        CHECK(find_response("TALK_TRAIN") != d.responses.end());
    } else if (name == "refugee_DracoDune") {
        CHECK(d.dynamic_line(talk_topic("TALK_REFUGEE_Draco_7")).find("patron of the arts")
              != std::string::npos);
        const auto joint = itype_id("joint");
        for (auto i = 0; i < 5; ++i) { u.i_add(item::spawn(joint)); }
        const auto trading = talk_topic("TALK_REFUGEE_Draco_10_approve");
        const auto sold = "TALK_REFUGEE_Draco_10_sold";
        d.gen_responses(trading);
        const auto sale = find_response(sold);
        REQUIRE(sale != d.responses.end());
        CHECK(sale->success.apply(d).id == sold);
        CHECK(u.charges_of(merch) == 6);
        CHECK_FALSE(u.has_amount(joint, 1));
        d.gen_responses(trading);
        CHECK(find_response(sold) == d.responses.end());
    } else if (name == "refugee_VanessaToby") {
        d.gen_responses(talk_topic("TALK_REFUGEE_Vanessa_1_firstmeet"));
        CHECK(find_response("TALK_REFUGEE_Vanessa_Haircut") != d.responses.end());
        const auto services = talk_topic("TALK_REFUGEE_Vanessa_Haircut");
        d.gen_responses(services);
        CHECK(std::ranges::any_of(d.responses, [](const auto& reply) {
            return reply.truetext.translated().find("owe me a free haircut") != std::string::npos;
        }));
        u.i_add(item::spawn(merch, calendar::turn, 6));
        d.gen_responses(services);
        for (const auto* option : {"Please give me a haircut.", "Please give me a shave."}) {
            CHECK(std::ranges::any_of(d.responses, [&](const auto& reply) {
                return reply.truetext.translated() == option;
            }));
        }
    }
}

/// Generate conversations on both sides of staff milestones to verify the new options and lines.
TEST_CASE("refugee_center_milestone_dialogue", "[npc_talk][refugee_center]") {
    auto& u = get_avatar();
    auto previous_avatar = avatar();
    std::swap(u, previous_avatar);
    const auto restore_avatar = on_out_of_scope([&] { std::swap(u, previous_avatar); });
    clear_all_state();
    const auto cleanup = on_out_of_scope([] { clear_all_state(); });
    auto d = dialogue();
    dialogue_test_helpers::prep_test(d);

    const auto has_option = [&](const auto& menu, const auto& next) {
        d.gen_responses(talk_topic(menu));
        return std::ranges::any_of(d.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == next;
        });
    };
    const auto dana = "TALK_REFUGEE_Dana_1";
    const auto situation = "TALK_REFUGEE_Dana_Situation";
    const auto project = "TALK_REFUGEE_JENNY_Project1";
    const auto solar = "Does Mara's solar setup help with your project?";
    CHECK_FALSE(has_option(dana, situation));
    CHECK_FALSE(find_authored_reply(d, project, solar));
    u.set_value("npctalk_var_mission_flag_FMShopkeep_Mission5", "yes");
    u.set_value("npctalk_var_mission_flag_FMShopkeep_Mission4", "yes");
    CHECK(has_option(dana, situation));
    CHECK(find_authored_reply(d, situation, "How's Ruth's food storage coming along?"));
    CHECK(find_authored_reply(d, project, solar));

    const auto uyen = "TALK_REFUGEE_Uyen_1";
    const auto garry = "TALK_REFUGEE_Garry_1_firstmeet";
    const auto stan = "TALK_REFUGEE_Stan_1_firstmeet";
    const auto situation_line = [&](std::string_view menu) {
        return authored_reply_line(d, menu, "How are things here?");
    };
    const auto security = talk_topic("TALK_EVAC_SECURITY_CHIEF");
    CHECK(situation_line(uyen).find("water pressure") == std::string::npos);
    CHECK(situation_line(garry).find("workshop") == std::string::npos);
    CHECK(situation_line(stan).find("workshop") == std::string::npos);
    u.set_value("npctalk_var_met_milton_lang", "yes");
    CHECK(d.dynamic_line(security).find("approach has been quieter lately") == std::string::npos);
    u.set_value("npctalk_var_mission_flag_evac_maintenance_pump", "yes");
    u.set_value("npctalk_var_mission_completed_Boris_mission_2", "yes");
    u.set_value("npctalk_var_mission_flag_evac_security_approach", "yes");
    CHECK(situation_line(uyen).find("water pressure") != std::string::npos);
    CHECK(situation_line(garry).find("workshop") != std::string::npos);
    CHECK(situation_line(stan).find("workshop") != std::string::npos);
    CHECK(d.dynamic_line(security).find("approach has been quieter lately") != std::string::npos);
}

/// Ask a generic guard for work to check that their referral names all four staff members.
TEST_CASE("refugee_center_guards_direct_players_to_staff", "[npc_talk]") {
    g->faction_manager_ptr->create_if_needed();
    auto guard = npc();
    guard.load_npc_template(string_id<npc_template>("guard"));
    const auto remove_guard = on_out_of_scope([&guard] {
        if (auto* guard_faction = guard.get_faction()) {
            guard_faction->remove_member(guard.getID());
        }
    });

    auto d = dialogue();
    d.alpha = &get_avatar();
    d.beta = &guard;
    d.gen_responses(talk_topic(guard.chatbin.first_topic));
    const auto referral = std::ranges::find_if(d.responses, [](const auto& response) {
        return response.truetext.translated() == "Who should I talk to if I'm looking for work?";
    });
    REQUIRE(referral != d.responses.end());
    REQUIRE(referral->reply);
    const auto directions = (*referral->reply)(d);
    CHECK(directions.contains("Owen"));
    CHECK(directions.contains("Ruth"));
    CHECK(directions.contains("Milton"));
    CHECK(directions.contains("Mara"));
}
