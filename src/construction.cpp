#include "construction.h"

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "calendar.h"
#include "character.h"
#include "character_functions.h"
#include "color.h"
#include "consistency_report.h"
#include "construction_category.h"
#include "construction_group.h"
#include "construction_partial.h"
#include "coordinates.h"
#include "crafting_quality.h"
#include "cursesdef.h"
#include "debug.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "input.h"
#include "int_id.h"
#include "item.h"
#include "item_group.h"
#include "item_stack.h"
#include "iuse.h"
#include "json.h"
#include "map/map.h"
#include "map/mapdata.h"
#include "map_iterator.h"
#include "messages.h"
#include "mod_manager.h"
#include "morale_types.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "player.h"
#include "player_activity.h"
#include "point.h"
#include "requirements.h"
#include "rng.h"
#include "skill.h"
#include "string_formatter.h"
#include "string_id.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "trap.h"
#include "type_id.h"
#include "type_id_implement.h"
#include "ui/action_hints.h"
#include "ui/catalogue_requirements.h"
#include "ui/catalogue_tree.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"
#include "uistate.h"
#include "units.h"
#include "units_serde.h"
#include "vehicle/veh_type.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"
#include "vehicle/vpart_position.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <numeric>
#include <ranges>
#include <utility>

static const activity_id ACT_MULTIPLE_CONSTRUCTION("ACT_MULTIPLE_CONSTRUCTION");

static const construction_category_id construction_category_ALL("ALL");
static const construction_category_id construction_category_FAVORITE("FAVORITE");
static const construction_category_id construction_category_FILTER("FILTER");

static const itype_id itype_2x4("2x4");
static const itype_id itype_nail("nail");
static const itype_id itype_sheet("sheet");
static const itype_id itype_stick("stick");
static const itype_id itype_string_36("string_36");

static const trap_str_id tr_firewood_source("tr_firewood_source");
static const trap_str_id tr_practice_target("tr_practice_target");
static const trap_str_id tr_unfinished_construction("tr_unfinished_construction");

static const skill_id skill_electronics("electronics");

static const quality_id qual_CUT("CUT");

static const trait_id trait_DEBUG_HS("DEBUG_HS");
static const trait_id trait_PAINRESIST_TROGLO("PAINRESIST_TROGLO");
static const trait_id trait_SPIRITUAL("SPIRITUAL");
static const trait_id trait_STOCKY_TROGLO("STOCKY_TROGLO");

static const std::string flag_FLAT("FLAT");
static const std::string flag_SEALED("SEALED");
static const std::string flag_INITIAL_PART("INITIAL_PART");
static const std::string flag_SUPPORTS_ROOF("SUPPORTS_ROOF");

class inventory;

// Construction functions.
namespace construct {
// Checks for whether terrain mod can proceed
bool check_nothing(const tripoint_bub_ms&);
bool check_empty(const tripoint_bub_ms&);       // tile is empty
bool check_support(const tripoint_bub_ms&);     // at least two orthogonal supports
bool check_deconstruct(const tripoint_bub_ms&); // either terrain or furniture must be
                                                // deconstructible
bool check_empty_up_OK(const tripoint_bub_ms&); // tile is empty and below OVERMAP_HEIGHT
bool check_up_OK(const tripoint_bub_ms&);       // tile is below OVERMAP_HEIGHT
bool check_down_OK(const tripoint_bub_ms&);     // tile is above OVERMAP_DEPTH
bool check_no_trap(const tripoint_bub_ms&);
bool check_ramp_low(const tripoint_bub_ms&);
bool check_ramp_high(const tripoint_bub_ms&);
bool check_empty_ramp_low(const tripoint_bub_ms&);
bool check_empty_ramp_high(const tripoint_bub_ms&);
bool check_ceiling(const tripoint_bub_ms&); // tile has a floor above it

// Special actions to be run post-terrain-mod
static void done_nothing(const tripoint_bub_ms&) {}
void done_trunk_plank(const tripoint_bub_ms&);
void done_grave(const tripoint_bub_ms&);
void done_vehicle(const tripoint_bub_ms&);
void done_deconstruct(const tripoint_bub_ms&);
void done_digormine_stair(const tripoint_bub_ms&, bool);
void done_dig_stair(const tripoint_bub_ms&);
void done_mine_downstair(const tripoint_bub_ms&);
void done_mine_upstair(const tripoint_bub_ms&);
void done_wood_stairs(const tripoint_bub_ms&);
void done_window_curtains(const tripoint_bub_ms&);
void done_extract_maybe_revert_to_dirt(const tripoint_bub_ms&);
void done_mark_firewood(const tripoint_bub_ms&);
void done_mark_practice_target(const tripoint_bub_ms&);
void done_ramp_low(const tripoint_bub_ms&);
void done_ramp_high(const tripoint_bub_ms&);

void failure_standard(const tripoint_bub_ms&);
void failure_deconstruct(const tripoint_bub_ms&);
} // namespace construct

namespace {
auto construction_assistant_time_multiplier(const construction& con, const Character& who)
    -> float {
    const auto helpers = character_funcs::get_crafting_helpers(who);
    const auto assistants = std::ranges::count_if(helpers, [&](const npc* helper) {
        return helper->meets_skill_requirements(con);
    });

    if (assistants >= 2) { return 0.4f; }
    if (assistants == 1) { return 0.75f; }
    return 1.0f;
}
generic_factory<construction> all_constructions("construction");
std::vector<construction_id> constructions_sorted;
} // namespace

IMPLEMENT_STRING_AND_INT_IDS(construction, all_constructions)

// Helper functions, nobody but us needs to call these.
static bool can_construct(const construction& con);
static bool player_can_build(
    Character& ch, const inventory& inv, const construction_group_str_id& group);
static bool player_can_see_to_build(Character& ch, const construction_group_str_id& group);
static void place_construction(const construction_group_str_id& group);

// Color standardization for string streams
static const deferred_color color_data = def_c_cyan; // color for data parts

static bool has_pre_terrain(const construction& con, const tripoint_bub_ms& p) {
    const map& here = get_map();
    if (!con.pre_terrain.is_empty()) {
        if (here.ter(p) != con.pre_terrain) { return false; }
    }
    if (!con.pre_furniture.is_empty()) {
        if (here.furn(p) != con.pre_furniture) { return false; }
    }
    return true;
}

namespace constructions {

void load(const JsonObject& jo, const std::string& src) { all_constructions.load(jo, src); }

void reset() {
    all_constructions.reset();
    constructions_sorted.clear();
}

void check_consistency() {
    // Legacy migration from when single string was used for both terrain
    // and furniture id.
    // TODO: remove this after reaching BN equivalent of 0.F (or 0.G)
    for (const construction& c_it : all_constructions.get_all()) {
        construction& c = const_cast<construction&>(c_it);
        bool did_migrate = false;
        if (c.pre_terrain.str().starts_with("f_")) {
            c.pre_furniture = furn_str_id(c.pre_terrain.str());
            c.pre_terrain = ter_str_id();
            did_migrate = true;
        }
        if (c.post_terrain.str().starts_with("f_")) {
            c.post_furniture = furn_str_id(c.post_terrain.str());
            c.post_terrain = ter_str_id();
            did_migrate = true;
        }
        if (did_migrate && json_report_strict) {
            debugmsg(
                "Construction '%s' uses pre_/post_terrain to set furniture id.  Use pre_/post_furniture instead.",
                c.id);
        }
    }

    all_constructions.check();
}

void finalize() {
    all_constructions.finalize();

    for (const construction& c_it : all_constructions.get_all()) {
        construction& c = const_cast<construction&>(c_it);
        c.finalize();
        inp_mngr.pump_events();
    }

    constructions_sorted.resize(all_constructions.get_all().size());
    for (const construction& c : all_constructions.get_all()) {
        if (c.is_blacklisted()) { continue; }
        constructions_sorted.push_back(c.id.id());
    }
    std::ranges::
        sort(constructions_sorted, [&](const construction_id& l, const construction_id& r) -> bool {
            lexicographic<construction> cmp;
            return cmp(l->id, r->id);
        });
}

const std::vector<construction_id>& get_all_sorted() {
    if (!all_constructions.is_finalized()) {
        debugmsg("constructions_sorted called before finalization");
    }
    return constructions_sorted;
}

void override_build_times(time_duration time) {
    for (const construction& it : all_constructions.get_all()) {
        // HACK: const cast is ugly, but allowed here
        construction& c = const_cast<construction&>(it);
        c.time = time;
    }
}

} // namespace constructions

static std::vector<const construction*> constructions_by_group(
    const construction_group_str_id& group) {
    if (!all_constructions.is_finalized()) {
        debugmsg("constructions_by_group called before finalization");
        return {};
    }
    std::vector<const construction*> result;
    for (const construction_id& c : constructions::get_all_sorted()) {
        if (c->group == group) { result.push_back(&*c); }
    }
    return result;
}

static void sort_constructions_by_name(std::vector<construction_group_str_id>& list) {
    std::ranges::
        sort(list, [](const construction_group_str_id& a, const construction_group_str_id& b) {
            return localized_compare(a->name(), b->name());
        });
}

