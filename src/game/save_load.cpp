#include "game/save_load.h"

#include "artifact.h"
#include "auto_note.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_cartesian_product.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "catalua.h"
#include "clzones.h"
#include "coordinates.h"
#include "debug.h"
#include "diary.h"
#include "dimension_info.h"
#include "filesystem.h"
#include "fire_spread_loader.h"
#include "fstream_utils.h"
#include "game.h"
#include "game/active_world.h"
#include "game/savegame_format.h"
#include "game_constants.h"
#include "init.h"
#include "init_content.h"
#include "item.h"
#include "json.h"
#include "map/map.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "options.h"
#include "output.h"
#include "overmap/overmapbuffer.h"
#include "overmap/overmapbuffer_registry.h"
#include "path_info.h"
#include "platform/browser_storage.h"
#include "platform/lifecycle_timing.h"
#include "player_activity.h"
#include "popup.h"
#include "safe_reference.h"
#include "safemode_ui.h"
#include "tiles/character_motion.h"
#include "translations.h"
#include "ui.h"
#include "ui_manager.h"
#include "uistate.h"
#include "vehicle/vehicle_part.h"
#include "vehicle/vpart_position.h"
#include "weather/weather.h"
#include "world.h"
#include "world_type.h"
#include "worldfactory.h"

#include <algorithm>
#include <ctime>
#include <exception>
#include <functional>
#include <ios>
#include <istream>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <ranges>
#include <string>
#include <vector>

namespace {

auto discard_monster_map_for_loaded_bubble(map& here, const dimension_id& dimension_id) -> void {
    const auto origin = here.get_abs_sub();
    const auto z_range = std::views::iota(-OVERMAP_DEPTH, OVERMAP_HEIGHT + 1);
    const auto xy_range = std::views::iota(0, g_mapsize);
    std::ranges::
        for_each(cata::views::cartesian_product(z_range, xy_range, xy_range), [&](auto tup) {
            const auto [gz, gx, gy] = tup;
            get_overmapbuffer(dimension_id)
                .discard_monster_map(tripoint_abs_sm{origin.x() + gx, origin.y() + gy, gz});
        });
}

auto validate_save(const save_t& name) -> bool {
    const auto timing = lifecycle_timing::scope("load.validate");
    bool valid = false;
    const auto validate = [&](std::istream& fin) {
        // Only deserialization should apply the version to the running session.
        if (fin.peek() == '#') { fin.ignore(std::numeric_limits<std::streamsize>::max(), '\n'); }
        try {
            JsonIn jsin(fin);
            jsin.skip_object();
            if (jsin.good()) { jsin.error("unexpected data after save object"); }
            valid = true;
        } catch (const JsonError& err) { debugmsg("Bad save json\n%s", err.c_str()); }
    };
    return get_active_world()->read_from_file(name.base_path() + SAVE_EXTENSION, validate) && valid;
}

} // namespace

auto save_load::load_from_title(WORLDINFO& world, const save_t& save) -> bool {
    const auto timing = lifecycle_timing::scope("load.total");
    world.active_mod_order = init::content_catalog().load_mods_list(world);
    on_out_of_scope discard_failed_session([] {
        if (get_active_world()) {
            g->discard_game_session();
        } else {
            get_avatar() = avatar();
        }
        world_generator->set_active_world(nullptr);
    });

    world_generator->set_active_world(&world);
    g->setup();
    if (!g->load(save)) { return false; }

    discard_failed_session.cancel();
    return true;
}

auto game::load_master() -> void {
    using namespace std::placeholders;
    get_active_world()
        ->read_from_file(SAVE_MASTER, std::bind(&game::unserialize_master, this, _1), true);
}

