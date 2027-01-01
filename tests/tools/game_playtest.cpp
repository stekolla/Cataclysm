#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_locale.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "debug.h"
#include "game.h"
#include "init.h"
#include "init_content.h"
#include "input.h"
#include "item.h"
#include "json.h"
#include "main_menu.h"
#include "map/map.h"
#include "map/map_inspection.h"
#include "map/mapdata.h"
#include "messages.h"
#include "monster.h"
#include "options.h"
#include "output.h"
#include "overmap/omdata.h"
#include "overmap/overmapbuffer.h"
#include "path_info.h"
#include "rng.h"
#include "ui/headless_input.h"
#include "vehicle/vehicle.h"
#include "vehicle/vpart_position.h"
#include "world.h"
#include "worldfactory.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr int max_steps = 4096;
constexpr int max_checks = 64;

using xyz = std::array<int, 3>;

template <typename Point> auto position_of(const Point& p) -> xyz { return {p.x(), p.y(), p.z()}; }

auto read_position(const JsonArray& values) -> xyz {
    if (values.size() != 3) { throw std::runtime_error("Expected x, y, z coordinates"); }
    const xyz position = {values.get_int(0), values.get_int(1), values.get_int(2)};
    if (position[0] < -1000000 || position[0] > 1000000 || position[1] < -1000000
        || position[1] > 1000000 || position[2] < -OVERMAP_DEPTH || position[2] > OVERMAP_HEIGHT) {
        throw std::runtime_error("Position outside playtest bounds");
    }
    return position;
}

auto absolute_square(const xyz& p) -> tripoint_abs_ms { return {p[0], p[1], p[2]}; }
auto overmap_tile(const xyz& p) -> tripoint_abs_omt { return {p[0], p[1], p[2]}; }

auto read_items(const JsonObject& value, int minimum) -> std::map<std::string, int> {
    if (value.size() > max_checks) { throw std::runtime_error("Too many items"); }
    std::map<std::string, int> items;
    for (const JsonMember& entry : value) {
        const int count = entry.get_int();
        if (count < minimum || count > 100) {
            entry.throw_error("Item counts must be at most 100");
        }
        items.emplace(entry.name(), count);
    }
    return items;
}

struct tile_check {
    xyz position;
    std::optional<std::string> terrain{};
    std::optional<std::string> furniture{};
    std::optional<std::string> door{};
};

struct step {
    std::string key;
    std::string context;
    std::string checkpoint;
    std::optional<xyz> position;
    std::vector<tile_check> tiles;
    std::map<std::string, int> inventory{};
    std::optional<bool> driving{};
    int min_monsters = 0;
    bool optional = false;
};

struct segment_check {
    xyz position;
    std::string terrain;
};

struct playtest_scenario {
    uint32_t seed;
    xyz start;
    std::string location{};
    std::optional<xyz> origin{};
    std::vector<segment_check> segments{};
    std::map<std::string, int> settings{};
    std::map<std::string, int> supplies{};
    bool protect;
    int turn_limit;
    std::vector<step> steps{};
};

