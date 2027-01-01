#include "action.h"
#include "avatar.h"
#include "avatar_action.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_functions.h"
#include "color.h"
#include "construction.h"
#include "construction_group.h"
#include "construction_partial.h"
#include "coordinates.h"
#include "creature.h"
#include "enchantments/enchantment_vision.h"
#include "enums.h"
#include "flag.h"
#include "game_constants.h"
#include "game_ui.h"
#include "input.h"
#include "item.h"
#include "item_stack.h"
#include "live_view.h"
#include "map/field.h"
#include "map/field_type.h"
#include "map/lightmap.h"
#include "map/map.h"
#include "map/mapdata.h"
#include "mapsharing.h"
#include "memory_fast.h"
#include "messages.h"
#include "options.h"
#include "output.h"
#include "overmap/omdata.h"
#include "overmap/overmapbuffer.h"
#include "overmap/overmapbuffer_registry.h"
#include "panels.h"
#include "pathfinding.h"
#include "point.h"
#include "sounds.h"
#include "string_formatter.h"
#include "string_utils.h"
#include "translations.h"
#include "trap.h"
#include "travel/travel_destination.h"
#include "type_id.h"
#include "ui/grid_renderer.h"
#include "ui/look_around_state.h"
#include "ui/nearby_browser.h"
#include "ui/zone_editor.h"
#include "ui/zone_preview.h"
#include "ui_manager.h"
#include "uistate.h"
#include "units_probability.h"
#include "vehicle/vehicle.h"
#include "vehicle/vpart_position.h"
#include "weather/weather.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace {

const efftype_id effect_blind("blind");
const skill_id skill_survival("survival");
const trait_id trait_ILLITERATE("ILLITERATE");
const trap_str_id tr_unfinished_construction("tr_unfinished_construction");

} // namespace

auto get_fire_fuel_description(const tripoint_bub_ms& examp) -> std::string {
    map& here = get_map();
    if (here.has_flag(TFLAG_FIRE_CONTAINER, examp)) {
        field_entry* fire = here.get_field(examp, fd_fire);
        if (fire) {
            std::string ss;
            ss += _("There is a fire here.");
            ss += " ";
            if (fire->get_field_intensity() > 1) {
                ss += _("It's too big and unpredictable to evaluate how long it will last.");
                return ss;
            }
            time_duration fire_age = fire->get_field_age();
            // half-life inclusion
            int mod = 5 - ::get_avatar().get_skill_level(skill_survival);
            mod = std::max(mod, 0);
            if (fire_age >= 0_turns) {
                if (mod >= 4) { // = survival level 0-1
                    ss += _("It's going to go out soon without extra fuel.");
                    return ss;
                } else {
                    fire_age = 30_minutes - fire_age;
                    if (to_string_approx(fire_age - fire_age * mod / 5)
                        == to_string_approx(fire_age + fire_age * mod / 5)) {
                        ss += string_format(
                            _("Without extra fuel it might burn yet for maybe %s, but might also go out sooner."),
                            to_string_approx(fire_age - fire_age * mod / 5));
                    } else {
                        ss += string_format(
                            _("Without extra fuel it might burn yet for between %s to %s, but might also go out sooner."),
                            to_string_approx(fire_age - fire_age * mod / 5),
                            to_string_approx(fire_age + fire_age * mod / 5));
                    }
                    return ss;
                }
            } else {
                fire_age = fire_age * -1 + 30_minutes;
                if (mod >= 4) { // = survival level 0-1
                    if (fire_age <= 1_hours) {
                        ss += _(
                            "It's quite decent and looks like it'll burn for a bit without extra fuel.");
                        return ss;
                    } else if (fire_age <= 3_hours) {
                        ss += _(
                            "It looks solid, and will burn for a few hours without extra fuel.");
                        return ss;
                    } else {
                        ss += _(
                            "It's very well supplied and even without extra fuel might burn for at least a part of a day.");
                        return ss;
                    }
                } else {
                    if (to_string_approx(fire_age - fire_age * mod / 5)
                        == to_string_approx(fire_age + fire_age * mod / 5)) {
                        ss += string_format(
                            _("Without extra fuel it will burn for about %s."),
                            to_string_approx(fire_age - fire_age * mod / 5));
                    } else {
                        ss += string_format(
                            _("Without extra fuel it will burn for between %s to %s."),
                            to_string_approx(fire_age - fire_age * mod / 5),
                            to_string_approx(fire_age + fire_age * mod / 5));
                    }
                    return ss;
                }
            }
        }
    }
    return {};
}

