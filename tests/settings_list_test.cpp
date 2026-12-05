#include "catch/catch.hpp"
#include "ui/catalogue_tree.h"
#include "ui/settings_list.h"

#include <limits>
#include <optional>
#include <string>

namespace {

const settings_list::editor no_editor =
    [](const settings_list::edit_request&) -> std::optional<std::string> {
    FAIL("This action must not open an editor");
    return std::nullopt;
};

} // namespace

TEST_CASE("catalogue_groups_navigate_and_page_without_activating_entries", "[unit][catalogue]") {
    catalogue::tree tree;
    const int tools = tree.add_group("tools", "Tools");
    const int food = tree.add_group("food", "Food");
    const int hand = tree.add_group("tools/hand", "Hand tools", tools);
    tree.add_entry("food/soup", 0, food);
    tree.add_entry("tools/hand/hammer", 1, hand);
    tree.add_entry("tools/hand/saw", 2, hand);

    catalogue::browsing_state state;
    const auto refresh = [&](const std::string& focus) {
        tree.refresh(
            focus, [&](const auto& node) { return state.expanded.contains(node.id); },
            [](int entry) { return std::to_string(entry); });
    };
    const auto press = [&](const std::string& action) {
        return tree.navigate(action, 3, [&](const auto& node) {
            if (node.expanded) {
                state.expanded.erase(node.id);
            } else {
                state.expanded.insert(node.id);
            }
        });
    };

    refresh("tools");
    REQUIRE(tree.rows() == 2);
    CHECK(tree.at(0).count == 2);
    CHECK(press("CONFIRM"));
    refresh(tree.focus_id());
    REQUIRE(tree.rows() == 3);
    CHECK(tree.at(1).id == "tools/hand");
    CHECK(press("RIGHT"));
    CHECK(tree.focus_id() == "tools/hand");
    CHECK(press("RIGHT"));
    refresh(tree.focus_id());
    REQUIRE(tree.rows() == 5);
    CHECK(press("RIGHT"));
    CHECK(tree.focus_id() == "tools/hand/hammer");
    CHECK_FALSE(press("CONFIRM"));
    CHECK(press("LEFT"));
    CHECK(tree.focus_id() == "tools/hand");
    CHECK(press("PAGE_DOWN"));
    CHECK(tree.focus_id() == "tools/hand/saw");
    int offset = 0;
    tree.scroll_to_focus(offset, 3);
    CHECK(offset == 1);

    state.expanded.erase("tools");
    refresh(tree.focus_id());
    CHECK(tree.rows() == 2);
    CHECK(tree.focus_id() == "tools");
}

TEST_CASE("catalogue_restores_browsing_after_searching_collapsed_groups", "[unit][catalogue]") {
    catalogue::tree tree;
    catalogue::browsing_state browsing;
    const auto rebuild = [&](bool searching) {
        tree.clear();
        const int tools = tree.add_group("tools", "Tools");
        const int food = tree.add_group("food", "Food");
        if (!searching) { tree.add_entry("tools/saw", 1, tools); }
        tree.add_entry("food/soup", 2, food);
        if (!searching) { tree.open_initial(browsing); }
        tree.refresh(
            searching ? "food/soup" : browsing.focus,
            [&](const auto& node) { return searching || browsing.expanded.contains(node.id); },
            [](int entry) { return std::to_string(entry); });
    };
    rebuild(false);
    REQUIRE(tree.rows() == 3);
    CHECK(tree.focus_id() == "tools/saw");
    CHECK_FALSE(tree.at(2).expanded);
    rebuild(true);
    REQUIRE(tree.rows() == 2);
    CHECK(tree.count() == 1);
    CHECK(tree.focus_id() == "food/soup");
    rebuild(false);
    REQUIRE(tree.rows() == 3);
    CHECK_FALSE(tree.at(2).expanded);
    CHECK(tree.focus_id() == "tools/saw");
}

