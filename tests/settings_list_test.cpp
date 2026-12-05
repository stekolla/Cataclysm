#include "catch/catch.hpp"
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
