#include "avatar.h"
#include "cached_options.h"
#include "cata_utility.h"
#include "clzones.h"
#include "color.h"
#include "coordinates.h"
#include "cursesport.h"
#include "faction.h"
#include "game.h"
#include "input.h"
#include "line.h"
#include "map/map.h"
#include "memory_fast.h"
#include "options.h"
#include "output.h"
#include "overmap/overmap_ui.h"
#include "point.h"
#include "popup.h"
#include "translations.h"
#include "type_id.h"
#include "ui.h"
#include "ui/look_around.h"
#include "ui/zone_editor_state.h"
#include "ui/zone_preview.h"
#include "ui_manager.h"
#include "zone_draw_options.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

auto zone_editor::create_preview_callback(const preview_options& options) -> std::function<void()> {
    auto& zone_start = options.zone_start;
    auto& zone_end = options.zone_end;
    auto& zone_cursor = options.zone_cursor;
    auto point_generator = options.point_generator;
    const auto is_moving_zone = options.is_moving_zone;
    return [&, point_generator = std::move(point_generator), is_moving_zone]() {
        if (zone_cursor) {
            if (is_moving_zone) {
                // Use midpoint function? At least this works, but it's ugly.
                g->draw_cursor(abs_to_bub(
                    tripoint_abs_ms((zone_start.value().raw() + zone_end.value().raw()) / 2)));
            } else {
                if (zone_end) {
                    g->draw_cursor(abs_to_bub(zone_end.value()));
                } else if (zone_start) {
                    g->draw_cursor(abs_to_bub(zone_start.value()));
                }
            }
        }
        if (zone_start && zone_end) {
            const point_rel_ms offset2(
                ::get_avatar().view_offset.xy()
                + point_rel_ms(::get_avatar().bub_pos().x() - getmaxx(g->w_terrain) / 2,
                               ::get_avatar().bub_pos().y() - getmaxy(g->w_terrain) / 2));

            tripoint_rel_ms offset;
#if defined(TILES)
            if (use_tiles) {
                offset = tripoint_rel_ms::zero(); // TILES
            } else {
#endif
                offset = tripoint_rel_ms(offset2, 0); // CURSES
#if defined(TILES)
            }
#endif

            const tripoint_abs_ms
                start(std::min(zone_start->x(), zone_end->x()),
                      std::min(zone_start->y(), zone_end->y()), zone_end->z());
            const tripoint_abs_ms
                end(std::max(zone_start->x(), zone_end->x()),
                    std::max(zone_start->y(), zone_end->y()), zone_end->z());
            auto points = std::vector<tripoint_bub_ms>();
            if (point_generator) { points = point_generator(start, end); }
            auto zone_options = zone_draw_options{
                .start = abs_to_bub(start),
                .end = abs_to_bub(end),
                .offset = offset,
                .points = std::move(points)};
            g->draw_zones(zone_options);
        }
    };
}