// Shift player by one tile for rendering/look_around(), then restore previous position.
auto game::peek() -> void {
    const std::optional<tripoint_rel_ms> p = choose_direction(_("Peek where?"), true);
    if (!p) { return; }

    const auto current_pos = u.bub_pos();
    const auto peek_pos = current_pos + *p;
    if (p->z() != 0) {
        const auto can_fly = character_funcs::can_fly(u);
        if (!m.valid_move(current_pos, peek_pos, false, can_fly)) { return; }
    }

    if (m.impassable(peek_pos) || m.obstructed_by_vehicle_rotation(current_pos, peek_pos)) {
        return;
    }

    peek(*p);
}

auto game::peek(const tripoint_rel_ms& p) -> void {
    const auto prev = u.abs_pos();
    const auto peek_pos = prev + p;
    auto restore_player_pos = [&]() {
        u.setpos(prev);
        m.invalidate_map_cache(get_levz());
    };
    auto restore_on_return = on_out_of_scope(restore_player_pos);

    u.setpos(peek_pos);
    // Force a full cache rebuild from the peek position so look_around renders
    // correct FOV and lighting.  Without this, lightmap_dirty may already be
    // false (built from the pre-peek player position earlier this turn), causing
    // look_around to display stale lighting and visibility.
    m.invalidate_map_cache(get_levz());
    auto center = u.bub_pos();
    const look_around_result result =
        look_around::show(*this, /*show_window=*/true, center, center, false, false, true);
    restore_player_pos();
    restore_on_return.cancel();
    u.moves -= 200;

    if (result.peek_action && *result.peek_action == PA_BLIND_THROW) {
        avatar_action::plthrow(u, nullptr, abs_to_bub(peek_pos));
    }
}

auto look_around::print_tile_info(
    const tripoint_bub_ms& lp, const text_grid& w_info, int& line, int last_line,
    const visibility_variables& cache) -> void {
    g->look_around_ui->print_tile_info(*g, lp, w_info, line, last_line, cache);
}

auto look_around::show(
    game& session, bool show_window, tripoint_bub_ms& center, const tripoint_bub_ms& start_point,
    bool has_first_point, bool select_zone, bool peeking, bool is_moving_zone,
    const tripoint_bub_ms& end_point, look_around_mode /*mode*/) -> look_around_result {
    return session.look_around_ui
        ->show(session, show_window, center, start_point, has_first_point, select_zone, peeking,
               is_moving_zone, end_point);
}

auto game::look_around_state::print_tile_info(
    game& session, const tripoint_bub_ms& lp, const text_grid& w_info, int& first_line,
    const int last_line, const visibility_variables& cache) -> void {
    // get global area info according to look_around caret position
    // TODO: fix point types
    const oter_id& cur_ter_m =
        get_overmapbuffer(session.current_dimension_id_)
            .ter(tripoint_abs_omt(project_to<coords::omt>(bub_to_abs(lp))));
    // we only need the area name and then pass it to print_all_tile_info() function below
    const std::string area_name = cur_ter_m->get_name();
    print_all_tile_info(session, lp, w_info, area_name, 1, first_line, last_line, cache);
}

auto look_around::show(game& session, look_around_mode mode) -> std::optional<tripoint_bub_ms> {
    auto& u = session.u;
    auto center = u.bub_pos() + u.view_offset;
    look_around_result result =
        show(session, /*show_window=*/true, center, center, false, false, false, false,
             tripoint_bub_ms::zero(), mode);
    return result.position;
}

static auto tile_weather_hint(game& session, const tripoint_bub_ms& pos, const Creature* creature)
    -> std::string {
    auto& m = session.m;
    const auto& you = session.u;
    if (you.is_blind()) { return {}; }
    const auto& furniture = m.furn(pos).obj();
    if (furniture.fluid_grid && furniture.fluid_grid->role == fluid_grid_role::rain_collector) {
        return m.is_outside(pos)
                 ? _("Rain needs room in a connected tank.")
                 : _("The roof keeps rain off the collector.");
    }
    const trap& tr = m.tr_at(pos);
    if (tr.is_funnel() && tr.can_see(pos, you)) {
        if (!m.could_see_items(pos, you)) { return _("Rain needs a container here."); }
        units::volume capacity = 0_ml;
        for (const auto& obj : m.i_at(pos)) {
            if (obj->is_funnel_container(capacity)) { return _("Ready to catch rain."); }
        }
        return _("Place an empty bucket here to catch rain.");
    }
    if (pos.z() < 0 || !m.passable(pos)) { return {}; }
    const auto& current = get_weather();
    const auto& id = current.weather_id;
    if (weather::is_sheltered(m, pos)) {
        if (!weather::is_sheltered(m, you.bub_pos()) && (id->rains || current.windspeed > 0)) {
            return _("Sheltered from rain and wind.");
        }
        return {};
    }
    if (creature && creature != &you && you.sees(*creature) && id->sound_attn > 0) {
        return _("The weather masks quiet sounds on both sides.");
    }
    if (current.windspeed > 0) {
        const auto abs = bub_to_abs(pos);
        const auto& terrain =
            get_overmapbuffer(you.get_dimension()).ter(project_to<coords::omt>(abs));
        const auto wind =
            get_local_windpower(current.windspeed, terrain, abs, current.winddirection);
        if (wind < current.windspeed) {
            return id->rains ? _("Less wind here, but rain still reaches you.")
                             : _("Less wind here.");
        }
        if (wind > current.windspeed) { return _("The wind is stronger up here."); }
    }
    if (id->rains) { return _("Rain washes away scent here."); }
    return {};
}

