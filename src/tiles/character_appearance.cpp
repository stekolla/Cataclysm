#include "character_appearance.h"

#if defined(TILES)

#    include "bodypart.h"
#    include "character.h"
#    include "enums.h"
#    include "item.h"
#    include "itype.h"
#    include "type_id.h"
#    include "units_volume.h"

#    include <array>
#    include <string>
#    include <utility>

namespace {

using variant_alias = std::pair<std::string_view, std::string_view>;

constexpr std::array skin_variants{
    variant_alias{"PALE", "pale"},
    variant_alias{"SKIN_DARK", "dark"},
    variant_alias{"SKIN_LIGHTER", "lighter"},
    variant_alias{"SKIN_LIGHT", "light"},
    variant_alias{"SKIN_MEDIUM", "medium"},
    variant_alias{"SKIN_PINK", "pink"},
    variant_alias{"SKIN_TAN", "tan"},
    variant_alias{"SKIN_OLIVE", "olive"},
};

constexpr std::array hair_variants{
    variant_alias{"HAIR_BALD", ""},
    variant_alias{"hair_fro", "afro"},
    variant_alias{"hair_ponytail", "ponytail"},
    variant_alias{"hair_long", "long"},
    variant_alias{"hair_overflowing", "long"},
    variant_alias{"hair_mohawk", "mohawk"},
    variant_alias{"hair_parted", "parted"},
    variant_alias{"hair_swept", "parted"},
    variant_alias{"hair_medium", "parted"},
    variant_alias{"hair_treated", "parted"},
    variant_alias{"hair_crewcut", "short"},
    variant_alias{"hair_short", "short"},
    variant_alias{"hair_cropped", "short"},
};

constexpr std::array hair_colors{
    variant_alias{"hair_black", "black"},
    variant_alias{"hair_brown", "brown"},
    variant_alias{"hair_light_brown", "light_brown"},
    variant_alias{"hair_blond", "blond"},
    variant_alias{"hair_platinum_blond", "platinum"},
    variant_alias{"hair_red", "red"},
    variant_alias{"hair_gray", "gray"},
    variant_alias{"hair_white", "white"},
};

constexpr std::array eye_colors{
    variant_alias{"eye_blue", "blue"},   variant_alias{"eye_brown", "brown"},
    variant_alias{"eye_hazel", "hazel"}, variant_alias{"eye_amber", "amber"},
    variant_alias{"eye_gray", "gray"},   variant_alias{"eye_green", "green"},
    variant_alias{"eye_red", "red"},     variant_alias{"eye_violet", "violet"},
};

constexpr std::array facial_hair_variants{
    variant_alias{"FACIAL_HAIR_NONE", ""},
    variant_alias{"FACIAL_HAIR_CHEVRON", "mustache"},
    variant_alias{"FACIAL_HAIR_HORSESHOE", "mustache"},
    variant_alias{"FACIAL_HAIR_MUSTACHE", "mustache"},
    variant_alias{"FACIAL_HAIR_HANDLEBAR", "mustache"},
    variant_alias{"FACIAL_HAIR_PENCIL", "mustache"},
    variant_alias{"FACIAL_HAIR_TOOTHBRUSH", "mustache"},
    variant_alias{"FACIAL_HAIR_WALRUS", "mustache"},
    variant_alias{"FACIAL_HAIR_GOATEE", "goatee"},
    variant_alias{"FACIAL_HAIR_CIRCLE", "goatee"},
    variant_alias{"FACIAL_HAIR_ROYALE", "goatee"},
    variant_alias{"FACIAL_HAIR_ANCHOR", "goatee"},
    variant_alias{"FACIAL_HAIR_CHIN_STRIP", "goatee"},
    variant_alias{"FACIAL_HAIR_SOUL_PATCH", "goatee"},
    variant_alias{"FACIAL_HAIR_VANDYKE", "goatee"},
};

static const auto hidden_flag = flag_id("HIDDEN");
static const auto rainproof_flag = flag_id("RAINPROOF");
static const auto hood_flag = flag_id("HOOD");
static const auto leather_material = material_id("leather");
static const auto steel_material = material_id("steel");
static const auto torso_part = bodypart_str_id("torso");
static const auto head_part = bodypart_str_id("head");
static const auto eyes_part = bodypart_str_id("eyes");
static const auto mouth_part = bodypart_str_id("mouth");

auto apply_trait(character_appearance& appearance, std::string_view id) -> void {
    const auto apply = [id](const auto& variants, std::string_view& result) {
        for (const auto& [trait, variant] : variants) {
            if (id == trait) {
                result = variant;
                return true;
            }
        }
        return false;
    };
    if (id.starts_with("SKIN_") || id == "PALE") {
        apply(skin_variants, appearance.skin);
    } else if (id == "HAIR_BALD" || id.starts_with("hair_")) {
        if (!apply(hair_colors, appearance.hair_color)) { apply(hair_variants, appearance.hair); }
    } else if (id.starts_with("eye_")) {
        apply(eye_colors, appearance.eyes);
    } else if (id.starts_with("FACIAL_HAIR_")
               && !apply(facial_hair_variants, appearance.facial_hair)) {
        appearance.facial_hair = "full";
    }
}

auto clothing_variant(const item& worn) -> std::string_view {
    const auto& id = worn.typeId().str();
    if (id == "bunker_coat") { return "firefighter"; }
    if (id == "coat_lab") { return "lab"; }
    if (worn.is_power_armor() || (id.starts_with("armor_") && worn.made_of(steel_material))) {
        return "steel";
    }
    if (id.starts_with("ballistic_vest") || id == "survivor_vest" || id == "tacvest"
        || id == "kevlar" || id == "dragonskin" || id == "flotation_vest_sandbag") {
        return "carrier";
    }
    if (id == "vest_highvis" || id == "vest_safety") { return "safety"; }
    if (id == "coat_rain" || (worn.has_flag(rainproof_flag) && worn.has_flag(hood_flag))) {
        return "rain";
    }
    if (id.starts_with("coat_") || id.starts_with("trenchcoat") || id.starts_with("cloak")
        || id.ends_with("coat")) {
        return "coat";
    }
    if (id.starts_with("jacket_")
        || (worn.get_layer() == OUTER_LAYER && worn.made_of(leather_material))) {
        return "leather";
    }
    return "shirt";
}

struct headgear_choice {
    std::string_view variant;
    int priority;
};

auto headgear_variant(const item& worn, const body_part_set& coverage) -> headgear_choice {
    const auto& id = worn.typeId().str();
    const bool head = coverage.test(head_part);
    const bool eyes = coverage.test(eyes_part);
    const bool mouth = coverage.test(mouth_part);
    if ((head && eyes && mouth) || id == "helmet_motor" || id == "tac_fullhelmet") {
        return {"helmet", 60};
    }
    if (id.starts_with("mask_gas") || id == "mask_filter" || id == "mask_bunker"
        || (eyes && mouth)) {
        return {"gas_mask", 50};
    }
    if (id.starts_with("hat_hard")) { return {"hard_hat", 40}; }
    if (head && (id.starts_with("helmet_") || id == "tac_helmet" || id == "firehelmet")) {
        return {"combat", 40};
    }
    if (mouth) { return {"mask", 30}; }
    if (head
        && (id == "hat_knit" || id == "hat_cotton" || id == "hat_fur" || id.starts_with("hood_"))) {
        return {"knit", 20};
    }
    if (head) { return {"cap", 20}; }
    if (eyes && !id.starts_with("contacts")) {
        return {id.find("sunglasses") != std::string::npos ? "sunglasses" : "glasses", 10};
    }
    return {{}, 0};
}

auto weapon_variant(const item& held) -> std::string_view {
    if (held.is_gun()) {
        const skill_id skill = held.gun_skill();
        if (skill.str() == "pistol") { return "handgun"; }
        if (skill.str() == "shotgun") { return "shotgun"; }
        if (skill.str() == "rifle" || skill.str() == "smg") { return "rifle"; }
        return {};
    }

    // Keep props and weapons without a readable shared silhouette on the existing overlay path.
    for (const weapon_category_id& id : held.type->weapon_category) {
        const std::string_view category = id.str();
        if (category.ends_with("_AXES")) { return "axe"; }
        if (category.ends_with("_HAMMERS") || category == "MACES") { return "hammer"; }
        if (category.ends_with("_SWORDS")) { return "sword"; }
        if (category == "SPEARS" || category == "PIKES" || category == "GLAIVES"
            || category == "HOOKED_POLES") {
            return "spear";
        }
        if (category == "CLUBS" || category == "BATONS" || category == "QUARTERSTAVES") {
            return "bat";
        }
        if (category == "KNIVES" || category == "STILETTOS") { return "knife"; }
    }
    return {};
}

} // namespace

