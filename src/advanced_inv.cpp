#include "advanced_inv.h"

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "color.h"
#include "debug.h"
#include "enums.h"
#include "examine_item_menu.h"
#include "game_constants.h"
#include "game_ui.h"
#include "input.h"
#include "inventory.h"
#include "item.h"
#include "item/inventory_limits.h"
#include "item_category.h"
#include "item_contents.h"
#include "map/map.h"
#include "messages.h"
#include "options.h"
#include "output.h"
#include "panels.h"
#include "player.h"
#include "player_activity.h"
#include "point.h"
#include "ret_val.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "translations.h"
#include "type_id.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/inventory_frame.h"
#include "ui/menu_style.h"
#include "ui_manager.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <initializer_list>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#    include <SDL3/SDL.h>
#endif

static const activity_id ACT_ADV_INVENTORY("ACT_ADV_INVENTORY");
static const activity_id ACT_WEAR("ACT_WEAR");

static const trait_id trait_DEBUG_STORAGE("DEBUG_STORAGE");

void create_advanced_inv() {
    advanced_inventory advinv;
    advinv.display();
}

enum aim_exit { exit_none = 0, exit_okay, exit_re_entry };

// *INDENT-OFF*
advanced_inventory::advanced_inventory()
    : recalc(true),
      src(left),
      dest(right),
      squares(
          {{{AIM_INVENTORY, tripoint_rel_ms::zero(), _("Inventory"), _("IN"), "ITEMS_INVENTORY",
             AIM_INVENTORY},
            {AIM_SOUTHWEST, tripoint_rel_ms::south_west(), _("South West"), _("SW"), "ITEMS_SW",
             AIM_WEST},
            {AIM_SOUTH, tripoint_rel_ms::south(), _("South"), _("S"), "ITEMS_S", AIM_SOUTHWEST},
            {AIM_SOUTHEAST, tripoint_rel_ms::south_east(), _("South East"), _("SE"), "ITEMS_SE",
             AIM_SOUTH},
            {AIM_WEST, tripoint_rel_ms::west(), _("West"), _("W"), "ITEMS_W", AIM_NORTHWEST},
            {AIM_CENTER, tripoint_rel_ms::zero(), _("Here"), _("DN"), "ITEMS_CE", AIM_CENTER},
            {AIM_EAST, tripoint_rel_ms::east(), _("East"), _("E"), "ITEMS_E", AIM_SOUTHEAST},
            {AIM_NORTHWEST, tripoint_rel_ms::north_west(), _("North West"), _("NW"), "ITEMS_NW",
             AIM_NORTH},
            {AIM_NORTH, tripoint_rel_ms::north(), _("North"), _("N"), "ITEMS_N", AIM_NORTHEAST},
            {AIM_NORTHEAST, tripoint_rel_ms::north_east(), _("North East"), _("NE"), "ITEMS_NE",
             AIM_EAST},
            {AIM_ABOVE, tripoint_rel_ms::above(), _("Above"), _("UP"), "ITEMS_UP", AIM_ABOVE},
            {AIM_BELOW, tripoint_rel_ms::below(), _("Below"), _("DN"), "ITEMS_DOWN", AIM_BELOW},
            {AIM_DRAGGED, tripoint_rel_ms::zero(), _("Grabbed Vehicle"), _("GR"),
             "ITEMS_DRAGGED_CONTAINER", AIM_DRAGGED},
            {AIM_ALL, tripoint_rel_ms::zero(), _("Nearby"), _("AL"), "ITEMS_AROUND", AIM_ALL},
            {AIM_CONTAINER, tripoint_rel_ms::zero(), _("Container"), _("CN"), "ITEMS_CONTAINER",
             AIM_CONTAINER},
            {AIM_WORN, tripoint_rel_ms::zero(), _("Worn Items"), _("WR"), "ITEMS_WORN",
             AIM_WORN}}}) {
    save_state = &uistate.transfer_save;
}
// *INDENT-ON*

advanced_inventory::~advanced_inventory() {
    save_settings(false);
    if (save_state->exit_code != exit_re_entry) { save_state->exit_code = exit_okay; }
    // Only refresh if we exited manually, otherwise we're going to be right back
    if (exit) { get_avatar().check_item_encumbrance_flag(); }
}

void advanced_inventory::save_settings(bool only_panes) {
    if (!only_panes) { save_state->active_left = (src == left); }
    for (int i = 0; i < NUM_PANES; ++i) { panes[i].save_settings(); }
}

void advanced_inventory::load_settings() {
    aim_exit aim_code = static_cast<aim_exit>(save_state->exit_code);
    panes[left].load_settings(save_state->saved_area, squares, aim_code == exit_re_entry);
    panes[right].load_settings(save_state->saved_area_right, squares, aim_code == exit_re_entry);
    save_state->exit_code = exit_none;
}

std::string advanced_inventory::get_sortname(advanced_inv_sortby sortby) {
    switch (sortby) {
        case SORTBY_NONE:
            return _("none");
        case SORTBY_NAME:
            return _("name");
        case SORTBY_WEIGHT:
            return _("weight");
        case SORTBY_VOLUME:
            return _("volume");
        case SORTBY_CHARGES:
            return _("charges");
        case SORTBY_CATEGORY:
            return _("category");
        case SORTBY_DAMAGE:
            return _("damage");
        case SORTBY_AMMO:
            return _("ammo/charge type");
        case SORTBY_SPOILAGE:
            return _("spoilage");
        case SORTBY_PRICE:
            return _("barter value");
    }
    return "!BUG!";
}

bool advanced_inventory::get_square(const std::string& action, aim_location& ret) {
    for (advanced_inv_area& s : squares) {
        if (s.actionname == action) {
            ret = screen_relative_location(s.id);
            return true;
        }
    }
    return false;
}

aim_location advanced_inventory::screen_relative_location(aim_location area) {
    if (game_ui::isometric_map()) {
        return squares[area].relative_location;
    } else {
        return area;
    }
}

inline std::string advanced_inventory::get_location_key(aim_location area) {
    input_context context("ADVANCED_INVENTORY");
    for (const auto& square : squares) {
        if (screen_relative_location(square.id) == area) {
            return context.key_bound_to(square.actionname);
        }
    }
    return {};
}

void advanced_inventory::init() {
    for (auto& square : squares) { square.init(); }

    panes[left].save_state = &save_state->pane;
    panes[right].save_state = &save_state->pane_right;

    load_settings();

    src = (save_state->active_left) ? left : right;
    dest = (save_state->active_left) ? right : left;
}