static void list_available_constructions(
    std::vector<construction_group_str_id>& available,
    std::map<construction_category_id, std::vector<construction_group_str_id>>& cat_available,
    bool hide_unconstructable) {
    Character& pl_ch = get_player_character();
    cat_available.clear();
    available.clear();
    if (!all_constructions.is_finalized()) {
        debugmsg("list_available_constructions called before finalization");
        return;
    }
    for (const construction_id& c_id : constructions::get_all_sorted()) {
        const construction& c = *c_id;
        if (!c.on_display) { continue; }

        if (!hide_unconstructable
            || (can_construct(c) && player_can_build(pl_ch, pl_ch.crafting_inventory(), c))) {
            bool already_have_it = false;
            for (auto& avail_it : available) {
                if (avail_it == c.group) {
                    already_have_it = true;
                    break;
                }
            }
            if (!already_have_it) {
                available.push_back(c.group);
                cat_available[c.category].push_back(c.group);
            }
        }
    }
    sort_constructions_by_name(available);
    for (auto& it : cat_available) { sort_constructions_by_name(it.second); }
}

static bool construction_available(const construction_group_str_id& group) {
    Character& player_character = get_player_character();
    return player_can_build(player_character, player_character.crafting_inventory(), group)
        && player_can_see_to_build(player_character, group);
}

static auto construction_result(const construction& con) -> const map_data_common_t* {
    if (!con.post_terrain.is_empty()) { return &con.post_terrain.obj(); }
    if (!con.post_furniture.is_empty()) { return &con.post_furniture.obj(); }
    return nullptr;
}

static auto construction_placement_requirement(const std::string& flag) -> std::string {
    static const std::map<std::string, translation> names{
        {flag_FLAT, to_translation("Requires flat terrain.")},
        {"BARRICADABLE_DOOR", to_translation("Requires a door that can be barricaded.")},
        {"BARRICADABLE_DOOR_DAMAGED",
         to_translation("Requires a damaged door that can be barricaded.")},
        {"BARRICADABLE_DOOR_REINFORCED", to_translation("Requires a reinforced door.")},
        {"BARRICADABLE_DOOR_REINFORCED_DAMAGED",
         to_translation("Requires a damaged reinforced door.")},
        {"BARRICADABLE_WINDOW", to_translation("Requires a window that can be barricaded.")},
        {"BARRICADABLE_WINDOW_CURTAINS",
         to_translation("Requires a window with curtains that can be barricaded.")},
        {"CHIP", to_translation("Requires a surface that can be chipped away.")},
        {"CHIP_FORTIFICATION",
         to_translation("Requires a fortification that can be chipped away.")},
        {"CURRENT", to_translation("Requires flowing water.")},
        {"EASY_DECONSTRUCT",
         to_translation("Requires a structure that can be easily taken apart.")},
        {"PIT_DEEP", to_translation("Requires a deep pit.")},
        {"PIT_SHALLOW", to_translation("Requires a shallow pit.")},
        {"ROOF", to_translation("Requires a roof.")},
        {"SMALL_PASSAGE", to_translation("Requires a narrow passage.")},
        {"WALL", to_translation("Requires a wall.")},
        {"WELDABLE_BARS", to_translation("Requires metal bars that can be welded.")},
        {"WELDABLE_DOOR", to_translation("Requires a metal door that can be welded.")},
    };
    const auto found = names.find(flag);
    return found == names.end()
             ? string_format(_("Requires a tile suitable for this project (%s)."), flag)
             : found->second.translated();
}

static auto construction_details(
    const construction_group_str_id& group, const inventory& inv, int width, bool blueprint)
    -> std::vector<std::string> {
    auto& who = get_avatar();
    auto options = constructions_by_group(group);
    std::vector<std::string> lines;
    const auto add = [&](const std::string& text) {
        const auto wrapped = foldstring(text, width);
        lines.insert(lines.end(), wrapped.begin(), wrapped.end());
    };
    add(colorize(group->name(), c_white));
    lines.emplace_back();

    const auto result = options.size() == 1 ? construction_result(*options.front()) : nullptr;
    if (result && !result->description.empty()) {
        add(result->description.translated());
        lines.emplace_back();
    }
    const bool enough_light = player_can_see_to_build(who, group);
    if (!blueprint) {
        const bool available = player_can_build(who, inv, group) && enough_light;
        add(available ? colorize(_("Available to build"), c_green)
                      : colorize(_("Not currently available"), c_light_red));
        if (!enough_light) { add(_("Not enough light to build.")); }
        lines.emplace_back();
    }

    const auto follows = [](const construction& first, const construction& second) {
        return (!first.post_terrain.is_empty() && first.post_terrain == second.pre_terrain
                && first.post_terrain != first.pre_terrain)
            || (!first.post_furniture.is_empty() && first.post_furniture == second.pre_furniture
                && first.post_furniture != first.pre_furniture);
    };
    std::vector<const construction*> stages;
    for (const auto* option : options) {
        const auto has_predecessor = std::ranges::any_of(options, [&](const auto* prior) {
            return prior != option && follows(*prior, *option);
        });
        if (!has_predecessor) { stages.push_back(option); }
    }
    if (stages.size() == 1) {
        while (stages.size() < options.size()) {
            const auto* last = stages.back();
            const construction* next = nullptr;
            for (const auto* option : options) {
                if (option == last || !follows(*last, *option)) { continue; }
                if (next || std::ranges::find(stages, option) != stages.end()) {
                    next = nullptr;
                    break;
                }
                next = option;
            }
            if (!next) { break; }
            stages.push_back(next);
        }
    } else {
        stages.clear();
    }
    const bool sequential = options.size() > 1 && stages.size() == options.size();
    if (sequential) { options = std::move(stages); }
    const bool alternatives =
        options.size() > 1 && std::ranges::all_of(options, [&](const construction* con) {
            const auto& first = *options.front();
            return construction_result(first) && first.post_terrain == con->post_terrain
                && first.post_furniture == con->post_furniture;
        });

    for (size_t i = 0; i < options.size(); ++i) {
        const construction& con = *options[i];
        const auto* tile = construction_result(con);
        if (options.size() > 1) {
            const auto title =
                sequential ? _("Stage %d")
                : alternatives
                    ? _("Method %d")
                    : _("Option %d");
            std::string heading = string_format(title, i + 1);
            if (!con.post_terrain.is_empty()) {
                heading = string_format(_("%1$s: %2$s"), heading, con.post_terrain->name());
            } else if (!con.post_furniture.is_empty()) {
                heading = string_format(_("%1$s: %2$s"), heading, con.post_furniture->name());
            }
            add(colorize(heading, c_white));
            if (tile && !tile->description.empty()) { add(tile->description.translated()); }
        }
        const auto& req = con.requirements.obj();
        const bool materials_met = req.can_make_with_inventory(inv, is_crafting_component);
        if (!blueprint && !who.has_trait(trait_DEBUG_HS)) {
            if (!who.meets_skill_requirements(con)) { add(_("Insufficient skill.")); }
            if (!materials_met) {
                const bool missing_tools =
                    catalogue::has_missing_requirement(req.get_tools())
                    || catalogue::has_missing_requirement(req.get_qualities());
                const bool missing_components = catalogue::has_missing_requirement(
                    req.get_components());
                if (missing_tools) { add(_("Missing required tools.")); }
                if (missing_components) { add(_("Missing required materials.")); }
                if (!missing_tools && !missing_components) {
                    add(_("Tools and materials cannot satisfy all requirements together."));
                }
            }
        }
        if (!con.required_skills.empty()) {
            add(colorize(_("Required skills"), c_white));
            for (const auto& [skill, level] : con.required_skills) {
                add("  "
                    + catalogue::
                        skill_requirement(skill->name(), who.get_skill_level(skill), level));
            }
        }
        const int adjusted_time = con.adjusted_time();
        const int base_time = to_moves<int>(con.time);
        add(string_format(_("Time: %s"), to_string(time_duration::from_turns(adjusted_time / 100))));
        if (base_time > 0 && adjusted_time > 0) {
            const auto speed = static_cast<int>(std::round(100.0 * base_time / adjusted_time));
            if (speed != 100) { add(string_format(_("Construction speed: %d%%"), speed)); }
        }
        if (!con.pre_furniture.is_empty()) {
            add(string_format(_("Requires: %s"), con.pre_furniture->name()));
        }
        if (!con.pre_terrain.is_empty()) {
            add(string_format(_("Requires: %s"), con.pre_terrain->name()));
        }
        if (con.needs_diggable) { add(_("Requires diggable ground.")); }
        for (const auto& flag : con.pre_flags) { add(construction_placement_requirement(flag)); }
        if (!con.pre_note.empty()) { add(con.pre_note.translated()); }
        lines.emplace_back();

        catalogue::append_tools(lines, width, req);
        catalogue::append_components(lines, width, req, _("Materials"));
        if (tile) {
            if (tile->movecost != 0) { add(string_format(_("Movement cost: %d"), tile->movecost)); }
            if (tile->bash.str_min >= 0 && tile->bash.str_max >= 0) {
                add(string_format(_("Bashing strength required: %1$d–%2$d"), tile->bash.str_min,
                                  tile->bash.str_max));
            }
        }
        lines.emplace_back();
    }
    while (!lines.empty() && lines.back().empty()) { lines.pop_back(); }
    return lines;
}

static bool is_favorite(const construction_group_str_id& c) {
    return uistate.favorite_construct_recipes.contains(c);
}

