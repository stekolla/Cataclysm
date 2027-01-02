#include "veh_interact.h"

#include "../overmap/overmapbuffer.h"
#include "activity_handlers.h"
#include "avatar.h"
#include "avatar_functions.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "character_functions.h"
#include "character_id.h"
#include "debug.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "game.h"
#include "game/creature_lookup.h"
#include "game_constants.h"
#include "handle_liquid.h"
#include "item.h"
#include "item/fuel_constants.h"
#include "item/tool_quality_constants.h"
#include "item_contents.h"
#include "itype.h"
#include "map/map.h"
#include "map/map_selector.h"
#include "messages.h"
#include "monster.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "player.h"
#include "player_activity.h"
#include "point.h"
#include "requirements.h"
#include "skill.h"
#include "string_formatter.h"
#include "string_id.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "tileray.h"
#include "translations.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/catalogue_tree.h"
#include "ui/look_around.h"
#include "ui/menu_style.h"
#include "ui/sectioned_summary.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"
#include "units.h"
#include "units_utility.h"
#include "utils/scaled_by.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "veh_utils.h"
#include "vehicle.h"
#include "vehicle_display.h"
#include "vehicle_part.h"
#include "vehicle_selector.h"
#include "vehicle_work.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "wheel_dimensions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <utility>

#if defined(TILES)
#    include "cata_tiles.h"
#    include "sdltiles.h"
#endif

static const itype_id fuel_type_battery("battery");

static const itype_id itype_battery("battery");
static const itype_id itype_plut_cell("plut_cell");

static const skill_id skill_mechanics("mechanics");

static const quality_id qual_HOSE("HOSE");
static const quality_id qual_JACK("JACK");
static const quality_id qual_LIFT("LIFT");
static const quality_id qual_SELF_JACK("SELF_JACK");

static const trait_id trait_DEBUG_HS("DEBUG_HS");
static const trait_id trait_DEBUG_HT("DEBUG_HT");

static const activity_id ACT_VEHICLE("ACT_VEHICLE");

static const std::string flag_MOUNTABLE("MOUNTABLE");

namespace {

auto spawn_debug_install_base(const vpart_info& vpinfo) -> detached_ptr<item> {
    auto spawned = item::spawn(vpinfo.item);
    if (vpinfo.fuel_type == fuel_type_battery && spawned->ammo_capacity() > 0) {
        spawned->ammo_set(spawned->ammo_default(), -1);
    }
    return spawned;
}

} // namespace

static inline auto status_color(bool status) -> std::string {
    return status ? "<color_green>" : "<color_red>";
}
// cap JACK requirements to support arbitrarily large vehicles
static auto jack_quality(const vehicle& veh) -> double {
    constexpr units::mass JACK_LIMIT = 8500_kilogram;
    const units::quantity<double, units::mass::unit_type> mass =
        std::min(veh.total_mass(), JACK_LIMIT);
    return std::ceil(mass / TOOL_LIFT_FACTOR);
}

/** Can part currently be reloaded with anything? */
static auto can_refill = [](const vehicle_part& pt) { return pt.can_reload(); };

void act_vehicle_siphon(vehicle* veh);
void act_vehicle_unload_fuel(vehicle* veh);

auto veh_interact::serialize_activity() -> std::unique_ptr<player_activity> {
    const auto& you = get_avatar();
    const auto* pt = sel_vehicle_part;
    const auto* vp = sel_vpart_info;

    if (sel_cmd == 'q' || sel_cmd == ' ' || !vp) { return std::make_unique<player_activity>(); }

    int time = 1000;
    switch (sel_cmd) {
        case 'i':
            time = vp->install_time(you);
            break;
        case 'r':
            if (pt != nullptr) {
                if (pt->is_broken()) {
                    time = vp->install_time(you);
                } else if (pt->base->max_damage() > 0) {
                    time = utils::scaled_by({
                        .total = vp->repair_time(you),
                        .cur = pt->base->damage(),
                        .max = pt->base->max_damage(),
                    });
                }
            }
            break;
        case 'o':
            time = vp->removal_time(you);
            break;
        default:
            break;
    }
    if (you.has_trait(trait_DEBUG_HT)) { time = 1; }
    time = std::max(1, time);
    std::unique_ptr<player_activity> res =
        std::make_unique<player_activity>(ACT_VEHICLE, time, static_cast<int>(sel_cmd));

    // if we're working on an existing part, use that part as the reference point
    // otherwise (e.g. installing a new frame), just use part 0
    const vehicle_part* vpt = pt ? pt : &veh->part(0);
    const auto q = bub_to_abs(veh->bub_part_location(*vpt));
    for (const tripoint_abs_ms& p : veh->get_points(true)) { res->coord_set.insert(p); }
    res->values.push_back(q.x());                   // values[0]
    res->values.push_back(q.y());                   // values[1]
    res->values.push_back(q.z());                   // values[2]
    res->values.push_back(vehicle_cursor.x());      // values[3]
    res->values.push_back(vehicle_cursor.y());      // values[4]
    res->values.push_back(vehicle_cursor.z());      // values[5]
    res->values.push_back(veh->index_of_part(vpt)); // values[6]
    res->str_values.push_back(vp->get_id().str());
    if (target) { res->targets.emplace_back(target); }
    // Keep the refill source first. A part's base item survives reindexing and frame shifts.
    if (pt) { res->targets.emplace_back(pt->get_base()); }

    return res;
}

namespace {
// Only the avatar's current editor can return here. These pointers are identity
// checks, never dereferenced. Activities move between owners without moving the object.
struct work_context {
    const player_activity* activity;
    const vehicle* target;
    bool classic;
    bool systems;
    std::string filter;
    std::string focus;
    std::string search;
    int zoom;
    vehicle_view view;
    int result = -1;
    bool completed = false;
};
std::optional<work_context> pending_work;
const player_activity* returning_work = nullptr;
} // namespace

void veh_interact::track_work(const player_activity& act) {
    if (pending_work) { pending_work->activity = &act; }
}

void veh_interact::clear_work_context() { pending_work.reset(); }

void veh_interact::resume(const player_activity& act, vehicle& veh, tripoint_mnt_veh cursor) {
    restore_on_out_of_scope<const player_activity*> previous(returning_work);
    returning_work = &act;
    g->exam_vehicle(veh, cursor);
}

auto veh_interact::run(vehicle& veh, tripoint_mnt_veh p) -> std::unique_ptr<player_activity> {
    veh_interact vehint(veh, p);
    // Keep the release entry point until the remaining work views pass parity checks.
#if !defined(CATA_DEVELOPMENT_BUILD)
    vehint.classic_layout = true;
#endif
    // An unrelated examination consumes no state from an interrupted job.
    auto previous = std::exchange(pending_work, std::nullopt);
    if (returning_work && previous && previous->activity == returning_work
        && previous->target == &veh && previous->completed) {
        vehint.classic_layout = previous->classic;
        vehint.install_filter = std::move(previous->filter);
        vehint.install_focus = std::move(previous->focus);
        vehint.search_focus = std::move(previous->search);
        vehint.preview_zoom = previous->zoom;
        vehint.preview_view = previous->view;
        vehint.tabs.select(installed);
        if (previous->result >= 0 && previous->result < veh.part_count()) {
            vehint.focus_part(previous->result);
            if (previous->systems) {
                vehint.calc_overview();
                const auto found =
                    std::ranges::find(vehint.overview_opts, previous->result, &part_option::index);
                if (found != vehint.overview_opts.end()) {
                    vehint.system_index = found - vehint.overview_opts.begin();
                    vehint.tabs.select(systems);
                }
            }
        }
    }
    vehint.do_main_loop();
    auto act = vehint.serialize_activity();
    if (*act) {
        pending_work = work_context{
            nullptr,
            &veh,
            vehint.classic_layout,
            vehint.sel_cmd == 'f' && vehint.tabs.active() == systems,
            std::move(vehint.install_filter),
            std::move(vehint.install_focus),
            std::move(vehint.search_focus),
            vehint.preview_zoom,
            vehint.preview_view};
    }
    return act;
}

auto veh_interact::select_part(
    const vehicle& veh, const part_selector& sel, const std::string& title) -> vehicle_part& {
    static vehicle_part null_part;
    vehicle_part* res = &null_part;

    auto act = [&](const vehicle_part& pt) { res = const_cast<vehicle_part*>(&pt); };
    std::function<bool(const vpart_reference&)> sel_wrapper = [sel](const vpart_reference& vpr) {
        return sel(vpr.part());
    };

    const vehicle_part_range vpr = veh.get_all_parts();
    int opts = std::count_if(vpr.begin(), vpr.end(), sel_wrapper);

    if (opts == 1) {
        act(std::find_if(vpr.begin(), vpr.end(), sel_wrapper)->part());

    } else if (opts != 0) {
        veh_interact vehint(const_cast<vehicle&>(veh));
        vehint.classic_layout = true;
        vehint.title = title.empty() ? _("Select part") : title;
        vehint.overview(sel, act);
    }

    return *res;
}

struct veh_interact::install_info_t {
    input_context context{"VEH_INTERACT"};
    catalogue::tree tree;
    int offset = 0;
    int rows = 1;
    int scroll = 0;
    bool ready = false;
    std::string blocker;
};

/**
 * Creates a blank veh_interact window.
 */
veh_interact::veh_interact(vehicle& veh, tripoint_mnt_veh p)
    : vehicle_cursor(p),
      veh(&veh),
      main_context("VEH_INTERACT"),
      tabs({{roadside, _("Overview")},
            {installed, _("Parts")},
            {systems, _("Systems")},
            {statistics, _("Statistics")}}) {
    stored_view_offset = get_avatar().view_offset;
    get_avatar().view_offset = tripoint_rel_ms::zero();

    // Only build the shapes map once
    for (const auto& vp : vpart_info::get_all()) {
        vpart_shapes[vp.name() + vp.item.str()].push_back(&vp);
    }

    main_context.register_directions();
    main_context.register_action("QUIT");
    main_context.register_action("INSTALL");
    main_context.register_action("REPAIR");
    main_context.register_action("MEND");
    main_context.register_action("REFILL");
    main_context.register_action("REMOVE");
    main_context.register_action("RENAME");
    main_context.register_action("SIPHON");
    main_context.register_action("UNLOAD");
    main_context.register_action("ASSIGN_CREW");
    main_context.register_action("CHANGE_SHAPE");
    main_context.register_action("RELABEL");
    main_context.register_action("PREV_TAB");
    main_context.register_action("NEXT_TAB");
    main_context.register_action("OVERVIEW_DOWN");
    main_context.register_action("OVERVIEW_UP");
    main_context.register_action("FUEL_LIST_DOWN");
    main_context.register_action("FUEL_LIST_UP");
    main_context.register_action("DESC_LIST_DOWN");
    main_context.register_action("DESC_LIST_UP");
    main_context.register_action("PARTS_LIST_DOWN");
    main_context.register_action("PARTS_LIST_UP");
    main_context.register_action("CONFIRM");
    main_context.register_action("HELP_KEYBINDINGS");
    main_context.register_action("FILTER");
    main_context.register_action("VEHICLE_PREVIEW");
    main_context.register_action("ZOOM_IN");
    main_context.register_action("ZOOM_OUT");
    main_context.register_action("ANY_INPUT");

    count_durability();
    cache_tool_availability();
    // Initialize info of selected parts
    move_cursor(tripoint_rel_veh::zero());
}

veh_interact::~veh_interact() { get_avatar().view_offset = stored_view_offset; }

void veh_interact::allocate_windows() {

    // grid window
    const point grid(point_south_east);
    const int grid_w = TERMX - 2; // exterior borders take 2
    const int grid_h = TERMY - 2; // exterior borders take 2

    const int mode_h = 1;
    const int name_h = 1;

    page_size = grid_h - (mode_h + stats_h + name_h) - 2;

    const int pane_y = grid.y + mode_h + 1;

    const int pane_w = (grid_w / 3) - 1;

    const int disp_w = grid_w - (pane_w * 2) - 2;
#if defined(TILES)
    // Larger display area when using graphical tiles mode
    const bool use_tiles_layout = get_option<bool>("VEHICLE_EDIT_TILES") && tilecontext;
    const int disp_h = page_size * (use_tiles_layout ? 0.65 : 0.45);
#else
    const int disp_h = page_size * 0.45;
#endif
    const int parts_h = page_size - disp_h;
    const int parts_y = pane_y + disp_h;

    const int name_y = pane_y + page_size + 1;
    const int stats_y = name_y + name_h;

    const int list_x = grid.x + disp_w + 1;
    const int msg_x = list_x + pane_w + 1;

    // covers right part of w_name and w_stats in vertical/hybrid
    const int details_y = name_y;
    const int details_x = list_x;

    const int details_h = 7;
    const int details_w = grid.x + grid_w - details_x;

    // make the windows
    w_border = text_grid(point_zero, point(TERMX, TERMY));
    w_mode = text_grid(grid, point(grid_w, mode_h));
    w_msg = text_grid(point(msg_x, pane_y), point(pane_w, page_size));
    w_disp = text_grid(point(grid.x, pane_y), point(disp_w, disp_h));
    w_parts = text_grid(point(grid.x, parts_y), point(disp_w, parts_h));
    w_list = text_grid(point(list_x, pane_y), point(pane_w, page_size));
    w_stats = text_grid(point(grid.x, stats_y), point(grid_w, stats_h));
    w_name = text_grid(point(grid.x, name_y), point(grid_w, name_h));
    w_details = text_grid(point(details_x, details_y), point(details_w, details_h));
}

auto veh_interact::format_reqs(
    std::string& msg, const requirement_data& reqs, const std::map<skill_id, int>& skills,
    int moves) const -> bool {
    auto& you = get_avatar();
    const inventory& inv = you.crafting_inventory();
    bool ok = reqs.can_make_with_inventory(inv, is_crafting_component);

    msg += _("<color_white>Time required:</color>\n");
    if (you.has_trait(trait_DEBUG_HT)) { moves = 1; }
    msg += "> "
         + (moves < 100 ? std::string(_("Less than a turn"))
                        : to_string_approx(time_duration::from_turns(moves / 100)))
         + "\n";

    msg += _("<color_white>Skills required:</color>\n");
    for (const auto& e : skills) {
        bool hasSkill = you.get_skill_level(e.first) >= e.second;
        if (!hasSkill) { ok = false; }
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill
        // name, and %3$i is skill level
        msg += string_format(
            _("> %1$s%2$s %3$i</color>\n"), status_color(hasSkill), e.first.obj().name(), e.second);
    }
    if (skills.empty()) {
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is the word
        //"NONE"
        msg += string_format("> %1$s%2$s</color>", status_color(true), _("NONE")) + "\n";
    }

    auto comps =
        reqs.get_folded_components_list(w_msg.width() - 2, c_white, inv, is_crafting_component);
    for (const std::string& line : comps) { msg += line + "\n"; }
    auto tools = reqs.get_folded_tools_list(w_msg.width() - 2, c_white, inv);
    for (const std::string& line : tools) { msg += line + "\n"; }

    return ok;
}

auto veh_interact::create_or_get_ui_adaptor() -> shared_ptr_fast<ui_adaptor> {
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if (!current_ui) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_screen_resize([this](ui_adaptor& current_ui) {
            if (ui_hidden) {
                current_ui.position(point_zero, point_zero);
                return;
            }
            allocate_windows();
            current_ui.position_from_window(game_ui::screen);
        });
        current_ui->mark_resize();
        current_ui->on_redraw([this](const ui_adaptor&) {
            if (ui_hidden) { return; }
            if (!classic_layout
                && (!title || install_info || overview_action || work != part_work::browse)) {
                display_editor();
                return;
            }
            display_grid();
            display_name();
            display_stats();
            display_veh(w_disp, vehicle_cursor);

            w_parts.clear();
            const int offset =
                title && highlight_part >= 0
                    ? std::max(0, highlight_part - w_parts.height() + 3)
                    : parts_list_offset;
            veh->print_part_list(
                w_parts, 0, w_parts.height() - 1, w_parts.width(), displayed_part, highlight_part,
                true, offset);
            w_parts.present();

            w_msg.clear();
            if (!msg.has_value()) {
                veh->print_vparts_descs(
                    w_msg, w_msg.height(), w_msg.width(), displayed_part, start_at, start_limit);
            } else {
                // NOLINTNEXTLINE(cata-use-named-point-constants)
                fold_and_print(w_msg, point(1, 0), w_msg.width() - 2, c_light_red, msg.value());
            }
            w_msg.present();

            if (install_info) {
                const auto layout = menu_style::calculate_menu_layout(
                    {.width = w_list.width(), .height = w_list.height() + 1, .top = 1});
                w_list.clear();
                if (layout) {
                    auto pane = layout->panes.front();
                    pane.content.y = pane.scrollbar.y = 0;
                    display_list(w_list, pane);
                }
                w_list.present();
                display_details(sel_vpart_info);
            } else {
                display_overview(w_list);
            }
            display_mode();
        });
    }
    return current_ui;
}

void veh_interact::hide_ui(const bool hide) {
    if (hide != ui_hidden) {
        ui_hidden = hide;
        create_or_get_ui_adaptor()->mark_resize();
    }
}

void veh_interact::do_main_loop() {
    avatar& you = get_avatar();
    bool finish = false;
    const bool owned_by_player = veh->handle_potential_theft(you, true);
    faction* owner_fac;
    if (veh->has_owner()) {
        owner_fac = ::get_faction_manager().get(veh->get_owner());
    } else {
        owner_fac = ::get_faction_manager().get(faction_id("no_faction"));
    }

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor();

    while (!finish) {
        if (classic_layout || tabs.active() == systems) { calc_overview(); }
        if (!classic_layout && tabs.active() == systems && !overview_opts.empty()) {
            // Work shortcuts and their availability must use the mount shown in the preview.
            focus_part(overview_opts[system_index].index);
        }
        if (!classic_layout && tabs.active() == statistics) {
            const auto damaged = [&](const vehicle_part* pt) {
                return pt && pt->damage_percent() > 0 ? veh->index_of_part(pt) : -1;
            };
            damaged_index = damaged(get_most_damaged_part());
            repair_index = damaged(get_most_repariable_part());
        }
        assess_vehicle();
        ui_manager::redraw();
        const std::string action = main_context.handle_input();
        msg.reset();
        if (action == "NEXT_TAB" || action == "PREV_TAB") {
            if (classic_layout) {
                classic_layout = false;
                tabs.select(roadside);
            } else {
                tabs.cycle(action == "NEXT_TAB");
            }
        } else if (action == "CONFIRM" && (classic_layout || tabs.active() == installed)) {
            classic_layout = !classic_layout;
            tabs.select(installed);
        } else if (action == "CONFIRM" && tabs.active() == roadside) {
            inspect_issue();
        } else if (action == "CONFIRM" && tabs.active() == systems) {
            if (!overview_opts.empty()) { inspect_part(overview_opts[system_index].index); }
        } else if (tabs.active() == statistics
                   && (action == "CONFIRM" || action == "PARTS_LIST_DOWN")) {
            const int index = action == "CONFIRM" ? damaged_index : repair_index;
            if (index >= 0) {
                inspect_part(index);
            } else {
                msg = _("No matching damaged part.");
            }
        } else if (!classic_layout && tabs.active() == systems
                   && (action == "DESC_LIST_UP" || action == "DESC_LIST_DOWN")) {
            system_scroll += action == "DESC_LIST_DOWN" ? 1 : -1;
        } else if (const std::optional<tripoint_rel_ms> vec = main_context.get_direction(action)) {
            if (!classic_layout && vec->x() == 0 && vec->y() != 0 && tabs.active() != installed) {
                if (tabs.active() == roadside) {
                    issue_index = std::clamp(
                        issue_index + vec->y(), 0,
                        std::max(0, static_cast<int>(issues.size()) - 1));
                } else if (tabs.active() == systems) {
                    move_system(vec->y());
                } else {
                    report_offset += vec->y();
                }
                continue;
            }
            tabs.select(installed);
            const point_rel_veh vehicle_delta = vec->xy().rotate(1).reinterpret_as<point_rel_veh>();
            move_cursor(tripoint_rel_veh(vehicle_delta, vec->z()));
        } else if (action == "QUIT") {
            finish = true;
        } else if (action == "INSTALL") {
            if (veh->handle_potential_theft(you)) { do_install(); }
        } else if (action == "REPAIR") {
            if (veh->handle_potential_theft(you)) { do_repair(); }
        } else if (action == "MEND") {
            if (veh->handle_potential_theft(you)) { do_mend(); }
        } else if (action == "REFILL") {
            if (veh->handle_potential_theft(you)) { do_refill(); }
        } else if (action == "REMOVE") {
            if (veh->handle_potential_theft(you)) { do_remove(); }
        } else if (action == "RENAME") {
            if (owned_by_player) {
                do_rename();
            } else {
                if (owner_fac) {
                    popup(_("You cannot rename this vehicle as it is owned by: %s."),
                          _(owner_fac->name));
                }
            }
        } else if (action == "SIPHON") {
            if (veh->handle_potential_theft(you)) {
                do_siphon();
                // Siphoning may have started a player activity. If so, we should close the
                // vehicle dialog and continue with the activity.
                finish = !you.activity->is_null();
                if (!finish) {
                    // it's possible we just invalidated our crafting inventory
                    cache_tool_availability();
                }
            }
        } else if (action == "UNLOAD") {
            if (veh->handle_potential_theft(you)) { finish = do_unload(); }
        } else if (action == "CHANGE_SHAPE") {
            // purely cosmetic
            do_change_shape();
        } else if (action == "ASSIGN_CREW") {
            if (owned_by_player) {
                do_assign_crew();
            } else {
                if (owner_fac) {
                    popup(_("You cannot assign crew on this vehicle as it is owned by: %s."),
                          _(owner_fac->name));
                }
            }
        } else if (action == "RELABEL") {
            if (owned_by_player) {
                do_relabel();
            } else {
                if (owner_fac) {
                    popup(_("You cannot relabel this vehicle as it is owned by: %s."),
                          _(owner_fac->name));
                }
            }
        } else if (action == "FUEL_LIST_DOWN") {
            move_fuel_cursor(1);
        } else if (action == "FUEL_LIST_UP") {
            move_fuel_cursor(-1);
        } else if (action == "OVERVIEW_DOWN" || action == "OVERVIEW_UP") {
            const int delta = action == "OVERVIEW_DOWN" ? 1 : -1;
            if (classic_layout) {
                move_overview_line(delta);
            } else {
                if (tabs.active() != systems) { calc_overview(); }
                tabs.select(systems);
                move_system(delta);
            }
        } else if (action == "DESC_LIST_DOWN") {
            tabs.select(installed);
            if (classic_layout) {
                ++start_at;
            } else {
                ++description_offset;
            }
        } else if (action == "DESC_LIST_UP") {
            tabs.select(installed);
            if (classic_layout) {
                --start_at;
            } else {
                description_offset = std::max(0, description_offset - 1);
            }
        } else if (action == "PARTS_LIST_DOWN" || action == "PARTS_LIST_UP") {
            tabs.select(installed);
            const int delta = action == "PARTS_LIST_DOWN" ? 1 : -1;
            if (!parts_here.empty()) {
                if (classic_layout) {
                    parts_list_offset = std::clamp(
                        parts_list_offset + delta, 0, static_cast<int>(parts_here.size()) - 1);
                } else {
                    select_layer(std::max(0, highlight_part) + delta);
                }
            }
        } else if (classic_layout || tabs.active() != statistics) {
            preview_action(action);
        }
        if (sel_cmd != ' ') { finish = true; }
    }
}