struct advanced_inv_sorter {
    advanced_inv_sortby sortby;
    advanced_inv_sorter(advanced_inv_sortby sort) { sortby = sort; }
    bool operator()(const advanced_inv_listitem& d1, const advanced_inv_listitem& d2) {
        switch (sortby) {
            case SORTBY_NONE:
                if (d1.idx != d2.idx) { return d1.idx < d2.idx; }
                break;
            case SORTBY_NAME:
                // Fall through to code below the switch
                break;
            case SORTBY_WEIGHT:
                if (d1.weight != d2.weight) { return d1.weight > d2.weight; }
                break;
            case SORTBY_VOLUME:
                if (d1.volume != d2.volume) { return d1.volume > d2.volume; }
                break;
            case SORTBY_CHARGES:
                if (d1.items.front()->charges != d2.items.front()->charges) {
                    return d1.items.front()->charges > d2.items.front()->charges;
                }
                break;
            case SORTBY_CATEGORY:
                assert(d1.cat != nullptr);
                assert(d2.cat != nullptr);
                if (d1.cat != d2.cat) { return *d1.cat < *d2.cat; }
                break;
            case SORTBY_DAMAGE:
                if (d1.items.front()->damage() != d2.items.front()->damage()) {
                    return d1.items.front()->damage() < d2.items.front()->damage();
                }
                break;
            case SORTBY_AMMO: {
                const std::string a1 = d1.items.front()->ammo_sort_name();
                const std::string a2 = d2.items.front()->ammo_sort_name();
                // There are many items with "false" ammo types (e.g.
                // scrap metal has "components") that actually is not
                // used as ammo, so we consider them as non-ammo.
                const bool ammoish1 =
                    !a1.empty() && a1 != "components" && a1 != "none" && a1 != "NULL";
                const bool ammoish2 =
                    !a2.empty() && a2 != "components" && a2 != "none" && a2 != "NULL";
                if (ammoish1 != ammoish2) {
                    return ammoish1;
                } else if (ammoish1 && ammoish2) {
                    if (a1 == a2) {
                        // For items with the same ammo type, we sort:
                        // guns > tools > magazines > ammunition
                        if (d1.items.front()->is_gun() && !d2.items.front()->is_gun()) {
                            return true;
                        }
                        if (!d1.items.front()->is_gun() && d2.items.front()->is_gun()) {
                            return false;
                        }
                        if (d1.items.front()->is_tool() && !d2.items.front()->is_tool()) {
                            return true;
                        }
                        if (!d1.items.front()->is_tool() && d2.items.front()->is_tool()) {
                            return false;
                        }
                        if (d1.items.front()->is_magazine() && d2.items.front()->is_ammo()) {
                            return true;
                        }
                        if (d2.items.front()->is_magazine() && d1.items.front()->is_ammo()) {
                            return false;
                        }
                    }
                    return localized_compare(a1, a2);
                }
            } break;
            case SORTBY_SPOILAGE:
                if (d1.items.front()->spoilage_sort_order()
                    != d2.items.front()->spoilage_sort_order()) {
                    return d1.items.front()->spoilage_sort_order()
                         < d2.items.front()->spoilage_sort_order();
                }
                break;
            case SORTBY_PRICE:
                if (d1.items.front()->price(true) != d2.items.front()->price(true)) {
                    return d1.items.front()->price(true) > d2.items.front()->price(true);
                }
                break;
        }
        // secondary sort by name
        const std::string* n1;
        const std::string* n2;
        if (d1.name_without_prefix == d2.name_without_prefix) {
            // if names without prefix equal, compare full name
            n1 = &d1.name;
            n2 = &d2.name;
        } else {
            // else compare name without prefix
            n1 = &d1.name_without_prefix;
            n2 = &d2.name_without_prefix;
        }
        return localized_compare(*n1, *n2);
    }
};

void advanced_inventory::recalc_pane(side p) {
    auto& pane = panes[p];
    pane.recalc = false;
    pane.items.clear();
    // Add items from the source location or in case of all 9 surrounding squares,
    // add items from several locations.
    if (pane.get_area() == AIM_ALL) {
        auto& alls = squares[AIM_ALL];
        auto& there = panes[-p + 1];
        auto& other = squares[there.get_area()];
        alls.volume = 0_ml;
        alls.weight = 0_gram;
        for (auto& s : squares) {
            // All the surrounding squares, nothing else
            if (s.id < AIM_SOUTHWEST || s.id > AIM_NORTHEAST) { continue; }

            // To allow the user to transfer all items from all surrounding squares to
            // a specific square, filter out items that are already on that square.
            // e.g. left pane AIM_ALL, right pane AIM_NORTH. The user holds the
            // enter key down in the left square and moves all items to the other side.
            const bool same = other.is_same(s);

            // Deal with squares with ground + vehicle storage
            // Also handle the case when the other tile covers vehicle
            // or the ground below the vehicle.
            if (s.can_store_in_vehicle() && !(same && there.in_vehicle())) {
                pane.add_items_from_area(s, true);
                alls.volume += s.volume;
                alls.weight += s.weight;
            }

            // Add map items
            if (!same || there.in_vehicle()) {
                pane.add_items_from_area(s);
                alls.volume += s.volume;
                alls.weight += s.weight;
            }
        }
    } else {
        pane.add_items_from_area(squares[pane.get_area()]);
    }
    std::ranges::stable_sort(pane.items, advanced_inv_sorter(pane.sortby));
    pane.rebuild();
}

namespace {
enum aim_entry { ENTRY_START, ENTRY_VEHICLE, ENTRY_MAP };
}

bool advanced_inventory::move_all_items(std::optional<item_category_id> category) {
    auto& source = panes[src];
    auto& destination = panes[dest];
    auto& you = get_avatar();
    const bool nearby = source.get_area() == AIM_ALL;
    const bool continuing = is_processing();
    if (continuing) {
        category = save_state->move_category;
        if (!nearby || (destination.save_state->in_vehicle && !destination.in_vehicle())) {
            cancel_aim_processing();
            return false;
        }
    }
    const bool prompt = destination.get_area() == AIM_ALL;
    auto target = destination.get_area();
    if (!query_destination(target)) {
        cancel_aim_processing();
        return false;
    }
    const on_out_of_scope restore([&] {
        if (prompt) { destination.restore_area(); }
    });
    auto& storage = squares[target];
    if (target == AIM_WORN || target == AIM_CONTAINER || source.get_area() == AIM_CONTAINER) {
        popup(_("You must move these items individually."));
        cancel_aim_processing();
        return false;
    }
    const bool carried = source.get_area() == AIM_INVENTORY || source.get_area() == AIM_WORN;
    if (!nearby && storage.is_same(squares[source.get_area()])
        && destination.in_vehicle() == source.in_vehicle()) {
        return false;
    }

    // Use the filtered stacks, including children hidden by folded headings. Each stack
    // belongs to exactly one storage location, even on a tile with vehicle cargo.
    std::vector<const advanced_inv_listitem*> selected;
    units::volume volume = 0_ml;
    bool skipped_bucket = false;
    for (const auto& row : source.items) {
        if (category && row.cat->id != *category) { continue; }
        const auto& it = *row.items.front();
        if (it.made_of(LIQUID)) { continue; }
        if (source.get_area() == AIM_WORN && !you.can_takeoff(it).success()) { continue; }
        if (!carried && destination.in_vehicle() && it.is_bucket_nonempty()) {
            skipped_bucket = true;
            continue;
        }
        selected.push_back(&row);
        volume += row.volume;
    }
    if (!continuing && skipped_bucket) {
        add_msg(m_info, _("Skipping filled buckets to avoid spilling their contents."));
    }
    if (!continuing && selected.empty()) {
        popup(_("There are no items to be moved!"));
        return false;
    }
    const bool reopen = !get_option<bool>("CLOSE_ADV_INV");
    if (carried) {
        std::ranges::sort(selected, [&](const auto* a, const auto* b) {
            return source.get_area() == AIM_WORN ? a->idx > b->idx : a->idx < b->idx;
        });
        drop_locations dropped;
        drop_locations favorites;
        for (const auto* row : selected) {
            auto& it = *row->items.front();
            (it.is_favorite ? favorites : dropped)
                .emplace_back(it, it.count_by_charges() ? it.charges : row->stacks);
        }
        if (dropped.empty()) {
            if (!query_yn(_("Really drop all matching favorite items?"))) { return false; }
            dropped = std::move(favorites);
        }
        if (reopen) { do_return_entry(); }
        if (target == AIM_INVENTORY) {
            for (auto& entry : dropped) {
                if (!entry.loc || !you.takeoff(*entry.loc)
                    || (you.activity && !you.has_activity(ACT_ADV_INVENTORY))) {
                    break;
                }
            }
            return true;
        }
        you.assign_activity(std::make_unique<player_activity>(std::make_unique<drop_activity_actor>(
            you, dropped, !destination.in_vehicle(), storage.off)));
        return true;
    }
    if (!continuing && volume > storage.free_volume(destination.in_vehicle())
        && !query_yn(_("There isn't enough room. Move the matching items anyway?"))) {
        return false;
    }

    // Advance before yielding to an activity. Re-entry rebuilds the live stacks, never a
    // queue of item pointers. Cargo and ground have separate passes on each tile.
    if (nearby && !continuing) {
        save_state->move_category = category;
        save_state->aim_all_location = AIM_AROUND_BEGIN;
        save_state->re_enter_move_all = ENTRY_VEHICLE;
    }
    std::vector<item*> targets;
    do {
        const auto location =
            nearby ? static_cast<aim_location>(save_state->aim_all_location) : source.get_area();
        const bool cargo =
            nearby ? save_state->re_enter_move_all == ENTRY_VEHICLE : source.in_vehicle();
        if (nearby) {
            if (location > AIM_AROUND_END) {
                cancel_aim_processing();
                return !reopen;
            }
            save_state->re_enter_move_all = cargo ? ENTRY_MAP : ENTRY_VEHICLE;
            if (!cargo) { ++save_state->aim_all_location; }
        }
        for (const auto* row : selected) {
            if (row->area == location && row->from_vehicle == cargo) {
                targets.insert(targets.end(), row->items.begin(), row->items.end());
            }
        }
        if (targets.empty()) { continue; }
        std::vector<int> quantities(targets.size(), 0);
        if (nearby || reopen) { do_return_entry(); }
        if (target == AIM_INVENTORY) {
            you.assign_activity(
                std::make_unique<player_activity>(std::make_unique<pickup_activity_actor>(
                    pickup::optimize_pickup(targets, quantities),
                    cargo ? std::nullopt : std::optional<tripoint_bub_ms>(you.bub_pos()))));
        } else {
            you.assign_activity(
                std::make_unique<player_activity>(std::make_unique<move_items_activity_actor>(
                    targets, quantities, destination.in_vehicle(), storage.off)));
        }
        return true;
    } while (nearby);
    return false;
}