static void favorite_add(const construction_group_str_id& c) {
    uistate.favorite_construct_recipes.insert(c);
}

static void favorite_remove(const construction_group_str_id& c) {
    uistate.favorite_construct_recipes.erase(c);
}

std::optional<construction_id> construction_menu(const bool blueprint) {
    if (!all_constructions.is_finalized()) {
        debugmsg("construction_menu called before finalization");
        return construction_id(-1);
    }
    static bool hide_unconstructable = false;
    std::vector<construction_group_str_id> available;
    std::map<construction_category_id, std::vector<construction_group_str_id>> cat_available;
    list_available_constructions(available, cat_available, hide_unconstructable);

    int w_height = 0;
    int w_width = 0;
    catacurses::window w_con;

    int w_list_width = 0;
    int w_list_height = 0;
    menu_style::pane_layout projects_pane;
    menu_style::pane_layout details_pane;
    int available_buffer_height = 0;
    int footer_rows = 0;

    std::optional<construction_id> ret;

    bool update_info = true;
    bool update_cat = true;
    int select = -1;
    int offset = 0;
    bool exit = false;
    static bool favorites_only = false;
    static std::array<catalogue::browsing_state, 2> browsing;
    static std::array<std::string, 2> filtered_focus;
    catalogue::tree tree;
    std::string preferred_focus;
    std::string previous_filter;
    std::set<std::string> search_collapsed;
    std::vector<construction_group_str_id> constructs;
    // storage for the color text so it can be scrolled
    std::vector<std::string> full_construct_buffer;
    int details_scroll = 0;
    const inventory& total_inv = ::get_avatar().crafting_inventory();

    input_context ctxt("CONSTRUCTION");
    ctxt.register_action("UP", to_translation("Move cursor up"));
    ctxt.register_action("DOWN", to_translation("Move cursor down"));
    ctxt.register_leftright();
    ctxt.register_action("PAGE_UP");
    ctxt.register_action("PAGE_DOWN");
    ctxt.register_action("TEXT_SCROLL_UP");
    ctxt.register_action("TEXT_SCROLL_DOWN");
    ctxt.register_action("HOME");
    ctxt.register_action("END");
    ctxt.register_action("SHOW_SELECTED", to_translation("Show favorites"));
    ctxt.register_action("CONFIRM");
    ctxt.register_action("TOGGLE_UNAVAILABLE_CONSTRUCTIONS");
    ctxt.register_action("QUIT");
    ctxt.register_action("TOGGLE_FAVORITE");
    ctxt.register_action("HELP_KEYBINDINGS");
    ctxt.register_action("FILTER");
    ctxt.register_action("RESET_FILTER");

    const std::vector<construction_category>& construct_cat = construction_categories::get_all();
    std::string filter = uistate.construction_filter;
    preferred_focus =
        filter.empty() ? browsing[favorites_only].focus : filtered_focus[favorites_only];
    const auto footer = [&](const translation& confirm, bool leaf) {
        std::vector<action_hint> hints;
        if (!confirm.empty()) { hints.push_back({"CONFIRM", confirm}); }
        hints.push_back({"FILTER", to_translation("Search")});
        if (leaf) { hints.push_back({"TOGGLE_FAVORITE", to_translation("Favorite")}); }
        hints.push_back({"SHOW_SELECTED", to_translation("Favorites")});
        hints.push_back(
            {"TOGGLE_UNAVAILABLE_CONSTRUCTIONS",
             hide_unconstructable
                 ? to_translation("Show unavailable")
                 : to_translation("Hide unavailable")});
        hints.push_back({"HELP_KEYBINDINGS", to_translation("Help")});
        return format_action_hints(ctxt, hints, w_width - 4);
    };

    ui_adaptor ui;
    const auto recalc_buffer = [&]() {
        full_construct_buffer.clear();
        if (select >= 0) {
            full_construct_buffer = construction_details(
                constructs[select], total_inv, details_pane.content_width(), blueprint);
        } else if (const auto* node = tree.focused()) {
            full_construct_buffer = foldstring(
                node->label + "\n\n"
                    + string_format(
                        vgettext("%d construction", "%d constructions", node->count), node->count),
                details_pane.content_width());
        }
    };
    ui.on_screen_resize([&](ui_adaptor& ui) {
        w_height = TERMY;
        w_width = std::min(TERMX, FULL_SCREEN_WIDTH * 2);
        w_con = catacurses::newwin(w_height, w_width, point((TERMX - w_width) / 2, 0));
        w_list_width = w_width * 40 / 100;
        projects_pane = {0, w_list_width};
        details_pane = {w_list_width, w_width - 1};
        footer_rows = std::max(
            {footer(to_translation("Build"), true).size(),
             footer(to_translation("Select"), true).size(),
             footer(to_translation("Expand"), false).size(),
             footer(to_translation("Collapse"), false).size()});
        w_list_height = available_buffer_height = w_height - footer_rows - 5;
        recalc_buffer();
        ui.position_from_window(w_con);
    });
    ui.mark_resize();

    std::map<construction_group_str_id, bool> availability_cache;
    ui.on_redraw([&](ui_adaptor& ui) {
        werase(w_con);
        draw_border(w_con);
        const auto title =
            favorites_only ? _("Construction: Favorites") : _("Construction: All constructions");
        trim_and_print(w_con, point(2, 0), w_width - 4, c_white, title);
        auto summary = string_format(
            vgettext("%d construction", "%d constructions", tree.count()), tree.count());
        if (!filter.empty()) { summary = string_format(_("%s matching: %s"), summary, filter); }
        trim_and_print(w_con, point(2, 1), w_width - 4, c_light_gray, summary);
        const int footer_y = w_list_height + 3;
        mvwhline(w_con, point(1, 2), LINE_OXOX, w_width - 2);
        trim_and_print(w_con, point(projects_pane.content_x(), 2), projects_pane.content_width(),
                       c_white, _("Projects"));
        const auto keyboard = [](const input_event& event) {
            return event.type == input_event_t::keyboard;
        };
        trim_and_print(
            w_con, point(details_pane.content_x(), 2), details_pane.content_width(), c_white,
            string_format(_("Details (%1$s / %2$s)"), ctxt.get_desc("TEXT_SCROLL_UP", 1, keyboard),
                          ctxt.get_desc("TEXT_SCROLL_DOWN", 1, keyboard)));
        mvwhline(w_con, point(1, footer_y), LINE_OXOX, w_width - 2);
        mvwvline(w_con, point(w_list_width, 3), LINE_XOXO, w_list_height);

        tree.scroll_to_focus(offset, w_list_height);
        const int end = std::min(tree.rows(), offset + w_list_height);
        for (int i = offset; i < end; ++i) {
            const auto& node = tree.at(i);
            const point origin(projects_pane.content_x(), i - offset + 3);
            const bool highlight = i == tree.selected();
            nc_color color = c_white;
            std::string title;
            if (node.group) {
                title = node.heading(projects_pane.content_width());
            } else {
                const auto& group = constructs[node.entry];
                const auto [it, inserted] = availability_cache.try_emplace(group, false);
                if (inserted) { it->second = construction_available(group); }
                if (!blueprint && !it->second) { color = c_light_gray; }
                title = node.prefix() + (is_favorite(group) ? "* " : "") + group->name();
            }
            if (highlight) { ui.set_cursor(w_con, origin); }
            trim_and_print(w_con, origin, projects_pane.content_width(),
                           highlight ? hilite(color) : color, title);
        }
        if (tree.rows() == 0) {
            trim_and_print(
                w_con, point(projects_pane.content_x(), 3), projects_pane.content_width(),
                c_light_gray, _("No constructions match."));
        }
        scrollbar()
            .offset_x(projects_pane.scrollbar_x())
            .offset_y(3)
            .content_size(tree.rows())
            .viewport_pos(offset)
            .viewport_size(w_list_height)
            .scroll_to_last(false)
            .apply(w_con);
        text_viewport::
            scroll(details_scroll, 0, full_construct_buffer.size(), available_buffer_height);
        text_viewport::
            draw(w_con, details_pane, 3, available_buffer_height, full_construct_buffer,
                 details_scroll, c_light_gray);

        const auto* focused = tree.focused();
        const auto confirm =
            !focused          ? translation{}
            : !focused->group ? (blueprint ? to_translation("Select") : to_translation("Build"))
            : focused->expanded
                ? to_translation("Collapse")
                : to_translation("Expand");
        draw_action_hints(w_con, point(2, footer_y + 1), footer(confirm, select >= 0), footer_rows);
        wnoutrefresh(w_con);
    });

    do {
        if (update_cat) {
            update_cat = false;
            const auto group_matches_filter =
                [&](const construction_group_str_id& group_id, const std::string& filter_string)
                -> bool {
                if (filter_string.empty()) { return true; }
                std::vector<const construction*> group_options = constructions_by_group(group_id);
                if (group_options.empty()) { return false; }
                const auto match_item = [](const item_comp& comp, const std::string& term) -> bool {
                    const std::string comp_name = item::nname(comp.type, comp.count);
                    return lcmatch(comp_name, term) || lcmatch(comp.type.str(), term);
                };
                const auto match_tool = [](const tool_comp& tool, const std::string& term) -> bool {
                    const std::string tool_name = item::nname(tool.type, tool.count);
                    return lcmatch(tool_name, term) || lcmatch(tool.type.str(), term);
                };
                const auto match_quality =
                    [](const quality_requirement& quality_req, const std::string& term) -> bool {
                    const std::string quality_name = quality_req.type->name.translated();
                    return lcmatch(quality_name, term) || lcmatch(quality_req.type.str(), term);
                };
                const auto match_skill =
                    [](const skill_id& skill, const std::string& term) -> bool {
                    return lcmatch(skill.obj().name(), term) || lcmatch(skill.str(), term);
                };
                const auto match_description =
                    [](const map_data_common_t* tile, const std::string& term) -> bool {
                    if (tile == nullptr) { return false; }
                    return lcmatch(tile->description.translated(), term);
                };
                const auto any_option_matches =
                    [&](const std::function<bool(const construction*)>& pred) {
                        return std::ranges::any_of(group_options, pred);
                    };
                const auto option_description_matches =
                    [&](const construction* con, const std::string& term) -> bool {
                    if (con->post_terrain.is_empty() && con->post_furniture.is_empty()) {
                        return false;
                    }
                    if (!con->post_terrain.is_empty()) {
                        const ter_t& result_ter = con->post_terrain.obj();
                        if (match_description(&result_ter, term)) { return true; }
                    }
                    if (!con->post_furniture.is_empty()) {
                        const furn_t& result_furn = con->post_furniture.obj();
                        if (match_description(&result_furn, term)) { return true; }
                    }
                    return false;
                };

                const auto tokens = string_split(filter_string, ',');
                return std::ranges::all_of(tokens, [&](const std::string& raw_token) {
                    const std::string token = trim(raw_token);
                    if (token.empty()) { return true; }
                    if (token.size() > 2 && token[1] == ':') {
                        const std::string term = trim(token.substr(2));
                        if (term.empty()) { return true; }
                        switch (token[0]) {
                            case 'd':
                                return any_option_matches([&](const construction* con) {
                                    return option_description_matches(con, term);
                                });
                            case 'c':
                                return any_option_matches([&](const construction* con) {
                                    const auto& comps = con->requirements->get_components();
                                    return std::ranges::any_of(comps, [&](const auto& alt_group) {
                                        return std::ranges::
                                            any_of(alt_group, [&](const item_comp& comp) {
                                                return match_item(comp, term);
                                            });
                                    });
                                });
                            case 't':
                                return any_option_matches([&](const construction* con) {
                                    const auto& tools = con->requirements->get_tools();
                                    return std::ranges::any_of(tools, [&](const auto& alt_group) {
                                        return std::ranges::
                                            any_of(alt_group, [&](const tool_comp& tool) {
                                                return match_tool(tool, term);
                                            });
                                    });
                                });
                            case 'Q':
                                return any_option_matches([&](const construction* con) {
                                    const auto& qualities = con->requirements->get_qualities();
                                    return std::ranges::
                                        any_of(qualities, [&](const auto& alt_group) {
                                            return std::ranges::any_of(
                                                alt_group,
                                                [&](const quality_requirement& quality_req) {
                                                    return match_quality(quality_req, term);
                                                });
                                        });
                                });
                            case 'p':
                                return any_option_matches([&](const construction* con) {
                                    if (con->required_skills.empty()) { return false; }
                                    const skill_id primary = con->required_skills.begin()->first;
                                    return match_skill(primary, term);
                                });
                            case 's':
                                return any_option_matches([&](const construction* con) {
                                    return std::ranges::any_of(
                                        con->required_skills,
                                        [&](const std::pair<skill_id, int>& skill_pair) {
                                            return match_skill(skill_pair.first, term);
                                        });
                                });
                            default:
                                return false;
                        }
                    }
                    const bool name_match = lcmatch(group_id->name(), token);
                    if (name_match) { return true; }
                    return any_option_matches([&](const construction* con) {
                        if (!con->post_terrain.is_empty()) {
                            const ter_t& result_ter = con->post_terrain.obj();
                            if (lcmatch(result_ter.name(), token)) { return true; }
                        }
                        if (!con->post_furniture.is_empty()) {
                            const furn_t& result_furn = con->post_furniture.obj();
                            if (lcmatch(result_furn.name(), token)) { return true; }
                        }
                        return option_description_matches(con, token);
                    });
                });
            };
            if (filter != previous_filter) {
                search_collapsed.clear();
                if (filter.empty()) { preferred_focus = browsing[favorites_only].focus; }
                previous_filter = filter;
            }
            constructs.clear();
            tree.clear();
            std::set<construction_group_str_id> grouped;
            const auto append_group =
                [&](const std::string& id, const std::string& label, const auto& source) {
                    const int parent = tree.add_group("category/" + id, label);
                    for (const auto& group : source) {
                        if ((favorites_only && !is_favorite(group))
                            || !group_matches_filter(group, filter)
                            || !grouped.insert(group).second) {
                            continue;
                        }
                        tree.add_entry("construction/" + group.str(), constructs.size(), parent);
                        constructs.push_back(group);
                    }
                };
            for (const auto& category : construct_cat) {
                if (category.id != construction_category_ALL
                    && category.id != construction_category_FILTER
                    && category.id != construction_category_FAVORITE) {
                    append_group(category.id.str(), category.name(), cat_available[category.id]);
                }
            }
            append_group("uncategorized", _("Other"), available);
            auto& state = browsing[favorites_only];
            if (filter.empty()) {
                if (!state.initialized && !favorites_only && uistate.last_construction.is_valid()) {
                    state.focus = "construction/" + uistate.last_construction.str();
                }
                tree.open_initial(state);
                if (preferred_focus.empty()) { preferred_focus = state.focus; }
            }
            tree.refresh(
                preferred_focus,
                [&](const catalogue::tree::node& node) {
                    return filter.empty()
                             ? state.expanded.contains(node.id)
                             : !search_collapsed.contains(node.id);
                },
                [&](int entry) { return constructs[entry].str(); });
        }
        const auto focused_id = tree.focus_id();
        if (focused_id != preferred_focus) {
            details_scroll = 0;
            update_info = true;
        }
        preferred_focus = focused_id;
        if (!focused_id.empty()) {
            if (filter.empty()) {
                browsing[favorites_only].focus = focused_id;
            } else {
                filtered_focus[favorites_only] = focused_id;
            }
        }
        select = tree.focused() ? tree.focused()->entry : -1;
        if (update_info) {
            update_info = false;
            if (details_pane.content_width() > 0) { recalc_buffer(); }
        }
        ui_manager::redraw();

        const std::string action = ctxt.handle_input();
        if (tree.navigate(action, w_list_height, [&](const catalogue::tree::node& node) {
                if (!filter.empty()) {
                    if (node.expanded) {
                        search_collapsed.insert(node.id);
                    } else {
                        search_collapsed.erase(node.id);
                    }
                } else if (node.expanded) {
                    browsing[favorites_only].expanded.erase(node.id);
                } else {
                    browsing[favorites_only].expanded.insert(node.id);
                }
                update_cat = true;
            })) {
            continue;
        } else if (action == "FILTER") {
            struct filter_example {
                char key;
                std::string example;
                std::string description;
            };
            const std::vector<filter_example> prefix_examples{
                filter_example{
                    .key = 'd',
                    .example = _("wall"),
                    .description = _("<color_cyan>description</color> contains text")},
                filter_example{
                    .key = 'c',
                    .example = _("2x4"),
                    .description = _("<color_cyan>component</color> required")},
                filter_example{
                    .key = 't',
                    .example = _("hammer"),
                    .description = _("<color_cyan>tool</color> required")},
                filter_example{
                    .key = 'Q',
                    .example = _("WRENCH"),
                    .description = _("<color_cyan>quality</color> required")},
                filter_example{
                    .key = 'p',
                    .example = _("fabrication"),
                    .description = _("<color_cyan>primary skill</color> required")},
                filter_example{
                    .key = 's',
                    .example = _("mechanics"),
                    .description = _("<color_cyan>any skill</color> required")}};
            const filter_example& widest_example =
                std::ranges::max(prefix_examples, std::less<>(), [](const filter_example& entry) {
                    return utf8_width(entry.example);
                });
            const int max_example_length = utf8_width(widest_example.example);
            const std::string spaces(max_example_length, ' ');

            std::string description = _(
                "The default is to search construction names.  Single-character prefixes "
                "with a colon <color_red>:</color> search other fields.  Additional filters are separated "
                "by commas <color_red>,</color>.\n\n"
                "<color_white>Examples:</color>\n");

            const std::string example_name = _("wall");
            const int example_padding = max_example_length - utf8_width(example_name);
            description += string_format(
                _("  <color_white>%s</color>%.*s    %s\n"), example_name, example_padding, spaces,
                _("<color_cyan>name</color> of construction"));

            for (const filter_example& prefix : prefix_examples) {
                const int padding = max_example_length - utf8_width(prefix.example);
                description += string_format(
                    _("  <color_yellow>%c</color><color_white>:%s</color>%.*s  %s\n"), prefix.key,
                    prefix.example, padding, spaces, prefix.description);
            }

            description += _(
                "\nUse <color_red>up/down arrow</color> to go through your search history.");

            string_input_popup()
                .title(_("Search:"))
                .width(85)
                .description(description)
                .desc_color(c_light_gray)
                .max_length(100)
                .identifier("construction_filter")
                .hist_use_uilist(true)
                .edit(filter);
            filter = trim(filter);
            uistate.construction_filter = filter;
            update_info = true;
            update_cat = true;
        } else if (action == "RESET_FILTER") {
            if (!filter.empty()) {
                filter.clear();
                uistate.construction_filter.clear();
                update_info = true;
                update_cat = true;
            }
        } else if (action == "SHOW_SELECTED") {
            favorites_only = !favorites_only;
            preferred_focus =
                filter.empty() ? browsing[favorites_only].focus : filtered_focus[favorites_only];
            details_scroll = 0;
            update_cat = update_info = true;
        } else if (action == "TEXT_SCROLL_UP" || action == "TEXT_SCROLL_DOWN") {
            const int step = std::max(1, available_buffer_height - 1);
            text_viewport::scroll(
                details_scroll, action == "TEXT_SCROLL_UP" ? -step : step,
                full_construct_buffer.size(), available_buffer_height);
        } else if (action == "HELP_KEYBINDINGS") {
            ui.mark_resize();
        } else if (action == "QUIT") {
            exit = true;
        } else if (action == "TOGGLE_FAVORITE") {
            if (select < 0) { continue; }
            update_info = true;
            update_cat = true;
            const auto& c = constructs[select];
            if (is_favorite(c)) {
                favorite_remove(c);
            } else {
                favorite_add(c);
            }
        } else if (action == "TOGGLE_UNAVAILABLE_CONSTRUCTIONS") {
            update_info = true;
            update_cat = true;
            hide_unconstructable = !hide_unconstructable;
            offset = 0;
            list_available_constructions(available, cat_available, hide_unconstructable);
            ui.mark_resize();
        } else if (action == "CONFIRM") {
            if (select < 0) { continue; }
            if (!blueprint) {
                if (player_can_build(::get_avatar(), total_inv, constructs[select])) {
                    if (!player_can_see_to_build(::get_avatar(), constructs[select])) {
                        add_msg(m_info, _("It is too dark to construct right now."));
                    } else {
                        ui.reset();
                        place_construction(constructs[select]);
                        uistate.last_construction = constructs[select];
                    }
                    exit = true;
                } else {
                    popup(_("You can't build that!"));
                    update_info = true;
                }
            } else {
                for (const construction_id& c : constructions::get_all_sorted()) {
                    if (constructs[select] == c->group) {
                        ret = {c.id()};
                        break;
                    }
                }
                exit = true;
            }
        }
    } while (!exit);


    return ret;
}

