#pragma once

#include "color.h"
#include "coordinates.h"
#include "input.h"
#include "inventory.h"
#include "memory_fast.h"
#include "player_activity_ptr.h"
#include "type_id.h"
#include "ui/tab_navigation.h"
#include "ui/text_grid.h"
#include "vehicle_preview.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace menu_style {
struct menu_pane;
struct menu_layout;
} // namespace menu_style
namespace sectioned_summary {
struct section;
}
class player;
class vpart_info;
struct requirement_data;

/** Represents possible return values from the cant_do function. */
enum task_reason {
    UNKNOWN_TASK = -1, // No such task
    CAN_DO,            // Task can be done
    INVALID_TARGET,    // No valid target i.e. can't "change tire" if no tire present
    LACK_TOOLS,        // Player doesn't have all the tools they need
    NOT_FREE,          // Part is attached to something else and can't be unmounted
    LACK_SKILL,        // Player doesn't have high enough mechanics skill
    MOVING_VEHICLE,    // vehicle is moving, no modifications allowed
    LOW_MORALE,        // Player has too low morale (for operations that require it)
    LOW_LIGHT,         // Player cannot see enough to work (for operations that require it)
    DOUBLE_STACK // Player cannot interact with a vehicle that is blocked off by another vehicle
};

class ui_adaptor;
class vehicle;
struct vehicle_part;

// For marking 'leaking' tanks/reactors/batteries
const std::string leak_marker = "<color_red>*</color>";

class veh_interact {
    using part_selector = std::function<bool(const vehicle_part& pt)>;

public:
    static auto run(vehicle& veh, tripoint_mnt_veh p) -> std::unique_ptr<player_activity>;

    /** Prompt for a part matching the selector function */
    static auto select_part(
        const vehicle& veh, const part_selector& sel, const std::string& title = std::string())
        -> vehicle_part&;

    static void complete_vehicle(Character& who);
    static void resume(const player_activity& act, vehicle& veh, tripoint_mnt_veh cursor);
    static void clear_work_context();
    static void track_work(const player_activity& act);

private:
    veh_interact(vehicle& veh, tripoint_mnt_veh p = tripoint_mnt_veh::zero());
    ~veh_interact();

    item* target = nullptr;
    std::string install_filter;
    std::string install_focus;
    std::string search_focus;
    int preview_zoom = 16;
    vehicle_view preview_view = vehicle_view::inspect;
    auto preview_action(const std::string& action) -> bool;
    auto preview_at(tripoint_mnt_veh center) const -> vehicle_preview;
    bool work_ready = false;

    tripoint_mnt_veh vehicle_cursor = tripoint_mnt_veh::zero();
    tripoint_rel_ms stored_view_offset;
    /* starting offset for vehicle parts description display and max offset for scrolling */
    int start_at = 0;
    int start_limit = 0;
    /* starting offset for the parts list display */
    int parts_list_offset = 0;
    /* starting offset for the overview and the max offset for scrolling */
    int overview_offset = 0;
    int overview_limit = 0;

    const vpart_info* sel_vpart_info = nullptr;
    // Command currently being run by the player
    char sel_cmd = ' ';

    // Set only on confirmation, never when browsing the stack.
    const vehicle_part* sel_vehicle_part = nullptr;

    // Mount state is resolved by move_cursor, independent of the display mode.
    int displayed_part = -1;
    bool mount_obstructed = false;
    int page_size;
    int fuel_index = 0; /** Starting index of where to start printing fuels from */
    // height of the stats window
    const int stats_h = 8;
    text_grid w_border;
    text_grid w_mode;
    text_grid w_msg;
    text_grid w_disp;
    text_grid w_parts;
    text_grid w_stats;
    text_grid w_list;
    text_grid w_details;
    text_grid w_name;


    bool ui_hidden = false;
    weak_ptr_fast<ui_adaptor> ui;

    std::optional<std::string> title;
    std::optional<std::string> msg;

    int highlight_part = -1;
    enum class part_work { browse, repair, remove };
    part_work work = part_work::browse;

    struct install_info_t;
    std::unique_ptr<install_info_t> install_info;

    vehicle* veh;
    inventory crafting_inv;
    input_context main_context;

    // maximum level of available lifting equipment (if any)
    int max_lift;
    // maximum level of available jacking equipment (if any)
    int max_jack;

    auto create_or_get_ui_adaptor() -> shared_ptr_fast<ui_adaptor>;
    void hide_ui(bool hide);

    auto serialize_activity() -> std::unique_ptr<player_activity>;

    /** Format list of requirements returning true if all are met */
    auto format_reqs(
        std::string& msg, const requirement_data& reqs, const std::map<skill_id, int>& skills,
        int moves) const -> bool;

    auto part_at(tripoint_bub_ms d) -> int;
    void move_cursor(tripoint_rel_veh d);
    auto cant_do(char mode) -> task_reason;
    auto can_potentially_install(const vpart_info& vpart) -> bool;
    void navigate_work(int& pos, const std::string& action, int size);
    void move_fuel_cursor(int delta);