bool advanced_inventory::show_sort_menu(advanced_inventory_pane& pane) {
    uilist sm;
    sm.text = _("Sort by…");
    sm.addentry(SORTBY_NONE, true, 'u', _("Unsorted (recently added first)"));
    sm.addentry(SORTBY_NAME, true, 'n', get_sortname(SORTBY_NAME));
    sm.addentry(SORTBY_WEIGHT, true, 'w', get_sortname(SORTBY_WEIGHT));
    sm.addentry(SORTBY_VOLUME, true, 'v', get_sortname(SORTBY_VOLUME));
    sm.addentry(SORTBY_CHARGES, true, 'x', get_sortname(SORTBY_CHARGES));
    sm.addentry(SORTBY_CATEGORY, true, 'c', get_sortname(SORTBY_CATEGORY));
    sm.addentry(SORTBY_DAMAGE, true, 'd', get_sortname(SORTBY_DAMAGE));
    sm.addentry(SORTBY_AMMO, true, 'a', get_sortname(SORTBY_AMMO));
    sm.addentry(SORTBY_SPOILAGE, true, 's', get_sortname(SORTBY_SPOILAGE));
    sm.addentry(SORTBY_PRICE, true, 'b', get_sortname(SORTBY_PRICE));
    // Pre-select current sort.
    sm.selected = pane.sortby - SORTBY_NONE;
    // Calculate key and window variables, generate window,
    // and loop until we get a valid answer.
    sm.query();
    if (sm.ret < SORTBY_NONE) { return false; }
    pane.sortby = static_cast<advanced_inv_sortby>(sm.ret);
    return true;
}

input_context advanced_inventory::register_ctxt() const {
    input_context ctxt("ADVANCED_INVENTORY");
    ctxt.register_action("HELP_KEYBINDINGS");
    ctxt.register_action("QUIT");
    ctxt.register_action("HOME");
    ctxt.register_action("END");
    ctxt.register_action("UP");
    ctxt.register_action("DOWN");
    ctxt.register_action("LEFT");
    ctxt.register_action("RIGHT");
    ctxt.register_action("PAGE_DOWN");
    ctxt.register_action("PAGE_UP");
    ctxt.register_action("TOGGLE_TAB");
    ctxt.register_action("TOGGLE_VEH");
    ctxt.register_action("FILTER");
    ctxt.register_action("RESET_FILTER");
    ctxt.register_action("TOGGLE_FILTER_AUTORESET");
    ctxt.register_action("EXAMINE");
    ctxt.register_action("SORT");
    ctxt.register_action("TOGGLE_AUTO_PICKUP");
    ctxt.register_action("TOGGLE_FAVORITE");
    ctxt.register_action("MOVE_SINGLE_ITEM");
    ctxt.register_action("MOVE_VARIABLE_ITEM");
    ctxt.register_action("MOVE_ITEM_STACK");
    ctxt.register_action("MOVE_ALL_ITEMS");
    ctxt.register_action("ITEM_ACTIONS");
    ctxt.register_action("ITEMS_NW");
    ctxt.register_action("ITEMS_N");
    ctxt.register_action("ITEMS_NE");
    ctxt.register_action("ITEMS_W");
    ctxt.register_action("ITEMS_CE");
    ctxt.register_action("ITEMS_E");
    ctxt.register_action("ITEMS_SW");
    ctxt.register_action("ITEMS_S");
    ctxt.register_action("ITEMS_SE");
    ctxt.register_action("ITEMS_UP");
    ctxt.register_action("ITEMS_DOWN");
    ctxt.register_action("ITEMS_INVENTORY");
    ctxt.register_action("ITEMS_WORN");
    ctxt.register_action("ITEMS_AROUND");
    ctxt.register_action("ITEMS_DRAGGED_CONTAINER");
    ctxt.register_action("ITEMS_CONTAINER");

    ctxt.register_action("ITEMS_DEFAULT");
    ctxt.register_action("SAVE_DEFAULT");

    return ctxt;
}

void advanced_inventory::change_square(
    const aim_location changeSquare, advanced_inventory_pane& dpane,
    advanced_inventory_pane& spane) {
    if (panes[left].get_area() == changeSquare || panes[right].get_area() == changeSquare) {
        if (squares[changeSquare].can_store_in_vehicle() && changeSquare != AIM_DRAGGED) {
            // only deal with spane, as you can't _directly_ change dpane
            if (dpane.get_area() == changeSquare) {
                spane.set_area(squares[changeSquare], !dpane.in_vehicle());
                spane.recalc = true;
            } else if (spane.get_area() == dpane.get_area()) {
                // swap the `in_vehicle` element of each pane if "one in, one out"
                spane.set_area(squares[spane.get_area()], !spane.in_vehicle());
                dpane.set_area(squares[dpane.get_area()], !dpane.in_vehicle());
                recalc = true;
            }
        } else {
            swap_panes();
        }
        // we need to check the original area if we can place items in vehicle storage
    } else if (squares[changeSquare].canputitems(spane.get_cur_item_ptr())) {
        if (spane.get_area() == AIM_CONTAINER) { squares[AIM_CONTAINER].set_container(nullptr); }
        bool in_vehicle_cargo = false;
        if (changeSquare == AIM_CONTAINER) {
            if (!spane.get_cur_item_ptr()) { return; }
            squares[changeSquare].set_container(spane.get_cur_item_ptr());
        } else if (squares[changeSquare].can_store_in_vehicle()
                   && spane.get_area() != changeSquare) {
            if (changeSquare == AIM_DRAGGED) {
                in_vehicle_cargo = true;
            } else {
                // check item stacks in vehicle and map at said square
                auto sq = squares[changeSquare];
                auto map_stack = get_map().i_at(sq.pos);
                auto veh_stack = sq.veh->get_items(sq.vstor);
                // auto switch to vehicle storage if vehicle items are there, or neither are there
                if (!veh_stack.empty() || map_stack.empty()) { in_vehicle_cargo = true; }
            }
        }
        spane.set_area(squares[changeSquare], in_vehicle_cargo);
        spane.reset_view();
        if (dpane.get_area() == AIM_ALL) { dpane.recalc = true; }
    } else {
        popup(_("You can't put items there!"));
    }
}

