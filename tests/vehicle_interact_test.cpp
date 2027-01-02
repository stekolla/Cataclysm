#include "../src/map/map.h"
#include "../src/vehicle/veh_interact.h"
#include "../src/vehicle/vehicle_part.h"
#include "../src/vehicle/vpart_position.h"
#include "avatar.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "coordinates.h"
#include "debug.h"
#include "inventory.h"
#include "item.h"
#include "map_helpers.h"
#include "player_activity.h"
#include "player_helpers.h"
#include "requirements.h"
#include "state_helpers.h"
#include "type_id.h"
#include "vehicle/veh_type.h"
#include "vehicle/vehicle.h"
#include "vehicle/vehicle_display.h"
#include "vehicle/vehicle_preview.h"
#include "vehicle/vehicle_work.h"
#include "vehicle/vpart_range.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

static const activity_id ACT_VEHICLE("ACT_VEHICLE");
static const trait_id trait_DEBUG_HS("DEBUG_HS");

static void test_repair(std::vector<detached_ptr<item>>& tools, bool expect_craftable) {

    const tripoint_bub_ms test_origin(60, 60, 0);
    get_avatar().setpos(test_origin);
    get_avatar().wear_item(item::spawn("backpack"), false);
    for (detached_ptr<item>& gear : tools) { get_avatar().i_add(std::move(gear)); }

    const tripoint_bub_ms vehicle_origin = test_origin + tripoint_rel_ms::south_east();
    vehicle* veh_ptr =
        get_map().add_vehicle(vproto_id("bicycle"), vehicle_origin, -90_degrees, 0, 0);
    REQUIRE(veh_ptr != nullptr);
    // Find the frame at the origin.
    vehicle_part* origin_frame = nullptr;
    for (vehicle_part* part : veh_ptr->get_parts_at(vehicle_origin, "", part_status_flag::any)) {
        if (part->info().location == "structure") {
            origin_frame = part;
            break;
        }
    }
    REQUIRE(origin_frame != nullptr);
    REQUIRE(origin_frame->hp() == origin_frame->info().durability);
    veh_ptr->mod_hp(*origin_frame, -100);
    REQUIRE(origin_frame->hp() < origin_frame->info().durability);

    const vpart_info& vp = origin_frame->info();
    // Assertions about frame part?

    requirement_data reqs = vp.repair_requirements();
    // Bust cache on crafting_inventory()
    get_avatar().mod_moves(1);
    inventory crafting_inv = get_avatar().crafting_inventory();
    bool can_repair = vp.repair_requirements().can_make_with_inventory(
        get_avatar().crafting_inventory(), is_crafting_component);
    CHECK(can_repair == expect_craftable);
}

TEST_CASE("repair_vehicle_part", "[integration]") {
    clear_all_state();
    const time_point bday = calendar::start_of_cataclysm;
    SECTION("welder") {
        std::vector<detached_ptr<item>> tools;
        tools.push_back(item::spawn("welder", bday, 500));
        tools.push_back(item::spawn("goggles_welding"));
        tools.push_back(item::spawn("material_aluminium_ingot", bday, 10));
        test_repair(tools, true);
    }
    SECTION("UPS_modded_welder") {
        std::vector<detached_ptr<item>> tools;
        detached_ptr<item> welder = item::spawn("welder", bday, 0);
        welder->put_in(item::spawn("battery_ups"));
        tools.push_back(std::move(welder));
        tools.push_back(item::spawn("UPS_off", bday, 500));
        tools.push_back(item::spawn("goggles_welding"));
        tools.push_back(item::spawn("material_aluminium_ingot", bday, 10));
        test_repair(tools, true);
    }
    SECTION("welder_missing_goggles") {
        std::vector<detached_ptr<item>> tools;
        tools.push_back(item::spawn("welder", bday, 500));
        tools.push_back(item::spawn("material_aluminium_ingot", bday, 10));
        test_repair(tools, false);
    }
    SECTION("welder_missing_charge") {
        std::vector<detached_ptr<item>> tools;
        tools.push_back(item::spawn("welder", bday, 5));
        tools.push_back(item::spawn("goggles_welding"));
        tools.push_back(item::spawn("material_aluminium_ingot", bday, 10));
        test_repair(tools, false);
    }
    SECTION("UPS_modded_welder_missing_charges") {
        std::vector<detached_ptr<item>> tools;
        detached_ptr<item> welder = item::spawn("welder", bday, 0);
        welder->put_in(item::spawn("battery_ups"));
        tools.push_back(std::move(welder));
        tools.push_back(item::spawn("UPS_off", bday, 5));
        tools.push_back(item::spawn("goggles_welding"));
        tools.push_back(item::spawn("material_aluminium_ingot", bday, 10));
        test_repair(tools, false);
    }
}