bool player_can_build(Character& ch, const inventory& inv, const construction_group_str_id& group) {
    // check all with the same group to see if player can build any
    std::vector<const construction*> cons = constructions_by_group(group);
    for (const construction* con : cons) {
        if (player_can_build(ch, inv, *con)) { return true; }
    }
    return false;
}

bool player_can_build(Character& ch, const inventory& inv, const construction& con) {
    if (ch.has_trait(trait_DEBUG_HS)) { return true; }

    if (!ch.meets_skill_requirements(con)) { return false; }

    return con.requirements->can_make_with_inventory(inv, is_crafting_component);
}

bool player_can_see_to_build(Character& ch, const construction_group_str_id& group) {
    if (character_funcs::can_see_fine_details(ch) || ch.has_trait(trait_DEBUG_HS)) { return true; }
    std::vector<const construction*> cons = constructions_by_group(group);
    for (const construction* con : cons) {
        if (con->dark_craftable) { return true; }
    }
    return false;
}

bool can_construct(const construction& con, const tripoint_bub_ms& p) {
    const map& here = get_map();
    // see if the special pre-function checks out
    bool place_okay = con.pre_special(p);
    // see if the terrain type checks out
    place_okay &= has_pre_terrain(con, p);
    // see if the (deny) flags check out
    place_okay &=
        std::ranges::none_of(con.deny_flags, [&p, &here](const std::string& flag) -> bool {
            const furn_id& furn = here.furn(p);
            const ter_id& ter = here.ter(p);
            return furn == f_null ? ter->has_flag(flag) : furn->has_flag(flag);
        });
    // see if the flags check out
    place_okay &= std::ranges::all_of(con.pre_flags, [&p, &here](const std::string& flag) -> bool {
        const furn_id& furn = here.furn(p);
        const ter_id& ter = here.ter(p);
        return furn == f_null ? ter->has_flag(flag) : furn->has_flag(flag);
    });
    // see if diggability checks out
    if (con.needs_diggable) { place_okay &= here.ter(p)->is_diggable(); }
    // make sure the construction would actually do something
    if (!con.post_terrain.is_empty()) { place_okay &= here.ter(p) != con.post_terrain; }
    if (!con.post_furniture.is_empty()) { place_okay &= here.furn(p) != con.post_furniture; }
    return place_okay;
}