void advanced_inventory::start_activity(
    const aim_location destarea, advanced_inv_listitem* sitem, int& amount_to_move,
    const bool from_vehicle, const bool to_vehicle) const {

    const bool by_charges = sitem->items.front()->count_by_charges();

    if (destarea == AIM_WORN) {
        get_avatar().assign_activity(ACT_WEAR);

        if (by_charges) {
            get_avatar().activity->targets.emplace_back(sitem->items.front());
            get_avatar().activity->values.push_back(amount_to_move);
        } else {
            for (std::list<item*>::iterator it = sitem->items.begin();
                 amount_to_move > 0 && it != sitem->items.end(); ++it) {
                get_avatar().activity->targets.emplace_back(*it);
                get_avatar().activity->values.push_back(0);
                --amount_to_move;
            }
        }
    } else {
        // Find target items and quantities thereof for the new activity
        std::vector<item*> target_items;
        std::vector<int> quantities;
        if (by_charges) {
            target_items.emplace_back(sitem->items.front());
            quantities.push_back(amount_to_move);
        } else {
            for (std::list<item*>::iterator it = sitem->items.begin();
                 amount_to_move > 0 && it != sitem->items.end(); ++it) {
                target_items.emplace_back(*it);
                quantities.push_back(0);
                --amount_to_move;
            }
        }

        if (destarea == AIM_INVENTORY) {
            std::vector<pickup::pick_drop_selection> targets =
                pickup::optimize_pickup(target_items, quantities);
            get_avatar().assign_activity(
                std::make_unique<player_activity>(std::make_unique<pickup_activity_actor>(
                    targets,
                    from_vehicle ? std::nullopt
                                 : std::optional<tripoint_bub_ms>(get_avatar().bub_pos()))));
        } else {
            // Stash the destination
            const tripoint_rel_ms relative_destination = squares[destarea].off;

            get_avatar().assign_activity(
                std::make_unique<player_activity>(std::make_unique<move_items_activity_actor>(
                    target_items, quantities, to_vehicle, relative_destination)));
        }
    }
}

bool advanced_inventory::action_move_item(
    advanced_inv_listitem* sitem, advanced_inventory_pane& dpane, const std::string& action) {
    bool exit = false;
    if (sitem == nullptr || !sitem->is_item_entry()) { return false; }
    aim_location destarea = dpane.get_area();
    aim_location srcarea = sitem->area;
    bool restore_area = destarea == AIM_ALL;
    if (!query_destination(destarea)) { return false; }
    // Not necessarily equivalent to spane.in_vehicle() if using AIM_ALL
    bool from_vehicle = sitem->from_vehicle;
    bool to_vehicle = dpane.in_vehicle();

    const on_out_of_scope restore([&] {
        if (restore_area) { dpane.restore_area(); }
    });
    if (squares[srcarea].is_same(squares[destarea]) && from_vehicle == to_vehicle) {
        popup(_("Source area is the same as destination (%s)."), squares[destarea].name);
        return false;
    }
    assert(!sitem->items.empty());
    // A pour is measured in charges of the contents, not items in the bottle stack.
    if (destarea == AIM_CONTAINER) {
        auto* container = squares[destarea].get_container();
        if (container
            && move_content(*sitem->items.front(), *container, action == "MOVE_VARIABLE_ITEM")) {
            get_avatar().inv_restack();
            recalc = true;
        }
        return false;
    }
    int amount_to_move = 0;
    if (!query_charges(destarea, *sitem, action, amount_to_move)) { return false; }
    // This makes sure that all item references in the advanced_inventory_pane::items vector
    // are recalculated, even when they might not have changed, but they could (e.g. items
    // taken from inventory, but unable to put into the cargo trunk go back into the inventory,
    // but are potentially at a different place).
    recalc = true;
    assert(amount_to_move > 0);
    if (srcarea == AIM_INVENTORY) {

        // make sure advanced inventory is reopened after activity completion.
        do_return_entry();

        if (destarea == AIM_WORN) {
            get_avatar().assign_activity(ACT_WEAR);

            get_avatar().activity->targets.emplace_back(sitem->items.front());
            get_avatar().activity->values.push_back(amount_to_move);
        } else {
            item* itm = &get_avatar().i_at(sitem->idx);

            drop_locations to_move = {drop_location(*itm, amount_to_move)};
            get_avatar().assign_activity(
                std::make_unique<player_activity>(std::make_unique<drop_activity_actor>(
                    get_avatar(), to_move, !to_vehicle, squares[destarea].off)));
        }
        // exit so that the activity can be carried out
        exit = true;

    } else if (srcarea == AIM_WORN) {

        // make sure advanced inventory is reopened after activity completion.
        do_return_entry();

        // worn items are never stacked, so this should check out
        assert(sitem->items.size() == 1);
        item* itm = sitem->items.front();
        ret_val<bool> takeoff_rv = get_avatar().can_takeoff(*itm);
        if (!takeoff_rv.success()) {
            add_msg(m_info, "%s", takeoff_rv.c_str());
        } else if (destarea == AIM_INVENTORY) {
            get_avatar().takeoff(*itm);
        } else {
            drop_locations to_move = {drop_location(*itm, amount_to_move)};
            get_avatar().assign_activity(
                std::make_unique<player_activity>(std::make_unique<drop_activity_actor>(
                    get_avatar(), to_move, !to_vehicle, squares[destarea].off)));
        }
        // exit so that the activity can be carried out
        exit = true;

    } else {
        // from map/vehicle: start ACT_PICKUP or ACT_MOVE_ITEMS as necessary
        // Make sure advanced inventory is reopened after activity completion.
        do_return_entry();
        start_activity(destarea, sitem, amount_to_move, from_vehicle, to_vehicle);

        // exit so that the activity can be carried out
        exit = true;
    }

    return exit;
}

void advanced_inventory::action_examine(
    advanced_inv_listitem* sitem, advanced_inventory_pane& spane) {
    const auto info_width = [this]() -> int { return w_width / 2; };
    const auto info_startx = [this]() -> int {
        return colstart + (src == advanced_inventory::side::left ? w_width / 2 : 0);
    };
    if (spane.get_area() == AIM_INVENTORY || spane.get_area() == AIM_WORN) {
        int idx =
            spane.get_area() == AIM_INVENTORY
                ? sitem->idx
                : player::worn_position_to_index(sitem->idx);
        item* loc = &get_avatar().i_at(idx);
        // Setup a "return to AIM" activity. If examining the item creates a new activity
        // (e.g. reading, reloading, activating), the new activity will be put on top of
        // "return to AIM". Once the new activity is finished, "return to AIM" comes back
        // (automatically, see player activity handling) and it re-opens the AIM.
        // If examining the item did not create a new activity, we have to remove
        // "return to AIM".
        do_return_entry();
        assert(get_avatar().has_activity(ACT_ADV_INVENTORY));

        examine_item_menu::run(
            *loc, info_startx, info_width,
            src == advanced_inventory::side::left
                ? examine_item_menu::menu_pos_t::left
                : examine_item_menu::menu_pos_t::right);
        if (!get_avatar().has_activity(ACT_ADV_INVENTORY)) {
            exit = true;
        } else {
            get_avatar().cancel_activity();
        }
        // Might have changed a stack (activated an item, repaired an item, etc.)
        if (spane.get_area() == AIM_INVENTORY) { get_avatar().inv_restack(); }
        recalc = true;
    }
}

