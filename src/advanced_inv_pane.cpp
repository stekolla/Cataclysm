#include "advanced_inv_pane.h"

#include "advanced_inv_area.h"
#include "avatar.h"
#include "inventory.h"
#include "item.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_search.h"
#include "make_static.h"
#include "map/map.h"
#include "options.h"
#include "player.h"
#include "string_formatter.h"
#include "uistate.h"
#include "units.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_part.h"

#include <algorithm>
#include <cassert>
#include <list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#    include <SDL3/SDL.h>
#endif
void advanced_inventory_pane::save_settings() {
    save_state->in_vehicle = in_vehicle();
    save_state->area_idx = get_area();
    remember();
    save_state->selected_idx = view.selected;
    save_state->view = view;
    save_state->before_filter = before_filter;
    save_state->filter = filter;
    save_state->sort_idx = sortby;
}

void advanced_inventory_pane::load_settings(
    int saved_area_idx, const std::array<advanced_inv_area, NUM_AIM_LOCATIONS>& squares,
    bool is_re_enter) {
    const int i_location =
        (get_option<bool>("OPEN_DEFAULT_ADV_INV") && !is_re_enter)
            ? saved_area_idx
            : save_state->area_idx;
    const aim_location location = static_cast<aim_location>(i_location);
    const auto& square = squares[location];
    const bool auto_cargo =
        square.can_store_in_vehicle()
        && (square.get_item_count(true) > 0 || square.get_item_count() == 0);
    set_area(square,
             location == AIM_DRAGGED || (is_re_enter ? save_state->in_vehicle : auto_cargo));
    sortby = static_cast<advanced_inv_sortby>(save_state->sort_idx);
    if (location == save_state->area_idx) {
        view = save_state->view;
        view.selected = std::max(0, save_state->selected_idx);
        before_filter = save_state->before_filter;
    }
    filter = save_state->filter;
}

bool advanced_inventory_pane::is_filtered(const item& it) const {
    if (it.has_flag(STATIC(flag_id("HIDDEN_ITEM")))) { return true; }
    if (filter.empty()) { return false; }

    if (!matches) { matches = item_filter_from_string(filter); }
    return !matches(it);
}

void advanced_inventory_pane::add_items_from_area(
    advanced_inv_area& square, bool vehicle_override) {
    assert(square.id != AIM_ALL);
    square.volume = 0_ml;
    square.weight = 0_gram;
    if (!square.canputitems()) { return; }
    map& m = get_map();
    avatar& u = get_avatar();
    // Existing items are *not* cleared on purpose, this might be called
    // several times in case all surrounding squares are to be shown.
    if (square.id == AIM_INVENTORY) {
        const_invslice stacks = u.inv_const_slice();
        for (size_t x = 0; x < stacks.size(); ++x) {
            std::list<item*> item_pointers;
            for (item* const& i : *stacks[x]) { item_pointers.push_back(i); }
            advanced_inv_listitem it(item_pointers, x, square.id, false);
            if (is_filtered(*it.items.front())) { continue; }
            square.volume += it.volume;
            square.weight += it.weight;
            items.push_back(std::move(it));
        }
    } else if (square.id == AIM_WORN) {
        auto iter = u.worn.begin();
        for (size_t i = 0; i < u.worn.size(); ++i, ++iter) {
            advanced_inv_listitem it(*iter, i, 1, square.id, false);
            if (is_filtered(*it.items.front())) { continue; }
            square.volume += it.volume;
            square.weight += it.weight;
            items.push_back(std::move(it));
        }
    } else if (square.id == AIM_CONTAINER) {
        item* cont = square.get_container(in_vehicle());
        if (cont != nullptr) {
            if (!cont->is_container_empty()) {
                // filtering does not make sense for liquid in container
                item* it = &square.get_container(in_vehicle())->contents.front();
                advanced_inv_listitem ait(it, 0, 1, square.id, in_vehicle());
                square.volume += ait.volume;
                square.weight += ait.weight;
                items.push_back(std::move(ait));
            }
            square.desc[0] = cont->tname(1, false);
        }
    } else {
        bool is_in_vehicle = square.can_store_in_vehicle() && (in_vehicle() || vehicle_override);
        const advanced_inv_area::itemstack& stacks =
            is_in_vehicle
                ? square.i_stacked(square.veh->get_items(square.vstor))
                : square.i_stacked(m.i_at(square.pos));

        for (size_t x = 0; x < stacks.size(); ++x) {
            advanced_inv_listitem it(stacks[x], x, square.id, is_in_vehicle);
            if (is_filtered(*it.items.front())) { continue; }
            square.volume += it.volume;
            square.weight += it.weight;
            items.push_back(std::move(it));
        }
    }
}