bool can_construct(const construction& con) {
    for (const tripoint_bub_ms& p : get_map().points_in_radius(::get_avatar().bub_pos(), 1)) {
        if (p != ::get_avatar().bub_pos() && can_construct(con, p)) { return true; }
    }
    return false;
}

void place_construction(const construction_group_str_id& group) {
    const inventory& total_inv = ::get_avatar().crafting_inventory();

    std::vector<const construction*> cons = constructions_by_group(group);
    std::map<tripoint_bub_ms, const construction*> valid;
    map& here = get_map();
    for (const tripoint_bub_ms& p : here.points_in_radius(::get_avatar().bub_pos(), 1)) {
        for (const construction* con : cons) {
            if (p != ::get_avatar().bub_pos() && can_construct(*con, p)
                && player_can_build(::get_avatar(), total_inv, *con)) {
                valid[p] = con;
            }
        }
    }

    shared_ptr_fast<game::draw_callback_t> draw_valid = make_shared_fast<
        game::draw_callback_t>([&]() {
        map& here = get_map();
        for (auto& elem : valid) {
            here.drawsq(g->w_terrain, elem.first, drawsq_params().highlight(true).show_items(true));
        }
    });
    g->add_draw_callback(draw_valid);

    const std::optional<tripoint_bub_ms> pnt_ = choose_adjacent(_("Construct where?"));
    if (!pnt_) { return; }
    const tripoint_bub_ms pnt = *pnt_;

    if (!valid.contains(pnt)) {
        cons.front()->explain_failure(pnt);
        return;
    }
    // Maybe there is already a partial_con on an existing trap, that isn't caught by the usual
    // trap-checking. because the pre-requisite construction is already a trap anyway. This
    // shouldn't normally happen, unless it's a spike pit being built on a pit for example.
    partial_con* pre_c = here.partial_con_at(pnt);
    if (pre_c) {
        add_msg(
            m_info,
            _("There is already an unfinished construction there, examine it to continue working on it"));
        return;
    }
    std::vector<detached_ptr<item>> used;
    const construction& con = *valid.find(pnt)->second;
    // create the partial construction struct
    std::unique_ptr<partial_con> pc =
        std::make_unique<partial_con>(pnt, get_map().get_bound_dimension());
    pc->id = con.id;
    pc->counter = 0;
    // Set the trap that has the examine function
    // Special handling for constructions that take place on existing traps.
    // Basically just don't add the unfinished construction trap.
    // TODO: handle this cleaner, instead of adding a special case to pit iexamine.
    if (here.tr_at(pnt).loadid == tr_null) { here.trap_set(pnt, tr_unfinished_construction); }
    // Use up the components
    for (const auto& it : con.requirements->get_components()) {
        std::vector<detached_ptr<item>> tmp =
            ::get_avatar().consume_items(it, 1, is_crafting_component);
        used.insert(used.end(), std::make_move_iterator(tmp.begin()),
                    std::make_move_iterator(tmp.end()));
    }
    for (detached_ptr<item>& it : used) { pc->components.push_back(std::move(it)); }
    here.partial_con_set(pnt, std::move(pc));
    for (const auto& it : con.requirements->get_tools()) { ::get_avatar().consume_tools(it); }
    ::get_avatar().assign_activity(std::make_unique<player_activity>(
        std::make_unique<construction_activity_actor>(bub_to_abs(pnt))));
}