namespace {
auto stack_label(const advanced_inv_listitem& row, int width) -> std::string {
    const auto& it = *row.items.front();
    auto name = it.display_name(row.stacks);
    const auto count = row.stacks > 1 ? string_format(" ×%d", row.stacks) : std::string{};
    if (utf8_width(remove_color_tags(name) + count) <= width) { return name + count; }
    auto suffix = count;
    if (it.is_favorite) { suffix += " *"; }
    if (it.count_by_charges()) {
        suffix += string_format(" (%d)", it.charges);
    } else if (it.is_container() && !it.is_container_empty()
               && it.contents.front().made_of(LIQUID)) {
        const auto& liquid = it.contents.front();
        suffix += string_format(
            " (%d/%d)", liquid.charges, liquid.charges_per_volume(it.get_container_capacity()));
    } else if (it.ammo_capacity() > 0) {
        suffix += string_format(" (%d/%d)", it.ammo_remaining(), it.ammo_capacity());
    }
    return trim_by_length(row.name, std::max(1, width - utf8_width(suffix))) + suffix;
}

auto transfer_hints(
    const input_context& ctxt, const catalogue::tree::node* node, bool inspecting, int width)
    -> std::vector<std::string> {
    std::vector<action_hint> hints;
    if (node && node->group) {
        hints.push_back(
            {"MOVE_SINGLE_ITEM",
             node->expanded ? to_translation("Collapse") : to_translation("Expand")});
        hints.push_back({"MOVE_ITEM_STACK", to_translation("Move category")});
    } else if (node) {
        hints.push_back({"MOVE_SINGLE_ITEM", to_translation("Move")});
        hints.push_back({"MOVE_ITEM_STACK", to_translation("Stack")});
        hints.push_back({"MOVE_VARIABLE_ITEM", to_translation("Amount")});
    }
    if (node && (node->group || width >= 90)) {
        hints.push_back({"MOVE_ALL_ITEMS", to_translation("Move all")});
    }
    if (width >= 90 || !node || node->group) {
        hints.push_back({"TOGGLE_TAB", to_translation("Side")});
    }
    hints.push_back({"FILTER", to_translation("Filter")});
    if (inspecting || (node && !node->group)) {
        hints.push_back(
            {"EXAMINE", inspecting ? to_translation("Close") : to_translation("Inspect")});
    }
    hints.push_back({"HELP_KEYBINDINGS", to_translation("Help")});
    // Keep help reachable on short lines and with longer localized key names.
    while (hints.size() > 1 && format_action_hints(ctxt, hints, width).size() > 1) {
        hints.erase(hints.end() - 2);
    }
    return format_action_hints(ctxt, hints, width);
}
} // namespace

