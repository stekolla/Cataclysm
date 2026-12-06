#include "platform/browser_snapshot.h"

#include "avatar.h"
#include "calendar.h"
#include "coordinates.h"
#include "game.h"
#include "game/active_world.h"
#include "game/save_load.h"
#include "game/savegame_format.h"
#include "game_constants.h"
#include "get_version.h"
#include "json.h"
#include "overmap/omdata.h"
#include "overmap/overmapbuffer.h"
#include "world.h"
#include "worldfactory.h"

#include <algorithm>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace browser_snapshot {
namespace {
auto identity(std::optional<bool> site_matches = std::nullopt) -> std::string {
    const auto& u = get_avatar();
    const auto& info = *get_active_world()->info;
    const auto save = save_t::from_save_id(u.get_save_id());
    std::vector<std::string> others;
    for (const auto& entry : info.world_saves) {
        if (entry != save) { others.push_back(entry.base_path()); }
    }
    std::ostringstream output;
    JsonOut json(output);
    json.start_object();
    json.member("runtime", "gameplay");
    json.member("world", info.world_name);
    json.member("world_path", info.folder_path());
    json.member("seed", g->get_seed());
    json.member("character_id", u.get_save_id());
    json.member("save_path", save.base_path());
    json.member("save_version", savegame_version);
    json.member("engine_revision", getVersionString());
    json.member("other_save_paths", others);
    json.member("turn", to_turn<int>(calendar::turn));
    json.member("player");
    json.start_object();
    json.member("name", u.get_name());
    json.member("dimension", u.get_dimension().str());
    json.member("position");
    json.start_object();
    json.member("x", u.abs_pos().x());
    json.member("y", u.abs_pos().y());
    json.member("z", u.abs_pos().z());
    json.end_object();
    json.end_object();
    if (site_matches) { json.member("inspection_site_matches", *site_matches); }
    json.end_object();
    return output.str();
}
} // namespace

auto save() -> std::string {
    if (!save_load::save_active_game(false)) {
        throw std::runtime_error(
            "Could not save and persist the active game. No snapshot was created.");
    }
    return identity();
}

auto load(const std::string& input) -> std::string {
    std::istringstream stream(input);
    JsonIn json(stream);
    const auto args = json.get_object();
    const auto world = args.get_string("world");
    constexpr std::string_view prefix = "snapshot-";
    if (!world.starts_with(prefix) || world.size() != prefix.size() + 32
        || !std::ranges::all_of(world.substr(prefix.size()), [](char ch) {
               return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
           })) {
        throw std::runtime_error("Expected an isolated development snapshot world.");
    }
    const auto version = args.get_int("save_version");
    if (version <= 0 || version > savegame_version) {
        throw std::runtime_error(
            "The current engine does not support this snapshot's game save version.");
    }
    const auto save = save_t::from_save_id(args.get_string("character_id"));
    std::optional<tripoint_abs_omt> site;
    std::string terrain;
    std::string dimension;
    if (args.has_member("inspection")) {
        const auto inspection = args.get_object("inspection");
        const auto pos = inspection.get_object("position");
        const auto x = pos.get_int("x");
        const auto y = pos.get_int("y");
        const auto z = pos.get_int("z");
        if (x < -1'000'000 || x > 1'000'000 || y < -1'000'000 || y > 1'000'000 || z < -OVERMAP_DEPTH
            || z > OVERMAP_HEIGHT) {
            throw std::runtime_error("Invalid snapshot inspection site position.");
        }
        site.emplace(x, y, z);
        terrain = inspection.get_string("terrain_id");
        dimension = inspection.get_string("dimension");
    }
    world_generator->init();
    if (!world_generator->has_world(world)) {
        throw std::runtime_error(
            "Could not find the restored snapshot world in the browser saves.");
    }
    auto& info = *world_generator->get_world(world);
    if (!info.save_exists(save) || !save_load::load_from_title(info, save)) {
        throw std::runtime_error(
            "The expected character save could not be loaded from the restored world.");
    }
    const auto& current_dimension = get_avatar().get_dimension();
    return identity(
        site
            ? std::optional(
                  current_dimension.str() == dimension
                  && get_overmapbuffer(current_dimension).ter_existing(*site).id().str() == terrain)
            : std::nullopt);
}
} // namespace browser_snapshot