void veh_interact::cache_tool_availability() {
    auto& you = get_avatar();
    crafting_inv = you.crafting_inventory();

    cache_tool_availability_update_lifting(you.bub_pos());
    int mech_jack = 0;
    if (you.is_mounted()) { mech_jack = you.mounted_creature->mech_str_addition() + 10; }
    max_jack = std::max(
        {you.max_quality(qual_JACK), mech_jack,
         map_selector(you.bub_pos(), PICKUP_RANGE, false).max_quality(qual_JACK),
         vehicle_selector(you.bub_pos(), PICKUP_RANGE, false, *veh).max_quality(qual_JACK)});
}

void veh_interact::cache_tool_availability_update_lifting(const tripoint_bub_ms& world_cursor_pos) {
    max_lift = get_avatar().best_nearby_lifting_assist(world_cursor_pos);
}

/**
 * Checks if the player is able to perform some command, and returns a nonzero
 * error code if they are unable to perform it. The return from this function
 * should be passed into the various do_whatever functions further down.
 * @param mode The command the player is trying to perform (i.e. 'r' for repair).
 * @return CAN_DO if the player has everything they need,
 *         INVALID_TARGET if the command can't target that square,
 *         LACK_TOOLS if the player lacks tools,
 *         NOT_FREE if something else obstructs the action,
 *         LACK_SKILL if the player's skill isn't high enough,
 *         LOW_MORALE if the player's morale is too low while trying to perform
 *             an action requiring a minimum morale,
 *         UNKNOWN_TASK if the requested operation is unrecognized.
 */
auto veh_interact::cant_do(char mode) -> task_reason {
    const avatar& you = get_avatar();
    bool enough_morale = true;
    bool valid_target = false;
    bool has_tools = false;
    bool part_free = true;
    bool has_skill = true;
    bool enough_light = true;
    const vehicle_part_range vpr = veh->get_all_parts();
    if (displayed_part >= 0) {
        const auto at_cursor = ::get_player_map().veh_at(veh->mount_to_abs(vehicle_cursor));
        if (at_cursor && &at_cursor->vehicle() != veh) { return DOUBLE_STACK; }
    }
    switch (mode) {
        case 'i':
            // install mode
            enough_morale = you.has_morale_to_craft();
            valid_target = !can_mount.empty() && !veh->tags.contains("convertible");
            // tool checks processed later
            enough_light = character_funcs::can_see_fine_details(you);
            has_tools = true;
            break;

        case 'r':
            // repair mode
            enough_morale = you.has_morale_to_craft();
            valid_target = !need_repair.empty() && displayed_part >= 0;
            // checked later
            has_tools = true;
            enough_light = character_funcs::can_see_fine_details(you);
            break;

        case 'm': {
            // mend mode
            enough_morale = you.has_morale_to_craft();
            const bool toggling = you.has_trait(trait_DEBUG_HS);
            valid_target =
                std::any_of(vpr.begin(), vpr.end(), [toggling](const vpart_reference& pt) {
                    if (toggling) {
                        return pt.part().is_available() && !pt.part().faults_potential().empty();
                    } else {
                        return pt.part().is_available() && !pt.part().faults().empty();
                    }
                });
            enough_light = character_funcs::can_see_fine_details(you);
            // checked later
            has_tools = true;
        } break;

        case 'f':
            valid_target = std::any_of(vpr.begin(), vpr.end(), [](const vpart_reference& pt) {
                return can_refill(pt.part());
            });
            has_tools = true;
            break;

        case 'o':
            // remove mode
            enough_morale = you.has_morale_to_craft();
            valid_target = displayed_part >= 0 && !veh->tags.contains("convertible");
            part_free =
                parts_here.size() > 1 || (displayed_part >= 0 && veh->can_unmount(displayed_part));
            // tool and skill checks processed later
            has_tools = true;
            has_skill = true;
            enough_light = character_funcs::can_see_fine_details(you);
            break;

        case 's':
            // siphon mode
            valid_target = false;
            for (const vpart_reference& vp : veh->get_any_parts(VPFLAG_FLUIDTANK)) {
                if (vp.part().base->contents_made_of(LIQUID)) {
                    valid_target = true;
                    break;
                }
            }
            has_tools = you.has_quality(qual_HOSE);
            break;

        case 'd':
            // unload mode
            valid_target = false;
            has_tools = true;
            for (auto& e : veh->fuels_left()) {
                if (e.first != fuel_type_battery && e.first->phase == SOLID) {
                    valid_target = true;
                    break;
                }
            }
            break;

        case 'w':
            // assign crew
            if (g->allies().empty()) { return INVALID_TARGET; }
            return std::any_of(vpr.begin(), vpr.end(),
                               [](const vpart_reference& e) { return e.part().is_seat(); })
                     ? CAN_DO
                     : INVALID_TARGET;

        case 'p': {
            // Change part shape
            has_tools = true;

            if (displayed_part >= 0) {
                const vpart_info& displayed_vpart = veh->part(displayed_part).info();
                // Does the displayed part have different shapes?
                valid_target =
                    vpart_shapes[displayed_vpart.name() + displayed_vpart.item.str()].size() > 1;
            }
            break;
        }
        case 'a':
            // relabel
            valid_target = displayed_part >= 0;
            has_tools = true;
            break;
        default:
            return UNKNOWN_TASK;
    }

    if (std::abs(veh->velocity) > 100 || you.controlling_vehicle) { return MOVING_VEHICLE; }
    if (!valid_target) { return INVALID_TARGET; }
    if (!enough_morale) { return LOW_MORALE; }
    if (!enough_light) { return LOW_LIGHT; }
    if (!has_tools) { return LACK_TOOLS; }
    if (!part_free) { return NOT_FREE; }
    // TODO: that is always false!
    if (!has_skill) { return LACK_SKILL; }
    return CAN_DO;
}

auto veh_interact::is_drive_conflict() -> bool {
    std::string conflict_type;
    bool has_conflict = veh->has_engine_conflict(sel_vpart_info, conflict_type);

    if (has_conflict) {
        //~ %1$s is fuel_type
        msg = string_format(_("Only one %1$s powered engine can be installed."), conflict_type);
    }
    return has_conflict;
}

auto veh_interact::can_self_jack() -> bool {
    int lvl = jack_quality(*veh);

    for (const vpart_reference& vp : veh->get_avail_parts("SELF_JACK")) {
        if (vp.part().base->has_quality(qual_SELF_JACK, lvl)) { return true; }
    }
    return false;
}

auto veh_interact::update_part_requirements() -> bool {
    if (sel_vpart_info == nullptr) { return false; }

    if (is_drive_conflict()) { return false; }
    if (sel_vpart_info->has_flag("FUNNEL")) {
        if (std::none_of(parts_here.begin(), parts_here.end(), [&](const int e) {
                return veh->part(e).is_tank();
            })) {
            msg = _("Funnels need to be installed over a tank.");
            return false;
        }
    }

    if (sel_vpart_info->has_flag("TURRET")) {
        if (std::any_of(parts_here.begin(), parts_here.end(), [&](const int e) {
                return veh->part(e).is_turret();
            })) {
            msg = _("Can't install turret on another turret.");
            return false;
        }
    }

    const auto get_rq_mechanics = [](const vpart_info& vpi) {
        for (const std::pair<const skill_id, int>& it : vpi.install_skills) {
            if (it.first == skill_mechanics) { return it.second; }
        }
        return 0;
    };

    // Difficulty of installing additional engines depends on most complex
    // installed engine and # of installed engines,
    // but can never be less than 6 or more than 10.
    // Engines without E_HIGHER_SKILL flag are excluded from the check.
    bool is_engine = sel_vpart_info->has_flag("ENGINE");
    int dif_eng = 0;
    if (is_engine && sel_vpart_info->has_flag("E_HIGHER_SKILL")) {
        int engines = 0;
        int dif_max = get_rq_mechanics(*sel_vpart_info);
        for (const vpart_reference& vp : veh->get_avail_parts("ENGINE")) {
            if (vp.has_feature("E_HIGHER_SKILL")) {
                engines++;
                dif_max = std::max(dif_max, get_rq_mechanics(vp.info()));
            }
        }
        if (engines > 0) {
            int lvl = std::max(6, dif_max + 3);
            dif_eng = std::min(10, lvl + (engines - 1) * 2);
        }
    }

    int dif_steering = 0;
    if (sel_vpart_info->has_flag("STEERABLE")) {
        std::set<int> axles;
        for (auto& p : veh->steering) {
            if (!veh->part_flag(p, "TRACKED")) {
                // tracked parts don't contribute to axle complexity
                axles.insert(veh->part(p).mount.x());
            }
        }

        if (!axles.empty() && !axles.contains(vehicle_cursor.x())) {
            // Installing more than one steerable axle is hard
            // (but adding a wheel to an existing axle isn't)
            // As with engines, cap at the actual maximum skill.
            dif_steering = axles.size() + 5;
            dif_steering = std::min(10, dif_steering);
        }
    }

    const auto reqs = sel_vpart_info->install_requirements();

    Character& you = get_player_character();
    std::string nmsg;
    bool ok = format_reqs(
        nmsg, reqs, sel_vpart_info->install_skills, sel_vpart_info->install_time(*you.as_player()));

    std::string additional_requirements;
    bool lifting_or_jacking_required = false;

    if (dif_eng > 0) {
        if (you.get_skill_level(skill_mechanics) < dif_eng) { ok = false; }
        additional_requirements +=
            string_format(
                //~ %1$s represents the internal color name which shouldn't be translated,
                //~ %2$s is skill name, and %3$i is skill level
                _("> %1$s%2$s %3$i</color> to install alongside other engines."),
                status_color(you.get_skill_level(skill_mechanics) >= dif_eng),
                skill_mechanics.obj().name(), dif_eng)
            + "\n";
    }

    if (dif_steering > 0) {
        if (you.get_skill_level(skill_mechanics) < dif_steering) { ok = false; }
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill
        // name, and %3$i is skill level
        additional_requirements +=
            string_format(
                _("> %1$s%2$s %3$i</color> for extra steering axles."),
                status_color(you.get_skill_level(skill_mechanics) >= dif_steering),
                skill_mechanics.obj().name(), dif_steering)
            + "\n";
    }

    int lvl = 0;
    int str = 0;
    quality_id qual;
    bool use_aid = false;
    bool use_str = false;
    // TODO!: push this up?
    item& base = *item::spawn_temporary(sel_vpart_info->item);
    if (sel_vpart_info->has_flag("NEEDS_JACKING")) {
        lifting_or_jacking_required = true;
        qual = qual_JACK;
        lvl = jack_quality(*veh);
        str = veh->lift_strength();
        use_aid = (max_jack >= lvl) || can_self_jack();
        use_str = character_funcs::can_lift_with_helpers(you, str);
    } else if (get_option<bool>("DISABLE_LIFTING") || sel_vpart_info->has_flag("NO_LIFT_REQ")) {
        use_aid = true;
        use_str = true;
    } else {
        lifting_or_jacking_required = true;
        qual = qual_LIFT;
        lvl = std::ceil(
            units::quantity<double, units::mass::unit_type>(base.weight()) / TOOL_LIFT_FACTOR);
        str = base.lift_strength();
        use_aid = max_lift >= lvl;
        use_str = character_funcs::can_lift_with_helpers(you, base.lift_strength());
    }

    if (!(use_aid || use_str)) { ok = false; }

    nc_color aid_color = use_aid ? c_green : (use_str ? c_dark_gray : c_red);
    nc_color str_color = use_str ? c_green : (use_aid ? c_dark_gray : c_red);

    const auto helpers = character_funcs::get_crafting_helpers(you);
    std::string str_string;
    if (lifting_or_jacking_required) {
        if (!helpers.empty()) {
            str_string = string_format(_("strength ( assisted ) %d"), str);
        } else {
            str_string = string_format(_("strength %d"), str);
        }

        //~ %1$s is quality name, %2$d is quality level
        std::string aid_string = string_format(_("1 tool with %1$s %2$d"), qual.obj().name, lvl);
        additional_requirements +=
            string_format(_("> %1$s <color_white>OR</color> %2$s"), colorize(aid_string, aid_color),
                          colorize(str_string, str_color))
            + "\n";
    }
    if (!additional_requirements.empty()) {
        nmsg += _("<color_white>Additional requirements:</color>\n");
        nmsg += additional_requirements;
    }

    sel_vpart_info->format_description(nmsg, c_light_gray, w_msg.width() - 4);

    msg = colorize(nmsg, c_light_gray);
    return ok || you.has_trait(trait_DEBUG_HS);
}

/**
 * Moves list of fuels up or down.
 * @param delta -1 if moving up,
 *              1 if moving down
 */
void veh_interact::move_fuel_cursor(int delta) {
    fuel_index = std::clamp(fuel_index + delta, 0, std::max(0, static_cast<int>(fuels.size()) - 1));
}

static void sort_uilist_entries_by_line_drawing(std::vector<uilist_entry>& shape_ui_entries) {
    // An ordering of the line drawing symbols that does not result in
    // connecting when placed adjacent to each other vertically.
    const static std::map<int, int> symbol_order =
        {{LINE_XOXO, 0}, {LINE_OXOX, 1}, {LINE_XOOX, 2}, {LINE_XXOO, 3},
         {LINE_XXXX, 4}, {LINE_OXXO, 5}, {LINE_OOXX, 6}};

    std::sort(shape_ui_entries.begin(), shape_ui_entries.end(),
              [](const uilist_entry& a, const uilist_entry& b) {
                  auto a_iter = symbol_order.find(a.extratxt.sym);
                  auto b_iter = symbol_order.find(b.extratxt.sym);
                  if (a_iter != symbol_order.end()) {
                      if (b_iter != symbol_order.end()) {
                          return a_iter->second < b_iter->second;
                      } else {
                          return true;
                      }
                  } else if (b_iter != symbol_order.end()) {
                      return false;
                  } else {
                      return a.extratxt.sym < b.extratxt.sym;
                  }
              });
}