auto read_scenario(const std::filesystem::path& path) -> playtest_scenario {
    std::ifstream input(path);
    if (!input) { throw std::runtime_error("Could not read playtest scenario"); }
    JsonIn json(input);
    const JsonObject object = json.get_object();
    if (object.get_int("format_version") != 1) {
        throw std::runtime_error("Expected playtest scenario format_version 1");
    }
    const int64_t seed = object.get_member("seed").get_int64();
    if (seed < 1 || seed > UINT32_MAX) {
        throw std::runtime_error("Seed must be from 1 to 4294967295");
    }
    playtest_scenario result{
        .seed = static_cast<uint32_t>(seed),
        .start = read_position(object.get_array("start")),
        .protect = object.get_bool("protect", false),
        .turn_limit = object.get_int("turn_limit", 400),
    };
    if (result.turn_limit < 1 || result.turn_limit > 2000) {
        throw std::runtime_error("Turn limit must be from 1 to 2000");
    }
    if (object.has_object("settings")) {
        for (const JsonMember& value : object.get_object("settings")) {
            const int count = value.get_int();
            const bool valid =
                (value.name() == "CITY_SIZE" && count >= 4 && count <= 12)
                || (value.name() == "CITY_SPACING" && count >= 2 && count <= 5);
            if (!valid) { value.throw_error("Unsupported playtest world setting or value"); }
            result.settings.emplace(value.name(), count);
        }
    }
    if (object.has_object("supplies")) {
        result.supplies = read_items(object.get_object("supplies"), 1);
    }
    if (object.has_object("site")) {
        const JsonObject site = object.get_object("site");
        result.location = site.get_string("location");
        result.origin = read_position(site.get_array("origin"));
        const auto segments = site.get_array("segments");
        if (segments.size() == 0 || segments.size() > map_inspection::max_segments) {
            throw std::runtime_error("Site must include expected terrain segments");
        }
        for (const JsonObject entry : segments) {
            result.segments.push_back(
                {read_position(entry.get_array("position")), entry.get_string("terrain")});
        }
    }
    const JsonArray steps = object.get_array("steps");
    if (steps.size() == 0 || steps.size() > max_steps) {
        throw std::runtime_error("Invalid number of playtest steps");
    }
    for (const JsonObject entry : steps) {
        step next;
        if (entry.has_member("checkpoint")) {
            next.checkpoint = entry.get_string("checkpoint");
            if (next.checkpoint.empty()) { throw std::runtime_error("Checkpoint must be named"); }
            if (entry.has_member("position")) {
                next.position = read_position(entry.get_array("position"));
            }
            if (entry.has_member("tiles")) {
                const JsonArray tiles = entry.get_array("tiles");
                if (tiles.size() > max_checks) { throw std::runtime_error("Too many tile checks"); }
                for (const JsonObject tile : tiles) {
                    tile_check check{.position = read_position(tile.get_array("position"))};
                    if (tile.has_member("terrain")) { check.terrain = tile.get_string("terrain"); }
                    if (tile.has_member("furniture")) {
                        check.furniture = tile.get_string("furniture");
                    }
                    if (tile.has_member("door")) { check.door = tile.get_string("door"); }
                    next.tiles.push_back(check);
                }
            }
            if (entry.has_member("inventory")) {
                next.inventory = read_items(entry.get_object("inventory"), 0);
            }
            if (entry.has_member("driving")) { next.driving = entry.get_bool("driving"); }
            next.min_monsters = entry.get_int("min_monsters", 0);
            if (next.min_monsters < 0) {
                throw std::runtime_error("min_monsters must be nonnegative");
            }
        } else {
            next.key = entry.get_string("key");
            next.context = entry.get_string("context", "DEFAULTMODE");
            next.optional = entry.get_bool("optional", false);
            if (next.key.empty() || next.context.empty()) {
                throw std::runtime_error("A key step needs a key and an input context");
            }
            if (next.optional && next.context == "DEFAULTMODE") {
                throw std::runtime_error("An optional key requires a dedicated prompt context");
            }
        }
        result.steps.push_back(next);
    }
    if (result.steps.back().checkpoint.empty()) {
        throw std::runtime_error("The last step must be a checkpoint");
    }
    return result;
}

void start_game(const playtest_scenario& run, const std::filesystem::path& user_dir) {
    if (!std::filesystem::is_directory(user_dir) || !std::filesystem::is_empty(user_dir)) {
        throw std::runtime_error("Playtest requires an existing, empty user directory");
    }
    test_mode = true;
    setupDebug(DebugOutput::std_err);
    PATH_INFO::init_base_path("");
    PATH_INFO::init_user_dir(user_dir.string());
    PATH_INFO::set_standard_filenames();
    PATH_INFO::set_config_dir(PATH_INFO::user_dir() + "config/");
    std::filesystem::create_directories(PATH_INFO::config_dir());
    std::filesystem::create_directories(PATH_INFO::savedir());
    if (!init_locale()) { throw std::runtime_error("Unable to initialize locale"); }
    init::initialize_content_catalog();
    get_options().init();
    get_options().load();
    game_ui::initialize();

    rng_set_engine_seed(run.seed);
    g = std::make_unique<game>();
    g->load_static_data();
    world_generator->init();
    WORLDINFO* world = world_generator->make_new_world(std::to_string(run.seed));
    if (!world) { throw std::runtime_error("Unable to create playtest world"); }
    for (const auto& [name, value] : run.settings) {
        world->WORLD_OPTIONS.at(name).setValue(value);
    }
    if (!main_menu::start_playtest(*world)) {
        throw std::runtime_error("Could not start a playtest character");
    }
    g->set_safe_mode(SAFE_MODE_OFF);
}

struct tile_observation {
    xyz position;
    std::string terrain;
    std::string furniture;
    std::string door;
};

struct checkpoint {
    std::string name;
    xyz position;
    int turns;
    int monsters;
    bool driving;
    std::vector<tile_observation> tiles{};
    std::map<std::string, int> inventory{};
    std::vector<std::pair<std::string, std::string>> messages;
    std::string failure{};
};

struct playtest_complete {};

struct playtest_run {
    explicit playtest_run(const playtest_scenario& recipe): recipe(recipe) {}

