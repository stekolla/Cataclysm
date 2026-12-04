#include "avatar.h"
#include "avatar_action.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "color.h"
#include "combat_constants.h"
#include "coordinates.h"
#include "creature.h"
#include "cursesport.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "game_ui.h"
#include "input.h"
#include "item.h"
#include "item_category.h"
#include "item_stack.h"
#include "line.h"
#include "map/map.h"
#include "map_item_stack.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "panels.h"
#include "pathfinding.h"
#include "point.h"
#include "rot.h"
#include "safemode_ui.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "translations.h"
#include "travel/travel_destination.h"
#include "type_id.h"
#include "ui/look_around.h"
#include "ui/nearby_browser_state.h"
#include "ui/terrain_overlay.h"
#include "ui_manager.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"
#include "vehicle/vpart_position.h"
#include "vehicle/vpart_range.h"

#include <algorithm>
#include <climits>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

const trait_id trait_INATTENTIVE("INATTENTIVE");

auto find_nearby_items(const avatar& u, map& m, int iRadius) -> std::vector<map_item_stack> {
    std::map<std::string, map_item_stack> temp_items;
    std::vector<map_item_stack> ret;
    std::vector<std::string> item_order;

    if (u.is_blind() && u.clairvoyance() < 1) { return ret; }

    const auto process_z = [&](const int z) {
        if (z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT) { return; }
        for (auto& points_p_it :
             closest_points_first<tripoint_bub_ms>({u.bub_pos().xy(), z}, iRadius)) {
            if (points_p_it.y() >= u.bub_pos().y() - iRadius
                && points_p_it.y() <= u.bub_pos().y() + iRadius && u.sees(points_p_it)
                && m.sees_some_items(points_p_it, u)) {

                for (auto& elem : m.i_at(points_p_it)) {
                    const std::string name = elem->tname();
                    const tripoint_rel_ms relative_pos = points_p_it - u.bub_pos();

                    if (std::find(item_order.begin(), item_order.end(), name) == item_order.end()) {
                        item_order.push_back(name);
                        temp_items[name] = map_item_stack(elem, relative_pos);
                    } else {
                        temp_items[name].add_at_pos(elem, relative_pos);
                    }
                }
            }
        }
    };

    const int center_z = u.bub_pos().z();
    for (int dz = 0; dz <= OVERMAP_HEIGHT + OVERMAP_DEPTH; ++dz) {
        process_z(center_z - dz);
        if (dz != 0) { process_z(center_z + dz); }
    }

    for (auto& elem : item_order) { ret.push_back(temp_items[elem]); }

    return ret;
}

auto draw_trail(const tripoint_bub_ms& start, const tripoint_bub_ms& end, bool bDrawX) -> void {
    std::vector<tripoint_bub_ms> pts;
    auto center = ::get_avatar().bub_pos() + ::get_avatar().view_offset;
    if (start != end) {
        // Draw trail
        pts = line_to(start, end, 0, 0);
    } else {
        // Draw point
        pts.emplace_back(start);
    }

    g->draw_line(end, center, pts);
    if (bDrawX) {
        char sym = 'X';
        if (end.z() > center.z()) {
            sym = '^';
        } else if (end.z() < center.z()) {
            sym = 'v';
        }
        if (pts.empty()) {
            mvwputch(g->w_terrain, point(POSX, POSY), c_white, sym);
        } else {
            mvwputch(
                g->w_terrain,
                pts.back().xy().raw() - ::get_avatar().view_offset.xy().raw()
                    + point(POSX - ::get_avatar().bub_pos().x(),
                            POSY - ::get_avatar().bub_pos().y()),
                c_white, sym);
        }
    }
}

auto create_trail_callback(
    const std::optional<tripoint_bub_ms>& trail_start,
    const std::optional<tripoint_bub_ms>& trail_end, const bool& trail_end_x)
    -> shared_ptr_fast<game::draw_callback_t> {
    return make_shared_fast<game::draw_callback_t>([&]() {
        if (trail_start && trail_end) {
            draw_trail(trail_start.value(), trail_end.value(), trail_end_x);
        }
    });
}

auto centerlistview(const tripoint_rel_ms& active_item_position, int ui_width) -> void {
    avatar& u = get_avatar();
    if (get_option<std::string>("SHIFT_LIST_ITEM_VIEW") != "false") {
        u.view_offset.z() = active_item_position.z();
        if (get_option<std::string>("SHIFT_LIST_ITEM_VIEW") == "centered") {
            u.view_offset.x() = active_item_position.x();
            u.view_offset.y() = active_item_position.y();
        } else {
            auto pos(active_item_position.xy() + point(POSX, POSY));

            // item/monster list UI is on the right, so get the difference between its width
            // and the width of the sidebar on the right (if any)
            int sidebar_right_adjusted = ui_width - panel_manager::get_manager().get_width_right();
            // if and only if that difference is greater than zero, use that as offset
            int right_offset = sidebar_right_adjusted > 0 ? sidebar_right_adjusted : 0;

            // Convert offset to tile counts, calculate adjusted terrain window width
            // This lets us account for possible differences in terrain width between
            // the normal sidebar and the list-all-whatever display.
            to_map_font_dim_width(right_offset);
            int terrain_width = TERRAIN_WINDOW_WIDTH - right_offset;

            if (pos.x() < 0) {
                u.view_offset.x() = pos.x();
            } else if (pos.x() >= terrain_width) {
                u.view_offset.x() = pos.x() - (terrain_width - 1);
            } else {
                u.view_offset.x() = 0;
            }

            if (pos.y() < 0) {
                u.view_offset.y() = pos.y();
            } else if (pos.y() >= TERRAIN_WINDOW_HEIGHT) {
                u.view_offset.y() = pos.y() - (TERRAIN_WINDOW_HEIGHT - 1);
            } else {
                u.view_offset.y() = 0;
            }
        }
    }
}

struct nearby_vehicle_entry {
    vehicle* veh = nullptr;
    tripoint_bub_ms pos = tripoint_bub_ms::zero();
    int dist = 0;
};

using vehicle_list_t = std::vector<nearby_vehicle_entry>;

enum class vehicle_menu_ret : int {
    CHANGE_TAB,
    QUIT,
};

int vmenu_tab_delta = 1;

auto find_visible_vehicles(avatar& viewer, map& here, int radius) -> vehicle_list_t {
    vehicle_list_t vehicles;
    if (viewer.is_blind() && viewer.clairvoyance() < 1) { return vehicles; }

    for (wrapped_vehicle& wrapped : here.get_vehicles()) {
        vehicle* veh = wrapped.v;
        if (veh == nullptr) { continue; }

        int best_dist = INT_MAX;
        std::optional<tripoint_bub_ms> best_pos;
        for (const vpart_reference& vpr : veh->get_all_parts()) {
            if (vpr.part().removed) { continue; }
            const tripoint_bub_ms part_pos = veh->bub_part_location(vpr.part());
            const int dist = rl_dist(viewer.bub_pos(), part_pos);
            if (dist > radius || !viewer.sees(part_pos)) { continue; }
            if (dist < best_dist) {
                best_dist = dist;
                best_pos = part_pos;
                if (dist == 0) { break; }
            }
        }

        if (best_pos) { vehicles.push_back({veh, *best_pos, best_dist}); }
    }

    std::sort(vehicles.begin(), vehicles.end(),
              [](const nearby_vehicle_entry& lhs, const nearby_vehicle_entry& rhs) {
                  if (lhs.dist != rhs.dist) { return lhs.dist < rhs.dist; }
                  return lhs.veh->name < rhs.veh->name;
              });

    return vehicles;
}