TEST_CASE("catalogue_counts_unique_entries_and_omits_empty_groups", "[unit][catalogue]") {
    catalogue::tree tree;
    const int tools = tree.add_group("tools", "Tools");
    tree.add_group("empty", "Empty");
    const int hand = tree.add_group("tools/hand", "Hand tools", tools);
    CHECK(tree.add_group("tools", "Tools") == tools);
    tree.add_entry("tools/saw", 0, tools);
    tree.add_entry("tools/hand/saw", 0, hand);
    tree.add_entry("tools/hand/hammer", 1, hand);
    tree.refresh(
        "tools", [](const auto&) { return false; },
        [](int entry) { return std::to_string(entry); });
    REQUIRE(tree.rows() == 1);
    CHECK(tree.at(0).count == 2);
    CHECK(tree.count() == 2);
}

TEST_CASE(
    "settings_list_skips_unavailable_rows_and_keeps_selection_in_view", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    auto invocations = 0;
    const auto action = settings_list::action{[&] { ++invocations; }};
    auto enabled = false;
    auto visible = true;
    menu.add_row({"Heading", settings_list::heading{}});
    const auto first = menu.add_row({"First", action});
    menu.add_row({"Info", settings_list::read_only{[] { return "Information"; }}});
    const auto disabled = menu.add_row({"Disabled", action, {}, [&] { return enabled; }});
    menu.add_row({{}, settings_list::separator{}});
    const auto middle = menu.add_row({"Middle", action, {}, {}, [&] { return visible; }});
    const auto last = menu.add_row({"Last", action});
    menu.add_row({{}, settings_list::separator{}});
    menu.bind_row({"DISABLED", to_translation("Disabled")}, disabled);
    menu.set_page_size(3);

    CHECK(menu.selection() == first);
    menu.handle_action("DISABLED", no_editor);
    CHECK(menu.selection() == first);
    menu.handle_action("PAGE_DOWN", no_editor);
    CHECK(menu.selection() == middle);
    CHECK(menu.scroll_offset() == 3);
    menu.handle_action("END", no_editor);
    CHECK(menu.selection() == last);
    menu.handle_action("DOWN", no_editor);
    CHECK(menu.selection() == first);
    menu.handle_action("UP", no_editor);
    CHECK(menu.selection() == last);
    menu.handle_action("PAGE_UP", no_editor);
    CHECK(menu.selection() == first);
    menu.handle_action("DOWN", no_editor);
    CHECK(menu.selection() == middle);

    visible = false;
    menu.set_page_size(2);
    CHECK(menu.selection() == last);
    CHECK(menu.scroll_offset() == 4);
    menu.handle_action("HOME", no_editor);
    CHECK(menu.selection() == first);
    CHECK(invocations == 0);

    enabled = true;
    menu.handle_action("DISABLED", no_editor);
    CHECK(menu.selection() == disabled);
    CHECK(invocations == 1);
}

TEST_CASE("settings_list_dispatches_according_to_control_type", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    auto value = false;
    const auto toggle = menu.add_row(
        {"Toggle",
         settings_list::boolean{[&] { return value; }, [&](bool next) { value = next; }}});
    auto adjusted = 0;
    const auto enumeration = menu.add_row(
        {"Enum",
         settings_list::
             enumeration{[] { return "Value"; }, [&](int direction) { adjusted += direction; }}});
    auto invocations = 0;
    const auto action = menu.add_row({"Action", settings_list::action{[&] { ++invocations; }}});
    menu.add_shortcut({"RANDOMIZE", to_translation("Randomize")}, [&] { ++invocations; });

    menu.select(toggle);
    menu.handle_action("LEFT", no_editor);
    CHECK(value);
    menu.handle_action("CONFIRM", no_editor);
    CHECK_FALSE(value);
    CHECK(menu.selection() == toggle);

    menu.handle_action("DOWN", no_editor);
    CHECK(menu.selection() == enumeration);
    CHECK(adjusted == 0);
    menu.handle_action("LEFT", no_editor);
    CHECK(adjusted == -1);
    menu.handle_action("RIGHT", no_editor);
    menu.handle_action("CONFIRM", no_editor);
    CHECK(adjusted == 1);
    CHECK(menu.selection() == enumeration);
    menu.handle_action("RANDOMIZE", no_editor);
    CHECK(invocations == 1);
    CHECK(menu.selection() == enumeration);

    menu.select(action);
    menu.handle_action("RIGHT", no_editor);
    CHECK(invocations == 1);
    menu.handle_action("CONFIRM", no_editor);
    CHECK(invocations == 2);
}

