#include "item_factory_test.h"

#include "catch/catch.hpp"
#include "debug.h"
#include "item_factory.h"
#include "itype.h"
#include "json.h"
#include "type_id.h"

#include <fstream>
#include <memory>
#include <ranges>
#include <sstream>

namespace item_factory_test {

TEST_CASE("missing_item_lookup_does_not_register_a_definition", "[item_factory][data]") {
    const auto count = item_controller->all().size();
    const auto runtime = item_controller->get_runtime_types();
    const auto next = item_controller->create_artifact_id();
    REQUIRE_FALSE(next.is_valid());
    for (int i = 0; i < 2; ++i) {
        const auto error = capture_debugmsg_during([&] { (void)next.obj(); });
        CHECK(error.find("Missing item definition: " + next.str()) != std::string::npos);
        CHECK_FALSE(next.is_valid());
    }
    CHECK(item_controller->all().size() == count);
    CHECK(item_controller->get_runtime_types() == runtime);
    CHECK(item_controller->create_artifact_id() == next);
}

TEST_CASE("missing_item_validation_is_independent_of_save_recovery", "[item_factory][data]") {
    Item_factory factory;
    auto input = std::istringstream(R"([
        {"type":"COMESTIBLE","id":"test_food","name":"food","tool":"test_missing",
         "milling":{"into":"test_missing"}},
        {"type":"MAGAZINE","id":"test_mag","name":"mag","ammo_type":"9mm","default_ammo":"test_missing"},
        {"type":"TOOLMOD","id":"test_mod","name":"mod","magazine_adaptor":[["9mm",["test_missing"]]],
         "magazines":[["9mm",["test_missing"]]]}
    ])");
    auto reader = JsonIn(input);
    auto entries = reader.get_array();
    factory.load_comestible(entries.next_object(), TEST_ITEM_SOURCE);
    factory.load_magazine(entries.next_object(), TEST_ITEM_SOURCE);
    factory.load_toolmod(entries.next_object(), TEST_ITEM_SOURCE);
    factory.finalize();
    const auto validate = [&] {
        return capture_debugmsg_during([&] { factory.check_definitions(); });
    };
    const auto errors = validate();
    CHECK(errors.find("type to mill into is invalid: test_missing") != std::string::npos);
    CHECK(errors.find("invalid tool property test_missing") != std::string::npos);
    CHECK(errors.find("invalid default_ammo test_missing") != std::string::npos);
    CHECK(errors.find("invalid magazine test_missing in magazine adapter") != std::string::npos);
    CHECK(errors.find("does not exist") != std::string::npos);
    CHECK(errors.find("counted by charges") == std::string::npos);
    CHECK(errors.find("Missing item definition") == std::string::npos);
    capture_debugmsg_during([&] { factory.resolve_saved_type(itype_id("test_missing")); });
    CHECK(validate() == errors);
    CHECK(factory.get_runtime_types().empty());
    CHECK(factory.all().size() == 3);
}