auto list_vehicles(const vehicle_list_t& vehicle_list) -> vehicle_menu_ret {
    avatar& viewer = get_avatar();
    int iInfoHeight = 0;
    const int width = 45;
    int offsetX = 0;
    int iMaxRows = 0;

    catacurses::window w_vehicles;
    catacurses::window w_vehicles_border;
    catacurses::window w_vehicle_info;
    catacurses::window w_vehicle_info_border;

    vehicle* cur_vehicle = nullptr;
    tripoint_rel_ms active_pos = tripoint_rel_ms::zero();
    bool hide_ui = false;

    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) {
        if (hide_ui) {
            ui.position(point_zero, point_zero);
        } else {
            constexpr int info_lines = 9;
            const int desired_info_height = info_lines + 2;
            offsetX = TERMX - width;
            iInfoHeight = std::min(desired_info_height, TERMY - 3);
            iMaxRows = TERMY - iInfoHeight - 1;

            w_vehicles = catacurses::newwin(iMaxRows, width - 2, point(offsetX + 1, 1));
            w_vehicles_border = catacurses::newwin(iMaxRows + 1, width, point(offsetX, 0));
            w_vehicle_info = catacurses::
                newwin(iInfoHeight - 2, width - 2, point(offsetX + 1, TERMY - iInfoHeight + 1));
            w_vehicle_info_border =
                catacurses::newwin(iInfoHeight, width, point(offsetX, TERMY - iInfoHeight));

            if (cur_vehicle) { centerlistview(active_pos, width); }

            ui.position(point(offsetX, 0), point(width, TERMY));
        }
    });
    ui.mark_resize();

    const auto stored_view_offset = viewer.view_offset;
    viewer.view_offset = tripoint_rel_ms::zero();

    int iActive = 0;
    std::string action;
    input_context ctxt("LIST_VEHICLES");
    ctxt.register_action("UP", to_translation("Move cursor up"));
    ctxt.register_action("DOWN", to_translation("Move cursor down"));
    ctxt.register_action("NEXT_TAB");
    ctxt.register_action("PREV_TAB");
    ctxt.register_action("QUIT");
    ctxt.register_action("HELP_KEYBINDINGS");

    ui.on_redraw([&](ui_adaptor& ui) {
        if (hide_ui) { return; }

        draw_custom_border(
            w_vehicles_border, true, true, true, true, true, true, LINE_XOXO, LINE_XOXO);
        draw_custom_border(
            w_vehicle_info_border, true, true, true, true, LINE_XXXO, LINE_XOXX, true, true);

        mvwprintz(w_vehicles_border, point(2, 0), c_light_green, "<Tab> ");
        wprintz(w_vehicles_border, c_white, _("Vehicles"));

        if (vehicle_list.empty()) {
            werase(w_vehicles);
            mvwprintz(w_vehicles, point(2, iMaxRows / 3), c_white,
                      _("You don't see any vehicles around you!"));
        } else {
            werase(w_vehicles);

            const int iNumVehicles = vehicle_list.size();
            const int numw =
                iNumVehicles > 999  ? 4
                : iNumVehicles > 99 ? 3
                : iNumVehicles > 9
                    ? 2
                    : 1;

            int iStartPos = 0;
            calcStartPos(iStartPos, iActive, iMaxRows - 1, iNumVehicles);

            const int endY = std::min(iMaxRows - 1, iNumVehicles);
            for (int y = 0; y < endY; ++y) {
                const int idx = iStartPos + y;
                const nearby_vehicle_entry& entry = vehicle_list[idx];
                const bool selected = idx == iActive;
                nc_color name_color = selected ? hilite(c_light_gray) : c_light_gray;

                trim_and_print(w_vehicles, point(1, y), width - 18, name_color, entry.veh->name);

                const int dist = entry.dist;
                const int numd = dist > 999 ? 4 : dist > 99 ? 3 : dist > 9 ? 2 : 1;
                trim_and_print(
                    w_vehicles, point(width - (8 + numd), y), 6 + numd,
                    selected ? c_light_green : c_light_gray, "%*d %s", numd, dist,
                    direction_name_short(direction_from(viewer.bub_pos(), entry.pos)));
            }

            mvwprintz(w_vehicles_border, point((width / 2) - numw - 2, 0), c_light_green, " %*d",
                      numw, iActive + 1);
            wprintz(w_vehicles_border, c_white, " / %*d ", numw,
                    static_cast<int>(vehicle_list.size()));

            werase(w_vehicle_info);
            if (cur_vehicle) {
                const int speed = static_cast<int>(
                    convert_velocity(cur_vehicle->velocity, VU_VEHICLE));
                const bool moving = cur_vehicle->is_moving();
                const std::string speed_text =
                    string_format(_("%d %s"), speed, velocity_units(VU_VEHICLE));
                const std::string engine_text =
                    string_format(_("Engine: %s"), cur_vehicle->engine_on ? _("on") : _("off"));
                const auto moving_text = string_format(
                    _("Moving: %s"),
                    moving ? pgettext("vehicle status value", "yes")
                           : pgettext("vehicle status value", "no"));
                const std::string id_text = string_format("[%s]", cur_vehicle->type.str());
                const bool wheels_ok = cur_vehicle->sufficient_wheel_config();
                const std::string wheels_text =
                    wheels_ok ? _("This vehicle has enough wheels.")
                              : _("This vehicle does not have enough wheels.");
                const int info_width = getmaxx(w_vehicle_info);
                const bool is_boat = !cur_vehicle->floating.empty();
                const auto [status_text, status_color] = cur_vehicle->vehicle_damage_summary();
                units::volume total_cargo = 0_ml;
                units::volume free_cargo = 0_ml;
                for (const vpart_reference& vp : cur_vehicle->get_any_parts("CARGO")) {
                    const size_t p = vp.part_index();
                    total_cargo += cur_vehicle->max_volume(p);
                    free_cargo += cur_vehicle->free_volume(p);
                }
                static const itype_id fuel_type_battery("battery");
                bool leaking_fuel = false;
                for (const vpart_reference& vpr : cur_vehicle->get_all_parts()) {
                    const vehicle_part& part = vpr.part();
                    if (!part.is_leaking() || part.ammo_remaining() <= 0) { continue; }
                    const itype_id fuel = part.ammo_current();
                    if (fuel == fuel_type_battery) { continue; }
                    leaking_fuel = true;
                    break;
                }
                const std::string cargo_value = string_format(
                    _("%s / %s %s"), format_volume(total_cargo - free_cargo),
                    format_volume(total_cargo), volume_units_abbr());
                const std::string leak_text = _("This vehicle is leaking fuel.");
                const bool can_float = cur_vehicle->can_float();
                const auto float_text = string_format(
                    _("Floats: %s"),
                    can_float ? pgettext("vehicle status value", "yes")
                              : pgettext("vehicle status value", "no"));

                int line = 0;
                trim_and_print(
                    w_vehicle_info, point(1, line++), width - 4, c_light_gray, cur_vehicle->name);
                trim_and_print(w_vehicle_info, point(1, line++), width - 4, c_light_blue, id_text);
                mvwprintz(w_vehicle_info, point(1, line), c_light_gray, _("Speed: "));
                const int speed_label_width = utf8_width(_("Speed: "));
                trim_and_print(w_vehicle_info, point(1 + speed_label_width, line),
                               info_width - 2 - speed_label_width, c_light_green, speed_text);
                line++;
                mvwprintz(w_vehicle_info, point(1, line), c_light_gray, _("Engine: "));
                wprintz(w_vehicle_info, cur_vehicle->engine_on ? c_light_green : c_light_red,
                        cur_vehicle->engine_on ? _("on") : _("off"));
                line++;
                trim_and_print(w_vehicle_info, point(1, line++), width - 4,
                               wheels_ok ? c_light_green : c_light_red, wheels_text);
                mvwprintz(w_vehicle_info, point(1, line), c_light_gray, _("Status: "));
                wprintz(w_vehicle_info, status_color, status_text);
                line++;
                mvwprintz(w_vehicle_info, point(1, line), c_light_gray, _("Cargo: "));
                const int cargo_label_width = utf8_width(_("Cargo: "));
                trim_and_print(w_vehicle_info, point(1 + cargo_label_width, line),
                               info_width - 2 - cargo_label_width, c_yellow, cargo_value);
                line++;
                if (leaking_fuel) {
                    trim_and_print(
                        w_vehicle_info, point(1, line++), width - 4, c_light_red, leak_text);
                }
                if (is_boat) {
                    const std::string float_text =
                        can_float ? _("This vehicle can float.") : _("This vehicle can't float.");
                    trim_and_print(w_vehicle_info, point(1, line++), width - 4,
                                   can_float ? c_light_green : c_light_red, float_text);
                }
            }

            draw_custom_border(
                w_vehicle_info_border, true, true, true, true, LINE_XXXO, LINE_XOXX, true, true);

            draw_scrollbar(w_vehicles_border, iActive, iMaxRows,
                           static_cast<int>(vehicle_list.size()), point_south);

            if (iNumVehicles > 0) { ui.set_cursor(w_vehicles, point(1, iActive - iStartPos)); }
        }

        wnoutrefresh(w_vehicles_border);
        wnoutrefresh(w_vehicle_info_border);
        wnoutrefresh(w_vehicles);
        wnoutrefresh(w_vehicle_info);
    });

    std::optional<tripoint_bub_ms> trail_start;
    std::optional<tripoint_bub_ms> trail_end;
    bool trail_end_x = false;
    shared_ptr_fast<game::draw_callback_t> trail_cb =
        create_trail_callback(trail_start, trail_end, trail_end_x);
    g->add_draw_callback(trail_cb);

    do {
        if (action == "UP") {
            iActive--;
            if (iActive < 0) {
                iActive = vehicle_list.empty() ? 0 : static_cast<int>(vehicle_list.size()) - 1;
            }
        } else if (action == "DOWN") {
            iActive++;
            if (iActive >= static_cast<int>(vehicle_list.size())) { iActive = 0; }
        } else if (action == "NEXT_TAB" || action == "PREV_TAB") {
            vmenu_tab_delta = action == "NEXT_TAB" ? 1 : -1;
            viewer.view_offset = stored_view_offset;
            return vehicle_menu_ret::CHANGE_TAB;
        }

        if (iActive >= 0 && static_cast<size_t>(iActive) < vehicle_list.size()) {
            cur_vehicle = vehicle_list[iActive].veh;
            active_pos = vehicle_list[iActive].pos - viewer.bub_pos();
            centerlistview(active_pos, width);
            trail_start = viewer.bub_pos();
            trail_end = vehicle_list[iActive].pos;
            // Actually accessed from the terrain overlay callback `trail_cb` in the
            // call to `ui_manager::redraw`.
            // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
            trail_end_x = false;
        } else {
            cur_vehicle = nullptr;
            active_pos = tripoint_rel_ms::zero();
            viewer.view_offset = stored_view_offset;
            trail_start = trail_end = std::nullopt;
        }
        ::game_ui::invalidate_main_ui_adaptor();

        ui_manager::redraw();
        action = ctxt.handle_input();
    } while (action != "QUIT");

    viewer.view_offset = stored_view_offset;
    return vehicle_menu_ret::QUIT;
}

} // namespace