void complete_construction(Character& who, tripoint_abs_ms& where) {
    if (!all_constructions.is_finalized()) {
        debugmsg("complete_construction called before finalization");
        return;
    }
    map& here = get_map();
    auto local = abs_to_bub(where);
    partial_con* pc = here.partial_con_at(tripoint_bub_ms(local));
    if (!pc) {
        debugmsg("No partial construction found at activity placement in complete_construction()");
        if (here.tr_at(local).loadid == tr_unfinished_construction) { here.remove_trap(local); }
        if (who.is_npc()) {
            npc* guy = who.as_npc();
            guy->current_activity_id = activity_id::NULL_ID();
            guy->revert_after_activity();
            guy->set_moves(0);
        }
        return;
    }
    const construction& built = pc->id.obj();
    const auto award_xp = [&](Character& c) {
        for (const auto& pr : built.required_skills) {
            const float built_time = to_moves<int>(built.time);
            const float built_base = to_moves<int>(10_minutes);
            c.practice(pr.first,
                       static_cast<int>((10 + 15 * pr.second) * (1.0f + built_time / built_base)),
                       static_cast<int>(pr.second * 1.25));
        }
    };

    award_xp(*who.as_player());
    // Friendly NPCs gain exp from assisting or watching...
    // TODO: NPCs watching other NPCs do stuff and learning from it
    if (who.is_avatar()) {
        for (auto& elem : character_funcs::get_crafting_helpers(who)) {
            if (elem->meets_skill_requirements(built)) {
                add_msg(m_info, _("%s assists you with the work…"), elem->name);
            } else {
                // NPC near you isn't skilled enough to help
                add_msg(m_info, _("%s watches you work…"), elem->name);
            }

            award_xp(*elem);
        }
    }
    if (here.tr_at(local).loadid == tr_unfinished_construction) { here.remove_trap(local); }
    here.partial_con_remove(local);
    // Some constructions are allowed to have items left on the tile.
    if (!built.post_flags.contains("keep_items")) {
        // Move any items that have found their way onto the construction site.
        std::vector<tripoint_bub_ms> dump_spots;
        for (const tripoint_bub_ms& pt : here.points_in_radius(local, 1)) {
            if (here.can_put_items(pt) && pt != local) { dump_spots.push_back(pt); }
        }
        if (!dump_spots.empty()) {
            tripoint_bub_ms dump_spot = random_entry(dump_spots);
            map_stack items = here.i_at(local);
            for (map_stack::iterator it = items.begin(); it != items.end();) {
                detached_ptr<item> dumped;
                it = items.erase(it, &dumped);
                here.add_item_or_charges(dump_spot, std::move(dumped));
            }
        } else {
            debugmsg("No space to displace items from construction finishing");
        }
    }
    // Make the terrain change
    if (!built.post_terrain.is_empty()) {
        const ter_id new_ter = built.post_terrain;
        here.ter_set(local, new_ter);
        const auto above = local + tripoint_above;
        // TODO: What to do if tile above has no floor, but isn't open air?
        if (new_ter->roof && here.ter(above) == t_open_air) { here.ter_set(above, new_ter->roof); }
    }
    if (!built.post_furniture.is_empty()) {
        here.furn_set(local, built.post_furniture);
        active_tile_data* active = active_tiles::furn_at<active_tile_data>(where);
        if (active != nullptr) { active->set_last_updated(calendar::turn); }
    }

    // Spawn byproducts
    if (built.byproduct_item_group) {
        std::vector<detached_ptr<item>> items_list =
            item_group::items_from(built.byproduct_item_group, calendar::turn);
        here.spawn_items(who.bub_pos(), std::move(items_list));
    }

    add_msg(m_info, _("%s finished construction: %s."), who.disp_name(), built.group->name());
    // clear the activity
    who.activity->set_to_null();

    // This comes after clearing the activity, in case the function interrupts
    // activities
    built.post_special(local);
    // npcs will automatically resume backlog, players wont.
    if (who.is_avatar() && !who.backlog.empty()
        && who.backlog.front()->id() == ACT_MULTIPLE_CONSTRUCTION) {
        who.backlog.clear();
        who.assign_activity(ACT_MULTIPLE_CONSTRUCTION);
    }
}

bool construct::check_nothing(const tripoint_bub_ms&) { return true; }

bool construct::check_empty(const tripoint_bub_ms& p) {
    map& here = get_map();
    return (here.has_flag(flag_FLAT, p) && !here.has_furn(p) && g->is_empty(p)
            && here.tr_at(p).is_null() && here.i_at(p).empty() && !here.veh_at(p));
}

inline std::array<tripoint_bub_ms, 4> get_orthogonal_neighbors(const tripoint_bub_ms& p) {
    return {{p + point_rel_ms::north(), p + point_rel_ms::south(), p + point_rel_ms::west(),
             p + point_rel_ms::east()}};
}

bool construct::check_support(const tripoint_bub_ms& p) {
    map& here = get_map();
    // need two or more orthogonally adjacent supports
    if (here.impassable(p)) { return false; }
    int num_supports = 0;
    for (const tripoint_bub_ms& nb : get_orthogonal_neighbors(p)) {
        if (here.has_flag(flag_SUPPORTS_ROOF, nb)) { num_supports++; }
    }
    return num_supports >= 2;
}

bool construct::check_deconstruct(const tripoint_bub_ms& p) {
    map& here = get_map();
    if (here.has_furn(p)) { return here.furn(p).obj().deconstruct.can_do; }
    // terrain can only be deconstructed when there is no furniture in the way
    return here.ter(p).obj().deconstruct.can_do;
}

bool construct::check_empty_up_OK(const tripoint_bub_ms& p) {
    return check_empty(p) && check_up_OK(p);
}

bool construct::check_up_OK(const tripoint_bub_ms&) {
    // You're not going above +OVERMAP_HEIGHT.
    return (::get_avatar().abs_pos().z() < OVERMAP_HEIGHT);
}

bool construct::check_down_OK(const tripoint_bub_ms&) {
    // You're not going below -OVERMAP_DEPTH.
    return (::get_avatar().abs_pos().z() > -OVERMAP_DEPTH);
}

bool construct::check_no_trap(const tripoint_bub_ms& p) { return get_map().tr_at(p).is_null(); }

bool construct::check_ramp_high(const tripoint_bub_ms& p) {
    if (check_up_OK(p) && check_up_OK(p + tripoint_above)) {
        for (point car_d : four_cardinal_directions) {
            // check adjacent points on the z-level above for a completed down ramp
            if (get_map().has_flag(TFLAG_RAMP_DOWN, p + car_d + tripoint_above)) { return true; }
        }
    }
    return false;
}

bool construct::check_ramp_low(const tripoint_bub_ms& p) {
    return check_up_OK(p) && check_up_OK(p + tripoint_above);
}

bool construct::check_empty_ramp_high(const tripoint_bub_ms& p) {
    return check_empty(p) && check_ramp_high(p);
}

bool construct::check_empty_ramp_low(const tripoint_bub_ms& p) {
    return check_empty(p) && check_ramp_low(p);
}

bool construct::check_ceiling(const tripoint_bub_ms& p) {
    map& here = get_map();
    return check_empty(p) && here.has_floor(p + tripoint_above);
}

void construct::done_trunk_plank(const tripoint_bub_ms& /*p*/) {
    int num_logs = rng(2, 3);
    for (int i = 0; i < num_logs; ++i) { iuse::cut_log_into_planks(::get_avatar()); }
}

void construct::done_grave(const tripoint_bub_ms& p) {
    map& here = get_map();
    map_stack its = here.i_at(p);
    // Don't remove furniture when digging shallow graves, but also don't give full morale bonus
    const bool proper_burial = here.furn(p)->has_flag(flag_SEALED);
    const int burial_morale = proper_burial ? 50 : 25;
    for (item* const& it : its) {
        if (it->is_corpse()) {
            if (it->get_corpse_name().empty()) {
                if (it->get_mtype()->has_flag(MF_HUMAN)) {
                    if (::get_avatar().has_trait(trait_SPIRITUAL)) {
                        ::get_avatar()
                            .add_morale(MORALE_FUNERAL, burial_morale, 75, 1_days, 1_hours);
                        add_msg(
                            m_good,
                            _("You feel relieved after providing last rites for this human being, whose name is lost in the Cataclysm."));
                    } else {
                        add_msg(
                            m_neutral,
                            _("You bury remains of a human, whose name is lost in the Cataclysm."));
                    }
                }
            } else {
                if (::get_avatar().has_trait(trait_SPIRITUAL)) {
                    ::get_avatar().add_morale(MORALE_FUNERAL, burial_morale, 75, 1_days, 1_hours);
                    add_msg(
                        m_good,
                        _("You feel sadness, but also relief after providing last rites for %s, whose name you will keep in your memory."),
                        it->get_corpse_name());
                } else {
                    add_msg(
                        m_neutral,
                        _("You bury remains of %s, who joined uncounted masses perished in the Cataclysm."),
                        it->get_corpse_name());
                }
            }
            ::get_event_bus().send<event_type::buries_corpse>(
                ::get_avatar().getID(), it->get_mtype()->id, it->get_corpse_name());
        }
    }
    if (::get_avatar().has_quality(qual_CUT)) {
        iuse::handle_ground_graffiti(
            ::get_avatar(), nullptr, _("Inscribe something on the grave?"), p);
    } else {
        add_msg(
            m_neutral,
            _("Unfortunately you don't have anything sharp to place an inscription on the grave."));
    }

    if (proper_burial) { here.destroy_furn(p, true); }
}

static vpart_id vpart_from_item(const itype_id& item_id) {
    for (const auto& vp : vpart_info::get_all()) {
        if (vp.item == item_id && vp.has_flag(flag_INITIAL_PART)) { return vp.get_id(); }
    }
    // The INITIAL_PART flag is optional, if no part (based on the given item) has it, just use the
    // first part that is based in the given item (this is fine for example if there is only one
    // such type anyway).
    for (const auto& vp : vpart_info::get_all()) {
        if (vp.item == item_id) { return vp.get_id(); }
    }
    debugmsg("item %s used by construction is not base item of any vehicle part!", item_id.c_str());
    static const vpart_id frame_id("frame_vertical_2");
    return frame_id;
}

