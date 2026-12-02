#include "worldfactory.h"

#include "catacharset.h"
#include "debug.h"
#include "filesystem.h"
#include "fstream_utils.h"
#include "game/active_world.h"
#include "game/savegame_format.h"
#include "input.h"
#include "json.h"
#include "mod_manager.h"
#include "output.h"
#include "path_info.h"
#include "rng.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "translations.h"
#include "ui.h"

#include <array>
#include <exception>
#include <utility>

std::unique_ptr<worldfactory> world_generator;

auto get_active_world() -> world* {
    return world_generator ? world_generator->active_world.get() : nullptr;
}

namespace {

auto random_seed_phrase() -> std::string {
    // Keep generated seed words stable across locales so the displayed phrase can be shared.
    static constexpr auto adjectives = std::to_array({
        "Silent", "Broken",  "Frozen",  "Midnight", "Hollow", "Forgotten", "Crimson", "Shattered",
        "Faded",  "Distant", "Rusty",   "Windward", "Pale",   "Sable",     "Amber",   "Burnt",
        "Silver", "Bitter",  "Quiet",   "Ancient",  "Sunken", "Iron",      "Last",    "Clouded",
        "Hidden", "Lost",    "Frosted", "Withered", "Fallen", "Empty",     "Dark",    "Golden",
    });
    static constexpr auto nouns = std::to_array({
        "Orchard", "Horizon", "Raven",  "Ash",     "River",    "Pines", "Valley",  "Lantern",
        "Ridge",   "Meadow",  "Harbor", "Echo",    "Bridge",   "Tower", "Cedar",   "Canyon",
        "Moon",    "Creek",   "Ember",  "Willow",  "Grove",    "Trail", "Storm",   "Quarry",
        "Summit",  "Marsh",   "Stone",  "Railway", "Crossing", "Ruin",  "Gallows", "Mill",
    });
    return string_format("%s %s", random_entry(adjectives), random_entry(nouns));
}

auto configure_world(WORLDINFO& draft) -> bool {
    draft.initialize_seed(random_seed_phrase());
    draft.reset_advanced_settings();

    enum setup_row : int { seed, difficulty, advanced, proceed };
    auto selected = static_cast<int>(proceed);
    const auto keys = input_context("WORLD_SETUP");

    while (true) {
        auto menu = uilist(_("New Game - World Setup"), {});
        menu.input_category = "WORLD_SETUP";
        menu.filtering = false;
        menu.allow_additional = true;
        menu.additional_actions =
            {{"LEFT", translation()},
             {"RIGHT", translation()},
             {"EDIT_SEED", translation()},
             {"RANDOMIZE_SEED", translation()},
             {"ADVANCED_WORLD_SETTINGS", translation()}};
        menu.text = draft.difficulty_description();
        menu.desc_enabled = true;
        menu.footer_text = string_format(
            _("[%s] Select  [%s] Back\n"
              "[%s] Edit seed  [%s] Randomize seed  [%s] Advanced settings"),
            keys.get_desc("CONFIRM", 1), keys.get_desc("QUIT", 1), keys.get_desc("EDIT_SEED", 1),
            keys.get_desc("RANDOMIZE_SEED", 1), keys.get_desc("ADVANCED_WORLD_SETTINGS", 1));
        menu.addentry(seed, true, 0, _("World seed: %s"), draft.seed_text);
        menu.addentry(difficulty, true, 0, _("Difficulty: %1$s  [%2$s / %3$s]"),
                      draft.difficulty_name(), keys.get_desc("LEFT", 2), keys.get_desc("RIGHT", 2));
        menu.addentry(advanced, true, 0, _("Advanced settings"));
        menu.addentry(proceed, true, 0, _("Continue"));
        menu.selected = selected;

        const auto setup_ui = menu.create_or_get_ui_adaptor();
        do {
            menu.query(false);
        } while (menu.ret == UILIST_WAIT_INPUT && menu.ret_act != "HELP_KEYBINDINGS");
        selected = menu.selected;
        if (menu.ret == proceed) { return true; }
        if (menu.ret == UILIST_CANCEL || menu.ret == UILIST_ERROR) { return false; }

        const auto& action = menu.ret_act;
        if (menu.ret == difficulty) {
            selected = proceed;
        } else if (selected == difficulty && (action == "LEFT" || action == "RIGHT")) {
            if (!draft.matches_difficulty()
                && !query_yn(_("Replace your custom difficulty settings?"))) {
                continue;
            }
            draft.cycle_difficulty(action == "RIGHT" ? 1 : -1);
        } else if (menu.ret == seed || action == "EDIT_SEED") {
            const auto edited_seed =
                string_input_popup()
                    .title(_("World seed"))
                    .text(draft.seed_text)
                    .width(48)
                    .max_length(64)
                    .query_string();
            if (!edited_seed.empty()) { draft.initialize_seed(edited_seed); }
        } else if (action == "RANDOMIZE_SEED") {
            auto new_seed = random_seed_phrase();
            while (new_seed == draft.seed_text) { new_seed = random_seed_phrase(); }
            draft.initialize_seed(new_seed);
        } else if (menu.ret == advanced || action == "ADVANCED_WORLD_SETTINGS") {
            get_options().show(false, &draft);
        }
    }
}

} // namespace

worldfactory::worldfactory() = default;
worldfactory::~worldfactory() = default;

auto worldfactory::add_world(std::unique_ptr<WORLDINFO> info) -> WORLDINFO* {
    do {
        info->world_name = string_format("save-%08x%08x", rng_bits(), rng_bits());
    } while (
        has_world(info->world_name) || dir_exist(info->folder_path())
        || file_exist(info->folder_path()));
    const auto name = info->world_name;
    return all_worlds.emplace(name, std::move(info)).first->second.get();
}