auto game_ui::draw_trail_to_square(const tripoint_rel_ms& offset, bool draw_marker) -> void {
    const auto origin = get_avatar().bub_pos();
    draw_trail(origin, origin + offset, draw_marker);
}

auto nearby_browser_state::draw_item_list_border(
    const catacurses::window& window, int height, bool bRadiusSort) const -> void {
    const int width = getmaxx(window);
    for (int i = 1; i < TERMX; i++) {
        if (i < width) {
            mvwputch(window, point(i, 0), c_light_gray, LINE_OXOX); // -
            mvwputch(window, point(i, TERMY - height - 1), c_light_gray,
                     LINE_OXOX); // -
        }

        if (i < TERMY - height) {
            mvwputch(window, point(0, i), c_light_gray, LINE_XOXO);         // |
            mvwputch(window, point(width - 1, i), c_light_gray, LINE_XOXO); // |
        }
    }

    mvwputch(window, point_zero, c_light_gray, LINE_OXXO);          // |^
    mvwputch(window, point(width - 1, 0), c_light_gray, LINE_OOXX); // ^|

    mvwputch(window, point(0, TERMY - height - 1), c_light_gray,
             LINE_XXXO); // |-
    mvwputch(window, point(width - 1, TERMY - height - 1), c_light_gray,
             LINE_XOXX); // -|

    mvwprintz(window, point(2, 0), c_light_green, "<Tab> ");
    wprintz(window, c_white, _("Items"));

    std::string sSort;
    if (bRadiusSort) {
        //~ Sort type: distance.
        sSort = _("<s>ort: dist");
    } else {
        //~ Sort type: category.
        sSort = _("<s>ort: cat");
    }

    int letters = utf8_width(sSort);

    shortcut_print(window, point(getmaxx(window) - letters, 0), c_white, c_light_green, sSort);

    std::vector<std::string> tokens;
    if (!item_filter.empty()) { tokens.emplace_back(_("<R>eset")); }

    tokens.emplace_back(_("<E>xamine"));
    tokens.emplace_back(_("<C>ompare"));
    tokens.emplace_back(_("<F>ilter"));
    tokens.emplace_back(_("<+/->Priority"));
    tokens.emplace_back(_("<T>ravel to"));

    int gaps = tokens.size() + 1;
    letters = 0;
    int n = tokens.size();
    for (int i = 0; i < n; i++) {
        letters += utf8_width(tokens[i]) - 2; // length ignores < >
    }

    int usedwidth = letters;
    const int gap_spaces = (width - usedwidth) / gaps;
    usedwidth += gap_spaces * gaps;
    point pos(gap_spaces + (width - usedwidth) / 2, TERMY - height - 1);

    for (int i = 0; i < n; i++) {
        pos.x += shortcut_print(window, pos, c_white, c_light_green, tokens[i]) + gap_spaces;
    }
}

