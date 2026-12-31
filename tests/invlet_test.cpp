#include "avatar.h"
#include "catch/catch.hpp"
#include "game_inventory.h"
#include "item.h"
#include "item_contents.h"
#include "json.h"

#include <sstream>

// Pickup, equipment and avatar serialization consult the active game and map.
TEST_CASE("Manual inventory letters", "[integration][invlet]") {
    avatar survivor;
    auto& first = survivor.i_add(item::spawn("tshirt"));
    first.set_favorite(true);
    survivor.inv_restack();
    CHECK(first.invlet == 0);
    game_menus::inv::reassign_letter(survivor, first, 'w');
    first.set_favorite(false);
    game_menus::inv::reassign_letter(survivor, first, 'w');
    REQUIRE(survivor.inv_assigned_invlet().at('w') == first.typeId());

    SECTION("clearing releases the reservation even on reacquisition") {
        auto removed = first.detach();
        auto& second = survivor.i_add(item::spawn("tshirt"));
        CHECK(second.invlet == 'w');
        game_menus::inv::reassign_letter(survivor, second, 0);
        CHECK_FALSE(survivor.inv_assigned_invlet().contains('w'));
        second.detach();
        CHECK(survivor.i_add(std::move(removed)).invlet == 0);
    }
    SECTION("changing ownership leaves no implicit swap") {
        auto& other = survivor.i_add(item::spawn("rock"));
        game_menus::inv::reassign_letter(survivor, other, 'k');
        game_menus::inv::reassign_letter(survivor, other, 'w');
        CHECK(first.invlet == 0);
        CHECK_FALSE(survivor.inv_assigned_invlet().contains('k'));
        CHECK(survivor.invlet_to_item('w') == &other);
        other.detach();
        survivor.inv_restack();
        CHECK(first.invlet == 0);
    }
    SECTION("a keyed copy survives a merge and follows a split into equipment") {
        auto& other = survivor.i_add(item::spawn("tshirt"), false);
        game_menus::inv::reassign_letter(survivor, other, 'w');
        survivor.inv_restack();
        REQUIRE(survivor.inv_size() == 1);
        CHECK(survivor.inv_const_stack(0).front() == &other);
        CHECK(first.invlet == 0);
        REQUIRE(survivor.wear_possessed(other, false));
        survivor.inv_restack();
        CHECK(other.invlet == 'w');
        CHECK(first.invlet == 0);
        REQUIRE(survivor.wield(other));
        survivor.inv_restack();
        CHECK(other.invlet == 'w');
        CHECK(first.invlet == 0);
    }
    SECTION("new save preserves a later keyed copy and its reservation") {
        auto& second = survivor.i_add(item::spawn("tshirt"), false);
        second.set_favorite(true);
        game_menus::inv::reassign_letter(survivor, second, 'w');
        std::stringstream buffer;
        JsonOut writer(buffer);
        survivor.serialize(writer);
        avatar loaded;
        JsonIn reader(buffer);
        loaded.deserialize(reader);
        loaded.inv_restack();
        REQUIRE(loaded.invlet_to_item('w'));
        CHECK(loaded.invlet_to_item('w')->is_favorite);
        CHECK(loaded.inv_assigned_invlet().at('w') == first.typeId());
    }
    SECTION("a Ready hotkey stays on the selected magazine across restacking") {
        auto gear = item::spawn("chestpouch");
        auto& holder = *gear;
        holder.put_in(item::spawn("stanag30"));
        holder.put_in(item::spawn("stanag30"));
        survivor.worn.push_back(std::move(gear));
        survivor.reset_encumbrance();
        const auto contents = holder.contents.all_items_top();
        REQUIRE(contents.size() == 2);
        game_menus::inv::reassign_letter(survivor, *contents[1], 'm');
        auto& spare = survivor.i_add(item::spawn("stanag30"));
        survivor.inv_restack();
        CHECK(survivor.invlet_to_item('m') == nullptr);
        CHECK(survivor.manual_hotkey_owner('m') == contents[1]);
        CHECK(contents[0]->invlet == 0);
        CHECK(contents[1]->invlet == 'm');
        CHECK(spare.invlet == 0);

        game_menus::inv::reassign_letter(survivor, spare, 'm');
        survivor.inv_restack();
        CHECK(survivor.manual_hotkey_owner('m') == &spare);
        CHECK(contents[1]->invlet == 0);
        game_menus::inv::reassign_letter(survivor, spare, 0);
        survivor.inv_restack();
        CHECK(survivor.manual_hotkey_owner('m') == nullptr);
        CHECK_FALSE(survivor.inv_assigned_invlet().contains('m'));
    }
    SECTION("partial charge split leaves one binding") {
        auto& ammo = survivor.i_add(item::spawn("9mm", calendar::turn, 20));
        game_menus::inv::reassign_letter(survivor, ammo, 'a');
        auto split = ammo.split(5);
        CHECK(split->invlet == 0);
        CHECK(ammo.invlet == 'a');
        survivor.i_add(std::move(split));
        CHECK(survivor.invlet_to_item('a') == &ammo);
    }
}