auto game::reload_after_death() -> bool {
    if (uquit != QUIT_RELOAD) { return false; }

    const auto reload_requested = [] {
        background_pane background;
        uilist menu;
        menu.text = _("You died.");
        menu.allow_cancel = false;
        menu.addentry(0, true, 'c', _("Continue from last save"));
        menu.addentry(1, true, 'q', _("Quit to title"));
        menu.query();
        return menu.ret == 0;
    }();

    const auto save = save_t::from_save_id(u.get_save_id());
    const auto* active_world = get_active_world();
    const auto has_save =
        active_world && active_world->info->save_exists(save)
        && active_world->file_exist(save.base_path() + SAVE_EXTENSION);
    uquit = QUIT_NOSAVED;
    cleanup_at_end();
    if (!reload_requested) { return false; }
    if (has_save) {
        try {
            auto& info = *get_active_world()->info;
            info.active_mod_order = init::content_catalog().load_mods_list(info);
            setup();
            if (load(save) && !u.is_dead_state()) {
                add_msg(m_info, _("Loaded your last save."));
                return true;
            }
        } catch (const std::exception& err) {
            DebugLogFL(DL::Warn, DC::Game) << "Could not reload after death: " << err.what();
        }
        cleanup_at_end();
    }

    background_pane background;
    popup(_("Could not load your last save. Returning to the title screen."));
    return false;
}

auto game::load(const std::string& world) -> bool {
    world_generator->init();
    WORLDINFO* wptr = world_generator->get_world(world);
    if (!wptr) { return false; }
    if (wptr->world_saves.empty()) {
        debugmsg("world '%s' contains no saves", world);
        return false;
    }

    try {
        return save_load::load_from_title(*wptr, wptr->world_saves.front());
    } catch (const std::exception& err) {
        debugmsg("cannot load world '%s': %s", world, err.what());
        return false;
    }
}

auto game::load(const save_t& name) -> bool {
    const auto timing = lifecycle_timing::scope("load.session");
    saving_blocked_by_failed_load = true;
    if (!validate_save(name)) { return false; }
    return restore_validated_save(name);
}

