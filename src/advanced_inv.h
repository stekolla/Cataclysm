#pragma once

#include "advanced_inv_area.h"
#include "advanced_inv_listitem.h"
#include "advanced_inv_pane.h"
#include "ui/text_grid.h"

#include <array>
#include <cctype>
#include <optional>
#include <string>

namespace inventory_browser {
struct browser_frame;
}
class input_context;
class item;
struct advanced_inv_save_state;

void create_advanced_inv();

/**
 * Cancels ongoing move all action.
 * TODO: Make this not needed.
 */
void cancel_aim_processing();

class advanced_inventory {
public:
    advanced_inventory();
    ~advanced_inventory();

    void display();

    /**
     * Converts from screen relative location to game-space relative location
     * for control rotation in isometric mode.
     */
    aim_location screen_relative_location(aim_location area);
    std::string get_location_key(aim_location area);

    advanced_inv_area& get_one_square(const aim_location& loc) { return squares[loc]; }

private:
    /**
     * Refers to the two panes, used as index into @ref panes.
     */
    enum side { left = 0, right = 1, NUM_PANES = 2 };
    void swap_panes();
    int w_width = 0;
    int colstart = 0;
    bool recalc = false;
    /**
     * Which panels is active (item moved from there).
     */
    side src;
    /**
     * Which panel is the destination (items want to go to there).
     */
    side dest;
    /**
     * Two panels (left and right) showing the items, use a value of @ref side
     * as index.
     */
    std::array<advanced_inventory_pane, NUM_PANES> panes;
    std::array<advanced_inv_area, NUM_AIM_LOCATIONS> squares;


    bool exit = false;

    advanced_inv_save_state* save_state;

    /**
     * registers all the ctxt for display()
     */
    input_context register_ctxt() const;
    /**
     *  a smaller chunk of display()
     */
    void start_activity(
        aim_location destarea, advanced_inv_listitem* sitem, int& amount_to_move, bool from_vehicle,
        bool to_vehicle) const;

    /**
     * returns whether the display loop exits or not
     */
    bool action_move_item(
        advanced_inv_listitem* sitem, advanced_inventory_pane& dpane, const std::string& action);

    void action_examine(advanced_inv_listitem* sitem, advanced_inventory_pane& spane);

    // store/load settings (such as index, filter, etc)
    void save_settings(bool only_panes);
    void load_settings();
    // used to return back to AIM when other activities queued are finished
    void do_return_entry();
    // returns true if currently processing a routine
    // (such as `MOVE_ALL_ITEMS' with `AIM_ALL' source)
    bool is_processing() const;

    static std::string get_sortname(advanced_inv_sortby sortby);
    bool move_all_items(std::optional<item_category_id> category = std::nullopt);
    void recalc_pane(side p);
    void draw_transfer(
        inventory_browser::browser_frame& browser, const input_context& ctxt, bool inspecting);
    void init();
    /**
     * Translate an action ident from the input context to an aim_location.
     * @param action Action ident to translate
     * @param ret If the action ident referred to a location, its id is stored
     * here. Only valid when the function returns true.
     * @return true if the action did refer to an location (which has been
     * stored in ret), false otherwise.
     */
    bool get_square(const std::string& action, aim_location& ret);
    void change_square(
        aim_location changeSquare, advanced_inventory_pane& dpane, advanced_inventory_pane& spane);
    /**
     * Show the sort-by menu and change the sorting of this pane accordingly.
     * @return whether the sort order was actually changed.
     */
    bool show_sort_menu(advanced_inventory_pane& pane);
    /**
     * Checks whether one can put items into the supplied location.
     * If the supplied location is AIM_ALL, query for the actual location
     * (stores the result in def) and check that destination.
     * @return false if one can not put items in the destination, true otherwise.
     * The result true also indicates the def is not AIM_ALL (because the
     * actual location has been queried).
     */
    bool query_destination(aim_location& def);
    /**
     * Move content of source container into destination container (destination pane =
     * AIM_CONTAINER)
     * @param src_container Source container
     * @param dest_container Destination container
     */
    bool move_content(item& src_container, item& dest_container, bool ask_amount);
    /**
     * Setup how many items/charges (if counted by charges) should be moved.
     * @param destarea Where to move to. This must not be AIM_ALL.
     * @param sitem The source item, it must contain a valid reference to an item!
     * @param action The action we are querying
     * @param amount The input value is ignored, contains the amount that should
     *      be moved. Only valid if this returns true.
     * @return false if nothing should/can be moved. True only if there can and
     *      should be moved. A return value of true indicates that amount now contains
     *      a valid item count to be moved.
     */
    bool query_charges(
        aim_location destarea, const advanced_inv_listitem& sitem, const std::string& action,
        int& amount);
};
