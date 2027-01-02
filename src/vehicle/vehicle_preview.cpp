#include "vehicle_preview.h"

#include "translations.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_part.h"

#include <algorithm>
#include <set>

#if defined(TILES)
#    include "cached_options.h"
#    include "cata_tiles.h"
#    include "cata_utility.h"
#    include "sdltiles.h"
#    include "ui/grid_overlay.h"
#    include "units_utility.h"
#    include "vehicle_display.h"

#    include <cmath>
#endif

auto vehicle_preview::title() const -> std::string {
    switch (view) {
        case vehicle_view::inspect:
            return candidate ? _("Placement") : _("Inspect");
        case vehicle_view::exterior:
            return _("Exterior");
        case vehicle_view::interior:
            return _("Interior");
        case vehicle_view::structure:
            return _("Structure");
        case vehicle_view::damage:
            return _("Damage");
    }
    return {};
}

auto vehicle_preview::cells() const -> std::vector<vehicle_preview_cell> {
    std::vector<vehicle_preview_cell> result;
    std::set<tripoint_mnt_veh> drawn;
    if (view == vehicle_view::inspect) {
        if (candidate) {
            result.push_back({center, -1, candidate});
            drawn.insert(center);
        } else if (selected >= 0 && selected < veh.part_count() && !veh.cpart(selected).removed
                   && veh.cpart(selected).mount == center) {
            result.push_back({center, selected});
            drawn.insert(center);
        }
    }
    for (const int frame : veh.all_standalone_parts()) {
        const auto mount = veh.cpart(frame).mount;
        if (!drawn.insert(mount).second) { continue; }
        int index = frame;
        switch (view) {
            case vehicle_view::inspect:
                index = veh.part_displayed_at(mount);
                break;
            case vehicle_view::structure:
                break;
            case vehicle_view::exterior: {
                index = veh.part_displayed_at(mount);
                const int roof = veh.roof_at_part(frame);
                if (roof >= 0 && (index < 0 || !veh.part_flag(index, "NO_ROOF_NEEDED"))) {
                    index = roof;
                }
                break;
            }
            case vehicle_view::interior:
                // Explicit cutaway even when the avatar is outside the vehicle.
                for (int p : veh.parts_at_relative(mount, true)) {
                    const auto& info = veh.part_info(p);
                    if (!info.has_flag(VPFLAG_ROOF) && info.location != "on_roof"
                        && info.z_order > veh.part_info(index).z_order) {
                        index = p;
                    }
                }
                break;
            case vehicle_view::damage:
                // Surface hidden damage even under intact roof or armour.
                index = veh.part_displayed_at(mount);
                for (int p : veh.parts_at_relative(mount, true)) {
                    if (index < 0
                        || veh.cpart(p).damage_percent() > veh.cpart(index).damage_percent()) {
                        index = p;
                    }
                }
                break;
        }
        if (index >= 0) { result.push_back({mount, index}); }
    }
    return result;
}

#if defined(TILES)
void cata_tiles::display_vehicle(const vehicle_preview& preview, const text_grid& pane, int zoom) {
    const grid_overlay overlay(pane);
    if (!overlay) { return; }
    const auto restore_width = restore_on_out_of_scope(tile_width);
    const auto restore_height = restore_on_out_of_scope(tile_height);
    const auto restore_ratio_x = restore_on_out_of_scope(tile_ratiox);
    const auto restore_ratio_y = restore_on_out_of_scope(tile_ratioy);
    const auto restore_warp = restore_on_out_of_scope(active_warp_hash);
    set_draw_scale(zoom);

    const auto area = get_window_dimensions(pane);
    const point center =
        area.window_pos_pixel + (area.window_size_pixel - point(tile_width, tile_height)) / 2;
    const std::string empty;
    const auto draw =
        [&](const tile_search_params& tile, point pixel, const color_tint_pair& tint) {
            int height = 0;
            draw_from_id_string(
                tile, tripoint_bub_ms(pixel.x, pixel.y, 0), tint.first, tint.second,
                lit_level::BRIGHT, false, 0, true, height);
        };

    const auto pixel_at = [&](tripoint_mnt_veh mount) {
        const auto q = (mount - preview.center).xy().rotate(3);
        return center + point(q.x() * tile_width, q.y() * tile_height);
    };
    bool occupied = false;
    for (const auto& cell : preview.cells()) {
        const point pixel = pixel_at(cell.mount);
        const auto* part = cell.candidate ? nullptr : &preview.veh.cpart(cell.index);
        char mod = 0;
        const auto id = part ? vehicle_part_sprite(*part, mod) : cell.candidate->get_id();
        const auto tint = part ? get_vpart_color(*part) : get_vpart_color(*cell.candidate);
        const int state = mod == 1 ? open_ : mod == 2 ? broken : 0;
        const auto direction = normalize(270_degrees + (part ? part->direction : 0_degrees));
        const int rotation = static_cast<int>(std::round(to_degrees(direction)));
        const std::string name = "vp_" + id.str();
        draw({name, C_VEHICLE_PART, empty, state, rotation, nullptr, &cell.mount}, pixel, tint);
        occupied |= cell.mount == preview.center;

        if (preview.view == vehicle_view::damage && part && part->damage_percent() > 0) {
            const int thickness = std::max(2, tile_height / 8);
            const int length =
                std::clamp(static_cast<int>(tile_width * part->damage_percent()), 1, tile_width);
            const point bottom = pixel + point(0, tile_height - thickness);
            geometry->rect(renderer, bottom, tile_width, thickness, color_to_sdl(c_black));
            geometry->rect(renderer, bottom, length, thickness,
                           color_to_sdl(part->is_broken() ? c_light_red : c_yellow));
        }
    }
    if (occupied) { draw({"highlight", C_NONE, empty, 0, 0}, center, {}); }
    draw({"cursor", C_NONE, empty, 0, 0}, center, {});
    if (preview.obstructed) {
        const auto red = color_to_sdl(c_light_red);
        geometry->rect(renderer, center, tile_width, 2, red);
        geometry->rect(renderer, center + point(0, tile_height - 2), tile_width, 2, red);
        geometry->rect(renderer, center, 2, tile_height, red);
        geometry->rect(renderer, center + point(tile_width - 2, 0), 2, tile_height, red);
    }
    if (debug_mode) {
        const auto middle = point(tile_width, tile_height) / 2;
        const point com = pixel_at(preview.veh.local_center_of_mass()) + middle;
        const point pivot = pixel_at(preview.veh.pivot_point()) + middle;
        const point start = area.window_pos_pixel;
        const point end = start + area.window_size_pixel;
        const auto green = color_to_sdl(c_green);
        const auto red = color_to_sdl(c_red);
        geometry->rect(renderer, point(start.x, com.y), std::max(0, com.x - start.x), 1, green);
        geometry->rect(renderer, point(com.x, start.y), 1, std::max(0, com.y - start.y), green);
        geometry->rect(renderer, pivot, std::max(0, end.x - pivot.x), 1, red);
        geometry->rect(renderer, pivot, 1, std::max(0, end.y - pivot.y), red);
    }
}
#endif