auto game::restore_validated_save(const save_t& name) -> bool {
    character_motion::reset();
    auto background = std::unique_ptr<background_pane>();
    auto popup = std::unique_ptr<static_popup>();
    if (!test_mode) {
        background = std::make_unique<background_pane>();
        popup = std::make_unique<static_popup>();
        popup->message("%s", _("Please wait…\nLoading the save…"));
    }

    using namespace std::placeholders;

    auto restore = lifecycle_timing::scope("load.restore");

    // Older worlds restore the seed from the master file.
    seed = 0;
    load_master();
    u = avatar();
    u.recalc_hp();
    u.set_save_id(name.decoded_name());
    u.name = name.decoded_name();
    // Set the correct bubble size BEFORE unserialize() so the submap_loader
    // request uses the right bounds and update_map() does not clear active cached slots.
    init_bubble_config_from_options();
    reality_bubble_radius_ = g_half_mapsize;
    // If a stale request exists from a previous load in the same session, release
    // it so load_map_at() recreates it with the correct bounds.
    release_active_load_regions();
    fire_loader.clear(submap_loader);
    auto unserialized = false;
    const auto load_save = [&](std::istream& fin) { unserialized = unserialize(fin); };
    if (!get_active_world()->read_from_file(name.base_path() + SAVE_EXTENSION, load_save)
        || !unserialized) {
        return false;
    }

    restore.finish();

    // Reconstruct the dimension_info entry for the current dimension so that
    // get_current_dimension_info() returns a valid pointer.
    // travel_to_dimension() populates loaded_dimensions_ on first visit; on load
    // we must do it explicitly.  The world_type is recovered by matching save_prefix.
    if (!loaded_dimensions_.count(current_dimension_id_)) {
        auto effective_wt = world_types::get_default();
        if (!current_dimension_id_.is_empty()) {
            std::ranges::for_each(world_types::get_all(), [&](const world_type& wt) {
                if (!wt.save_prefix.empty()
                    && current_dimension_id_.str().starts_with(wt.save_prefix)) {
                    effective_wt = wt.id;
                }
            });
        }
        const struct world_type* target_type =
            effective_wt.is_valid() ? &effective_wt.obj() : nullptr;
        loaded_dimensions_[current_dimension_id_] = dimension_info{
            .id = current_dimension_id_,
            .world_type = effective_wt,
            .display_name =
                target_type ? target_type->name.translated() : current_dimension_id_.str(),
            // Restore bounds so that travel_to_dimension()'s old_is_bounded check
            // returns the correct result when the player subsequently leaves a
            // bounded pocket dimension after reload.  Without this, the loaded_
            // dimensions_ entry has nullopt bounds even though the dimension IS
            // bounded.
            .pocket_info = get_map().get_mapbuffer().get_pocket_info()};
    }

    // This needs to be here for some reason for quickload() to work.
    // Prevent underlying game UI from drawing while we're still in the loading popup.
    {
        ui_adaptor ui(ui_adaptor::disable_uis_below{});
        ui_manager::redraw();
        refresh_display();
    }
    u.load_map_memory();
    u.get_avatar_diary()->load();

    get_weather().nextweather = calendar::turn;

    get_active_world()->read_from_file(
        name.base_path() + SAVE_EXTENSION_LOG, std::bind(&memorial_logger::load, &memorial(), _1),
        true);

#if defined(__ANDROID__)
    get_active_world()->read_from_file(
        name.base_path() + SAVE_EXTENSION_SHORTCUTS, std::bind(&game::load_shortcuts, this, _1),
        true);
#endif

    // Now that the player's worn items are updated, their sight limits need to be
    // recalculated. (This would be cleaner if u.worn were private.)
    u.recalc_sight_limits();


    safe_mode = get_option<bool>("SAFEMODE") ? SAFE_MODE_ON : SAFE_MODE_OFF;
    manual_combat_mode = false;
    mostseen = 0; // ...and mostseen is 0, we haven't seen any monsters yet.

    init_autosave();
    get_auto_pickup().load_character();       // Load character auto pickup rules
    get_auto_notes_settings().load();         // Load character auto notes settings
    get_safemode().load_character();          // Load character safemode rules
    zone_manager::get_manager().load_zones(); // Load character world zones
    get_active_world()->read_from_file(
        "uistate.json",
        [](std::istream& stream) {
            JsonIn jsin(stream);
            uistate.deserialize(jsin);
        },
        true);
    reload_npcs();
    validate_npc_followers();
    validate_mounted_npcs();
    validate_linked_vehicles();
    // Old saves can have duplicate authority for in-bubble monsters: one copy in
    // active_monsters and another in overmap monster_map.  Purge the stale overmap
    // buckets before update_map() gets a chance to spawn newly-entered submaps.
    discard_monster_map_for_loaded_bubble(m, current_dimension_id_);
    // Repair active monsters left outside every loaded submap by older broken saves.
    for (auto& critter : all_monsters()) {
        if (m.get_submap_at(critter.bub_pos()) == nullptr) { despawn_monster(critter); }
    }
    update_map(u);
    discard_monster_map_for_loaded_bubble(m, current_dimension_id_);
    m.build_floor_cache(get_levz());
    for (auto& e : u.inv_dump()) { e->set_owner(::get_avatar()); }
    // legacy, needs to be here as we access the map.
    if (!u.getID().is_valid()) {
        // player does not have a real id, so assign a new one,
        u.setID(assign_npc_id());
        // The vehicle stores the IDs of the boarded players, so update it, too.
        if (u.in_vehicle) {
            if (const std::optional<vpart_reference> vp =
                    m.veh_at(u.bub_pos()).part_with_feature("BOARDABLE", true)) {
                vp->part().passenger_id = u.getID();
            }
        }
    }

    // populate calendar caches now, after active world is set, but before we do
    // anything else, to ensure they pick up the correct value from the save's
    // worldoptions
    calendar::set_eternal_season(::get_option<bool>("ETERNAL_SEASON"));
    calendar::set_season_length(::get_option<int>("SEASON_LENGTH"));

    u.reset();
    // needs all npcs and stats loaded
    u.activity->init_all_moves(u);

    {
        const auto lua_timing = lifecycle_timing::scope("load.lua");
        cata::load_world_lua_state(get_active_world(), "lua_state.json");
    }

    // Build caches once so any immediate post-load draws don't use uninitialized
    // lighting/visibility, then re-invalidate so the first real in-game draw rebuilds everything
    // again.
    m.invalidate_map_cache(get_levz());
    m.build_map_cache(get_levz());
    m.update_visibility_cache(get_levz());
    m.invalidate_map_cache(get_levz());

    saving_blocked_by_failed_load = false;
    return true;
}

