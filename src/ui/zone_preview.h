#pragma once

#include "coordinates.h"

#include <functional>
#include <optional>
#include <vector>

namespace zone_editor {

struct preview_options {
    std::optional<tripoint_abs_ms>& zone_start;
    std::optional<tripoint_abs_ms>& zone_end;
    bool& zone_cursor;
    std::function<
        auto(const tripoint_abs_ms&, const tripoint_abs_ms&)->std::vector<tripoint_bub_ms>>
        point_generator = {};
    bool is_moving_zone = false;
};

auto create_preview_callback(const preview_options& options) -> std::function<void()>;

} // namespace zone_editor