auto show_nearby_browser(game& session) -> void { session.nearby_browser->show(session); }

auto set_nearby_browser_monster_actions(game& session, bool enabled) -> void {
    session.nearby_browser->allow_monster_look_fire = enabled;
}

auto nearby_browser_state::show(game& session) -> void {
    auto& u = session.u;
    static int vmenu_tab = [] { return uistate.vmenu_show_items ? 0 : 1; }();

    avatar& viewer = get_avatar();
    map& here = get_map();

    std::vector<Creature*> mons = u.get_visible_creatures(current_daylight_level(calendar::turn));
    // whole reality bubble
    const std::vector<map_item_stack> items = find_nearby_items(u, session.m, g_max_view_distance);
    const vehicle_list_t vehicles = find_visible_vehicles(viewer, here, g_max_view_distance);

    if (mons.empty() && items.empty() && vehicles.empty()) {
        add_msg(m_info, _("You don't see any items, monsters, or vehicles around you!"));
        return;
    }

    std::sort(mons.begin(), mons.end(), [&](const Creature* lhs, const Creature* rhs) {
        if (!u.has_trait(trait_INATTENTIVE)) {
            const auto att_lhs = lhs->attitude_to(u);
            const auto att_rhs = rhs->attitude_to(u);

            return att_lhs < att_rhs
                || (att_lhs == att_rhs
                    && rl_dist(u.bub_pos(), lhs->bub_pos()) < rl_dist(u.bub_pos(), rhs->bub_pos()));
        } else { // Sort just by distance if player has inattentive trait
            return (rl_dist(u.bub_pos(), lhs->bub_pos()) < rl_dist(u.bub_pos(), rhs->bub_pos()));
        }
    });

    const auto tab_empty = [&](int tab) {
        if (tab == 0) {
            return items.empty();
        } else if (tab == 1) {
            return mons.empty();
        }
        return vehicles.empty();
    };

    if (vmenu_tab < 0 || vmenu_tab > 2) { vmenu_tab = 0; }
    if (tab_empty(vmenu_tab)) {
        for (int tab = 0; tab < 3; ++tab) {
            if (!tab_empty(tab)) {
                vmenu_tab = tab;
                break;
            }
        }
    }

    session.temp_exit_fullscreen();
    menu_result ret;
    while (true) {
        if (vmenu_tab == 0) {
            ret = list_items(session, items);
        } else if (vmenu_tab == 1) {
            ret = list_monsters(session, mons);
        } else {
            ret = list_vehicles(vehicles) == vehicle_menu_ret::CHANGE_TAB
                    ? menu_result::CHANGE_TAB
                    : menu_result::QUIT;
        }
        if (ret == menu_result::CHANGE_TAB) {
            int next_tab = vmenu_tab;
            for (int i = 0; i < 3; ++i) {
                next_tab = (next_tab + vmenu_tab_delta + 3) % 3;
                if (!tab_empty(next_tab)) {
                    vmenu_tab = next_tab;
                    break;
                }
            }
            if (vmenu_tab == 0) {
                uistate.vmenu_show_items = true;
            } else if (vmenu_tab == 1) {
                uistate.vmenu_show_items = false;
            }
        } else {
            break;
        }
    }

    if (ret == menu_result::FIRE) { avatar_action::fire_wielded_weapon(u); }
    session.reenter_fullscreen();
}