void construct::done_vehicle(const tripoint_bub_ms& p) {
    std::string name =
        string_input_popup().title(_("Enter new vehicle name:")).width(20).query_string();
    if (name.empty()) { name = _("Car"); }

    map& m = get_map();
    avatar& u = get_avatar();

    vehicle* veh = m.add_vehicle(vproto_id("none"), p, 270_degrees, 0, 0);

    if (!veh) {
        debugmsg("error constructing vehicle");
        return;
    }
    veh->name = name;
    veh->set_owner(u);
    if (u.has_trait(trait_DEBUG_HS)) {
        // TODO: Allow DEBUG_HS to consume items that don't exist
        veh->install_part(tripoint_mnt_veh(tripoint_zero), vpart_id("frame_vertical_2"));
    } else {
        veh->install_part(tripoint_mnt_veh(tripoint_zero), vpart_from_item(u.lastconsumed));
    }

    // Update the vehicle cache immediately,
    // or the vehicle will be invisible for the first couple of turns.
    m.add_vehicle_to_cache(veh);
}

void construct::done_deconstruct(const tripoint_bub_ms& p) {
    map& here = get_map();
    std::vector<detached_ptr<item>> items_list;
    // TODO: Make this the argument
    if (here.has_furn(p)) {
        const furn_t& f = here.furn(p).obj();
        if (!f.deconstruct.can_do) {
            add_msg(m_info, _("That %s can not be disassembled!"), f.name());
            return;
        }
        if (f.active) { ::get_avatar().practice(skill_electronics, 20, 4); }
        if (f.deconstruct.furn_set.str().empty()) {
            here.furn_set(p, f_null);
        } else {
            here.furn_set(p, f.deconstruct.furn_set);
        }
        add_msg(_("The %s is disassembled."), f.name());
        items_list = item_group::items_from(f.deconstruct.drop_group, calendar::turn);
        // HACK: Hack alert.
        // Signs have cosmetics associated with them on the submap since
        // furniture can't store dynamic data to disk. To prevent writing
        // mysteriously appearing for a sign later built here, remove the
        // writing from the submap.
        here.delete_signage(p);
    } else {
        const ter_t& t = here.ter(p).obj();
        if (!t.deconstruct.can_do) {
            add_msg(_("That %s can not be disassembled!"), t.name());
            return;
        }
        if (t.deconstruct.deconstruct_above) {
            const tripoint_bub_ms top = p + tripoint_rel_ms::above();
            if (here.has_furn(top)) {
                add_msg(_("That %s can not be disassembled, since there is furniture above it."),
                        t.name());
                return;
            }
            done_deconstruct(top);
        }
        here.ter_set(p, t.deconstruct.ter_set);
        // Interpret a result of t_null as underlying terrain if any instead of placing nothinginess
        if (here.ter(p) == t_null) {
            tripoint_bub_ms below(p.xy(), p.z() - 1);
            here.ter_set(p, here.get_roof(below, true));
        }
        add_msg(_("The %s is disassembled."), t.name());
        items_list = item_group::items_from(t.deconstruct.drop_group, calendar::turn);
    }
    // Don't dump items down a hole if we created one
    if (here.can_put_items(p) && here.ter(p) != t_open_air) {
        here.spawn_items(p, std::move(items_list));
    } else {
        std::vector<tripoint_bub_ms> dump_spots;
        for (const tripoint_bub_ms& pt : here.points_in_radius(p, 1)) {
            if (here.can_put_items(pt) && here.ter(pt) != t_open_air) { dump_spots.push_back(pt); }
        }
        if (!dump_spots.empty()) {
            tripoint_bub_ms dump_spot = random_entry(dump_spots);
            here.spawn_items(dump_spot, std::move(items_list));
        } else {
            debugmsg("No space to displace items from construction finishing");
        }
    }
}

static void unroll_digging(const int numer_of_2x4s) {
    // refund components!
    map& here = get_map();
    here.add_item_or_charges(::get_avatar().bub_pos(), item::spawn("rope_30"));
    // presuming 2x4 to conserve lumber.
    here.spawn_item(::get_avatar().bub_pos(), itype_2x4, numer_of_2x4s);
}

void construct::done_digormine_stair(const tripoint_bub_ms& p, bool dig) {
    map& here = get_map();
    const auto below = p + tripoint_rel_ms::below();
    bool dig_muts =
        ::get_avatar().has_trait(trait_PAINRESIST_TROGLO)
        || ::get_avatar().has_trait(trait_STOCKY_TROGLO);

    int no_mut_penalty = dig_muts ? 10 : 0;
    int mine_penalty = dig ? 0 : 10;
    ::get_avatar().mod_stored_nutr(5 + mine_penalty + no_mut_penalty);
    ::get_avatar().mod_thirst(5 + mine_penalty + no_mut_penalty);
    ::get_avatar().mod_fatigue(10 + mine_penalty + no_mut_penalty);

    if (here.ter(below) == t_lava) {
        if (!(query_yn(_("The rock feels much warmer than normal.  Proceed?")))) {
            here.ter_set(p, t_pit); // You dug down a bit before detecting the problem
            unroll_digging(dig ? 8 : 12);
        } else {
            add_msg(m_warning, _("You just tunneled into lava!"));
            ::get_event_bus().send<event_type::digs_into_lava>();
            here.ter_set(p, t_open_air);
        }

        return;
    }

    bool impassable = here.impassable(below);
    if (!impassable) {
        add_msg(_("You dig into a preexisting space, and improvise a ladder."));
    } else if (dig) {
        add_msg(_("You dig a stairway, adding sturdy timbers and a rope for safety."));
    } else {
        add_msg(_("You drill out a passage, heading deeper underground."));
    }
    here.ter_set(p, t_stairs_down); // There's the top half
    // Again, need to use submap-local coordinates.
    here.ter_set(p + tripoint_rel_ms::below(),
                 impassable ? t_stairs_up : t_ladder_up); // and there's the bottom half.
    // And save to the center coordinate of the current active map.
}

void construct::done_dig_stair(const tripoint_bub_ms& p) { done_digormine_stair(p, true); }

void construct::done_mine_downstair(const tripoint_bub_ms& p) { done_digormine_stair(p, false); }

void construct::done_mine_upstair(const tripoint_bub_ms& p) {
    map& here = get_map();
    const auto below = p + tripoint_rel_ms::below();

    if (here.ter(below) == t_lava) {
        here.ter_set(p, t_rock_floor); // You dug a bit before discovering the problem
        add_msg(m_warning, _("The rock overhead feels hot.  You decide *not* to mine magma."));
        unroll_digging(12);
        return;
    }

    static const std::set<ter_id> liquids = {{
        t_water_sh,
        t_sewage,
        t_water_dp,
        t_water_pool,
        t_water_moving_sh,
        t_water_moving_dp,
    }};

    if (liquids.contains(here.ter(below))) {
        here.ter_set(p, t_rock_floor); // You dug a bit before discovering the problem
        add_msg(m_warning, _("The rock above is rather damp.  You decide *not* to mine water."));
        unroll_digging(12);
        return;
    }

    bool dig_muts =
        ::get_avatar().has_trait(trait_PAINRESIST_TROGLO)
        || ::get_avatar().has_trait(trait_STOCKY_TROGLO);

    int no_mut_penalty = dig_muts ? 15 : 0;
    ::get_avatar().mod_stored_nutr(20 + no_mut_penalty);
    ::get_avatar().mod_thirst(20 + no_mut_penalty);
    ::get_avatar().mod_fatigue(25 + no_mut_penalty);

    add_msg(_("You drill out a passage, heading for the surface."));
    here.ter_set(p, t_stairs_up); // There's the bottom half
    // We need to write to submap-local coordinates.
    // TODO: Add roof above
    here.ter_set(below, t_stairs_down); // and there's the top half.
}

void construct::done_wood_stairs(const tripoint_bub_ms& p) {
    const tripoint_bub_ms top = p + tripoint_rel_ms::above();
    // TODO: Add roof above
    get_map().ter_set(top, ter_id("t_wood_stairs_down"));
}

void construct::done_window_curtains(const tripoint_bub_ms&) {
    map& here = get_map();
    // copied from iexamine::curtains
    here.spawn_item(::get_avatar().bub_pos(), itype_nail, 1, 4);
    here.spawn_item(::get_avatar().bub_pos(), itype_sheet, 2);
    here.spawn_item(::get_avatar().bub_pos(), itype_stick);
    here.spawn_item(::get_avatar().bub_pos(), itype_string_36);
    ::get_avatar().add_msg_if_player(
        _("After boarding up the window the curtains and curtain rod are left."));
}

void construct::done_extract_maybe_revert_to_dirt(const tripoint_bub_ms& p) {
    map& here = get_map();
    if (one_in(10)) { here.ter_set(p, t_dirt); }

    if (here.ter(p) == t_clay) {
        add_msg(_("You gather some clay."));
    } else if (here.ter(p) == t_sand) {
        add_msg(_("You gather some sand."));
    } else {
        // Fall through to an undefined material.
        add_msg(_("You gather some materials."));
    }
}

void construct::done_mark_firewood(const tripoint_bub_ms& p) {
    get_map().trap_set(p, tr_firewood_source);
}

void construct::done_mark_practice_target(const tripoint_bub_ms& p) {
    get_map().trap_set(p, tr_practice_target);
}

void construct::done_ramp_low(const tripoint_bub_ms& p) {
    const tripoint_bub_ms top = p + tripoint_rel_ms::above();
    get_map().ter_set(top, ter_id("t_ramp_down_low"));
}