TEST_CASE(
    "debug_hammerspace_installs_full_vehicle_battery", "[integration][vehicle][veh_interact]") {
    clear_all_state();

    map& here = get_map();
    avatar& you = get_avatar();
    clear_avatar();
    you.toggle_trait(trait_DEBUG_HS);
    you.set_body();

    const tripoint_bub_ms vehicle_origin(60, 60, 0);
    you.setpos(vehicle_origin + point_south);

    vehicle* veh_ptr = here.add_vehicle(vproto_id("bicycle"), vehicle_origin, 0_degrees, 0, 0);
    REQUIRE(veh_ptr != nullptr);

    const auto install_part_id = vpart_id("storage_battery");
    const itype_id battery("battery");
    const auto mass = veh_ptr->total_mass();
    const int capacity = veh_ptr->fuel_capacity(battery);
    const int charge = veh_ptr->fuel_left(battery);
    const int count = veh_ptr->part_count();
    auto component = item::spawn(install_part_id->item);
    component->ammo_set(component->ammo_default(), -1);
    const auto preview = vehicle_work::installation(*install_part_id, &*component);
    REQUIRE(preview.mass);
    REQUIRE(preview.charge);
    REQUIRE(preview.condition);
    CHECK(veh_ptr->part_count() == count);
    CHECK(veh_ptr->total_mass() == mass);
    CHECK(veh_ptr->fuel_left(battery) == charge);

    const auto reference_part_index = 0;
    const auto reference_part = &veh_ptr->part(reference_part_index);
    const auto reference_pos = map_local_to_abs(here, veh_ptr->bub_part_location(*reference_part));

    you.assign_activity(ACT_VEHICLE, 1, static_cast<int>('i'));
    you.activity->values =
        {reference_pos.x(), reference_pos.y(), reference_pos.z(), 0, 0, 0, reference_part_index};
    you.activity->str_values.push_back(install_part_id.str());
    for (const tripoint_abs_ms& p : veh_ptr->get_points(true)) {
        you.activity->coord_set.insert(p);
    }

    veh_interact::complete_vehicle(you);

    const auto all_parts = veh_ptr->get_all_parts();
    const auto installed_battery = std::find_if(
        all_parts.begin(), all_parts.end(), [&install_part_id](const vpart_reference& part) {
            return part.info().get_id() == install_part_id;
        });

    REQUIRE(installed_battery != all_parts.end());
    CHECK(veh_ptr->part_count() == count + 1);
    CHECK(veh_ptr->total_mass() == mass + *preview.mass);
    CHECK(veh_ptr->fuel_capacity(battery) == capacity + preview.capacity);
    CHECK(veh_ptr->fuel_left(battery) == charge + *preview.charge);
    CHECK(installed_battery->part().hp() == *preview.condition);
    CHECK(installed_battery->part().ammo_remaining() == installed_battery->part().ammo_capacity());
}

TEST_CASE(
    "does_not_board_player_again_when_installing_boardable_part",
    "[integration][vehicle][veh_interact]") {
    clear_all_state();

    map& here = get_map();
    avatar& you = get_avatar();
    clear_avatar();
    you.toggle_trait(trait_DEBUG_HS);
    you.set_body();

    const tripoint_bub_ms vehicle_origin(60, 60, 0);
    vehicle* veh_ptr = here.add_vehicle(vproto_id("bicycle"), vehicle_origin, 0_degrees, 0, 0);
    REQUIRE(veh_ptr != nullptr);
    REQUIRE(here.veh_at(vehicle_origin).part_with_feature(VPFLAG_BOARDABLE, true));
    here.board_vehicle(vehicle_origin, &you);
    REQUIRE(you.in_vehicle);

    const auto reference_pos = map_local_to_abs(here, vehicle_origin);
    you.assign_activity(ACT_VEHICLE, 1, static_cast<int>('i'));
    you.activity->values = {reference_pos.x(), reference_pos.y(), reference_pos.z(), 0, 0, 0, 0};
    you.activity->str_values.push_back("ladder_3");
    for (const tripoint_abs_ms& p : veh_ptr->get_points(true)) {
        you.activity->coord_set.insert(p);
    }

    const auto dmsg = capture_debugmsg_during([&]() { veh_interact::complete_vehicle(you); });

    CHECK(dmsg.empty());
    CHECK(you.in_vehicle);
}