namespace {

auto zones_manager_shortcuts(
    const catacurses::window& w_info, const bool overlay_enabled, const bool submap_grid_enabled)
    -> void {
    werase(w_info);

    int tmpx = 1;
    tmpx += shortcut_print(w_info, point(tmpx, 0), c_white, c_light_green, _("<A>dd")) + 2;
    tmpx += shortcut_print(w_info, point(tmpx, 0), c_white, c_light_green, _("<R>emove")) + 2;
    tmpx += shortcut_print(w_info, point(tmpx, 0), c_white, c_light_green, _("<E>nable")) + 2;
    shortcut_print(w_info, point(tmpx, 0), c_white, c_light_green, _("<D>isable"));

    tmpx = 1;
    tmpx +=
        shortcut_print(w_info, point(tmpx, 1), c_white, c_light_green, _("<+-> Move up/down")) + 2;
    shortcut_print(w_info, point(tmpx, 1), c_white, c_light_green, _("<Enter>-Edit"));

    tmpx = 1;
    tmpx +=
        shortcut_print(
            w_info, point(tmpx, 2), c_white, c_light_green, _("<S>how all / hide distant"))
        + 2;
    shortcut_print(w_info, point(tmpx, 2), c_white, c_light_green, _("<M>ap"));

    tmpx = 1;
    const nc_color overlay_color = overlay_enabled ? c_light_green : c_white;
    shortcut_print(w_info, point(tmpx, 3), c_white, overlay_color, _("<O> - Toggle Overlays"));
    tmpx += shortcut_print(w_info, point(tmpx, 3), c_white, c_light_green, "  ") + 1;
    const nc_color submap_color = submap_grid_enabled ? c_light_green : c_white;
    shortcut_print(w_info, point(tmpx, 3), c_white, submap_color, _("<G> - Submap grid"));

    wnoutrefresh(w_info);
}

auto zones_manager_draw_borders(
    const catacurses::window& w_border, const catacurses::window& w_info_border,
    const int iInfoHeight, const int width) -> void {
    for (int i = 1; i < TERMX; ++i) {
        if (i < width) {
            mvwputch(w_border, point(i, 0), c_light_gray, LINE_OXOX); // -
            mvwputch(w_border, point(i, TERMY - iInfoHeight - 1), c_light_gray,
                     LINE_OXOX); // -
        }

        if (i < TERMY - iInfoHeight) {
            mvwputch(w_border, point(0, i), c_light_gray, LINE_XOXO);         // |
            mvwputch(w_border, point(width - 1, i), c_light_gray, LINE_XOXO); // |
        }
    }

    mvwputch(w_border, point_zero, c_light_gray, LINE_OXXO);          // |^
    mvwputch(w_border, point(width - 1, 0), c_light_gray, LINE_OOXX); // ^|

    mvwputch(w_border, point(0, TERMY - iInfoHeight - 1), c_light_gray,
             LINE_XXXO); // |-
    mvwputch(w_border, point(width - 1, TERMY - iInfoHeight - 1), c_light_gray,
             LINE_XOXX); // -|

    mvwprintz(w_border, point(2, 0), c_white, _("Zones manager"));
    wnoutrefresh(w_border);

    for (int j = 0; j < iInfoHeight - 1; ++j) {
        mvwputch(w_info_border, point(0, j), c_light_gray, LINE_XOXO);
        mvwputch(w_info_border, point(width - 1, j), c_light_gray, LINE_XOXO);
    }

    for (int j = 0; j < width - 1; ++j) {
        mvwputch(w_info_border, point(j, iInfoHeight - 1), c_light_gray, LINE_OXOX);
    }

    mvwputch(w_info_border, point(0, iInfoHeight - 1), c_light_gray, LINE_XXOO);
    mvwputch(w_info_border, point(width - 1, iInfoHeight - 1), c_light_gray, LINE_XOOX);
    wnoutrefresh(w_info_border);
}

} // namespace

auto zone_editor::overlay_enabled(const game& session) -> bool {
    return session.zone_editor_ui->overlay_enabled;
}

auto zone_editor::toggle_overlay(game& session) -> void {
    auto& enabled = session.zone_editor_ui->overlay_enabled;
    enabled = !enabled;
}

auto zone_editor::is_open(const game& session) -> bool { return session.zone_editor_ui->open; }

auto zone_editor::submap_grid_enabled(const game& session) -> bool {
    return session.zone_editor_ui->submap_grid_enabled;
}

auto zone_editor::show(game& session) -> void { session.zone_editor_ui->show(session); }