void construct::done_ramp_high(const tripoint_bub_ms& p) {
    const tripoint_bub_ms top = p + tripoint_rel_ms::above();
    get_map().ter_set(top, ter_id("t_ramp_down_high"));
}

void construct::failure_standard(const tripoint_bub_ms&) {
    add_msg(m_info, _("You cannot build there!"));
}

void construct::failure_deconstruct(const tripoint_bub_ms&) {
    add_msg(m_info, _("You cannot deconstruct this!"));
}

void construction::load(const JsonObject& jo, const std::string& /*src*/) {
    optional(jo, was_loaded, "group", group);

    assign_map_from_array(jo, "required_skills", required_skills);
    mandatory(jo, was_loaded, "category", category);
    mandatory(jo, was_loaded, "time", time);

    const requirement_id req_id("inline_construction_" + id.str());
    requirement_data::load_requirement(jo, req_id);
    if (requirements.is_empty() || !req_id->is_empty()) { requirements = req_id; }

    if (jo.has_string("using")) {
        reqs_using = {{requirement_id(jo.get_string("using")), 1}};
    } else if (jo.has_array("using")) {
        for (JsonArray cur : jo.get_array("using")) {
            reqs_using.emplace_back(requirement_id(cur.get_string(0)), cur.get_int(1));
        }
    }

    optional(jo, was_loaded, "pre_note", pre_note);

    optional(jo, was_loaded, "pre_terrain", pre_terrain);
    optional(jo, was_loaded, "pre_furniture", pre_furniture);
    optional(jo, was_loaded, "post_terrain", post_terrain);
    optional(jo, was_loaded, "post_furniture", post_furniture);
    assign(jo, "pre_flags", pre_flags);
    optional(jo, was_loaded, "deny_flags", deny_flags);
    optional(jo, was_loaded, "post_flags", post_flags);
    optional(jo, was_loaded, "needs_diggable", needs_diggable, false);

    if (jo.has_member("byproducts")) {
        byproduct_item_group =
            item_group::load_item_group(jo.get_member("byproducts"), "collection");
    }

    static const std::map<std::string, std::function<bool(const tripoint_bub_ms&)>>
        pre_special_map = {{
            {"", construct::check_nothing},
            {"check_empty", construct::check_empty},
            {"check_support", construct::check_support},
            {"check_deconstruct", construct::check_deconstruct},
            {"check_empty_up_OK", construct::check_empty_up_OK},
            {"check_up_OK", construct::check_up_OK},
            {"check_down_OK", construct::check_down_OK},
            {"check_no_trap", construct::check_no_trap},
            {"check_ramp_low", construct::check_ramp_low},
            {"check_ramp_high", construct::check_ramp_high},
            {"check_empty_ramp_low", construct::check_empty_ramp_low},
            {"check_empty_ramp_high", construct::check_empty_ramp_high},
            {"check_ceiling", construct::check_ceiling},
        }};
    static const std::map<std::string, std::function<void(const tripoint_bub_ms&)>> post_special_map =
        {{{"", construct::done_nothing},
          {"done_trunk_plank", construct::done_trunk_plank},
          {"done_grave", construct::done_grave},
          {"done_vehicle", construct::done_vehicle},
          {"done_deconstruct", construct::done_deconstruct},
          {"done_dig_stair", construct::done_dig_stair},
          {"done_mine_downstair", construct::done_mine_downstair},
          {"done_mine_upstair", construct::done_mine_upstair},
          {"done_wood_stairs", construct::done_wood_stairs},
          {"done_window_curtains", construct::done_window_curtains},
          {"done_extract_maybe_revert_to_dirt", construct::done_extract_maybe_revert_to_dirt},
          {"done_mark_firewood", construct::done_mark_firewood},
          {"done_mark_practice_target", construct::done_mark_practice_target},
          {"done_ramp_low", construct::done_ramp_low},
          {"done_ramp_high", construct::done_ramp_high}}};

    if (!explain_failure) { explain_failure = construct::failure_standard; }

    {
        std::string s;
        optional(jo, was_loaded, "pre_special", s);
        if (!pre_special || !s.empty()) {
            auto it = pre_special_map.find(s);
            if (it != pre_special_map.end()) {
                pre_special = it->second;
                pre_special_is_valid_for_dirt =
                    s.empty() || s == "check_empty" || s == "check_support";
                if (s == "check_deconstruct") {
                    explain_failure = construct::failure_deconstruct;
                } else {
                    explain_failure = construct::failure_standard;
                }
            } else {
                debugmsg("Unknown pre_special function \"%s\"", s);
            }
        }
    }

    {
        std::string s;
        optional(jo, was_loaded, "post_special", s);
        if (!post_special || !s.empty()) {
            auto it = post_special_map.find(s);
            if (it != post_special_map.end()) {
                if (s == "done_deconstruct"
                    && (!post_terrain.is_empty() || !post_furniture.is_empty())) {
                    jo.throw_error(
                        "Can't use post_special function \"done_deconstruct\" alongside post_terrain/post_furniture fields",
                        s);
                } else {
                    post_special = it->second;
                }
            } else {
                debugmsg("Unknown post_special function \"%s\"", s);
            }
        }
    }

    optional(jo, was_loaded, "vehicle_start", vehicle_start, false);
    optional(jo, was_loaded, "on_display", on_display, true);
    optional(jo, was_loaded, "dark_craftable", dark_craftable, false);
}

void construction::check() const {
    consistency_report report;

    for (const auto& pr : required_skills) {
        if (!pr.first.is_valid()) { report.warn("Invalid skill '%s'", pr.first); }
    }

    if (!requirements.is_valid()) { report.warn("Invalid requirement data '%s'", requirements); }

    if (!pre_terrain.is_empty() && !pre_furniture.is_empty()) {
        report.warn("Defines both pre_terrain and pre_furniture");
    }
    if (!post_terrain.is_empty() && !post_furniture.is_empty()) {
        report.warn("Defines both post_terrain and post_furniture");
    }

    if (!pre_terrain.is_empty() && !pre_terrain.is_valid()) {
        report.warn("Defines unknown pre_terrain '%s'", pre_terrain);
    }
    if (!pre_furniture.is_empty() && !pre_furniture.is_valid()) {
        report.warn("Defines unknown pre_furniture '%s'", pre_furniture);
    }
    if (!post_terrain.is_empty() && !post_terrain.is_valid()) {
        report.warn("Defines unknown post_terrain '%s'", post_terrain);
    }
    if (!post_furniture.is_empty() && !post_furniture.is_valid()) {
        report.warn("Defines unknown post_furniture '%s'", post_furniture);
    }

    if (!report.is_empty()) {
        std::string s = report.format("construction", id.str());
        debugmsg(s);
    }
}

void construction::finalize() {
    if (!group.is_valid()) {
        debugmsg("Invalid construction group (%s) defined for construction (%s)", group, id);
    }
    if (vehicle_start) {
        std::vector<item_comp> frame_items;
        for (const auto& vp : vpart_info::get_all()) {
            if (!vp.has_flag(flag_INITIAL_PART)) { continue; }
            frame_items.emplace_back(vp.item, 1);
        }

        if (frame_items.empty()) { debugmsg("No valid frames detected for vehicle construction"); }

        const_cast<requirement_data&>(requirements.obj()).get_components().push_back(frame_items);
    }
    bool is_valid_construction_category = false;
    for (const construction_category& cc : construction_categories::get_all()) {
        if (category == cc.id) {
            is_valid_construction_category = true;
            break;
        }
    }
    if (!is_valid_construction_category) {
        debugmsg("Invalid construction category (%s) defined for construction (%s)", category, id);
    }
    requirement_data requirements_ = std::accumulate(
        reqs_using.begin(), reqs_using.end(), *requirements,
        [](const requirement_data& lhs, const std::pair<requirement_id, int>& rhs) {
            return lhs + (*rhs.first * rhs.second);
        });

    requirement_data::save_requirement(requirements_, requirements);
    reqs_using.clear();
}

float construction::time_scale() const {
    // incorporate construction time scaling
    if (get_option<int>("CONSTRUCTION_SCALING") == 0) {
        return 0.000001;
    } else {
        // this is hacky, but the player or their followers should only be the ones to ever
        // construct currently.
        return (get_option<int>("CONSTRUCTION_SCALING") / 100.0f)
             / get_player_character().mutation_value("construction_speed_modifier")
             / (1.0
                + get_player_character().bonus_from_enchantments(
                    1.0, enchantment_value_id("CONSTRUCTION_SPEED_CON")));
    }
}

bool construction::is_blacklisted() const { return requirements->is_blacklisted(); }

int construction::adjusted_time() const {
    const auto& player = get_player_character();
    const auto assistants_time_mult = construction_assistant_time_multiplier(*this, player);
    const auto tools_mult = crafting_tools_speed_multiplier(player, requirements.obj());
    const auto base_time = static_cast<float>(to_moves<int>(time));
    const auto scaled_time = base_time * assistants_time_mult * time_scale() / tools_mult;

    return static_cast<int>(scaled_time);
}

std::string construction::get_time_string() const {
    const time_duration turns = time_duration::from_turns(adjusted_time() / 100);
    return _("Time to complete: ") + colorize(to_string(turns), color_data);
}

std::vector<std::string> construction::get_folded_time_string(int width) const {
    std::string time_text = get_time_string();
    std::vector<std::string> folded_time = foldstring(time_text, width);
    return folded_time;
}
