#include "city_neighborhood.h"

#include "city_layout_observer.h"
#include "debug.h"
#include "json.h"
#include "omdata.h"
#include "overmap_special.h"
#include "rng.h"
#include "weighted_list.h"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace citygen {
thread_local layout_observer observe_layout;
thread_local placement_observer observe_placement;
namespace {
constexpr std::array
    forms{"compact_housing", "apartments", "street_front", "parking_front", "transit_mixed"};
} // namespace

auto building::needs_reservation() const -> bool {
    return migrated() && !retain_infill
        && (anchor_only || !interior || surface.size() >= 6
            || special->get_subtype() == overmap_special_subtype::mutable_);
}

void building_pool::add(const building& variant, int family_weight) {
    if (family_weight <= 0) { return; }
    const auto [it, inserted] = family_indices.try_emplace(variant.family, families.size());
    if (inserted) {
        families.add({&variant}, family_weight);
    } else {
        (families.begin() + it->second)->obj.push_back(&variant);
    }
}

auto building_pool::pick() const -> const building* {
    return pick(weighted_list_detail::gen_rand_i());
}

auto building_pool::pick(unsigned int family_roll) const -> const building* {
    const auto* variants = families.pick(family_roll);
    return variants ? random_entry(*variants) : nullptr;
}

auto district_role::ordered_profiles(const std::set<std::string>& selected) const
    -> std::vector<std::string> {
    std::vector<std::string> result;
    result.reserve(profiles.size());
    if (profiles.empty() || profiles.front().weight == 0) {
        for (const auto& option : profiles) { result.push_back(option.id); }
        // Keep the original shuffle and RNG consumption for unweighted lists.
        for (int last = static_cast<int>(result.size()) - 1; last > 0; --last) {
            std::swap(result[last], result[rng(0, last)]);
        }
        std::erase_if(result, [&](const auto& id) { return selected.contains(id); });
    } else {
        weighted_int_list<const std::string*> remaining;
        for (const auto& option : profiles) {
            if (!selected.contains(option.id)) { remaining.add(&option.id, option.weight); }
        }
        while (remaining.size() > 1) {
            const auto* id = *remaining.pick();
            result.push_back(*id);
            remaining.erase(std::ranges::find_if(remaining, [&](const auto& option) {
                return option.obj == id;
            }));
        }
        if (!remaining.empty()) { result.push_back(*remaining.begin()->obj); }
    }
    return result;
}

