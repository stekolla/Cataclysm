#include "avatar.h"
#include "catch/catch.hpp"
#include "game.h"
#include "item.h"
#include "item_contents.h"
#include "itype.h"
#include "mutation.h"
#include "newcharacter.h"
#include "pldata.h"
#include "profession.h"
#include "ret_val.h"
#include "scenario.h"
#include "state_helpers.h"
#include "string_id.h"
#include "type_id.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(__EMSCRIPTEN__)
#    include "cached_options.h"
#    include "cata_utility.h"
#    include "catacharset.h"
#    include "input.h"
#    include "options.h"
#    include "options_helpers.h"
#    include "output.h"
#    include "sdl_wrappers.h"
#    include "sdltiles.h"
#    include "tileset_loading.h"
#    include "ui_manager.h"

#    include <SDL3/SDL.h>
#endif

static auto operator<<(std::ostream& s, const std::vector<trait_id>& v) -> std::ostream& {
    for (const auto& e : v) { s << e.c_str() << " "; }
    return s;
}

using starting_item_trait_set = std::vector<trait_id>;
using starting_item_trait_sets_t = std::vector<starting_item_trait_set>;

static auto starting_item_trait_sets(const std::vector<trait_id>& traits)
    -> starting_item_trait_sets_t {
    auto ret = starting_item_trait_sets_t{};
    for (const auto& trait : traits) { ret.push_back({trait}); }
    ret.insert(
        ret.end(),
        {
            {trait_id("ANTIWHEAT"), trait_id("MEATARIAN")},
            {trait_id("ANTIWHEAT"), trait_id("VEGETARIAN")},
            {trait_id("ANTIFRUIT"), trait_id("MEATARIAN")},
            {trait_id("ANTIFRUIT"), trait_id("ANTIJUNK")},
            {trait_id("ANTIWHEAT"), trait_id("ANTIJUNK")},
            {trait_id("LACTOSE"), trait_id("VEGETARIAN")},
            {trait_id("ANTIWHEAT"), trait_id("ANTIJUNK"), trait_id("MEATARIAN")},
        });
    return ret;
}

static auto try_set_traits(Character& ch, const std::vector<trait_id>& traits) -> bool {
    ch.clear_mutations();
    newcharacter::add_traits(ch); // mandatory prof/scen traits
    for (const auto& tr : traits) {
        if (newcharacter::has_conflicting_trait(ch, tr) || !g->scen->traitquery(tr)) {
            return false;
        } else if (!ch.has_trait(tr)) {
            ch.set_mutation(tr);
        }
    }
    return true;
}

static auto get_sanitized_player() -> avatar {
    // You'd think that this hp stuff would be in the c'tor...
    // But the ctor is called by game::game, before we load anatomies
    avatar ret = avatar();
    ret.set_body();
    ret.recalc_hp();

    // Set these to starving/parched so can_eat doesn't return TOO_FULL
    ret.set_stored_kcal(100);
    ret.set_thirst(10000);
    return ret;
}

struct failure {
    string_id<profession> prof;
    std::vector<trait_id> mut;
    itype_id item_name;
    std::string reason;
};

struct failure_by_profession {
    auto operator()(const failure& lhs, const failure& rhs) const -> bool {
        return lhs.prof < rhs.prof;
    }
};

// TODO: According to profiling (interrupt, backtrace, wait a few seconds, repeat) with a sample
// size of 20, 70% of the time is due to the call to Character::set_mutation in try_set_traits.
// When the mutation stuff isn't commented out, the test takes 110 minutes (not a typo)!

TEST_CASE("skin_tone_is_mandatory_with_default", "[integration][new_character][traits]") {
    clear_all_state();

    const auto skin_tone = std::string("skin_tone");
    const auto skin_lighter = trait_id("SKIN_LIGHTER");

    CHECK(mutation_type_exists(skin_tone));
    CHECK(mutation_type_is_mandatory(skin_tone));
    CHECK(mutation_type_swaps_on_conflict(skin_tone));
    CHECK(mutation_type_random_chance(skin_tone) == 0);

    const auto defaults = get_default_mutations_for_types();
    CHECK(std::ranges::any_of(defaults, [&](const auto& default_mutation) {
        return default_mutation.type_id == skin_tone && default_mutation.trait == skin_lighter;
    }));

    auto ch = get_sanitized_player();
    ch.clear_mutations();
    newcharacter::add_default_mutation_type_traits(ch);

    CHECK(ch.has_base_trait(skin_lighter));
    CHECK(ch.has_trait(skin_lighter));
}

