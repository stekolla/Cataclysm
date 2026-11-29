#include "avatar.h"
#include "bodypart.h"
#include "cata_utility.h"
#include "catch/catch.hpp"
#include "game.h"
#include "options_helpers.h"
#include "player_helpers.h"

/// A fatal turn hands control back to the session loop so it can reload the save
/// after the turn has unwound, without running permanent-death cleanup.
TEST_CASE("avatar death ends the turn and queues a reload", "[death][save]") {
    const auto reload_on_death = override_option("RELOAD_ON_CHARACTER_DEATH", "true");
    const auto restore_quit_status = restore_on_out_of_scope(g->uquit);
    g->uquit = QUIT_NO;
    clear_avatar();
    const auto restore_avatar = on_out_of_scope([] { clear_avatar(); });

    auto& avatar = get_avatar();
    avatar.set_part_hp_cur(bodypart_id("head"), 0);
    REQUIRE(avatar.is_dead_state());

    REQUIRE(g->do_turn());
    CHECK(g->uquit == QUIT_RELOAD);
    CHECK(avatar.is_dead_state());
}