auto get_character_appearance(const Character& who) -> character_appearance {
    character_appearance appearance;
    appearance.hair = who.male ? "parted" : "long";
    for (const trait_id& trait : who.get_mutations()) { apply_trait(appearance, trait.str()); }

    int clothing_priority = -1;
    int headgear_priority = 0;
    bool sunglasses = false;
    for (const item* worn : who.worn) {
        if (worn->has_flag(hidden_flag) || worn->get_layer() == AURA_LAYER) { continue; }
        const body_part_set coverage = worn->get_covered_body_parts();
        if (coverage.test(torso_part)) {
            const layer_level layer = worn->get_layer();
            if (layer == BELTED_LAYER && worn->get_storage() >= 8_liter) {
                if (worn->get_storage() >= 30_liter) {
                    appearance.pack = "large";
                } else if (appearance.pack.empty()) {
                    appearance.pack = "day";
                }
            } else if (layer >= REGULAR_LAYER && layer <= OUTER_LAYER
                       && layer >= clothing_priority) {
                appearance.clothing = clothing_variant(*worn);
                clothing_priority = layer;
            }
        }
        const headgear_choice headgear = headgear_variant(*worn, coverage);
        sunglasses |= headgear.variant == "sunglasses";
        if (headgear.priority > 0 && headgear.priority >= headgear_priority) {
            appearance.headgear = headgear.variant;
            headgear_priority = headgear.priority;
        }
    }

    if (appearance.headgear == "mask" && sunglasses) { appearance.headgear = "bandana"; }
    if (appearance.headgear == "helmet") {
        appearance.hair = {};
        appearance.eyes = {};
        appearance.facial_hair = {};
    } else if (appearance.headgear == "gas_mask" || appearance.headgear == "bandana"
               || appearance.headgear == "mask") {
        appearance.facial_hair = {};
    } else if (appearance.hair == "afro"
               && (appearance.headgear == "cap" || appearance.headgear == "hard_hat"
                   || appearance.headgear == "knit" || appearance.headgear == "combat")) {
        appearance.hair = "short";
    }

    if (who.is_armed()) { appearance.weapon = weapon_variant(who.primary_weapon()); }
    return appearance;
}

#endif // TILES
