#include "dependency_tree.h"

#include "string_formatter.h"
#include "translations.h"

#include <optional>
#include <stdexcept>

void dependency_tree::init(
    const std::map<mod_id, std::vector<mod_id>>& dependencies,
    const std::map<mod_id, std::vector<mod_id>>& conflicts,
    const std::map<mod_id, std::string>& unavailable) {
    dependencies_ = dependencies;
    conflicts_ = conflicts;
    unavailable_ = unavailable;
}

auto dependency_tree::resolve(const std::vector<mod_id>& requested) const -> std::vector<mod_id> {
    struct visit {
        std::optional<mod_id> required_by;
        bool complete = false;
    };
    std::map<mod_id, visit> visited;
    std::vector<mod_id> ordered;

    const auto describe_path = [&visited](const mod_id& id) {
        std::string path = id.str();
        for (auto parent = visited.at(id).required_by; parent;
             parent = visited.at(*parent).required_by) {
            path = parent->str() + " -> " + path;
        }
        return path;
    };

    const auto resolve_pack =
        [&](const auto& self, const mod_id& id, std::optional<mod_id> required_by) -> void {
        auto [position, inserted] = visited.try_emplace(id, visit{.required_by = required_by});
        if (!inserted) {
            if (!position->second.complete) {
                throw std::runtime_error(string_format(
                    _("Content pack dependency cycle (%s -> %s)."), describe_path(*required_by),
                    id.str()));
            }
            return;
        }
        const auto unavailable = unavailable_.find(id);
        if (unavailable != unavailable_.end()) {
            throw std::runtime_error(string_format(
                _("Unavailable content pack (%s). %s"), describe_path(id), unavailable->second));
        }
        const auto dependencies = dependencies_.find(id);
        if (dependencies == dependencies_.end()) {
            throw std::runtime_error(
                string_format(_("Missing content pack (%s)."), describe_path(id)));
        }
        for (const mod_id& dependency : dependencies->second) { self(self, dependency, id); }
        position->second.complete = true;
        ordered.push_back(id);
    };

    for (const mod_id& id : requested) { resolve_pack(resolve_pack, id, std::nullopt); }
    for (const mod_id& id : ordered) {
        const auto conflicts = conflicts_.find(id);
        if (conflicts == conflicts_.end()) { continue; }
        for (const mod_id& conflict : conflicts->second) {
            if (visited.contains(conflict)) {
                throw std::runtime_error(string_format(
                    _("Content pack %s conflicts with %s."), describe_path(id),
                    describe_path(conflict)));
            }
        }
    }
    return ordered;
}
