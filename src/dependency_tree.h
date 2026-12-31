#pragma once

#include "type_id.h"

#include <map>
#include <string>
#include <vector>

class dependency_tree {
public:
    void init(
        const std::map<mod_id, std::vector<mod_id>>& dependencies,
        const std::map<mod_id, std::vector<mod_id>>& conflicts,
        const std::map<mod_id, std::string>& unavailable = {});

    // Includes each requested pack and its dependencies once, with dependencies first.
    // Throws std::runtime_error if the complete selection cannot be loaded.
    auto resolve(const std::vector<mod_id>& requested) const -> std::vector<mod_id>;

private:
    std::map<mod_id, std::vector<mod_id>> dependencies_;
    std::map<mod_id, std::vector<mod_id>> conflicts_;
    std::map<mod_id, std::string> unavailable_;
};