auto worldfactory::make_new_world() -> WORLDINFO* {
    auto info = std::make_unique<WORLDINFO>();
    info->active_mod_order = mman->get_default_mods();
    return configure_world(*info) ? add_world(std::move(info)) : nullptr;
}

auto worldfactory::make_new_world(const std::vector<mod_id>& mods) -> WORLDINFO* {
    auto info = std::make_unique<WORLDINFO>();
    info->active_mod_order = mods;
    info->initialize_seed();
    auto* registered = add_world(std::move(info));
    if (!registered->save()) {
        delete_world(registered->world_name);
        return nullptr;
    }
    return registered;
}

void worldfactory::set_active_world(WORLDINFO* new_world) {
    DebugLog(DL::Info, DC::Main) << "Setting active world to "
                                 << (new_world ? new_world->folder_path() : "NULL");
    if (new_world) {
        active_world = std::make_unique<world>(new_world);
        get_options().set_world_options(&new_world->WORLD_OPTIONS);
    } else {
        get_options().set_world_options(nullptr);
        active_world.reset();
    }
}

void worldfactory::init() {
    set_active_world(nullptr);
    load_last_world_info();
    all_worlds.clear();

    const auto root = as_norm_dir(PATH_INFO::savedir());
    for (const auto& dir : get_files_from_path("", root, false, true)) {
        const auto name = dir.substr(dir.find_last_of("/\\") + 1);
        if (name == "TUTORIAL" || name == "DEFENSE" || !file_exist(dir + "/map.sqlite3")
            || !file_exist(dir + "/" + SAVE_MASTER)) {
            continue;
        }
        auto info = std::make_unique<WORLDINFO>();
        info->world_name = name;
        for (const auto& path : get_files_from_path(SAVE_EXTENSION, dir, false)) {
            const auto filename = path.substr(dir.size() + 1);
            if (filename.ends_with(SAVE_EXTENSION)) {
                info->add_save(save_t::from_base_path(
                    filename.substr(0, filename.size() - SAVE_EXTENSION.size())));
            }
        }
        if (info->world_saves.empty()) { continue; }
        if (!info->load_options()) {
            DebugLog(DL::Error, DC::Main) << "Could not load saved game settings from " << dir;
            continue;
        }
        mman->load_mods_list(info.get());
        all_worlds.emplace(name, std::move(info));
    }
}

auto worldfactory::has_world(const std::string& name) const -> bool {
    return all_worlds.contains(name);
}

auto worldfactory::all_worldnames() const -> std::vector<std::string> {
    auto result = std::vector<std::string>{};
    result.reserve(all_worlds.size());
    for (const auto& [name, info] : all_worlds) { result.push_back(name); }
    return result;
}

auto worldfactory::get_world(const std::string& name) -> WORLDINFO* {
    const auto iter = all_worlds.find(name);
    if (iter == all_worlds.end()) {
        debugmsg("Requested non-existing saved game %s", name);
        return nullptr;
    }
    return iter->second.get();
}

auto worldfactory::delete_world(const std::string& name) -> bool {
    const auto iter = all_worlds.find(name);
    if (iter == all_worlds.end()) {
        debugmsg("Attempted to delete unknown saved game %s", name);
        return false;
    }
    if (active_world && active_world->info == iter->second.get()) { set_active_world(nullptr); }
    if (!remove_tree(iter->second->folder_path())) {
        DebugLog(DL::Error, DC::Main) << "Could not delete saved game " << name;
        return false;
    }
    all_worlds.erase(iter);
    return true;
}

auto worldfactory::delete_save(WORLDINFO& info, const save_t& save) -> bool {
    if (!info.save_exists(save)) {
        debugmsg("Attempted to delete unknown character in saved game %s", info.world_name);
        return false;
    }
    if (info.world_saves.size() == 1) { return delete_world(info.world_name); }

    // Earlier SQLite saves can share a world. Leave its map and other characters intact.
    const auto prefix = save.base_path() + ".";
    const auto path = info.folder_path();
    const auto main_save = path + "/" + save.base_path() + SAVE_EXTENSION;
    for (const auto& file : get_files_from_path(prefix, path, false)) {
        if (file != main_save && file.substr(path.size() + 1).starts_with(prefix)
            && !remove_file(file)) {
            DebugLog(DL::Error, DC::Main) << "Could not remove character file " << file;
            return false;
        }
    }
    if (!remove_file(main_save)) {
        DebugLog(DL::Error, DC::Main) << "Could not remove character file " << main_save;
        return false;
    }
    std::erase(info.world_saves, save);
    return true;
}

void worldfactory::load_last_world_info() {
    last_world_name.clear();
    last_character_name.clear();
    read_from_file_json(
        PATH_INFO::lastworld(),
        [&](JsonIn& input) {
            const auto data = input.get_object();
            last_world_name = data.get_string("world_name");
            last_character_name = data.get_string("character_name");
        },
        true);
}

void worldfactory::save_last_world_info() {
    write_to_file(
        PATH_INFO::lastworld(),
        [&](std::ostream& file) {
            JsonOut jsout(file, true);
            jsout.start_object();
            jsout.member("world_name", last_world_name);
            jsout.member("character_name", last_character_name);
            jsout.end_object();
        },
        _("last world info"));
}

auto worldfactory::get_mod_manager() -> mod_manager& { return *mman; }

void worldfactory::show_active_world_mods(const std::vector<mod_id>& world_mods) {
    uilist menu;
    menu.title = _("Active world mods");
    for (const auto& mod : world_mods) { menu.addentry(mod.is_valid() ? mod->name() : mod.str()); }
    if (world_mods.empty()) { menu.addentry(_("No active mods")); }
    menu.query();
}
