#include "catch/catch.hpp"
#include "ui/detail_list.h"
#include "ui/pane_layout.h"
#include "ui/tab_navigation.h"

#include <optional>
#include <string>
#include <vector>

TEST_CASE("menu layout reserves only requested rows", "[unit][menu_layout]") {
    using menu_style::calculate_menu_layout;
    menu_style::menu_layout_spec spec{.width = 40, .height = 20};
    const auto plain = calculate_menu_layout(spec);
    REQUIRE(plain);
    CHECK(plain->title.width == 36);
    CHECK(plain->panes[0].content.x == 2);
    CHECK(plain->panes[0].content.y == 1);
    CHECK(plain->panes[0].content.height == 18);
    CHECK(plain->header_divider == -1);
    CHECK(plain->footer_divider == -1);

    spec.top = 3;
    spec.primary_tabs = true;
    spec.summary_rows = 2;
    spec.pane_headings = true;
    spec.footer_rows = 2;
    const auto hosted = calculate_menu_layout(spec);
    REQUIRE(hosted);
    CHECK(hosted->tabs.y == 3);
    CHECK(hosted->summary.y == 6);
    CHECK(hosted->header_divider == 8);
    CHECK(hosted->panes[0].heading.y == hosted->header_divider);
    CHECK(hosted->panes[0].content.y == hosted->header_divider + 1);
    CHECK(hosted->panes[0].content.height == 7);
    CHECK(hosted->footer_divider == 16);
    CHECK(hosted->footer.y == 17);
    CHECK(hosted->footer.y + hosted->footer.height == spec.height - 1);

    spec.lower_rows = 2;
    spec.max_content_rows = 3;
    const auto compact = calculate_menu_layout(spec);
    REQUIRE(compact);
    CHECK(compact->lower_divider == 12);
    CHECK(compact->lower.y == 13);
    CHECK(compact->footer_divider == 15);
    CHECK(compact->height == 19);

    spec.height = 14;
    CHECK_FALSE(calculate_menu_layout(spec));
}

TEST_CASE("primary tabs share the top pane boundary without a summary", "[unit][menu_layout]") {
    const auto layout = menu_style::calculate_menu_layout(
        {.width = 40, .height = 12, .top = 0, .primary_tabs = true, .panes = {{}, {}}});
    REQUIRE(layout);
    REQUIRE(layout->dividers.size() == 1);
    CHECK(layout->header_divider == layout->tabs.y + layout->tabs.height - 1);
    CHECK(layout->panes.front().content.y == layout->header_divider + 1);
}

TEST_CASE("standalone pane headings share the outer top border", "[unit][menu_layout]") {
    const auto layout = menu_style::calculate_menu_layout(
        {.width = 43, .height = 16, .pane_headings_on_frame = true, .panes = {{}, {}}});
    REQUIRE(layout);
    CHECK(layout->header_divider == -1);
    CHECK(layout->title.width == 0);
    REQUIRE(layout->panes.size() == 2);
    for (const auto& pane : layout->panes) {
        CHECK(pane.heading.height == 1);
        CHECK(pane.heading.y == 0);
        CHECK(pane.content.y == 1);
    }
}