// Saves all factions and missions and npcs.
auto game::save_factions_missions_npcs() -> bool {
    return get_active_world()->write_to_file(
        SAVE_MASTER, [&](std::ostream& fout) { serialize_master(fout); }, _("factions data"));
}

auto game::save_dimension_data() -> bool {
    const auto prefix = get_dimension_prefix();
    const auto filename =
        prefix.empty() ? "dimension_data.gsav" : "dimension_data_" + prefix + ".gsav";
    // Record that this dimension exists even before any map chunks are saved.
    return get_active_world()
        ->write_to_file(filename, [](std::ostream& out) { out << "{}\n"; }, _("dimension data"));
}

auto game::save_artifacts() -> bool { return ::save_artifacts(get_active_world(), SAVE_ARTIFACTS); }

auto game::save_maps() -> bool {
    const auto timing = lifecycle_timing::scope("save.maps");
    try {
        // Drain any in-flight load-manager tasks before save so save_omt workers
        // do not race with background workers calling add_submap().
        submap_loader.drain_lazy_loads();
        save_all_overmapbuffers(); // can throw — saves every loaded dimension's overmapbuffer
        // Save mapbuffers for all registered dimensions (active + any kept/non-active).
        // save_all() dispatches dimension saves in parallel; each slot uses
        // notify_tracker=is_primary and show_progress=false (worker-thread safe).
        MAPBUFFER_REGISTRY.save_all(); // can throw
        return true;
    } catch (const std::exception& err) {
        popup(_("Failed to save the maps: %s"), err.what());
        return false;
    }
}

auto game::save_player_data() -> bool {
    const auto timing = lifecycle_timing::scope("save.player");
    world* world = get_active_world();
    const bool saved_data = world->write_to_player_file(
        SAVE_EXTENSION, [&](std::ostream& fout) { serialize(fout); }, _("player data"));
    const bool saved_map_memory = u.save_map_memory();
    const bool saved_log = world->write_to_player_file(
        SAVE_EXTENSION_LOG, [&](std::ostream& fout) { fout << memorial().dump(); },
        _("player memorial"));
#if defined(__ANDROID__)
    const bool saved_shortcuts = world->write_to_player_file(
        SAVE_EXTENSION_SHORTCUTS, [&](std::ostream& fout) { save_shortcuts(fout); },
        _("quick shortcuts"));
#endif
    const bool saved_diary = u.get_avatar_diary()->store();
    return saved_data && saved_map_memory && saved_log && saved_diary
#if defined(__ANDROID__)
        && saved_shortcuts
#endif
        ;
}

auto game::save_uistate_data() const -> bool {
    return get_active_world()->write_to_file(
        "uistate.json",
        [&](std::ostream& fout) {
            JsonOut jsout(fout);
            uistate.serialize(jsout);
        },
        _("uistate data"));
}

auto save_load::save_active_game(bool quitting) -> bool { return g->save(quitting); }

auto game::save(bool quitting) -> bool {
    const auto timing = lifecycle_timing::scope("save.total");
    world* world = get_active_world();
    if (!world) { return false; }
    if (saving_blocked_by_failed_load) { return false; }

    auto transaction = lifecycle_timing::scope("save.transaction");
    world->start_save_tx();

    try {
        cata::run_on_game_save_hooks(*DynamicDataLoader::get_instance().lua);
        reset_save_ids(time(nullptr), quitting);
        if (!save_factions_missions_npcs() || !save_artifacts() || !save_maps()
            || !save_player_data() || !get_auto_pickup().save_character()
            || !get_auto_notes_settings().save() || !get_safemode().save_character()
            || !cata::save_world_lua_state(get_active_world(), "lua_state.json")
            || !save_uistate_data() || !init::content_catalog().save_mods_list(*world->info)) {
            world->rollback_save_tx();
            return false;
        } else {
            world_generator->last_world_name = world_generator->active_world->info->world_name;
            world_generator->last_character_name = u.name;
            world_generator->save_last_world_info();
            world_generator->active_world->info->add_save(save_t::from_save_id(u.get_save_id()));

            const auto duration = world->commit_save_tx();
            transaction.finish();
            {
                const auto storage = lifecycle_timing::scope("save.storage");
                if (!browser_storage::flush_with_feedback()) { return false; }
            }
            add_msg(m_info, _("World Saved (took %dms)."), duration);
            return true;
        }
    } catch (std::ios::failure& err) {
        world->rollback_save_tx();
        popup(_("Failed to save game data"));
        return false;
    } catch (...) {
        world->rollback_save_tx();
        throw;
    }
}

