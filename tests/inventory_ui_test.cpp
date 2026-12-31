#include "advanced_inv_pane.h"
#include "avatar.h"
#include "catch/catch.hpp"
#include "input.h"
#include "inventory_ui.h"
#include "item.h"
#include "ui/inventory_browser.h"

TEST_CASE(
    "inventory selector restores consume selection by item type",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto bandages = item::spawn("bandages");
    auto heroin = item::spawn("heroin");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, heroin.get());
    selector.add_item(selector.own_inv_column, bandages.get());

    REQUIRE(selector.select_item_type(bandages->typeId()));
    CHECK(selector.get_selected().any_item()->typeId() == bandages->typeId());
}

TEST_CASE(
    "inventory selector rejects saved position when the type changed",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto inventory_bandages = item::spawn("bandages");
    auto map_heroin = item::spawn("heroin");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, inventory_bandages.get());
    selector.add_item(selector.map_column, map_heroin.get());

    REQUIRE(selector.select_item_type(map_heroin->typeId(), 1));
    const auto stale_position = selector.get_selection_position();
    REQUIRE(selector.select(inventory_bandages.get()));

    CHECK_FALSE(
        selector.select_position_if_item_type(stale_position, inventory_bandages->typeId()));
    CHECK(selector.get_selected().any_item() == inventory_bandages.get());
}

TEST_CASE(
    "inventory selector restores saved row before same type fallback in the same column",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto inventory_bandages = item::spawn("bandages");
    auto first_map_bandages = item::spawn("bandages");
    auto second_map_bandages = item::spawn("bandages");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, inventory_bandages.get());
    selector.add_item(selector.map_column, first_map_bandages.get());
    selector.add_item(selector.map_column, second_map_bandages.get());

    REQUIRE(selector.select_item_type(first_map_bandages->typeId(), 1));
    REQUIRE(selector.select(second_map_bandages.get()));
    const auto saved_position = selector.get_selection_position();
    REQUIRE(selector.select(inventory_bandages.get()));

    REQUIRE(selector.restore_selection(saved_position, second_map_bandages->typeId()));
    CHECK(selector.get_selected().any_item() == second_map_bandages.get());
}

TEST_CASE(
    "inventory selector type fallback starts in the saved column",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto inventory_bandages = item::spawn("bandages");
    auto map_heroin = item::spawn("heroin");
    auto map_bandages = item::spawn("bandages");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, inventory_bandages.get());
    selector.add_item(selector.map_column, map_heroin.get());
    selector.add_item(selector.map_column, map_bandages.get());

    REQUIRE(selector.select_item_type(map_heroin->typeId(), 1));
    const auto stale_position = selector.get_selection_position();
    REQUIRE(selector.select(inventory_bandages.get()));

    REQUIRE(selector.restore_selection(stale_position, map_bandages->typeId()));
    CHECK(selector.get_selected().any_item() == map_bandages.get());
}

TEST_CASE(
    "inventory selector type fallback resumes default order after saved column",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto inventory_bandages = item::spawn("bandages");
    auto gear_bandages = item::spawn("bandages");
    auto map_heroin = item::spawn("heroin");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, inventory_bandages.get());
    selector.add_item(selector.own_gear_column, gear_bandages.get());
    selector.add_item(selector.map_column, map_heroin.get());

    REQUIRE(selector.select_item_type(map_heroin->typeId(), 1));
    const auto stale_position = selector.get_selection_position();

    REQUIRE(selector.restore_selection(stale_position, inventory_bandages->typeId()));
    CHECK(selector.get_selected().any_item() == inventory_bandages.get());
}

TEST_CASE(
    "inventory selector does not restore a stale row when saved type is gone",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto inventory_aspirin = item::spawn("aspirin");
    auto inventory_heroin = item::spawn("heroin");
    auto map_heroin = item::spawn("heroin");
    auto missing_bandages = item::spawn("bandages");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, inventory_aspirin.get());
    selector.add_item(selector.own_inv_column, inventory_heroin.get());
    selector.add_item(selector.map_column, map_heroin.get());

    REQUIRE(selector.select_item_type(map_heroin->typeId(), 1));
    const auto stale_position = selector.get_selection_position();

    selector.clear_items();
    selector.add_item(selector.own_inv_column, inventory_aspirin.get());
    selector.add_item(selector.own_inv_column, inventory_heroin.get());
    selector.add_item(selector.map_column, map_heroin.get());
    REQUIRE(selector.select_item_type(map_heroin->typeId(), 1));
    const auto expected_entries = selector.own_inv_column.get_entries([](const auto& entry) {
        return entry.is_selectable();
    });
    const auto expected_default = expected_entries.front()->any_item();

    CHECK_FALSE(selector.restore_selection(stale_position, missing_bandages->typeId()));
    CHECK(selector.get_selected().any_item() == expected_default);
}

TEST_CASE(
    "inventory selector falls back from out of range saved row", "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto inventory_bandages = item::spawn("bandages");
    auto map_bandages = item::spawn("bandages");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, inventory_bandages.get());
    selector.add_item(selector.map_column, map_bandages.get());

    REQUIRE(selector.select_item_type(map_bandages->typeId(), 1));
    auto invalid_position = selector.get_selection_position();
    invalid_position.second = 999;
    REQUIRE(selector.select(inventory_bandages.get()));

    REQUIRE(selector.restore_selection(invalid_position, map_bandages->typeId()));
    CHECK(selector.get_selected().any_item() == map_bandages.get());
}