auto game::look_around_state::print_all_tile_info(
    game& session, const tripoint_bub_ms& lp, const text_grid& w_look, const std::string& area_name,
    int column, int& line, const int last_line, const visibility_variables& cache) -> void {
    auto& u = session.u;
    auto& m = session.m;
    visibility_type visibility = VIS_HIDDEN;
    const bool inbounds = m.inbounds(lp);
    if (inbounds) { visibility = m.get_visibility(m.apparent_light_at(lp, cache), cache); }
    const Creature* creature = session.critter_at(lp, true);
    switch (visibility) {
        case VIS_CLEAR: {
            const optional_vpart_position vp = m.veh_at(lp);
            print_terrain_info(session, lp, w_look, area_name, column, line);
            print_fields_info(session, lp, w_look, column, line);
            print_trap_info(session, lp, w_look, column, line);
            print_creature_info(session, creature, w_look, column, line, last_line);
            print_vehicle_info(
                veh_pointer_or_null(vp), vp ? vp->part_index() : -1, w_look, column, line,
                last_line);
            print_items_info(session, lp, w_look, column, line, last_line);
            print_graffiti_info(session, lp, w_look, column, line, last_line);
        } break;
        case VIS_BOOMER:
        case VIS_BOOMER_DARK:
        case VIS_DARK:
        case VIS_LIT:
        case VIS_HIDDEN:
            print_visibility_info(w_look, column, line, visibility);

            if (creature != nullptr) {
                std::vector<std::string> buf;
                enchantment_vision_id special = u.sees_with_specials(*creature);
                if (special != enchantment_vision_id::NULL_ID()) {
                    if (special->use_normal_mon_tile()) {
                        int vLines = last_line - line;
                        line = creature->print_info(w_look, ++line, vLines, column);
                    } else {
                        buf.emplace_back(special->get_mon_desc(*creature));
                    }
                } else if (u.sees_with_infrared(*creature)) {
                    creature->describe_infrared(buf);
                }
                for (const std::string& s : buf) { w_look.print(point(1, ++line), s); }
            }
            break;
    }
    if (!inbounds) { return; }
    auto this_sound = sounds::sound_at(lp);
    if (!this_sound.empty()) {
        w_look.print(point(1, ++line), _("You heard %s from here."), this_sound);
    } else {
        // Check other z-levels
        auto tmp = lp;
        for (tmp.z() = -OVERMAP_DEPTH; tmp.z() <= OVERMAP_HEIGHT; tmp.z()++) {
            if (tmp.z() == lp.z()) { continue; }

            auto zlev_sound = sounds::sound_at(tmp);
            if (!zlev_sound.empty()) {
                w_look.print(
                    point(1, ++line),
                    tmp.z() > lp.z() ? _("You heard %s from above.") : _("You heard %s from below."),
                    zlev_sound);
            }
        }
    }
    if (visibility == VIS_CLEAR && line < last_line) {
        const auto hint = tile_weather_hint(session, lp, creature);
        if (hint.empty()) { return; }
        const auto rows = foldstring(hint, w_look.width() - column - 1);
        if (line + static_cast<int>(rows.size()) <= last_line) {
            for (const auto& row : rows) {
                mvwprintz(w_look, point(column, ++line), c_light_blue, row);
            }
        }
    }
}

auto game::look_around_state::print_visibility_info(
    const text_grid& w_look, int column, int& line, visibility_type visibility) -> void {
    const char* visibility_message = nullptr;
    switch (visibility) {
        case VIS_CLEAR:
            visibility_message = _("Clearly visible.");
            break;
        case VIS_BOOMER:
            visibility_message = _("A bright pink blur.");
            break;
        case VIS_BOOMER_DARK:
            visibility_message = _("A pink blur.");
            break;
        case VIS_DARK:
            visibility_message = _("Darkness.");
            break;
        case VIS_LIT:
            visibility_message = _("Bright light.");
            break;
        case VIS_HIDDEN:
            visibility_message = _("Unseen.");
            break;
    }

    mvwprintz(w_look, point(column, line), c_light_gray, visibility_message);
    line += 2;
}