void advanced_inventory_pane::remember() {
    if (!tree.rows()) { return; }
    view.selected = tree.selected();
    view.order.clear();
    for (int i = 0; i < tree.rows(); ++i) { view.order.push_back(tree.at(i).id); }
}

void advanced_inventory_pane::reset_view() {
    tree.clear();
    view = {};
    before_filter.reset();
    recalc = true;
}

void advanced_inventory_pane::rebuild() {
    remember();
    tree.clear();
    std::map<std::string, int> occurrences;
    std::set<std::string> visible;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const auto& row = items[i];
        const auto& it = *row.items.front();
        int parent = -1;
        bool folded = false;
        if (sortby == SORTBY_CATEGORY) {
            const auto group = "group/" + row.cat->id.str();
            parent = tree.add_group(group, row.cat->name(), -1, i);
            visible.insert(group);
            folded = view.folded.contains(group);
        }
        // A partial transfer changes the quantity. Keep it out of the bookmark.
        const auto key = string_format(
            "item/%d/%d/%s/%d/%d/%s", static_cast<int>(row.area),
            static_cast<int>(row.from_vehicle), row.id.str(), it.damage(),
            it.count_by_charges() ? 0 : it.ammo_remaining(), row.name_without_prefix);
        const auto id = key + "/" + std::to_string(occurrences[key]++);
        tree.add_entry(id, i, parent);
        if (!folded) { visible.insert(id); }
    }
    // Prefer the same row, then the next surviving stack, then the previous stack.
    std::string focus;
    const auto consider = [&](int i) {
        const auto& id = view.order[i];
        if (i != view.selected && id.starts_with("group/")) { return; }
        if (visible.contains(id)) { focus = id; }
    };
    const int count = view.order.size();
    for (int i = view.selected; i < count && focus.empty(); ++i) { consider(i); }
    for (int i = std::min(view.selected, count) - 1; i >= 0 && focus.empty(); --i) { consider(i); }
    const auto refresh = [&](const std::string& id) {
        tree.refresh(
            id, [&](const auto& node) { return !view.folded.contains(node.id); },
            [](int index) { return std::to_string(index); });
    };
    refresh(focus);
    if (focus.empty() && tree.rows()) {
        int target = std::clamp(view.selected, 0, tree.rows() - 1);
        if (target == 0 && tree.at(0).expanded) { ++target; }
        if (target != tree.selected()) { refresh(tree.at(target).id); }
    }
}

void advanced_inventory_pane::toggle_group() {
    const auto* node = tree.focused();
    if (!node || !node->group) { return; }
    if (node->expanded) {
        view.folded.insert(node->id);
    } else {
        view.folded.erase(node->id);
    }
    rebuild();
}

advanced_inv_listitem* advanced_inventory_pane::get_cur_item_ptr() {
    const auto* node = tree.focused();
    return !node || node->group ? nullptr : &items[node->entry];
}

void advanced_inventory_pane::set_filter(const std::string& new_filter) {
    if (filter == new_filter) { return; }
    remember();
    if (filter.empty()) { before_filter = view; }
    tree.clear();
    view = {};
    if (new_filter.empty() && before_filter) {
        view = std::move(*before_filter);
        before_filter.reset();
    }
    filter = new_filter;
    matches = {};
    recalc = true;
}