TEST_CASE("menu panes share width without overlapping frame cells", "[unit][menu_layout]") {
    using menu_style::calculate_menu_layout;
    menu_style::menu_layout_spec
        spec{.width = 43, .height = 16, .pane_headings = true, .panes = {{}, {}}};
    const auto pair = calculate_menu_layout(spec);
    REQUIRE(pair);
    CHECK(pair->dividers == std::vector<int>{21});
    CHECK(pair->panes[0].content.width == pair->panes[1].content.width);
    CHECK(pair->header_divider == pair->title.y + 1);
    CHECK(pair->panes[0].heading.y == pair->header_divider);
    CHECK(pair->panes[0].content.y == pair->header_divider + 1);

    spec.panes = {{30}, {35}, {35}};
    const auto triple = calculate_menu_layout(spec);
    REQUIRE(triple);
    CHECK(triple->dividers == std::vector<int>{12, 27});
    for (const auto& pane : triple->panes) {
        CHECK(pane.interior.x == pane.columns.left + 1);
        CHECK(pane.interior.x + pane.interior.width == pane.columns.right);
        CHECK(pane.interior.y == pane.content.y);
        CHECK(pane.interior.height == pane.content.height);
        CHECK(pane.heading.x - 1 > pane.columns.left);
        CHECK(pane.heading.x + pane.heading.width < pane.columns.right);
        CHECK(pane.content.x + pane.content.width < pane.scrollbar.x);
        CHECK(pane.scrollbar.x + pane.scrollbar.width == pane.columns.right);
    }
    CHECK(triple->panes.back().columns.right == spec.width - 1);

    spec.width = 42;
    spec.pane_dividers = false;
    spec.panes = {{1, 13, false}, {4, 20}};
    const auto constrained = calculate_menu_layout(spec);
    REQUIRE(constrained);
    CHECK(constrained->dividers.empty());
    CHECK(constrained->panes[0].content.width == 13);
    CHECK(constrained->panes[0].scrollbar.width == 0);
    CHECK(constrained->panes[1].content.width == 21);
    spec.width = 40;
    CHECK_FALSE(calculate_menu_layout(spec));
}

TEST_CASE("tab navigation wraps and handles empty controllers", "[unit][detail_list]") {
    tab_navigation empty({});
    empty.cycle(true);
    CHECK_FALSE(empty.active());
    CHECK_FALSE(empty.select(4));

    tab_navigation tabs({{4, "One"}, {2, "Two"}, {8, "Three"}});
    REQUIRE(tabs.active() == 4);
    tabs.cycle(false);
    CHECK(tabs.active() == 8);
    tabs.cycle(true);
    CHECK(tabs.active() == 4);
    REQUIRE(tabs.select(2));
    CHECK_FALSE(tabs.select(9));
    CHECK(tabs.active() == 2);
}

TEST_CASE(
    "detail list keeps selection visible and scrolls detail independently", "[unit][detail_list]") {
    detail_list list(
        "Samples", "TEST",
        {{{0, {}},
          {},
          {{1, "First", {}, "One\nTwo\nThree\nFour"},
           {2, "Second", {}, {}},
           {3, "Third", {}, {}},
           {4, "Fourth", {}, {}}}}},
        {});
    list.set_viewport(2, 2, 20);
    list.dispatch("TEXT_SCROLL_DOWN");
    CHECK(list.detail_offset() == 1);
    CHECK(list.selected_id() == 1);
    list.set_viewport(2, 4, 20);
    CHECK(list.detail_offset() == 0);
    list.set_viewport(2, 1, 20);
    list.dispatch("TEXT_SCROLL_DOWN");
    REQUIRE(list.detail_offset() == 1);
    list.dispatch("DOWN");
    CHECK(list.selected_id() == 2);
    CHECK(list.detail_offset() == 0);
    list.dispatch("END");
    CHECK(list.selected_id() == 4);
    CHECK(list.list_offset() == 2);
    list.set_viewport(4, 2, 20);
    CHECK(list.list_offset() == 0);
}

TEST_CASE("detail list restores each tab by stable entry ID", "[unit][detail_list]") {
    detail_list list(
        "Samples", "TEST",
        {{{0, "First"}, {}, {{1, "One", {}, {}}, {2, "Two", {}, {}}}},
         {{1, "Empty"}, "No entries", {}}},
        {});
    list.dispatch("DOWN");
    list.dispatch("NEXT_TAB");
    CHECK(list.active_tab() == 1);
    CHECK_FALSE(list.selected_id());
    REQUIRE(list.set_entries(0, {{2, "Two", {}, {}}, {1, "One", {}, {}}}));
    list.dispatch("PREV_TAB");
    CHECK(list.selected_id() == 2);
    list.dispatch("NEXT_TAB");
    REQUIRE(list.set_entries(0, {{1, "One", {}, {}}}));
    list.dispatch("PREV_TAB");
    CHECK(list.selected_id() == 1);
}