void advanced_inventory::draw_transfer(
    inventory_browser::browser_frame& browser, const input_context& ctxt, bool inspecting) {
    const auto& frame = browser.frame;
    if (!browser.layout) {
        menu_style::draw_unavailable(frame);
        return;
    }
    const auto& layout = *browser.layout;
    werase(frame);
    menu_style::draw_menu(frame, layout, _("TRANSFER"));
    const auto& you = get_avatar();
    const int center = layout.width / 2;
    const auto* current = panes[src].get_cur_item_ptr();
    const auto& target = squares[panes[dest].get_area()];
    const bool cargo = panes[dest].in_vehicle();
    const bool estimate =
        target.id != AIM_ALL && target.id != AIM_CONTAINER && target.id != AIM_WORN
        && target.canputitemsloc;
    const auto free = estimate ? target.free_volume(cargo) : 0_ml;
    const auto available_weight = you.weight_capacity() - you.weight_carried();
    const auto key = [&](aim_location loc) {
        for (const auto& square : squares) {
            if (screen_relative_location(square.id) == loc) {
                return ctxt.get_desc(square.actionname, 1);
            }
        }
        return std::string{};
    };
    const auto marks = [&](side p, const advanced_inv_area& tile) {
        const auto id = panes[p].get_area();
        if (id == AIM_ALL) { return p == src && current && current->area == tile.id; }
        return id == tile.id
            || (id == AIM_DRAGGED && squares[id].can_store_in_vehicle()
                && squares[id].is_same(tile));
    };
    for (int i = AIM_AROUND_BEGIN; i <= AIM_AROUND_END; ++i) {
        const auto& tile = squares[screen_relative_location(static_cast<aim_location>(i))];
        const bool vehicle = tile.can_store_in_vehicle();
        const bool empty = !tile.get_item_count() && (!vehicle || !tile.get_item_count(true));
        const bool from = marks(src, tile);
        const bool to = marks(dest, tile);
        const auto color =
            !tile.canputitemsloc ? c_red
            : from               ? h_white
            : to                 ? green_background(c_white)
            : empty              ? c_dark_gray
                                 : c_light_gray;
        const point pos(center - 6 + 4 * ((i - 1) % 3), layout.summary.y + 2 - (i - 1) / 3);
        const auto label = utf8_truncate(ctxt.get_desc(squares[i].actionname, 1), 1);
        mvwprintz(frame, pos, color, "%s%s%s", vehicle ? "<" : " ", label, vehicle ? ">" : " ");
        if (from && to) { mvwprintz(frame, pos + point(2, 0), green_background(c_white), ">"); }
        if (!tile.flags.empty()) { mvwprintz(frame, pos + point(3, 0), c_light_red, "!"); }
    }

    for (side p : {left, right}) {
        auto& pane = panes[p];
        const bool active = p == src;
        const auto& square = squares[pane.get_area()];
        const auto& bounds = layout.panes[p];
        const auto& area = bounds.content;
        const int x = p == left ? layout.summary.x : center + 7;
        const int edge = p == left ? center - 7 : layout.width - 2;
        const int width = edge - x;
        const int top = layout.summary.y;
        const auto line =
            [&](int y, const std::string& label, const std::string& value,
                nc_color color = c_white) {
                const int size = std::min(width, utf8_width(remove_color_tags(value)));
                if (width > size + 1) {
                    trim_and_print(frame, point(x, top + y), width - size - 1, c_light_gray, label);
                }
                if (size) {
                    trim_and_print(frame, point(edge - size, top + y), size, color, value);
                }
            };
        const bool storage = square.id >= AIM_SOUTHWEST && square.id <= AIM_DRAGGED;
        const bool vehicle = pane.in_vehicle();
        const auto title =
            vehicle ? square.veh->name
            : storage && square.id != AIM_DRAGGED
                ? _("Ground")
                : square.name;
        auto location = "[" + key(square.id) + "]";
        if (square.id == AIM_DRAGGED && vehicle) {
            location += _(" Dragged");
        } else if (storage && square.id != AIM_DRAGGED) {
            location +=
                " " + (width < 40 && square.id != AIM_CENTER ? square.shortname : square.name);
        }
        if (vehicle && square.id != AIM_DRAGGED) { location += _(" · Cargo"); }
        line(0, "", location, c_light_gray);
        const int space = width - utf8_width(location) - 1;
        if (space > 0) {
            trim_and_print(frame, point(x, top), space, active ? c_light_blue : c_light_green,
                           (active ? std::string(_("FROM ")) : std::string(_("TO "))) + title);
        }
        if (square.id == AIM_ALL) {
            line(1, _("Total"),
                 string_format("%.2f %s   %s %s", convert_weight(square.weight), weight_units(),
                               format_volume(square.volume), volume_units_abbr()));
            const auto* row = pane.get_cur_item_ptr();
            if (const auto* group = pane.tree.focused(); group && group->group) {
                row = &pane.items[group->entry];
                for (const auto& member : pane.items) {
                    if (member.cat == row->cat
                        && (row->area != member.area || row->from_vehicle != member.from_vehicle)) {
                        row = nullptr;
                        break;
                    }
                }
            }
            if (row) {
                const auto& origin = squares[row->area];
                const auto description =
                    row->from_vehicle
                        ? _("Cargo · ") + origin.veh->name
                        : _("Ground · ") + origin.desc[0];
                line(2, _("Origin"),
                     (width < 40 && origin.id != AIM_CENTER ? origin.shortname : origin.name)
                         + " · " + description,
                     c_light_blue);
            } else if (pane.tree.rows()) {
                line(2, _("Origin"), _("Multiple locations"), c_light_gray);
            }
        } else if (square.id == AIM_INVENTORY || square.id == AIM_WORN) {
            const auto gauge = [&](int y, const std::string& label, double used, double capacity,
                                   const std::string& unit) {
                const auto value = string_format("%.2f / %.2f %s", used, capacity, unit);
                line(y, label, value, used > capacity ? c_yellow : c_white);
                const int start = x + utf8_width(label) + 2;
                const int cells = std::min(14, edge - utf8_width(value) - start - 2);
                if (cells >= 6) {
                    for (int j = 0; j < cells; ++j) {
                        mvwprintz(frame, point(start + j, top + y),
                                  j * capacity < used * cells ? c_light_green : c_dark_gray, "━");
                    }
                }
            };
            gauge(1, _("Weight"), convert_weight(you.weight_carried()),
                  convert_weight(you.weight_capacity()), weight_units());
            gauge(2, _("Volume"), convert_volume(to_milliliter(you.volume_carried())),
                  convert_volume(to_milliliter(you.volume_capacity())), volume_units_abbr());
        } else if (storage && square.canputitemsloc) {
            const auto max =
                vehicle ? square.veh->max_volume(square.vstor) : get_map().max_volume(square.pos);
            const auto used =
                vehicle ? square.veh->stored_volume(square.vstor)
                        : get_map().stored_volume(square.pos);
            const auto remaining = square.free_volume(vehicle);
            line(1, _("Volume"),
                 string_format(
                     "%s / %s %s", format_volume(used), format_volume(max), volume_units_abbr()));
            line(2, square.flags.empty() ? _("Available") : square.flags,
                 format_volume(remaining) + " " + volume_units_abbr(),
                 remaining < max / 10 ? c_yellow : c_light_gray);
        } else {
            line(1, "", square.desc[0]);
        }

        if (inspecting && !active && current) { continue; }
        const int col = area.width >= 46 ? 9 : 7;
        const int names = area.width - 2 * col;
        const auto column = [&](int y, int end, const std::string& value, nc_color color) {
            trim_and_print(
                frame, point(end - std::min(col, utf8_width(value)), y), col, color, value);
        };
        const int end = area.x + area.width;
        std::string heading =
            pane.sortby == SORTBY_CATEGORY ? _("Item") : get_sortname(pane.sortby);
        if (!pane.filter.empty()) { heading += " /" + pane.filter; }
        trim_and_print(frame, menu_style::origin(area), names, c_light_gray, heading);
        column(area.y, end - col, weight_units(), c_light_gray);
        column(area.y, end, volume_units_abbr(), c_light_gray);
        const int page = browser.page;
        pane.tree.scroll_to_focus(pane.view.offset, page);
        const int offset = pane.view.offset;
        if (!pane.tree.rows()) {
            const bool unavailable = !square.canputitemsloc;
            trim_and_print(
                frame, point(area.x, area.y + 1), area.width,
                unavailable ? c_light_red : c_dark_gray,
                unavailable ? _("Unavailable")
                : pane.filter.empty()
                    ? _("Empty")
                    : _("No matches"));
        }
        for (int i = offset; i < std::min(offset + page, pane.tree.rows()); ++i) {
            const auto& node = pane.tree.at(i);
            const int y = area.y + 1 + i - offset;
            const bool focused = active && i == pane.tree.selected();
            const auto normal = focused ? h_white : c_light_gray;
            if (focused) {
                mvwprintz(frame, point(area.x, y), h_white, std::string(area.width, ' '));
            }
            units::mass mass = 0_gram;
            units::volume volume = 0_ml;
            bool any_fit = false;
            bool limited = false;
            const auto add = [&](const advanced_inv_listitem& row) {
                mass += row.weight;
                volume += row.volume;
                if (active && estimate) {
                    const auto& it = *row.items.front();
                    const int room = target.room_for(it, cargo, free);
                    any_fit |= room > 0;
                    limited |= room < (it.count_by_charges() ? it.charges : row.stacks);
                }
            };
            if (node.group) {
                trim_and_print(frame, point(area.x, y), names, focused ? h_white : c_light_cyan,
                               node.heading(names));
                if (!focused && node.expanded) { continue; }
                for (const auto& row : pane.items) {
                    if (row.cat == pane.items[node.entry].cat) { add(row); }
                }
            } else {
                const auto& row = pane.items[node.entry];
                add(row);
                const auto label = stack_label(row, names - 2);
                if (row.autopickup) { mvwprintz(frame, point(area.x, y), c_magenta, "+"); }
                trim_and_print(
                    frame, point(area.x + 2, y), names - 2,
                    focused  ? h_white
                    : active ? row.items.front()->color_in_inventory()
                             : c_light_gray,
                    focused ? remove_color_tags(label) : label);
            }
            const bool heavy =
                active && target.id == AIM_INVENTORY && square.id != AIM_WORN
                && mass > available_weight && !you.has_trait(trait_DEBUG_STORAGE);
            const bool tight = active && estimate && (limited || volume > free);
            const auto warning = [&](nc_color color) { return focused ? hilite(color) : color; };
            const double weight = convert_weight(mass);
            const int precision = weight >= 10000 ? 0 : weight >= 1000 ? 1 : 2;
            const auto weight_text = string_format("%.*f", precision, weight);
            const auto volume_text = format_volume(volume);
            const auto marked = [&](const std::string& value, const std::string& marker) {
                if (marker.empty()) { return value; }
                return marker + (utf8_width(value) + 2 < col ? " " : "") + value;
            };
            column(y, end - col, marked(weight_text, heavy ? "!" : ""),
                   heavy ? warning(c_yellow) : normal);
            column(y, end, marked(volume_text, tight ? (any_fit ? "~" : "×") : ""),
                   tight ? warning(any_fit ? c_yellow : c_light_red) : normal);
        }
        if (pane.tree.rows() > page) {
            scrollbar()
                .offset_x(bounds.scrollbar.x)
                .offset_y(area.y + 1)
                .content_size(pane.tree.rows())
                .viewport_pos(offset)
                .viewport_size(page)
                .apply(frame);
        }
    }
    draw_action_hints(
        frame, menu_style::origin(layout.footer),
        transfer_hints(ctxt, panes[src].tree.focused(), inspecting, layout.footer.width), 1);
    wnoutrefresh(frame);
    if (inspecting && current) {
        browser.inspect(*current->items.front());
        wnoutrefresh(browser.info);
    }
}