// lots of this is from https://github.com/CleverRaven/Cataclysm-DDA/pull/39793
auto game::look_around_state::print_terrain_info(
    game& session, const tripoint_bub_ms& lp, const text_grid& w_look, const std::string& area_name,
    int column, int& line) -> void {
    auto& u = session.u;
    auto& m = session.m;
    const int max_width = w_look.width() - column - 1;

    const auto& terrain = m.ter(lp).obj();
    const auto terrain_color = terrain.color();
    const oter_id& cur_ter_m =
        get_overmapbuffer(session.current_dimension_id_)
            .ter(tripoint_abs_omt(project_to<coords::omt>(bub_to_abs(lp))));
    const auto location_color = cur_ter_m->get_color(uistate.overmap_show_land_use);
    const auto terrain_desc = terrain.description.translated();
    const std::string tile = m.tername(lp);
    const auto concealment = m.coverage(lp);
    const auto cover =
        m.has_furn(lp)
            ? m.furn(lp).obj().bash.ranged->block_unaimed_chance
            : m.ter(lp).obj().bash.ranged->block_unaimed_chance;
    const auto move_cost = m.move_cost(lp);
    const auto move_cost_is_zero = move_cost == 0;
    const auto move_cost_str =
        move_cost_is_zero ? _("Impassable ") : string_format(_("Move cost: %d "), move_cost * 50);
    const auto move_cost_color = move_cost_is_zero ? c_light_red : c_light_gray;
    const int move_cost_len = utf8_width(move_cost_str);
    const std::pair<std::string, nc_color> ll = get_light_level(
        std::max(1.0, LIGHT_AMBIENT_LIT - m.ambient_light_at(lp) + 1.0));
    const int light_len = utf8_width(ll.first);
    const auto location_width = std::max(0, max_width - move_cost_len - 1);
    trim_and_print(w_look, point(column, line), location_width, location_color, area_name);
    const auto move_col = column + std::max(0, max_width - move_cost_len);
    mvwprintz(w_look, point(move_col, line), move_cost_color, move_cost_str);
    line++;
    const auto terrain_width = std::max(0, max_width - light_len - 1);
    trim_and_print(w_look, point(column, line), terrain_width, terrain_color, tile);
    const auto light_col = column + std::max(0, max_width - light_len - 1);
    mvwprintz(w_look, point(light_col, line), ll.second, ll.first);
    if (!terrain_desc.empty()) {
        const int desc_lines =
            fold_and_print(w_look, point(column, ++line), max_width, c_light_gray, terrain_desc)
            - 1;
        line += desc_lines;
    }

    if (m.has_furn(lp)) {
        const auto& furniture = m.furn(lp).obj();
        const auto furniture_color = furniture.color();
        const auto furniture_desc = furniture.description.translated();
        mvwprintz(w_look, point(column, ++line), furniture_color, m.furnname(lp));
        if (!furniture_desc.empty()) {
            const int desc_lines =
                fold_and_print(
                    w_look, point(column, ++line), max_width, c_light_gray, furniture_desc)
                - 1;
            line += desc_lines;
        }
        if (furniture.fluid_grid && furniture.fluid_grid->role == fluid_grid_role::tank
            && furniture.fluid_grid->allow_output) {
            auto dispensable_liquids = std::vector<std::string>{};
            if (furniture.fluid_grid->universal_liquids) {
                const auto* vars = m.furn_vars(lp);
                const auto assigned_liquid =
                    vars == nullptr ? std::string{} : vars->get("fluid_grid_assigned_liquid", "");
                if (!assigned_liquid.empty()) {
                    dispensable_liquids.emplace_back(item::nname(itype_id(assigned_liquid)));
                }
            } else {
                dispensable_liquids =
                    furniture.fluid_grid->allowed_liquids
                    | std::views::transform([](const itype_id& liquid) {
                          return item::nname(liquid);
                      })
                    | std::ranges::to<std::vector>();
            }
            const auto dispense_desc =
                dispensable_liquids.empty()
                    ? _("Can dispense any allowed liquid; the type is assigned when filled.")
                    : string_format(_("Can dispense: %s."), join(dispensable_liquids, ", "));
            fold_and_print(w_look, point(column, ++line), max_width, c_light_gray, dispense_desc);
        }
    }

    if (concealment > 0) {
        fold_and_print(w_look, point(column, ++line), max_width, c_dark_gray,
                       _("Concealment: %d%%"), concealment);
    }
    if (cover > 0_pct) {
        fold_and_print(
            w_look, point(column, ++line), max_width, c_dark_gray, _("Cover: %d%%"), cover / 1_pct);
    }

    std::vector<std::string> feature_lines = foldstring(m.features(lp), max_width);
    const int numlines = feature_lines.size();
    for (int i = 0; i < numlines; i++) {
        mvwprintz(w_look, point(column, ++line), c_dark_gray, feature_lines[i]);
    }

    std::string signage = m.get_signage(lp);
    if (!signage.empty()) {
        std::string sign_string = u.has_trait(trait_ILLITERATE) ? "???" : signage;
        auto col = c_light_gray;
        print_colored_text(
            w_look, point(column, ++line), col, col, string_format(_("Sign: %s"), sign_string));
    }

    if (lp.z() > -OVERMAP_DEPTH && !m.has_floor(lp)) {
        tripoint_bub_ms below(lp.xy(), lp.z() - 1);
        std::string tile_below = m.tername(below);
        if (m.has_furn(below)) { tile_below += ", " + m.furnname(below); }

        if (!m.has_floor_or_support(lp)) {
            fold_and_print(w_look, point(column, ++line), max_width, c_dark_gray,
                           _("Below: %s; No support"), tile_below);
        } else {
            fold_and_print(w_look, point(column, ++line), max_width, c_dark_gray,
                           _("Below: %s; Walkable"), tile_below);
        }
    }

    ++line;
}