    void place_start() {
        for (const segment_check& segment : recipe.segments) {
            const std::string terrain =
                get_primary_overmapbuffer().ter(overmap_tile(segment.position)).id().str();
            if (terrain != segment.terrain) {
                throw std::runtime_error(
                    "Site terrain mismatch: expected " + segment.terrain + ", saw " + terrain);
            }
        }

        const auto start = absolute_square(recipe.start);
        g->place_player_overmap(project_to<coords::omt>(start));
        const auto local = abs_to_bub(start);
        if (!get_map().inbounds(local) || get_map().has_flag(TFLAG_NO_FLOOR, local)
            || (get_avatar().abs_pos() != start && !g->is_empty(local))) {
            throw std::runtime_error("Starting square is obstructed or has no floor");
        }
        if (get_avatar().abs_pos() != start) { g->place_player(local); }
        if (get_avatar().abs_pos() != start) {
            throw std::runtime_error("Could not place player at the requested starting position");
        }
        for (const auto& [id, count] : recipe.supplies) {
            const itype_id type(id);
            if (!type.is_valid()) { throw std::runtime_error("Unknown supply item " + id); }
            for (int i = 0; i < count; ++i) { get_avatar().i_add(item::spawn(type)); }
        }
        if (recipe.protect) {
            get_avatar().set_mutation(trait_id("DEBUG_CLOAK"));
            get_avatar().set_mutation(trait_id("DEBUG_NODMG"));
        }
        begin = calendar::turn;
        ready = true;
    }

    void observe(const step& current) {
        avatar& player = get_avatar();
        const auto vehicle = get_map().veh_at(player.bub_pos());
        const bool driving =
            g->remoteveh() != nullptr || (vehicle && vehicle->vehicle().player_in_control(player));
        auto monsters = g->all_monsters();
        checkpoint& evidence = checkpoints.emplace_back(checkpoint{
            .name = current.checkpoint,
            .position = position_of(player.abs_pos()),
            .turns = elapsed(),
            .monsters = static_cast<int>(std::distance(monsters.begin(), monsters.end())),
            .driving = driving,
            .messages = Messages::recent_messages(8),
        });
        auto fail = [&](const std::string& reason) {
            if (evidence.failure.empty()) { evidence.failure = reason; }
        };
        if (current.position && evidence.position != *current.position) {
            fail("Player position differs from expectation");
        }
        if (evidence.monsters < current.min_monsters) { fail("Too few active monsters"); }
        if (current.driving && evidence.driving != *current.driving) {
            fail("Vehicle control differs from expectation");
        }
        for (const tile_check& check : current.tiles) {
            const auto point = abs_to_bub(absolute_square(check.position));
            if (!get_map().inbounds(point)) {
                fail("Tile to check is outside the active map");
                continue;
            }
            const ter_t& terrain = get_map().ter(point).obj();
            const furn_t& furniture = get_map().furn(point).obj();
            const auto* door = map_inspection::door_state(terrain, furniture);
            auto& tile = evidence.tiles.emplace_back(tile_observation{
                .position = check.position,
                .terrain = terrain.id.str(),
                .furniture = furniture.id.str(),
                .door = door ? door : "",
            });
            if (check.terrain && *check.terrain != tile.terrain) {
                fail("Terrain differs from expectation");
            }
            if (check.furniture && *check.furniture != tile.furniture) {
                fail("Furniture differs from expectation");
            }
            if (check.door && *check.door != tile.door) {
                fail("Door state differs from expectation");
            }
        }
        for (const auto& [id, count] : current.inventory) {
            const itype_id type(id);
            if (!type.is_valid()) { throw std::runtime_error("Unknown inventory item " + id); }
            int actual = get_avatar().amount_of(type, false);
            evidence.inventory.emplace(id, actual);
            if (actual != count) { fail("Inventory count differs for " + id); }
        }
        if (!evidence.failure.empty()) {
            throw std::runtime_error("Checkpoint " + evidence.name + ": " + evidence.failure);
        }
    }

    void checkpoint_boundary() {
        if (!ready) { throw std::runtime_error("Unexpected input while preparing the game"); }
        if (get_avatar().is_dead_state()) {
            throw std::runtime_error("Player died before the final checkpoint");
        }
        check_turn_limit();
        while (cursor < recipe.steps.size()) {
            const step& current = recipe.steps[cursor];
            if (current.optional) {
                ++optional_skipped;
                ++cursor;
                continue;
            }
            if (current.checkpoint.empty()) { return; }
            observe(current);
            ++cursor;
        }
        throw playtest_complete{};
    }