void advanced_inventory::display() {
    init();
    get_avatar().inv_restack();
    input_context ctxt{register_ctxt()};
    inventory_browser::browser_frame browser;
    bool inspecting = false;
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& adaptor) {
        auto& panels = panel_manager::get_manager();
        w_width =
            get_option<bool>("AIM_WIDTH")
                ? TERMX
                : std::min(
                      TERMX,
                      std::max(120,
                               TERMX - 2 * (panels.get_width_right() + panels.get_width_left())));
        colstart = (TERMX - w_width) / 2;
        // Both panes are transfer targets. Inventory's narrower inspector layout doesn't apply.
        browser.layout = menu_style::calculate_menu_layout(
            {.width = w_width,
             .height = TERMY,
             .summary_rows = 3,
             .footer_rows = 1,
             .min_content_rows = 2,
             .panes = {{50, 26}, {50, 26}}});
        browser.frame = catacurses::newwin(TERMY, w_width, point(colstart, 0));
        if (browser.layout) {
            const auto& area = browser.layout->panes[dest].interior;
            browser.page = area.height - 1;
            browser.info = catacurses::
                newwin(area.height, area.width, point(colstart, 0) + menu_style::origin(area));
        }
        adaptor.position_from_window(browser.frame);
    });
    ui.mark_resize();
    ui.on_redraw([&](const ui_adaptor&) { draw_transfer(browser, ctxt, inspecting); });
    while (!exit) {
        if (get_avatar().moves < 0) {
            do_return_entry();
            return;
        }
        if (recalc) {
            browser.inspected = nullptr;
            browser.details.reset();
            game_ui::invalidate_main_ui_adaptor();
        }
        // A grabbed cargo part can also be addressed by its tile key. Keep the tile
        // on the ground even when reopening automatically prefers occupied cargo.
        if (panes[left].in_vehicle() && panes[right].in_vehicle()
            && squares[panes[left].get_area()].is_same(squares[panes[right].get_area()])) {
            auto& ground = panes[panes[left].get_area() == AIM_DRAGGED ? right : left];
            ground.set_area(squares[ground.get_area()], false);
            ground.reset_view();
        }
        for (side p : {left, right}) {
            if (recalc || panes[p].recalc) { recalc_pane(p); }
        }
        recalc = false;
        auto& spane = panes[src];
        auto& dpane = panes[dest];
        auto* sitem = spane.get_cur_item_ptr();
        const auto* node = spane.tree.focused();
        aim_location changeSquare = NUM_AIM_LOCATIONS;
        if (is_processing()) {
            exit = move_all_items();
            recalc = true;
            continue;
        }
        ui.invalidate_ui();
        ui_manager::redraw_invalidated();
        const auto action = ctxt.handle_input();
        if (!browser.layout && action != "QUIT") { continue; }
        if (action == "ITEMS_DEFAULT") {
            for (side cside : {left, right}) {
                auto& pane = panes[cside];
                int i_location =
                    cside == left ? save_state->saved_area : save_state->saved_area_right;
                aim_location location = static_cast<aim_location>(i_location);
                pane.reset_view();
                pane.set_area(squares[location], location == AIM_DRAGGED);
            }
        } else if (action == "SAVE_DEFAULT") {
            save_state->saved_area = panes[left].get_area();
            save_state->saved_area_right = panes[right].get_area();
            popup(_("Default layout was saved."));
        } else if (get_square(action, changeSquare)) {
            change_square(changeSquare, dpane, spane);
        } else if (action == "TOGGLE_FAVORITE") {
            if (sitem == nullptr || !sitem->is_item_entry()) { continue; }
            for (auto* item : sitem->items) { item->set_favorite(!item->is_favorite); }
            // In case we've merged faved and unfaved items
            recalc = true;
        } else if (action == "MOVE_SINGLE_ITEM" || action == "MOVE_VARIABLE_ITEM"
                   || action == "MOVE_ITEM_STACK") {
            if (node && node->group) {
                if (action == "MOVE_SINGLE_ITEM") {
                    spane.toggle_group();
                } else if (action == "MOVE_ITEM_STACK") {
                    exit = move_all_items(spane.items[node->entry].cat->id);
                    recalc = true;
                }
            } else {
                exit = action_move_item(sitem, dpane, action);
            }
        } else if (action == "MOVE_ALL_ITEMS") {
            exit = move_all_items();
            recalc = true;
        } else if (action == "SORT") {
            if (show_sort_menu(spane)) { recalc = true; }
        } else if (action == "FILTER") {
            string_input_popup popup;
            popup.title(_("Filter items"))
                .identifier("adv_inv")
                .max_length(256)
                .text(spane.filter)
                .description(item_filter_rules_text(item_filter_type::FILTER));
            const auto query = popup.query_string();
            if (popup.confirmed()) { spane.set_filter(query); }
        } else if (action == "RESET_FILTER") {
            spane.set_filter("");
        } else if (action == "TOGGLE_FILTER_AUTORESET") {
            get_options().get_option("AIM_AUTORESET_FILTER").setNext();
            get_options().save();
        } else if (action == "TOGGLE_AUTO_PICKUP") {
            if (sitem == nullptr || !sitem->is_item_entry()) { continue; }
            if (sitem->autopickup) {
                get_auto_pickup().remove_rule(sitem->items.front());
                sitem->autopickup = false;
            } else {
                get_auto_pickup().add_rule(sitem->items.front());
                sitem->autopickup = true;
            }
            recalc = true;
        } else if (action == "EXAMINE") {
            if (inspecting || sitem) { inspecting = !inspecting; }
        } else if (action == "ITEM_ACTIONS" && sitem) {
            action_examine(sitem, spane);
        } else if (action == "QUIT" && inspecting) {
            inspecting = false;
        } else if (action == "QUIT") {
            exit = true;
            if (get_option<bool>("AIM_AUTORESET_FILTER")) {
                // reset both filters
                spane.set_filter("");
                dpane.set_filter("");
            }
        } else if (action == "LEFT" || action == "RIGHT" || action == "TOGGLE_TAB") {
            src = action == "LEFT" ? left : action == "RIGHT" ? right : dest;
            dest = src == left ? right : left;
            inspecting = false;
            ui.mark_resize();
        } else if (inspecting && sitem && (action == "PAGE_DOWN" || action == "PAGE_UP")) {
            browser.scroll_details(action == "PAGE_DOWN" ? "TEXT_SCROLL_DOWN" : "TEXT_SCROLL_UP");
        } else if (spane.tree.navigate(action, browser.page, [](const auto&) {})) {
            continue;
        } else if (action == "TOGGLE_VEH") {
            if (squares[spane.get_area()].can_store_in_vehicle()) {
                // swap the panes if going vehicle will show the same tile
                if (squares[spane.get_area()].is_same(squares[dpane.get_area()])
                    && spane.in_vehicle() != dpane.in_vehicle()) {
                    swap_panes();
                    // disallow for dragged vehicles
                } else if (spane.get_area() != AIM_DRAGGED) {
                    // Toggle between vehicle and ground
                    spane.set_area(squares[spane.get_area()], !spane.in_vehicle());
                    spane.reset_view();
                    if (dpane.get_area() == AIM_ALL) { dpane.recalc = true; }
                }
            } else {
                popup(_("No vehicle storage space there!"));
            }
        }
    }
}

class query_destination_callback: public uilist_callback {
private:
    advanced_inventory& _adv_inv;
    // Render a fancy ASCII grid at the left of the menu.
    void draw_squares(const uilist* menu);

public:
    query_destination_callback(advanced_inventory& adv_inv): _adv_inv(adv_inv) {}
    void refresh(uilist* menu) override { draw_squares(menu); }
};

void query_destination_callback::draw_squares(const uilist* menu) {
    assert(menu->entries.size() >= 9);
    int sel = 0;
    if (menu->selected >= 0 && static_cast<size_t>(menu->selected) < menu->entries.size()) {
        sel = _adv_inv.screen_relative_location(static_cast<aim_location>(menu->selected + 1));
    }
    for (int i = 1; i < 10; i++) {
        aim_location loc = _adv_inv.screen_relative_location(static_cast<aim_location>(i));
        std::string key = _adv_inv.get_location_key(loc);
        advanced_inv_area& square = _adv_inv.get_one_square(loc);
        bool in_vehicle = square.can_store_in_vehicle();
        const char* bracket = in_vehicle ? "<>" : "[]";
        // always show storage option for vehicle storage, if applicable
        bool canputitems = menu->entries[i - 1].enabled && square.canputitems();
        nc_color bcolor = canputitems ? sel == loc ? h_white : c_light_gray : c_dark_gray;
        nc_color kcolor = canputitems ? sel == loc ? h_white : c_light_gray : c_dark_gray;
        const point p(1 + 3 * ((i - 1) % 3), 8 - (i - 1) / 3);
        mvwprintz(menu->window, p, bcolor, "%c", bracket[0]);
        wprintz(menu->window, kcolor, "%s", key);
        wprintz(menu->window, bcolor, "%c", bracket[1]);
    }
    wnoutrefresh(menu->window);
}

