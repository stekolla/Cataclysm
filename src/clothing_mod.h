#pragma once

#include "type_id.h"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

class JsonObject;
class item;
template <typename T> struct enum_traits;

enum clothing_mod_type : int {
    clothing_mod_type_acid,
    clothing_mod_type_fire,
    clothing_mod_type_bash,
    clothing_mod_type_cut,
    clothing_mod_type_bullet,
    clothing_mod_type_encumbrance,
    clothing_mod_type_warmth,
    clothing_mod_type_storage,
    clothing_mod_type_mass,
    clothing_mod_type_environment,
    clothing_mod_type_invalid,
    num_clothing_mod_types
};

template <> struct enum_traits<clothing_mod_type> {
    static constexpr clothing_mod_type last = clothing_mod_type::num_clothing_mod_types;
};

struct mod_value {
    clothing_mod_type type = clothing_mod_type::num_clothing_mod_types;
    float value = 0.0f;
    bool scale_by_coverage = false;
};

struct clothing_mod {
    void load(const JsonObject& jo, const std::string& src);
    float get_mod_val(const clothing_mod_type& type, const item& it) const;
    bool has_mod_type(const clothing_mod_type& type) const;

    clothing_mod_id id;
    bool was_loaded = false;

    std::string category;
    int support = 0;
    int difficulty = 0;
    int minutes = 0;
    int count_per_unit = 1;
    int min_torso = 0;
    bool metal = false;
    bool recover = false;
    bool skintight = true;
    requirement_id supplies;
    std::vector<flag_id> effects;
    bool installed(const item& target) const;
    flag_id flag;
    itype_id item_string;
    std::string implement_prompt;
    std::string destroy_prompt;
    std::vector<mod_value> mod_values;
    skill_id skill;
    skill_id secondary_skill;
    int secondary_level = 0;
    skill_id powered_skill;
    int powered_level = 0;
    bool use_base_material = false;

    static size_t count();
};

namespace clothing_mods {

constexpr std::array<clothing_mod_type, num_clothing_mod_types> all_clothing_mod_types = {
    {clothing_mod_type_acid, clothing_mod_type_fire, clothing_mod_type_bash, clothing_mod_type_cut,
     clothing_mod_type_bullet, clothing_mod_type_encumbrance, clothing_mod_type_warmth,
     clothing_mod_type_storage, clothing_mod_type_mass, clothing_mod_type_environment,
     clothing_mod_type_invalid}};

void load(const JsonObject& jo, const std::string& src);
void reset();
int units_for(const item& target);
int support(const item& target);
int backing(const item& target);
void change(item& target, const clothing_mod* old, const clothing_mod* next, int levels);

const std::vector<clothing_mod>& get_all();
const std::vector<clothing_mod>& get_all_with(clothing_mod_type type);

std::string string_from_clothing_mod_type(clothing_mod_type type);

} // namespace clothing_mods
