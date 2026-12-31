#pragma once

#include <set>
#include <string>
#include <vector>

// Session-only bookmarks. Store stack characteristics and visible order, never item references.
struct transfer_view {
    std::set<std::string> folded;
    std::vector<std::string> order;
    int selected = 0;
    int offset = 0;
};