TEST_CASE("settings_list_validates_and_bounds_numeric_edits", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    auto count = std::numeric_limits<int>::max() - 1;
    const auto number = menu.add_row({
        "Numeric",
        settings_list::numeric{
            [&] { return count; }, [&](int next) { count = next; }, -5,
            std::numeric_limits<int>::max(), 3},
    });

    menu.handle_action("RIGHT", no_editor);
    CHECK(count == std::numeric_limits<int>::max());
    CHECK_FALSE(menu.handle_action("CONFIRM", [](const settings_list::edit_request& request) {
        CHECK(request.numeric);
        return "-12";
    }));
    CHECK(count == -5);
    CHECK(menu.handle_action("CONFIRM", [](const settings_list::edit_request&) { return "12-3"; }));
    CHECK(count == -5);
    CHECK(menu.selection() == number);
}

TEST_CASE("enumeration cycles inline and delegates Enter to its picker", "[unit][settings_list]") {
    settings_list menu("Settings", "TEST_SETTINGS");
    int value = 2;
    int open_count = 0;
    std::optional<int> picked;
    menu.add_row(
        {"Option",
         settings_list::enumeration{
             [&] { return std::to_string(value); }, [&](int step) { value += step; },
             [&] {
                 ++open_count;
                 if (picked) { value = *picked; }
             }}});

    menu.handle_action("RIGHT", no_editor);
    CHECK(value == 3);
    CHECK(open_count == 0);
    menu.handle_action("CONFIRM", no_editor);
    CHECK(value == 3);
    CHECK(open_count == 1);
    picked = 1;
    menu.handle_action("CONFIRM", no_editor);
    CHECK(value == 1);
    menu.handle_action("LEFT", no_editor);
    CHECK(value == 0);
    CHECK(open_count == 2);
}

TEST_CASE("settings_list_stepper_changes_only_with_directional_input", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    auto steps = 0;
    menu.add_row(
        {"Stepper",
         settings_list::stepper{
             [&] { return std::to_string(steps); },
             [&](int direction) { steps += direction; },
         }});

    menu.handle_action("CONFIRM", no_editor);
    CHECK(steps == 0);
    menu.handle_action("RIGHT", no_editor);
    CHECK(steps == 1);
    menu.handle_action("LEFT", no_editor);
    CHECK(steps == 0);
}

TEST_CASE(
    "settings_list_preserves_text_and_selection_when_editor_is_canceled", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    auto text = std::string("Prior seed");
    const auto seed = menu.add_row({
        "Seed",
        settings_list::
            text{[&] { return text; }, [&](const std::string& value) { text = value; }, 64},
    });
    menu.handle_action("LEFT", no_editor);
    menu.handle_action(
        "CONFIRM", [&](const settings_list::edit_request& request) -> std::optional<std::string> {
            CHECK(request.value == text);
            CHECK(request.max_length == 64);
            return std::nullopt;
        });
    CHECK(text == "Prior seed");
    CHECK(menu.selection() == seed);

    menu.handle_action("CONFIRM", [](const settings_list::edit_request&) { return "New seed"; });
    CHECK(text == "New seed");
    CHECK(menu.selection() == seed);
}

TEST_CASE("settings_list_handles_empty_and_static_lists", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    menu.handle_action("CONFIRM", no_editor);
    CHECK(menu.selection() == -1);
    menu.add_row({"Heading", settings_list::heading{}});
    menu.add_row({"Info", settings_list::read_only{[] { return "Information"; }}});
    menu.handle_action("PAGE_DOWN", no_editor);
    menu.handle_action("CONFIRM", no_editor);
    CHECK(menu.selection() == -1);
    CHECK(menu.scroll_offset() == 0);
}