auto nearby_browser_state::list_items(game& session, const std::vector<map_item_stack>& item_list)
    -> menu_result {
    auto& u = session.u;
    auto& m = session.m;
    std::vector<map_item_stack> ground_items = item_list;
    int iInfoHeight = 0;
    int iMaxRows = 0;
    int width = 0;
    int width_nob = 0;
    int max_name_width = 0;

    const bool highlight_unread_items = get_option<bool>("HIGHLIGHT_UNREAD_ITEMS");
    const nc_color item_new_col = c_light_green;
    const std::string item_new_str = pgettext("list items", "NEW!");
    const int item_new_str_width = utf8_width(item_new_str);
    const int left_padding = 1;
    const int right_padding = 2 + 1 + 2 + 1;
    const int padding = left_padding + right_padding;

    // find max length of item name and resize window width
    for (const map_item_stack& cur_item : ground_items) {
        max_name_width = std::
            max(max_name_width, utf8_width(remove_color_tags(cur_item.example->display_name())));
    }
    max_name_width =
        max_name_width + padding + 6 + (highlight_unread_items ? item_new_str_width : 0);

    tripoint_rel_ms active_pos;
    map_item_stack* activeItem = nullptr;

    catacurses::window w_items;
    catacurses::window w_items_border;
    catacurses::window w_item_info;

    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) {
        iInfoHeight = std::min(25, TERMY / 2);
        iMaxRows = TERMY - iInfoHeight - 2;

        width = clamp(max_name_width, 45, TERMX / 3);
        width_nob = width - 2;

        const int offsetX = TERMX - width;

        w_items = catacurses::newwin(TERMY - 2 - iInfoHeight, width_nob, point(offsetX + 1, 1));
        w_items_border = catacurses::newwin(TERMY - iInfoHeight, width, point(offsetX, 0));
        w_item_info = catacurses::newwin(iInfoHeight, width, point(offsetX, TERMY - iInfoHeight));

        if (activeItem) { centerlistview(active_pos, width); }

        ui.position(point(offsetX, 0), point(width, TERMY));
    });
    ui.mark_resize();

    // use previously selected sorting method
    bool sort_radius = uistate.list_item_sort != 2;
    bool addcategory = !sort_radius;

    // reload filter/priority settings on the first invocation, if they were active
    if (!uistate.list_item_init) {
        if (uistate.list_item_filter_active) { item_filter = uistate.list_item_filter; }
        if (uistate.list_item_downvote_active) { list_item_downvote = uistate.list_item_downvote; }
        if (uistate.list_item_priority_active) { list_item_upvote = uistate.list_item_priority; }
        uistate.list_item_init = true;
    }

    // this stores only those items that match our filter
    std::vector<map_item_stack> filtered_items =
        !item_filter.empty() ? filter_item_stacks(ground_items, item_filter) : ground_items;
    int highPEnd = list_filter_high_priority(filtered_items, list_item_upvote);
    int lowPStart = list_filter_low_priority(filtered_items, highPEnd, list_item_downvote);
    int iItemNum = ground_items.size();

    const auto stored_view_offset = u.view_offset;

    u.view_offset = tripoint_rel_ms::zero();

    int iActive = 0; // Item index that we're looking at
    bool refilter = true;
    int page_num = 0;
    int iCatSortNum = 0;
    int iScrollPos = 0;
    std::map<int, std::string> mSortCategory;

    std::string action;
    input_context ctxt("LIST_ITEMS");
    ctxt.register_action("UP", to_translation("Move cursor up"));
    ctxt.register_action("DOWN", to_translation("Move cursor down"));
    ctxt.register_action("LEFT", to_translation("Previous item"));
    ctxt.register_action("RIGHT", to_translation("Next item"));
    ctxt.register_action("PAGE_DOWN");
    ctxt.register_action("PAGE_UP");
    ctxt.register_action("NEXT_TAB");
    ctxt.register_action("PREV_TAB");
    ctxt.register_action("HELP_KEYBINDINGS");
    ctxt.register_action("QUIT");
    ctxt.register_action("FILTER");
    ctxt.register_action("RESET_FILTER");
    ctxt.register_action("EXAMINE");
    ctxt.register_action("COMPARE");
    ctxt.register_action("PRIORITY_INCREASE");
    ctxt.register_action("PRIORITY_DECREASE");
    ctxt.register_action("SORT");
    ctxt.register_action("TRAVEL_TO");

    std::optional<item_filter_type> filter_type;

    ui.on_redraw([&](ui_adaptor& ui) {
        draw_item_list_border(w_items_border, iInfoHeight, sort_radius);

        int iStartPos = 0;
        if (ground_items.empty()) {
            wnoutrefresh(w_items_border);
            mvwprintz(w_items, point(2, 10), c_white, _("You don't see any items around you!"));
        } else {
            werase(w_items);
            calcStartPos(iStartPos, iActive, iMaxRows, iItemNum);
            int iNum = 0;
            // ITEM LIST
            int index = 0;
            int iCatSortOffset = 0;

            for (int i = 0; i < iStartPos; i++) {
                if (!mSortCategory[i].empty()) { iNum++; }
            }
            for (auto iter = filtered_items.begin(); iter != filtered_items.end();
                 ++index, iNum++) {
                if (iNum < iStartPos || iNum >= iStartPos + std::min(iMaxRows, iItemNum)) {
                    ++iter;
                    continue;
                }
                int iThisPage = 0;
                if (!mSortCategory[iNum].empty()) {
                    iCatSortOffset++;
                    mvwprintz(w_items, point(1, iNum - iStartPos), c_magenta, mSortCategory[iNum]);
                    continue;
                }
                if (iNum == iActive) { iThisPage = page_num; }
                std::string sText;
                if (iter->vIG.size() > 1) {
                    sText += string_format(
                        "[%d/%d] (%d) ", iThisPage + 1, iter->vIG.size(), iter->totalcount);
                }
                sText += iter->vIG[iThisPage].example->tname();
                if (iter->vIG[iThisPage].count > 1) {
                    sText += string_format("[%d]", iter->vIG[iThisPage].count);
                }

                nc_color col = c_light_gray;
                if (iNum == iActive) {
                    col = hilite(c_white);
                } else if (highPEnd > 0 && index < highPEnd + iCatSortOffset) {
                    col = c_yellow;
                } else if (index >= lowPStart + iCatSortOffset) {
                    col = c_red;
                } else {
                    col = iter->example->color_in_inventory();
                }
                const bool print_new =
                    highlight_unread_items && !uistate.read_items.contains(iter->example->typeId());
                const int new_width = print_new ? item_new_str_width + 1 : 1;
                trim_and_print(w_items, point(1, iNum - iStartPos), width_nob - padding - new_width,
                               col, sText);
                const auto p = iter->vIG[iThisPage].pos.xy();
                if (print_new) {
                    mvwprintz(
                        w_items, point(width_nob - right_padding - new_width + 1, iNum - iStartPos),
                        item_new_col, item_new_str);
                }
                mvwprintz(
                    w_items, point(width_nob - right_padding, iNum - iStartPos),
                    iNum == iActive ? c_light_green : c_light_gray, "%2d %s",
                    rl_dist(point_rel_ms::zero(), p),
                    direction_name_short(direction_from(point_rel_ms::zero(), p)));
                ++iter;
            }
            iNum = 0;
            for (int i = 0; i < iActive; i++) {
                if (!mSortCategory[i].empty()) { iNum++; }
            }
            mvwprintz(
                w_items_border, point((width - 9) / 2 + (iItemNum > 9 ? 0 : 1), 0), c_light_green,
                " %*d", iItemNum > 9 ? 2 : 1, iItemNum > 0 ? iActive - iNum + 1 : 0);
            wprintz(w_items_border, c_white, " / %*d ", iItemNum > 9 ? 2 : 1,
                    iItemNum - iCatSortNum);
            werase(w_item_info);

            if (iItemNum > 0 && activeItem) {
                const item& loc = *activeItem->vIG[page_num].example;
                temperature_flag temperature = rot::temp::for_location(m, loc);
                std::vector<iteminfo> this_item = loc.info(temperature);
                std::vector<iteminfo> item_info_dummy;

                item_info_data dummy("", "", this_item, item_info_dummy, iScrollPos);
                dummy.without_getch = true;
                dummy.without_border = true;

                draw_item_info(w_item_info, dummy);
            }
            draw_scrollbar(w_items_border, iActive, iMaxRows, iItemNum, point_south);
            wnoutrefresh(w_items_border);
        }

        const bool bDrawLeft =
            ground_items.empty() || filtered_items.empty() || !activeItem || filter_type;
        draw_custom_border(
            w_item_info, bDrawLeft, true, true, true, LINE_XXXO, LINE_XOXX, true, true);

        if (iItemNum > 0 && activeItem) {
            // print info window title: < item name >
            mvwprintw(w_item_info, point(2, 0), "< ");
            const item& active_example = *activeItem->vIG[page_num].example;
            trim_and_print(w_item_info, point(4, 0), width - 8, active_example.color_in_inventory(),
                           active_example.display_name());
            wprintw(w_item_info, " >");
            // move the cursor to the selected item (for screen readers)
            ui.set_cursor(w_items, point(1, iActive - iStartPos));
        }

        wnoutrefresh(w_items);
        wnoutrefresh(w_item_info);

        if (filter_type) {
            draw_item_filter_rules(w_item_info, 0, iInfoHeight - 1, filter_type.value());
        }
    });

    std::optional<tripoint_bub_ms> trail_start;
    std::optional<tripoint_bub_ms> trail_end;
    bool trail_end_x = false;
    const auto trail_cb = create_trail_callback(trail_start, trail_end, trail_end_x);
    session.add_draw_callback(trail_cb);

    do {
        bool recalc_unread = false;
        if (action == "COMPARE" && activeItem) {
            game_menus::inv::compare(u, active_pos);
            recalc_unread = highlight_unread_items;
        } else if (action == "FILTER") {
            filter_type = item_filter_type::FILTER;
            ui.invalidate_ui();
            string_input_popup()
                .title(_("Filter:"))
                .width(55)
                .description(_("UP: history, CTRL-U: clear line, ESC: abort, ENTER: save"))
                .identifier("item_filter")
                .max_length(256)
                .edit(item_filter);
            refilter = true;
            addcategory = !sort_radius;
            uistate.list_item_filter_active = !item_filter.empty();
            filter_type = std::nullopt;
        } else if (action == "RESET_FILTER") {
            item_filter.clear();
            filtered_items = ground_items;
            refilter = true;
            uistate.list_item_filter_active = false;
            addcategory = !sort_radius;
        } else if (action == "EXAMINE" && !filtered_items.empty() && activeItem) {
            std::vector<iteminfo> dummy;
            const item* example_item = activeItem->vIG[page_num].example;
            // TODO: const_item_location
            const item& loc = *example_item;
            temperature_flag temperature = rot::temp::for_location(m, loc);
            std::vector<iteminfo> this_item = example_item->info(temperature);

            item_info_data
                info_data(example_item->tname(), example_item->type_name(), this_item, dummy);
            info_data.handle_scrolling = true;

            draw_item_info(
                [&]() -> catacurses::window {
                    return catacurses::newwin(TERMY, width - 5, point_zero);
                },
                info_data);
            recalc_unread = highlight_unread_items;
        } else if (action == "PRIORITY_INCREASE") {
            filter_type = item_filter_type::HIGH_PRIORITY;
            ui.invalidate_ui();
            list_item_upvote =
                string_input_popup()
                    .title(_("High Priority:"))
                    .width(55)
                    .text(list_item_upvote)
                    .description(_("UP: history, CTRL-U clear line, ESC: abort, ENTER: save"))
                    .identifier("list_item_priority")
                    .max_length(256)
                    .query_string();
            refilter = true;
            addcategory = !sort_radius;
            uistate.list_item_priority_active = !list_item_upvote.empty();
            filter_type = std::nullopt;
        } else if (action == "PRIORITY_DECREASE") {
            filter_type = item_filter_type::LOW_PRIORITY;
            ui.invalidate_ui();
            list_item_downvote =
                string_input_popup()
                    .title(_("Low Priority:"))
                    .width(55)
                    .text(list_item_downvote)
                    .description(_("UP: history, CTRL-U clear line, ESC: abort, ENTER: save"))
                    .identifier("list_item_downvote")
                    .max_length(256)
                    .query_string();
            refilter = true;
            addcategory = !sort_radius;
            uistate.list_item_downvote_active = !list_item_downvote.empty();
            filter_type = std::nullopt;
        } else if (action == "SORT") {
            if (sort_radius) {
                sort_radius = false;
                addcategory = true;
                uistate.list_item_sort = 2; // list is sorted by category
            } else {
                sort_radius = true;
                uistate.list_item_sort = 1; // list is sorted by distance
            }
            highPEnd = -1;
            lowPStart = -1;
            iCatSortNum = 0;

            mSortCategory.clear();
            refilter = true;
        } else if (action == "TRAVEL_TO" && activeItem) {
            if (!avatar_knows_travel_destination(u, u.bub_pos() + active_pos)) {
                add_msg(_("You don't know that destination."));
                continue;
            }
            auto route =
                m.route(u.bub_pos(), u.bub_pos() + active_pos, u.get_legacy_pathfinding_settings(),
                        u.get_legacy_path_avoid());
            if (route.size() > 1) {
                route.pop_back();
                u.set_destination(route);
                recalc_unread = highlight_unread_items;
                break;
            } else {
                add_msg(m_info, _("You can't travel there."));
            }
        }
        if (uistate.list_item_sort == 1) {
            ground_items = item_list;
        } else if (uistate.list_item_sort == 2) {
            std::
                sort(ground_items.begin(), ground_items.end(), map_item_stack::map_item_stack_sort);
        }

        if (refilter) {
            refilter = false;
            filtered_items = filter_item_stacks(ground_items, item_filter);
            highPEnd = list_filter_high_priority(filtered_items, list_item_upvote);
            lowPStart = list_filter_low_priority(filtered_items, highPEnd, list_item_downvote);
            iActive = 0;
            page_num = 0;
            iItemNum = filtered_items.size();
        }

        if (addcategory) {
            addcategory = false;
            iCatSortNum = 0;
            mSortCategory.clear();
            if (highPEnd > 0) {
                mSortCategory[0] = _("HIGH PRIORITY");
                iCatSortNum++;
            }
            std::string last_cat_name;
            for (int i = std::max(0, highPEnd);
                 i < std::min(lowPStart, static_cast<int>(filtered_items.size())); i++) {
                const std::string& cat_name = filtered_items[i].example->get_category().name();
                if (cat_name != last_cat_name) {
                    mSortCategory[i + iCatSortNum++] = cat_name;
                    last_cat_name = cat_name;
                }
            }
            if (lowPStart < static_cast<int>(filtered_items.size())) {
                mSortCategory[lowPStart + iCatSortNum++] = _("LOW PRIORITY");
            }
            if (!mSortCategory[0].empty()) { iActive++; }
            iItemNum = static_cast<int>(filtered_items.size()) + iCatSortNum;
        }

        if (action == "UP") {
            do { iActive--; } while (!mSortCategory[iActive].empty());
            iScrollPos = 0;
            page_num = 0;
            if (iActive < 0) { iActive = iItemNum - 1; }
            recalc_unread = highlight_unread_items;
        } else if (action == "DOWN") {
            do { iActive++; } while (!mSortCategory[iActive].empty());
            iScrollPos = 0;
            page_num = 0;
            if (iActive >= iItemNum) { iActive = mSortCategory[0].empty() ? 0 : 1; }
            recalc_unread = highlight_unread_items;
        } else if (action == "RIGHT") {
            if (!filtered_items.empty() && activeItem) {
                if (++page_num >= static_cast<int>(activeItem->vIG.size())) {
                    page_num = activeItem->vIG.size() - 1;
                }
            }
            recalc_unread = highlight_unread_items;
        } else if (action == "LEFT") {
            page_num = std::max(0, page_num - 1);
            recalc_unread = highlight_unread_items;
        } else if (action == "PAGE_UP") {
            iScrollPos--;
        } else if (action == "PAGE_DOWN") {
            iScrollPos++;
        } else if (action == "NEXT_TAB" || action == "PREV_TAB") {
            vmenu_tab_delta = action == "NEXT_TAB" ? 1 : -1;
            u.view_offset = stored_view_offset;
            return menu_result::CHANGE_TAB;
        }

        active_pos = tripoint_rel_ms::zero();
        activeItem = nullptr;

        if (mSortCategory[iActive].empty()) {
            auto iter = filtered_items.begin();
            for (int iNum = 0; iter != filtered_items.end() && iNum < iActive; iNum++) {
                if (mSortCategory[iNum].empty()) { ++iter; }
            }
            if (iter != filtered_items.end()) {
                active_pos = iter->vIG[page_num].pos;
                activeItem = &(*iter);
            }
        }

        if (activeItem) {
            centerlistview(active_pos, width);
            trail_start = u.bub_pos();
            trail_end = u.bub_pos() + active_pos;
            // Actually accessed from the terrain overlay callback `trail_cb` in the
            // call to `ui_manager::redraw`.
            // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
            trail_end_x = true;
            if (recalc_unread) { uistate.read_items.insert(activeItem->example->typeId()); }
        } else {
            u.view_offset = stored_view_offset;
            trail_start = trail_end = std::nullopt;
        }
        session.invalidate_main_ui_adaptor();

        ui_manager::redraw();

        action = ctxt.handle_input();
    } while (action != "QUIT");

    u.view_offset = stored_view_offset;
    return menu_result::QUIT;
}