auto game::look_around_state::print_fields_info(
    game& session, const tripoint_bub_ms& lp, const text_grid& w_look, int column, int& line)
    -> void {
    auto& m = session.m;
    const field& tmpfield = m.field_at(lp);
    for (auto& fld : tmpfield) {
        const field_entry& cur = fld.second;
        if (fld.first.obj().has_fire
            && (m.has_flag(TFLAG_FIRE_CONTAINER, lp) || m.ter(lp) == t_pit_shallow
                || m.ter(lp) == t_pit)) {
            const int max_width = w_look.width() - column - 2;
            int lines =
                fold_and_print(w_look, point(column, ++line), max_width, cur.color(),
                               get_fire_fuel_description(lp))
                - 1;
            line += lines;
        } else {
            mvwprintz(w_look, point(column, ++line), cur.color(), cur.name());
        }
    }

    int size = std::distance(tmpfield.begin(), tmpfield.end());
    if (size > 0) { mvwprintz(w_look, point(column, ++line), c_white, "\n"); }
}

auto game::look_around_state::print_trap_info(
    game& session, const tripoint_bub_ms& lp, const text_grid& w_look, const int column, int& line)
    -> void {
    auto& u = session.u;
    auto& m = session.m;
    const trap& tr = m.tr_at(lp);
    auto printed = false;
    if (tr.can_see(lp, u)) {
        partial_con* pc = m.partial_con_at(lp);
        std::string tr_name;
        if (pc && tr.loadid == tr_unfinished_construction) {
            const construction& built = pc->id.obj();
            tr_name = string_format(
                _("Unfinished task: %s, %d%% complete"), built.group->name(), pc->counter / 100000);
        } else {
            tr_name = tr.name();
        }

        mvwprintz(w_look, point(column, ++line), tr.color, tr_name);
        printed = true;
    }

    if (printed) { ++line; }
}

auto game::look_around_state::print_creature_info(
    game& session, const Creature* creature, const text_grid& w_look, const int column, int& line,
    const int last_line) -> void {
    auto& u = session.u;
    int vLines = last_line - line;
    if (creature != nullptr && (u.sees(*creature) || creature == &u)) {
        line = creature->print_info(w_look, ++line, vLines, column);
    }
}

auto game::look_around_state::print_vehicle_info(
    const vehicle* veh, int veh_part, const text_grid& w_look, const int column, int& line,
    const int last_line) -> void {
    if (veh) {
        // Print the name of the vehicle.
        mvwprintz(w_look, point(column, ++line), c_white, "%s", veh->name);
        // Then the list of parts on that tile.
        line = veh->print_part_list(w_look, ++line, last_line, w_look.width(), veh_part);
    }
}

auto game::look_around_state::print_items_info(
    game& session, const tripoint_bub_ms& lp, const text_grid& w_look, const int column, int& line,
    const int last_line) -> void {
    auto& u = session.u;
    auto& m = session.m;
    if (!m.sees_some_items(lp, u)) {
        return;
    } else if (m.has_flag("CONTAINER", lp) && !m.could_see_items(lp, u)) {
        w_look.print(point(column, ++line), _("You cannot see what is inside of it."));
    } else if ((u.has_effect(effect_blind) || u.worn_with_flag(flag_BLIND))
               && u.clairvoyance() < 1) {
        mvwprintz(w_look, point(column, ++line), c_yellow,
                  _("There's something there, but you can't see what it is."));
        return;
    } else {
        std::map<std::string, std::pair<int, nc_color>> item_names;
        for (auto& item : m.i_at(lp)) {
            ++item_names[item->tname()].first;
            item_names[item->tname()].second = item->color_in_inventory();
        }

        const int max_width = w_look.width() - column - 1;
        for (auto it = item_names.begin(); it != item_names.end(); ++it) {
            // last line but not last item
            if (line + 1 >= last_line && std::next(it) != item_names.end()) {
                mvwprintz(w_look, point(column, ++line), c_yellow, _("More items here…"));
                break;
            }

            if (it->second.first > 1) {
                trim_and_print(
                    w_look, point(column, ++line), max_width, it->second.second,
                    pgettext("%s is the name of the item.  %d is the quantity of that item.",
                             "%s [%d]"),
                    it->first.c_str(), it->second.first);
            } else {
                trim_and_print(
                    w_look, point(column, ++line), max_width, it->second.second, it->first);
            }
        }
    }
}