    /**
     * @name Task handlers
     *
     * One function for each specific task
     * @warning presently functions may mutate local state
     * @param msg failure message to display (if any)
     */
    /*@{*/
    void do_install();
    void do_repair();
    void do_mend();
    void do_refill();
    void do_remove();
    void do_rename();
    void do_siphon();
    // Returns true if exiting the screen
    auto do_unload() -> bool;
    void do_change_shape();
    void do_assign_crew();
    void do_relabel();
    /*@}*/

    void display_grid();
    enum view { roadside, installed, systems, statistics };
    tab_navigation tabs;
    bool classic_layout = false;
    struct issue {
        std::string label;
        int part;
        nc_color color;
    };
    std::vector<issue> issues;
    int issue_index = 0;
    std::string assessment;
    std::string equipment;
    int report_offset = 0;
    int damaged_index = -1;
    int repair_index = -1;
    int description_offset = 0;
    std::vector<itype_id> fuels;
    int empty_tanks = 0;
    void assess_vehicle();
    void inspect_issue();
    void display_editor();
    auto editor_actions() -> std::vector<std::string>;
    void display_veh(const text_grid& pane, tripoint_mnt_veh center);
    void display_stats(std::vector<sectioned_summary::section>* report = nullptr) const;
    void display_report(const menu_style::menu_layout& layout);
    void display_name();
    void display_mode();
    void display_list(const text_grid& window, const menu_style::menu_pane& pane);
    void display_parts(const menu_style::menu_pane& list, const menu_style::menu_pane& inspector);
    void select_layer(int row);
    void display_details(const vpart_info* part, std::vector<std::string>* report = nullptr);

    enum class system_group { engine, tank, battery, generator, reactor, turret, seat, other };
    struct part_option {
        system_group key;
        int index;
        std::string value;
        bool eligible;
        char hotkey = 0;
    };
    struct system_header {
        std::string name;
        std::string total;
        std::string legend;
    };
    int system_index = 0;
    int system_scroll = 0;
    void move_system(int delta);
    void focus_part(int index);
    void inspect_part(int index);
    void display_systems(const menu_style::menu_pane& list, const menu_style::menu_pane& inspector);
    std::vector<part_option> overview_opts;
    std::map<system_group, system_header> overview_headers;
    using overview_enable_t = std::function<bool(const vehicle_part& pt)>;
    using overview_action_t = std::function<void(vehicle_part& pt)>;
    overview_enable_t overview_enable;
    overview_action_t overview_action;
    int overview_pos = -1;

    void calc_overview(input_context* picker = nullptr);
    void display_overview(const text_grid& list);
    /**
     * Display overview of parts, optionally with interactive selection of one part
     *
     * @param enable used to determine parts of interest. If \p action also present, these
                     parts are the ones that can be selected. Otherwise, these are the parts
                     that will be highlighted
     * @param action callback when part is selected.
     */
    void overview(const overview_enable_t& enable = {}, const overview_action_t& action = {});
    void move_overview_line(int);

    void count_durability();

    std::string total_durability_text;
    nc_color total_durability_color;

    /** Returns the most damaged part's index, or -1 if they're all healthy. */
    auto get_most_damaged_part() const -> vehicle_part*;

    /** Returns the index of the part that needs repair the most.
     * This may not be mostDamagedPart since not all parts can be repaired
     * If there are no damaged parts this returns -1 */
    auto get_most_repariable_part() const -> vehicle_part*;

    // do_remove supporting operation, writes requirements to ui
    auto can_remove_part(int idx, const Character& who) -> bool;
    // do install support, writes requirements to ui
    auto update_part_requirements() -> bool;
    // true if trying to install foot crank with electric engines for example
    // writes failure to ui
    auto is_drive_conflict() -> bool;

    /* Vector of all vpart TYPES that can be mounted in the current square.
     * Can be converted to a vector<vpart_info>.
     * Updated whenever the cursor moves. */
    std::vector<const vpart_info*> can_mount;

    /* Maps part names to vparts representing different shapes of a part.
     * Used to slim down installable parts list. Only built once. */
    std::map<std::string, std::vector<const vpart_info*>> vpart_shapes;


    /* Vector of all vparts that exist on the vehicle in the current square.
     * Can be converted to a vector<vehicle_part>.
     * Updated whenever the cursor moves. */
    std::vector<int> parts_here;

    // Indices into parts_here, matching the rows highlighted in the part list.
    std::vector<int> need_repair;

    /* called by exec() */
    void cache_tool_availability();
    void allocate_windows();
    void do_main_loop();

    void cache_tool_availability_update_lifting(const tripoint_bub_ms& world_cursor_pos);

    /** Returns true if the vehicle has a jack powerful enough to lift itself installed */
    auto can_self_jack() -> bool;
};