void veh_interact::do_install() {
    task_reason reason = cant_do('i');

    if (reason == INVALID_TARGET) {
        msg = _("Cannot install any part here.");
        return;
    }

    restore_on_out_of_scope<std::optional<std::string>> prev_title(title);
    title = _("Choose new part to install here:");

    restore_on_out_of_scope<std::unique_ptr<install_info_t>> prev_install_info(
        std::move(install_info));
    install_info = std::make_unique<install_info_t>();

    const std::array<std::string, 7> categories =
        {std::string{},
         pgettext("Vehicle Parts|", "Cargo"),
         pgettext("Vehicle Parts|", "Light"),
         pgettext("Vehicle Parts|", "Utility"),
         pgettext("Vehicle Parts|", "Hull"),
         pgettext("Vehicle Parts|", "Internal"),
         pgettext("Vehicle Parts|", "Other")};
    std::array<std::function<bool(const vpart_info*)>, 7> tab_filters;
    tab_filters[1] = [&](const vpart_info* p) {
        auto& part = *p;
        return part.has_flag(VPFLAG_CARGO) && // Cargo
               !part.has_flag("TURRET");
    };
    tab_filters[2] = [&](const vpart_info* p) {
        auto& part = *p;
        return part.has_flag(VPFLAG_LIGHT) || // Light
               part.has_flag(VPFLAG_CONE_LIGHT) || part.has_flag(VPFLAG_WIDE_CONE_LIGHT)
            || part.has_flag(VPFLAG_CIRCLE_LIGHT) || part.has_flag(VPFLAG_DOME_LIGHT)
            || part.has_flag(VPFLAG_AISLE_LIGHT) || part.has_flag(VPFLAG_ATOMIC_LIGHT);
    };
    tab_filters[3] = [&](const vpart_info* p) {
        auto& part = *p;
        return part.has_flag("TRACK") || // Util
               part.has_flag(VPFLAG_FRIDGE) || part.has_flag(VPFLAG_FREEZER)
            || part.has_flag("CRAFTER") || part.has_flag("HOTPLATE") || part.has_flag("WELDRIG")
            || part.has_flag("HORN") || part.has_flag("BEEPER") || part.has_flag("AUTOPILOT")
            || part.has_flag("WATCH") || part.has_flag("ALARMCLOCK")
            || part.has_flag(VPFLAG_RECHARGE) || part.has_flag("VISION")
            || part.has_flag("POWER_TRANSFER") || part.has_flag("FAUCET") || part.has_flag("STEREO")
            || part.has_flag("CHIMES") || part.has_flag("MUFFLER")
            || part.has_flag("REMOTE_CONTROLS") || part.has_flag("CURTAIN")
            || part.has_flag("SEATBELT") || part.has_flag("SECURITY") || part.has_flag("SEAT")
            || part.has_flag("BED") || part.has_flag("SPACE_HEATER") || part.has_flag("COOLER")
            || part.has_flag("DOOR_MOTOR") || part.has_flag("WATER_PURIFIER")
            || part.has_flag("WORKBENCH");
    };
    tab_filters[4] = [&](const vpart_info* p) {
        auto& part = *p;
        return (part.has_flag(VPFLAG_OBSTACLE) || // Hull
                part.has_flag("ROOF") || part.has_flag(VPFLAG_ARMOR))
            && !part.has_flag("WHEEL") && !tab_filters[3](p);
    };
    tab_filters[5] = [&](const vpart_info* p) {
        auto& part = *p;
        return part.has_flag(VPFLAG_ENGINE) || // Internals
               part.has_flag(VPFLAG_ALTERNATOR) || part.has_flag(VPFLAG_CONTROLS)
            || part.location == "fuel_source" || part.location == "on_battery_mount"
            || (part.location.empty() && part.has_flag("FUEL_TANK"));
    };

    // Other: everything that's not in the other filters
    tab_filters.back() = [&](const vpart_info* part) {
        for (size_t i = 1; i < tab_filters.size() - 1; i++) {
            if (tab_filters[i](part)) { return false; }
        }
        return true;
    };

    // A temporary Parts view leaves the caller's tab and working mount intact on cancellation.
    restore_on_out_of_scope<tab_navigation> previous_tabs(tabs);
    tabs.select(installed);
    restore_on_out_of_scope<vehicle_view> previous_preview(preview_view);
    preview_view = vehicle_view::inspect;
    auto& state = *install_info;
    auto& filter = install_filter;
    auto& tree = state.tree;
    catalogue::browsing_state browsing;
    browsing.focus = install_focus;
    on_out_of_scope remember([&] {
        install_focus = browsing.focus;
        search_focus = filter.empty() ? std::string{} : tree.focus_id();
    });
    auto& install_context = state.context;
    for (const auto* id :
         {"UP", "DOWN", "LEFT", "RIGHT", "PAGE_UP", "PAGE_DOWN", "HOME", "END", "INSTALL",
          "CONFIRM", "QUIT", "FILTER", "RESET_FILTER", "TEXT_SCROLL_UP", "TEXT_SCROLL_DOWN",
          "VEHICLE_PREVIEW", "ZOOM_IN", "ZOOM_OUT", "HELP_KEYBINDINGS"}) {
        install_context.register_action(id);
    }
    switch (reason) {
        case DOUBLE_STACK:
            state.blocker = _(
                "It's too hard to reach the vehicle with the other vehicle in the way");
            break;
        case LOW_MORALE:
            state.blocker = _("Your morale is too low to construct…");
            break;
        case LOW_LIGHT:
            state.blocker = _("It's too dark to see what you are doing…");
            break;
        case MOVING_VEHICLE:
            state.blocker = _("You can't install parts while driving.");
            break;
        default:
            break;
    }
    const auto key = [&](int index) { return can_mount[index]->get_id().str(); };
    const auto refresh = [&] {
        tree.refresh(
            browsing.focus,
            [&](const catalogue::tree::node& node) { return browsing.expanded.contains(node.id); },
            key);
        state.scroll = 0;
    };
    const auto rebuild = [&] {
        const auto* selected = tree.focused();
        const std::string previous =
            selected && !selected->group ? key(selected->entry) : search_focus;
        tree.clear();
        // Search is flat and includes entries hidden by collapsed categories.
        if (!filter.empty() || can_mount.size() <= 10) {
            for (size_t i = 0; i < can_mount.size(); ++i) {
                if (lcmatch(can_mount[i]->name(), filter)) { tree.add_entry(key(i), i); }
            }
        } else {
            for (size_t group = 1; group < categories.size(); ++group) {
                const int parent =
                    tree.add_group("group:" + std::to_string(group), categories[group]);
                for (size_t i = 0; i < can_mount.size(); ++i) {
                    // A part can belong to more than one category. Keep each occurrence
                    // addressable while the flat search lists the part only once.
                    if (tab_filters[group](can_mount[i])) {
                        tree.add_entry(std::to_string(group) + ":" + key(i), i, parent);
                    }
                }
            }
        }
        tree.open_initial(browsing, [&](int i) {
            return displayed_part < 0 && can_mount[i]->has_flag("INITIAL_PART")
                && !can_mount[i]->has_flag(VPFLAG_CARGO);
        });
        if (!filter.empty()) {
            // Reuse a matching ID, never an unrelated position in the old tree.
            tree.refresh(previous, [](const auto&) { return false; }, key);
            if (tree.focus_id() != previous) {
                tree.navigate("HOME", state.rows, [](const auto&) {});
            }
            state.scroll = 0;
        } else {
            refresh();
        }
    };
    rebuild();
    const auto toggle = [&](const catalogue::tree::node& node) {
        browsing.focus = node.id;
        if (node.expanded) {
            browsing.expanded.erase(node.id);
        } else {
            browsing.expanded.insert(node.id);
        }
        refresh();
    };
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor();
    while (true) {
        const auto* node = tree.focused();
        sel_vpart_info = node && !node->group ? can_mount[node->entry] : nullptr;
        msg.reset();
        state.ready = update_part_requirements() && state.blocker.empty();
        if (classic_layout && !state.blocker.empty()) { msg = state.blocker; }
        ui_manager::redraw();
        const std::string action = install_context.handle_input();
        if (action == "QUIT") {
            msg.reset();
            sel_vpart_info = nullptr;
            break;
        }
        if (action == "TEXT_SCROLL_UP" || action == "TEXT_SCROLL_DOWN") {
            state.scroll += action == "TEXT_SCROLL_DOWN" ? 1 : -1;
            continue;
        }
        if (preview_action(action)) { continue; }
        if (tree.navigate(action == "INSTALL" ? "CONFIRM" : action, state.rows, toggle)) {
            if (filter.empty()) { browsing.focus = tree.focus_id(); }
            state.scroll = 0;
            continue;
        }
        if (action == "FILTER") {
            const auto before = filter;
            string_input_popup()
                .title(_("Search for part"))
                .width(50)
                .description(_("Filter"))
                .max_length(100)
                .edit(filter);
            if (before == filter) { continue; }
        }
        if (action == "RESET_FILTER") { filter.clear(); }
        if (action == "FILTER" || action == "RESET_FILTER") {
            rebuild();
        } else if ((action == "INSTALL" || action == "CONFIRM") && state.ready) {
            if (veh->is_foldable() && !sel_vpart_info->has_flag("FOLDABLE")
                && !query_yn(
                    _("Installing this part will make the vehicle unfoldable.  Continue?"))) {
                continue;
            }
            const auto& shapes = vpart_shapes[sel_vpart_info->name() + sel_vpart_info->item.str()];
            int selected_shape = -1;
            if (shapes.size() > 1) { // more than one shape available, display selection
                std::vector<uilist_entry> shape_ui_entries;
                for (size_t i = 0; i < shapes.size(); i++) {
                    uilist_entry entry(i, true, 0, shapes[i]->name());
                    entry.extratxt.left = 1;
                    entry.extratxt.sym = special_symbol(shapes[i]->sym);
                    entry.extratxt.color = shapes[i]->color;
                    shape_ui_entries.push_back(entry);
                }
                sort_uilist_entries_by_line_drawing(shape_ui_entries);
                uilist smenu;
                smenu.settext(_("Choose shape:"));
                smenu.entries = shape_ui_entries;
                if (classic_layout) {
                    smenu.w_width_setup = [this]() { return w_list.width(); };
                    smenu.w_x_setup = [this](const int) { return w_list.origin().x; };
                    smenu.w_y_setup = [this](const int) { return w_list.origin().y; };
                }
                smenu.query();
                selected_shape = smenu.ret;
            } else { // only one shape available, default to first one
                selected_shape = 0;
            }
            if (selected_shape >= 0 && static_cast<size_t>(selected_shape) < shapes.size()) {
                sel_vpart_info = shapes[selected_shape];
                // The shape picker can change the part ID. Validate the final choice.
                if (cant_do('i') != CAN_DO
                    || !veh->can_mount(vehicle_cursor, sel_vpart_info->get_id())
                    || !update_part_requirements()) {
                    continue;
                }
                sel_cmd = 'i';
                return;
            }
        }
    }
}

void veh_interact::navigate_work(int& pos, const std::string& action, int size) {
    if (preview_action(action)) { return; }
    if (action == "DESC_LIST_UP" || action == "DESC_LIST_DOWN") {
        description_offset += action == "DESC_LIST_UP" ? -1 : 1;
        return;
    }
    if (action == "PREV_TAB" || action == "LEFT") {
        pos -= page_size;
    } else if (action == "NEXT_TAB" || action == "RIGHT") {
        pos += page_size;
    } else if (action == "UP") {
        --pos;
    } else if (action == "DOWN") {
        ++pos;
    } else {
        return;
    }
    description_offset = 0;
    if (pos < 0) {
        pos = size - 1;
    } else if (pos >= size) {
        pos = 0;
    }
}

void veh_interact::do_repair() {
    task_reason reason = cant_do('r');

    if (reason == INVALID_TARGET) {
        vehicle_part* most_repairable = get_most_repariable_part();
        if (most_repairable && most_repairable->damage_percent()) {
            tabs.select(installed);
            move_cursor((most_repairable->mount - vehicle_cursor));
            return;
        }
    }

    auto can_repair = [this, &reason]() {
        switch (reason) {
            case DOUBLE_STACK:
                msg = _("It's too hard to reach the vehicle with the other vehicle in the way");
                return false;
            case LOW_MORALE:
                msg = _("Your morale is too low to repair…");
                return false;
            case LOW_LIGHT:
                msg = _("It's too dark to see what you are doing…");
                return false;
            case MOVING_VEHICLE:
                msg = _("You can't repair stuff while driving.");
                return false;
            case INVALID_TARGET:
                msg = _("There are no damaged parts on this vehicle.");
                return false;
            default:
                break;
        }
        return true;
    };

    if (!can_repair()) { return; }

    restore_on_out_of_scope<std::optional<std::string>> prev_title(title);
    title = _("Choose a part here to repair:");
    restore_on_out_of_scope<part_work> prev_work(work);
    restore_on_out_of_scope<int> prev_scroll(description_offset);
    restore_on_out_of_scope<tab_navigation> previous_tabs(tabs);
    if (!classic_layout) {
        work = part_work::repair;
        description_offset = 0;
        tabs.select(installed);
    }

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor();

    auto preferred = std::ranges::find(need_repair, highlight_part);
    int pos = preferred == need_repair.end() ? 0 : preferred - need_repair.begin();

    restore_on_out_of_scope<int> prev_hilight_part(highlight_part);

    player& you = *get_player_character().as_player();
    while (true) {
        vehicle_part& pt = veh->part(parts_here[need_repair[pos]]);
        const vpart_info& vp = pt.info();

        const auto check = [&](std::string& nmsg) {
            bool ok;
            if (pt.is_broken()) {
                ok = format_reqs(
                    nmsg, vp.install_requirements(), vp.install_skills, vp.install_time(you));
            } else {
                if (!vp.repair_requirements().is_empty() && pt.base->max_damage() > 0) {
                    ok = format_reqs(
                        nmsg, vp.repair_requirements() * pt.base->damage_level(4), vp.repair_skills,
                        utils::scaled_by({
                            .total = vp.repair_time(you),
                            .cur = pt.base->damage(),
                            .max = pt.base->max_damage(),
                        }));
                } else {
                    nmsg += colorize(_("This part cannot be repaired"), c_light_red);
                    ok = false;
                }
            }

            return ok;
        };
        std::string nmsg;
        work_ready = check(nmsg);
        const nc_color desc_color = pt.is_broken() ? c_dark_gray : c_light_gray;
        vp.format_description(nmsg, desc_color, w_msg.width() - 4);

        msg = colorize(nmsg, c_light_gray);

        highlight_part = need_repair[pos];

        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if ((action == "REPAIR" || action == "CONFIRM") && work_ready) {
            reason = cant_do('r');
            if (!can_repair()) { return; }
            nmsg.clear();
            if (!check(nmsg)) { continue; }
            sel_vehicle_part = &pt;
            sel_vpart_info = &vp;
            const std::vector<npc*> helpers = character_funcs::get_crafting_helpers(you, 3);
            for (const npc* np : helpers) {
                add_msg(m_info, _("%s helps with this task…"), np->name);
            }
            sel_cmd = 'r';
            break;

        } else if (action == "QUIT") {
            break;

        } else {
            navigate_work(pos, action, need_repair.size());
        }
    }
}

void veh_interact::do_mend() {
    switch (cant_do('m')) {
        case DOUBLE_STACK:
            msg = _("It's too hard to reach the vehicle with the other vehicle in the way");
            return;
        case LOW_MORALE:
            msg = _("Your morale is too low to mend…");
            return;
        case LOW_LIGHT:
            msg = _("It's too dark to see what you are doing…");
            return;
        case INVALID_TARGET:
            msg = _("No faulty parts require mending.");
            return;
        case MOVING_VEHICLE:
            msg = _("You can't mend stuff while driving.");
            return;
        default:
            break;
    }

    restore_on_out_of_scope<std::optional<std::string>> prev_title(title);
    title = _("Choose a part here to mend:");

    avatar& you = get_avatar();
    const bool toggling = you.has_trait(trait_DEBUG_HS);
    auto sel = [toggling](const vehicle_part& pt) {
        if (toggling) {
            return !pt.faults_potential().empty();
        } else {
            return !pt.faults().empty();
        }
    };

    auto act = [&](const vehicle_part& pt) {
        avatar_funcs::mend_item(you, veh->part_base(veh->index_of_part(&pt)));
        sel_cmd = 'q';
    };

    overview(sel, act);
}

void veh_interact::do_refill() {
    switch (cant_do('f')) {
        case DOUBLE_STACK:
            msg = _(
                "You can't refill that fuel tank, it's too hard to reach with the other vehicle in the way");
            return;

        case MOVING_VEHICLE:
            msg = _("You can't refill a moving vehicle.");
            return;

        case INVALID_TARGET:
            msg = _("No parts can currently be refilled.");
            return;

        default:
            break;
    }

    restore_on_out_of_scope<std::optional<std::string>> prev_title(title);
    title = _("Select part to refill:");

    auto act = [&](const vehicle_part& pt) {
        auto validate = [&](const item& obj) {
            if (pt.is_tank()) {
                if (obj.is_container() && !obj.contents.empty()) {
                    return pt.can_reload(&obj.contents.front());
                }
            } else if (pt.is_fuel_store()) {
                bool can_reload = pt.can_reload(&obj);
                if (obj.typeId() == fuel_type_battery && can_reload) {
                    msg = _("You cannot recharge a vehicle battery with handheld batteries");
                    return false;
                } else {
                    if (obj.is_container() && !obj.contents.empty()) {
                        return pt.can_reload(&obj.contents.front());
                    }
                }
                return can_reload;
            }
            return false;
        };

        target = g->inv_map_splice(validate, string_format(_("Refill %s"), pt.name()), 1);
        if (target) {
            sel_vehicle_part = &pt;
            sel_vpart_info = &pt.info();
            sel_cmd = 'f';
        }
    };

    overview(can_refill, act);
}