TEST_CASE("settings_list_only_activates_children_of_expanded_categories", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    const auto category = menu.add_row({"Category", settings_list::category{}});
    auto count = 0;
    const auto child = menu.add_row({
        .label = "Child",
        .value = settings_list::action{[&] { ++count; }},
        .parent = category,
    });
    const auto next = menu.add_row({"Next", settings_list::category{}});
    menu.bind_row({"CHILD", to_translation("Child")}, child);
    menu.set_page_size(1);
    menu.select(category);
    menu.handle_action("CHILD", no_editor);
    CHECK(menu.selection() == category);
    CHECK(count == 0);
    menu.handle_action("DOWN", no_editor);
    CHECK(menu.selection() == next);
    CHECK(menu.scroll_offset() == 1);
    menu.handle_action("UP", no_editor);
    menu.handle_action("RIGHT", no_editor);
    menu.handle_action("DOWN", no_editor);
    CHECK(menu.selection() == child);
    CHECK(menu.scroll_offset() == 1);
    menu.handle_action("UP", no_editor);
    menu.handle_action("CHILD", no_editor);
    CHECK(menu.selection() == child);
    CHECK(count == 1);
    menu.handle_action("UP", no_editor);
    menu.handle_action("LEFT", no_editor);
    CHECK(menu.selection() == category);
    CHECK(menu.scroll_offset() == 0);
    menu.handle_action("DOWN", no_editor);
    CHECK(menu.selection() == next);
    menu.handle_action("UP", no_editor);
    menu.handle_action("CONFIRM", no_editor);
    menu.handle_action("DOWN", no_editor);
    CHECK(menu.selection() == child);
}

TEST_CASE("settings_list_can_inspect_a_disabled_numeric_editor", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    auto enabled = false;
    auto adjustments = 0;
    auto submitted = std::string{};
    const auto id = menu.add_row({
        .label = "Number",
        .value =
            settings_list::numeric_editor{
                [] { return "31%"; }, [&](int direction) { adjustments += direction; },
                [] { return "31"; },
                [&](const std::string& value) {
                    submitted = value;
                    return std::nullopt;
                }},
        .description = [] { return "Requires another option"; },
        .enabled = [&] { return enabled; },
        .inspect_when_disabled = true,
    });
    menu.bind_row({"EDIT", to_translation("Edit")}, id);
    menu.handle_action("CONFIRM", no_editor);
    menu.handle_action("RIGHT", no_editor);
    menu.handle_action("EDIT", no_editor);
    CHECK(menu.selection() == id);
    CHECK(adjustments == 0);
    CHECK(submitted.empty());

    enabled = true;
    menu.handle_action("LEFT", no_editor);
    CHECK(adjustments == -1);
    menu.handle_action("CONFIRM", [](const auto& request) -> std::optional<std::string> {
        CHECK(request.value == "31");
        return std::nullopt;
    });
    CHECK(submitted.empty());
    menu.handle_action("EDIT", [](const auto&) { return "42"; });
    CHECK(submitted == "42");
}

/// Revisit a scrolled, expanded page after changing its prerequisite on another page.
TEST_CASE("settings_list_tabs_restore_selection_expansion_and_scroll", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    const auto general = menu.add_page("General");
    const auto advanced = menu.add_page("Advanced");
    menu.add_page("Empty");
    auto enabled = false;
    const auto toggle = menu.add_row(
        general,
        {"Toggle",
         settings_list::boolean{[&] { return enabled; }, [&](bool next) { enabled = next; }}});
    const auto group = menu.add_row(advanced, {"Group", settings_list::category{}});
    auto amount = 1;
    const auto child = menu.add_row(
        advanced,
        {.label = "Amount",
         .value = settings_list::
             numeric{[&] { return amount; }, [&](int next) { amount = next; }, 0, 10},
         .enabled = [&] { return enabled; },
         .inspect_when_disabled = true,
         .parent = group});
    menu.set_page_size(1);
    CHECK(menu.selection() == toggle);
    menu.handle_action("RIGHT", no_editor);
    CHECK(enabled);
    CHECK(menu.selection() == toggle);

    menu.handle_action("NEXT_TAB", no_editor);
    CHECK(menu.selection() == group);
    menu.handle_action("RIGHT", no_editor);
    menu.handle_action("DOWN", no_editor);
    REQUIRE(menu.selection() == child);
    CHECK(menu.scroll_offset() == 1);
    menu.handle_action("RIGHT", no_editor);
    CHECK(amount == 2);

    menu.handle_action("NEXT_TAB", no_editor);
    CHECK(menu.selection() == -1);
    CHECK(menu.scroll_offset() == 0);
    CHECK_FALSE(menu.handle_action("CONFIRM", no_editor));
    menu.handle_action("NEXT_TAB", no_editor);
    CHECK(menu.selection() == toggle);
    CHECK(enabled);
    menu.handle_action("LEFT", no_editor);
    CHECK_FALSE(enabled);
    menu.handle_action("PREV_TAB", no_editor);
    CHECK(menu.selection() == -1);
    menu.handle_action("PREV_TAB", no_editor);
    CHECK(menu.selection() == child);
    CHECK(menu.scroll_offset() == 1);
    menu.handle_action("RIGHT", no_editor);
    CHECK(amount == 2);
    menu.set_page_size(2);
    CHECK(menu.selection() == child);
    CHECK(menu.scroll_offset() == 0);
    menu.handle_action("NEXT_TAB", no_editor);
    CHECK(menu.selection() == -1);
    CHECK_FALSE(menu.handle_action("QUIT", no_editor));
}