void settings::load(const JsonObject& jo) {
    std::map<std::string, size_t> family_indices;
    building_family total;
    for (const JsonMember member : jo.get_object("families")) {
        if (member.is_comment()) { continue; }
        const auto details = member.get_object();
        const building_family family{details.get_int("weight"), details.get_int("urban_weight")};
        if (family.weight < 0 || family.urban_weight < 0
            || family.weight > std::numeric_limits<int>::max() - total.weight
            || family.urban_weight > std::numeric_limits<int>::max() - total.urban_weight) {
            member.throw_error("Expected nonnegative settlement family weights with int sums");
        }
        if (member.name().empty()
            || !family_indices.emplace(member.name(), families.size()).second) {
            member.throw_error("Expected a unique nonempty settlement building family");
        }
        total.weight += family.weight;
        total.urban_weight += family.urban_weight;
        families.push_back(family);
    }
    const auto entries = jo.get_object("catalog");
    for (const JsonMember member : entries) {
        if (member.is_comment()) { continue; }
        building entry;
        entry.id = member.name();
        entry.special = overmap_special_id(entry.id);
        const auto details = member.get_object();
        const auto family = family_indices.find(details.get_string("family"));
        if (family == family_indices.end()) {
            details.throw_error("Unknown settlement building family", "family");
        }
        entry.family = family->second;
        entry.urban_only = details.get_bool("urban_only", false);
        entry.role = details.get_enum_value("role", oter_land_use::none);
        details.read("form", entry.form);
        details.read("preferences", entry.preferences);
        if (details.has_member("placement")) {
            const auto placement = details.get_string("placement");
            entry.interior = placement == "interior" || placement == "interior_or_fringe";
            entry.fringe = placement == "fringe" || placement == "interior_or_fringe";
            if (!entry.interior && !entry.fringe) {
                details.throw_error("Expected interior, fringe or interior_or_fringe", "placement");
            }
            entry.occurrence_from = overmap_special_id(
                details.get_string("occurrence_from", entry.id));
            entry.anchor_only = details.get_bool("anchor_only", false);
            entry.retain_infill = details.get_bool("retain_infill", false);
            const auto independent = details.get_string("independent", "none");
            if (independent == "regional") {
                entry.independent = independent_placement::regional;
            } else if (independent == "roadside") {
                entry.independent = independent_placement::roadside;
            } else if (independent == "homestead") {
                entry.independent = independent_placement::homestead;
            } else if (independent == "industrial") {
                entry.independent = independent_placement::industrial;
            } else if (independent == "wilderness") {
                entry.independent = independent_placement::wilderness;
            } else if (independent != "none") {
                details.throw_error("Unknown independent placement context", "independent");
            }
            if (entry.occurrence_from.is_null()) {
                details.throw_error("Expected an occurrence source special", "occurrence_from");
            }
            if (entry.retain_infill && (!entry.interior || entry.fringe || entry.anchor_only)) {
                details.throw_error("Expected ordinary interior eligibility", "retain_infill");
            }
        }
        if (!entry.form.empty() && std::ranges::find(forms, entry.form) == forms.end()) {
            details.throw_error("Unknown neighborhood development form", "form");
        }
        catalog.push_back(std::move(entry));
    }
    std::ranges::sort(catalog, {}, &building::id);

    for (const JsonObject obj : jo.get_array("profiles")) {
        profile entry;
        entry.id = obj.get_string("id");
        const auto read_range = [&](const char* field, std::array<int, 2>& range) {
            if (!obj.has_member(field)) { return; }
            const auto bounds = obj.get_array(field);
            if (bounds.size() != 2 || !bounds.read(0, range[0]) || !bounds.read(1, range[1])
                || range[0] < 1 || range[1] < range[0] || range[1] > 16) {
                obj.throw_error("Expected ordered block dimensions in [1,16]", field);
            }
        };
        read_range("block_depth", entry.block_depth);
        read_range("block_length", entry.block_length);
        obj.read("excluded_forms", entry.excluded_forms);
        for (const auto& form : entry.excluded_forms) {
            if (std::ranges::find(forms, form) == forms.end()) {
                obj.throw_error("Unknown neighborhood development form", "excluded_forms");
            }
        }
        obj.read("characteristic", entry.characteristic);
        std::set<oter_land_use> roles;
        for (const JsonObject choice : obj.get_array("mix")) {
            mix_entry mix;
            mix.role = choice.get_enum_value<oter_land_use>("role");
            mix.weight = choice.get_int("weight");
            choice.read("preference", mix.preference);
            mix.preferred_chance = choice.get_int("preferred_chance", 0);
            if (mix.role == oter_land_use::none || !roles.insert(mix.role).second || mix.weight <= 0
                || mix.weight > 100 || mix.preferred_chance < 0 || mix.preferred_chance > 100
                || (mix.preferred_chance > 0) != !mix.preference.empty()) {
                choice.throw_error("Invalid or duplicate neighborhood function choice");
            }
            entry.mix.push_back(std::move(mix));
        }
        if (entry.id.empty() || entry.mix.empty() || !profiles.emplace(entry.id, entry).second) {
            obj.throw_error("Expected a unique nonempty profile with a property mix");
        }
    }

    std::set<std::string> recipe_ids;
    for (const JsonObject obj : jo.get_array("recipes")) {
        recipe entry;
        entry.id = obj.get_string("id");
        entry.minimum_size = obj.get_int("minimum_size", 1);
        int total_share = 0;
        for (const JsonObject role : obj.get_array("districts")) {
            district_role district;
            if (role.has_object("profiles")) {
                int total_weight = 0;
                std::set<std::string> ids;
                for (const JsonMember option : role.get_object("profiles")) {
                    if (option.is_comment()) { continue; }
                    const int weight = option.get_int();
                    if (weight <= 0 || weight > std::numeric_limits<int>::max() - total_weight) {
                        option.throw_error(
                            "Expected positive neighborhood weights with an int sum");
                    }
                    if (!ids.insert(option.name()).second) {
                        option.throw_error("Duplicate weighted neighborhood profile");
                    }
                    total_weight += weight;
                    district.profiles.push_back({option.name(), weight});
                }
            } else {
                for (const std::string id : role.get_array("profiles")) {
                    district.profiles.push_back({id});
                }
            }
            if (district.profiles.empty()
                || !std::ranges::all_of(district.profiles, [&](const auto& option) {
                       return profiles.contains(option.id);
                   })) {
                role.throw_error("Expected known neighborhood profiles", "profiles");
            }
            district.share = role.get_int("share");
            district.minimum_area = role.get_int("minimum_area");
            district.optional = role.get_bool("optional", false);
            district.edge = role.get_bool("edge", false);
            if (district.share < 1 || district.share > 100 || district.minimum_area < 1) {
                role.throw_error("Invalid neighborhood area budget");
            }
            total_share += district.share;
            entry.districts.push_back(std::move(district));
        }
        if (entry.id.empty() || !recipe_ids.insert(entry.id).second || entry.minimum_size < 1
            || total_share != 100
            || std::ranges::all_of(entry.districts, &district_role::optional)) {
            obj.throw_error(
                "Expected a unique settlement recipe with core districts and 100% area");
        }
        recipes.push_back(std::move(entry));
    }
    if (catalog.empty() || recipes.empty()) {
        jo.throw_error("Missing settlement catalog or recipes");
    }
}