/// The same skill resolver feeds the review and the playable avatar; overlap must not stack.
TEST_CASE("starting_skills_use_the_highest_grant", "[data][new_character]") {
    const auto mechanic = profession_id("mechanic");
    const auto mechanics = skill_id("mechanics");
    const auto driving = skill_id("driving");
    const std::array experience{
        newcharacter::background_id("amateur_mechanic"),
        newcharacter::background_id("electronics_hobbyist")};
    REQUIRE(mechanic.is_valid());
    CHECK(newcharacter::starting_skills(*mechanic, {}).at(mechanics) == 3);
    const auto civilian = newcharacter::starting_skills(*profession::generic(), experience);
    CHECK(civilian.at(mechanics) == 3);
    CHECK(civilian.at(driving) == 2);
    CHECK(newcharacter::starting_skills(*mechanic, experience).at(mechanics) == 3);
    CHECK(
        newcharacter::starting_skills(*mechanic, std::span(experience).last(1)).at(mechanics) == 3);
}

/// Removing one source preserves a trait until its final grant is removed.
TEST_CASE("starting_trait_grants_preserve_shared_ownership", "[data][new_character]") {
    const auto& scen = *scenario::generic();
    const auto& prof = *profession::generic();
    const auto outdoorsman = trait_id("OUTDOORSMAN");
    auto chosen = newcharacter::creation_selection{
        {newcharacter::background_id("outdoor_enthusiast"),
         newcharacter::background_id("bushcrafter")},
        {}};
    REQUIRE(newcharacter::starting_traits(scen, prof, chosen).contains(outdoorsman));
    chosen.experiences.erase(chosen.experiences.begin());
    CHECK(newcharacter::starting_traits(scen, prof, chosen).contains(outdoorsman));
    chosen.experiences.clear();
    CHECK_FALSE(newcharacter::starting_traits(scen, prof, chosen).contains(outdoorsman));
}

/// A background cannot circumvent a scenario trait ban or another background's exclusions.
TEST_CASE("starting_backgrounds_respect_trait_and_background_conflicts", "[data][new_character]") {
    const auto& evacuee = *scenario::generic();
    const auto& lab_patient = *string_id<scenario>("lab_chal");
    const auto& prof = *profession::generic();
    const auto permit = newcharacter::background_id("concealed_carry");
    CHECK(newcharacter::background_compatible(permit, evacuee, prof, true, {}));
    CHECK_FALSE(newcharacter::background_compatible(permit, lab_patient, prof, true, {}));

    const auto self_defense = newcharacter::background_id("self_defense_training");
    const auto shaolin = newcharacter::background_id("shaolin_training");
    CHECK(newcharacter::background_compatible(self_defense, evacuee, prof, true, {}));
    CHECK_FALSE(newcharacter::background_compatible(
        self_defense, evacuee, prof, true, newcharacter::creation_selection{{shaolin}, {}}));
}

/// A dependency supplied by both an occupation and a background is applied once.
TEST_CASE("starting_addictions_are_not_duplicated", "[data][new_character]") {
    const auto& detective = *profession_id("detective");
    const auto chosen =
        newcharacter::creation_selection{{newcharacter::background_id("nicotine_dependence")}, {}};
    const auto addictions = newcharacter::starting_addictions(detective, chosen);
    REQUIRE(addictions.size() == 1);
    CHECK(addictions.front().type == add_type::CIG);
    CHECK(addictions.front().intensity == 10);
}