/// Row shortcuts act on the current page; screen-wide commands work on both pages.
TEST_CASE("settings_list_dispatches_only_active_tab_row_shortcuts", "[unit][settings_list]") {
    auto menu = settings_list("Settings", "TEST_SETTINGS");
    const auto first_page = menu.add_page("First");
    const auto second_page = menu.add_page("Second");
    auto first_calls = 0;
    auto second_calls = 0;
    auto global_calls = 0;
    const auto first =
        menu.add_row(first_page, {"First", settings_list::action{[&] { ++first_calls; }}});
    const auto second =
        menu.add_row(second_page, {"Second", settings_list::action{[&] { ++second_calls; }}});
    menu.bind_row({"FIRST_ONLY", to_translation("First only")}, first);
    menu.bind_row({"SHARED", to_translation("Select")}, first);
    menu.bind_row({"SHARED", to_translation("Select")}, second);
    menu.add_shortcut({"GLOBAL", to_translation("Global")}, [&] { ++global_calls; });

    menu.handle_action("SHARED", no_editor);
    menu.handle_action("GLOBAL", no_editor);
    menu.handle_action("NEXT_TAB", no_editor);
    menu.handle_action("FIRST_ONLY", no_editor);
    CHECK(menu.selection() == second);
    CHECK(first_calls == 1);
    menu.handle_action("SHARED", no_editor);
    menu.handle_action("GLOBAL", no_editor);
    CHECK(first_calls == 1);
    CHECK(second_calls == 1);
    CHECK(global_calls == 2);
}

TEST_CASE(
    "grouped settings describe the current value without moving focus", "[unit][settings_list]") {
    settings_list menu("Traits", "TEST", {.detail_pane = true});
    bool fast = false;
    menu.add_row({"Movement", settings_list::heading{}});
    const auto pace = menu.add_row(
        {"Pace",
         settings_list::
             enumeration{[&] { return fast ? "Fast" : "Normal"; }, [&](int) { fast = !fast; }},
         [&] { return fast ? "Higher movement speed." : "Ordinary movement speed."; }});
    menu.add_row({"Health", settings_list::heading{}});
    const auto warning = menu.add_row(
        {"Warning",
         settings_list::boolean{[] { return false; }, [](bool) {}},
         [] { return "Unavailable."; },
         [] { return false; },
         {},
         true});
    menu.set_page_size(2);
    menu.select(pace);
    REQUIRE(menu.selection() == pace);
    CHECK(menu.focused_description() == "Ordinary movement speed.");
    menu.handle_action("RIGHT", {});
    CHECK(menu.selection() == pace);
    CHECK(menu.focused_description() == "Higher movement speed.");
    menu.handle_action("DOWN", {});
    REQUIRE(menu.selection() == warning);
    menu.set_page_size(1);
    CHECK(menu.selection() == warning);
    CHECK(menu.scroll_offset() == 3);
    CHECK(menu.focused_description() == "Unavailable.");
}
