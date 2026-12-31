#include "clothing_mod.h"

#include "bodypart.h"
#include "debug.h"
#include "enum_conversions.h"
#include "flag.h"
#include "generic_factory.h"
#include "item.h"
#include "itype.h"
#include "json.h"
#include "material.h"
#include "string_id.h"
#include "type_id_implement.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace {

generic_factory<clothing_mod> all_clothing_mods("clothing mods");

} // namespace

IMPLEMENT_STRING_AND_INT_IDS(clothing_mod, all_clothing_mods);
static std::map<clothing_mod_type, std::vector<clothing_mod>> clothing_mods_by_type;

namespace io {

template <> auto enum_to_string<clothing_mod_type>(clothing_mod_type data) -> std::string {
    switch (data) {
        // *INDENT-OFF*
        case clothing_mod_type_acid:
            return "acid";
        case clothing_mod_type_fire:
            return "fire";
        case clothing_mod_type_bash:
            return "bash";
        case clothing_mod_type_cut:
            return "cut";
        case clothing_mod_type_bullet:
            return "bullet";
        case clothing_mod_type_encumbrance:
            return "encumbrance";
        case clothing_mod_type_warmth:
            return "warmth";
        case clothing_mod_type_storage:
            return "storage";
        case clothing_mod_type_mass:
            return "mass";
        case clothing_mod_type_environment:
            return "environment";
        case clothing_mod_type_invalid:
            return "invalid";
        // *INDENT-ON*
        case num_clothing_mod_types:
            break;
    }
    debugmsg("Invalid mod type value '%d'.", data);
    return "invalid";
}

} // namespace io

void clothing_mod::load(const JsonObject& jo, const std::string&) {
    mandatory(jo, was_loaded, "category", category);
    mandatory(jo, was_loaded, "minutes", minutes);
    mandatory(jo, was_loaded, "difficulty", difficulty);
    optional(jo, was_loaded, "effects", effects);
    optional(jo, was_loaded, "supplies", supplies, requirement_id::NULL_ID());
    optional(jo, was_loaded, "support", support, 0);
    optional(jo, was_loaded, "count", count_per_unit, 1);
    optional(jo, was_loaded, "min_torso", min_torso, 0);
    optional(jo, was_loaded, "recover", recover, false);
    optional(jo, was_loaded, "metal", metal, false);
    optional(jo, was_loaded, "skintight", skintight, true);
    optional(jo, was_loaded, "flag", flag, flag_id::NULL_ID());
    optional(jo, was_loaded, "item", item_string, itype_id::NULL_ID());
    mandatory(jo, was_loaded, "implement_prompt", implement_prompt);
    optional(jo, was_loaded, "destroy_prompt", destroy_prompt);
    mandatory(jo, was_loaded, "skill", skill);
    optional(jo, was_loaded, "secondary_skill", secondary_skill, skill_id::NULL_ID());
    optional(jo, was_loaded, "secondary_level", secondary_level, 0);
    optional(jo, was_loaded, "powered_skill", powered_skill, skill_id::NULL_ID());
    optional(jo, was_loaded, "powered_level", powered_level, 0);
    if (minutes < 1 || count_per_unit < 1 || support < 0 || support > 2 || difficulty < 0) {
        jo.throw_error("Invalid modification cost or support");
    }
    if (category != "size" && category != "armor" && category != "lining" && category != "treatment"
        && category != "utility") {
        jo.throw_error("Invalid clothing modification category", "category");
    }
    optional(jo, was_loaded, "use_base_material", use_base_material, false);

    for (const JsonObject mv_jo : jo.get_array("mod_value")) {
        mod_value mv;
        std::string temp_str;
        mandatory(mv_jo, was_loaded, "type", temp_str);
        mv.type = io::string_to_enum<clothing_mod_type>(temp_str);
        mandatory(mv_jo, was_loaded, "value", mv.value);
        optional(mv_jo, was_loaded, "scale_by_coverage", mv.scale_by_coverage, false);
        mod_values.push_back(mv);
    }
}