auto settings::weight(const building& variant, int settlement_size) const -> int {
    const auto& family = families[variant.family];
    if (settlement_size > 10) { return family.urban_weight; }
    return variant.urban_only ? 0 : family.weight;
}

auto settings::migration(const overmap_special_id& id) const -> const building* {
    const auto it = std::ranges::lower_bound(catalog, id.str(), {}, &building::id);
    return it != catalog.end() && it->id == id.str() && it->migrated() ? &*it : nullptr;
}

void settings::finalize() {
    for (building& entry : catalog) {
        const auto& family = families[entry.family];
        if (!entry.migrated() && (entry.urban_only || family.weight == 0)
            && family.urban_weight == 0) {
            continue;
        }
        if (!entry.special.is_valid()) {
            const oter_type_str_id terrain(entry.special.str());
            if (entry.migrated() || !terrain.is_valid()) {
                debugmsg("Unknown settlement building '%s'", entry.special.c_str());
                continue;
            }
            entry.special = overmap_specials::create_building_from(terrain);
        }
        const auto& special = *entry.special;
        if ((!entry.migrated() && special.get_subtype() != overmap_special_subtype::fixed)
            || special.has_flag("BLOB") || special.has_flag("SPANS_OVERMAPS")
            || special.has_flag("GLOBALLY_UNIQUE")
            || (!entry.migrated() && special.has_flag("FLUID_GRID"))
            || !special.get_nested_specials().empty()
            || (entry.migrated() && special.use_absolute_spawn_loc())) {
            debugmsg("Settlement building '%s' is not supported for settlement placement",
                     entry.special.c_str());
            continue;
        }
        if (entry.migrated()) {
            const auto* source = migration(entry.occurrence_from);
            if (!source || source->family != entry.family
                || source->occurrence_from != entry.occurrence_from || !source->special.is_valid()
                || source->special->get_constraints().occurrences.max <= 0
                || source->special->has_flag("UNIQUE") != special.has_flag("UNIQUE")) {
                debugmsg("Settlement building '%s' has incompatible occurrence source '%s'",
                         entry.special.c_str(), entry.occurrence_from.c_str());
                continue;
            }
        }
        std::set<oter_land_use> roles;
        for (const auto& part : special.required_locations()) {
            entry.footprint.push_back(part.p);
            if (part.p.z() != 0) { continue; }
            entry.surface.push_back(part.p);
            const auto& terrain = special.get_terrain_at(part.p);
            if (!terrain.is_valid()) { continue; }
            if (const auto openings = property_access::openings_for(*terrain)) {
                for (const auto& opening : *openings) {
                    if (opening.required || !opening.alternative.empty()) {
                        entry.vehicle_frontage.emplace_back(part.p, opening);
                    }
                }
            }
            const auto use = terrain->get_type_id()->land_use;
            if (use != oter_land_use::none) { roles.insert(use); }
        }
        std::erase_if(entry.vehicle_frontage, [&](const auto& requirement) {
            const auto& [part, opening] = requirement;
            if (!std::ranges::contains(entry.surface, part + om_direction::displace(opening.side))) {
                return false;
            }
            debugmsg("Vehicle frontage on building '%s' faces an internal seam", entry.id);
            return true;
        });
        if (entry.role == oter_land_use::none && roles.size() == 1) { entry.role = *roles.begin(); }
        if (entry.surface.empty() || entry.role == oter_land_use::none) {
            debugmsg("Settlement building '%s' needs a surface footprint and an unambiguous role",
                     entry.special.c_str());
            entry.surface.clear();
        }
    }
    std::erase_if(catalog, [](const building& entry) { return entry.surface.empty(); });
    for (const auto& [id, profile] : profiles) {
        const auto has_choice = [&](oter_land_use role, const std::string& preference) {
            return std::ranges::any_of(catalog, [&](const building& building) {
                return !building.needs_reservation() && building.role == role
                    && !profile.excluded_forms.contains(building.form)
                    && (preference.empty() || building.preferences.contains(preference));
            });
        };
        if (!profile.characteristic.empty() && std::ranges::none_of(profile.mix, [&](auto& choice) {
                return has_choice(choice.role, profile.characteristic);
            })) {
            debugmsg("Neighborhood '%s' has no characteristic building candidates", id);
        }
        for (const auto& choice : profile.mix) {
            if (!has_choice(choice.role, choice.preference)) {
                debugmsg(
                    "Neighborhood '%s' has no compatible candidates for '%s' (preference '%s')", id,
                    io::enum_to_string(choice.role), choice.preference);
            }
        }
    }
    for (const auto& entry : catalog) {
        const auto eligible = std::ranges::any_of(profiles, [&](const auto& pair) {
            const auto& profile = pair.second;
            return !profile.excluded_forms.contains(entry.form)
                && std::ranges::any_of(profile.mix, [&](auto& choice) {
                       return choice.role == entry.role;
                   });
        });
        if (!eligible) {
            debugmsg("Settlement building '%s' cannot be selected by any neighborhood profile",
                     entry.special.c_str());
        }
    }
}

