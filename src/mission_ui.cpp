#include "avatar.h"
#include "calendar.h"
#include "color.h"
#include "faction.h"
#include "game.h" // IWYU pragma: associated
#include "item.h"
#include "mission.h"
#include "npc.h"
#include "overmap/omdata.h"
#include "overmap/overmapbuffer.h"
#include "string_formatter.h"
#include "string_utils.h"
#include "translations.h"
#include "ui/detail_list.h"
#include "ui/text_viewport.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
/// Describe only tiles the player has seen in this dimension.
auto known_mission_location(const tripoint_abs_omt& pos, const dimension_id& dimension)
    -> std::string {
    auto& buffer = get_overmapbuffer(dimension);
    if (!buffer.seen(pos)) { return {}; }
    return buffer.ter(pos)->get_name();
}

auto mission_details(const mission& job, const npc* giver) -> std::string {
    auto details = std::string();
    auto giver_location = std::string();
    if (giver) {
        details += string_format(_("Quest giver: %s"), giver->disp_name()) + "\n";
        if (const auto* fac = giver->get_faction()) {
            details += string_format(_("Faction: %s"), fac->name) + "\n";
        }
        giver_location = known_mission_location(giver->abs_omt_pos(), giver->get_dimension());
        if (!giver_location.empty()) {
            details += string_format(_("Quest giver location: %s"), giver_location) + "\n";
        }
    } else if (job.get_npc_id().is_valid()) {
        details += _("Quest giver: Unavailable") + std::string("\n");
    }

    auto objective = job.get_description();
    if (job.in_progress() && !job.get_type().stages.front().objective.mission_parameters
        && !job.get_type().description.empty()) {
        details += "\n" + job.get_type().description.translated() + "\n";
    }
    for (const auto& [count, id] : job.get_likely_rewards()) {
        objective =
            replace_all(objective, "<reward_count:" + id.str() + ">", std::to_string(count));
    }
    details += "\n" + text_viewport::section_heading(_("Objective")) + "\n"
             + (objective.empty() ? _("No objective details recorded.") : objective) + "\n";

    details += "\n" + text_viewport::section_heading(_("Reward")) + "\n";
    const auto& authored_reward = job.get_type().reward_description;
    if (!authored_reward.empty()) {
        details += authored_reward.translated() + "\n";
    } else {
        for (const auto& [count, id] : job.get_likely_rewards()) {
            details += string_format(_("%1$d %2$s"), count, item::nname(id, count)) + "\n";
        }
        if (job.get_likely_rewards().empty()) {
            details += _("No reward recorded.") + std::string("\n");
        }
    }
    if (const auto destination = job.get_objective_destination()) {
        // Legacy saves may only have the return marker after an objective was completed.
        if (!giver || giver->get_dimension() != job.get_target_dimension()
            || giver->abs_omt_pos() != *destination) {
            const auto location = known_mission_location(*destination, job.get_target_dimension());
            details += "\n" + text_viewport::section_heading(_("Destination")) + "\n";
            details += location.empty() ? _("Location undiscovered") : location;
            details += "\n";
        }
    }
    if (giver) {
        details +=
            "\n" + text_viewport::section_heading(_("Return to")) + "\n" + giver->disp_name();
        if (!giver_location.empty()) { details += string_format(_(" (%s)"), giver_location); }
        details += "\n";
    }
    return details;
}
} // namespace

auto game::list_missions() -> void {
    constexpr int active = 0;
    constexpr int completed = 1;
    constexpr int failed = 2;
    const auto active_missions = u.get_active_missions();
    const auto entries_for = [&](const std::vector<mission*>& missions, bool can_track) {
        std::vector<detail_list::entry> entries;
        for (auto* miss : missions) {
            const auto* giver =
                miss->get_npc_id().is_valid() ? find_npc(miss->get_npc_id()) : nullptr;
            auto details = mission_details(*miss, giver);
            if (miss->has_deadline()) {
                const auto deadline = miss->get_deadline();
                details += "\n" + string_format(_("Deadline: %s"), to_string(deadline));
                if (can_track) {
                    const auto remaining = deadline - calendar::turn;
                    const auto remaining_time =
                        remaining <= 0_turns ? _("None!")
                        : u.has_watch()
                            ? to_string(remaining)
                            : to_string_approx(remaining);
                    details += "\n" + string_format(_("Time remaining: %s"), remaining_time);
                }
            }
            const bool tracked = u.get_active_mission() == miss;
            const auto name = miss->name();
            entries.push_back(
                {miss->get_id(), tracked ? "* " + name : name,
                 tracked ? string_format(_("%s (tracked)"), name) : name, std::move(details), false,
                 tracked ? c_light_green : c_white});
        }
        return entries;
    };
    detail_list menu(
        _("Missions"), "MISSIONS",
        {{{active, _("Active")},
          _("You have no active missions."),
          entries_for(active_missions, true)},
         {{completed, _("Completed")},
          _("You haven't completed any missions."),
          entries_for(u.get_completed_missions(), false)},
         {{failed, _("Failed")},
          _("You haven't failed any missions."),
          entries_for(u.get_failed_missions(), false)}},
        {.directional_tabs = true});
    menu.add_action(
        {"CONFIRM", to_translation("Track"), [](std::optional<int>) { return true; },
         [&](std::optional<int> id) { return menu.active_tab() == active && id.has_value(); }});
    const auto result = menu.run();
    if (result.action == "CONFIRM" && result.entry_id) {
        const auto found = std::ranges::find(active_missions, *result.entry_id, &mission::get_id);
        if (found != active_missions.end()) { u.set_active_mission(**found); }
    }
}