    auto input(std::string_view context) -> input_event {
        if (!ready) { throw std::runtime_error("Unexpected input while preparing the game"); }
        check_turn_limit();
        const std::string actual = context.empty() ? "(unclassified)" : std::string(context);
        while (cursor < recipe.steps.size() && recipe.steps[cursor].optional
               && context != recipe.steps[cursor].context) {
            ++optional_skipped;
            ++cursor;
        }
        if (cursor >= recipe.steps.size()) {
            throw std::runtime_error("Playtest input exhausted in context " + actual);
        }
        const step& current = recipe.steps[cursor];
        if (!current.checkpoint.empty()) {
            throw std::runtime_error(
                "Unexpected input context " + actual + " before checkpoint " + current.checkpoint);
        }
        if (context != current.context) {
            throw std::runtime_error(
                "Expected input context " + current.context + ", saw " + actual + " before key "
                + current.key);
        }
        const int code = inp_mngr.get_keycode(current.key);
        if (!code) { throw std::runtime_error("Unknown input key " + current.key); }
        ++cursor;
        return input_event(code, input_event_t::keyboard);
    }

    auto elapsed() const -> int { return to_turns<int>(calendar::turn - begin); }

    void check_turn_limit() const {
        if (elapsed() > recipe.turn_limit) {
            throw std::runtime_error("Playtest turn limit exceeded");
        }
    }

    const playtest_scenario& recipe;
    time_point begin = calendar::turn;
    bool ready = false;
    size_t cursor = 0;
    size_t optional_skipped = 0;
    std::vector<checkpoint> checkpoints;
};

void write_report(JsonOut& json, const playtest_run& run, const std::string& error) {
    json.start_object();
    json.member("format_version", 1);
    json.member("status", error.empty() ? "pass" : "fail");
    if (!error.empty()) { json.member("error", error); }
    json.member("seed", run.recipe.seed);
    json.member("start", run.recipe.start);
    json.member("protected", run.recipe.protect);
    json.member("steps_consumed", run.cursor);
    json.member("optional_keys_skipped", run.optional_skipped);
    if (run.ready) {
        json.member("position", position_of(get_avatar().abs_pos()));
        json.member("turns", run.elapsed());
    }
    if (run.recipe.origin) {
        json.member("location", run.recipe.location);
        json.member("origin", *run.recipe.origin);
    }
    json.member("checkpoints");
    json.start_array();
    for (const auto& evidence : run.checkpoints) {
        json.start_object();
        json.member("name", evidence.name);
        json.member("position", evidence.position);
        json.member("turns", evidence.turns);
        json.member("monsters", evidence.monsters);
        json.member("driving", evidence.driving);
        if (!evidence.failure.empty()) { json.member("failure", evidence.failure); }
        json.member("inventory", evidence.inventory);
        json.member("messages", evidence.messages);
        json.member("tiles");
        json.start_array();
        for (const auto& tile : evidence.tiles) {
            json.start_object();
            json.member("position", tile.position);
            json.member("terrain", tile.terrain);
            json.member("furniture", tile.furniture);
            json.member("door", tile.door);
            json.end_object();
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
    json.end_object();
}

} // namespace

auto main(int argc, char* argv[]) -> int {
    if (argc != 4) {
        std::cerr << "Usage: cata_playtest SCENARIO USER_DIR REPORT\n";
        return 2;
    }
    try {
        const playtest_scenario recipe = read_scenario(argv[1]);
        playtest_run run(recipe);
        std::string failure{};
        headless_input::set_source(
            [&run](std::string_view context) { return run.input(context); },
            [&run] { run.checkpoint_boundary(); });
        const on_out_of_scope unbind([] { headless_input::set_source({}); });
        const on_out_of_scope cleanup([] {
            if (g) {
                g->discard_game_session();
                g.reset();
            }
            game_ui::shutdown();
        });
        try {
            start_game(recipe, argv[2]);
            run.place_start();
            while (!g->do_turn()) { run.check_turn_limit(); }
            failure = "Game ended before the final checkpoint";
        } catch (const playtest_complete&) {
            // Reaching the checkpoint is the supported end of a scripted session.
            if (debug_has_error_been_observed()) {
                failure = "The engine logged a gameplay error. Check the playtest diagnostics.";
            }
        } catch (const std::exception& error) { failure = error.what(); }
        std::ofstream output(argv[3]);
        if (!output) { throw std::runtime_error("Could not write playtest report"); }
        JsonOut report(output);
        write_report(report, run, failure);
        output << '\n';
        return failure.empty() ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "game-playtest: " << error.what() << '\n';
        return 2;
    }
}