/// General scenario filtering leaves explicitly authored challenge roles intact.
TEST_CASE(
    "scenario_professions_keep_specialized_roles_out_of_general_starts", "[data][new_character]") {
    const auto general = scenario::generic()->permitted_professions();
    const auto restricted = string_id<scenario>("player_feral")->permitted_professions();
    const auto scenario_only = [](const profession_id& id) { return id->has_flag("SCEN_ONLY"); };
    CHECK(std::ranges::none_of(general, scenario_only));
    CHECK(std::ranges::any_of(restricted, scenario_only));
    for (const auto& scen : scenario::get_all()) {
        CAPTURE(scen.ident());
        const auto professions = scen.permitted_professions();
        CHECK_FALSE(professions.empty());
        CHECK_FALSE(scen.creation_category().empty());
        for (const auto& id : professions) {
            REQUIRE(id.is_valid());
            CHECK_FALSE(id->creation_category().empty());
        }
    }
}

#if defined(__EMSCRIPTEN__)
/// Walks through the production pages using SDL input and verifies the finalized character.
TEST_CASE("character_creation_can_navigate_back_and_begin", "[wasm][new_character]") {
    const auto restore_test_mode = restore_on_out_of_scope(test_mode);
    const auto restore_scenario = restore_on_out_of_scope(g->scen);
    const auto restore_width = restore_on_out_of_scope(TERMX);
    const auto restore_height = restore_on_out_of_scope(TERMY);
    const auto restore_full_width = restore_on_out_of_scope(FULL_SCREEN_WIDTH);
    const auto restore_full_height = restore_on_out_of_scope(FULL_SCREEN_HEIGHT);
    const auto restore_screen = restore_on_out_of_scope(game_ui::screen);
    const auto close_screen = on_out_of_scope([] { game_ui::shutdown(); });
    FULL_SCREEN_WIDTH = 80;
    FULL_SCREEN_HEIGHT = 24;
    {
        const auto restore_options = restore_on_out_of_scope(get_options());
        game_ui::initialize();
        tileset_loading::load_pair(tileset_loading::load_mode::world);
    }
    TERMX = get_terminal_width();
    TERMY = get_terminal_height();
    test_mode = false;
    const override_option preview("USE_CHARACTER_PREVIEW", "true");
    // World loading starts with a blank background when loading images are disabled.
    const auto blank_background = [] {
        background_pane background;
        ui_manager::redraw();
        const SDL_Surface_Ptr pixels(SDL_RenderReadPixels(get_sdl_renderer().get(), nullptr));
        REQUIRE(pixels);
        const auto* start = static_cast<const Uint8*>(pixels->pixels);
        return std::vector<Uint8>(start, start + pixels->pitch * pixels->h);
    };
    const auto blank = blank_background();

    const auto create = [](std::vector<std::string> keys, profession_id expected, bool customized) {
        CAPTURE(expected, customized);
        const auto back = utf32_to_utf8(KEY_BTAB);
        keys.insert(keys.end(), {"\t", "\t", back, "\t", "\t", "\t", back, "\t", "\n"});
        const auto cleanup_events = on_out_of_scope([] { SDL_FlushEvent(SDL_EVENT_TEXT_INPUT); });
        for (const auto& key : keys) {
            SDL_Event event{};
            // Text events end the current poll, so each input reaches its own menu.
            event.type = SDL_EVENT_TEXT_INPUT;
            event.text.text = key.c_str();
            REQUIRE(SDL_PushEvent(&event));
        }

        avatar draft;
        REQUIRE(draft.create());
        REQUIRE(draft.prof == expected);
        CHECK_FALSE(draft.name.empty());
        if (customized) {
            CHECK(g->scen->ident() == string_id<scenario>("survivor_holdout"));
            CHECK(draft.random_start_location);
            CHECK(draft.has_trait(trait_id("CARRY_PERMIT")));
        }
        const auto installed = draft.get_bionics();
        for (const auto& id : expected->CBMs()) { CHECK(std::ranges::count(installed, id) == 1); }
        if (expected == profession::generic()) {
            CHECK(draft.get_str_base() == 8);
            CHECK(draft.get_dex_base() == 8);
            CHECK(draft.get_int_base() == 8);
            CHECK(draft.get_per_base() == 8);
        }
    };
    create({"\t"}, profession::generic(), false);
    CHECK(std::ranges::equal(blank_background(), blank));
    const auto back = utf32_to_utf8(KEY_BTAB);
    create(
        {"j",
         "\n",
         "\t",
         "/",
         "Bionic Survivalist",
         "\n",
         "\n",
         "\t",
         "/",
         "Concealed Carry",
         "\n",
         "\n",
         back,
         back,
         "/",
         "Lab Patient",
         "\n",
         "\n",
         utf32_to_utf8(KEY_ESCAPE),
         "\t"},
        profession_id("bionic_prepper"), true);
}
#endif