bool advanced_inventory::query_destination(aim_location& def) {
    if (def != AIM_ALL) {
        if (squares[def].canputitems()) { return true; }
        popup(_("You can't put items there!"));
        return false;
    }

    uilist menu;
    menu.text = _("Select destination");
    /* free space for the squares */
    menu.pad_left_setup = 9;
    query_destination_callback cb(*this);
    menu.callback = &cb;

    {
        std::vector<aim_location> ordered_locs;
        static_assert(AIM_NORTHEAST - AIM_SOUTHWEST == 8,
                      "Expected 9 contiguous directions in the aim_location enum");
        for (int i = AIM_SOUTHWEST; i <= AIM_NORTHEAST; i++) {
            ordered_locs.push_back(screen_relative_location(static_cast<aim_location>(i)));
        }
        for (auto& ordered_loc : ordered_locs) {
            auto& s = squares[ordered_loc];
            const int size = s.get_item_count(s.can_store_in_vehicle());
            const int limit =
                s.can_store_in_vehicle() ? MAX_ITEM_IN_VEHICLE_STORAGE : MAX_ITEM_IN_SQUARE;
            std::string prefix = string_format("%2d/%d", size, limit);
            if (size >= limit) { prefix += _(" (FULL)"); }
            if (ordered_loc == save_state->last_popup_dest) { menu.selected = menu.entries.size(); }
            const auto key = get_location_key(ordered_loc);
            menu.addentry(
                ordered_loc, s.canputitems() && s.id != panes[src].get_area(),
                key.empty() ? 0 : key.front(),
                prefix + " " + s.name + " " + (s.veh != nullptr ? s.veh->name : ""));
        }
    }

    menu.query();
    if (menu.ret >= AIM_SOUTHWEST && menu.ret <= AIM_NORTHEAST) {
        assert(squares[menu.ret].canputitems());
        def = static_cast<aim_location>(menu.ret);
        // we have to set the destination pane so that move actions will target it
        // we can use restore_area later to undo this
        panes[dest].set_area(squares[def], true);
        save_state->last_popup_dest = menu.ret;
        return true;
    }
    return false;
}

bool advanced_inventory::move_content(item& src_container, item& dest_container, bool ask_amount) {
    if (&src_container == &dest_container) {
        popup(_("Select a different container to pour from."));
        return false;
    }
    if (!src_container.is_container()) {
        popup(_("Source must be container."));
        return false;
    }
    if (src_container.is_container_empty()) {
        popup(_("Source container is empty."));
        return false;
    }

    item& src_contents = src_container.contents.front();

    if (!src_contents.made_of(LIQUID)) {
        popup(_("You can unload only liquids into target container."));
        return false;
    }

    std::string err;
    // TODO: Allow buckets here, but require them to be on the ground or wielded
    const int capacity =
        dest_container.get_remaining_capacity_for_liquid(src_contents, false, &err);
    if (!err.empty()) {
        popup(err);
        return false;
    }
    int amount = std::min(capacity, src_contents.charges);
    if (amount <= 0) { return false; }
    if (ask_amount) {
        const auto title = string_format(
            _("How many charges of %s? (1–%d, 0 to cancel)"), src_contents.tname(), amount);
        const int requested =
            string_input_popup().title(title).width(20).only_digits(true).query_int();
        if (requested <= 0) { return false; }
        amount = std::min(amount, requested);
    }
    if (src_container.is_non_resealable_container() && src_contents.charges > amount) {
        popup(_("You can't partially unload liquids from an unsealable container."));
        return false;
    }
    dest_container.fill_with(src_contents.split(amount), amount);
    src_container.on_contents_changed();

    uistate.adv_inv_container_content_type = dest_container.contents.front().typeId();

    return true;
}

bool advanced_inventory::query_charges(
    aim_location destarea, const advanced_inv_listitem& sitem, const std::string& action,
    int& amount) {
    // should be a specific location instead
    assert(destarea != AIM_ALL);
    // valid item is obviously required
    assert(!sitem.items.empty());
    const item& it = *sitem.items.front();
    advanced_inv_area& p = squares[destarea];
    const bool by_charges = it.count_by_charges();
    // default to move all, unless if being equipped
    const int input_amount =
        by_charges ? it.charges
        : action == "MOVE_SINGLE_ITEM"
            ? 1
            : sitem.stacks;
    // there has to be something to begin with
    assert(input_amount > 0);
    amount = input_amount;

    // Includes moving from/to inventory and around on the map.
    if (it.made_of(LIQUID)) {
        popup(_("You can't pick up a liquid."));
        return false;
    }

    if (destarea != AIM_WORN) {
        amount = std::
            min(amount,
                p.room_for(it, panes[dest].in_vehicle(), p.free_volume(panes[dest].in_vehicle())));
        if (amount <= 0) {
            popup(_("Destination area is full.  Remove some items first."));
            return false;
        }
    }
    // Inventory has a weight capacity, map and vehicle don't have that
    if (destarea == AIM_INVENTORY || destarea == AIM_WORN) {
        const units::mass unitweight = it.weight() / (by_charges ? it.charges : 1);
        const units::mass max_weight =
            get_avatar().has_trait(trait_DEBUG_STORAGE)
                ? units::mass_max
                : get_avatar().weight_capacity() * 4 - get_avatar().weight_carried();
        if (unitweight > 0_gram && unitweight * amount > max_weight) {
            const int weightmax = max_weight / unitweight;
            if (weightmax <= 0) {
                popup(_("This is too heavy!"));
                return false;
            }
            amount = std::min(weightmax, amount);
        }
    }
    // handle how many of armor type we can equip (max of 2 per type)
    if (destarea == AIM_WORN) {
        const auto& id = sitem.items.front()->typeId();
        // how many slots are available for the item?
        const int slots_available = MAX_WORN_PER_TYPE - get_avatar().amount_worn(id);
        // base the amount to equip on amount of slots available
        amount = std::min(slots_available, amount);
    }
    // Now we have the final amount. Query if requested or limited room left.
    if (action == "MOVE_VARIABLE_ITEM" || amount < input_amount) {
        const int count = by_charges ? it.charges : sitem.stacks;
        const char* msg = nullptr;
        std::string popupmsg;
        if (amount >= input_amount) {
            msg = _("How many do you want to move?  [Have %d] (0 to cancel)");
            popupmsg = string_format(msg, count);
        } else {
            msg = _("Destination can only hold %d!  Move how many?  [Have %d] (0 to cancel)");
            popupmsg = string_format(msg, amount, count);
        }
        // At this point amount contains the maximal amount that the destination can hold.
        const int possible_max = std::min(input_amount, amount);
        if (amount <= 0) {
            popup(_("The destination is already full!"));
        } else {
            amount = string_input_popup().title(popupmsg).width(20).only_digits(true).query_int();
        }
        if (amount <= 0) { return false; }
        if (amount > possible_max) { amount = possible_max; }
    }
    return true;
}

void advanced_inventory::swap_panes() {
    // Switch left and right pane.
    std::swap(panes[left], panes[right]);
    // Switch save states
    std::swap(panes[left].save_state, panes[right].save_state);
    // Recalculation required for weight & volume
    recalc = true;
}

void advanced_inventory::do_return_entry() {
    // only save pane settings
    save_settings(true);
    get_avatar().assign_activity(ACT_ADV_INVENTORY);
    get_avatar().activity->auto_resume = true;
    save_state->exit_code = exit_re_entry;
}

bool advanced_inventory::is_processing() const {
    return save_state->re_enter_move_all != ENTRY_START;
}

void cancel_aim_processing() {
    auto& state = uistate.transfer_save;
    state.re_enter_move_all = ENTRY_START;
    state.aim_all_location = AIM_AROUND_BEGIN;
    state.move_category.reset();
}
