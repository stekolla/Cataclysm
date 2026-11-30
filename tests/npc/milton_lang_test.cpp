#include "../catch/catch.hpp"
#include "../state_helpers.h"
#include "avatar.h"
#include "cata_utility.h"
#include "dialogue.h"
#include "faction.h"
#include "mission.h"
#include "npc.h"
#include "type_id.h"

#include <algorithm>

/// Check Milton's dialogue before and after the Back Bay turn-in, and after accepting the pen job.
TEST_CASE("milton_offers_incident_reports_after_back_bay", "[npc_talk][mission]") {
    get_faction_manager().create_if_needed();
    auto milton = npc();
    milton.load_npc_template(string_id<npc_template>("evac_security_chief"));
    const auto remove_milton = on_out_of_scope([&milton] {
        if (auto* faction = milton.get_faction()) { faction->remove_member(milton.getID()); }
    });

    auto player = avatar();
    auto d = dialogue();
    d.alpha = &player;
    d.beta = &milton;
    const auto has_pen_offer = [&]() {
        d.gen_responses(talk_topic(milton.chatbin.first_topic));
        return std::ranges::any_of(d.responses, [](const auto& response) {
            return response.success.next_topic.id == "TALK_EVAC_SECURITY_INCIDENT_REPORTS";
        });
    };

    CHECK_FALSE(has_pen_offer());
    player.set_value("npctalk_var_mission_flag_FMShopkeep_Mission1", "yes");
    CHECK(has_pen_offer());
    player.set_value("npctalk_var_evac_security_incident_reports_accepted", "yes");
    CHECK_FALSE(has_pen_offer());
}
