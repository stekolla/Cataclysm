#pragma once

#include "json.h"

#include <algorithm>
#include <array>
#include <map>
#include <string>

// Dusk coordinates describe the whole transparent item sprite, including
// padding. The lip clips the bottom edge behind an existing shelf or rim.
struct item_surface_view {
    int x = 0;
    int y = 0;
    int size = 0;
    int capacity = 0;
    int lip = 0;
    int max_ml = 0;

    struct placement {
        int left;
        int top;
        int extent;
    };

    auto place(int index, int count) const -> placement {
        if (count == 1) { return {x - size / 2, y - size / 2, size}; }
        if (count == 2) {
            const int extent = std::min(15, 2 * std::min(x, 32 - x) - 12);
            return {x + (index == 0 ? -6 : 6) - extent / 2, y - extent / 2, extent};
        }
        // Three small items form a staggered group on a broad work surface.
        return {x - 6 + (index - 1) * 8, y - 6 + (index == 1 ? -5 : 4), 13};
    }
};

struct item_surfaces {
    using views = std::array<item_surface_view, 4>;
    std::map<std::string, views, std::less<>> profiles;

    explicit item_surfaces(const JsonArray& definitions) {
        for (const JsonObject& def : definitions) {
            const auto limit = def.get_int("max_ml");
            const auto facings = def.get_array("views");
            views result{};
            if (limit <= 0 || facings.size() != result.size()) {
                def.throw_error("Expected a positive volume and four furniture views");
            }
            for (size_t i = 0; i < result.size(); ++i) {
                const auto a = facings.get_array(i);
                if (a.size() == 0) { continue; }
                if (a.size() != 5) { def.throw_error("Invalid furniture surface view"); }
                auto& view = result[i];
                view =
                    {a.get_int(0), a.get_int(1), a.get_int(2), a.get_int(3), a.get_int(4), limit};
                if (view.capacity < 1 || view.capacity > 3 || view.lip <= view.y || view.lip > 32
                    || view.x < 0 || view.x > 32 || view.y < 0 || view.y > 32 || view.size <= 0
                    || view.size > 32) {
                    def.throw_error("Invalid furniture surface limits");
                }
                for (int n = 1; n <= view.capacity; ++n) {
                    for (int j = 0; j < n; ++j) {
                        const auto box = view.place(j, n);
                        if (box.extent < 12 || box.left < 0 || box.top < 0
                            || box.left + box.extent > 32 || box.top + box.extent > 32
                            || box.top + box.extent / 2 >= view.lip) {
                            def.throw_error("Furniture item outside visible surface");
                        }
                    }
                }
            }
            for (const auto& id : def.get_string_array("furniture")) {
                if (!profiles.emplace(id, result).second) {
                    def.throw_error("Duplicate furniture surface");
                }
            }
        }
    }
};