TEST_CASE("detail list reserves rows only for the current summary", "[unit][detail_list]") {
    detail_list list("Samples", "TEST", {{{0, {}}, {}, {}}}, {});
    CHECK(list.summary_lines(12, 8).empty());
    list.set_summary("First line\nSecond line");
    CHECK(list.summary_lines(20, 8).size() == 2);
    CHECK(list.summary_lines(8, 8).size() == 4);
    CHECK(list.summary_lines(8, 2).size() == 2);
    list.set_summary("Updated");
    CHECK(list.summary_lines(12, 8) == std::vector<std::string>{"Updated"});
    list.set_summary({});
    CHECK(list.summary_lines(12, 8).empty());
}

TEST_CASE("detail list opens on a caller-selected entry", "[unit][detail_list]") {
    detail_list list(
        "Styles", "TEST",
        {{{0, {}}, {}, {{4, "First", {}, {}}, {8, "Second", {}, {}}, {2, "Current", {}, {}}}},
         {{1, {}}, {}, {{9, "Other tab", {}, {}}}}},
        {});

    REQUIRE(list.select_entry(2));
    list.set_viewport(2, 2, 30);
    CHECK(list.list_offset() == 1);
    CHECK_FALSE(list.select_entry(9));
    list.add_action(
        {"CONFIRM", to_translation("Use style"), [](std::optional<int>) { return true; }});
    const auto result = list.dispatch("CONFIRM");
    REQUIRE(result);
    CHECK(result->entry_id == 2);

    CHECK_FALSE(list.select_entry(2, 1));
    CHECK(list.active_tab() == 0);
    REQUIRE(list.select_entry(9, 1));
    CHECK(list.active_tab() == 1);
    CHECK(list.selected_id() == 9);
}

TEST_CASE("single-page detail list delegates tab navigation to its caller", "[unit][detail_list]") {
    detail_list list("Scenarios", "TEST", {{{0, {}}, {}, {}}}, {});
    for (const auto* action : {"NEXT_TAB", "PREV_TAB"}) {
        list.add_action({action, {}, [](std::optional<int>) { return true; }});
        const auto result = list.dispatch(action);
        REQUIRE(result);
        CHECK(result->action == action);
    }
}

TEST_CASE("detail list separates category navigation from caller tabs", "[unit][detail_list]") {
    detail_list list(
        "Traits", "TEST",
        {{{0, "Advantages"}, {}, {{1, "First", {}, {}}, {2, "Second", {}, {}}}},
         {{1, "Disadvantages"}, {}, {{3, "Third", {}, {}}}}},
        {.directional_tabs = true});
    for (const auto* action : {"NEXT_TAB", "PREV_TAB"}) {
        list.add_action({action, {}, [](std::optional<int>) { return true; }});
    }

    list.dispatch("DOWN");
    CHECK_FALSE(list.dispatch("RIGHT"));
    CHECK(list.selected_id() == 3);
    CHECK_FALSE(list.dispatch("LEFT"));
    CHECK(list.selected_id() == 2);

    for (const auto* action : {"NEXT_TAB", "PREV_TAB"}) {
        const auto result = list.dispatch(action);
        REQUIRE(result);
        CHECK(result->action == action);
        CHECK(result->entry_id == 2);
    }
}

TEST_CASE(
    "detail list generates dynamic details only for the selected row", "[unit][detail_list]") {
    std::vector<int> described;
    detail_list list(
        "Professions", "TEST",
        {{{0, {}},
          "No matches",
          {{41, "First", {}, {}}, {57, "Second", {}, {}}},
          [&](int id) {
              described.push_back(id);
              return id == 41 ? "One\nTwo\nThree" : "One";
          }}},
        {});

    list.set_viewport(2, 1, 20);
    list.dispatch("TEXT_SCROLL_DOWN");
    CHECK(list.detail_offset() == 1);
    list.set_viewport(2, 2, 30);
    CHECK(described == std::vector<int>{41});

    list.dispatch("DOWN");
    list.dispatch("TEXT_SCROLL_DOWN");
    CHECK(list.detail_offset() == 0);
    REQUIRE(list.set_entries(0, {}));
    CHECK(described == std::vector<int>{41, 57});
}