auto game::look_around_state::print_graffiti_info(
    game& session, const tripoint_bub_ms& lp, const text_grid& w_look, const int column, int& line,
    const int last_line) -> void {
    auto& m = session.m;
    if (line > last_line) { return; }

    const int max_width = w_look.width() - column - 2;
    if (m.has_graffiti_at(lp)) {
        fold_and_print(
            w_look, point(column, ++line), max_width, c_light_gray,
            m.ter(lp) == t_grave_new ? _("Graffiti: %s") : _("Inscription: %s"), m.graffiti_at(lp));
    }
}

auto game::look_around_state::show(
    game& session, bool show_window, tripoint_bub_ms& center, const tripoint_bub_ms& start_point,
    bool has_first_point, bool select_zone, bool peeking, bool is_moving_zone,
    const tripoint_bub_ms& end_point) -> look_around_result {
    auto& u = session.u;
    auto& m = session.m;
    set_nearby_browser_monster_actions(session, false);
    session.temp_exit_fullscreen();

    auto lp =
        is_moving_zone
            ? tripoint_bub_ms((start_point.raw() + end_point.raw()) / 2)
            : start_point; // cursor
    int& lx = lp.x();
    int& ly = lp.y();
    int& lz = lp.z();

    int soffset = get_option<int>("FAST_SCROLL_OFFSET");
    bool fast_scroll = false;

    std::unique_ptr<ui_adaptor> ui;
    text_grid w_info;
    if (show_window) {
        ui = std::make_unique<ui_adaptor>();
        ui->on_screen_resize([&](ui_adaptor& ui) {
            int panel_width =
                panel_manager::get_manager().get_current_layout().begin()->get_width();

#if defined(TILES)
            const int minimap_height_opt = get_option<int>("PIXEL_MINIMAP_HEIGHT");
            const int minimap_height =
                minimap_height_opt > 0 ? minimap_height_opt : panel_width / 2;
            int height = pixel_minimap_option ? TERMY - minimap_height : TERMY;
#else
            int height = TERMY;
#endif

            // If particularly small, base height on panel width irrespective of other elements.
            // Value here is attempting to get a square-ish result assuming 1x2 proportioned font.
            if (height < panel_width / 2) { height = panel_width / 2; }

            int la_y = 0;
            int la_x = TERMX - panel_width;
            std::string position = get_option<std::string>("LOOKAROUND_POSITION");
            if (position == "left") {
                if (get_option<std::string>("SIDEBAR_POSITION") == "right") {
                    la_x = panel_manager::get_manager().get_width_left();
                } else {
                    la_x = panel_manager::get_manager().get_width_left() - panel_width;
                }
            }
            int la_h = height;
            int la_w = panel_width;
            w_info = text_grid(point(la_x, la_y), point(la_w, la_h));

            ui.position_from_window(w_info);
        });
        ui->mark_resize();
    }

    std::string action;
    input_context ctxt("LOOK");
    ctxt.set_iso(true);
    ctxt.register_directions();
    ctxt.register_action("COORDINATE");
    ctxt.register_action("LEVEL_UP");
    ctxt.register_action("LEVEL_DOWN");
    ctxt.register_action("TOGGLE_FAST_SCROLL");
    ctxt.register_action("EXTENDED_DESCRIPTION");
    ctxt.register_action("SELECT");
    if (peeking) { ctxt.register_action("throw_blind"); }
    if (!select_zone) {
        ctxt.register_action("TRAVEL_TO");
        ctxt.register_action("LIST_ITEMS");
    }
    ctxt.register_action("MOUSE_MOVE");
    ctxt.register_action("CENTER");

    ctxt.register_action("debug_scent");
    ctxt.register_action("debug_scent_type");
    ctxt.register_action("debug_temp");
    ctxt.register_action("debug_visibility");
    ctxt.register_action("debug_lighting");
    ctxt.register_action("debug_radiation");
    ctxt.register_action("debug_outside");
    ctxt.register_action("debug_sound_absorption");
    ctxt.register_action("debug_sound_walls");
    ctxt.register_action("debug_submap_grid");
    ctxt.register_action("debug_hour_timer");
    ctxt.register_action("CONFIRM");
    ctxt.register_action("QUIT");
    ctxt.register_action("HELP_KEYBINDINGS");
#if defined(TILES)
    ctxt.register_action("zoom_out");
    ctxt.register_action("zoom_in");
    ctxt.register_action("debug_tileset");
    ctxt.register_action("toggle_pixel_minimap");
    ctxt.register_action("toggle_zone_overlay");
#endif // TILES

    const int old_levz = session.get_levz();

    m.update_visibility_cache(old_levz);
    const visibility_variables& cache = m.get_visibility_variables_cache();

    look_around_result result;

    shared_ptr_fast<game::draw_callback_t> ter_indicator_cb;

    if (show_window && ui) {
        ui->on_redraw([&](const ui_adaptor&) {
            w_info.clear();
            draw_border(w_info);

            center_print(w_info, 0, c_white,
                         string_format(_("< <color_green>Look Around</color> >")));

            std::string extended_descr_text = string_format(
                _("%s - %s"), ctxt.get_desc("EXTENDED_DESCRIPTION"),
                ctxt.get_action_name("EXTENDED_DESCRIPTION"));
            std::string fast_scroll_text = string_format(
                _("%s - %s"), ctxt.get_desc("TOGGLE_FAST_SCROLL"),
                ctxt.get_action_name("TOGGLE_FAST_SCROLL"));
#if defined(TILES)
            std::string pixel_minimap_text = string_format(
                _("%s - %s"), ctxt.get_desc("toggle_pixel_minimap"),
                ctxt.get_action_name("toggle_pixel_minimap"));
#endif // TILES

            center_print(w_info, w_info.height() - 2, c_light_gray, extended_descr_text);
            mvwprintz(w_info, point(1, w_info.height() - 1), fast_scroll ? c_light_green : c_green,
                      fast_scroll_text);
#if defined(TILES)
            right_print(w_info, w_info.height() - 1, 1,
                        pixel_minimap_option ? c_light_green : c_green, pixel_minimap_text);
#endif // TILES

            // print current position
            center_print(w_info, 1, c_white, string_format(_("Cursor At: (%d,%d,%d)"), lx, ly, lz));

            int first_line = 2;
            const int last_line = w_info.height() - 3;
            print_tile_info(session, lp, w_info, first_line, last_line, cache);

            w_info.present();
        });
        ter_indicator_cb = make_shared_fast<game::draw_callback_t>([&]() {
            if (!session.liveview.is_enabled()) { session.draw_cursor(lp); }
        });
        session.add_draw_callback(ter_indicator_cb);
    }

    std::optional<tripoint_abs_ms> zone_start;
    std::optional<tripoint_abs_ms> zone_end;
    bool zone_cursor = true;
    auto zone_cb = make_shared_fast<game::draw_callback_t>(zone_editor::create_preview_callback({
        .zone_start = zone_start,
        .zone_end = zone_end,
        .zone_cursor = zone_cursor,
        .is_moving_zone = is_moving_zone,
    }));
    session.add_draw_callback(zone_cb);

    active = true;
    const auto prev_offset = u.view_offset;
#if defined(TILES)
    const float prev_tileset_zoom = session.tileset_zoom;
    while (is_moving_zone && square_dist(start_point, end_point) > 256 / session.get_zoom()
           && session.get_zoom() != 4) {
        session.zoom_out();
    }
    session.mark_main_ui_adaptor_resize();
#endif
    do {
        u.view_offset = center - u.bub_pos();
        if (select_zone) {
            if (has_first_point) {
                zone_start = bub_to_abs(start_point);
                zone_end = bub_to_abs(lp);
            } else {
                zone_start = bub_to_abs(lp);
                zone_end = std::nullopt;
            }
        }

        if (is_moving_zone) {
            zone_start =
                bub_to_abs(lp) - (start_point.raw() + end_point.raw()) / 2 + start_point.raw();
            zone_end = bub_to_abs(lp) - (start_point.raw() + end_point.raw()) / 2 + end_point.raw();
        }
        ::game_ui::invalidate_main_ui_adaptor();
        ui_manager::redraw();

        if (pixel_minimap_option) { ctxt.set_timeout(125); }

        // Wait for input
        //  only specify a timeout here if "EDGE_SCROLL" is enabled
        //  otherwise use the previously set timeout
        const auto edge_scroll = session.mouse_edge_scrolling_terrain(ctxt);
        const int scroll_timeout = get_option<int>("EDGE_SCROLL");
        const bool edge_scrolling = edge_scroll != tripoint_rel_ms::zero() && scroll_timeout >= 0;
        if (edge_scrolling) {
            action = ctxt.handle_input(scroll_timeout);
        } else {
            action = ctxt.handle_input();
        }
        if (action == "LIST_ITEMS") {
            show_nearby_browser(session);
        } else if (action == "TOGGLE_FAST_SCROLL") {
            fast_scroll = !fast_scroll;
        } else if (action == "toggle_pixel_minimap") {
            session.toggle_pixel_minimap();

            if (show_window && ui) { ui->mark_resize(); }
        } else if (action == "toggle_zone_overlay") {
            zone_editor::toggle_overlay(*g);
        } else if (action == "LEVEL_UP" || action == "LEVEL_DOWN") {

            const int dz = (action == "LEVEL_UP" ? 1 : -1);
            lz = clamp(lz + dz, -OVERMAP_DEPTH, OVERMAP_HEIGHT);
            center.z() = clamp(center.z() + dz, -OVERMAP_DEPTH, OVERMAP_HEIGHT);

            add_msg(m_debug, "levx: %d, levy: %d, levz: %d", session.get_levx(), session.get_levy(),
                    center.z());
            u.view_offset.z() = center.z() - u.bub_pos().z();
            m.invalidate_map_cache(center.z());
        } else if (action == "TRAVEL_TO") {
            if (!avatar_knows_travel_destination(u, lp)) {
                add_msg(_("You don't know that destination."));
                continue;
            }

            auto route = m.route(
                u.bub_pos(), lp, u.get_legacy_pathfinding_settings(), u.get_legacy_path_avoid());
            if (route.size() > 1) {
                route.pop_back();
                u.set_destination(route);
            } else {
                add_msg(m_info, _("You can't travel there."));
                continue;
            }
        } else if (action == "debug_scent" || action == "debug_scent_type") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_scent();
            }
        } else if (action == "debug_temp") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_temperature();
            }
        } else if (action == "debug_lighting") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_lighting();
            }
        } else if (action == "debug_transparency") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_transparency();
            }
        } else if (action == "debug_outside") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_outside();
            }
        } else if (action == "debug_sound_absoprtion") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_sound_absorption();
            }
        } else if (action == "debug_sound_walls") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_sound_walls();
            }
        } else if (action == "debug_radiation") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_radiation();
            }
        } else if (action == "debug_tileset") {
            if (!MAP_SHARING::isCompetitive() || MAP_SHARING::isDebugger()) {
                session.display_tiles_no_vfx();
            }
        } else if (action == "debug_submap_grid") {
            g->debug_submap_grid_overlay = !g->debug_submap_grid_overlay;
        } else if (action == "debug_hour_timer") {
            session.toggle_debug_hour_timer();
        } else if (action == "EXTENDED_DESCRIPTION") {
            session.extended_description(lp);
        } else if (action == "CENTER") {
            center = u.bub_pos();
            lp = u.bub_pos();
            u.view_offset.z() = 0;
        } else if (action == "MOUSE_MOVE" || action == "TIMEOUT") {
            // This block is structured this way so that edge scroll can work
            // whether the mouse is moving at the edge or simply stationary
            // at the edge. But even if edge scroll isn't in play, there's
            // other things for us to do here.

            if (edge_scrolling) {
                center += action == "MOUSE_MOVE" ? edge_scroll * 2 : edge_scroll;
            } else if (action == "MOUSE_MOVE") {
                const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates();
                if (mouse_pos) {
                    lx = mouse_pos->x();
                    ly = mouse_pos->y();
                }
            }
        } else if (std::optional<tripoint_rel_ms> vec = ctxt.get_direction(action)) {
            if (fast_scroll) {
                vec->x() *= soffset;
                vec->y() *= soffset;
            }

            lx = lx + vec->x();
            ly = ly + vec->y();
            center.x() = center.x() + vec->x();
            center.y() = center.y() + vec->y();
        } else if (action == "throw_blind") {
            result.peek_action = PA_BLIND_THROW;
        } else if (action == "zoom_in") {
            center.x() = lp.x();
            center.y() = lp.y();
            session.zoom_in();
            session.mark_main_ui_adaptor_resize();
        } else if (action == "zoom_out") {
            center.x() = lp.x();
            center.y() = lp.y();
            session.zoom_out();
            session.mark_main_ui_adaptor_resize();
        }
    } while (
        action != "QUIT" && action != "CONFIRM" && action != "SELECT" && action != "TRAVEL_TO"
        && action != "throw_blind");

    if (center.z() != old_levz) {
        m.invalidate_map_cache(old_levz);
        m.build_map_cache(old_levz);
        u.view_offset.z() = 0;
    }

    ctxt.reset_timeout();
    u.view_offset = prev_offset;
    zone_cb = nullptr;
    active = false;

    session.reenter_fullscreen();
    set_nearby_browser_monster_actions(session, true);

    if (action == "CONFIRM" || action == "SELECT") {
        result.position =
            is_moving_zone ? abs_to_bub(zone_start.value_or(tripoint_abs_ms::zero())) : lp;
    }

#if defined(TILES)
    if (is_moving_zone && session.get_zoom() != prev_tileset_zoom) {
        // Reset the tileset zoom to the previous value
        session.set_zoom(prev_tileset_zoom);
        session.mark_main_ui_adaptor_resize();
    }
#endif

    return result;
}
