#include "catch/catch.hpp"
#include "dependency_tree.h"
#include "stringmaker.h"

#include <vector>

TEST_CASE("resolve_content_pack_selection", "[unit][dependency_tree]") {
    const mod_id core("core");
    const mod_id shared("shared");
    const mod_id first("first");
    const mod_id second("second");
    const mod_id unrelated("unrelated");
    dependency_tree tree;

    SECTION("Load a shared transitive dependency once and keep unrelated roots in order") {
        tree.init(
            {{core, {}}, {shared, {core}}, {first, {shared}}, {second, {shared}}, {unrelated, {}}},
            {});

        const std::vector<mod_id> expected = {core, shared, second, unrelated, first};
        CHECK(tree.resolve({core, second, unrelated, first, second}) == expected);
    }

    SECTION("Move a requested dependency before its dependent") {
        tree.init({{first, {second}}, {second, {}}}, {});

        const std::vector<mod_id> expected = {second, first};
        CHECK(tree.resolve({first, second}) == expected);
    }

    SECTION("Report the path to a missing pack") {
        tree.init({{first, {second}}, {second, {shared}}, {unrelated, {}}}, {});

        CHECK_THROWS_WITH(tree.resolve({first}), Catch::Contains("first -> second -> shared"));
        CHECK(tree.resolve({unrelated}) == std::vector<mod_id>{unrelated});
    }

    SECTION("Report the error from an unavailable pack") {
        tree.init({{first, {shared}}, {unrelated, {}}}, {}, {{shared, "Invalid manifest"}});

        CHECK_THROWS_WITH(
            tree.resolve({first}),
            Catch::Contains("first -> shared") && Catch::Contains("Invalid manifest"));
        CHECK(tree.resolve({unrelated}) == std::vector<mod_id>{unrelated});
    }

    SECTION("Report a dependency cycle with its path from the requested pack") {
        tree.init({{first, {second}}, {second, {shared}}, {shared, {second}}}, {});

        CHECK_THROWS_WITH(
            tree.resolve({first}), Catch::Contains("first -> second -> shared -> second"));
    }

    SECTION("Reject a conflict between dependencies of separate requested packs") {
        tree.init(
            {{core, {}}, {first, {shared}}, {shared, {}}, {second, {unrelated}}, {unrelated, {}}},
            {{unrelated, {shared}}});

        const std::vector<mod_id> expected = {core, shared, first};
        CHECK(tree.resolve({core, first}) == expected);
        CHECK_THROWS_WITH(
            tree.resolve({core, first, second}),
            Catch::Contains("first -> shared") && Catch::Contains("second -> unrelated"));
    }
}