auto nearby_browser_state::list_monsters(game& session, const std::vector<Creature*>& monster_list)
    -> menu_result {
    auto& u = session.u;
    const int iInfoHeight = 15;
    const int width = 45;
    int offsetX = 0;
    int iMaxRows = 0;

    catacurses::window w_monsters;
    catacurses::window w_monsters_border;
    catacurses::window w_monster_info;
    catacurses::window w_monster_info_border;

    Creature* cCurMon = nullptr;
    tripoint_rel_ms iActivePos;

    bool hide_ui = false;

    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) {
        if (hide_ui) {
            ui.position(point_zero, point_zero);
        } else {
            offsetX = TERMX - width;
            iMaxRows = TERMY - iInfoHeight - 1;

            w_monsters = catacurses::newwin(iMaxRows, width - 2, point(offsetX + 1, 1));
            w_monsters_border = catacurses::newwin(iMaxRows + 1, width, point(offsetX, 0));
            w_monster_info = catacurses::
                newwin(iInfoHeight - 2, width - 2, point(offsetX + 1, TERMY - iInfoHeight + 1));
            w_monster_info_border =
                catacurses::newwin(iInfoHeight, width, point(offsetX, TERMY - iInfoHeight));

            if (cCurMon) { centerlistview(iActivePos, width); }

            ui.position(point(offsetX, 0), point(width, TERMY));
        }
    });
    ui.mark_resize();

    const int max_gun_range = u.primary_weapon().gun_range(&u);

    const auto stored_view_offset = u.view_offset;
    u.view_offset = tripoint_rel_ms::zero();

    int iActive = 0; // monster index that we're looking at

    std::string action;
    input_context ctxt("LIST_MONSTERS");
    ctxt.register_action("UP", to_translation("Move cursor up"));
    ctxt.register_action("DOWN", to_translation("Move cursor down"));
    ctxt.register_action("NEXT_TAB");
    ctxt.register_action("PREV_TAB");
    ctxt.register_action("SAFEMODE_BLACKLIST_ADD");
    ctxt.register_action("SAFEMODE_BLACKLIST_REMOVE");
    ctxt.register_action("QUIT");
    if (allow_monster_look_fire) {
        ctxt.register_action("look");
        ctxt.register_action("fire");
    }
    ctxt.register_action("HELP_KEYBINDINGS");

    // first integer is the row the attitude category string is printed in the menu
    std::map<int, Attitude> mSortCategory;

    const bool player_knows = !u.has_trait(trait_INATTENTIVE);
    if (player_knows) {
        for (int i = 0, last_attitude = -1; i < static_cast<int>(monster_list.size()); i++) {
            const auto attitude = monster_list[i]->attitude_to(u);
            if (static_cast<int>(attitude) != last_attitude) {
                mSortCategory[i + mSortCategory.size()] = attitude;
                last_attitude = static_cast<int>(attitude);
            }
        }
    }

    ui.on_redraw([&](const ui_adaptor&) {
        if (!hide_ui) {
            draw_custom_border(
                w_monsters_border, true, true, true, true, true, true, LINE_XOXO, LINE_XOXO);
            draw_custom_border(
                w_monster_info_border, true, true, true, true, LINE_XXXO, LINE_XOXX, true, true);

            mvwprintz(w_monsters_border, point(2, 0), c_light_green, "<Tab> ");
            wprintz(w_monsters_border, c_white, _("Monsters"));

            if (monster_list.empty()) {
                werase(w_monsters);
                mvwprintz(w_monsters, point(2, iMaxRows / 3), c_white,
                          _("You don't see any monsters around you!"));
            } else {
                werase(w_monsters);

                const int iNumMonster = monster_list.size();
                const int iMenuSize = monster_list.size() + mSortCategory.size();

                const int numw =
                    iNumMonster > 999  ? 4
                    : iNumMonster > 99 ? 3
                    : iNumMonster > 9
                        ? 2
                        : 1;

                // given the currently selected monster iActive. get the selected row
                int iSelPos = iActive;
                for (auto& ia : mSortCategory) {
                    int index = ia.first;
                    if (index <= iSelPos) {
                        ++iSelPos;
                    } else {
                        break;
                    }
                }
                int iStartPos = 0;
                // use selected row get the start row
                calcStartPos(iStartPos, iSelPos, iMaxRows - 1, iMenuSize);

                // get first visible monster and category
                int iCurMon = iStartPos;
                auto CatSortIter = mSortCategory.cbegin();
                while (CatSortIter != mSortCategory.cend() && CatSortIter->first < iStartPos) {
                    ++CatSortIter;
                    --iCurMon;
                }

                const auto endY = std::min<int>(iMaxRows - 1, iMenuSize);
                for (int y = 0; y < endY; ++y) {

                    if (player_knows && CatSortIter != mSortCategory.cend()) {
                        const int iCurPos = iStartPos + y;
                        const int iCatPos = CatSortIter->first;
                        if (iCurPos == iCatPos) {
                            const std::string cat_name =
                                Creature::get_attitude_ui_data(CatSortIter->second)
                                    .first.translated();
                            mvwprintz(w_monsters, point(1, y), c_magenta, cat_name);
                            ++CatSortIter;
                            continue;
                        }
                    }
                    // select current monster
                    const auto critter = monster_list[iCurMon];
                    const bool selected = iCurMon == iActive;
                    ++iCurMon;
                    if (critter->sees(::get_avatar()) && player_knows) {
                        mvwprintz(w_monsters, point(0, y), c_yellow, "!");
                    }
                    bool is_npc = false;
                    const monster* m = dynamic_cast<monster*>(critter);
                    const npc* p = dynamic_cast<npc*>(critter);
                    nc_color name_color = critter->basic_symbol_color();

                    if (selected) { name_color = hilite(name_color); }

                    if (m != nullptr) {
                        trim_and_print(w_monsters, point(1, y), width - 26, name_color, m->name());
                    } else {
                        trim_and_print(
                            w_monsters, point(1, y), width - 26, name_color, critter->disp_name());
                        is_npc = true;
                    }

                    if (selected && !get_safemode().empty()) {
                        const std::string monName =
                            is_npc ? get_safemode().npc_type_name() : m->name();

                        std::string sSafemode;
                        if (get_safemode().has_rule(monName, Attitude::A_ANY)) {
                            sSafemode = _("<R>emove from safemode Blacklist");
                        } else {
                            sSafemode = _("<A>dd to safemode Blacklist");
                        }

                        shortcut_print(w_monsters, point(2, getmaxy(w_monsters) - 1), c_white,
                                       c_light_green, sSafemode);
                    }

                    nc_color color = c_white;
                    std::string sText;

                    if (m != nullptr) {
                        m->get_HP_Bar(color, sText);
                    } else {
                        std::tie(sText, color) =
                            ::get_hp_bar(critter->get_hp(), critter->get_hp_max(), false);
                    }
                    if (player_knows) {
                        mvwprintz(w_monsters, point(width - 25, y), color, sText);
                        const int bar_max_width = 5;
                        const int bar_width = utf8_width(sText);
                        for (int i = 0; i < bar_max_width - bar_width; ++i) {
                            mvwprintz(w_monsters, point(width - 21 - i, y), c_white, ".");
                        }
                    }

                    if (m != nullptr) {
                        const auto att = m->get_attitude();
                        sText = att.first;
                        color = att.second;
                    } else if (p != nullptr) {
                        sText = npc_attitude_name(p->get_attitude());
                        color = p->symbol_color();
                    }
                    mvwprintz(w_monsters, point(width - 19, y), color, sText);

                    const int mon_dist = rl_dist(u.bub_pos(), critter->bub_pos());
                    const int numd = mon_dist > 999 ? 4 : mon_dist > 99 ? 3 : mon_dist > 9 ? 2 : 1;

                    trim_and_print(
                        w_monsters, point(width - (8 + numd), y), 6 + numd,
                        selected ? c_light_green : c_light_gray, "%*d %s", numd, mon_dist,
                        direction_name_short(direction_from(u.bub_pos(), critter->bub_pos())));
                }

                mvwprintz(w_monsters_border, point((width / 2) - numw - 2, 0), c_light_green,
                          " %*d", numw, iActive + 1);
                wprintz(w_monsters_border, c_white, " / %*d ", numw,
                        static_cast<int>(monster_list.size()));

                werase(w_monster_info);
                if (cCurMon) { cCurMon->print_info(w_monster_info, 1, iInfoHeight - 3, 1); }

                draw_custom_border(
                    w_monster_info_border, true, true, true, true, LINE_XXXO, LINE_XOXX, true,
                    true);

                if (allow_monster_look_fire) {
                    mvwprintw(w_monster_info_border, point_east, "< ");
                    wprintz(w_monster_info_border, c_light_green, ctxt.press_x("look"));
                    wprintz(w_monster_info_border, c_light_gray, " %s", _("to look around"));

                    if (cCurMon && rl_dist(u.bub_pos(), cCurMon->bub_pos()) <= max_gun_range) {
                        wprintw(w_monster_info_border, " ");
                        wprintz(w_monster_info_border, c_light_green, ctxt.press_x("fire"));
                        wprintz(w_monster_info_border, c_light_gray, " %s", _("to shoot"));
                    }
                    wprintw(w_monster_info_border, " >");
                }

                draw_scrollbar(w_monsters_border, iActive, iMaxRows,
                               static_cast<int>(monster_list.size()), point_south);
            }

            wnoutrefresh(w_monsters_border);
            wnoutrefresh(w_monster_info_border);
            wnoutrefresh(w_monsters);
            wnoutrefresh(w_monster_info);
        }
    });

    std::optional<tripoint_bub_ms> trail_start;
    std::optional<tripoint_bub_ms> trail_end;
    bool trail_end_x = false;
    const auto trail_cb = create_trail_callback(trail_start, trail_end, trail_end_x);
    session.add_draw_callback(trail_cb);

    do {
        if (action == "UP") {
            iActive--;
            if (iActive < 0) {
                if (monster_list.empty()) {
                    iActive = 0;
                } else {
                    iActive = static_cast<int>(monster_list.size()) - 1;
                }
            }
        } else if (action == "DOWN") {
            iActive++;
            if (iActive >= static_cast<int>(monster_list.size())) { iActive = 0; }
        } else if (action == "NEXT_TAB" || action == "PREV_TAB") {
            vmenu_tab_delta = action == "NEXT_TAB" ? 1 : -1;
            u.view_offset = stored_view_offset;
            return menu_result::CHANGE_TAB;
        } else if (action == "SAFEMODE_BLACKLIST_REMOVE") {
            const auto m = dynamic_cast<monster*>(cCurMon);
            const std::string monName = (m != nullptr) ? m->name() : "human";

            if (get_safemode().has_rule(monName, Attitude::A_ANY)) {
                get_safemode().remove_rule(monName, Attitude::A_ANY);
            }
        } else if (action == "SAFEMODE_BLACKLIST_ADD") {
            if (!get_safemode().empty()) {
                const auto m = dynamic_cast<monster*>(cCurMon);
                const std::string monName = (m != nullptr) ? m->name() : "human";

                get_safemode().add_rule(
                    monName, Attitude::A_ANY, get_option<int>("SAFEMODEPROXIMITY"),
                    RULE_BLACKLISTED);
            }
        } else if (action == "look") {
            hide_ui = true;
            ui.mark_resize();
            look_around::show(session);
            hide_ui = false;
            ui.mark_resize();
        } else if (action == "fire") {
            if (cCurMon != nullptr && rl_dist(u.bub_pos(), cCurMon->bub_pos()) <= max_gun_range) {
                u.last_target = session.shared_from(*cCurMon);
                u.recoil = MAX_RECOIL;
                u.view_offset = stored_view_offset;
                return menu_result::FIRE;
            }
        }

        if (iActive >= 0 && static_cast<size_t>(iActive) < monster_list.size()) {
            cCurMon = monster_list[iActive];
            iActivePos = cCurMon->bub_pos() - u.bub_pos();
            centerlistview(iActivePos, width);
            trail_start = u.bub_pos();
            trail_end = cCurMon->bub_pos();
            // Actually accessed from the terrain overlay callback `trail_cb` in the
            // call to `ui_manager::redraw`.
            // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
            trail_end_x = false;
        } else {
            cCurMon = nullptr;
            iActivePos = tripoint_rel_ms::zero();
            u.view_offset = stored_view_offset;
            trail_start = trail_end = std::nullopt;
        }
        session.invalidate_main_ui_adaptor();

        ui_manager::redraw();

        action = ctxt.handle_input();
    } while (action != "QUIT");

    u.view_offset = stored_view_offset;

    return menu_result::QUIT;
}