// Both presentations and the activity pickers use the same part indices and values.
// An entry can be eligible even when there are more choices than available letters.
void veh_interact::calc_overview(input_context* picker) {
    overview_opts.clear();
    overview_headers.clear();
    using group = system_group;
    int generators = 0;
    int reactors = 0;
    const int net = veh->net_battery_charge_rate_w();
    const auto power = [](int watts) {
        return colorize(
            std::abs(watts) < 10000
                ? string_format(_("%+d W"), watts)
                : string_format(_("%+.1f kW"), watts / 1000.0),
            watts >= 0 ? c_light_green : c_light_red);
    };
    for (const auto& ref : veh->get_all_parts()) {
        const auto& pt = ref.part();
        const int index = ref.part_index();
        const auto before = overview_opts.size();
        const bool eligible = !picker || overview_enable(pt);
        const auto add = [&](group key, std::string value) {
            overview_opts.push_back({key, index, std::move(value), eligible});
        };
        const auto ammo = pt.ammo_current();
        const auto storage = [&](std::string value) {
            if (!ammo.is_null()) { value = colorize(value, ammo->color); }
            return pt.is_leaking() ? leak_marker + value + leak_marker : value;
        };
        if (pt.is_engine() && pt.is_available()) {
            const auto fuel = pt.fuel_current();
            add(group::engine,
                (fuel.is_null() ? std::string{} : colorize(item::nname(fuel), fuel->color) + "  ")
                    + (pt.enabled ? pgettext("vehicle part enabled value", "Yes")
                                  : pgettext("vehicle part enabled value", "No")));
        }
        if ((pt.is_tank() && pt.is_available())
            || (!pt.is_tank() && pt.is_fuel_store() && !pt.is_battery() && !pt.is_reactor()
                && !pt.is_broken())) {
            std::string value = _("Empty");
            if (!ammo.is_null()) {
                const bool liquid = pt.is_tank() && !pt.base->contents.empty();
                const auto volume =
                    liquid ? pt.base->contents.front().volume()
                           : pt.ammo_remaining() * (units::legacy_volume_factor / ammo->stack_size);
                value = string_format(
                    _("%s  %s %s"), item::nname(ammo), format_volume(volume), volume_units_abbr());
                if (liquid && pt.base->contents.front().rotten()) { value += _(" (rotten)"); }
            }
            add(group::tank, storage(value));
        }
        if (pt.is_available()) {
            if (pt.is_battery()) {
                const int capacity = pt.ammo_capacity();
                add(group::battery,
                    storage(
                        capacity > 0
                            ? string_format(_("%d  %d%%"), capacity,
                                            static_cast<int>(100.0 * pt.ammo_remaining() / capacity))
                            : _("Unavailable")));
            }
            if (pt.is_perpetual_power_source() && !pt.is_reactor()) {
                const int output = static_cast<int>(pt.info().epower * pt.health_percent());
                generators += output;
                add(group::generator,
                    string_format(
                        _("%+d W  %s"), output, pgettext("vehicle part enabled value", "Yes")));
            }
            if (pt.is_reactor() || pt.is_turret()) {
                const auto value = storage(
                    pt.ammo_remaining() && !ammo.is_null()
                        ? string_format("%s  %d", item::nname(ammo), pt.ammo_remaining())
                        : _("Empty"));
                if (pt.is_reactor()) {
                    if (veh->is_part_on(index)) {
                        reactors += static_cast<int>(pt.info().epower * pt.health_percent());
                    }
                    add(group::reactor, value);
                }
                if (pt.is_turret()) { add(group::turret, value); }
            }
            if (pt.is_seat()) {
                const npc* who = pt.crew();
                add(group::seat,
                    who ? colorize(who->name,
                                   pt.passenger_id == who->getID() ? c_green : c_light_gray)
                        : _("Unassigned"));
            }
        }
        // External selectors and fault mending may also target uncategorized parts.
        if (picker && eligible && pt.is_available() && before == overview_opts.size()) {
            add(group::other, {});
        }
    }
    if (reactors > 0 && net < 0) { reactors += net; }
    overview_headers[group::engine] =
        {_("Engines"),
         string_format(_("Safe %d kW / Max %d kW"), veh->total_power_w(true, true) / 1000,
                       veh->total_power_w() / 1000),
         _("Fuel / Use")};
    overview_headers[group::tank] = {_("Tanks"), {}, _("Contents / Qty")};
    overview_headers[group::battery] = {_("Batteries"), power(net), _("Capacity / Status")};
    overview_headers[group::generator] =
        {_("Power generators"), generators ? power(generators) : std::string{},
         _("Output / Status")};
    overview_headers[group::reactor] =
        {_("Reactors"), reactors ? string_format(_("Up to %s"), power(reactors)) : std::string{},
         _("Contents / Qty")};
    overview_headers[group::turret] = {_("Turrets"), {}, _("Ammo / Qty")};
    overview_headers[group::seat] = {_("Seats"), {}, _("Crew")};
    overview_headers[group::other] = {_("Other"), {}, {}};
    std::ranges::stable_sort(overview_opts, {}, &part_option::key);
    if (picker) {
        const auto letters = picker->get_available_single_char_hotkeys(
            "abdefhimnorsuwyABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
        size_t next = 0;
        for (auto& entry : overview_opts) {
            if (entry.eligible && next < letters.size()) { entry.hotkey = letters[next++]; }
        }
    }
    system_index =
        std::clamp(system_index, 0, std::max(0, static_cast<int>(overview_opts.size()) - 1));
}

void veh_interact::move_system(int delta) {
    if (overview_opts.empty()) { return; }
    int& index = overview_action ? overview_pos : system_index;
    const int count = overview_opts.size();
    for (int i = 0; i < count; ++i) {
        index = (index + delta + count) % count;
        if (overview_opts[index].eligible) { break; }
    }
    system_scroll = 0;
}

void veh_interact::display_systems(
    const menu_style::menu_pane& list, const menu_style::menu_pane& inspector) {
    menu_style::draw_heading(w_border, list, _("Equipment"));
    const auto origin = menu_style::origin(list.content);
    if (overview_opts.empty()) {
        trim_and_print(w_border, origin, list.content.width, menu_style::description(),
                       _("No equipment installed."));
        return;
    }
    const int selected = overview_action ? overview_pos : system_index;
    const auto& entry = overview_opts[selected];
    const auto& pt = veh->cpart(entry.index);
    const auto& header = overview_headers.at(entry.key);
    const int width = list.content.width;
    const int rows = list.content.height;
    // Headings consume display rows but never take focus.
    int focus = 0;
    int count = 0;
    for (int i = 0; i < static_cast<int>(overview_opts.size()); ++i) {
        if (!i || overview_opts[i].key != overview_opts[i - 1].key) { ++count; }
        if (i == selected) { focus = count; }
        ++count;
    }
    const int offset = std::clamp(focus - rows / 2, 0, std::max(0, count - rows));
    int row = -offset;
    for (int i = 0; i < static_cast<int>(overview_opts.size()) && row < rows; ++i) {
        const auto& opt = overview_opts[i];
        if (!i || opt.key != overview_opts[i - 1].key) {
            const auto& group = overview_headers.at(opt.key);
            if (row >= 0) {
                trim_and_print(w_border, origin + point(0, row), width, menu_style::hotkey(),
                               group.name + "  " + group.total);
            }
            ++row;
        }
        if (row >= 0 && row < rows) {
            const auto color =
                i == selected ? menu_style::selected()
                : opt.eligible
                    ? menu_style::text()
                    : menu_style::disabled();
            const auto prefix = opt.hotkey ? string_format("%c ", opt.hotkey) : "  ";
            const auto value = remove_color_tags(opt.value);
            const int spare = width - utf8_width(value) - 2;
            const auto name = prefix + veh->cpart(opt.index).name();
            const auto pos = origin + point(0, row);
            trim_and_print(w_border, pos, spare >= 16 ? spare : width, color, name);
            if (spare >= 16) {
                trim_and_print(w_border, pos + point(spare + 2, 0), width - spare - 2, color, value);
            }
        }
        ++row;
    }
    text_viewport::draw_overflow(w_border, list.scrollbar, count, offset);
    menu_style::draw_heading(w_border, inspector, pt.info().name());
    std::string body = header.name + "  " + header.total + "\n";
    if (!entry.value.empty()) { body += header.legend + "  " + entry.value + "\n"; }
    if (pt.is_tank()) {
        body +=
            string_format(_("Capacity: %s %s"), format_volume(pt.base->get_container_capacity()),
                          volume_units_abbr())
            + "\n";
    }
    if (pt.is_battery()) {
        body += string_format(_("Charge: %d / %d"), pt.ammo_remaining(), pt.ammo_capacity()) + "\n";
    }
    if (pt.is_fuel_store() && pt.is_leaking()) {
        body += colorize(_("Leaking"), c_light_red) + "\n";
    }
    body += string_format(_("Condition: %d / %d"), pt.hp(), pt.info().durability) + "\n";
    if (const auto label = vpart_position(*veh, entry.index).get_label()) {
        body += string_format(_("Label: %s"), *label) + "\n";
    }
    for (const auto& fault : pt.faults()) {
        body += colorize(fault->name(), c_red) + "\n" + fault->description() + "\n";
    }
    body +=
        vehicle_part_description(
            *veh, entry.index, inspector.content.width + 2, std::numeric_limits<int>::max())
            .first;
    const auto lines = foldstring(body, inspector.content.width);
    text_viewport::scroll(system_scroll, 0, lines.size(), inspector.content.height);
    text_viewport::draw(w_border, inspector, lines, system_scroll, menu_style::description());
}

void veh_interact::display_overview(const text_grid& list) {
    list.clear();
    std::optional<system_group> last;
    if (overview_action) {
        // Follow the selected row when wrapping or skipping ineligible entries.
        overview_offset = overview_pos;
        int used = 3;
        while (overview_offset > 0) {
            const int cost =
                overview_opts[overview_offset - 1].key == overview_opts[overview_offset].key ? 1 : 4;
            if (used + cost > list.height() - 2) { break; }
            used += cost;
            --overview_offset;
        }
    }
    int y = 0;
    if (overview_offset) {
        trim_and_print(list, point(1, y), list.width() - 1, c_yellow, _("'{' to scroll up"));
        y++;
    }
    for (int idx = overview_offset; idx < static_cast<int>(overview_opts.size()); ++idx) {
        const auto& pt = veh->cpart(overview_opts[idx].index);

        // if this is a new section print a header row
        if (last != overview_opts[idx].key) {
            y += !last ? 0 : 1;
            const auto& header = overview_headers.at(overview_opts[idx].key);
            trim_and_print(list, point(1, y), list.width() - 2, c_light_gray,
                           header.name + " " + header.total);
            right_print(
                list,
                y
                    + (utf8_width(header.name + header.total, true) + utf8_width(header.legend) + 4
                       > list.width()),
                1, c_light_gray, header.legend);
            y += 2;
            last = overview_opts[idx].key;
        }

        bool highlighted = false;
        // No action means no selecting, just highlight relevant ones
        if (overview_pos < 0 && overview_enable && !overview_action) {
            highlighted = overview_enable(pt);
        } else if (overview_pos == idx) {
            highlighted = true;
        }

        // Leave space for the hotkey and name even in the narrow classic picker.
        const auto& option = overview_opts[idx];
        const int value_width = std::min(utf8_width(option.value, true), list.width() - 10);
        const nc_color col = option.hotkey ? c_white : c_dark_gray;
        trim_and_print(
            list, point(1, y), list.width() - value_width - 3, highlighted ? hilite(col) : col,
            "<color_dark_gray>%c </color>%s", option.hotkey ? option.hotkey : ' ', pt.name());
        if (value_width > 0) {
            trim_and_print(list, point(list.width() - value_width - 1, y), value_width,
                           c_light_gray, option.value);
        }
        y++;
        if (y < (list.height() - 1)) {
            overview_limit = overview_offset;
        } else {
            overview_limit = idx;
            trim_and_print(list, point(1, y), list.width() - 1, c_yellow, _("'}' to scroll down"));
            break;
        }
    }

    list.present();
}

void veh_interact::overview(const overview_enable_t& enable, const overview_action_t& action) {
    restore_on_out_of_scope<overview_enable_t> prev_enable(overview_enable);
    restore_on_out_of_scope<overview_action_t> prev_action(overview_action);
    restore_on_out_of_scope<int> prev_pos(overview_pos);
    restore_on_out_of_scope<int> prev_scroll(system_scroll);
    restore_on_out_of_scope<int> prev_offset(overview_offset);
    restore_on_out_of_scope<tab_navigation> previous_tabs(tabs);
    restore_on_out_of_scope<int> restore_highlight(highlight_part);
    restore_on_out_of_scope<int> restore_description(description_offset);
    restore_on_out_of_scope<int> restore_list(parts_list_offset);
    restore_on_out_of_scope<int> restore_start(start_at);
    restore_on_out_of_scope<int> restore_limit(start_limit);
    const auto examined_mount = vehicle_cursor;
    int preferred = -1;
    if (!classic_layout && tabs.active() == systems && !overview_opts.empty()) {
        preferred = overview_opts[system_index].index;
    } else if (highlight_part >= 0 && highlight_part < static_cast<int>(parts_here.size())) {
        preferred = parts_here[highlight_part];
    }
    overview_enable = enable;
    overview_action = action;
    input_context picker("VEH_INTERACT");
    for (const auto* id :
         {"UP", "DOWN", "CONFIRM", "QUIT", "DESC_LIST_UP", "DESC_LIST_DOWN", "HELP_KEYBINDINGS",
          "VEHICLE_PREVIEW", "ZOOM_IN", "ZOOM_OUT", "ANY_INPUT"}) {
        picker.register_action(id);
    }
    calc_overview(&picker);
    auto first = std::ranges::find_if(overview_opts, [&](const auto& opt) {
        return opt.eligible && opt.index == preferred;
    });
    if (first == overview_opts.end()) {
        first = std::ranges::find(overview_opts, true, &part_option::eligible);
    }
    if (first == overview_opts.end()) { return; }
    overview_pos = first - overview_opts.begin();
    system_scroll = 0;
    tabs.select(systems);
    const auto current_ui = create_or_get_ui_adaptor();
    while (true) {
        const auto& entry = overview_opts[overview_pos];
        auto& pt = veh->part(entry.index);
        focus_part(entry.index);
        msg.reset();
        if (classic_layout && entry.key == system_group::engine) {
            msg = std::string{};
            for (const auto& fault : pt.faults()) {
                *msg += string_format(
                    "%s\n  %s\n\n", colorize(fault->name(), c_red),
                    colorize(fault->description(), c_light_gray));
            }
        }
        ui_manager::redraw();
        const auto input = picker.handle_input();
        if (preview_action(input)) { continue; }
        msg.reset();
        if (input == "QUIT") { break; }
        if (input == "UP" || input == "DOWN") {
            move_system(input == "UP" ? -1 : 1);
            continue;
        }
        if (input == "DESC_LIST_UP" || input == "DESC_LIST_DOWN") {
            system_scroll += input == "DESC_LIST_UP" ? -1 : 1;
            continue;
        }
        if (input == "ANY_INPUT") {
            const auto key = picker.get_raw_input().get_first_input();
            const auto found = std::ranges::find(overview_opts, key, &part_option::hotkey);
            if (!key || found == overview_opts.end()) { continue; }
            overview_pos = found - overview_opts.begin();
            system_scroll = 0;
            focus_part(found->index);
            ui_manager::redraw();
        } else if (input != "CONFIRM") {
            continue;
        }
        auto& selected = veh->part(overview_opts[overview_pos].index);
        if (overview_enable(selected)) { overview_action(selected); }
        break;
    }
    if (sel_cmd == ' ' && vehicle_cursor != examined_mount) {
        move_cursor(examined_mount - vehicle_cursor);
    }
}

void veh_interact::move_overview_line(int amount) {
    overview_offset += amount;
    overview_offset = std::max(0, overview_offset);
    overview_offset = std::min(overview_limit, overview_offset);
}

auto veh_interact::get_most_damaged_part() const -> vehicle_part* {
    auto part_damage_comparison = [](const vpart_reference& a, const vpart_reference& b) {
        return !b.part().removed && b.part().base->damage() > a.part().base->damage();
    };
    const vehicle_part_range vpr = veh->get_all_parts();
    auto high_damage_iterator = std::max_element(vpr.begin(), vpr.end(), part_damage_comparison);
    if (high_damage_iterator == vpr.end() || high_damage_iterator->part().removed) {
        return nullptr;
    }

    return &(*high_damage_iterator).part();
}

auto veh_interact::get_most_repariable_part() const -> vehicle_part* {
    auto& part = veh_utils::most_repairable_part(*veh, get_avatar());
    return part ? &part : nullptr;
}

auto veh_interact::can_remove_part(int idx, const Character& who) -> bool {
    const auto& part = veh->part(idx);
    const auto& info = part.info();
    std::string nmsg;

    if (part.is_broken()) {
        nmsg += string_format(
            _("<color_white>Removing the broken %1$s may yield some fragments.</color>\n"),
            part.name());
    } else {
        // TODO!: push up
        detached_ptr<item> result_of_removal = part.properties_to_item();
        nmsg += string_format(
            _("<color_white>Removing the %1$s will yield:</color>\n> %2$s\n"), part.name(),
            result_of_removal->display_name());
    }

    const auto reqs = info.removal_requirements();
    bool ok = format_reqs(nmsg, reqs, info.removal_skills, info.removal_time(who));
    std::string additional_requirements;
    bool lifting_or_jacking_required = false;

    int lvl = 0;
    int str = 0;
    quality_id qual;
    bool use_aid = false;
    bool use_str = false;
    if (info.has_flag("NEEDS_JACKING")) {
        lifting_or_jacking_required = true;
        qual = qual_JACK;
        lvl = jack_quality(*veh);
        str = veh->lift_strength();
        use_aid = (max_jack >= lvl) || can_self_jack();
        use_str = character_funcs::can_lift_with_helpers(who, str);
    } else if (get_option<bool>("DISABLE_LIFTING") || info.has_flag("NO_LIFT_REQ")) {
        use_aid = true;
        use_str = true;
    } else {
        lifting_or_jacking_required = true;
        qual = qual_LIFT;

        // TODO!: push up
        item& base = *item::spawn_temporary(info.item);
        lvl = std::ceil(
            units::quantity<double, units::mass::unit_type>(base.weight()) / TOOL_LIFT_FACTOR);
        str = base.lift_strength();
        use_aid = max_lift >= lvl;
        use_str = character_funcs::can_lift_with_helpers(who, base.lift_strength());
    }

    if (!(use_aid || use_str)) { ok = false; }
    if (lifting_or_jacking_required) {
        nc_color aid_color = use_aid ? c_green : (use_str ? c_dark_gray : c_red);
        nc_color str_color = use_str ? c_green : (use_aid ? c_dark_gray : c_red);
        const auto helpers = character_funcs::get_crafting_helpers(who);
        //~ %1$s is quality name, %2$d is quality level
        std::string aid_string = string_format(_("1 tool with %1$s %2$d"), qual.obj().name, lvl);

        std::string str_string;
        if (!helpers.empty()) {
            str_string = string_format(_("strength ( assisted ) %d"), str);
        } else {
            str_string = string_format(_("strength %d"), str);
        }

        additional_requirements +=
            string_format(_("> %1$s <color_white>OR</color> %2$s"), colorize(aid_string, aid_color),
                          colorize(str_string, str_color))
            + "\n";
    }
    std::string reason;


    bool inside_vehicle = false;
    if (who.in_vehicle) {
        if (const optional_vpart_position vp = ::get_player_map().veh_at(who.bub_pos())) {
            if (vp->is_inside()) { inside_vehicle = true; }
        }
    }

    if (!inside_vehicle && info.has_flag("NOREMOVE_OUTSIDE")) {
        additional_requirements +=
            string_format(_("> %1$s%2$s</color>"), status_color(false),
                          "You must be inside the vehicle to remove this.")
            + "\n";
        ok = false;
    }
    if (inside_vehicle && info.has_flag("NOREMOVE_INSIDE")) {
        additional_requirements +=
            string_format(_("> %1$s%2$s</color>"), status_color(false),
                          "You must be outside the vehicle to remove this.")
            + "\n";
        ok = false;
    }
    if (!veh->can_unmount(idx, reason)) {
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is
        // pre-translated reason
        additional_requirements +=
            string_format(_("> %1$s%2$s</color>"), status_color(false), reason) + "\n";
        ok = false;
    }
    if (!additional_requirements.empty()) {
        nmsg += _("<color_white>Additional requirements:</color>\n");
        nmsg += additional_requirements;
    }
    const nc_color desc_color = part.is_broken() ? c_dark_gray : c_light_gray;
    info.format_description(nmsg, desc_color, w_msg.width() - 4);

    msg = colorize(nmsg, c_light_gray);
    return ok || get_avatar().has_trait(trait_DEBUG_HS);
}

void veh_interact::do_remove() {
    task_reason reason = cant_do('o');

    if (reason == INVALID_TARGET) {
        msg = _("No parts here.");
        return;
    }

    restore_on_out_of_scope<std::optional<std::string>> prev_title(title);
    title = _("Choose a part here to remove:");
    const auto previous_view = tabs.active();
    restore_on_out_of_scope<part_work> prev_work(work);
    restore_on_out_of_scope<int> prev_scroll(description_offset);
    restore_on_out_of_scope<tab_navigation> previous_tabs(tabs);
    if (!classic_layout) {
        work = part_work::remove;
        description_offset = 0;
        tabs.select(installed);
    }

    player& you = *get_player_character().as_player();
    int pos = std::max(0, highlight_part);
    if (highlight_part < 0 && (classic_layout || previous_view != installed)) {
        for (size_t i = 0; i < parts_here.size(); ++i) {
            if (can_remove_part(parts_here[i], you)) {
                pos = i;
                break;
            }
        }
    }
    msg.reset();

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor();

    restore_on_out_of_scope<overview_enable_t> prev_overview_enable(overview_enable);

    restore_on_out_of_scope<int> prev_hilight_part(highlight_part);

    const auto blocker = [&]() -> std::string {
        switch (reason) {
            case DOUBLE_STACK:
                return _("It's too hard to reach the vehicle with the other vehicle in the way");
            case LOW_MORALE:
                return _("Your morale is too low to construct…");
            case LOW_LIGHT:
                return _("It's too dark to see what you are doing…");
            case NOT_FREE:
                return _("You cannot remove that part while something is attached to it.");
            case MOVING_VEHICLE:
                return _("Better not remove something while driving.");
            default:
                return {};
        }
    };
    while (true) {
        int part = parts_here[pos];

        const bool can_remove = can_remove_part(part, you);
        work_ready = can_remove && reason == CAN_DO;
        if (reason != CAN_DO) { msg = colorize(blocker(), c_light_red) + "\n" + msg.value_or(""); }

        if (classic_layout) {
            overview_enable = [this, part](const vehicle_part& pt) {
                return &pt == &veh->part(part);
            };
            calc_overview();
        }
        highlight_part = pos;
        ui_manager::redraw();

        // read input
        const std::string action = main_context.handle_input();
        msg.reset();
        if (can_remove && (action == "REMOVE" || action == "CONFIRM")) {
            reason = cant_do('o');
            if (reason == INVALID_TARGET || !can_remove_part(part, you)) { continue; }
            if (reason != CAN_DO) {
                msg = blocker();
                return;
            }
            const std::vector<npc*> helpers = character_funcs::get_crafting_helpers(you, 3);
            for (const npc* np : helpers) {
                add_msg(m_info, _("%s helps with this task…"), np->name);
            }
            sel_vehicle_part = &veh->part(part);
            sel_vpart_info = &sel_vehicle_part->info();
            sel_cmd = 'o';
            break;
        } else if (action == "QUIT") {
            break;
        } else {
            navigate_work(pos, action, parts_here.size());
        }
    }
}

void veh_interact::do_siphon() {
    switch (cant_do('s')) {
        case DOUBLE_STACK:
            msg = _("It's too hard to siphon from the vehicle with the other vehicle in the way");
            return;

        case INVALID_TARGET:
            msg = _("The vehicle has no liquid fuel left to siphon.");
            return;

        case LACK_TOOLS:
            msg = _("You need a <color_red>hose</color> to siphon liquid fuel.");
            return;

        case MOVING_VEHICLE:
            msg = _("You can't siphon from a moving vehicle.");
            return;

        default:
            break;
    }

    restore_on_out_of_scope<std::optional<std::string>> prev_title(title);
    title = _("Select part to siphon:");

    auto sel = [&](const vehicle_part& pt) {
        return (pt.is_tank() && pt.base->contents_made_of(LIQUID));
    };

    auto act = [&](const vehicle_part& pt) {
        on_out_of_scope restore_ui([&]() { hide_ui(false); });
        hide_ui(true);
        const item& base = pt.get_base();
        const int idx = veh->find_part(base); // TODO!: Wtf is this way of finding the part number?
        liquid_handler::handle_liquid(veh, idx, 1);
    };

    overview(sel, act);
}

auto veh_interact::do_unload() -> bool {
    switch (cant_do('d')) {
        case DOUBLE_STACK:
            msg = _("You cant unloade with the other vehicle in the way");
            return false;

        case INVALID_TARGET:
            msg = _("The vehicle has no solid fuel left to remove.");
            return false;

        case MOVING_VEHICLE:
            msg = _("You can't unload from a moving vehicle.");
            return false;

        default:
            break;
    }

    act_vehicle_unload_fuel(veh);
    return true;
}

void veh_interact::do_change_shape() {
    if (cant_do('p') == task_reason::INVALID_TARGET) {
        msg = _(
            "No parts here or the part visible from your position does not have different shapes");
        return;
    }

    vehicle_part& part = veh->part(displayed_part);
    const vpart_info& part_info = part.info();

    using v_shapes = std::vector<const vpart_info*, std::allocator<const vpart_info*>>;
    const v_shapes& shapes = vpart_shapes[part_info.name() + part_info.item.str()];

    uilist smenu;
    smenu.text = _("Choose shape:");
    smenu.w_width_setup = [this]() { return w_list.width(); };
    smenu.w_x_setup = [this](const int) { return w_list.origin().x; };
    smenu.w_y_setup = [this](const int) { return w_list.origin().y; };

    int ret_code = 0;
    for (const vpart_info* const shape : shapes) {
        uilist_entry entry(shape->name());
        entry.retval = ret_code++;
        entry.extratxt.left = 1;
        entry.extratxt.sym = special_symbol(shape->sym);
        entry.extratxt.color = shape->color;
        smenu.entries.emplace_back(entry);
    }

    sort_uilist_entries_by_line_drawing(smenu.entries);

    smenu.query();
    if (smenu.ret >= 0) {
        const vpart_info* selected_shape = shapes[smenu.ret];
        part.proxy_part_id = selected_shape->get_id();
        part.proxy_sym = selected_shape->sym;
    }
}

void veh_interact::do_assign_crew() {
    if (cant_do('w') != CAN_DO) {
        msg = _("Need at least one seat and an ally to assign crew members.");
        return;
    }

    restore_on_out_of_scope<std::optional<std::string>> prev_title(title);
    title = _("Assign crew positions:");

    auto sel = [](const vehicle_part& pt) { return pt.is_seat(); };

    auto act = [&](vehicle_part& pt) {
        uilist menu;
        menu.text = _("Select crew member");

        if (pt.crew()) { menu.addentry(0, true, 'c', _("Clear assignment")); }

        for (const npc* e : g->allies()) {
            menu.addentry(e->getID().get_value(), true, -1, e->name);
        }

        menu.query();
        if (menu.ret == 0) {
            pt.unset_crew();
        } else if (menu.ret > 0) {
            const auto& who = *::critter_by_id<npc>(character_id(menu.ret));
            veh->assign_seat(pt, who);
        }
    };

    overview(sel, act);
}

void veh_interact::do_rename() {
    std::string name =
        string_input_popup().title(_("Enter new vehicle name:")).width(20).query_string();
    if (!name.empty()) {
        veh->name = name;
        if (veh->tracking_on) {
            get_overmapbuffer(veh->get_dimension()).remove_vehicle(veh);
            // Add the vehicle again, this time with the new name
            get_overmapbuffer(veh->get_dimension()).add_vehicle(veh);
        }
    }
}

void veh_interact::do_relabel() {
    if (cant_do('a') == INVALID_TARGET) {
        msg = _("There are no parts here to label.");
        return;
    }

    const vpart_position vp(*veh, displayed_part);
    std::string text =
        string_input_popup()
            .title(_("New label:"))
            .width(20)
            .text(vp.get_label().value_or(""))
            .query_string();
    // empty input removes the label
    vp.set_label(text);
}

/**
 * Returns the first part on the vehicle at the given position.
 * @param d The coordinates, relative to the viewport's 0-point (?)
 * @return The first vehicle part at the specified coordinates.
 */
auto veh_interact::part_at(tripoint_bub_ms d) -> int {
    return veh->part_displayed_at(veh->bubble_to_mount(d));
}

/**
 * Checks to see if you can potentially install this part at current position.
 * Affects coloring in display_list() and is also used to
 * sort can_mount so potentially installable parts come first.
 */
auto veh_interact::can_potentially_install(const vpart_info& vpart) -> bool {
    return get_avatar().has_trait(trait_DEBUG_HS)
        || vpart.install_requirements().can_make_with_inventory(crafting_inv, is_crafting_component);
}

/**
 * Moves the cursor on the vehicle editing window.
 * @param d How far to move the cursor.
 */
void veh_interact::move_cursor(tripoint_rel_veh d) {
    const auto& here = get_map();

    vehicle_cursor += d;
    if (d != tripoint_rel_veh::zero()) {
        highlight_part = -1;
        start_limit = 0;
        parts_list_offset = 0;
        description_offset = 0;
    }

    // Update the current active component index to the new position.
    displayed_part = veh->part_displayed_at(vehicle_cursor);
    const auto vehp = veh->mount_to_bubble(vehicle_cursor);
    const bool has_critter = ::critter_at(vehp);
    const auto ovp = here.veh_at(vehp);
    // Mountable furniture blocks construction unless this vehicle already occupies it.
    mount_obstructed =
        here.has_flag(flag_MOUNTABLE, vehp)
            ? !ovp || &ovp->vehicle() != veh
            : here.impassable_ter_furn(vehp) || (ovp && &ovp->vehicle() != veh);

    can_mount.clear();
    if (!mount_obstructed) {
        int divider_index = 0;
        for (const auto& vp : vpart_info::get_all()) {
            if (has_critter && vp.has_flag(VPFLAG_OBSTACLE)) { continue; }
            if (veh->can_mount(vehicle_cursor, vp.get_id())) {
                if (vp.get_id() != vpart_shapes[vp.name() + vp.item.str()][0]->get_id()) {
                    // only add first shape to install list
                    continue;
                }
                if (can_potentially_install(vp)) {
                    can_mount.insert(can_mount.begin() + divider_index++, &vp);
                } else {
                    can_mount.push_back(&vp);
                }
            }
        }
    }

    need_repair.clear();
    parts_here.clear();
    if (displayed_part >= 0) {
        parts_here = veh->parts_at_relative(vehicle_cursor, true);
        for (size_t i = 0; i < parts_here.size(); i++) {
            auto& pt = veh->part(parts_here[i]);

            if (pt.base->damage() > 0 && pt.info().is_repairable()) { need_repair.push_back(i); }
        }
    }

    /* Update the lifting quality to be the that is available for this newly selected tile */
    cache_tool_availability_update_lifting(vehp);
}

void veh_interact::display_grid() {
    // border window
    draw_border(w_border);

    // match grid lines
    const int y_mode = w_mode.height() + 1;
    // |-
    mvwputch(w_border, point(0, y_mode), BORDER_COLOR, LINE_XXXO);
    // -|
    mvwputch(w_border, point(TERMX - 1, y_mode), BORDER_COLOR, LINE_XOXX);
    const int y_list = w_list.origin().y + w_list.height();
    // |-
    mvwputch(w_border, point(0, y_list), BORDER_COLOR, LINE_XXXO);
    // -|
    mvwputch(w_border, point(TERMX - 1, y_list), BORDER_COLOR, LINE_XOXX);

    const int grid_w = w_border.width() - 2;

    // Two lines dividing the three middle sections.
    for (int i = 1 + w_mode.height(); i < (1 + w_mode.height() + page_size); ++i) {
        // |
        mvwputch(w_border, point(w_disp.width() + 1, i + 1), BORDER_COLOR, LINE_XOXO);
        // |
        mvwputch(w_border, point(w_disp.width() + 2 + w_list.width(), i + 1), BORDER_COLOR,
                 LINE_XOXO);
    }
    // Two lines dividing the vertical menu sections.
    for (int i = 0; i < grid_w; ++i) {
        // -
        mvwputch(w_border, point(i + 1, w_mode.height() + 1), BORDER_COLOR, LINE_OXOX);
        // -
        mvwputch(w_border, point(i + 1, w_mode.height() + 2 + page_size), BORDER_COLOR, LINE_OXOX);
    }
    // Fix up the line intersections.
    mvwputch(w_border, point(w_disp.width() + 1, w_mode.height() + 1), BORDER_COLOR, LINE_OXXX);
    // _|_
    mvwputch(w_border, point(w_disp.width() + 1, w_mode.height() + 2 + page_size), BORDER_COLOR,
             LINE_XXOX);
    mvwputch(w_border, point(w_disp.width() + 2 + w_list.width(), w_mode.height() + 1),
             BORDER_COLOR, LINE_OXXX);
    // _|_
    mvwputch(w_border, point(w_disp.width() + 2 + w_list.width(), w_mode.height() + 2 + page_size),
             BORDER_COLOR, LINE_XXOX);

    w_border.present();
}

auto veh_interact::preview_action(const std::string& action) -> bool {
    if (action == "VEHICLE_PREVIEW") {
        switch (preview_view) {
            case vehicle_view::inspect:
                preview_view = vehicle_view::exterior;
                break;
            case vehicle_view::exterior:
                preview_view = vehicle_view::interior;
                break;
            case vehicle_view::interior:
                preview_view = vehicle_view::structure;
                break;
            case vehicle_view::structure:
                preview_view = vehicle_view::damage;
                break;
            case vehicle_view::damage:
                preview_view = vehicle_view::inspect;
                break;
        }
        return true;
    }
#if defined(TILES)
    if (action == "ZOOM_IN" || action == "ZOOM_OUT") {
        preview_zoom = std::clamp(action == "ZOOM_IN" ? preview_zoom * 2 : preview_zoom / 2, 8, 64);
        return true;
    }
#endif
    return false;
}

auto veh_interact::preview_at(tripoint_mnt_veh center) const -> vehicle_preview {
    int selected = -1;
    if (!classic_layout && tabs.active() == roadside && !issues.empty()) {
        selected = issues[issue_index].part;
    } else if (highlight_part >= 0 && highlight_part < static_cast<int>(parts_here.size())) {
        selected = parts_here[highlight_part];
    }
    return {*veh, center, selected, install_info ? sel_vpart_info : nullptr, preview_view};
}

void veh_interact::display_veh(const text_grid& pane, tripoint_mnt_veh center) {
    const auto preview = preview_at(center);
    pane.clear();
#if defined(TILES)
    if (get_option<bool>("VEHICLE_EDIT_TILES") && tilecontext) {
        pane.present();
        tilecontext->display_vehicle(preview, pane, preview_zoom);
        return;
    }
#endif
    const point h_size = point(pane.width(), pane.height()) / 2;

    if (debug_mode) {
        // show CoM, pivot in debug mode

        auto pivot = veh->pivot_point();
        auto com = veh->local_center_of_mass();

        mvwprintz(pane, point_zero, c_green, "CoM   %d,%d", com.x(), com.y());
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz(pane, point(0, 1), c_red, "Pivot %d,%d", pivot.x(), pivot.y());
        mvwprintz(pane, point(0, 2), c_dark_gray, "Cur   %d,%d", center.x(), center.y());

        const auto com_s = (com - center).xy().rotate(3) + h_size;
        const auto pivot_s = (pivot - center).xy().rotate(3) + h_size;

        for (int x = 0; x < pane.width(); ++x) {
            if (x <= com_s.x()) { mvwputch(pane, point(x, com_s.y()), c_green, LINE_OXOX); }

            if (x >= pivot_s.x()) { mvwputch(pane, point(x, pivot_s.y()), c_red, LINE_OXOX); }
        }

        for (int y = 0; y < pane.height(); ++y) {
            if (y <= com_s.y()) { mvwputch(pane, point(com_s.x(), y), c_green, LINE_XOXO); }

            if (y >= pivot_s.y()) { mvwputch(pane, point(pivot_s.x(), y), c_red, LINE_XOXO); }
        }
    }

    // Draw guidelines to make current selection point more visible.
    for (int y = 0; y < pane.height(); ++y) {
        mvwputch(pane, point(h_size.x, y), c_dark_gray, LINE_XOXO);
    }

    for (int x = 0; x < pane.width(); ++x) {
        mvwputch(pane, point(x, h_size.y), c_dark_gray, LINE_OXOX);
    }

    nc_color col = c_black;
    int sym = ' ';
    for (const auto& cell : preview.cells()) {
        const auto q = (cell.mount - center).xy().rotate(3);
        const auto* part = cell.candidate ? nullptr : &veh->cpart(cell.index);
        const auto angle = normalize(270_degrees + (part ? part->direction : 0_degrees));
        int glyph = tileray(angle).dir_symbol(
            part ? veh->part_sym(cell.index, true) : cell.candidate->sym);
        auto color =
            part ? veh->part_color(
                       cell.index,
                       preview.view != vehicle_view::inspect || cell.index == preview.selected)
                 : cell.candidate->color;
        if (preview.view == vehicle_view::damage && part && part->damage_percent() > 0) {
            glyph = part->is_broken() ? 'X' : '!';
            color = part->is_broken() ? c_light_red : c_yellow;
        }
        if (cell.mount == center) {
            col = color;
            sym = glyph;
        } else {
            mvwputch(pane, h_size + q.raw(), color, special_symbol(glyph));
        }
    }
    mvwputch(pane, h_size,
             center == vehicle_cursor && mount_obstructed ? red_background(col) : hilite(col),
             special_symbol(sym));
    pane.present();
}

static auto wheel_state_description(const vehicle& veh) -> std::string {
    bool is_boat = !veh.floating.empty();
    bool is_land = !veh.wheelcache.empty() || !is_boat;

    bool suf_land = veh.sufficient_wheel_config();
    bool bal_land = veh.balanced_wheel_config();

    bool suf_boat = veh.can_float();

    float steer = veh.steering_effectiveness();

    std::string wheel_status;
    if (!suf_land && is_boat) {
        wheel_status = _("<color_light_red>disabled</color>");
    } else if (!suf_land) {
        wheel_status = _("<color_light_red>lack</color>");
    } else if (!bal_land) {
        wheel_status = _("<color_light_red>unbalanced</color>");
    } else if (steer < 0) {
        wheel_status = _("<color_light_red>no steering</color>");
    } else if (steer < 0.033) {
        wheel_status = _("<color_light_red>broken steering</color>");
    } else if (steer < 0.5) {
        wheel_status = _("<color_light_red>poor steering</color>");
    } else {
        wheel_status = _("<color_light_green>enough</color>");
    }

    std::string boat_status;
    if (!suf_boat) {
        boat_status = _("<color_light_red>sinks</color>");
    } else {
        boat_status = _("<color_light_blue>floats</color>");
    }

    if (is_boat && is_land) {
        return string_format(_("Wheels/boat: %s/%s"), wheel_status, boat_status);
    }

    if (is_boat) { return string_format(_("Boat: %s"), boat_status); }

    return string_format(_("Wheels: %s"), wheel_status);
}

void veh_interact::assess_vehicle() {
    issues.clear();
    fuels = veh->get_printable_fuel_types();
    std::erase(fuels, fuel_type_battery);
    move_fuel_cursor(0);
    empty_tanks = 0;

    int controls = -1;
    int battery = -1;
    int wheel = -1;
    int steering = -1;
    int seats = 0;
    int tanks = 0;
    std::vector<int> damaged;
    for (const auto& ref : veh->get_all_parts()) {
        const auto& part = ref.part();
        const int index = ref.part_index();
        if (part.is_seat() && part.is_available()) { ++seats; }
        if (part.is_tank() && part.is_available()) {
            ++tanks;
            if (part.ammo_remaining() == 0) { ++empty_tanks; }
        }
        if (part.is_battery()) { battery = index; }
        if (part.info().has_flag(VPFLAG_CONTROLS)) { controls = index; }
        if (part.info().has_flag("WHEEL") && (wheel < 0 || part.is_broken())) { wheel = index; }
        if (part.info().has_flag("STEERABLE") && (steering < 0 || part.is_broken())) {
            steering = index;
        }
        if (part.damage_percent() > 0) { damaged.push_back(index); }
    }
    equipment =
        string_format(_("Engines %d   Seats %d   Tanks %d"), veh->engines.size(), seats, tanks);

    if (veh->is_locked) { issues.push_back({_("Vehicle locked"), controls, c_light_red}); }
    if (!veh->has_part(VPFLAG_CONTROLS) && !veh->has_part("REMOTE_CONTROLS")) {
        issues.push_back({_("No working controls"), controls, c_light_red});
    }

    // Inspect possible fuels without selecting one, rolling a start or reading actual faults.
    static const fault_id starter("fault_engine_starter");
    static const itype_id muscle("muscle");
    // start_engines enables all intact engines when none are selected.
    const bool auto_enable = std::ranges::none_of(veh->engines, [this](int index) {
        const auto& part = veh->cpart(index);
        return part.enabled && !part.is_broken();
    });
    bool enabled = false;
    bool fueled = false;
    bool powered = false;
    int engine = -1;
    const bool charged = !veh->engines.empty() && veh->fuel_left(fuel_type_battery, true) > 0;
    for (size_t i = 0; i < veh->engines.size(); ++i) {
        const auto& part = veh->cpart(veh->engines[i]);
        if (!veh->is_engine_on(i) && !(auto_enable && part.is_available())) { continue; }
        enabled = true;
        const auto& info = part.info();
        if (!info.fuel_type.is_null() && info.fuel_type != muscle && !veh->is_perpetual_type(i)
            && veh->engine_fuel_left(i, true) <= 0
            && !std::ranges::any_of(info.engine_fuel_opts(), [this](const itype_id& id) {
                   return veh->fuel_left(id, true) > 0;
               })) {
            if (engine < 0) { engine = veh->engines[i]; }
            continue;
        }
        fueled = true;
        if (veh->engine_on || charged || !part.faults_potential().contains(starter)) {
            powered = true;
            break;
        }
    }
    if (!enabled) {
        issues.push_back(
            {veh->engines.empty() ? _("No engine installed") : _("No working engine"),
             veh->engines.empty() ? -1 : veh->engines.front(), c_light_red});
    } else if (!fueled) {
        const bool electric = veh->part(engine).fuel_current() == fuel_type_battery;
        issues.push_back(
            {electric ? _("No battery power for motor") : _("No fuel for available engines"),
             electric && battery >= 0 ? battery : engine, c_light_red});
    } else if (!powered) {
        issues.push_back({_("No battery power for starter"), battery, c_light_red});
    }

    const bool boat = !veh->floating.empty();
    const bool air = veh->has_lift();
    const bool land = !veh->wheelcache.empty() || (!boat && !air);
    const bool afloat = boat && veh->can_float();
    const bool lift = air && veh->has_sufficient_lift();
    const auto steer = land ? veh->steering_effectiveness() : 0.0f;
    const bool rolling = land && veh->valid_wheel_config() && steer >= 0.033;
    const bool mobile = rolling || afloat || lift;
    const bool blocked = !issues.empty() || !mobile;
    const auto mobility_color = mobile ? c_yellow : c_light_red;
    if (land && !veh->sufficient_wheel_config()) {
        issues.push_back({_("Too few working wheels"), wheel, mobility_color});
    } else if (land && !veh->balanced_wheel_config()) {
        issues.push_back({_("Wheels unbalanced"), wheel, mobility_color});
    } else if (land && steer < 0.033) {
        issues.push_back({_("No working steering"), steering, mobility_color});
    }
    if (boat && !afloat) { issues.push_back({_("Insufficient flotation"), -1, mobility_color}); }
    if (air && !lift) { issues.push_back({_("Insufficient lift"), -1, mobility_color}); }
    assessment =
        colorize(blocked ? _("Known blockers") : _("No known blockers"),
                 blocked ? c_light_red : c_light_green);
    assessment +=
        veh->engine_on ? _("   Engine running")
        : !enabled     ? _("   Engine unavailable")
                       : _("   Start untested");
    if (rolling && steer < 0.5) { issues.push_back({_("Poor steering"), steering, c_yellow}); }
    if (!veh->has_part(VPFLAG_CONTROLS) && veh->has_part("REMOTE_CONTROLS")) {
        issues.push_back({_("Remote controls only"), -1, c_yellow});
    }
    std::stable_sort(damaged.begin(), damaged.end(), [this](int a, int b) {
        return veh->part(a).damage_percent() > veh->part(b).damage_percent();
    });
    for (int index : damaged) {
        const auto& part = veh->cpart(index);
        issues.push_back(
            {part.is_broken()
                 ? string_format(_("Broken: %s"), part.info().name())
                 : string_format(_("%d%% damaged: %s"),
                                 std::max(1, static_cast<int>(part.damage_percent() * 100)),
                                 part.info().name()),
             index, part.is_broken() ? c_yellow : menu_style::description()});
    }
    issue_index = std::min(issue_index, std::max(0, static_cast<int>(issues.size()) - 1));
}

void veh_interact::inspect_issue() {
    if (!issues.empty()) {
        const int index = issues[issue_index].part;
        if (index < 0) {
            tabs.select(systems);
            return;
        }
        inspect_part(index);
        return;
    }
    tabs.select(installed);
}

void veh_interact::focus_part(int index) {
    const auto mount = veh->cpart(index).mount;
    if (mount != vehicle_cursor) { move_cursor(mount - vehicle_cursor); }
    const auto found = std::ranges::find(parts_here, index);
    if (found != parts_here.end()) { select_layer(found - parts_here.begin()); }
}

void veh_interact::inspect_part(int index) {
    focus_part(index);
    tabs.select(installed);
}

void veh_interact::select_layer(int row) {
    if (parts_here.empty()) { return; }
    highlight_part = std::clamp(row, 0, static_cast<int>(parts_here.size()) - 1);
    parts_list_offset = std::max(0, highlight_part - 2);
    start_at = start_limit = highlight_part;
    description_offset = 0;
}

static auto cargo_capacity(const vehicle& veh) -> units::volume {
    units::volume total = 0_ml;
    for (const auto& vp : veh.get_any_parts("CARGO")) { total += veh.max_volume(vp.part_index()); }
    return total;
}

static auto cargo_summary(const vehicle& veh) -> std::string {
    const auto total_cargo = cargo_capacity(veh);
    units::volume free_cargo = 0_ml;
    for (const auto& vp : veh.get_any_parts("CARGO")) {
        free_cargo += veh.free_volume(vp.part_index());
    }
    return string_format(
        _("<color_light_blue>%s</color> / <color_light_blue>%s</color> %s"),
        format_volume(total_cargo - free_cargo), format_volume(total_cargo), volume_units_abbr());
}

void veh_interact::display_editor() {
    const int width = menu_style::menu_text_width(TERMX);
    std::vector<std::string> actions;
    const auto active = tabs.active();
    std::vector<std::string> hints;
    int footer_rows = 0;
    if (overview_action) {
        hints = format_action_hints(
            main_context,
            {{"CONFIRM", to_translation("Choose")},
             {"UP", to_translation("Previous")},
             {"DOWN", to_translation("Next")},
             {"DESC_LIST_UP", to_translation("Details up")},
             {"DESC_LIST_DOWN", to_translation("Details down")},
             {"QUIT", to_translation("Cancel")},
             {"HELP_KEYBINDINGS", to_translation("Keys")}},
            width);
        footer_rows = hints.size();
    } else if (!install_info && work == part_work::browse) {
        for (const auto& action : editor_actions()) {
            if (actions.empty()
                || utf8_width(actions.back(), true) + 2 + utf8_width(action, true) > width) {
                actions.push_back(action);
            } else {
                actions.back() += "  " + action;
            }
        }
        const auto navigation = [&](int page) {
            std::vector<action_hint> hints = {{"NEXT_TAB", to_translation("View")}};
            if (page == roadside) {
                hints.push_back({"DOWN", to_translation("Next issue")});
                hints.push_back({"CONFIRM", to_translation("Inspect")});
            } else if (page == installed) {
                hints.push_back({"CONFIRM", to_translation("Classic")});
                hints.push_back({"PARTS_LIST_UP", to_translation("Previous layer")});
                hints.push_back({"PARTS_LIST_DOWN", to_translation("Next layer")});
                hints.push_back({"DESC_LIST_UP", to_translation("Details up")});
                hints.push_back({"DESC_LIST_DOWN", to_translation("Details down")});
            } else {
                hints.push_back({"DOWN", to_translation("Scroll")});
                if (page == systems) {
                    hints.push_back({"CONFIRM", to_translation("Inspect")});
                    hints.push_back({"DESC_LIST_UP", to_translation("Details up")});
                    hints.push_back({"DESC_LIST_DOWN", to_translation("Details down")});
                } else {
                    if (damaged_index >= 0) {
                        hints.push_back({"CONFIRM", to_translation("Most damaged")});
                    }
                    if (repair_index >= 0 && repair_index != damaged_index) {
                        hints.push_back({"PARTS_LIST_DOWN", to_translation("Needs repair")});
                    }
                }
            }
            if (fuels.size() > 1) {
                hints.push_back({"FUEL_LIST_UP", to_translation("Previous fuel")});
                hints.push_back({"FUEL_LIST_DOWN", to_translation("Next fuel")});
            }
            hints.push_back({"HELP_KEYBINDINGS", to_translation("Keys")});
            return format_action_hints(main_context, hints, width);
        };
        const auto overview_hints = navigation(roadside);
        const auto parts_hints = navigation(installed);
        const auto scroll_hints = navigation(systems);
        const auto stats_hints = navigation(statistics);
        hints =
            active == roadside    ? overview_hints
            : active == installed ? parts_hints
            : active == systems
                ? scroll_hints
                : stats_hints;
        footer_rows =
            actions.size()
            + std::max({overview_hints.size(), parts_hints.size(), scroll_hints.size(),
                        stats_hints.size()});
    } else if (install_info) {
        const auto* node = install_info->tree.focused();
        const auto install_hints = [&](bool group) {
            return format_action_hints(
                install_info->context,
                {{"CONFIRM", group ? to_translation("Toggle group") : to_translation("Install")},
                 {"FILTER", to_translation("Search")},
                 {"RESET_FILTER", to_translation("Clear")},
                 {"TEXT_SCROLL_UP", to_translation("Details up")},
                 {"TEXT_SCROLL_DOWN", to_translation("Details down")},
                 {"PAGE_UP", to_translation("Page up")},
                 {"PAGE_DOWN", to_translation("Page down")},
                 {"HOME", to_translation("First")},
                 {"END", to_translation("Last")},
                 {"QUIT", to_translation("Back")},
                 {"HELP_KEYBINDINGS", to_translation("Keys")}},
                width);
        };
        const auto group_hints = install_hints(true);
        const auto entry_hints = install_hints(false);
        hints = node && node->group ? group_hints : entry_hints;
        footer_rows = std::max(group_hints.size(), entry_hints.size());
    } else {
        hints = format_action_hints(
            main_context,
            {{"CONFIRM",
              work == part_work::repair ? to_translation("Repair") : to_translation("Remove")},
             {"UP", to_translation("Previous")},
             {"DOWN", to_translation("Next")},
             {"DESC_LIST_UP", to_translation("Details up")},
             {"DESC_LIST_DOWN", to_translation("Details down")},
             {"QUIT", to_translation("Cancel")},
             {"HELP_KEYBINDINGS", to_translation("Keys")}},
            width);
        footer_rows = hints.size();
    }
    menu_style::menu_layout_spec spec{
        .width = TERMX,
        .height = TERMY,
        .primary_tabs = true,
        .summary_rows = 1,
        .pane_headings = true,
        .lower_rows = 2,
        .footer_rows = footer_rows,
        .min_content_rows = 7};
    if (active == installed) {
        spec.panes = {{3, 20, true}, {3, 12, false}, {4, 26, true}};
    } else if (active == statistics) {
        spec.panes =
            TERMX >= 92 ? std::vector<menu_style::menu_pane_spec>{{1, 36, false}, {1, 36, true}}
                        : std::vector<menu_style::menu_pane_spec>{{1, 36, true}};
        spec.pane_dividers = false;
        spec.pane_headings = false;
    } else if (active == systems) {
        spec.panes = {{4, 20, true}, {3, 12, false}, {4, 24, true}};
    } else {
        spec.panes = {{4, 15, false}, {6, 39, active == roadside}};
    }
    const auto layout = menu_style::calculate_menu_layout(spec);
    if (!layout) {
        menu_style::draw_unavailable(w_border);
        return;
    }
    const auto& panes = layout->panes;
    const auto grid = [](const menu_style::menu_region& region) {
        return text_grid(menu_style::origin(region), point(region.width, region.height));
    };
    w_border.clear();
    menu_style::draw_menu(w_border, *layout, _("Vehicle editor"));
    menu_style::draw_menu_tabs(w_border, *layout, tabs);
    const point summary = menu_style::origin(layout->summary);
    if (overview_action && title) {
        trim_and_print(w_border, summary, width, menu_style::hotkey(), *title);
    } else if (!install_info && work == part_work::browse && msg && !msg->empty()) {
        trim_and_print(w_border, summary, width, c_light_red, *msg);
    } else {
        trim_and_print(
            w_border, summary, width,
            veh->is_owned_by(get_avatar(), true) ? c_light_green : c_light_red, _("%s (%s)"),
            veh->name, veh->get_owner_name());
    }
    const auto lower = menu_style::origin(layout->lower);
    const int half = width / 2;
    trim_and_print(w_border, lower, half - 1, menu_style::description(), _("Condition: %s"),
                   colorize(total_durability_text, total_durability_color));
    trim_and_print(w_border, lower + point(0, 1), half - 1, menu_style::description(),
                   _("Cargo: %s"), cargo_summary(*veh));
    const auto gauge = [&](int row, const itype_id& id, const std::string& name) {
        const auto pos = lower + point(half, row);
        const int cap = veh->fuel_capacity(id);
        if (cap <= 0) {
            trim_and_print(
                w_border, pos, half, menu_style::description(), _("%s unavailable"), name);
            return;
        }
        const int left = veh->fuel_left(id);
        draw_vehicle_gauge(w_border, pos, id->color, left, cap);
        trim_and_print(w_border, pos + point(6, 0), half - 6, menu_style::description(),
                       _("%3d%%  %s"), static_cast<int>(100.0 * left / cap), name);
    };
    if (fuels.empty()) {
        trim_and_print(
            w_border, lower + point(half, 0), half, menu_style::description(),
            empty_tanks ? string_format(_("Empty tanks: %d"), empty_tanks) : _("No fuel tanks"));
    } else {
        const auto& id = fuels[fuel_index];
        std::string label = item::nname(id);
        if (fuels.size() > 1) {
            label = string_format(_("%d/%d %s"), fuel_index + 1, fuels.size(), label);
        }
        if (empty_tanks) { label += string_format(_("  (%d empty)"), empty_tanks); }
        gauge(0, id, label);
    }
    gauge(1, fuel_type_battery, _("Battery"));
    const auto footer = menu_style::origin(layout->footer);
    for (size_t i = 0; i < actions.size(); ++i) {
        trim_and_print(w_border, footer + point(0, i), width, menu_style::description(), actions[i]);
    }
    draw_action_hints(w_border, footer + point(0, actions.size()), hints, hints.size());

    if (active == statistics) {
        display_report(*layout);
        w_border.present();
        return;
    }
    const auto& preview = panes[active == roadside ? 0 : 1];
    const auto& context = install_info ? install_info->context : main_context;
    menu_style::draw_heading(
        w_border, preview,
        string_format(_("[%s] %s"), context.get_desc("VEHICLE_PREVIEW", 1),
                      preview_at(vehicle_cursor).title()));
    auto center = vehicle_cursor;
    if (active == roadside) {
        const auto& pane = panes[1];
        menu_style::draw_heading(w_border, pane, _("Roadside inspection"));
        const point origin = menu_style::origin(pane.content);
        const int cols = pane.content.width;
        trim_and_print(w_border, origin, cols, menu_style::text(), assessment);
        trim_and_print(w_border, origin + point(0, 1), cols, menu_style::description(), equipment);
        if (!issues.empty()) {
            trim_and_print(w_border, origin + point(0, 2), cols, menu_style::text(),
                           _("Issues and damage (%d)"), issues.size());
        }
        const int rows = pane.content.height - 3;
        const int count = issues.size();
        const int offset = std::max(0, issue_index - rows + 1);
        if (issues.empty()) {
            trim_and_print(w_border, origin + point(0, 3), cols, menu_style::description(),
                           _("No visible damage"));
        } else if (issues[issue_index].part >= 0) {
            center = veh->part(issues[issue_index].part).mount;
        }
        for (int i = offset; i < std::min(count, offset + rows); ++i) {
            const auto& entry = issues[i];
            trim_and_print(w_border, origin + point(0, 3 + i - offset), cols,
                           i == issue_index ? menu_style::selected() : entry.color, entry.label);
        }
        text_viewport::draw_overflow(
            w_border, {pane.scrollbar.x, pane.scrollbar.y + 3, 1, rows}, count, offset);
        w_border.present();
    } else if (active == installed) {
        display_parts(panes[0], panes[2]);
        w_border.present();
    } else {
        display_systems(panes[0], panes[2]);
        if (!overview_opts.empty()) {
            center = veh->cpart(overview_opts[overview_action ? overview_pos : system_index].index)
                         .mount;
        }
        w_border.present();
    }
    display_veh(grid(preview.interior), center);
}

void veh_interact::display_report(const menu_style::menu_layout& layout) {
    std::vector<sectioned_summary::section> report;
    display_stats(&report);
    const auto columns = sectioned_summary::fold_sections(report, layout);
    const int count = std::max(columns[0].size(), columns[1].size());
    const int fuel_count = veh->get_printable_fuel_types().size();
    // The footer already shows static gauges. Keep the full readout for rates and time estimates.
    const bool show_rates =
        !veh->fuel_used_last_turn.empty() || veh->net_battery_charge_rate_w() != 0;
    const int gauge_rows = show_rates ? std::min(6, fuel_count) : 0;
    auto track = layout.body_scrollbar;
    track.height -= gauge_rows;
    text_viewport::scroll(report_offset, 0, count, track.height);
    for (size_t i = 0; i < layout.panes.size(); ++i) {
        const auto& bounds = layout.panes[i].content;
        const int offset =
            std::min(report_offset, text_viewport::max_offset(columns[i].size(), track.height));
        text_viewport::
            draw(w_border, menu_style::origin(bounds), bounds.width, track.height, columns[i],
                 offset, menu_style::description(), report_color_error::yes, 0, false);
    }
    text_viewport::draw_overflow(w_border, track, count, report_offset);
    if (gauge_rows) {
        veh->print_fuel_indicators(
            w_border, point(layout.panes.front().content.x, track.y + track.height),
            std::min(fuel_index, std::max(0, fuel_count - 5)), true, true, true);
    }
}

/**
 * Populate the shared report or draw the same values in the classic fixed slots.
 */
void veh_interact::display_stats(std::vector<sectioned_summary::section>* report) const {
    if (!report) { w_stats.clear(); }

    // see exec()
    const int extraw = ((TERMX - FULL_SCREEN_WIDTH) / 4) * 2;
    // 3 * stats_h
    const int slots = 24;
    int x[slots], y[slots], w[slots];

    const int second_column = 33 + (extraw / 4);
    const int third_column = 65 + (extraw / 2);
    for (int i = 0; i < slots; i++) {
        if (i < stats_h) {
            // First column
            x[i] = 1;
            y[i] = i;
            w[i] = second_column - 2;
        } else if (i < (2 * stats_h)) {
            // Second column
            x[i] = second_column;
            y[i] = i - stats_h;
            w[i] = third_column - second_column - 1;
        } else {
            // Third column
            x[i] = third_column;
            y[i] = i - 2 * stats_h;
            w[i] = w_stats.width() - third_column - 1;
        }
    }

    bool is_boat = !veh->floating.empty();
    const bool is_aircraft =
        report ? veh->has_lift() : veh->is_aircraft() && veh->is_flying_in_air();
    const bool is_ground = !veh->wheelcache.empty() || (!is_boat && !(report && is_aircraft));
    const auto section = [&](const std::string& name, bool right = false) {
        if (report) { report->push_back({name, {}, right}); }
    };

    const auto vel_to_int = [](const double vel) {
        return static_cast<int>(convert_velocity(vel, VU_VEHICLE));
    };

    int i = 0;

    // these lambdas simplifies printing stat for vehicle line-by-line
    const auto print_stat_color = [&](auto color, auto... args) {
        if (report) {
            report->back().body += colorize(string_format(args...), color) + "\n";
        } else if (i < slots) {
            fold_and_print(w_stats, point(x[i], y[i]), w[i], color, args...);
        }
        i++;
    };
    const auto print_stat = [&](auto... args) { print_stat_color(c_light_gray, args...); };
    // print empty line if condition not matches
    const auto print_stat_if = [&](bool condition, auto... args) {
        if (condition) {
            print_stat(args...);
        } else {
            i++;
        }
    };

    if (is_aircraft) {
        section(_("Air performance"));
        print_stat(
            _("Air Safe/Top Speed: <color_light_green>%3d</color>/<color_light_red>%3d</color> %s"),
            vel_to_int(veh->safe_aircraft_velocity(false, !veh->engine_on)),
            vel_to_int(veh->max_air_velocity(false, !veh->engine_on)), velocity_units(VU_VEHICLE));
        print_stat(_("Air Acceleration: <color_light_blue>%3d</color> %s/s"),
                   vel_to_int(veh->aircraft_acceleration(false, -1, !veh->engine_on)),
                   velocity_units(VU_VEHICLE));
    }
    if (report || !is_aircraft) {
        if (is_ground) {
            section(_("Ground performance"));
            print_stat(
                _("Safe/Top Speed: <color_light_green>%3d</color>/<color_light_red>%3d</color> %s"),
                vel_to_int(veh->safe_ground_velocity(false, !veh->engine_on)),
                vel_to_int(veh->max_ground_velocity(false, !veh->engine_on)),
                velocity_units(VU_VEHICLE));
            // TODO: extract accelerations units to its own function
            print_stat(
                //~ /t means per turn
                _("Acceleration: <color_light_blue>%3d</color> %s/s"),
                vel_to_int(veh->ground_acceleration(false, -1, !veh->engine_on)),
                velocity_units(VU_VEHICLE));
        } else {
            i += 2;
        }
        if (is_boat) {
            section(_("Water performance"));
            print_stat(
                _("Water Safe/Top Speed: <color_light_green>%3d</color>/<color_light_red>%3d</color> %s"),
                vel_to_int(veh->safe_water_velocity(false, !veh->engine_on)),
                vel_to_int(veh->max_water_velocity(false, !veh->engine_on)),
                velocity_units(VU_VEHICLE));
            // TODO: extract accelerations units to its own function
            print_stat(
                //~ /t means per turn
                _("Water Acceleration: <color_light_blue>%3d</color> %s/s"),
                vel_to_int(veh->water_acceleration(false, -1, !veh->engine_on)),
                velocity_units(VU_VEHICLE));
        } else {
            i += 2;
        }
    }
    section(_("Mass and capacity"), true);
    print_stat(_("Mass: <color_light_blue>%5.0f</color> %s"), convert_weight(veh->total_mass()),
               weight_units());
    if (veh->has_lift()) {
        // convert newton to kg.
        units::mass active_lift_as_mass = units::from_newton(
            veh->total_lift(true, false, !veh->engine_on, false));
        units::mass passive_lift_as_mass = units::from_newton(
            veh->total_lift(true, false, !veh->engine_on, false, true));
        print_stat(
            _("Maximum Lift (act/idle): (<color_light_blue>%5.0f</color>, <color_light_blue>%5.0f</color>) %s"),
            convert_weight(active_lift_as_mass), convert_weight(passive_lift_as_mass),
            weight_units());
        if (veh->has_part("WING")) {
            print_stat(_("Liftoff Speed: <color_light_blue>%3d</color> %s"),
                       veh->get_takeoff_speed(), velocity_units(VU_VEHICLE));
        }
    }
    if (is_boat) {
        // convert newton to kg.
        units::mass buoyancy_as_mass = units::from_newton(
            veh->max_buoyancy() + veh->total_balloon_lift());
        print_stat(_("Maximum Buoyancy: <color_light_blue>%5.0f</color> %s"),
                   convert_weight(buoyancy_as_mass), weight_units());
    }
    print_stat(_("Cargo Volume: %s"), cargo_summary(*veh));
    section(_("Condition and repairs"), true);
    print_stat(_("Status: %s"), colorize(total_durability_text, total_durability_color));
    if (!report || is_ground || is_boat) { print_stat(wheel_state_description(*veh)); }

    // This lambda handles printing parts in the "Most damaged" and "Needs repair" cases
    // for the veh_interact ui
    const auto print_part = [&](const std::string& str, int slot, vehicle_part* pt) {
        if (report) {
            report->back().body += str + " " + pt->name() + "\n";
            return 1;
        }
        if (slot >= slots) { return 0; }
        mvwprintz(w_stats, point(x[slot], y[slot]), c_light_gray, str);
        int iw = utf8_width(str) + 1;
        return fold_and_print(
            w_stats, point(x[slot] + iw, y[slot]), w[slot], c_light_gray, pt->name());
    };

    vehicle_part* mostDamagedPart =
        report ? (damaged_index >= 0 ? &veh->part(damaged_index) : nullptr)
               : get_most_damaged_part();
    vehicle_part* most_repairable =
        report ? (repair_index >= 0 ? &veh->part(repair_index) : nullptr)
               : get_most_repariable_part();

    // Write the most damaged part
    if (mostDamagedPart && mostDamagedPart->damage_percent()) {
        const std::string damaged_header =
            mostDamagedPart == most_repairable
                ? _("Most damaged:")
                : _("Most damaged (can't repair):");
        i += print_part(damaged_header, i, mostDamagedPart);
    } else {
        i += 1;
    }

    // Write the part that needs repair the most.
    if (most_repairable && most_repairable != mostDamagedPart) {
        const std::string needsRepair = _("Needs repair:");
        i += print_part(needsRepair, i, most_repairable);
    } else {
        i += 1;
    }

    section(_("Drag and handling"));
    print_stat(_("Air drag:       <color_light_blue>%5.2f</color>"), veh->coeff_air_drag());

    print_stat_if(
        is_boat, _("Water drag:     <color_light_blue>%5.2f</color>"), veh->coeff_water_drag());

    print_stat_if(
        is_ground, _("Rolling drag:   <color_light_blue>%5.2f</color>"), veh->coeff_rolling_drag());

    print_stat(_("Static drag:    <color_light_blue>%5d</color>"), veh->static_drag(false));

    if (!report || is_ground) {
        print_stat(
            _("Offroad:        <color_light_blue>%4d</color>%%"),
            static_cast<int>(veh->k_traction(veh->wheel_area() * veh->average_or_rating()) * 100));
    }

    if (is_boat) {

        const double water_clearance = veh->water_hull_height() - veh->water_draft();
        std::string draft_string =
            water_clearance > 0
                ? _("Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_blue>%4.2f</color>m")
                : _("Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_red>%4.2f</color>m");

        print_stat(draft_string.c_str(), veh->water_draft(), water_clearance);
    }

    if (report) {
        if (display_object_ids) { report->back().body += string_format("[%s]\n", veh->type); }
        section(_("Stored fuel and charge"), true);
        if (empty_tanks) { print_stat(_("Empty tanks: %d"), empty_tanks); }
        for (const auto& id : veh->get_printable_fuel_types()) {
            print_stat(_("%s: %d / %d charges"), item::nname(id), veh->fuel_left(id),
                       veh->fuel_capacity(id));
        }
        return;
    }
    i = std::clamp(i, 2 * stats_h, slots - 1);

    int fuel_gauge_start_y = y[i];
    if (display_object_ids) {
        // Print vehicle type id over above gauges
        mvwprintz(w_stats, point(x[i], fuel_gauge_start_y), c_light_blue,
                  string_format("[%s]", veh->type));
        fuel_gauge_start_y++;
    }

    // Print fuel percentage & type name only if it fits in the window, 10 is width of "E...F 100%"
    veh->print_fuel_indicators(
        w_stats, point(x[i], fuel_gauge_start_y), fuel_index, true, (x[i] + 10 < w_stats.width()),
        (x[i] + 10 < w_stats.width()));

    if (install_info) {
        const int details_w = w_details.width();
        // clear rightmost blocks of w_stats to avoid overlap
        int stats_col_2 = 33;
        int stats_col_3 = 65 + ((TERMX - FULL_SCREEN_WIDTH) / 4);
        int clear_x = w_stats.width() - details_w + 1 >= stats_col_3 ? stats_col_3 : stats_col_2;
        for (int i = 0; i < w_stats.height(); i++) {
            w_stats.horizontal_line(point(clear_x, i), ' ', w_stats.width() - clear_x);
        }
    }

    w_stats.present();
}

void veh_interact::display_name() {
    w_name.clear();
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwprintz(w_name, point(1, 0), c_light_gray, _("Name: "));

    mvwprintz(w_name, point(1 + utf8_width(_("Name: ")), 0),
              !veh->is_owned_by(get_avatar(), true) ? c_light_red : c_light_green,
              string_format(_("%s (%s)"), veh->name, veh->get_owner_name()));
    if (!title) {
        right_print(w_name, 0, 1, menu_style::description(),
                    string_format(_("[%s] Overview"), main_context.get_desc("NEXT_TAB", 1)));
    }
    w_name.present();
}

static auto veh_act_desc(
    const input_context& ctxt, const std::string& id, const std::string& desc,
    const task_reason reason) -> std::string {
    static const translation inline_fmt_enabled = to_translation(
        "keybinding", "<color_light_gray>%1$s<color_light_green>%2$s</color>%3$s</color>");
    static const translation inline_fmt_disabled =
        to_translation("keybinding", "<color_dark_gray>%1$s<color_green>%2$s</color>%3$s</color>");
    static const translation separate_fmt_enabled = to_translation(
        "keybinding", "<color_light_gray><color_light_green>%1$s</color>-%2$s</color>");
    static const translation separate_fmt_disabled =
        to_translation("keybinding", "<color_dark_gray><color_green>%1$s</color>-%2$s</color>");
    if (reason == task_reason::CAN_DO) {
        return ctxt.get_desc(
            id, desc, input_context::allow_all_keys, inline_fmt_enabled, separate_fmt_enabled);
    } else {
        return ctxt.get_desc(
            id, desc, input_context::allow_all_keys, inline_fmt_disabled, separate_fmt_disabled);
    }
}

/**
 * Prints the list of usable commands, and highlights the hotkeys used to activate them.
 */
void veh_interact::display_mode() {
    w_mode.clear();

    if (title.has_value()) {
        nc_color title_col = c_light_gray;
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        if (install_info) {
            std::string heading = title.value();
            if (!install_filter.empty()) {
                heading += " " + string_format(_("Filter: %s"), install_filter);
            }
            const std::string hint = main_context.get_desc("FILTER", 1) + " " + _("Search");
            trim_and_print(w_mode, point(1, 0), std::max(1, w_mode.width() - utf8_width(hint) - 3),
                           title_col, heading);
            right_print(w_mode, 0, 1, c_light_gray, hint);
        } else {
            print_colored_text(w_mode, point(1, 0), title_col, title_col, title.value());
        }
    } else {
        const auto actions = editor_actions();
        int used = 0;
        for (const auto& action : actions) { used += utf8_width(action, true); }
        const int count = actions.size();
        const int space = std::max(w_mode.width() - used, count + 1);
        int x = 0;
        for (int i = 0; i < count; ++i) {
            nc_color color = c_white;
            print_colored_text(
                w_mode, point(x + space * (i + 1) / (count + 1), 0), color, c_white, actions[i]);
            x += utf8_width(actions[i], true);
        }
    }
    w_mode.present();
}

auto veh_interact::editor_actions() -> std::vector<std::string> {
    return {
        veh_act_desc(main_context, "INSTALL", pgettext("veh_interact", "install"), cant_do('i')),
        veh_act_desc(main_context, "REPAIR", pgettext("veh_interact", "repair"), cant_do('r')),
        veh_act_desc(main_context, "MEND", pgettext("veh_interact", "mend"), cant_do('m')),
        veh_act_desc(main_context, "REFILL", pgettext("veh_interact", "refill"), cant_do('f')),
        veh_act_desc(main_context, "REMOVE", pgettext("veh_interact", "remove"), cant_do('o')),
        veh_act_desc(main_context, "SIPHON", pgettext("veh_interact", "siphon"), cant_do('s')),
        veh_act_desc(main_context, "UNLOAD", pgettext("veh_interact", "unload"), cant_do('d')),
        veh_act_desc(main_context, "ASSIGN_CREW", pgettext("veh_interact", "crew"), cant_do('w')),
        veh_act_desc(main_context, "RENAME", pgettext("veh_interact", "rename"),
                     task_reason::CAN_DO),
        veh_act_desc(main_context, "RELABEL", pgettext("veh_interact", "label"), cant_do('a')),
        veh_act_desc(main_context, "CHANGE_SHAPE", pgettext("veh_interact", "shape"), cant_do('p')),
        veh_act_desc(main_context, "QUIT", pgettext("veh_interact", "back"), task_reason::CAN_DO),
    };
}

// Like Crafting, the vehicle editor needs a specialized center pane. The hosted
// detail_list reserves the right panel, so use the shared tree and viewport in supplied panes.
void veh_interact::display_list(const text_grid& window, const menu_style::menu_pane& pane) {
    auto& state = *install_info;
    const auto& tree = state.tree;
    state.rows = pane.content.height;
    tree.scroll_to_focus(state.offset, state.rows);
    const auto origin = menu_style::origin(pane.content);
    const int width = pane.content.width;
    if (!tree.focused()) {
        trim_and_print(window, origin, width, menu_style::description(), _("No parts match."));
        return;
    }
    for (int row = state.offset; row < std::min(tree.rows(), state.offset + state.rows); ++row) {
        const auto& node = tree.at(row);
        const bool selected = row == tree.selected();
        const point pos = origin + point(0, row - state.offset);
        if (node.group) {
            trim_and_print(
                window, pos, width, selected ? menu_style::selected() : menu_style::hotkey(),
                node.heading(width));
        } else {
            const auto& part = *can_mount[node.entry];
            const int indent = node.depth * 2;
            const auto color =
                can_potentially_install(part) ? menu_style::text() : menu_style::disabled();
            trim_and_print(window, pos + point(indent, 0), width - indent,
                           selected ? menu_style::selected() : color, part.name());
        }
    }
    text_viewport::draw_overflow(window, pane.scrollbar, tree.rows(), state.offset);
}

auto vehicle_work::installation(const vpart_info& info, const item* base) -> changes {
    changes result;
    if (info.has_flag(VPFLAG_CARGO)) { result.cargo = info.size; }
    const auto& mag = info.item->magazine;
    if (mag && mag->type.contains(ammotype("battery"))) {
        result.capacity = base ? base->ammo_capacity() : mag->capacity;
        if (base) { result.charge = base->ammo_remaining(); }
    }
    if (base) {
        result.mass = base_mass(info, *base);
        result.condition = info.durability;
        if (base->max_damage() > 0) {
            *result.condition -= info.durability * base->damage() / base->max_damage();
        }
    }
    return result;
}

auto vehicle_work::removal(const vehicle& veh, int index) -> changes {
    changes result;
    result.mass = 0_gram;
    result.charge = 0;
    result.removed.push_back(index);
    for (size_t i = 0; i < result.removed.size(); ++i) {
        const int p = result.removed[i];
        const auto& pt = veh.cpart(p);
        const auto& info = pt.info();
        for (const auto type : {attachment::curtain, attachment::belt, attachment::battery}) {
            const int dep = dependent_part(veh, p, type);
            if (dep >= 0 && !std::ranges::contains(result.removed, dep)) {
                result.removed.push_back(dep);
            }
        }
        *result.mass -= part_mass(veh, p);
        if (info.has_flag(VPFLAG_CARGO)) { result.cargo -= veh.max_volume(p); }
        if (pt.is_battery()) {
            result.capacity -= pt.ammo_capacity();
            *result.charge -= pt.ammo_remaining();
        }
    }
    return result;
}

// Consumption is deferred. Only use a component when all candidates agree.
static auto matching_base(const vpart_info& info) -> const item* {
    const auto& bins = get_avatar().crafting_inventory().get_binned_items();
    const auto it = bins.find(info.item);
    if (it == bins.end()) { return nullptr; }
    const item* match = nullptr;
    for (const item* candidate : it->second) {
        if (!is_crafting_component(*candidate)) { continue; }
        if (match
            && (candidate->weight() != match->weight() || candidate->damage() != match->damage()
                || candidate->ammo_remaining() != match->ammo_remaining()
                || candidate->ammo_capacity() != match->ammo_capacity())) {
            return nullptr;
        }
        match = candidate;
    }
    return match;
}

static auto modification_preview(
    const vehicle& veh, const vpart_info& info, int index, bool repair, tripoint_mnt_veh mount)
    -> std::string {
    const auto* old = index >= 0 ? &veh.cpart(index) : nullptr;
    std::string body;
    const auto change =
        [&](const std::string& name, const std::string& from, const std::string& to,
            const std::string& units = {}) {
            if (from != to) {
                body +=
                    string_format(_("%s: %s → %s%s"), name, from, colorize(to, c_light_blue),
                                  units.empty() ? "" : " " + units)
                    + "\n";
            }
        };
    if (repair && !old->is_broken()) {
        change(_("Condition"), std::to_string(old->hp()), std::to_string(info.durability));
        return body;
    }

    vehicle_work::changes delta;
    std::string effects;
    if (old && !repair) {
        delta = vehicle_work::removal(veh, index);
        for (int p : delta.removed) {
            const auto& pt = veh.cpart(p);
            if (p != index) { effects += string_format(_("Also removes: %s"), pt.name()) + "\n"; }
            for (const auto* it : pt.get_items()) {
                effects += string_format(_("Unloads: %s"), it->display_name()) + "\n";
            }
            if (pt.is_tank() && !pt.get_base().contents.empty()) {
                const auto& contents = pt.get_base().contents.front();
                effects +=
                    string_format(_("Contents: %s  %s %s"), contents.tname(),
                                  format_volume(contents.volume()), volume_units_abbr())
                    + "\n";
            }
            if (pt.has_flag(vehicle_part::passenger_flag)) {
                effects += _("Passenger will disembark.\n");
            }
        }
        if (veh.part_count() == 1) { effects += _("Dismantles the vehicle.\n"); }
        if (veh.is_towed() || veh.is_towing()) { effects += _("Disconnects the tow cable.\n"); }
        if (info.has_flag("POWER_TRANSFER")) { effects += _("Disconnects the remote cable.\n"); }
        const auto cargo =
            get_map().veh_at(get_avatar().bub_pos()).part_with_feature("CARGO", false);
        if (cargo && &cargo->vehicle() == &veh
            && !std::ranges::contains(delta.removed, cargo->part_index())) {
            delta.mass.reset();
            effects += _("Salvage may return to vehicle cargo.\n");
        }
    } else {
        const auto debug = !repair && get_avatar().has_trait(trait_DEBUG_HS);
        auto spawned = debug ? spawn_debug_install_base(info) : detached_ptr<item>{};
        const item* base = debug ? &*spawned : matching_base(info);
        delta = vehicle_work::installation(info, base);
        if (repair) {
            effects += _("Replaces the broken part. Fragments may be recovered.\n");
            const auto removed = vehicle_work::removal(veh, index);
            if (delta.mass) { *delta.mass += *removed.mass; }
            delta.capacity += removed.capacity;
            delta.cargo += removed.cargo;
            if (delta.charge) { *delta.charge += *removed.charge; }
        }
        if (!base) {
            effects += _("Mass and condition depend on the component used.\n");
        } else if (!debug) {
            // The component may already contribute to the vehicle's weight.
            for (const auto& ref : veh.get_any_parts("CARGO")) {
                if (std::ranges::any_of(ref.part().get_items(), [&](const item* it) {
                        return it->typeId() == info.item;
                    })) {
                    delta.mass.reset();
                    effects += _("Mass depends on where the component comes from.\n");
                    break;
                }
            }
        }
        if (!repair && info.has_flag(VPFLAG_BOARDABLE)) {
            const auto* standing = ::critter_at<player>(veh.mount_to_bubble(mount));
            if (standing && !standing->in_vehicle) {
                delta.mass.reset();
                effects += _("An occupant will board this part.\n");
            }
        }
        if (delta.condition) {
            change(_("Condition"), old ? std::to_string(old->hp()) : _("None"),
                   std::to_string(*delta.condition));
        }
    }
    if (delta.mass && *delta.mass != 0_gram) {
        const auto mass = veh.total_mass();
        change(_("Mass"), string_format("%.2f", convert_weight(mass)),
               string_format("%.2f", convert_weight(mass + *delta.mass)), weight_units());
    }
    if (delta.cargo != 0_ml) {
        const auto cargo = cargo_capacity(veh);
        change(_("Cargo capacity"), format_volume(cargo), format_volume(cargo + delta.cargo),
               volume_units_abbr());
    }
    const auto battery = [&](const std::string& label, int current, int amount) {
        change(label, std::to_string(current), std::to_string(current + amount), _("kJ"));
    };
    if (delta.capacity) {
        battery(_("Battery capacity"), veh.fuel_capacity(fuel_type_battery), delta.capacity);
    }
    if (delta.charge && *delta.charge) {
        battery(_("Stored charge"), veh.fuel_left(fuel_type_battery), *delta.charge);
    }
    return body + effects;
}

void veh_interact::display_parts(
    const menu_style::menu_pane& list, const menu_style::menu_pane& inspector) {
    const point origin = menu_style::origin(list.content);
    const int width = list.content.width;
    std::string body;
    const vpart_info* info = nullptr;
    if (install_info) {
        auto& state = *install_info;
        menu_style::draw_heading(
            w_border, list,
            install_filter.empty()
                ? _("Install part")
                : string_format(_("Search: %s"), install_filter));
        display_list(w_border, list);
        info = sel_vpart_info;
        if (info) {
            menu_style::draw_heading(w_border, inspector, info->name());
            body = colorize(state.ready ? _("Ready to install") : _("Cannot install"),
                            state.ready ? c_light_green : c_light_red)
                 + "\n";
            if (!state.blocker.empty()) { body += colorize(state.blocker, c_light_red) + "\n"; }
            body += modification_preview(*veh, *info, -1, false, vehicle_cursor);
            if (msg) { body += *msg; }
        } else {
            menu_style::draw_heading(w_border, inspector, _("Installation"));
            if (const auto* group = state.tree.focused()) {
                body = string_format(_("%s (%d)"), group->label, group->count) + "\n"
                     + _("Expand the group and select a part to inspect its requirements.");
            } else {
                body = _("Clear the search or try another part name.");
            }
        }
    } else {
        menu_style::
            draw_heading(w_border, list, string_format(_("Installed (%d)"), parts_here.size()));
        if (parts_here.empty()) {
            menu_style::draw_heading(w_border, inspector, _("Placement"));
            trim_and_print(w_border, origin, width, menu_style::description(),
                           mount_obstructed ? _("Obstructed") : _("Empty mount"));
            body = cant_do('i') == INVALID_TARGET
                     ? _("Cannot install any part here.")
                     : _("Open Install to see parts that fit here.");
        } else {
            const int selected = std::max(0, highlight_part);
            const int count = parts_here.size();
            const int rows = list.content.height;
            const int offset = std::clamp(selected - rows + 1, 0, std::max(0, count - rows));
            for (int i = offset; i < std::min(count, offset + rows); ++i) {
                const auto& part = veh->cpart(parts_here[i]);
                const auto color = part.is_broken() ? c_light_red : menu_style::description();
                const auto marks =
                    part.info().has_flag("ARMOR") ? "()"
                    : part.info().location == "structure"
                        ? "[]"
                        : "--";
                trim_and_print(
                    w_border, origin + point(0, i - offset), width,
                    i == selected ? menu_style::selected() : color, "%c%s%c", marks[0],
                    trim_by_length(part.name(), width - 2), marks[1]);
            }
            text_viewport::draw_overflow(w_border, list.scrollbar, count, offset);
            const int index = parts_here[selected];
            const auto& part = veh->cpart(index);
            info = &part.info();
            if (work != part_work::browse) {
                menu_style::draw_heading(
                    w_border, inspector,
                    string_format(
                        work == part_work::repair ? _("Repair %s") : _("Remove %s"), info->name()));
                body =
                    colorize(work_ready ? _("Ready") : _("Requirements not met"),
                             work_ready ? c_light_green : c_light_red)
                    + "\n"
                    + modification_preview(
                        *veh, *info, index, work == part_work::repair, vehicle_cursor)
                    + msg.value_or(std::string{});
            } else {
                const vpart_position where(*veh, index);
                menu_style::draw_heading(w_border, inspector, info->name());
                body = string_format(_("Condition: %d / %d   %s"), part.hp(), info->durability,
                                     where.is_inside() ? _("Interior") : _("Exterior"))
                     + "\n";
                if (const auto label = where.get_label()) {
                    body += string_format(_("Label: %s"), *label) + "\n";
                }
                body +=
                    vehicle_part_description(
                        *veh, index, inspector.content.width + 2, std::numeric_limits<int>::max(),
                        true)
                        .first;
            }
        }
    }
    auto lines = foldstring(body, inspector.content.width);
    if (info) {
        std::vector<std::string> specs;
        display_details(info, &specs);
        lines.push_back(colorize(_("Specifications"), menu_style::text()));
        for (const auto& spec : specs) {
            for (auto& line : foldstring(spec, inspector.content.width)) {
                lines.push_back(std::move(line));
            }
        }
    }
    int& scroll = install_info ? install_info->scroll : description_offset;
    text_viewport::scroll(scroll, 0, lines.size(), inspector.content.height);
    text_viewport::draw(w_border, inspector, lines, scroll, menu_style::description());
}

void veh_interact::display_details(const vpart_info* part, std::vector<std::string>* report) {
    const int details_w = w_details.width();

    if (!report) {
        w_details.clear();

        w_details.border(
            LINE_XOXO, LINE_XOXO, LINE_OXOX, LINE_OXOX, LINE_OXXO, LINE_OOXX, LINE_XXOO, LINE_XOOX);

        if (part == nullptr) {
            w_details.present();
            return;
        }
    }
    // The classic panel has fixed slots. The shared inspector stacks the same fields.
    const auto field =
        [&](point pos, int width, nc_color color, const auto& format, const auto&... args) {
            if (report) {
                const auto value = string_format(format, args...);
                if (!value.empty()) { report->push_back(colorize(value, color)); }
            } else {
                fold_and_print(w_details, pos, width, color, format, args...);
            }
        };
    // displays data in two columns
    int column_width = details_w / 2;
    int col_1 = 2;
    int col_2 = col_1 + column_width;
    int line = 0;
    bool small_mode = !report && column_width < 20;

    // line 0: part name
    if (!report) {
        fold_and_print(w_details, point(col_1, line), details_w, c_light_green, part->name());
    }

    // line 1: (column 1) durability   (column 2) damage mod
    field(point(col_1, line + 1), column_width, c_white, "%s: <color_light_gray>%d</color>",
          small_mode ? _("Dur") : _("Durability"), part->durability);
    field(point(col_2, line + 1), column_width, c_white, "%s: <color_light_gray>%d%%</color>",
          small_mode ? _("Dmg") : _("Damage"), part->dmg_mod);

    // line 2: (column 1) weight   (column 2) folded volume (if applicable)
    field(point(col_1, line + 2), column_width, c_white, "%s: <color_light_gray>%.1f%s</color>",
          small_mode ? _("Wgt") : _("Weight"), convert_weight(part->item->weight), weight_units());
    if (part->folded_volume != 0_ml) {
        field(point(col_2, line + 2), column_width, c_white, "%s: <color_light_gray>%s %s</color>",
              small_mode ? _("FoldVol") : _("Folded Volume"), format_volume(part->folded_volume),
              volume_units_abbr());
    }

    // line 3: (column 1) size, bonus, wheel diameter (if applicable)    (column 2) epower, wheel
    // width (if applicable)
    if (part->size > 0_ml && part->has_flag(VPFLAG_CARGO)) {
        field(point(col_1, line + 3), column_width, c_white, "%s: <color_light_gray>%s %s</color>",
              small_mode ? _("Cap") : _("Capacity"), format_volume(part->size),
              volume_units_abbr());
    }

    if (part->bonus > 0) {
        std::string label;
        if (part->has_flag(VPFLAG_SEATBELT)) {
            label = small_mode ? _("Str") : _("Strength");
        } else if (part->has_flag("HORN")) {
            label = _("Noise");
        } else if (part->has_flag("MUFFLER")) {
            label = small_mode ? _("NoisRed") : _("Noise Reduction");
        } else if (part->has_flag(VPFLAG_EXTENDS_VISION)) {
            label = _("Range");
        } else if (
            part->has_flag(VPFLAG_LIGHT) || part->has_flag(VPFLAG_CONE_LIGHT)
            || part->has_flag(VPFLAG_WIDE_CONE_LIGHT) || part->has_flag(VPFLAG_CIRCLE_LIGHT)
            || part->has_flag(VPFLAG_DOME_LIGHT) || part->has_flag(VPFLAG_AISLE_LIGHT)
            || part->has_flag(VPFLAG_EVENTURN) || part->has_flag(VPFLAG_ODDTURN)
            || part->has_flag(VPFLAG_ATOMIC_LIGHT)) {
            label = _("Light");
        }

        if (!label.empty()) {
            field(point(col_1, line + 3), column_width, c_white, "%s: <color_light_gray>%d</color>",
                  label, part->bonus);
        }
    }

    if (part->has_flag(VPFLAG_WHEEL)) {
        // Note: there is no guarantee that whl is non-empty!
        const cata::value_ptr<islot_wheel>& whl = part->item->wheel;
        field(point(col_1, line + 3), column_width, c_white, "%s: <color_light_gray>%s</color>",
              small_mode ? _("Dia") : _("Wheel Diameter"),
              wheel_dimensions::format_for_display(whl ? whl->diameter : 0).c_str());
        field(point(col_2, line + 3), column_width, c_white, "%s: <color_light_gray>%s</color>",
              small_mode ? _("Wdt") : _("Wheel Width"),
              wheel_dimensions::format_for_display(whl ? whl->width : 0).c_str());
    }

    if (part->epower != 0) {
        field(point(col_2, line + 3), column_width, c_white, "%s: <color_light_gray>%+4d</color>",
              small_mode ? _("Epwr") : _("Electric Power"), part->epower);
    }

    // line 4 [horizontal]: fuel_type (if applicable)
    // line 4 [vertical/hybrid]: (column 1) fuel_type (if applicable)    (column 2) power (if
    // applicable) line 5 [horizontal]: power (if applicable)
    if (!part->fuel_type.is_null()) {
        field(point(col_1, line + 4), column_width, c_white,
              _("Charge: <color_light_gray>%s</color>"), item::nname(part->fuel_type));
    }
    int part_consumption = part->energy_consumption;
    if (part_consumption != 0) {
        field(point(col_2, line + 4), column_width, c_white,
              _("Drain: <color_light_gray>%+8d</color>"), -part_consumption);
    }

    // line 5 [vertical/hybrid] flags
    std::vector<std::string> flags = {{"OPAQUE", "OPENABLE", "BOARDABLE"}};
    std::vector<std::string> flag_labels = {{_("opaque"), _("openable"), _("boardable")}};
    std::string label;
    for (size_t i = 0; i < flags.size(); i++) {
        if (part->has_flag(flags[i])) { label += (label.empty() ? "" : " ") + flag_labels[i]; }
    }
    // 6 [horizontal]: (column 1) flags    (column 2) battery capacity (if applicable)
    field(point(col_1, line + 5), details_w, c_yellow, label);

    if (part->fuel_type == itype_battery && part->item->magazine && !part->has_flag(VPFLAG_ENGINE)
        && !part->has_flag(VPFLAG_ALTERNATOR)) {
        const cata::value_ptr<islot_magazine>& battery = part->item->magazine;
        field(point(col_2, line + 5), column_width, c_white, "%s: <color_light_gray>%8d</color>",
              small_mode ? _("BatCap") : _("Battery Capacity"), battery->capacity);
    } else {
        int part_power = part->power;
        if (part_power == 0) {
            // TODO!: push up
            part_power = item::spawn_temporary(part->item)->engine_displacement();
        }
        if (part_power != 0) {
            field(point(col_2, line + 5), column_width, c_white,
                  _("Power: <color_light_gray>%+8d</color>"), part_power);
        }
    }

    if (!report) { w_details.present(); }
}

void veh_interact::count_durability() {
    auto info = veh->vehicle_damage_summary();
    total_durability_text = info.first;
    total_durability_color = info.second;
}

void act_vehicle_siphon(vehicle* veh) {
    std::vector<itype_id> fuels;
    bool has_liquid = false;
    for (const vpart_reference& vp : veh->get_any_parts(VPFLAG_FLUIDTANK)) {
        if (vp.part().get_base().contents_made_of(LIQUID)) {
            has_liquid = true;
            break;
        }
    }
    if (!has_liquid) {
        add_msg(m_info, _("The vehicle has no liquid fuel left to siphon."));
        return;
    }

    std::string title = _("Select tank to siphon:");
    auto sel = [](const vehicle_part& pt) {
        return pt.is_tank() && pt.get_base().contents_made_of(LIQUID);
    };
    vehicle_part& tank = veh_interact::select_part(*veh, sel, title);
    if (tank) {
        const item& base = tank.get_base();
        const int idx = veh->find_part(base);
        liquid_handler::handle_liquid(veh, idx, 1);
    }
}

void act_vehicle_unload_fuel(vehicle* veh) {
    auto& you = get_avatar();
    std::vector<itype_id> fuels;
    for (auto& e : veh->fuels_left()) {
        if (e.first == fuel_type_battery || e.first->phase != SOLID) {
            // This skips battery and plutonium cells
            continue;
        }
        fuels.push_back(e.first);
    }
    if (fuels.empty()) {
        add_msg(m_info, _("The vehicle has no solid fuel left to remove."));
        return;
    }
    itype_id fuel;
    if (fuels.size() > 1) {
        uilist smenu;
        smenu.text = _("Remove what?");
        for (size_t i = 0; i < fuels.size(); i++) {
            const itype_id& fuel = fuels[i];
            if (fuel == itype_plut_cell && veh->fuel_left(fuel) < PLUTONIUM_CHARGES) { continue; }
            smenu.entries.emplace_back(
                uilist_entry(item::nname(fuel)).with_retval(static_cast<int>(i)));
        }
        smenu.query();
        if (smenu.ret < 0 || static_cast<size_t>(smenu.ret) >= fuels.size()) {
            add_msg(m_info, _("Never mind."));
            return;
        }
        fuel = fuels[smenu.ret];
    } else {
        fuel = fuels.front();
    }

    int qty = veh->fuel_left(fuel);
    if (fuel == itype_plut_cell) {
        if (qty / PLUTONIUM_CHARGES == 0) {
            add_msg(m_info, _("The vehicle has no fully charged plutonium cells."));
            return;
        }
        detached_ptr<item> plutonium = item::spawn(fuel, calendar::turn, qty / PLUTONIUM_CHARGES);
        add_msg(m_info, _("You unload %s from the vehicle."), plutonium->display_name());
        veh->drain(fuel, qty - (qty % PLUTONIUM_CHARGES));
        you.i_add_or_drop(std::move(plutonium));
    } else {
        detached_ptr<item> solid_fuel = item::spawn(fuel, calendar::turn, qty);
        add_msg(m_info, _("You unload %s from the vehicle."), solid_fuel->display_name());
        veh->drain(fuel, qty);
        you.i_add_or_drop(std::move(solid_fuel));
    }
}

/**
 * Called when the activity timer for installing parts, repairing, etc times
 * out and the action is complete.
 */
void veh_interact::complete_vehicle(Character& who) {
    on_out_of_scope discard_failed([&] {
        if (pending_work && pending_work->activity == who.activity.get()
            && !pending_work->completed) {
            pending_work.reset();
        }
    });
    if (who.activity->values.size() < 7 || who.activity->str_values.empty()) {
        debugmsg("Invalid activity ACT_VEHICLE values:%d", who.activity->values.size());
        return;
    }
    const bool legacy = who.activity->values.size() == 8;

    map& here = get_map();
    tripoint_abs_ms abs_part_loc;
    if (legacy) {
        abs_part_loc = tripoint_abs_ms(
            who.activity->values[0], who.activity->values[1], who.activity->values[7]);
    } else {
        abs_part_loc = tripoint_abs_ms(
            who.activity->values[0], who.activity->values[1], who.activity->values[2]);
    }
    optional_vpart_position vp = here.veh_at(abs_part_loc);
    if (!vp) {
        // so the vehicle could have lost some of its parts from other NPCS works during this
        // player/NPCs activity. check the vehicle points that were stored at beginning of activity.
        if (!who.activity->coord_set.empty()) {
            for (const auto pt : who.activity->coord_set) {
                vp = here.veh_at(abs_to_bub(pt));
                if (vp) { break; }
            }
        }
        // check again, to see if it really is a case of vehicle gone missing.
        if (!vp) {
            debugmsg("Activity ACT_VEHICLE: vehicle not found");
            return;
        }
    }
    vehicle* const veh = &vp->vehicle();

    const vpart_id part_id(who.activity->str_values[0]);
    int vehicle_part = who.activity->values[6];
    tripoint_mnt_veh cursor_pos;
    if (legacy) {
        cursor_pos = tripoint_mnt_veh(-who.activity->values[4], -who.activity->values[5], 0);
    } else {
        cursor_pos = tripoint_mnt_veh(
            who.activity->values[3], who.activity->values[4], who.activity->values[5]);
    }

    const vpart_info& vpinfo = part_id.obj();

    // Older activities only have an index. Keep their existing lookup, including
    // the separate NPC removal fallback. Never substitute a similar part for a lost target.
    const auto command = static_cast<char>(who.activity->index);
    const auto& targets = who.activity->targets;
    const size_t part_slot = command == 'f' ? 1 : 0;
    if (!legacy && command != 'i' && targets.size() > part_slot) {
        const auto& selected = targets[part_slot];
        vehicle_part = selected ? veh->find_part(*selected) : -1;
        if (vehicle_part < 0 || veh->part(vehicle_part).removed
            || veh->part_info(vehicle_part).get_id() != part_id) {
            who.add_msg_if_player(m_info, _("The selected %s is no longer there."), vpinfo.name());
            return;
        }
        const auto mount = veh->part(vehicle_part).mount;
        who.activity->values[3] = mount.x();
        who.activity->values[4] = mount.y();
        who.activity->values[5] = mount.z();
    }

    // cmd = Install Repair reFill remOve Siphon Unload reName relAbel
    const auto completed = [&](int result) {
        if (!who.is_npc() && pending_work && pending_work->activity == who.activity.get()
            && pending_work->target == veh) {
            pending_work->completed = true;
            pending_work->result = result;
        }
    };
    switch (command) {
        case 'i': {
            const inventory& inv = who.crafting_inventory();

            const auto reqs = vpinfo.install_requirements();
            const auto using_debug_hammerspace = who.has_trait(trait_DEBUG_HS);
            if (!using_debug_hammerspace
                && !reqs.can_make_with_inventory(inv, is_crafting_component)) {
                add_msg(m_info, _("You don't meet the requirements to install the %s."),
                        vpinfo.name());
                break;
            }
            detached_ptr<item> base;
            if (using_debug_hammerspace) {
                base = spawn_debug_install_base(vpinfo);
            } else {
                // Consume items, extracting the specific base item for the installed part.
                for (const auto& e : reqs.get_components()) {
                    for (auto& obj : who.consume_items(e, 1, is_crafting_component)) {
                        if (obj->typeId() == vpinfo.item) { base = std::move(obj); }
                    }
                }

                for (const auto& e : reqs.get_tools()) { who.consume_tools(e); }
            }
            if (!base) {
                if (!using_debug_hammerspace) {
                    add_msg(m_info, _("Could not find base part in requirements for %s."),
                            vpinfo.name());
                    break;
                } else {
                    base = spawn_debug_install_base(vpinfo);
                }
            }

            who.invalidate_crafting_inventory();

            int partnum =
                !base->is_null() ? veh->install_part(cursor_pos, part_id, std::move(base)) : -1;
            if (partnum < 0) {
                debugmsg("complete_vehicle install part fails dx=%d dy=%d dz=%d id=%s",
                         cursor_pos.x(), cursor_pos.y(), cursor_pos.z(), part_id.c_str());
                break;
            }

            // Need map-relative coordinates to compare to output of look_around.
            // Need to call coord_translate() directly since it's a new part.
            const auto vehp = veh->mount_to_bubble(cursor_pos);

            if (vpinfo.has_flag(VPFLAG_CONE_LIGHT) || vpinfo.has_flag(VPFLAG_WIDE_CONE_LIGHT)
                || vpinfo.has_flag(VPFLAG_HALF_CIRCLE_LIGHT)) {


                // Stash offset and set it to the location of the part so look_around will start
                // there.
                tripoint_rel_ms old_view_offset;

                auto* u = who.as_avatar();
                if (u) {
                    old_view_offset = u->view_offset;
                    u->view_offset = vehp - who.bub_pos();
                }


                tripoint_rel_ms delta;
                do {
                    popup(
                        _("Press space, choose a facing direction for the new %s and confirm with enter."),
                        vpinfo.name());
                    const std::optional<tripoint_bub_ms> chosen = look_around::show(*g);
                    if (!chosen) { continue; }
                    delta = *chosen - vehp;
                    // atan2 only gives reasonable values when delta is not all zero
                } while (delta == tripoint_rel_ms::zero());

                // Restore previous view offsets.
                if (u) { u->view_offset = old_view_offset; }

                units::angle dir = normalize(atan2(delta.raw().xy()) - veh->face.dir());

                veh->part(partnum).direction = dir;
            }

            // TODO: allow boarding for non-players as well.
            player* const pl = ::critter_at<player>(vehp);
            if (vpinfo.has_flag(VPFLAG_BOARDABLE) && pl && !pl->in_vehicle) {
                here.board_vehicle(vehp, pl);
            }

            who.add_msg_if_player(
                m_good, _("You install a %1$s into the %2$s."), veh->part(partnum).name(),
                veh->name);

            for (const auto& sk : vpinfo.install_skills) {
                who.practice(sk.first, veh_utils::calc_xp_gain(vpinfo, sk.first, who));
            }
            here.add_vehicle_to_cache(veh);
            completed(partnum);
            break;
        }

        case 'r': {
            const bool replace = veh->part(vehicle_part).is_broken();
            if (veh_utils::repair_part(*veh, veh->part(vehicle_part), who)) {
                // Replacement appends the new part before cleaning up the old one.
                completed(replace ? veh->part_count() - 1 : vehicle_part);
            }
            break;
        }

        case 'f': {
            if (who.activity->targets.empty() || !who.activity->targets.front()) {
                debugmsg("Activity ACT_VEHICLE: missing refill source");
                break;
            }

            item* src = &*who.activity->targets.front();
            struct vehicle_part& pt = veh->part(vehicle_part);
            if (pt.is_tank() && src->is_container() && !src->contents.empty()) {
                src->contents.front().attempt_detach([&pt](detached_ptr<item>&& it) {
                    return pt.base->fill_with(std::move(it));
                });
                src->on_contents_changed();

                if (pt.ammo_remaining() != pt.ammo_capacity()) {
                    //~ 1$s vehicle name, 2$s tank name
                    who.add_msg_if_player(
                        m_good, _("You refill the %1$s's %2$s."), veh->name, pt.name());
                } else {
                    //~ 1$s vehicle name, 2$s tank name
                    who.add_msg_if_player(
                        m_good, _("You completely refill the %1$s's %2$s."), veh->name, pt.name());
                }

                if (!src->contents.empty()) {
                    who.add_msg_if_player(m_good, _("There's some left over!"));
                }

            } else if (pt.is_fuel_store()) {
                auto qty = !src->contents.empty() ? src->contents.front().charges : src->charges;
                pt.base->reload(who, *src, qty);

                //~ 1$s vehicle name, 2$s reactor name
                who.add_msg_if_player(
                    m_good, _("You refuel the %1$s's %2$s."), veh->name, pt.name());

            } else {
                debugmsg("vehicle part is not reloadable");
                break;
            }

            veh->invalidate_mass();
            completed(vehicle_part);
            break;
        }

        case 'o': {
            const inventory& inv = who.crafting_inventory();
            if (vehicle_part >= veh->part_count()) {
                vehicle_part = veh->get_next_shifted_index(vehicle_part, who);
                if (vehicle_part == -1) {
                    who.add_msg_if_player(
                        m_info, _("The %s has already been removed by someone else."),
                        vpinfo.name());
                    return;
                }
            }
            const auto reqs = vpinfo.removal_requirements();
            if (!reqs.can_make_with_inventory(inv, is_crafting_component)) {
                add_msg(m_info, _("You don't meet the requirements to remove the %s."),
                        vpinfo.name());
                break;
            }
            for (const auto& e : reqs.get_components()) {
                who.consume_items(e, 1, is_crafting_component);
            }
            for (const auto& e : reqs.get_tools()) { who.consume_tools(e); }

            who.invalidate_crafting_inventory();

            // This will be a list of all the items which arise from this removal.
            std::vector<detached_ptr<item>> resulting_items;

            // First we get all the contents of the part
            vehicle_stack contents = veh->get_items(vehicle_part);
            for (detached_ptr<item>& it : contents.clear()) {
                resulting_items.push_back(std::move(it));
            }

            // Power cables must remove parts from the target vehicle, too.
            if (veh->part_flag(vehicle_part, "POWER_TRANSFER")) {
                veh->remove_remote_part(vehicle_part);
            }
            if (veh->is_towing() || veh->is_towed()) {
                std::cout << "vehicle is towing/towed" << '\n';
                vehicle* other_veh =
                    veh->is_towing() ? veh->tow_data.get_towed() : veh->tow_data.get_towed_by();
                if (other_veh) {
                    std::cout << "other veh exists" << '\n';
                    other_veh->remove_part(
                        other_veh->part_with_feature(other_veh->get_tow_part(), "TOW_CABLE", true));
                    other_veh->tow_data.clear_towing();
                }
                veh->tow_data.clear_towing();
            }
            bool broken = veh->part(vehicle_part).is_broken();

            if (broken) {
                who.add_msg_if_player(
                    _("You remove the broken %1$s from the %2$s."), veh->part(vehicle_part).name(),
                    veh->name);
            } else {
                who.add_msg_if_player(
                    _("You remove the %1$s from the %2$s."), veh->part(vehicle_part).name(),
                    veh->name);
            }

            if (!broken) {
                resulting_items.push_back(veh->part(vehicle_part).properties_to_item());
                for (const auto& sk : vpinfo.install_skills) {
                    // removal is half as educational as installation
                    who.practice(sk.first, veh_utils::calc_xp_gain(vpinfo, sk.first, who) / 2);
                }

            } else {
                auto pieces = veh->part(vehicle_part).pieces_for_broken_part();
                resulting_items
                    .insert(resulting_items.end(), std::make_move_iterator(pieces.begin()),
                            std::make_move_iterator(pieces.end()));
            }

            if (veh->part_count() < 2) {
                who.add_msg_if_player(_("You completely dismantle the %s."), veh->name);
                who.activity->set_to_null();
                here.destroy_vehicle(veh);
                here.reset_vehicle_cache();
            } else {
                auto mount = veh->part(vehicle_part).mount;
                const auto part_pos = veh->bub_part_location(vehicle_part);
                const bool shifted = veh->remove_part(vehicle_part);
                // part_removal_cleanup calls refresh, so parts_at_relative is valid
                veh->part_removal_cleanup();
                if (shifted && !legacy && !who.is_npc()) {
                    const auto adjusted = veh->bubble_to_mount(part_pos);
                    who.activity->values[3] = adjusted.x();
                    who.activity->values[4] = adjusted.y();
                    who.activity->values[5] = adjusted.z();
                }
                completed(-1);
                if (veh->parts_at_relative(mount, true).empty()) {
                    get_map().clear_vehicle_point_from_cache(veh, part_pos);
                }
            }
            // This will be part of an NPC "job" where they need to clean up the acitivty items
            // afterwards
            if (who.is_npc()) {
                for (detached_ptr<item>& it : resulting_items) {
                    it->set_var("activity_var", who.name);
                }
            }
            // Finally, put all the results somewhere (we wanted to wait until this
            // point because we don't want to put them back into the vehicle part
            // that just got removed).
            put_into_vehicle_or_drop(who, item_drop_reason::deliberate, resulting_items);
            break;
        }
    }
    who.invalidate_crafting_inventory();
}
