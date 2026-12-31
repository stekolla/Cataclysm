#pragma once

#include "advanced_inv_area.h"
#include "advanced_inv_listitem.h"
#include "transfer_view.h"
#include "ui/catalogue_tree.h"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class item;
struct advanced_inv_pane_save_state;

enum aim_location : char;

enum advanced_inv_sortby {
    SORTBY_NONE,
    SORTBY_NAME,
    SORTBY_WEIGHT,
    SORTBY_VOLUME,
    SORTBY_CHARGES,
    SORTBY_CATEGORY,
    SORTBY_DAMAGE,
    SORTBY_AMMO,
    SORTBY_SPOILAGE,
    SORTBY_PRICE
};

/**
 * Displayed pane, what is shown on the screen.
 */
class advanced_inventory_pane {
private:
    aim_location area = NUM_AIM_LOCATIONS;
    aim_location prev_area = area;
    bool viewing_cargo = false;
    bool prev_viewing_cargo = false;

public:
    // set the pane's area via its square, and whether it is viewing a vehicle's cargo
    void set_area(const advanced_inv_area& square, bool in_vehicle_cargo = false) {
        prev_area = area;
        prev_viewing_cargo = viewing_cargo;
        area = square.id;
        viewing_cargo = square.can_store_in_vehicle() && in_vehicle_cargo;
    }
    void restore_area() {
        area = prev_area;
        viewing_cargo = prev_viewing_cargo;
    }
    aim_location get_area() const { return area; }
    bool in_vehicle() const { return viewing_cargo; }
    advanced_inv_pane_save_state* save_state;
    void save_settings();
    void load_settings(
        int saved_area_idx, const std::array<advanced_inv_area, NUM_AIM_LOCATIONS>& squares,
        bool is_re_enter);
    catalogue::tree tree;
    transfer_view view;
    std::optional<transfer_view> before_filter;
    void rebuild();
    void reset_view();
    void toggle_group();
    advanced_inv_listitem* get_cur_item_ptr();
    void set_filter(const std::string& new_filter);
    advanced_inv_sortby sortby = SORTBY_CATEGORY;
    std::vector<advanced_inv_listitem> items;
    std::string filter;
    bool recalc = false;

    void add_items_from_area(advanced_inv_area& square, bool vehicle_override = false);
    bool is_filtered(const item& it) const;

private:
    void remember();
    mutable std::function<bool(const item&)> matches;
};