auto grow(const std::vector<allocation_unit>& units, const std::vector<allocation_seed>& seeds)
    -> std::vector<int> {
    constexpr int unreachable = std::numeric_limits<int>::max();
    auto owners = std::vector<int>(units.size(), -1);
    auto remaining = std::vector<int>();
    auto distances = std::vector<std::vector<int>>();
    for (const auto& seed : seeds) {
        owners[seed.unit] = static_cast<int>(remaining.size());
        remaining.push_back(seed.budget - units[seed.unit].area);
        auto& dist = distances.emplace_back(units.size(), unreachable);
        auto queue = std::vector<int>{seed.unit};
        dist[seed.unit] = 0;
        for (size_t i = 0; i < queue.size(); ++i) {
            for (const int next : units[queue[i]].neighbors) {
                if (dist[next] != unreachable) { continue; }
                dist[next] = dist[queue[i]] + 1;
                queue.push_back(next);
            }
        }
    }
    bool changed;
    do {
        changed = false;
        for (size_t district = 0; district < seeds.size(); ++district) {
            const int owner = static_cast<int>(district);
            int best = -1;
            for (size_t i = 0; i < units.size(); ++i) {
                if (owners[i] != -1 || units[i].area > remaining[district]
                    || (best >= 0 && distances[district][best] <= distances[district][i])) {
                    continue;
                }
                if (std::ranges::any_of(units[i].neighbors, [&](int adj) {
                        return owners[adj] == owner;
                    })) {
                    best = static_cast<int>(i);
                }
            }
            if (best >= 0) {
                owners[best] = owner;
                remaining[district] -= units[best].area;
                changed = true;
            }
        }
    } while (changed);
    return owners;
}

void row_span::serialize(JsonOut& out) const { out.write(std::array{y, first_x, last_x}); }

void row_span::deserialize(JsonIn& in) {
    std::array<int, 3> cells{};
    in.read(cells, true);
    y = cells[0];
    first_x = cells[1];
    last_x = cells[2];
}

void neighborhood::serialize(JsonOut& out) const {
    out.start_object();
    out.member("profile", profile);
    out.member("center", center);
    out.member("spans", spans);
    out.end_object();
}

void neighborhood::deserialize(JsonIn& in) {
    const JsonObject obj(in);
    profile = obj.get_string("profile");
    if (!obj.read("center", center) || !obj.read("spans", spans)) {
        obj.throw_error("Expected neighborhood center and spans");
    }
}
} // namespace citygen
