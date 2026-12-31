#include "mtype.h"

#include "behavior_strategy.h"
#include "creature.h"
#include "item.h"
#include "itype.h"
#include "map/field_type.h"
#include "mod_manager.h"
#include "mondeath.h"
#include "monstergenerator.h"
#include "output.h"
#include "string_id.h"
#include "translations.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

static const itype_id itype_bone("bone");
static const itype_id itype_bone_tainted("bone_tainted");
static const itype_id itype_fish("fish");
static const itype_id itype_human_flesh("human_flesh");
static const itype_id itype_meat("meat");
static const itype_id itype_meat_tainted("meat_tainted");
static const itype_id itype_veggy("veggy");
static const itype_id itype_veggy_tainted("veggy_tainted");

static const species_id ZOMBIE("ZOMBIE");
static const species_id MOLLUSK("MOLLUSK");

mtype::mtype() {
    id = mtype_id::NULL_ID();
    name = pl_translation("human", "humans");
    sym = " ";
    color = c_white;
    size = creature_size::medium;
    volume = 62499_ml;
    weight = 81499_gram;
    mat = {material_id("flesh")};
    phase = SOLID;
    def_chance = 0;
    upgrades = false;
    half_life = -1;
    age_grow = -1;
    upgrade_into = mtype_id::NULL_ID();
    upgrade_group = mongroup_id::NULL_ID();

    reproduces = false;
    baby_count = -1;
    baby_monster = mtype_id::NULL_ID();
    baby_egg = itype_id::NULL_ID();

    burn_into = mtype_id::NULL_ID();
    zombify_into = mtype_id::NULL_ID();
    dies.push_back(&mdeath::normal);
    sp_defense = nullptr;
    harvest = harvest_id("human");
    luminance = 0;
    bash_skill = 0;

    aggro_character = true;

    flags.set(MF_HUMAN).set(MF_BONES).set(MF_LEATHER);
}

std::string mtype::nname(unsigned int quantity) const { return name.translated(quantity); }

bool mtype::has_special_attack(const std::string& attack_name) const {
    return special_attacks.contains(attack_name);
}

bool mtype::has_flag(m_flag flag) const {
    MonsterGenerator::generator().m_flag_usage_stats[flag]++;
    return flags[flag];
}

void mtype::set_flag(m_flag flag, bool state) { flags.set(flag, state); }

bool mtype::made_of(const material_id& material) const {
    return std::ranges::contains(mat, material);
}

bool mtype::made_of_any(const std::set<material_id>& materials) const {
    if (mat.empty()) { return false; }

    return std::ranges::any_of(mat, [&materials](const material_id& e) {
        return materials.count(e);
    });
}

bool mtype::has_anger_trigger(mon_trigger trigger) const { return anger[trigger]; }

bool mtype::has_fear_trigger(mon_trigger trigger) const { return fear[trigger]; }

bool mtype::has_placate_trigger(mon_trigger trigger) const { return placate[trigger]; }

bool mtype::in_category(const std::string& category) const { return categories.contains(category); }

auto mtype::can_be_resurrected() const -> bool {
    return in_species(ZOMBIE) && has_flag(MF_REVIVES) && !has_flag(MF_NO_NECRO);
}

bool mtype::in_species(const species_id& spec) const {
    if (spec == species_id("ALL")) { return true; }
    return species.contains(spec);
}

bool mtype::in_species(const species_type& spec) const { return species_ptrs.contains(&spec); }
std::vector<std::string> mtype::species_descriptions() const {
    std::vector<std::string> ret;
    for (const species_id& s : species) {
        if (!s->description.empty()) { ret.emplace_back(s->description.translated()); }
    }
    return ret;
}

bool mtype::same_species(const mtype& other) const {
    for (auto& s : species_ptrs) {
        if (other.in_species(*s)) { return true; }
    }
    return false;
}

field_type_id mtype::bloodType() const {
    if (has_flag(MF_ACID_BLOOD))
    // A monster that has the death effect "ACID" does not need to have acid blood.
    {
        return fd_acid;
    }
    if (has_flag(MF_BILE_BLOOD)) { return fd_bile; }
    if (has_flag(MF_LARVA) || has_flag(MF_ARTHROPOD_BLOOD)) { return fd_blood_invertebrate; }
    if (made_of(material_id("veggy"))) { return fd_blood_veggy; }
    if (made_of(material_id("iflesh"))) { return fd_blood_insect; }
    if (has_flag(MF_WARM) && made_of(material_id("flesh"))) { return fd_blood; }
    return fd_null;
}

field_type_id mtype::gibType() const {
    if (has_flag(MF_LARVA) || in_species(MOLLUSK)) { return fd_gibs_invertebrate; }
    if (made_of(material_id("veggy"))) { return fd_gibs_veggy; }
    if (made_of(material_id("iflesh"))) { return fd_gibs_insect; }
    if (made_of(material_id("flesh"))) { return fd_gibs_flesh; }
    // There are other materials not listed here like steel, protoplasmic, powder, null, stone, bone
    return fd_null;
}