TEST_CASE("detail list gates each action independently of row styling", "[unit][detail_list]") {
    detail_list list(
        "Samples", "TEST",
        {{{0, "Entries"},
          {},
          {{1, "Browse only", {}, {}}, {2, "Actionable", {}, {}}, {3, "Muted", {}, {}, true}}},
         {{1, "Empty"}, "No entries", {}}},
        {});
    std::vector<int> activated;
    list.add_action(
        {"CONFIRM",
         {},
         [&](std::optional<int> id) {
             activated.push_back(id.value());
             return true;
         },
         [](std::optional<int> id) { return id == 2; }});
    list.add_action(
        {"SAMPLE",
         {},
         [&](std::optional<int> id) {
             activated.push_back(id.value());
             CHECK(list.set_entries(0, {{3, "Updated", {}, {}, true}, {2, "Actionable", {}, {}}}));
             return false;
         },
         [](std::optional<int> id) { return id == 3; }});
    list.add_action(
        {"EMPTY_TAB_ACTION",
         {},
         [](std::optional<int>) { return true; },
         [&](std::optional<int> id) { return list.active_tab() == 1 && !id; }});
    CHECK_FALSE(list.dispatch("CONFIRM"));
    CHECK_FALSE(list.dispatch("SAMPLE"));
    CHECK_FALSE(list.dispatch("EMPTY_TAB_ACTION"));
    list.dispatch("DOWN");
    const auto result = list.dispatch("CONFIRM");
    REQUIRE(result);
    CHECK(result->entry_id == 2);
    list.dispatch("DOWN");
    CHECK_FALSE(list.dispatch("CONFIRM"));
    CHECK_FALSE(list.dispatch("SAMPLE"));
    CHECK(list.selected_id() == 3);
    list.dispatch("NEXT_TAB");
    CHECK_FALSE(list.dispatch("CONFIRM"));
    const auto tab_action = list.dispatch("EMPTY_TAB_ACTION");
    REQUIRE(tab_action);
    CHECK(tab_action->action == "EMPTY_TAB_ACTION");
    CHECK_FALSE(tab_action->entry_id);
    const auto cancelled = list.dispatch("QUIT");
    REQUIRE(cancelled);
    CHECK(cancelled->action == "QUIT");
    CHECK_FALSE(cancelled->entry_id);
    CHECK(activated == std::vector<int>{2, 3});
}

TEST_CASE("detail list gives saved shortcuts precedence across tabs", "[unit][detail_list]") {
    detail_list list(
        "Samples", "TEST",
        {{{0, "Passive"}, {}, {{1, "Browse", {}, "One\nTwo\nThree", false, c_white, ']'}}},
         {{1, "Active"}, {}, {{2, "Activate", {}, {}, false, c_white, 'a'}}}},
        {});
    list.set_viewport(1, 1, 20);
    list.add_action(
        {"CONFIRM",
         {},
         [](std::optional<int>) { return true; },
         [](std::optional<int> id) { return id == 2; }});
    CHECK_FALSE(list.dispatch("TEXT_SCROLL_DOWN", ']'));
    CHECK(list.detail_offset() == 0);
    CHECK_FALSE(list.dispatch("TEXT_SCROLL_DOWN", '9'));
    CHECK(list.detail_offset() == 1);
    const auto activated = list.dispatch("ANY_INPUT", 'a');
    REQUIRE(activated);
    CHECK(activated->action == "CONFIRM");
    CHECK(activated->entry_id == 2);
    CHECK(list.selected_id() == 1);
    REQUIRE(list.set_entries(1, {{2, "Updated", {}, {}, false, c_white, 'b'}}));
    CHECK_FALSE(list.dispatch("ANY_INPUT", 'a'));
    REQUIRE(list.dispatch("ANY_INPUT", 'b'));
}

