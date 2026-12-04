#include "../../src/map/map.h"
#include "../../src/overmap/overmapbuffer.h"
#include "../catch/catch.hpp"
#include "../dialogue_test_helpers.h"
#include "../merchant_helpers.h"
#include "../player_helpers.h"
#include "../state_helpers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_id.h"
#include "coordinates.h"
#include "dialogue.h"
#include "faction.h"
#include "fluid_grid.h"
#include "item.h"
#include "mission.h"
#include "npc.h"
#include "npctalk.h"
#include "options.h"
#include "type_id.h"

#include <algorithm>
#include <utility>
#include <vector>

/// Trade on first arrival, then take Joan's fertilizer and greenhouse projects once the
/// fields are prepared, without completing any of Calvin's later projects.
TEST_CASE("tacoma_crop_overseer_offers_independent_work", "[integration][npc][mission][tacoma]") {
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
    const auto npc_id = get_map().place_npc(
        player.bub_pos() + point_rel_ms(1, 0), string_id<npc_template>("ranch_crop_overseer"));
    auto* overseer = load_npc_for_test(npc_id);
    REQUIRE(overseer != nullptr);

    auto d = dialogue();
    d.alpha = &player;
    d.beta = overseer;
    const auto greeting = talk_topic("TALK_RANCH_CROP_OVERSEER");
    const auto offer = talk_topic("TALK_MISSION_LIST");
    const auto find_response = [&](const auto& next) {
        return std::ranges::find_if(d.responses, [&](const auto& reply) {
            return reply.success.next_topic.id == next.id;
        });
    };
    d.gen_responses(greeting);
    CHECK(find_response(greeting) != d.responses.end());
    CHECK(find_response(offer) == d.responses.end());
    player.set_value("npctalk_var_tacoma_fields_prepared", "yes");
    d.gen_responses(greeting);
    REQUIRE(find_response(offer) != d.responses.end());
    d.add_topic(offer.id);
    REQUIRE(d.topic_stack.back().id == "TALK_MISSION_OFFER");
    d.gen_responses(d.topic_stack.back());
    const auto accept = find_response(talk_topic("TALK_MISSION_ACCEPTED"));
    REQUIRE(accept != d.responses.end());
    accept->success.apply(d);
    const auto jobs = player.get_active_missions();
    REQUIRE(jobs.size() == 1);
    auto* job = jobs.front();
    CHECK(job->get_type().id == mission_type_id("MISSION_TACOMA_IMPROVE_FIELDS"));
    d.gen_responses(greeting);
    CHECK(find_response(offer) == d.responses.end());

    const auto add_fertilizer = [&](const int amount) {
        auto jug = item::spawn("jug_plastic");
        jug->put_in(item::spawn("fertilizer_liquid", calendar::turn, amount));
        player.i_add(std::move(jug));
        player.invalidate_crafting_inventory();
    };
    add_fertilizer(29);
    CHECK_FALSE(job->is_complete(npc_id));
    add_fertilizer(1);
    REQUIRE(job->is_complete(npc_id));

    auto& overmap = ACTIVE_OVERMAP_BUFFER;
    const auto fields = player.abs_omt_pos();
    const auto barn = fields + point_rel_omt(1, 0);
    const auto greenhouse = fields + point_rel_omt(0, 1);
    const auto roof = greenhouse + tripoint_rel_omt(0, 0, 1);
    const auto previous_fields = overmap.ter(fields);
    const auto previous_barn = overmap.ter(barn);
    const auto previous_greenhouse = overmap.ter(greenhouse);
    const auto previous_roof = overmap.ter(roof);
    auto previous_visibility = std::vector<std::pair<tripoint_abs_omt, bool>>();
    for (auto z = 0; z <= 1; ++z) {
        for (auto y = -1; y <= 2; ++y) {
            for (auto x = -1; x <= 2; ++x) {
                const auto tile = fields + tripoint_rel_omt(x, y, z);
                previous_visibility.emplace_back(tile, overmap.seen(tile));
            }
        }
    }
    const auto restore_overmap = on_out_of_scope([&] {
        overmap.ter_set(fields, previous_fields);
        overmap.ter_set(barn, previous_barn);
        overmap.ter_set(greenhouse, previous_greenhouse);
        overmap.ter_set(roof, previous_roof);
        for (const auto& [tile, seen] : previous_visibility) { overmap.set_seen(tile, seen); }
    });
    overmap.ter_set(fields, oter_id("ranch_camp_65_north"));
    overmap.ter_set(barn, oter_id("ranch_camp_66_north"));
    overmap.ter_set(greenhouse, oter_id("ranch_camp_52_north"));
    overmap.ter_set(roof, oter_id("ranch_camp_52_z1_north"));

    const auto wheat = itype_id("seed_wheat");
    overseer->shop_restock();
    const auto original_stock = commercial_count(*overseer, wheat);
    REQUIRE(original_stock >= 24);
    job->wrap_up();
    CHECK_FALSE(job->in_progress());
    CHECK(player.charges_of(itype_id("fertilizer_liquid")) == 0);
    CHECK(player.charges_of(itype_id("FMCNote")) == 5);
    CHECK(overseer->myclass == npc_class_id("NC_TACOMA_CROP_MERCHANT_EXPANDED"));
    overseer->shop_restock();
    CHECK(commercial_count(*overseer, wheat) == original_stock);
    calendar::turn += 3_days * get_option<float>("RESTOCK_DELAY_MULT");
    overseer->shop_restock();
    CHECK(commercial_count(*overseer, wheat) >= 56);
    const auto tomato = itype_id("tomato");
    CHECK(commercial_count(*overseer, tomato) == 0);
    talk_function::clear_mission(*overseer);
    REQUIRE(overseer->chatbin.missions.size() == 1);
    auto* greenhouse_job = overseer->chatbin.missions.front();
    REQUIRE(greenhouse_job->get_type().id == mission_type_id("MISSION_TACOMA_BUILD_GREENHOUSE"));
    overseer->chatbin.mission_selected = greenhouse_job;
    talk_function::assign_mission(*overseer);
    for (auto i = 0; i < 29; ++i) { player.i_add(item::spawn("glass_sheet")); }
    player.invalidate_crafting_inventory();
    CHECK_FALSE(greenhouse_job->is_complete(npc_id));
    player.i_add(item::spawn("glass_sheet"));
    player.invalidate_crafting_inventory();
    REQUIRE(greenhouse_job->is_complete(npc_id));
    greenhouse_job->wrap_up();
    greenhouse_job->wrap_up();
    CHECK(player.charges_of(itype_id("FMCNote")) == 21);
    CHECK_FALSE(player.has_amount(itype_id("glass_sheet"), 1));
    overseer->shop_restock();
    CHECK(commercial_count(*overseer, tomato) == 0);
    calendar::turn += 3_days * get_option<float>("RESTOCK_DELAY_MULT");
    overseer->shop_restock();
    CHECK(commercial_count(*overseer, tomato) >= 2);
    CHECK(commercial_count(*overseer, wheat) >= 56);
    talk_function::clear_mission(*overseer);
    d.gen_responses(greeting);
    CHECK(find_response(offer) == d.responses.end());
}