auto zone_editor_state::show(game& session) -> void {
    auto& u = session.u;
    const auto stored_view_offset = u.view_offset;

    u.view_offset = tripoint_rel_ms::zero();

    const int zone_ui_height = 12;
    const int zone_options_height = 7;

    const int width = 45;

    int offsetX = 0;
    int max_rows = 0;

    catacurses::window w_zones;
    catacurses::window w_zones_border;
    catacurses::window w_zones_info;
    catacurses::window w_zones_info_border;
    catacurses::window w_zones_options;

    bool show = true;

    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) {
        if (!show) {
            ui.position(point_zero, point_zero);
            return;
        }
        offsetX = get_option<std::string>("SIDEBAR_POSITION") != "left" ? TERMX - width : 0;
        const int w_zone_height = TERMY - zone_ui_height;
        max_rows = w_zone_height - 2;
        w_zones = catacurses::newwin(w_zone_height - 2, width - 2, point(offsetX + 1, 1));
        w_zones_border = catacurses::newwin(w_zone_height, width, point(offsetX, 0));
        w_zones_info = catacurses::newwin(
            zone_ui_height - zone_options_height - 1, width - 2, point(offsetX + 1, w_zone_height));
        w_zones_info_border =
            catacurses::newwin(zone_ui_height, width, point(offsetX, w_zone_height));
        w_zones_options = catacurses::newwin(
            zone_options_height - 1, width - 2, point(offsetX + 1, TERMY - zone_options_height));

        ui.position(point(offsetX, 0), point(width, TERMY));
    });
    ui.mark_resize();

    std::string action;
    input_context ctxt("ZONES_MANAGER");
    ctxt.register_cardinal();
    ctxt.register_action("CONFIRM");
    ctxt.register_action("QUIT");
    ctxt.register_action("ADD_ZONE");
    ctxt.register_action("REMOVE_ZONE");
    ctxt.register_action("MOVE_ZONE_UP");
    ctxt.register_action("MOVE_ZONE_DOWN");
    ctxt.register_action("SHOW_ZONE_ON_MAP");
    ctxt.register_action("ENABLE_ZONE");
    ctxt.register_action("DISABLE_ZONE");
    ctxt.register_action("SHOW_ALL_ZONES");
    ctxt.register_action("TOGGLE_ZONE_OVERLAY");
    ctxt.register_action("debug_submap_grid");
    ctxt.register_action("HELP_KEYBINDINGS");

    auto& mgr = zone_manager::get_manager();
    int start_index = 0;
    int active_index = 0;
    bool stuff_changed = false;
    bool show_all_zones = false;
    int zone_cnt = 0;

    // get zones on the same z-level, with distance between player and
    // zone center point <= 50 or all zones, if show_all_zones is true
    auto get_zones = [&]() {
        std::vector<zone_manager::ref_zone_data> zones;
        if (show_all_zones) {
            zones = mgr.get_zones();
        } else {
            const auto& u_abs_pos = u.abs_pos();
            for (zone_manager::ref_zone_data& ref : mgr.get_zones()) {
                const auto& zone_abs_pos = ref.get().get_center_point();
                if (u_abs_pos.z() == zone_abs_pos.z() && rl_dist(u_abs_pos, zone_abs_pos) <= 50) {
                    zones.emplace_back(ref);
                }
            }
        }
        zone_cnt = static_cast<int>(zones.size());
        return zones;
    };

    auto zones = get_zones();

    auto zones_manager_options = [&]() {
        werase(w_zones_options);

        if (zone_cnt > 0) {
            const auto& zone = zones[active_index].get();

            if (zone.has_options()) {
                const auto& descriptions = zone.get_options().get_descriptions();

                // NOLINTNEXTLINE(cata-use-named-point-constants)
                mvwprintz(w_zones_options, point(1, 0), c_white, _("Options"));

                int y = 1;
                for (const auto& desc : descriptions) {
                    mvwprintz(w_zones_options, point(3, y), c_white, desc.first);
                    mvwprintz(w_zones_options, point(20, y), c_white, desc.second);
                    y++;
                }
            }
        }

        wnoutrefresh(w_zones_options);
    };

    std::optional<tripoint_abs_ms> zone_start;
    std::optional<tripoint_abs_ms> zone_end;
    auto zone_cursor = false;
    auto current_zone_type = zone_type_id();
    shared_ptr_fast<const blueprint_options> current_bp_options;
    static const auto zone_construction_blueprint = zone_type_id("CONSTRUCTION_BLUEPRINT");
    auto zone_point_generator = [&](const tripoint_abs_ms& start, const tripoint_abs_ms& end)
        -> std::vector<tripoint_bub_ms> {
        if (current_zone_type == zone_construction_blueprint) {
            if (current_bp_options) {
                const std::vector<tripoint_abs_ms> covered_points =
                    current_bp_options->get_covered_points(start, end);
                auto points =
                    covered_points
                    | std::views::transform([](const tripoint_abs_ms& p) { return abs_to_bub(p); })
                    | std::ranges::to<std::vector>();
                return points;
            }
        }
        return std::vector<tripoint_bub_ms>();
    };
    auto zone_cb = make_shared_fast<game::draw_callback_t>(zone_editor::create_preview_callback({
        .zone_start = zone_start,
        .zone_end = zone_end,
        .zone_cursor = zone_cursor,
        .point_generator = zone_point_generator,
    }));
    session.add_draw_callback(zone_cb);

    auto query_position = [&]() -> std::optional<std::pair<tripoint_abs_ms, tripoint_abs_ms>> {
        on_out_of_scope invalidate_current_ui([&]() { ui.mark_resize(); });
        restore_on_out_of_scope<bool> show_prev(show);
        restore_on_out_of_scope<std::optional<tripoint_abs_ms>> zone_start_prev(zone_start);
        restore_on_out_of_scope<std::optional<tripoint_abs_ms>> zone_end_prev(zone_end);
        restore_on_out_of_scope<bool> zone_cursor_prev(zone_cursor);
        show = false;
        zone_start = std::nullopt;
        zone_end = std::nullopt;
        zone_cursor = true;
        ui.mark_resize();

        static_popup popup;
        popup.on_top(true);
        popup.message("%s", _("Select first point."));

        auto center = u.bub_pos() + u.view_offset;

        const look_around_result first =
            look_around::show(session, /*show_window=*/false, center, center, false, true, false);
        if (first.position) {
            popup.message("%s", _("Select second point."));

            const look_around_result second = look_around::
                show(session,
                     /*show_window=*/false, center, *first.position, true, true, false);
            if (second.position) {
                auto first_abs = bub_to_abs(tripoint_bub_ms(
                    std::min(first.position->x(), second.position->x()),
                    std::min(first.position->y(), second.position->y()),
                    std::min(first.position->z(), second.position->z())));
                auto second_abs = bub_to_abs(tripoint_bub_ms(
                    std::max(first.position->x(), second.position->x()),
                    std::max(first.position->y(), second.position->y()),
                    std::max(first.position->z(), second.position->z())));
                return std::pair<tripoint_abs_ms, tripoint_abs_ms>(first_abs, second_abs);
            }
        }

        return std::nullopt;
    };

    ui.on_redraw([&](const ui_adaptor&) {
        if (!show) { return; }
        zones_manager_draw_borders(w_zones_border, w_zones_info_border, zone_ui_height, width);
        zones_manager_shortcuts(
            w_zones_info, overlay_enabled,
            session.debug_submap_grid_overlay || submap_grid_enabled);

        if (zone_cnt == 0) {
            werase(w_zones);
            mvwprintz(w_zones, point(2, 5), c_white, _("No Zones defined."));

        } else {
            werase(w_zones);

            calcStartPos(start_index, active_index, max_rows, zone_cnt);

            draw_scrollbar(w_zones_border, active_index, max_rows, zone_cnt, point_south);
            wnoutrefresh(w_zones_border);

            int iNum = 0;

            auto player_absolute_pos = u.abs_pos();

            // Display saved zones
            for (auto& i : zones) {
                if (iNum >= start_index
                    && iNum < start_index + ((max_rows > zone_cnt) ? zone_cnt : max_rows)) {
                    const auto& zone = i.get();

                    nc_color colorLine = (zone.get_enabled()) ? c_white : c_light_gray;

                    if (iNum == active_index) {
                        mvwprintz(w_zones, point(0, iNum - start_index), c_yellow, "%s", ">>");
                        colorLine = (zone.get_enabled()) ? c_light_green : c_green;
                    }

                    // Draw Zone name
                    mvwprintz(w_zones, point(3, iNum - start_index), colorLine,
                              trim_by_length(zone.get_name(), 15));

                    // Draw Type name
                    mvwprintz(w_zones, point(20, iNum - start_index), colorLine,
                              mgr.get_name_from_type(zone.get_type()));

                    auto center = zone.get_center_point();

                    // Draw direction + distance
                    mvwprintz(w_zones, point(32, iNum - start_index), colorLine, "%*d %s", 5,
                              static_cast<int>(trig_dist(player_absolute_pos, center)),
                              direction_name_short(direction_from(player_absolute_pos, center)));

                    // Draw Vehicle Indicator
                    mvwprintz(w_zones, point(41, iNum - start_index), colorLine,
                              zone.get_is_vehicle() ? "*" : "");
                }
                iNum++;
            }

            // Display zone options
            zones_manager_options();
        }

        wnoutrefresh(w_zones);
    });

    open = true;
    do {
        if (action == "ADD_ZONE") {
            do { // not a loop, just for quick bailing out if canceled
                const auto maybe_id = mgr.query_type();
                if (!maybe_id.has_value()) { break; }

                const zone_type_id& id = maybe_id.value();
                auto options = zone_options::create(id);

                if (!options->query_at_creation()) { break; }

                auto default_name = options->get_zone_name_suggestion();
                if (default_name.empty()) { default_name = mgr.get_name_from_type(id); }
                const auto maybe_name = mgr.query_name(default_name);
                if (!maybe_name.has_value()) { break; }
                const std::string& name = maybe_name.value();

                current_zone_type = id;
                current_bp_options = std::dynamic_pointer_cast<const blueprint_options>(options);
                std::optional<std::pair<tripoint_abs_ms, tripoint_abs_ms>> position;
                position = query_position();
                if (!position) { break; }

                mgr.add(name, id, u.get_faction()->id, false, true, position->first,
                        position->second, options);

                zones = get_zones();
                active_index = zone_cnt - 1;

                stuff_changed = true;
            } while (false);
        } else if (action == "SHOW_ALL_ZONES") {
            show_all_zones = !show_all_zones;
            zones = get_zones();
            active_index = 0;
        } else if (action == "TOGGLE_ZONE_OVERLAY") {
            overlay_enabled = !overlay_enabled;
        } else if (action == "debug_submap_grid") {
            submap_grid_enabled = !submap_grid_enabled;
        } else if (zone_cnt > 0) {
            if (action == "UP") {
                active_index--;
                if (active_index < 0) { active_index = zone_cnt - 1; }
            } else if (action == "DOWN") {
                active_index++;
                if (active_index >= zone_cnt) { active_index = 0; }
            } else if (action == "REMOVE_ZONE") {
                if (active_index < zone_cnt) {
                    mgr.remove(zones[active_index]);
                    zones = get_zones();
                    active_index--;

                    active_index = std::max(active_index, 0);
                }
                stuff_changed = true;

            } else if (action == "CONFIRM") {
                auto& zone = zones[active_index].get();

                uilist as_m;
                as_m.text = _("What do you want to change:");
                as_m.entries.emplace_back(1, true, '1', _("Edit name"));
                as_m.entries.emplace_back(2, true, '2', _("Edit type"));
                as_m.entries.emplace_back(
                    3, zone.get_options().has_options(), '3',
                    zone.get_type() == zone_type_id("LOOT_CUSTOM")
                        ? _("Edit filter")
                        : _("Edit options"));
                as_m.entries.emplace_back(4, !zone.get_is_vehicle(), '4', _("Edit position"));
                // TODO: Enable moving vzone after vehicle zone can be bigger than 1*1
                as_m.entries.emplace_back(5, !zone.get_is_vehicle(), '5', _("Move position"));
                as_m.query();

                switch (as_m.ret) {
                    case 1:
                        if (zone.set_name()) { stuff_changed = true; }
                        break;
                    case 2:
                        if (zone.set_type()) { stuff_changed = true; }
                        break;
                    case 3:
                        if (zone.get_options().query()) { stuff_changed = true; }
                        break;
                    case 4: {
                        const auto pos = query_position();
                        if (pos
                            && (pos->first != zone.get_start_point()
                                || pos->second != zone.get_end_point())) {
                            zone.set_position(*pos);
                            stuff_changed = true;
                        }
                        break;
                    }
                    case 5: {
                        on_out_of_scope invalidate_current_ui([&]() { ui.mark_resize(); });
                        restore_on_out_of_scope<bool> show_prev(show);
                        restore_on_out_of_scope<std::optional<tripoint_abs_ms>> zone_start_prev(
                            zone_start);
                        restore_on_out_of_scope<std::optional<tripoint_abs_ms>> zone_end_prev(
                            zone_end);
                        restore_on_out_of_scope<bool> zone_cursor_prev(zone_cursor);
                        show = false;
                        zone_start = std::nullopt;
                        zone_end = std::nullopt;
                        zone_cursor = true;
                        ui.mark_resize();
                        static_popup message_pop;
                        message_pop.on_top(true);
                        message_pop.message("%s", _("Moving zone."));
                        const auto zone_local_start_point = abs_to_bub(zone.get_start_point());
                        const auto zone_local_end_point = abs_to_bub(zone.get_end_point());
                        // local position of the zone center, used to calculate the u.view_offset,
                        // could center the screen to the position it represents
                        auto view_center = abs_to_bub(zone.get_center_point());
                        const look_around_result result_local = look_around::
                            show(session, false, view_center, zone_local_start_point, false, false,
                                 false, true, zone_local_end_point);
                        if (result_local.position) {
                            const auto new_start_point = bub_to_abs(*result_local.position);
                            if (new_start_point == zone.get_start_point()) {
                                break; // Nothing changed, don't save
                            }

                            const auto new_end_point =
                                zone.get_end_point() - zone.get_start_point() + new_start_point;
                            zone.set_position(std::pair<tripoint_abs_ms, tripoint_abs_ms>(
                                new_start_point, new_end_point));
                            stuff_changed = true;
                        }
                    } break;
                    default:
                        break;
                }

            } else if (action == "MOVE_ZONE_UP" && zone_cnt > 1) {
                if (active_index < zone_cnt - 1) {
                    mgr.swap(zones[active_index], zones[active_index + 1]);
                    zones = get_zones();
                    active_index++;
                }
                stuff_changed = true;

            } else if (action == "MOVE_ZONE_DOWN" && zone_cnt > 1) {
                if (active_index > 0) {
                    mgr.swap(zones[active_index], zones[active_index - 1]);
                    zones = get_zones();
                    active_index--;
                }
                stuff_changed = true;

            } else if (action == "SHOW_ZONE_ON_MAP") {
                // show zone position on overmap;
                tripoint_abs_omt player_overmap_position = u.abs_omt_pos();
                // TODO: fix point types
                tripoint_abs_omt zone_overmap(
                    project_to<coords::omt>(zones[active_index].get().get_center_point()));

                ui::omap::display_zones(player_overmap_position, zone_overmap, active_index);
            } else if (action == "ENABLE_ZONE") {
                zones[active_index].get().set_enabled(true);

                stuff_changed = true;

            } else if (action == "DISABLE_ZONE") {
                zones[active_index].get().set_enabled(false);

                stuff_changed = true;
            }
        }

        if (zone_cnt > 0) {
            const auto& zone = zones[active_index].get();
            zone_start = zone.get_start_point();
            zone_end = zone.get_end_point();
            current_zone_type = zone.get_type();
            current_bp_options = std::dynamic_pointer_cast<const blueprint_options>(
                zone.get_options_ptr());
        } else {
            zone_start = zone_end = std::nullopt;
            current_zone_type = zone_type_id();
            current_bp_options = nullptr;
        }

        session.invalidate_main_ui_adaptor();

        ui_manager::redraw();

        // Wait for input
        action = ctxt.handle_input();
    } while (action != "QUIT");
    open = false;
    ctxt.reset_timeout();
    zone_cb = nullptr;

    if (stuff_changed) {
        auto& zones = zone_manager::get_manager();
        if (query_yn(_("Save changes?"))) {
            zones.save_zones();
        } else {
            zones.load_zones();
        }

        zones.cache_data();
    }

    u.view_offset = stored_view_offset;
}
