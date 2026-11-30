#include "avatar.h"
#include "game_ui.h"
#include "ui.h"
#include "ui/terrain_overlay.h"

#include <climits>
#include <cstddef>
#include <vector>

struct pointmenu_cb::impl_t {
    const std::vector<tripoint_bub_ms>& points;
    int last;                  // to suppress redrawing
    tripoint_rel_ms last_view; // to reposition the view after selecting
    shared_ptr_fast<game_ui::terrain_draw_callback> terrain_draw_cb;

    impl_t(const std::vector<tripoint_bub_ms>& pts);
    ~impl_t();

    auto select(uilist* menu) -> void;
};

pointmenu_cb::impl_t::impl_t(const std::vector<tripoint_bub_ms>& pts): points(pts) {
    last = INT_MIN;
    last_view = get_avatar().view_offset;
    terrain_draw_cb = game_ui::add_terrain_draw_callback([this]() {
        if (last >= 0 && static_cast<size_t>(last) < points.size()) {
            game_ui::draw_trail_to_square(get_avatar().view_offset, true);
        }
    });
}

pointmenu_cb::impl_t::~impl_t() { get_avatar().view_offset = last_view; }

auto pointmenu_cb::impl_t::select(uilist* const menu) -> void {
    if (last == menu->selected) { return; }
    last = menu->selected;
    auto& viewer = get_avatar();
    if (menu->selected < 0 || menu->selected >= static_cast<int>(points.size())) {
        viewer.view_offset = tripoint_rel_ms::zero();
    } else {
        const tripoint_bub_ms& center = points[menu->selected];
        viewer.view_offset = center - viewer.bub_pos();
        // TODO: Remove this line when it's safe
        viewer.view_offset.z() = 0;
    }
    game_ui::invalidate_main_ui_adaptor();
}

pointmenu_cb::pointmenu_cb(const std::vector<tripoint_bub_ms>& pts): impl(pts) {}

pointmenu_cb::~pointmenu_cb() = default;

void pointmenu_cb::select(uilist* const menu) { impl->select(menu); }