TEST_CASE("starting_items", "[integration][slow]") {
    clear_all_state();
    // Every starting trait that interferes with food/clothing
    const std::vector<trait_id> mutations =
        {trait_id("ANTIFRUIT"), trait_id("ANTIJUNK"), trait_id("ANTIWHEAT"),
         // trait_id( "ARM_TENTACLES" ),
         // trait_id( "BEAK" ),
         trait_id("CANNIBAL"),
         // trait_id( "CARNIVORE" ),
         // trait_id( "HERBIVORE" ),
         // trait_id( "HOOVES" ),
         trait_id("LACTOSE"),
         // trait_id( "LEG_TENTACLES" ),
         trait_id("MEATARIAN"),
         // trait_id( "RAP_TALONS" ),
         // trait_id( "TAIL_FLUFFY" ),
         // trait_id( "TAIL_LONG" ),
         trait_id("VEGETARIAN"), trait_id("WOOLALLERGY")};
    // Prof/scen combinations that need to be checked.
    std::unordered_map<const scenario*, std::vector<string_id<profession>>> scen_prof_combos;
    for (const auto& id : scenario::generic()->permitted_professions()) {
        scen_prof_combos[scenario::generic()].push_back(id);
    }

    auto failures = std::set<failure, failure_by_profession>{};

    avatar& ch = get_avatar();

    ch = get_sanitized_player();

    // Avoid false positives from ingredients like salt and cornmeal.
    const avatar control = get_sanitized_player();

    for (const auto& traits : starting_item_trait_sets(mutations)) {
        for (const auto& pair : scen_prof_combos) {
            g->scen = pair.first;
            for (const auto& prof : pair.second) {
                ch.prof = prof;
                if (!try_set_traits(ch, traits)) {
                    continue; // Trait conflict: this prof/scen/trait combo is impossible to attain
                }
                for (const auto male : {true, false}) {
                    ch.worn.clear();
                    ch.reset_encumbrance();
                    ch.male = male;
                    std::vector<detached_ptr<item>> items = prof->items(ch.male, traits);
                    /*
                    for( item * const &it : items ) {
                        const std::vector<item *> it_contents = it->contents.all_items_top();
                        for( item * const &top_content_item : it_contents ) {
                            items.push_back( top_content_item );
                        }
                    }*/

                    for (detached_ptr<item>& det_it : items) {
                        item* it = &*det_it;
                        const bool is_food =
                            !it->is_seed() && it->is_food() && !ch.can_eat(*it).success()
                            && control.can_eat(*it).success();
                        const bool is_armor =
                            it->is_armor() && ch.wear_item(std::move(det_it), false);
                        // Seeds don't count- they're for growing things, not eating
                        if (is_food || is_armor) {
                            failures.insert(
                                failure{prof->ident(), ch.get_mutations(), it->typeId(),
                                        is_food ? "Couldn't eat it" : "Couldn't wear it."});
                        }

                        const bool is_holster = it->is_armor() && it->type->get_use("holster");
                        if (is_holster) {
                            const item& holstered_it = it->get_contained();
                            const bool empty_holster = holstered_it.is_null();
                            if (!empty_holster && !it->can_holster(holstered_it, true)) {
                                failures.insert(
                                    failure{prof->ident(), ch.get_mutations(), it->typeId(),
                                            "Couldn't put item back to holster"});
                            }
                        }
                    }
                } // all genders
            } // all profs
        } // all scens
    }
    std::stringstream failure_messages;
    for (const failure& f : failures) {
        failure_messages << f.prof.c_str() << " " << f.mut << " " << f.item_name.str() << ": "
                         << f.reason << "\n";
    }
    INFO(failure_messages.str());
    REQUIRE(failures.empty());
}
