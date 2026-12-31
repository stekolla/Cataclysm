#include "mod_manager.h"

#include "assign.h"
#include "cata_utility.h"
#include "debug.h"
#include "dependency_tree.h"
#include "filesystem.h"
#include "fstream_utils.h"
#include "init_content.h"
#include "json.h"
#include "path_info.h"
#include "string_formatter.h"
#include "string_id.h"
#include "translations.h"
#include "world.h"

#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
std::unique_ptr<const mod_manager> catalog;

template <typename Reader> void read_document(const std::string& path, Reader reader) {
    if (!file_exist(path)) { throw std::runtime_error(string_format(_("Missing file %s"), path)); }
    std::istringstream stream(read_entire_file(path));
    JsonIn input(stream, path);
    reader(input);
    if (input.get_ate_separator() || (stream >> std::ws).peek() != EOF) {
        throw std::runtime_error("Unexpected trailing data in " + path);
    }
}

auto read_manifest(const mod_id& id, const std::string& path) -> MOD_INFORMATION {
    MOD_INFORMATION modfile;
    modfile.path_full = path + "/modinfo.json";
    read_document(modfile.path_full, [&](JsonIn& input) {
        auto entries = input.get_array();
        if (entries.size() != 1) {
            throw std::runtime_error(modfile.path_full + " must contain one MOD_INFO");
        }
        auto jo = entries.get_object(0);
        if (jo.get_string("type") != "MOD_INFO" || jo.get_string("id") != id.str()) {
            jo.throw_error("Expected MOD_INFO for " + id.str());
        }
        modfile.ident = id;
        modfile.path = path;
        if (jo.has_member("path")) { modfile.path += "/" + jo.get_string("path"); }
        if (!dir_exist(modfile.path)) {
            jo.throw_error("Missing content directory " + modfile.path);
        }
        modfile.set_display_info(
            mod_display_info(jo.get_string("name"), jo.get_string("description", "")));
        assign(jo, "license", modfile.license);
        assign(jo, "authors", modfile.authors);
        assign(jo, "maintainers", modfile.maintainers);
        assign(jo, "loading_images", modfile.loading_images);
        assign(jo, "version", modfile.version);
        assign(jo, "lua_api_version", modfile.lua_api_version);
        assign(jo, "dependencies", modfile.dependencies);
        assign(jo, "conflicts", modfile.conflicts);
    });
    return modfile;
}
} // namespace

void init::initialize_content_catalog(const std::string& fixture_dir) {
    if (catalog) { throw std::logic_error("Content catalog already initialized"); }
    catalog = std::make_unique<const mod_manager>(fixture_dir);
}

auto init::content_catalog() -> const mod_manager& {
    if (!catalog) { throw std::logic_error("Content catalog has not been initialized"); }
    return *catalog;
}

template <> const MOD_INFORMATION& string_id<MOD_INFORMATION>::obj() const {
    const auto& map = init::content_catalog().available();
    const auto iter = map.find(*this);
    if (iter == map.end()) {
        debugmsg("Invalid mod %s requested", str());
        static const MOD_INFORMATION dummy{};
        return dummy;
    }
    return iter->second;
}

template <> bool string_id<MOD_INFORMATION>::is_valid() const {
    return init::content_catalog().available().contains(*this);
}

auto MOD_INFORMATION::name() const -> std::string {
    if (display_info.name().empty()) {
        // "No name" gets confusing if many mods have no name
        //~ name of a mod that has no name entry, (%s is the mods identifier)
        return string_format(_("No name (%s)"), ident.c_str());
    } else {
        return display_info.name();
    }
}

auto MOD_INFORMATION::name_raw() const -> std::string {
    if (display_info.name().empty()) {
        return string_format("No name (%s)", ident.c_str());
    } else {
        return display_info.name();
    }
}

auto MOD_INFORMATION::description() const -> std::string { return display_info.description(); }

mod_id mod_management::get_default_core_content_pack() { return mod_id("bn"); }

bool is_strict_enabled(const std::string& src) {
    return src == mod_management::get_default_core_content_pack().str();
}