auto clothing_mod::get_mod_val(const clothing_mod_type& type, const item& it) const -> float {
    float result = 0;
    for (const auto& mv : mod_values) {
        if (mv.type == type) {
            float tmp = mv.value;
            if (mv.scale_by_coverage) { tmp *= it.get_avg_coverage() / 100.0f; }
            if (type == clothing_mod_type_mass && category != "utility") {
                tmp = std::round(tmp * clothing_mods::units_for(it) / 3);
            }
            result += tmp;
        }
    }
    return result;
}

auto clothing_mod::has_mod_type(const clothing_mod_type& type) const -> bool {
    for (auto& mv : mod_values) {
        if (mv.type == type) { return true; }
    }
    return false;
}

auto clothing_mod::count() -> size_t { return all_clothing_mods.size(); }

void clothing_mods::load(const JsonObject& jo, const std::string& src) {
    all_clothing_mods.load(jo, src);
}

void clothing_mods::reset() {
    all_clothing_mods.reset();
    clothing_mods_by_type.clear();
}

auto clothing_mods::get_all() -> const std::vector<clothing_mod>& {
    return all_clothing_mods.get_all();
}

auto clothing_mods::get_all_with(clothing_mod_type type) -> const std::vector<clothing_mod>& {
    const auto iter = clothing_mods_by_type.find(type);
    if (iter != clothing_mods_by_type.end()) {
        return iter->second;
    } else {
        // Build cache
        std::vector<clothing_mod> list;
        for (auto& cm : get_all()) {
            if (cm.has_mod_type(type)) { list.push_back(cm); }
        }
        clothing_mods_by_type.emplace(type, std::move(list));
        return clothing_mods_by_type[type];
    }
}

auto clothing_mods::string_from_clothing_mod_type(clothing_mod_type type) -> std::string {
    return io::enum_to_string<clothing_mod_type>(type);
}

bool clothing_mod::installed(const item& target) const {
    return target.get_var("fitted_" + category) == id.str();
}

int clothing_mods::units_for(const item& target) {
    const auto coverage = [&](const char* part) { return target.get_coverage(bodypart_id(part)); };
    int score = 4 * coverage("torso") + 2 * (coverage("leg_l") + coverage("leg_r"));
    for (const auto part : {"arm_l", "arm_r", "hand_l", "hand_r", "foot_l", "foot_r"}) {
        score += coverage(part);
    }
    score +=
        2
        * (target.covers(bodypart_id("head"))
               ? coverage("head")
               : std::max(coverage("mouth"), coverage("eyes")));
    return std::max(1, (score + 199) / 200);
}

int clothing_mods::backing(const item& target) { return target.get_var("backing_levels", 0); }
int clothing_mods::support(const item& target) {
    const int thickness = target.type->armor->thickness;
    int base = thickness >= 2;
    if (std::ranges::any_of(
            target.type->materials, [](const material_id& m) { return m->chip_resist() >= 10; })
        || (thickness >= 3 && target.type->has_flag(flag_STURDY))) {
        ++base;
    }
    return std::min(2, base + backing(target));
}

void clothing_mods::change(
    item& target, const clothing_mod* old, const clothing_mod* next, int levels) {
    // Record ownership separately from the effective flags. Native and unrelated flags survive
    // removal.
    if (old) {
        target.erase_var("fitted_" + old->category);
        if (old->category == "size") { target.unset_flag(old->flag); }
        for (const auto& effect : old->effects) {
            const auto key = "fitted_flag_" + effect.str();
            if (target.has_var(key)) {
                target.unset_flag(effect);
                target.erase_var(key);
            }
        }
    }
    if (next) {
        target.set_var("fitted_" + next->category, next->id.str());
        if (next->category == "size") { target.set_flag(next->flag); }
        for (const auto& effect : next->effects) {
            if (!target.has_flag(effect)) {
                target.set_flag(effect);
                target.set_var("fitted_flag_" + effect.str(), 1);
            }
        }
    }
    if (levels) {
        target.set_var("backing_levels", levels);
    } else {
        target.erase_var("backing_levels");
    }
    target.update_clothing_mod_val();
}