/**
 * Writes information about the character out to a text file timestamped with
 * the time of the file was made. This serves as a record of the character's
 * state at the time the memorial was made (usually upon death) and
 * accomplishments in a human-readable format.
 */
auto game::write_memorial_file(const std::string& filename, std::string sLastWords) -> void {
    const std::string& memorial_dir = PATH_INFO::memorialdir();
    const std::string& memorial_active_world_dir =
        memorial_dir + world_generator->active_world->info->world_name + "/";

    // Check if both dirs exist. Nested assure_dir_exist fails if the first dir of the nested dir
    // does not exist.
    if (!assure_dir_exist(memorial_dir)) {
        debugmsg("Could not make '%s' directory", memorial_dir);
        return;
    }

    if (!assure_dir_exist(memorial_active_world_dir)) {
        debugmsg("Could not make '%s' directory", memorial_active_world_dir);
        return;
    }

    std::string path = memorial_active_world_dir + filename + ".txt";

    write_to_file(
        path, [&](std::ostream& fout) { memorial().write(fout, sLastWords); },
        _("player memorial"));
}

auto game::get_moves_since_last_save() const -> int { return moves_since_last_save; }

auto game::init_autosave() -> void {
    moves_since_last_save = 0;
    last_save_timestamp = time(nullptr);
}

auto game::quicksave() -> void {
    // Don't autosave if the player hasn't done anything since the last autosave/quicksave,
    if (!moves_since_last_save) { return; }
    add_msg(m_info, _("Saving game, this may take a while"));

    static_popup popup;
    popup.message("%s", _("Saving game, this may take a while"));
    ui_manager::redraw();
    refresh_display();

    const auto now = time(nullptr);
    if (save(false)) { moves_since_last_save = 0; }
    // Rate-limit automatic retries while keeping unsaved moves for a manual retry.
    last_save_timestamp = now;
}

auto game::quickload() -> void {
    const auto* active_world = get_active_world();
    if (!active_world) { return; }

    const auto save = save_t::from_save_id(u.get_save_id());
    if (!active_world->info->save_exists(save)) {
        popup_getkey(_("No saves for current character yet."));
        return;
    }
    // Quickload reports failures itself. Keep reader diagnostics in the log without
    // asking the player to dismiss a second dialog over partially restored state.
    const auto restore_prompts = restore_on_out_of_scope(dont_debugmsg);
    dont_debugmsg = true;
    const auto timing = lifecycle_timing::scope("load.session");
    try {
        if (init::content_catalog().load_mods_list(*active_world->info)
            != active_world->info->active_mod_order) {
            popup(_("The saved content selection has changed. Reload from the title screen."));
            return;
        }
        if (!validate_save(save)) {
            popup(_("Could not read your last save. Your current game is unchanged."));
            return;
        }
    } catch (const std::exception& err) {
        popup(_("Could not reload: %s"), err.what());
        return;
    }

    // Once buffers are cleared, the current session can no longer resume.
    try {
        clear_session_maps();
        setup(false);
        saving_blocked_by_failed_load = true;
        if (restore_validated_save(save)) { return; }
    } catch (const std::exception& err) {
        DebugLogFL(DL::Warn, DC::Game) << "Quickload failed: " << err.what();
    }

    saving_blocked_by_failed_load = true;
    uquit = QUIT_NOSAVED;
    background_pane background;
    popup(_("Could not load your last save. Returning to the title screen without saving."));
}

auto game::autosave() -> void {
    // Don't autosave if the min-autosave interval has not passed since the last autosave/quicksave.
    if (time(nullptr) < last_save_timestamp + 60 * get_option<int>("AUTOSAVE_MINUTES")) { return; }
    quicksave(); // Driving checks are handled by quicksave()
}