TEST_CASE(
    "vehicle_work_tracks_the_selected_part_after_reindexing",
    "[integration][vehicle][veh_interact]") {
    clear_all_state();
    clear_avatar();
    avatar& you = get_avatar();
    you.toggle_trait(trait_DEBUG_HS);
    you.set_body();
    map& here = get_map();
    const tripoint_bub_ms origin(60, 60, 0);
    you.setpos(origin + point_south);
    vehicle* veh = here.add_vehicle(vproto_id("bicycle"), origin, 0_degrees, 0, 0);
    REQUIRE(veh);
    const vpart_id battery("storage_battery");
    const auto mount = tripoint_mnt_veh::zero();
    const int first = veh->install_part(mount, battery, true);
    const int second = veh->install_part(mount, battery, true);
    const int third = veh->install_part(mount, battery, true);
    REQUIRE(first >= 0);
    REQUIRE(second > first);
    REQUIRE(third > second);
    const auto pos = map_local_to_abs(here, veh->bub_part_location(second));
    const safe_reference<item> selected(veh->part_base(second));
    const safe_reference<item> other(veh->part_base(third));

    const bool lost = GENERATE(false, true);
    veh->remove_part(lost ? second : first);
    veh->part_removal_cleanup();
    REQUIRE(veh->find_part(*other) == second);

    you.assign_activity(ACT_VEHICLE, 1, static_cast<int>('o'));
    you.activity->values = {pos.x(), pos.y(), pos.z(), 0, 0, 0, second};
    you.activity->str_values.push_back(battery.str());
    you.activity->targets.push_back(selected);
    const int before = veh->part_count();
    const auto mass = veh->total_mass();
    const int capacity = veh->fuel_capacity(itype_id("battery"));
    const auto preview = vehicle_work::removal(*veh, second);
    REQUIRE(preview.mass);
    CHECK(veh->total_mass() == mass);
    veh_interact::complete_vehicle(you);
    CHECK(veh->part_count() == before - (lost ? 0 : 1));
    CHECK(veh->total_mass() == (lost ? mass : mass + *preview.mass));
    CHECK(veh->fuel_capacity(itype_id("battery")) == capacity + (lost ? 0 : preview.capacity));
    REQUIRE(other);
    CHECK(veh->find_part(*other) >= 0);
}

TEST_CASE(
    "vehicle_preview_resolves_the_selected_layer_without_installing",
    "[data][vehicle][veh_interact]") {
    vehicle veh;
    const auto mount = tripoint_mnt_veh::zero();
    const int frame = veh.install_part(mount, vpart_id("frame_vertical"), true);
    const int seat = veh.install_part(mount, vpart_id("seat"), true);
    const int roof = veh.install_part(mount, vpart_id("roof"), true);
    const int battery = veh.install_part(mount, vpart_id("storage_battery"), true);
    REQUIRE(frame >= 0);
    REQUIRE(seat >= 0);
    REQUIRE(roof >= 0);
    REQUIRE(battery >= 0);

    vehicle_preview preview{veh, mount, battery};
    const auto check_layer = [&](vehicle_view view, int expected) {
        preview.view = view;
        const auto cells = preview.cells();
        REQUIRE(cells.size() == 1);
        CHECK(cells.front().index == expected);
    };
    check_layer(vehicle_view::inspect, battery);
    check_layer(vehicle_view::exterior, roof);
    check_layer(vehicle_view::interior, seat);
    check_layer(vehicle_view::structure, frame);
    veh.set_hp(veh.part(battery), 0);
    check_layer(vehicle_view::damage, battery);
    char mod = 0;
    CHECK(vehicle_part_sprite(veh.cpart(battery), mod) == vpart_id("storage_battery"));
    CHECK(mod == 2);

    const int count = veh.part_count();
    preview.view = vehicle_view::inspect;
    preview.candidate = &veh.part_info(seat);
    for (const auto target : {mount, tripoint_mnt_veh(1, 0, 0)}) {
        preview.center = target;
        const auto cells = preview.cells();
        REQUIRE(cells.size() == (target == mount ? 1 : 2));
        const auto ghost = std::find_if(cells.begin(), cells.end(), [&](const auto& cell) {
            return cell.mount == target;
        });
        REQUIRE(ghost != cells.end());
        CHECK(ghost->candidate == preview.candidate);
        CHECK(veh.part_count() == count);
    }
}
