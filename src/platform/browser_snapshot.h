#pragma once

#include <string>

namespace browser_snapshot {
auto save() -> std::string;
auto load(const std::string& input) -> std::string;
} // namespace browser_snapshot