mod_manager::mod_manager(const std::string& fixture_dir) {
    const auto root = PATH_INFO::moddir();
    const auto core = mod_management::get_default_core_content_pack();
    std::map<mod_id, std::string> locations;
    std::map<mod_id, std::string> unavailable;
    std::map<mod_id, t_mod_list> dependencies;
    std::map<mod_id, t_mod_list> conflicts;

    const auto register_pack = [&](const mod_id& id, const std::string& dir, bool required) {
        const auto [it, inserted] = locations.emplace(id, dir);
        if (!inserted) {
            throw std::runtime_error(
                "Duplicate content pack " + id.str() + " in " + it->second + "/modinfo.json and "
                + dir + "/modinfo.json");
        }
        registered.push_back(id);
        try {
            auto pack = read_manifest(id, dir);
            if (id == core && !pack.dependencies.empty()) {
                throw std::runtime_error("The core pack cannot depend on another pack");
            }
            dependencies.emplace(id, pack.dependencies);
            conflicts.emplace(id, pack.conflicts);
            mod_map.emplace(id, std::move(pack));
        } catch (const std::exception& error) {
            if (required) { throw; }
            unavailable.emplace(id, error.what());
            DebugLog(DL::Warn, DC::Main) << "Unavailable pack " << id.str() << ": " << error.what();
        }
    };
    read_document(root + "catalog.json", [&](JsonIn& input) {
        auto jo = input.get_object();
        if (jo.get_string("core") != core.str()) { jo.throw_error("Expected core bn"); }
        register_pack(core, root + core.str(), true);
        if (!jo.has_array("expansions")) { jo.throw_error("Expected expansions array"); }
        for (const JsonObject entry : jo.get_array("expansions")) {
            const mod_id id(entry.get_string("id"));
            if (id.str().empty() || id.str() == "." || id.str() == ".."
                || id.str().find_first_of("/\\") != std::string::npos) {
                entry.throw_error("Expected a single pack directory name");
            }
            register_pack(id, root + id.str(), false);
            if (entry.get_bool("enabled_by_default", false)) { default_mods.push_back(id); }
        }
    });
    if (!fixture_dir.empty()) { register_pack(mod_id("test_data"), fixture_dir, true); }
    tree->init(dependencies, conflicts, unavailable);
    read_document(PATH_INFO::mods_replacements(), [&](JsonIn& input) {
        input.start_array();
        while (!input.end_array()) {
            auto row = input.get_array();
            if (row.size() < 1 || row.size() > 2) {
                throw std::runtime_error("Invalid retirement mapping");
            }
            const mod_id old_id(row.get_string(0));
            const mod_id replacement(row.size() == 2 ? row.get_string(1) : "");
            if (locations.contains(old_id)
                || !mod_replacements.emplace(old_id, replacement).second) {
                throw std::runtime_error("Duplicate or active retired pack " + old_id.str());
            }
        }
    });
}

mod_manager::~mod_manager() = default;

auto mod_manager::resolve(const t_mod_list& requested) const -> t_mod_list {
    t_mod_list roots{mod_management::get_default_core_content_pack()};
    roots.insert(roots.end(), requested.begin(), requested.end());
    return tree->resolve(roots);
}

auto mod_manager::get_default_mods() const -> t_mod_list { return resolve(default_mods); }

auto mod_manager::load_mods_list(const WORLDINFO& world) const -> t_mod_list {
    t_mod_list requested;
    const auto path = world.folder_path() + "/mods.json";
    read_document(path, [&](JsonIn& input) {
        input.start_array();
        while (!input.end_array()) {
            const mod_id id(input.get_string());
            const auto it = mod_replacements.find(id);
            if (it == mod_replacements.end()) {
                requested.push_back(id);
            } else if (!it->second.str().empty()) {
                requested.push_back(it->second);
            }
        }
    });
    return resolve(requested);
}

auto mod_manager::save_mods_list(const WORLDINFO& world) const -> bool {
    if (world.active_mod_order.empty()) { return false; }
    const auto path = world.folder_path() + "/mods.json";
    return write_to_file(
        path,
        [&](std::ostream& fout) {
            JsonOut json(fout, true); // pretty-print
            json.write(world.active_mod_order);
        },
        _("list of mods"));
}

mod_display_info::mod_display_info(std::string name, std::string description)
    : name_(std::move(name)),
      description_(std::move(description)) {}

auto mod_display_info::name() const -> std::string { return name_; }

auto mod_display_info::description() const -> std::string { return description_; }
