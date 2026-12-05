#include "catch/catch.hpp"
#include "ui/detail_list.h"
#include "ui/tab_navigation.h"

#include <optional>
#include <string>
#include <vector>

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

TEST_CASE(
    "detail list dispatches available actions but does not activate on cancel",
    "[unit][detail_list]") {
    detail_list list(
        "Samples", "TEST",
        {{{0, "Entries"}, {}, {{1, "Enabled", {}, {}}, {2, "Unavailable", {}, {}, false}}},
         {{1, "Empty"}, "No entries", {}}},
        {});
    std::vector<int> activated;
    list.add_action(
        {"CONFIRM", {}, [&](std::optional<int> id) {
             activated.push_back(id.value());
             return true;
         }});
    list.add_action(
        {"SAMPLE",
         {},
         [&](std::optional<int> id) {
             activated.push_back(id.value());
             return false;
         },
         [](std::optional<int> id) { return id == 1; }});
    CHECK_FALSE(list.dispatch("SAMPLE"));
    CHECK(list.selected_id() == 1);
    const auto result = list.dispatch("CONFIRM");
    REQUIRE(result);
    CHECK(result->entry_id == 1);
    list.dispatch("DOWN");
    CHECK(list.selected_id() == 2);
    CHECK_FALSE(list.dispatch("CONFIRM"));
    CHECK_FALSE(list.dispatch("SAMPLE"));
    list.dispatch("NEXT_TAB");
    CHECK_FALSE(list.dispatch("CONFIRM"));
    const auto cancelled = list.dispatch("QUIT");
    REQUIRE(cancelled);
    CHECK(cancelled->action == "QUIT");
    CHECK_FALSE(cancelled->entry_id);
    CHECK(activated == std::vector<int>{1, 1});
}
