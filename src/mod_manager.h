#pragma once

#include "catalua_type_operators.h"
#include "pimpl.h"
#include "type_id.h"

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

struct WORLDINFO;
class dependency_tree;
struct mod_display_info {
private:
    std::string name_;
    std::string description_;

public:
    mod_display_info() = default;
    mod_display_info(std::string name, std::string description);
    auto name() const -> std::string;
    auto description() const -> std::string;
};

struct MOD_INFORMATION {
private:
    mod_display_info display_info;

public:
    auto name() const -> std::string;
    auto name_raw() const -> std::string;
    auto description() const -> std::string;

    void set_display_info(mod_display_info&& info) { display_info = std::move(info); }

    mod_id ident;

    /** Directory to load JSON from relative to directory containing modinfo.json */
    std::string path;

    /** Full path to modinfo.json, for debug purposes */
    std::string path_full;

    /**
     *  The license the mod is under, preferably named such that people may find it
     *  Ex: CC-BY-SA 4.0, GPL v3 only, MIT, CC0, BSD 3-clause, Hippocratic License 3.0
     *  Non-FOSS should use "All Rights Reserved" or "Source Available"
     */
    std::string license;

    /** All authors who have added content to the mod (excluding maintenance changes) */
    std::set<std::string> authors;

    /**
     *  Assigned maintainers responsible for maintaining compatibility with core
     *  @note these should be verbatim GH account names
     */
    std::set<std::string> maintainers;

    /** Mod-relative loading screen image file or directory paths */
    std::set<std::string> loading_images;

    /**
     * Arbitrary string that should help maintainers in figuring out
     * what version of the mod the error in a bugreport comes from.
     * Recommended use is to set latest mod update date here.
     */
    std::string version;

    /** If mod uses Lua API, specifies version of the API being used. */
    std::optional<int> lua_api_version;

    /** What other mods must be loaded prior to this one? */
    std::vector<mod_id> dependencies;

    /** What mods cannot be loaded together with this one? */
    std::vector<mod_id> conflicts;

    LUA_TYPE_OPS(MOD_INFORMATION, ident);
};

namespace mod_management {
using t_mod_list = std::vector<mod_id>;

mod_id get_default_core_content_pack();
} // namespace mod_management

/// Immutable after startup. Only explicitly registered packs participate in resolution.
class mod_manager {
public:
    using t_mod_list = mod_management::t_mod_list;
    explicit mod_manager(const std::string& fixture_dir);
    ~mod_manager();

    auto available() const -> const std::map<mod_id, MOD_INFORMATION>& { return mod_map; }
    auto all_mods() const -> const t_mod_list& { return registered; }
    auto resolve(const t_mod_list& requested) const -> t_mod_list;
    auto get_default_mods() const -> t_mod_list;
    auto save_mods_list(const WORLDINFO& world) const -> bool;
    auto load_mods_list(const WORLDINFO& world) const -> t_mod_list;

private:
    pimpl<dependency_tree> tree;
    std::map<mod_id, MOD_INFORMATION> mod_map;
    t_mod_list registered;
    t_mod_list default_mods;
    std::map<mod_id, mod_id> mod_replacements;
};