TEST_CASE(
    "tab-local detail shortcuts restore the targeted row after a refresh", "[unit][detail_list]") {
    detail_list list(
        "Samples", "TEST",
        {{{0, "Active"}, {}, {{1, "First", {}, {}}, {2, "Second", {}, {}, false, c_white, 'b'}}},
         {{1, "Passive"}, {}, {{3, "Passive", {}, {}, false, c_white, 'a'}}}},
        {.local_shortcuts = true});
    list.add_action(
        {"CONFIRM",
         {},
         [](std::optional<int>) { return true; },
         [](std::optional<int> id) { return id == 2; }});
    CHECK_FALSE(list.dispatch("ANY_INPUT", 'a'));
    CHECK(list.selected_id() == 1);
    const auto chosen = list.dispatch("ANY_INPUT", 'b');
    REQUIRE(chosen);
    CHECK(chosen->entry_id == 2);
    REQUIRE(list.set_entries(0, {{2, "Updated", {}, {}}, {1, "First", {}, {}}}));
    CHECK(list.selected_id() == 2);
    list.dispatch("NEXT_TAB");
    CHECK_FALSE(list.dispatch("ANY_INPUT", 'b'));
    CHECK(list.selected_id() == 3);
}

TEST_CASE("grouped detail navigation uses rendered rows", "[unit][detail_list]") {
    detail_list list(
        "Entries", "TEST",
        {{{0, {}},
          "No matches",
          {},
          {},
          {{"First", {{1, "One", {}, "A\nB\nC"}, {2, "Two", {}, {}}}},
           {"Empty", {}},
           {"Second", {{3, "Three", {}, {}}, {4, "Four", {}, {}}}}}}},
        {});
    list.set_viewport(3, 1, 20);
    REQUIRE(list.selected_id() == 1);
    CHECK(list.list_offset() == 0);
    list.dispatch("TEXT_SCROLL_DOWN");
    CHECK(list.detail_offset() == 1);
    CHECK(list.selected_id() == 1);
    list.dispatch("DOWN");
    CHECK(list.selected_id() == 2);
    list.dispatch("DOWN");
    CHECK(list.selected_id() == 3);
    CHECK(list.list_offset() == 3);
    list.dispatch("UP");
    CHECK(list.selected_id() == 2);
    list.dispatch("PAGE_DOWN");
    CHECK(list.selected_id() == 3);
    list.dispatch("END");
    CHECK(list.selected_id() == 4);
    list.set_viewport(7, 2, 40);
    CHECK(list.list_offset() == 0);
    list.dispatch("HOME");
    CHECK(list.selected_id() == 1);
}

TEST_CASE("grouped detail filtering retains focus and caller selections", "[unit][detail_list]") {
    std::vector<detail_list::section> groups{
        {"Travel", {{1, "One", {}, {}}, {2, "Two", {}, {}}}}, {"Tools", {{3, "Three", {}, {}}}}};
    detail_list
        list("Entries", "TEST", {{{0, {}}, "No matches", {}, {}, groups}},
             {.indicators = detail_list::selection_mode::multiple});
    std::vector<int> committed{1};
    list.add_action(
        {"CONFIRM",
         {},
         [&](auto id) {
             committed.push_back(*id);
             return false;
         },
         [](auto id) { return id && *id != 2; }});
    list.dispatch("DOWN");
    list.dispatch("CONFIRM");
    CHECK(committed == std::vector<int>{1});
    REQUIRE(list.set_sections(0, {{"Travel", {{2, "Two", {}, {}}}}, {"Tools", {}}}));
    CHECK(list.selected_id() == 2);
    REQUIRE(list.set_sections(0, {groups.back()}));
    CHECK(list.selected_id() == 3);
    list.dispatch("CONFIRM");
    CHECK(committed == std::vector<int>{1, 3});
    REQUIRE(list.set_sections(0, {{"Empty", {}}}));
    CHECK_FALSE(list.selected_id());
    list.dispatch("CONFIRM");
    CHECK(committed == std::vector<int>{1, 3});
    REQUIRE(list.set_sections(0, groups));
    CHECK(list.selected_id() == 1);
    list.dispatch("END");
    CHECK(list.selected_id() == 3);
}