itype_id mtype::get_meat_itype() const {
    if (has_flag(MF_POISON)) {
        if (made_of(material_id("flesh")) || made_of(material_id("hflesh"))) {
            return itype_meat_tainted;
        } else if (made_of(material_id("iflesh"))) {
            // In the future, insects could drop insect flesh rather than plain ol' meat.
            return itype_meat_tainted;
        } else if (made_of(material_id("veggy"))) {
            return itype_veggy_tainted;
        } else if (made_of(material_id("bone"))) {
            return itype_bone_tainted;
        }
    } else {
        if (made_of(material_id("flesh")) || made_of(material_id("hflesh"))) {
            if (has_flag(MF_HUMAN)) {
                return itype_human_flesh;
            } else if (has_flag(MF_AQUATIC)) {
                return itype_fish;
            } else {
                return itype_meat;
            }
        } else if (made_of(material_id("iflesh"))) {
            // In the future, insects could drop insect flesh rather than plain ol' meat.
            return itype_meat;
        } else if (made_of(material_id("veggy"))) {
            return itype_veggy;
        } else if (made_of(material_id("bone"))) {
            return itype_bone;
        }
    }
    return itype_id::NULL_ID();
}

int mtype::get_meat_chunks_count() const {
    const float ch = to_gram(weight) * (0.40f - 0.02f * std::log10(to_gram(weight)));
    return static_cast<int>(ch / to_gram(get_meat_itype()->weight));
}

std::string mtype::get_description() const { return description.translated(); }

std::string mtype::get_footsteps() const {
    std::vector<translation> all_footsteps;

    for (const species_id& s : species) {
        const auto& f = s.obj().footsteps;
        all_footsteps.insert(all_footsteps.end(), f.begin(), f.end());
    }

    if (all_footsteps.empty()) { return _("indistinct footsteps."); }

    // pick a random footstep
    size_t idx = rng(0, all_footsteps.size() - 1);
    return all_footsteps[idx].translated();
}

void mtype::set_strategy() { goals.set_strategy(behavior::strategy_map["sequential_until_done"]); }

void mtype::add_goal(const std::string& goal_id) {
    goals.add_child(&string_id<behavior::node_t>(goal_id).obj());
}

const behavior::node_t* mtype::get_goals() const { return &goals; }

auto mtype::faction_details() const -> std::string {
    std::string diff_str;
    if (difficulty < 3) {
        diff_str = _("<color_light_gray>Minimal threat.</color>");
    } else if (difficulty < 10) {
        diff_str = _("<color_light_gray>Mildly dangerous.</color>");
    } else if (difficulty < 20) {
        diff_str = _("<color_light_red>Dangerous.</color>");
    } else if (difficulty < 30) {
        diff_str = _("<color_red>Very dangerous.</color>");
    } else if (difficulty < 50) {
        diff_str = _("<color_red>Extremely dangerous.</color>");
    } else {
        diff_str = _("<color_red>Fatally dangerous!</color>");
    }
    std::string details;
    const auto add_field = [&](const std::string& label, const std::string& value) {
        details += string_format("%s: %s\n", colorize(label, c_white), value);
    };
    add_field(_("Difficulty"), diff_str);
    add_field(
        _("Origin"),
        enumerate_as_string(
            src.begin(), src.end(),
            [](const std::pair<mtype_id, mod_id>& source) {
                return string_format("'%s'", source.second->name());
            },
            enumeration_conjunction::arrow));
    static const std::map<creature_size, std::string> size_map =
        {{creature_size::tiny, translate_marker("Tiny")},
         {creature_size::small, translate_marker("Small")},
         {creature_size::medium, translate_marker("Medium")},
         {creature_size::large, translate_marker("Large")},
         {creature_size::huge, translate_marker("Huge")}};
    const auto size_iter = size_map.find(size);
    add_field(_("Size"), size_iter == size_map.end() ? _("Unknown") : _(size_iter->second));
    add_field(_("Species"), enumerate_as_string(species_descriptions(), [](const std::string& sp) {
                  return colorize(sp, c_yellow);
              }));
    std::vector<std::string> senses_str;
    if (has_flag(MF_HEARS)) { senses_str.emplace_back(colorize(_("hearing"), c_yellow)); }
    if (has_flag(MF_SEES)) { senses_str.emplace_back(colorize(_("sight"), c_yellow)); }
    if (has_flag(MF_SMELLS)) { senses_str.emplace_back(colorize(_("smell"), c_yellow)); }
    add_field(_("Senses"), enumerate_as_string(senses_str));
    const auto add_ability = [&](m_flag flag, const translation& text) {
        if (has_flag(flag)) { details += text.translated() + "\n"; }
    };
    add_ability(MF_SWIMS, to_translation("It can swim."));
    add_ability(MF_FLIES, to_translation("It can fly."));
    add_ability(MF_DIGS, to_translation("It can burrow underground."));
    add_ability(MF_CLIMBS, to_translation("It can climb."));
    add_ability(MF_GRABS, to_translation("It can grab."));
    add_ability(MF_VENOM, to_translation("It can inflict poison."));
    add_ability(MF_PARALYZE, to_translation("It can inflict paralysis."));
    return details + "\n" + get_description();
}