TEST_CASE(
    "inventory selector falls back from invalid saved consume column",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    auto inventory_bandages = item::spawn("bandages");
    auto map_bandages = item::spawn("bandages");

    auto selector = inventory_selector(dummy);
    selector.add_item(selector.own_inv_column, inventory_bandages.get());
    selector.add_item(selector.map_column, map_bandages.get());

    REQUIRE(selector.select(inventory_bandages.get()));
    const auto invalid_position = std::pair<size_t, size_t>{99, 0};

    REQUIRE(selector.restore_selection(invalid_position, map_bandages->typeId()));
    CHECK(selector.get_selected().any_item() == inventory_bandages.get());
}

TEST_CASE(
    "inventory selector populates the name cache and sorts deterministically",
    "[data][inventory][ui][consume]") {
    auto dummy = avatar{};

    // Two comestibles share the "food" category, so their relative order is
    // decided purely by the name tiebreak in the sort comparator.
    auto orange_soda = item::spawn("orangesoda");
    auto maple_syrup = item::spawn("syrup");
    REQUIRE(orange_soda->tname(1) != maple_syrup->tname(1));

    auto selector = inventory_selector(dummy);
    // Add in non-alphabetical order so the sort has to reorder them.
    selector.add_item(selector.own_inv_column, orange_soda.get());
    selector.add_item(selector.own_inv_column, maple_syrup.get());

    // Triggers prepare_paging(): refreshes cached_name and sorts the column.
    REQUIRE(selector.select_item_type(maple_syrup->typeId()));

    const auto selectable = [](const auto& entry) { return entry.is_selectable(); };
    const auto entries = selector.own_inv_column.get_entries(selectable);
    REQUIRE(entries.size() == 2);
    // Precondition: both items must share a category so the name comparison (not the
    // category sort) decides their order; otherwise the order check below could pass
    // via category ordering and silently stop covering the regression.
    REQUIRE(entries.front()->get_category_ptr() == entries.back()->get_category_ptr());

    // Regression for #9713: PR #9038 dropped the only update_cache() call, leaving
    // cached_name empty so the alphabetic tiebreak was dead and equal-keyed comestibles
    // sorted in an unspecified order that differs across stdlib implementations.
    REQUIRE_FALSE(entries.front()->cached_name.empty());
    CHECK(entries.front()->cached_name == entries.front()->any_item()->tname(1));

    // The column is now ordered by name deterministically.
    CHECK(entries.front()->any_item()->tname(1) < entries.back()->any_item()->tname(1));
}

TEST_CASE(
    "Inventory browser reserves commands before letter lookup", "[data][inventory][ui][invlet]") {
    auto context = inventory_browser::make_context();
    const auto action = [&](char key) {
        return context.input_to_action(input_event(key, input_event_t::keyboard));
    };
    CHECK(action('w') == "WIELD");
    CHECK(action('W') == "WEAR");
    CHECK(action('r') == "RELOAD");
    CHECK(action('a') == "ACTIVATE");
    CHECK(action('d') == "DROP");
    CHECK(action('*') == "TOGGLE_FAVORITE");
    CHECK(action('=') == "REASSIGN");
    CHECK(action('\'') == "LOOKUP_HOTKEY");
    CHECK(action('[') == "TEXT_SCROLL_UP");
    CHECK(action(']') == "TEXT_SCROLL_DOWN");
    CHECK(inventory_browser::shortcut(context, 'w') == "'w");
    CHECK(inventory_browser::shortcut(context, 'z') == "z");
    CHECK(inventory_browser::shortcut(context, 0).empty());
}

TEST_CASE(
    "Transfer keeps global weight order and remembers category folds", "[data][inventory][ui]") {
    auto heavy = item::spawn("rock");
    auto light = item::spawn("rock");
    auto middle = item::spawn("tshirt");
    advanced_inventory_pane pane;
    pane.items.emplace_back(heavy.get(), 0, 1, AIM_CENTER, false);
    pane.items.emplace_back(light.get(), 0, 1, AIM_EAST, false);
    pane.items.emplace_back(middle.get(), 1, 1, AIM_CENTER, false);
    pane.items[0].weight = 10_kilogram;
    pane.items[1].weight = 1_kilogram;
    pane.items[2].weight = 5_kilogram;
    pane.rebuild();
    REQUIRE(pane.tree.navigate("HOME", 5, {}));
    pane.toggle_group();
    REQUIRE(pane.tree.rows() == 3);

    // Supply the sorted stacks just as recalc_pane does.
    pane.sortby = SORTBY_WEIGHT;
    std::swap(pane.items[1], pane.items[2]);
    pane.rebuild();
    REQUIRE(pane.tree.rows() == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK_FALSE(pane.tree.at(i).group);
        CHECK(pane.tree.at(i).entry == i);
    }
    REQUIRE(pane.get_cur_item_ptr() == &pane.items[1]);

    pane.sortby = SORTBY_CATEGORY;
    std::swap(pane.items[1], pane.items[2]);
    pane.rebuild();
    REQUIRE(pane.tree.rows() == 3);
    CHECK(pane.tree.at(0).group);
    CHECK_FALSE(pane.tree.at(0).expanded);
    CHECK(pane.get_cur_item_ptr() == &pane.items[2]);
}
