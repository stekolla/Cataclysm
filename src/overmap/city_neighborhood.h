#pragma once

#include "coordinates.h"
#include "property_access.h"
#include "type_id.h"
#include "weighted_list.h"

#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class JsonObject;
class JsonIn;
class JsonOut;
enum class oter_land_use;
struct planned_special_geometry;
namespace om_direction {
enum class type : int;
}

namespace citygen {
enum class independent_placement { none, regional, roadside, homestead, industrial, wilderness };

struct building_family {
    int weight = 0;
    int urban_weight = 0;
};

struct building {
    std::string id;
    overmap_special_id special;
    size_t family = 0;
    bool urban_only = false;
    oter_land_use role{};
    std::string form;
    std::set<std::string> preferences;
    std::vector<tripoint_rel_omt> surface;
    std::vector<tripoint_rel_omt> footprint;
    std::vector<std::pair<tripoint_rel_omt, property_access::opening>> vehicle_frontage;
    overmap_special_id occurrence_from;
    bool interior = true;
    bool fringe = false;
    bool anchor_only = false;
    bool retain_infill = false;
    independent_placement independent = independent_placement::none;

    auto migrated() const -> bool { return !occurrence_from.is_null(); }
    auto needs_reservation() const -> bool;
};

using occurrence_allowances = std::map<overmap_special_id, int>;

class building_pool {
public:
    void add(const building& variant, int family_weight);
    auto pick() const -> const building*;
    auto pick(unsigned int family_roll) const -> const building*;

private:
    std::map<size_t, size_t> family_indices;
    weighted_int_list<std::vector<const building*>> families;
};

struct mix_entry {
    oter_land_use role{};
    int weight = 0;
    std::string preference;
    int preferred_chance = 0;
};

struct profile {
    std::string id;
    std::vector<mix_entry> mix;
    std::set<std::string> excluded_forms;
    std::string characteristic;
    std::array<int, 2> block_depth{2, 4};
    std::array<int, 2> block_length{4, 8};
};

struct district_role {
    struct profile_option {
        std::string id;
        int weight = 0;
    };
    std::vector<profile_option> profiles;
    int share = 0;
    int minimum_area = 0;
    bool optional = false;
    bool edge = false;

    auto ordered_profiles(const std::set<std::string>& selected) const -> std::vector<std::string>;
};

struct recipe {
    std::string id;
    int minimum_size = 1;
    std::vector<district_role> districts;
};

struct settings {
    std::vector<building> catalog;
    std::map<std::string, profile> profiles;
    std::vector<recipe> recipes;

    void load(const JsonObject& jo);
    void finalize();
    auto weight(const building& variant, int settlement_size) const -> int;
    auto migration(const overmap_special_id& id) const -> const building*;

private:
    std::vector<building_family> families;
};

struct row_span {
    int y = 0;
    int first_x = 0;
    int last_x = 0;
    void serialize(JsonOut& out) const;
    void deserialize(JsonIn& in);
};

struct neighborhood {
    std::string profile;
    point_om_omt center;
    std::vector<row_span> spans;
    // Generation diagnostics are not part of the save.
    int target_area = 0;
    std::map<std::string, int> attempts;
    std::map<std::string, int> placements;
    void serialize(JsonOut& out) const;
    void deserialize(JsonIn& in);
};

struct planned_district {
    const profile* kind;
    const district_role* role;
    int budget;
    std::set<point_om_omt> pad;
};

struct reserved_property {
    const building* entry;
    int owner;
    tripoint_om_omt origin;
    om_direction::type rotation;
    std::shared_ptr<const planned_special_geometry> geometry;
    std::vector<tripoint_om_omt> tiles;
    std::vector<point_om_omt> access;
    std::vector<point_om_omt> released;
};

struct settlement_plan {
    std::map<point_om_omt, int> owners;
    std::vector<planned_district> districts;
    std::set<point_om_omt> initial_streets;
    std::vector<reserved_property> properties;
    std::set<point_om_omt> protected_surface;
};

// One nearest frontier claim per district per round. Unclaimed units remain -1.
struct allocation_unit {
    int area = 0;
    std::vector<int> neighbors;
};

struct allocation_seed {
    int unit = 0;
    int budget = 0;
};

auto grow(const std::vector<allocation_unit>& units, const std::vector<allocation_seed>& seeds)
    -> std::vector<int>;
} // namespace citygen