TEST_CASE("load_tool_use_action", "[item_factory][data]") {
    std::ifstream file(TEST_ITEM_JSON_FILENAME, std::ios::binary);
    JsonIn jsin(file);
    JsonObject all_test_items(jsin.get_object());
    Item_factory test_factory;

    JsonObject test_extends = all_test_items.get_object(TEST_MEMBER_EXTENDS);
    test_extends.allow_omitted_members();
    JsonObject test_sets = all_test_items.get_object(TEST_MEMBER_SETS);
    test_sets.allow_omitted_members();

    SECTION(BASE_MEMBER_IS_STRING) {
        JsonObject test_base_item = all_test_items.get_object(BASE_MEMBER_IS_STRING);
        test_base_item.allow_omitted_members();

        test_factory.load_tool(test_base_item, TEST_ITEM_SOURCE);

        SECTION(TEST_MEMBER_EXTENDS) {
            test_factory.load_tool(test_extends, TEST_ITEM_SOURCE);
            test_factory.finalize();

            const itype* test_item = get_item(test_factory, BASE_ITEM_NAME);
            REQUIRE(test_item->can_use(BASE_IUSE_ID));

            test_item = get_item(test_factory, TEST_ITEM_NAME);
            REQUIRE(test_item->can_use(BASE_IUSE_ID));
            REQUIRE(test_item->can_use(TEST_IUSE_ID));
        }

        SECTION(TEST_MEMBER_SETS) {
            test_factory.load_tool(test_sets, TEST_ITEM_SOURCE);
            test_factory.finalize();

            const itype* test_item = get_item(test_factory, BASE_ITEM_NAME);
            REQUIRE(test_item->can_use(BASE_IUSE_ID));

            test_item = get_item(test_factory, TEST_ITEM_NAME);
            REQUIRE(!test_item->can_use(BASE_IUSE_ID));
            REQUIRE(test_item->can_use(TEST_IUSE_ID));
        }

        // TODO: Implement delete if needed?
    }

    SECTION(BASE_MEMBER_IS_ARRAY) {
        JsonObject test_base_item = all_test_items.get_object(BASE_MEMBER_IS_ARRAY);
        test_base_item.allow_omitted_members();

        test_factory.load_tool(test_base_item, TEST_ITEM_SOURCE);

        SECTION(TEST_MEMBER_EXTENDS) {
            test_factory.load_tool(test_extends, TEST_ITEM_SOURCE);
            test_factory.finalize();

            const itype* test_item = get_item(test_factory, BASE_ITEM_NAME);
            REQUIRE(test_item->can_use(BASE_IUSE_ID));

            test_item = get_item(test_factory, TEST_ITEM_NAME);
            REQUIRE(test_item->can_use(BASE_IUSE_ID));
            REQUIRE(test_item->can_use(TEST_IUSE_ID));
        }

        SECTION(TEST_MEMBER_SETS) {
            test_factory.load_tool(test_sets, TEST_ITEM_SOURCE);
            test_factory.finalize();

            const itype* test_item = get_item(test_factory, BASE_ITEM_NAME);
            REQUIRE(test_item->can_use(BASE_IUSE_ID));

            test_item = get_item(test_factory, TEST_ITEM_NAME);
            REQUIRE(!test_item->can_use(BASE_IUSE_ID));
            REQUIRE(test_item->can_use(TEST_IUSE_ID));
        }

        // TODO: Implement delete if needed?
    }

    SECTION(BASE_MEMBER_MISSING) {
        JsonObject test_base_item = all_test_items.get_object(BASE_MEMBER_MISSING);
        test_base_item.allow_omitted_members();

        test_factory.load_tool(test_base_item, TEST_ITEM_SOURCE);

        SECTION(TEST_MEMBER_EXTENDS) {
            test_factory.load_tool(test_extends, TEST_ITEM_SOURCE);
            test_factory.finalize();

            const itype* test_item = get_item(test_factory, BASE_ITEM_NAME);
            REQUIRE(test_item->has_use() == false);

            test_item = get_item(test_factory, TEST_ITEM_NAME);
            REQUIRE(test_item->can_use(TEST_IUSE_ID));
        }

        SECTION(TEST_MEMBER_SETS) {
            test_factory.load_tool(test_sets, TEST_ITEM_SOURCE);
            test_factory.finalize();

            const itype* test_item = get_item(test_factory, BASE_ITEM_NAME);
            REQUIRE(test_item->has_use() == false);

            test_item = get_item(test_factory, TEST_ITEM_NAME);
            REQUIRE(test_item->can_use(TEST_IUSE_ID));
        }
    }


    all_test_items.allow_omitted_members();
    file.close();
}

/// Checks that every item with prying quality offers the "Pry crate, window or door" action.
/// Door examine and the activate menu look only for that action, so a crash axe (prying 2) could
/// not pry (#10930). Walks every loaded item type with PRY >= 1, e.g. crash_axe, and expects the
/// CROWBAR use.
TEST_CASE("items_with_prying_quality_can_pry", "[item_factory][data]") {
    using namespace std::views;
    const auto pry = quality_id("PRY");
    const auto has_pry = [&](const itype* type) -> bool {
        return type->qualities.contains(pry) && type->qualities.at(pry) > 0;
    };
    for (const auto* type : item_controller->all() | filter(has_pry)) {
        CAPTURE(type->get_id());
        CHECK(type->can_use("CROWBAR"));
    }
}

auto get_item(Item_factory& test_factory, const std::string& name) -> const itype* {
    std::vector<const itype*> test_items = test_factory.find([&name](const itype& item) {
        return item.get_id() == itype_id(name);
    });

    REQUIRE(test_items.size() == 1);
    return test_items[0];
}

} // namespace item_factory_test
