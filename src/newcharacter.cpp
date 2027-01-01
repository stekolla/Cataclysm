#include "newcharacter.h" // IWYU pragma: associated

#include "addiction.h"
#include "avatar.h" // IWYU pragma: associated
#include "bionics.h"
#include "cached_options.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character/progression_limits.h"
#include "debug.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <iosfwd>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>
#if defined(TILES)
#    include "cata_tiles.h"
#    include "character_preview.h"
#endif
#include "character.h"
#include "character_martial_arts.h"
#include "color.h"
#include "enchantments/enchantment.h"
#include "filesystem.h"
#include "fstream_utils.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "ime.h"
#include "input.h"
#include "ui/text_grid.h"
#if defined(CATA_BROWSER_GAMEPLAY)
#    include "platform/browser_gameplay.h"
#elif !defined(TILES)
#    include "ui/headless_input.h"
#endif
#include "int_id.h"
#include "inventory.h"
#include "item.h"
#include "json.h"
#include "magic/magic.h"
#include "make_static.h"
#include "map/lightmap.h"
#include "mapsharing.h"
#include "martialarts.h"
#include "mission.h"
#include "monster.h"
#include "mutation.h"
#include "name.h"
#include "npc_class.h"
#include "options.h"
#include "output.h"
#include "path_info.h"
#include "perk.h"
#include "pimpl.h"
#include "pldata.h"
#include "popup.h"
#include "profession.h"
#include "ranged.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "rng.h"
#include "scenario.h"
#include "sdltiles.h"
#include "skill.h"
#include "start_location.h"
#include "string_formatter.h"
#include "string_id.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "translations.h"
#include "type_id.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/detail_list.h"
#include "ui/menu_style.h"
#include "ui/sectioned_summary.h"
#include "ui/settings_list.h"
#include "ui/tab_navigation.h"
#include "ui_manager.h"
#include "units_utility.h"
#include "vehicle/veh_type.h"
#include "worldfactory.h"

static const std::string flag_CHALLENGE("CHALLENGE");
static const std::string flag_CITY_START("CITY_START");
static const std::string flag_SECRET("SECRET");

static const std::string type_hair_style("hair_style");

static const flag_id json_flag_no_auto_equip("no_auto_equip");
static const flag_id json_flag_auto_wield("auto_wield");

static const trait_id trait_XS("XS");
static const trait_id trait_XXXL("XXXL");

static const trait_flag_str_id flag_MALE_EXCLUSIVE("MALE_EXCLUSIVE");
static const trait_flag_str_id flag_FEMALE_EXCLUSIVE("FEMALE_EXCLUSIVE");
static const trait_flag_str_id flag_MALE_PREFERRED("MALE_PREFERRED");
static const trait_flag_str_id flag_FEMALE_PREFERRED("FEMALE_PREFERRED");

static auto profession_age_limits_enabled() -> bool {
    if (world_generator && world_generator->active_world) {
        return world_generator->active_world->info->WORLD_OPTIONS["ENFORCE_PROFESSION_AGE_RANGE"]
            .value_as<bool>();
    }
    return false;
}

static auto profession_age_bounds(const profession& prof) -> std::pair<int, int> {
    if (profession_age_limits_enabled()) {
        if (const auto range = prof.starting_age_range()) { return {range->min, range->max}; }
    }
    return {profession::min_age, profession::max_age};
}

static auto random_age_for_profession(const profession& prof) -> int {
    const auto [min_age, max_age] = profession_age_bounds(prof);
    if (min_age == max_age) { return min_age; }
    return rng(min_age, max_age);
}

static auto scenario_is_selectable(const scenario& scen, const bool cities_enabled) -> bool {
    return !scen.scen_is_blacklisted() && (!scen.has_flag(flag_CITY_START) || cities_enabled)
        && !start_locations::available(scen).empty();
}

static auto first_selectable_scenario(const bool cities_enabled) -> const scenario* {
    const auto& scenarios = scenario::get_all();
    const auto iter = std::ranges::find_if(scenarios, [cities_enabled](const scenario& scen) {
        return scenario_is_selectable(scen, cities_enabled);
    });
    return iter != scenarios.end() ? &(*iter) : scenario::generic();
}

void Character::pick_name(bool bUseDefault) {
    if (bUseDefault && !get_option<std::string>("DEF_CHAR_NAME").empty()) {
        name = get_option<std::string>("DEF_CHAR_NAME");
    } else {
        name = Name::generate(male);
    }
}

static matype_id choose_ma_style(const std::vector<matype_id>& styles, const avatar& u) {
    if (styles.size() == 1) { return styles.front(); }

    uilist menu;
    menu.allow_cancel = false;
    menu.text = string_format(
        _("Select a style.\n"
          "\n"
          "STR: <color_white>%d</color>, DEX: <color_white>%d</color>, "
          "PER: <color_white>%d</color>, INT: <color_white>%d</color>\n"),
        u.get_str(), u.get_dex(), u.get_per(), u.get_int());
    ma_style_callback callback(0, styles);
    menu.callback = &callback;
    menu.input_category = "MELEE_STYLE_PICKER";
    menu.additional_actions.emplace_back("SHOW_DESCRIPTION", translation());
    menu.set_action_hints({{"SHOW_DESCRIPTION", to_translation("Style information")}});
    menu.desc_enabled = true;

    for (auto& s : styles) {
        auto& style = s.obj();
        menu.addentry_desc(style.name.translated(), style.description.translated());
    }
    menu.query(true);
    return styles[menu.ret];
}

static void learn_spells(const profession& prof, avatar& you) {
    for (const std::pair<spell_id, int> spell_pair : prof.spells()) {
        you.magic->learn_spell(spell_pair.first, you, true);
        spell& sp = you.magic->get_spell(spell_pair.first);
        sp.gain_levels(spell_pair.second);
    }
}

void Character::clear_cosmetic_traits(std::string mutation_type, trait_id new_trait) {
    for (const mutation_branch& mb : mutation_branch::get_all()) {
        if (mb.points == 0 && mb.types.contains(mutation_type)) {
            if (mb.id == new_trait || !has_trait(mb.id)) { continue; }
            if (has_base_trait(mb.id)) {
                toggle_trait(mb.id);
            } else {
                unset_mutation(mb.id);
            }
        }
    }
}

namespace {

auto set_cosmetic_trait(Character& c, std::string mutation_type, const trait_id& trait) -> void {
    if (trait.is_valid()) {
        c.clear_cosmetic_traits(mutation_type, trait);

        if (!c.has_trait(trait)) { c.toggle_trait(trait); }
    }
}

auto selected_cosmetic_trait(const Character& c, const std::string& mutation_type)
    -> std::optional<trait_id> {
    const auto mutations = get_mutations_in_type(mutation_type);
    const auto has_trait = std::bind_front(&Character::has_trait, &c);
    const auto selected = std::ranges::find_if(mutations, has_trait);
    return selected != mutations.end() ? std::optional<trait_id>(*selected) : std::nullopt;
}
auto default_hair_style_for(const avatar& u) -> trait_id {
    static const auto male_default_hair_style = trait_id("hair_medium");
    static const auto female_default_hair_style = trait_id("hair_long");
    return u.male ? male_default_hair_style : female_default_hair_style;
}

auto set_default_hair_style(avatar& u) -> void {
    set_cosmetic_trait(u, type_hair_style, default_hair_style_for(u));
}
} // namespace

void avatar::randomize_cosmetics() {
    std::ranges::for_each(get_all_mutation_type_ids(), [this](const std::string& type_id) {
        const bool mandatory = mutation_type_is_mandatory(type_id);
        const int chance = mutation_type_random_chance(type_id);
        if (mandatory || (chance > 0 && x_in_y(chance, 100))) { randomize_cosmetic_trait(type_id); }
    });
}

namespace {
enum class creation_page { scenario, profession, backgrounds, traits, identity, overview };

auto creation_tabs() -> tab_navigation {
    return tab_navigation(
        {{0, _("SCENARIO")},
         {1, _("PROFESSION")},
         {2, _("BACKGROUNDS")},
         {3, _("TRAITS")},
         {4, _("IDENTITY")},
         {5, _("OVERVIEW")}});
}
} // namespace

struct newcharacter::background {
    using id_type = string_id<background>;
    id_type id;
    bool was_loaded = false;
    translation name;
    translation description;
    translation category;
    int creation_order = 0;
    profession::StartingSkillList skills;
    std::vector<trait_id> traits;
    std::vector<addiction> addictions;
    std::set<id_type> conflicts;
    std::set<string_id<scenario>> allowed_scenarios;
    std::set<string_id<scenario>> forbidden_scenarios;
    std::set<profession_id> forbidden_professions;

    void load(const JsonObject& jo, const std::string&) {
        mandatory(jo, was_loaded, "name", name);
        mandatory(jo, was_loaded, "description", description);
        mandatory(jo, was_loaded, "category", category);
        optional(jo, was_loaded, "creation_order", creation_order);
        optional(jo, was_loaded, "traits", traits, auto_flags_reader<trait_id>{});
        optional(jo, was_loaded, "conflicts", conflicts, auto_flags_reader<id_type>{});
        optional(jo, was_loaded, "allowed_scenarios", allowed_scenarios,
                 auto_flags_reader<string_id<scenario>>{});
        optional(jo, was_loaded, "forbidden_scenarios", forbidden_scenarios,
                 auto_flags_reader<string_id<scenario>>{});
        optional(jo, was_loaded, "forbidden_professions", forbidden_professions,
                 auto_flags_reader<profession_id>{});
        if (jo.has_array("skills")) {
            skills.clear();
            for (const JsonObject skill : jo.get_array("skills")) {
                skills.emplace_back(skill_id(skill.get_string("name")), skill.get_int("level"));
            }
        }
        if (jo.has_array("addictions")) {
            addictions.clear();
            for (const JsonObject dependency : jo.get_array("addictions")) {
                const auto type = addiction_type(dependency.get_string("type"));
                const auto intensity = dependency.get_int("intensity");
                if (type == add_type::NONE || intensity <= 0) {
                    dependency.throw_error("Invalid starting addiction");
                }
                addictions.emplace_back(type, intensity);
            }
        }
    }
};

namespace {
using newcharacter::background;
using newcharacter::creation_selection;
generic_factory<background> backgrounds("background");

auto starting_bionics(const scenario& scen, const profession& prof) -> std::vector<bionic_id>;
auto edit_character(avatar& u, creation_selection& selection) -> bool;
} // namespace

template <> auto string_id<background>::obj() const -> const background& {
    return backgrounds.obj(*this);
}

template <> bool string_id<background>::is_valid() const { return backgrounds.is_valid(*this); }

void newcharacter::load_background(const JsonObject& jo, const std::string& src) {
    backgrounds.load(jo, src);
}

void newcharacter::reset_backgrounds() { backgrounds.reset(); }

void newcharacter::check_backgrounds() {
    backgrounds.finalize();
    for (const auto& bg : backgrounds.get_all()) {
        const auto check_ids = [&](const auto& ids) {
            for (const auto& id : ids) {
                if (!id.is_valid()) { debugmsg("Invalid ID %s in background %s", id, bg.id); }
            }
        };
        check_ids(bg.traits);
        for (const auto& id : bg.conflicts) {
            if (!backgrounds.is_valid(id) || id == bg.id) {
                debugmsg("Invalid conflict %s in background %s", id, bg.id);
            }
        }
        check_ids(bg.allowed_scenarios);
        check_ids(bg.forbidden_scenarios);
        check_ids(bg.forbidden_professions);
        for (const auto& [skill, level] : bg.skills) {
            if (!skill.is_valid() || level <= 0 || level > MAX_SKILL) {
                debugmsg("Invalid skill %s or level %d in background %s", skill, level, bg.id);
            }
        }
    }
}

auto avatar::create() -> bool {
    set_body();
    str_max = dex_max = int_max = per_max = 8;
    creation_selection selection;
    if (!edit_character(*this, selection)) { return false; }

    recalc_hp();

    remove_primary_weapon();

    for (const auto& [skill, level] : newcharacter::starting_skills(*prof, selection.experiences)) {
        set_skill_level(skill, level);
    }

    // setup staring bank money
    cash = prof->starting_cash().value_or(rng(-200000, 200000));

    if (has_trait(trait_XS)) {
        set_stored_kcal(10000);
        toggle_trait(trait_XS);
    }
    if (has_trait(trait_XXXL)) {
        set_stored_kcal(125000);
        toggle_trait(trait_XXXL);
    }

    // Learn recipes
    for (const auto& e : recipe_dict) {
        const auto& r = e.second;
        if (!r.has_flag(flag_SECRET) && !knows_recipe(&r) && has_recipe_requirements(r)) {
            learn_recipe(&r);
        }
    }
    for (mtype_id elem : prof->pets()) { starting_pets.push_back(elem); }

    if (g->scen->vehicle() != vproto_id::NULL_ID()) {
        starting_vehicle = g->scen->vehicle();
    } else {
        starting_vehicle = prof->vehicle();
    }

    std::vector<detached_ptr<item>> prof_items = prof->items(male, get_mutations());

    for (detached_ptr<item>& it : prof_items) {
        if (it->has_flag(STATIC(flag_id("WET")))) {
            it->activate();
            it->set_counter(450); // Give it some time to dry off
        }
        if (it->is_book()) { items_identified.insert(it->typeId()); }
        // TODO: debugmsg if food that isn't a seed is inedible
        if (it->has_flag(json_flag_no_auto_equip)) {
            it->unset_flag(json_flag_no_auto_equip);
            inv.add_item(std::move(it), false);
        } else if (it->has_flag(json_flag_auto_wield)) {
            it->unset_flag(json_flag_auto_wield);
            if (!is_armed()) {
                wield(std::move(it));
            } else {
                inv.add_item(std::move(it), false);
            }
        } else if (it->is_armor()) {
            // TODO: debugmsg if wearing fails
            wear_item(std::move(it), false);
        } else {
            inv.add_item(std::move(it), false);
        }
    }

    addictions = starting_addictions(*prof, selection);

    for (const bionic_id& bio : starting_bionics(*g->scen, *prof)) {
        if (!has_bionic(bio)) { add_bionic(bio); }
    }
    // Adjust current energy level to maximum
    set_power_level(get_max_power_level());

    for (const trait_id& t : get_base_traits()) {
        std::vector<matype_id> styles;
        for (const matype_id& s : t->initial_ma_styles) {
            if (!martial_arts_data->has_martialart(s)) { styles.push_back(s); }
        }
        if (!styles.empty()) {
            const matype_id ma_type = choose_ma_style(styles, *this);
            martial_arts_data->add_martialart(ma_type);
            martial_arts_data->set_style(ma_type);
        }
    }

    // Activate some mutations right from the start.
    for (const trait_id& mut : get_mutations()) {
        const auto& branch = mut.obj();
        if (branch.starts_active) { my_mutations[mut].powered = true; }
    }

    learn_spells(*prof, *this);
    for (const auto& id : g->scen->forced_spells()) {
        if (!magic->knows_spell(id)) { magic->learn_spell(id, *this, true); }
    }

    // Ensure that persistent morale effects (e.g. Optimist) are present at the start.
    apply_persistent_morale();

    return true;
}

static void draw_character_tabs(const text_grid& w, creation_page page) {
    auto tabs = creation_tabs();
    tabs.select(static_cast<int>(page));
    const auto layout = menu_style::calculate_menu_layout(
        {.width = w.width(), .height = w.height(), .top = 0, .primary_tabs = true});
    if (!layout) {
        menu_style::draw_unavailable(w);
        return;
    }
    menu_style::draw_menu(w, *layout, {});
    menu_style::draw_menu_tabs(w, *layout, tabs);
}

struct starting_equipment_preview {
    std::string wielded;
    std::string worn;
    std::string inventory;
    std::vector<std::pair<int, std::string>> notable;
    int clothing = 0;
    int supplies = 0;
};

static auto preview_starting_equipment(const profession& prof, const avatar& u)
    -> starting_equipment_preview {
    auto preview = starting_equipment_preview{};
    for (const auto& it : prof.items(u.male, u.get_mutations())) {
        const bool auto_wield =
            !it->has_flag(json_flag_no_auto_equip) && it->has_flag(json_flag_auto_wield);
        auto& bucket =
            it->has_flag(json_flag_no_auto_equip) || (auto_wield && !preview.wielded.empty())
                ? preview.inventory
            : auto_wield ? preview.wielded
            : it->is_armor()
                ? preview.worn
                : preview.inventory;
        const auto name = it->display_name();
        bucket += name + "\n";
        if (auto_wield || it->is_gun() || it->is_melee()) {
            preview.notable.emplace_back(0, it->type_name());
        } else if (it->is_armor()
                   && (it->is_power_armor() || it->damage_resist(DT_BULLET) >= 5
                       || it->damage_resist(DT_CUT) >= 5)) {
            preview.notable.emplace_back(1, it->type_name());
        } else if (it->is_medication() || it->is_tool()) {
            preview.notable.emplace_back(2, it->type_name());
        } else if (it->is_armor()) {
            ++preview.clothing;
        } else {
            ++preview.supplies;
        }
    }
    std::ranges::stable_sort(preview.notable, {}, &std::pair<int, std::string>::first);
    return preview;
}

static auto scenario_conditions(const scenario& scen) -> std::string {
    std::string text;
    static const auto seasons = std::array{
        std::pair{"SPR_START", to_translation("Spring start")},
        std::pair{"SUM_START", to_translation("Summer start")},
        std::pair{"AUT_START", to_translation("Autumn start")},
        std::pair{"WIN_START", to_translation("Winter start")},
        std::pair{"SUM_ADV_START", to_translation("Next summer start")},
    };
    for (const auto& [flag, label] : seasons) {
        if (scen.has_flag(flag)) {
            text += label.translated() + "\n";
            break;
        }
    }
    static const auto conditions = std::array{
        std::pair{"INFECTED", to_translation("Infected player")},
        std::pair{"BAD_DAY", to_translation("Drunk and sick player")},
        std::pair{"FIRE_START", to_translation("Fire nearby")},
        std::pair{"SUR_START", to_translation("Zombies nearby")},
        std::pair{"HELI_CRASH", to_translation("Various limb wounds")},
        std::pair{"BORDERED", to_translation("Starting location is bordered by an immense wall")},
    };
    for (const auto& [flag, label] : conditions) {
        if (scen.has_flag(flag)) { text += label.translated() + "\n"; }
    }
    return text;
}

static auto scenario_details(const scenario& scen, const avatar& u, const std::string& location)
    -> std::string {
    auto text =
        scen.description(u.male) + "\n\n"
        + string_format(_("Starting difficulty: %s\n"), scen.creation_difficulty());
    std::vector<std::string> locations;
    for (const auto& id : start_locations::available(scen)) {
        const auto name = id->name();
        if (!std::ranges::contains(locations, name)) { locations.push_back(name); }
    }
    const bool selected_in_list =
        locations.size() > 1 && std::ranges::contains(locations, location);
    if (!location.empty() && !selected_in_list) {
        text += string_format(_("Selected location: %s\n"), location);
    }
    if (!locations.empty() && !(locations.size() == 1 && locations.front() == location)) {
        text += "\n" + std::string(_("Starting locations")) + "\n";
        for (const auto& name : locations) {
            text +=
                "  "
                + (selected_in_list && name == location
                       ? string_format(_("%s (selected)"), name)
                       : name)
                + "\n";
        }
    }
    text += "\n";
    if (const auto vehicle = scen.vehicle()) {
        text += string_format(_("Starting vehicle: %s\n"), _(vehicle->name));
    }
    for (const auto& id : scen.missions()) {
        text += string_format(_("Starting mission: %s\n"), id->tname());
    }
    text += "\n" + scenario_conditions(scen);
    const auto add_list = [&](const std::string& label, const auto& ids, const auto& name) {
        if (!ids.empty()) {
            text += "\n" + label + ": " + enumerate_as_string(ids.begin(), ids.end(), name);
        }
    };
    const auto trait_name = [](const trait_id& id) { return id->name(); };
    const auto bionic_name = [](const bionic_id& id) { return id->name.translated(); };
    const auto spell_name = [](const spell_id& id) { return id->name.translated(); };
    add_list(_("Required traits"), scen.get_locked_traits(), trait_name);
    if (!scen.allowed_traits().empty()) {
        text += "\n" + std::string(_("Additional choices are available on the Traits tab."));
    }
    add_list(_("Forbidden traits"), scen.forbidden_traits(), trait_name);
    add_list(_("Required bionics"), scen.get_locked_bionics(), bionic_name);
    add_list(_("Starting spells"), scen.forced_spells(), spell_name);
    add_list(_("Perks"), scen.get_perks(), [](const perk_id& id) { return id->get_name(); });
    return text;
}

namespace {
constexpr std::array
    appearance_types{"skin_tone", "eye_color", "hair_color", "hair_style", "facial_hair"};

auto cosmetic(const trait_id& trait) -> bool {
    return trait->points == 0 && std::ranges::any_of(appearance_types, [&](const char* type) {
               return trait->types.contains(type);
           });
}

auto gender_compatible(const trait_id& trait, bool male) -> bool {
    return !trait->flags.contains(male ? flag_FEMALE_EXCLUSIVE : flag_MALE_EXCLUSIVE);
}

} // namespace

auto newcharacter::starting_skills(
    const profession& prof, std::span<const background_id> selections) -> std::map<skill_id, int> {
    std::map<skill_id, int> result;
    const auto merge = [&](const auto& skills) {
        for (const auto& [id, level] : skills) { result[id] = std::max(result[id], level); }
    };
    merge(prof.skills());
    for (const auto& id : selections) { merge(id->skills); }
    return result;
}

auto newcharacter::starting_addictions(const profession& prof, const creation_selection& selection)
    -> std::vector<addiction> {
    auto result = prof.addictions();
    for (const auto& id : selection.experiences) {
        for (const auto& dependence : id->addictions) {
            const auto existing = std::ranges::find(result, dependence.type, &addiction::type);
            if (existing == result.end()) {
                result.push_back(dependence);
            } else if (existing->intensity < dependence.intensity) {
                *existing = dependence;
            }
        }
    }
    return result;
}

namespace {
auto starting_bionics(const scenario& scen, const profession& prof) -> std::vector<bionic_id> {
    auto result = prof.CBMs();
    for (const auto& id : scen.get_locked_bionics()) {
        if (!std::ranges::contains(result, id)) { result.push_back(id); }
    }
    return result;
}
} // namespace

auto newcharacter::starting_traits(
    const scenario& scen, const profession& prof, const creation_selection& selection)
    -> std::set<trait_id> {
    auto result = scen.get_locked_traits();
    for (const auto& id : prof.get_locked_traits()) { result.insert(id); }
    for (const auto& bg : selection.experiences) {
        result.insert(bg->traits.begin(), bg->traits.end());
    }
    result.insert(selection.traits.begin(), selection.traits.end());
    return result;
}

namespace {
auto conflicts(const trait_id& a, const trait_id& b) -> bool {
    return a != b
        && (are_conflicting_traits(a, b) || are_conflicting_traits(b, a)
            || (!a->creation_group.empty() && a->creation_group == b->creation_group));
}

auto trait_compatible(
    const trait_id& trait, const scenario& scen, const profession& prof, bool male,
    const std::set<trait_id>& selected) -> bool {
    return !mutation_branch::trait_is_blacklisted(trait) && gender_compatible(trait, male)
        && !scen.is_forbidden_trait(trait) && !prof.is_forbidden_trait(trait)
        && bionics_cancelling_trait(starting_bionics(scen, prof), trait).empty()
        && std::ranges::none_of(selected, [&](const auto& other) {
               return conflicts(trait, other);
           });
}

auto trait_available(const trait_id& trait, const scenario& scen, const profession& prof) -> bool {
    return !cosmetic(trait)
        && ((trait->startingtrait && !trait->creation_category.empty())
            || scen.allowed_traits().contains(trait) || prof.is_allowed_trait(trait));
}

} // namespace

auto newcharacter::background_compatible(
    const background_id& id, const scenario& scen, const profession& prof, bool male,
    const creation_selection& selection) -> bool {
    const auto& bg = *id;
    if ((!bg.allowed_scenarios.empty() && !bg.allowed_scenarios.contains(scen.ident()))
        || bg.forbidden_scenarios.contains(scen.ident())
        || bg.forbidden_professions.contains(prof.ident())) {
        return false;
    }
    for (const auto& other : selection.experiences) {
        if (bg.conflicts.contains(other) || other->conflicts.contains(bg.id)) { return false; }
    }
    auto traits = starting_traits(scen, prof, selection);
    for (const auto& trait : bg.traits) {
        if (!trait_compatible(trait, scen, prof, male, traits)) { return false; }
        traits.insert(trait);
    }
    return true;
}

namespace {

struct draft_status {
    bool explicit_profession = false;
    bool customized = false;
};

auto confirm_choice(const std::string& message) -> bool {
    return query_popup()
               .context("YESNO")
               .message("%s", message)
               .allow_cancel(true)
               .option("YES")
               .option("NO")
               .cursor(1)
               .query()
               .action
        == "YES";
}

auto profession_compatible(const scenario& scen, const profession& prof, bool male) -> bool {
    if (!std::ranges::contains(scen.permitted_professions(), prof.ident())) { return false; }
    const auto required = newcharacter::starting_traits(scen, prof, {});
    return std::ranges::all_of(required, [&](const auto& trait) {
        return trait_compatible(trait, scen, prof, male, required);
    });
}

auto default_profession(const scenario& scen, bool male) -> profession_id {
    auto allowed = scen.permitted_professions();
    std::erase_if(allowed, [&](const auto& id) { return !profession_compatible(scen, *id, male); });
    if (std::ranges::contains(allowed, profession::generic())) { return profession::generic(); }
    if (allowed.empty()) { return profession_id::NULL_ID(); }
    return allowed.front();
}

void apply_selection(avatar& u, const creation_selection& selection) {
    const auto traits = starting_traits(*g->scen, *u.prof, selection);
    for (const auto& old : u.get_base_traits()) {
        if (traits.contains(old)) { continue; }
        if (!cosmetic(old) || !trait_compatible(old, *g->scen, *u.prof, u.male, traits)) {
            u.toggle_trait(old);
        }
    }
    for (const auto& trait : traits) {
        if (!u.has_base_trait(trait)) { u.toggle_trait(trait); }
    }
    newcharacter::add_default_mutation_type_traits(u);
    if (!selected_cosmetic_trait(u, type_hair_style)) { set_default_hair_style(u); }

    const auto scenario_perks = g->scen->get_perks();
    auto perks = u.prof->get_perks();
    perks.insert(perks.end(), scenario_perks.begin(), scenario_perks.end());
    bool perks_changed = false;
    for (const auto& perk : u.get_perks()) {
        if (!std::ranges::contains(perks, perk)) {
            u.remove_perk(perk);
            perks_changed = true;
        }
    }
    for (const auto& perk : perks) {
        if (!u.has_perk(perk)) {
            u.add_perk(perk);
            perks_changed = true;
        }
    }
    if (perks_changed) { u.recalculate_enchantment_cache(); }
}

auto reconcile(
    avatar& u, creation_selection& current, const scenario& scen, profession_id prof, bool male,
    draft_status& draft, bool confirm_losses = true) -> bool {
    const auto locations = start_locations::available(scen);
    if (locations.empty()) { return false; }
    const bool scenario_changed = &scen != g->scen;
    if (!profession_compatible(scen, *prof, male)) { prof = default_profession(scen, male); }
    if (!prof) {
        popup(_("No compatible profession is available."));
        return false;
    }

    creation_selection next;
    std::vector<std::string> losses;
    if (prof != u.prof && scenario_changed && draft.explicit_profession) {
        losses.push_back(
            string_format(_("Profession: %s"), u.prof->gender_appropriate_name(u.male)));
    }
    for (const auto& id : current.experiences) {
        if (background_compatible(id, scen, *prof, male, next)) {
            next.experiences.push_back(id);
        } else {
            losses.push_back(string_format(_("Background: %s"), id->name.translated()));
        }
    }
    for (const auto& id : current.traits) {
        if (trait_available(id, scen, *prof)
            && trait_compatible(id, scen, *prof, male, starting_traits(scen, *prof, next))) {
            next.traits.insert(id);
        } else {
            losses.push_back(string_format(_("Trait: %s"), id->name()));
        }
    }
    if (confirm_losses && !losses.empty()) {
        std::string list;
        for (const auto& loss : losses) { list += "  " + loss + "\n"; }
        const auto message =
            scenario_changed
                ? string_format(_("Changing to %s will remove:\n\n%s\nChange scenario?"),
                                scen.gender_appropriate_name(male), list)
            : prof != u.prof
                ? string_format(_("Changing to %s will remove:\n\n%s\nChange profession?"),
                                prof->gender_appropriate_name(male), list)
                : string_format(_("Changing gender will remove:\n\n%s\nChange gender?"), list);
        if (!confirm_choice(message)) { return false; }
    }
    if (scenario_changed && prof != u.prof) { draft.explicit_profession = false; }
    g->scen = &scen;
    u.prof = prof;
    u.male = male;
    if (locations.size() == 1 || !std::ranges::contains(locations, u.start_location)
        || u.random_start_location) {
        u.start_location = locations.front();
        u.random_start_location = locations.size() > 1;
    }
    const auto [minimum, maximum] = profession_age_bounds(*prof);
    u.set_base_age(std::clamp(u.base_age(), minimum, maximum));
    current = std::move(next);
    apply_selection(u, current);
    return true;
}

auto trait_source(const avatar& u, const creation_selection& selection, const trait_id& trait)
    -> std::string {
    std::vector<std::string> sources;
    if (g->scen->is_locked_trait(trait)) { sources.push_back(_("Required by scenario")); }
    if (u.prof->is_locked_trait(trait)) { sources.push_back(_("Required by profession")); }
    for (const auto& id : selection.experiences) {
        if (std::ranges::contains(id->traits, trait)) {
            sources.push_back(string_format(_("Granted by background: %s"), id->name.translated()));
        }
    }
    return sources.empty() ? std::string{} : enumerate_as_string(sources);
}

auto skill_details(const auto& skills, const std::map<skill_id, int>& other = {}) -> std::string {
    std::vector<std::pair<skill_id, int>> ordered(skills.begin(), skills.end());
    std::ranges::sort(ordered, [](const auto& a, const auto& b) {
        return a.second != b.second
                 ? a.second > b.second
                 : localized_compare(a.first->name(), b.first->name());
    });
    std::string result;
    for (const auto& [id, level] : ordered) {
        if (level <= 0) { continue; }
        result += string_format(_("%s: %d"), id->name(), level);
        if (const auto it = other.find(id); it != other.end() && it->second >= level) {
            result += string_format(_(" — already provided at level %d"), it->second);
        }
        result += "\n";
    }
    return result;
}

auto location_name(const avatar& u) -> std::string {
    return u.random_start_location ? _("Random Location") : u.start_location->name();
}

auto choose_location(avatar& u) -> bool {
    uilist menu;
    menu.text = _("Starting location");
    menu.entries.emplace_back(0, true, -1, _("Random Location"));
    const auto locations = start_locations::available(*g->scen);
    for (const auto& id : locations) {
        const int index = static_cast<int>(menu.entries.size());
        menu.entries.emplace_back(index, true, -1, id->name());
        if (!u.random_start_location && u.start_location == id) { menu.selected = index; }
    }
    menu.query();
    if (menu.ret < 0) { return false; }
    const bool changed =
        menu.ret == 0
            ? !u.random_start_location
            : u.random_start_location || u.start_location != locations[menu.ret - 1];
    u.random_start_location = menu.ret == 0;
    if (!u.random_start_location) { u.start_location = locations[menu.ret - 1]; }
    return changed;
}

auto details_host(creation_page page, const draft_status& draft) -> detail_list::page_host {
    return {
        menu_style::primary_tab_rows, [page](const text_grid& w) { draw_character_tabs(w, page); },
        [&draft] {
            return !draft.customized
                || confirm_choice(_("Discard this character and return to the main menu?"));
        }};
}

void add_navigation(detail_list& menu, creation_page page) {
    menu.add_action(
        {"NEXT_TAB", to_translation("Next tab"), [](auto) { return true; },
         [page](auto) { return page != creation_page::overview; }});
    menu.add_action(
        {"PREV_TAB", to_translation("Previous tab"), [](auto) { return true; },
         [page](auto) { return page != creation_page::scenario; }});
}

void add_rerolls(detail_list& menu, const draft_status& draft) {
    const auto confirm = [&draft](auto) {
        return !draft.customized || confirm_choice(_("Replace your current character choices?"));
    };
    menu.add_action(
        {"REROLL_CHARACTER", to_translation("Random character, same scenario"), confirm});
    menu.add_action(
        {"REROLL_CHARACTER_WITH_SCENARIO", to_translation("Random character and scenario"),
         confirm});
}

struct categorized_entries {
    std::vector<detail_list::section> sections;

    void add(std::string category, detail_list::entry entry) {
        auto section = std::ranges::find(sections, category, &detail_list::section::label);
        if (section == sections.end()) {
            sections.push_back({std::move(category), {}});
            section = std::prev(sections.end());
        }
        section->entries.push_back(std::move(entry));
    }
};

template <std::size_t N>
auto category_order(const translation& category, const std::array<translation, N>& order) -> int {
    return std::ranges::find(order, category) - order.begin();
}

bool edit_search(std::string& filter) {
    string_input_popup input;
    input.title(_("Search:")).width(60);
    input.edit(filter);
    return !input.canceled();
}

void add_search(
    detail_list& menu, const categorized_entries& categories,
    std::function<std::string()> summary = {}) {
    menu.add_action(
        {"FILTER", to_translation("Search"),
         [&, summary = std::move(summary), filter = std::string{}](auto) mutable {
             if (!edit_search(filter)) { return false; }
             auto sections = categories.sections;
             for (auto& section : sections) {
                 std::erase_if(section.entries, [&](const auto& entry) {
                     return !lcmatch(entry.detail_title, filter);
                 });
             }
             menu.set_sections(
                 0, std::move(sections), !filter.empty() && !categories.sections.empty());
             std::string text = summary ? summary() : std::string{};
             if (!filter.empty()) {
                 if (!text.empty()) { text += "   "; }
                 text += string_format(_("Filter: %s"), filter);
             }
             menu.set_summary(std::move(text));
             return false;
         }});
}

auto equipment_summary(const starting_equipment_preview& preview) -> std::string {
    if (preview.wielded.empty() && preview.worn.empty() && preview.inventory.empty()) { return {}; }
    std::string text;
    const std::size_t limit = std::min<std::size_t>(6, preview.notable.size());
    for (std::size_t i = 0; i < limit; ++i) { text += preview.notable[i].second + "\n"; }
    if (preview.clothing > 0) {
        text +=
            string_format(
                vgettext("%d piece of clothing", "%d pieces of clothing", preview.clothing),
                preview.clothing)
            + "\n";
    }
    const int remaining = preview.supplies + static_cast<int>(preview.notable.size() - limit);
    if (remaining > 0) {
        text +=
            string_format(vgettext("%d other item", "%d other items", remaining), remaining) + "\n";
    }
    return text + _("Exact loadout may vary.");
}

auto other_benefits(const profession& prof, const scenario* scen = nullptr) -> std::string {
    std::string text;
    const auto line = [&](const std::string& label, const std::string& value) {
        text += string_format(_("%s: %s\n"), label, value);
    };
    for (const auto& id : scen ? starting_bionics(*scen, prof) : prof.CBMs()) {
        line(_("Bionic"), id->name.translated());
    }
    for (const auto& id : prof.pets()) { line(_("Pet"), monster(id).get_name()); }
    for (const auto& id : prof.npcs()) { line(_("Companion"), id->get_name()); }
    const auto vehicle = scen && scen->vehicle() ? scen->vehicle() : prof.vehicle();
    if (vehicle) { line(_("Vehicle"), _(vehicle->name)); }
    auto perks = prof.get_perks();
    if (scen) {
        for (const auto& id : scen->get_perks()) {
            if (!std::ranges::contains(perks, id)) { perks.push_back(id); }
        }
    }
    for (const auto& id : perks) { line(_("Perk"), id->get_name()); }
    auto spells = prof.spells();
    if (scen) {
        for (const auto& id : scen->forced_spells()) { spells.try_emplace(id, 0); }
    }
    for (const auto& [id, level] : spells) {
        line(_("Spell"), string_format(_("%s (level %d)"), id->name, level));
    }
    if (const auto cash = prof.starting_cash()) { line(_("Cash"), format_money(*cash)); }
    return text;
}

auto browse_scenarios(avatar& u, creation_selection& selection, draft_status& draft, bool cities)
    -> std::string {
    static const std::array order{
        to_translation("Standard"),
        to_translation("Survival Challenges"),
        to_translation("Escape"),
        to_translation("Late Starts"),
        to_translation("Military & Vehicles"),
        to_translation("Unusual"),
        to_translation("Themed"),
    };
    std::vector<const scenario*> scenarios;
    for (const auto& scen : scenario::get_all()) {
        if (scenario_is_selectable(scen, cities)) { scenarios.push_back(&scen); }
    }
    std::ranges::sort(scenarios, [&](const auto* a, const auto* b) {
        const auto ar = category_order(a->creation_category_label(), order);
        const auto br = category_order(b->creation_category_label(), order);
        if (ar != br) { return ar < br; }
        if (a->creation_order() != b->creation_order()) {
            return a->creation_order() < b->creation_order();
        }
        return localized_compare(
            a->gender_appropriate_name(u.male), b->gender_appropriate_name(u.male));
    });
    categorized_entries entries;
    int selected = 0;
    for (int i = 0; i < static_cast<int>(scenarios.size()); ++i) {
        const auto& scen = *scenarios[i];
        const auto name = scen.gender_appropriate_name(u.male);
        const bool current = &scen == g->scen;
        if (current) { selected = i; }
        entries.add(
            scen.creation_category(),
            {.id = i, .label = name, .detail_title = name, .details = {}, .committed = current});
    }
    const auto describe = [&](int id) {
        const auto* scen = scenarios[id];
        return scenario_details(*scen, u, scen == g->scen ? location_name(u) : std::string{});
    };
    detail_list menu(
        {}, "NEW_CHAR_SCENARIOS",
        {{{0, {}}, _("No scenarios available."), {}, describe, entries.sections}},
        {.list_percent = 35, .indicators = detail_list::selection_mode::single});
    menu.select_entry(selected);
    add_navigation(menu, creation_page::scenario);
    add_rerolls(menu, draft);
    add_search(menu, entries);
    menu.add_action(
        {"CONFIRM", to_translation("Choose scenario"),
         [&](auto id) {
             if (!reconcile(u, selection, *scenarios[*id], u.prof, u.male, draft)) { return false; }
             draft.customized = true;
             return true;
         },
         [&](auto id) { return id && *id != selected; }});
    menu.add_action(
        {"CHOOSE_LOCATION", to_translation("Starting location"),
         [&](auto) {
             if (choose_location(u)) {
                 draft.customized = true;
                 menu.refresh_detail();
             }
             return false;
         },
         [&](auto) { return start_locations::available(*g->scen).size() > 1; }});
    return menu.run_in_page(details_host(creation_page::scenario, draft)).action;
}

auto browse_professions(avatar& u, creation_selection& selection, draft_status& draft)
    -> std::string {
    static const std::array order{
        to_translation("Ordinary People"),
        to_translation("Trades & Industry"),
        to_translation("Outdoors & Agriculture"),
        to_translation("Business & Society"),
        to_translation("Science & Technology"),
        to_translation("Medicine"),
        to_translation("Emergency Services"),
        to_translation("Transportation"),
        to_translation("Military"),
        to_translation("Criminal"),
        to_translation("Entertainment & Sports"),
        to_translation("Unusual"),
    };
    const auto rank = [&](const profession& prof) {
        return std::min<
            int>(category_order(prof.creation_category_label(), order), order.size() - 1);
    };
    const auto recommended = default_profession(*g->scen, u.male);
    auto professions = g->scen->permitted_professions();
    std::erase_if(professions, [&](const auto& id) {
        return !profession_compatible(*g->scen, *id, u.male);
    });
    std::ranges::sort(professions, [&](const auto& a, const auto& b) {
        const auto priority = [&](const auto& id) {
            return std::tuple{id != recommended, rank(*id), id->creation_order()};
        };
        if (priority(a) != priority(b)) { return priority(a) < priority(b); }
        return localized_compare(
            a->gender_appropriate_name(u.male), b->gender_appropriate_name(u.male));
    });
    categorized_entries entries;
    int selected = 0;
    for (int i = 0; i < static_cast<int>(professions.size()); ++i) {
        const auto& prof = *professions[i];
        const auto name = prof.gender_appropriate_name(u.male);
        const bool current = prof.ident() == u.prof;
        if (current) { selected = i; }
        entries.add(
            prof.ident() == recommended && recommended != profession::generic()
                ? _("Recommended for this scenario")
                : order[rank(prof)].translated(),
            {.id = i, .label = name, .detail_title = name, .details = {}, .committed = current});
    }
    const auto describe = [&](int i) {
        const auto& prof = *professions[i];
        auto text =
            prof.description(u.male) + "\n\n"
            + string_format(_("Starting advantage: %s\n"), prof.creation_advantage());
        const auto append = [&](const std::string& label, const std::string& value) {
            if (!value.empty()) { text += "\n" + label + "\n" + value; }
        };
        append(_("Skills"), skill_details(prof.skills()));
        append(_("Starting equipment"), equipment_summary(preview_starting_equipment(prof, u)));
        auto benefits = other_benefits(prof);
        for (const auto& id : prof.get_locked_traits()) {
            benefits += string_format(_("Required trait: %s\n"), id->name());
        }
        append(_("Other benefits"), benefits);
        std::string drawbacks;
        for (const auto& dependency : prof.addictions()) {
            drawbacks += addiction_name(dependency) + "\n";
        }
        append(_("Drawbacks"), drawbacks);
        return text;
    };
    detail_list menu(
        {}, "NEW_CHAR_PROFESSIONS",
        {{{0, {}}, _("No professions available."), {}, describe, entries.sections}},
        {.list_percent = 35, .indicators = detail_list::selection_mode::single});
    menu.select_entry(selected);
    add_navigation(menu, creation_page::profession);
    add_search(menu, entries);
    menu.add_action(
        {"CONFIRM", to_translation("Choose profession"),
         [&](auto id) {
             if (*id != selected
                 && !reconcile(u, selection, *g->scen, professions[*id], u.male, draft)) {
                 return false;
             }
             draft.explicit_profession = true;
             draft.customized = true;
             return true;
         },
         [&](auto id) { return id && (*id != selected || !draft.explicit_profession); }});
    return menu.run_in_page(details_host(creation_page::profession, draft)).action;
}

auto browse_backgrounds(avatar& u, creation_selection& selection, draft_status& draft)
    -> std::string {
    static const std::array order{
        to_translation("Outdoors"),      to_translation("Technical"),
        to_translation("Craftsmanship"), to_translation("Athletics"),
        to_translation("Combat"),        to_translation("Lifestyle & Community"),
        to_translation("Dependencies"),
    };
    std::vector<const background*> ordered;
    for (const auto& bg : backgrounds.get_all()) { ordered.push_back(&bg); }
    std::ranges::sort(ordered, [&](const background* a, const background* b) {
        const auto priority = [&](const auto& bg) {
            return std::pair{category_order(bg.category, order), bg.creation_order};
        };
        if (priority(*a) != priority(*b)) { return priority(*a) < priority(*b); }
        return localized_compare(a->name.translated(), b->name.translated());
    });
    const auto selected = [&](int i) {
        return std::ranges::contains(selection.experiences, ordered[i]->id);
    };
    const auto available = [&](int i) {
        return selected(i)
            || background_compatible(ordered[i]->id, *g->scen, *u.prof, u.male, selection);
    };
    bool selected_only = false;
    std::string filter;
    const auto make_entries = [&] {
        categorized_entries entries;
        for (int i = 0; i < static_cast<int>(ordered.size()); ++i) {
            const auto& bg = *ordered[i];
            const auto name = bg.name.translated();
            if ((selected_only && !selected(i)) || !lcmatch(name, filter)) { continue; }
            auto others = selection.experiences;
            std::erase(others, bg.id);
            const auto skills = skill_details(bg.skills, starting_skills(*u.prof, others));
            auto details = bg.description.translated() + "\n";
            if (!skills.empty()) {
                details += "\n" + std::string(_("Starting skills")) + "\n" + skills;
            }
            if (!bg.traits.empty()) { details += "\n" + std::string(_("Characteristics")) + "\n"; }
            for (const auto& trait : bg.traits) { details += trait->name() + "\n"; }
            for (const auto& dep : bg.addictions) {
                details += addiction_name(dep) + "\n" + addiction_text(dep) + "\n";
            }
            if (!available(i)) {
                details += "\n" + std::string(_("Incompatible with current selections."));
            }
            detail_list::entry entry{
                .id = i,
                .label = name,
                .detail_title = name,
                .details = std::move(details),
                .muted = !available(i),
                .committed = selected(i)};
            entries.add(bg.category.translated(), std::move(entry));
        }
        return entries.sections;
    };
    detail_list
        menu({}, "NEW_CHAR_BACKGROUND", {{{0, {}}, _("No backgrounds available."), {}}},
             {.list_percent = 40, .indicators = detail_list::selection_mode::multiple});
    const auto rebuild = [&] {
        if (selection.experiences.empty()) { selected_only = false; }
        menu.set_sections(0, make_entries(), !ordered.empty() && (selected_only || !filter.empty()));
        const auto count = selection.experiences.size();
        std::string summary = string_format(
            vgettext("%d background selected", "%d backgrounds selected", count), count);
        if (selected_only) { summary += "   " + std::string(_("Showing selected")); }
        if (!filter.empty()) { summary += "   " + string_format(_("Filter: %s"), filter); }
        menu.set_summary(summary);
    };
    rebuild();
    add_navigation(menu, creation_page::backgrounds);
    menu.add_action(
        {"FILTER", to_translation("Search"), [&](auto) {
             if (edit_search(filter)) { rebuild(); }
             return false;
         }});
    menu.add_action(
        {"SHOW_SELECTED", to_translation("Toggle selected-only filter"),
         [&](auto) {
             selected_only = !selected_only;
             rebuild();
             return false;
         },
         [&](auto) { return !selection.experiences.empty(); }});
    menu.add_action(
        {"CONFIRM", to_translation("Toggle background"),
         [&](auto id) {
             const auto& bg = *ordered[*id];
             if (selected(*id)) {
                 std::erase(selection.experiences, bg.id);
             } else {
                 selection.experiences.push_back(bg.id);
             }
             apply_selection(u, selection);
             draft.customized = true;
             rebuild();
             return false;
         },
         [&](auto id) { return id && available(*id); }});
    return menu.run_in_page(details_host(creation_page::backgrounds, draft)).action;
}

auto attribute_values(const avatar& u) -> std::string {
    const std::array values{
        std::pair{_("Strength"), u.get_str_base()},
        std::pair{_("Dexterity"), u.get_dex_base()},
        std::pair{_("Intelligence"), u.get_int_base()},
        std::pair{_("Perception"), u.get_per_base()},
    };
    int width = 0;
    for (const auto& [label, value] : values) { width = std::max(width, utf8_width(label)); }
    std::string text;
    for (const auto& [label, value] : values) {
        text += std::string(label) + std::string(width - utf8_width(label) + 2, ' ')
              + string_format("%2d\n", value);
    }
    return text;
}

struct characteristic_group {
    translation label;
    translation explanation;
    int (Character::*attribute)() const = nullptr;
};

auto characteristic(const translation& label) -> const characteristic_group* {
    static const std::array groups{
        characteristic_group{
            to_translation("Strength"),
            to_translation("Strength increases carrying capacity and melee damage."),
            &Character::get_str_base},
        characteristic_group{
            to_translation("Dexterity"),
            to_translation("Dexterity helps you dodge and land melee attacks."),
            &Character::get_dex_base},
        characteristic_group{
            to_translation("Intelligence"),
            to_translation("Intelligence helps you read faster and learn from books."),
            &Character::get_int_base},
        characteristic_group{
            to_translation("Perception"),
            to_translation("Perception helps you notice traps and aim ranged weapons."),
            &Character::get_per_base},
        characteristic_group{
            to_translation("Endurance"),
            to_translation(
                "Endurance affects how long you can exert yourself before running out of stamina.")},
        characteristic_group{
            to_translation("Movement speed"),
            to_translation("Movement speed affects how quickly you cross terrain.")},
        characteristic_group{
            to_translation("Carrying capacity"),
            to_translation(
                "Carrying capacity determines how much weight you can carry without being overburdened.")},
        characteristic_group{
            to_translation("Durability"),
            to_translation("Durability changes how many hit points your body parts have.")},
        characteristic_group{
            to_translation("Skin durability"),
            to_translation("Skin durability affects your natural protection against damage.")},
        characteristic_group{
            to_translation("Footstep noise"),
            to_translation("Noisy footsteps can give away your position to nearby creatures.")},
        characteristic_group{
            to_translation("Organization"),
            to_translation("Organization affects how much volume you can store in your equipment.")},
        characteristic_group{
            to_translation("Healing"),
            to_translation("Healing affects how fast damaged body parts recover.")},
        characteristic_group{
            to_translation("Pain sensitivity"),
            to_translation("Pain sensitivity affects how much pain you experience from injuries.")},
        characteristic_group{to_translation("Metabolism"),
                             to_translation("Metabolism affects how quickly you burn calories.")},
        characteristic_group{
            to_translation("Sleep requirements"),
            to_translation("Sleep requirements affect how quickly you tire while awake.")},
        characteristic_group{
            to_translation("Ease of sleeping"),
            to_translation("Ease of sleeping affects how readily you fall asleep.")},
        characteristic_group{
            to_translation("Addiction susceptibility"),
            to_translation(
                "Susceptibility affects how readily you become dependent on an addictive substance.")},
        characteristic_group{
            to_translation("Substance tolerance"),
            to_translation("Tolerance affects your response to drugs and alcohol.")},
        characteristic_group{
            to_translation("Eyesight"),
            to_translation(
                "Eyesight affects what you can see, including at a distance or in dim light.")},
        characteristic_group{
            to_translation("Hearing"),
            to_translation("Hearing affects how well you detect sounds around you.")},
        characteristic_group{
            to_translation("Navigation"),
            to_translation("Navigation affects how much of the surrounding overmap you can see.")},
        characteristic_group{
            to_translation("Body scent"),
            to_translation("Creatures that track scent can follow the trail you leave.")},
        characteristic_group{
            to_translation("Learning"),
            to_translation("Learning affects how quickly practice improves your skills.")},
        characteristic_group{
            to_translation("Reading"),
            to_translation("Reading affects the time you spend on each chapter of a book.")},
        characteristic_group{
            to_translation("Temperament"),
            to_translation(
                "Temperament affects your morale and how you respond to morale changes.")},
        characteristic_group{
            to_translation("Attractiveness"),
            to_translation("Attractiveness affects how other people react to you.")},
    };
    const auto group = std::ranges::find(groups, label, &characteristic_group::label);
    return group == groups.end() ? nullptr : &*group;
}

auto browse_traits(avatar& u, creation_selection& selection, draft_status& draft) -> std::string {
    static const std::array categories{
        std::pair{"aptitude", to_translation("Aptitude")},
        std::pair{"physical", to_translation("Physical")},
        std::pair{"health", to_translation("Health")},
        std::pair{"sensory", to_translation("Sensory")},
        std::pair{"mental", to_translation("Mental")},
        std::pair{"social", to_translation("Personality & Social")},
        std::pair{"dietary", to_translation("Dietary")},
        std::pair{"challenges", to_translation("Challenges")},
        std::pair{"special", to_translation("Special")},
    };
    struct choice {
        std::optional<trait_id> trait;
        translation group;
        std::string category;
    };
    std::vector<choice> choices;
    const auto all = starting_traits(*g->scen, *u.prof, selection);
    for (const auto& [category, label] : categories) {
        std::vector<trait_id> traits;
        for (const auto& trait : mutation_branch::get_all()) {
            const auto& id = trait.id;
            if (cosmetic(id) || (!all.contains(id) && !trait_available(id, *g->scen, *u.prof))) {
                continue;
            }
            if ((trait.creation_category.empty() ? "special" : trait.creation_category)
                == category) {
                traits.push_back(id);
            }
        }
        std::ranges::sort(traits, [](const auto& a, const auto& b) {
            const auto& group_a = a->creation_group;
            const auto& group_b = b->creation_group;
            if (group_a != group_b) {
                if (group_a.empty() || group_b.empty()) { return !group_a.empty(); }
                const auto* ra = characteristic(group_a);
                const auto* rb = characteristic(group_b);
                if (ra && rb) { return ra < rb; }
                if (ra != rb) { return ra != nullptr; }
                return localized_compare(group_a.translated(), group_b.translated());
            }
            if (a->creation_order != b->creation_order) {
                return a->creation_order < b->creation_order;
            }
            return localized_compare(a->name(), b->name());
        });
        for (auto first = traits.begin(); first != traits.end();) {
            const auto group = (*first)->creation_group;
            const auto end = std::find_if(first, traits.end(), [&](const trait_id& id) {
                return id->creation_group != group;
            });
            const auto normal =
                group.empty() ? end : std::find_if(first, end, [](const trait_id& id) {
                    return id->points >= 0;
                });
            for (auto variant = first; variant != end; ++variant) {
                if (variant == normal) {
                    choices.push_back({std::nullopt, group, label.translated()});
                }
                choices.push_back({*variant, group, label.translated()});
            }
            if (!group.empty() && normal == end) {
                choices.push_back({std::nullopt, group, label.translated()});
            }
            first = end;
        }
    }
    const auto change = [&](int index) -> std::optional<creation_selection> {
        const auto& item = choices[index];
        auto next = selection;
        const bool was_selected = item.trait && next.traits.contains(*item.trait);
        if (item.trait && !trait_source(u, selection, *item.trait).empty()) { return std::nullopt; }
        if (!item.group.empty()) {
            std::erase_if(next.traits, [&](const auto& id) {
                return id->creation_group == item.group;
            });
        } else if (was_selected) {
            next.traits.erase(*item.trait);
        }
        const auto remaining = starting_traits(*g->scen, *u.prof, next);
        if (!item.trait) {
            if (std::ranges::any_of(remaining, [&](const auto& id) {
                    return id->creation_group == item.group;
                })) {
                return std::nullopt;
            }
        } else if (!was_selected || !item.group.empty()) {
            const auto& id = *item.trait;
            if (!trait_compatible(id, *g->scen, *u.prof, u.male, remaining)) {
                return std::nullopt;
            }
            next.traits.insert(id);
        }
        return next;
    };
    const auto active = [&](int index) {
        const auto traits = starting_traits(*g->scen, *u.prof, selection);
        const auto& item = choices[index];
        return item.trait
                 ? traits.contains(*item.trait)
                 : std::ranges::none_of(traits, [&](const auto& id) {
                       return id->creation_group == item.group;
                   });
    };
    const auto name = [&](int index) -> std::string {
        const auto& item = choices[index];
        return item.trait ? (*item.trait)->name()
             : characteristic(item.group) && characteristic(item.group)->attribute
                 ? _("Average")
                 : _("Normal");
    };
    const auto apply = [&](int index) {
        if (auto proposed = change(index)) {
            selection = std::move(*proposed);
            apply_selection(u, selection);
            draft.customized = true;
        }
    };
    settings_list menu(
        {}, "NEW_CHAR_TRAITS",
        {.label_percent = 46,
         .detail_pane = true,
         .controls_percent = 45,
         .min_controls_width = 49});
    std::string category;
    for (int first = 0; first < static_cast<int>(choices.size());) {
        const auto& item = choices[first];
        if (item.category != category) {
            category = item.category;
            menu.add_row({category, settings_list::heading{}});
        }
        int end = first + 1;
        if (!item.group.empty()) {
            while (end < static_cast<int>(choices.size()) && choices[end].group == item.group
                   && choices[end].category == category) {
                ++end;
            }
        }
        const auto current = [&, first, end] {
            for (int index = first; index < end; ++index) {
                if (active(index)) { return index; }
            }
            return first;
        };
        const auto source = [&](int index) {
            const auto& trait = choices[index].trait;
            return trait ? trait_source(u, selection, *trait) : std::string{};
        };
        const auto describe = [&, current, source] {
            const int index = current();
            const auto& choice = choices[index];
            const auto reason = source(index);
            std::string details;
            if (const auto* group = characteristic(choice.group)) {
                details = group->explanation.translated() + "\n\n";
                if (group->attribute) {
                    details += string_format(_("Current value: %d\n"), (u.*group->attribute)());
                }
                details += string_format(_("Characteristic: %s\n\n"), name(index));
            }
            details += choice.trait ? (*choice.trait)->desc() : _("No unusual modifier.");
            if (!reason.empty()) {
                details += "\n\n" + reason;
                if (!g->scen->is_locked_trait(*choice.trait)
                    && !u.prof->is_locked_trait(*choice.trait)) {
                    details +=
                        "\n"
                        + std::string(
                            _("Remove the granting background to change this characteristic."));
                }
            } else if (!change(index)) {
                details += "\n\n" + std::string(_("Incompatible with current selections."));
            }
            return details;
        };
        if (item.group.empty()) {
            menu.add_row(
                {name(first),
                 settings_list::boolean{
                     [&, first] { return active(first); }, [&, first](bool) { apply(first); },
                     [&, first] { return active(first) ? "[x]" : "[ ]"; }},
                 describe,
                 [&, first] { return change(first).has_value(); },
                 {},
                 true});
        } else {
            const auto* group = characteristic(item.group);
            menu.add_row(
                {item.group.translated(),
                 settings_list::enumeration{
                     [&, current] { return name(current()); },
                     [&, first, end, current](int direction) {
                         const int count = end - first;
                         int index = current();
                         for (int step = 1; step < count; ++step) {
                             index = first + (index - first + direction + count) % count;
                             if (change(index)) {
                                 apply(index);
                                 break;
                             }
                         }
                     },
                     {},
                     [&, group] {
                         return group && group->attribute
                                  ? std::to_string((u.*group->attribute)())
                                  : std::string{};
                     }},
                 describe,
                 [current, source] { return source(current()).empty(); },
                 {},
                 true});
        }
        first = end;
    }
    std::string action = "QUIT";
    const auto leave = [&](const std::string& id) {
        action = id;
        menu.accept();
    };
    menu.add_shortcut({"NEXT_TAB", to_translation("Next tab")}, [&] { leave("NEXT_TAB"); });
    menu.add_shortcut({"PREV_TAB", to_translation("Previous tab")}, [&] { leave("PREV_TAB"); });
    const auto frame = details_host(creation_page::traits, draft);
    menu.run_in_page({frame.header_rows, frame.draw_frame, frame.confirm_exit});
    return action;
}

auto appearance_choices(const avatar& u, const std::string& type) -> std::vector<trait_id> {
    auto traits = get_mutations_in_type(type);
    std::erase_if(traits, [&](const auto& id) {
        return !cosmetic(id) || !gender_compatible(id, u.male)
            || mutation_branch::trait_is_blacklisted(id) || g->scen->is_forbidden_trait(id)
            || u.prof->is_forbidden_trait(id);
    });
    std::ranges::sort(traits, trait_display_nocolor_sort);
    return traits;
}

auto appearance_locked(const avatar& u, const creation_selection& choices, const std::string& type)
    -> bool {
    const auto selected = selected_cosmetic_trait(u, type);
    return selected && (!cosmetic(*selected) || !trait_source(u, choices, *selected).empty());
}

void change_appearance(avatar& u, const std::string& type, std::optional<trait_id> trait) {
    if (trait) {
        set_cosmetic_trait(u, type, *trait);
    } else if (const auto current = selected_cosmetic_trait(u, type)) {
        u.toggle_trait(*current);
    }
}

auto choose_appearance(avatar& u, const std::string& type, const std::string& title) -> bool {
    uilist menu;
    menu.text = title;
    menu.desc_enabled = true;
    const auto traits = appearance_choices(u, type);
    const auto selected = selected_cosmetic_trait(u, type);
    for (const auto& trait : traits) {
        const auto index = static_cast<int>(menu.entries.size());
        menu.entries.emplace_back(index, true, -1, trait->name(), trait->desc());
        if (selected == trait) { menu.selected = index; }
    }
    const auto none = static_cast<int>(traits.size());
    if (!mutation_type_is_mandatory(type)) {
        menu.entries.emplace_back(none, true, -1, _("None"));
        if (!selected) { menu.selected = none; }
    }
    if (menu.entries.empty()) {
        popup(_("No appearance choices are available."));
        return false;
    }
    menu.query();
    if (menu.ret < 0) { return false; }
    const auto choice = menu.ret == none ? std::nullopt : std::optional{traits[menu.ret]};
    if (choice == selected) { return false; }
    change_appearance(u, type, choice);
    return true;
}

auto cycle_appearance(avatar& u, const std::string& type, int direction) -> bool {
    const auto traits = appearance_choices(u, type);
    const bool optional = !mutation_type_is_mandatory(type);
    const int count = static_cast<int>(traits.size()) + optional;
    if (count == 0) {
        popup(_("No appearance choices are available."));
        return false;
    }
    const auto selected = selected_cosmetic_trait(u, type);
    const int index =
        selected ? std::ranges::find(traits, *selected) - traits.begin()
                 : static_cast<int>(traits.size());
    const int next =
        index < count ? (index + direction + count) % count
        : direction > 0
            ? 0
            : count - 1;
    if (next == index) { return false; }
    change_appearance(
        u, type,
        next == static_cast<int>(traits.size()) ? std::nullopt : std::optional{traits[next]});
    return true;
}

void randomize_appearance(avatar& u, const creation_selection& selection) {
    for (const auto* type : appearance_types) {
        if (appearance_locked(u, selection, type)) { continue; }
        auto candidates = appearance_choices(u, type);
        const auto preferred = u.male ? flag_FEMALE_PREFERRED : flag_MALE_PREFERRED;
        const auto compatible = [&](const trait_id& id) { return !id->flags.contains(preferred); };
        if (std::ranges::any_of(candidates, compatible)) {
            std::erase_if(candidates, [&](const auto& id) { return !compatible(id); });
        }
        if (candidates.empty()) { continue; }
        if (mutation_type_is_mandatory(type) || x_in_y(mutation_type_random_chance(type), 100)) {
            set_cosmetic_trait(u, type, random_entry(candidates));
        } else if (const auto current = selected_cosmetic_trait(u, type)) {
            u.toggle_trait(*current);
        }
    }
}

auto edit_identity(avatar& u, creation_selection& selection, draft_status& draft) -> std::string {
    const bool sharing = MAP_SHARING::isSharing();
    const auto [min_age, max_age] = profession_age_bounds(*u.prof);
    settings_list menu({}, "NEW_CHAR_DESCRIPTION", {.label_percent = 36, .description_rows = 2});
    std::string action = "QUIT";
    const auto leave = [&](std::string next) {
        action = std::move(next);
        menu.accept();
    };
    menu.add_row({_("Personal information"), settings_list::heading{}});
    if (sharing) {
        menu.add_row({_("Name"), settings_list::read_only{[&] { return u.name; }}});
    } else {
        menu.add_row(
            {_("Name"),
             settings_list::text{
                 [&] { return u.name; },
                 [&](const std::string& name) {
                     if (u.name != name) {
                         u.name = name;
                         draft.customized = true;
                     }
                 },
                 1024}});
    }
    const auto gender = menu.add_row(
        {_("Gender"),
         settings_list::enumeration{
             [&] { return u.male ? _("Male") : _("Female"); },
             [&](int) {
                 if (!profession_compatible(*g->scen, *u.prof, !u.male)) {
                     popup(_(
                         "The current start requires a characteristic incompatible with that gender."));
                 } else if (reconcile(u, selection, *g->scen, u.prof, !u.male, draft)) {
                     draft.customized = true;
                 }
             }}});
    menu.bind_row({"CHANGE_GENDER", to_translation("Gender")}, gender);
    menu.add_row(
        {_("Age"),
         settings_list::numeric{
             [&] { return u.base_age(); },
             [&](int age) {
                 u.set_base_age(age);
                 draft.customized = true;
             },
             min_age, max_age}});
    menu.add_row(
        {_("Height (cm)"),
         settings_list::numeric{
             [&] { return u.base_height(); },
             [&](int height) {
                 u.set_base_height(height);
                 draft.customized = true;
             },
             145, 200}});
    menu.add_row({{}, settings_list::separator{}});
    menu.add_row({_("Appearance"), settings_list::heading{}});
    const std::array
        labels{_("Skin tone"), _("Eye color"), _("Hair color"), _("Hairstyle"), _("Facial hair")};
    for (size_t i = 0; i < appearance_types.size(); ++i) {
        const std::string type = appearance_types[i];
        const auto label = labels[i];
        const auto value = [&, type, label] {
            const auto current = selected_cosmetic_trait(u, type);
            if (!current) { return std::string(_("None")); }
            auto name = (*current)->name();
            const auto prefix =
                std::string(type == type_hair_style ? _("Hair style") : label) + ": ";
            if (name.starts_with(prefix)) { name.erase(0, prefix.size()); }
            return name;
        };
        menu.add_row(
            {label,
             settings_list::enumeration{
                 value,
                 [&, type](int direction) {
                     if (cycle_appearance(u, type, direction)) { draft.customized = true; }
                 },
                 [&, type, label] {
                     if (choose_appearance(u, type, label)) { draft.customized = true; }
                 }},
             {},
             [&, type] { return !appearance_locked(u, selection, type); },
             {},
             true});
    }
    if (!sharing) {
        menu.add_shortcut({"RANDOMIZE_CHAR_NAME", to_translation("Randomize name")}, [&] {
            u.pick_name();
            draft.customized = true;
        });
    }
    menu.add_shortcut({"RANDOMIZE_CHAR_APPEARANCE", to_translation("Randomize appearance")}, [&] {
        randomize_appearance(u, selection);
        draft.customized = true;
    });
    const auto random_identity = [&] {
        const auto traits = starting_traits(*g->scen, *u.prof, selection);
        if (one_in(2) && profession_compatible(*g->scen, *u.prof, !u.male)
            && std::ranges::all_of(traits, [&](const auto& id) {
                   return gender_compatible(id, !u.male);
               })) {
            u.male = !u.male;
            apply_selection(u, selection);
        }
        if (!sharing) { u.pick_name(); }
        u.set_base_age(random_age_for_profession(*u.prof));
        u.set_base_height(rng(145, 200));
        randomize_appearance(u, selection);
        draft.customized = true;
    };
    menu.add_shortcut(
        {"RANDOMIZE_CHAR_DESCRIPTION", to_translation("Randomize identity")}, random_identity);
    menu.add_shortcut({"NEXT_TAB", to_translation("Next tab")}, [&] { leave("NEXT_TAB"); });
    menu.add_shortcut({"PREV_TAB", to_translation("Previous tab")}, [&] { leave("PREV_TAB"); });
    const auto frame = details_host(creation_page::identity, draft);
    settings_list::page_host host{frame.header_rows, frame.draw_frame, frame.confirm_exit};
    host.max_controls_width = 52;
#if defined(TILES)
    character_preview_window preview;
    const bool show_preview = get_option<bool>("USE_CHARACTER_PREVIEW");
    const on_out_of_scope cleanup([&] {
        if (show_preview) { preview.clear(); }
    });
    if (show_preview) {
        preview.init(&u);
        host.right_panel_width = 25;
        host.on_resize = [&] {
            const int x = std::min(host.max_controls_width, TERMX - host.right_panel_width) + 1;
            const auto orientation = character_preview_window::
                Orientation{character_preview_window::TOP_LEFT, {x, 0, frame.header_rows, 0}};
            preview.prepare(std::min(10, TERMY - frame.header_rows - 9), 20, &orientation, 0, true);
        };
        host.draw_overlay = [&] { preview.display(); };
        menu.add_shortcut({"TOGGLE_CHARACTER_PREVIEW_CLOTHES", to_translation("Outfit")}, [&] {
            preview.toggle_clothes();
        });
        menu.add_shortcut({"zoom_in", to_translation("Zoom in")}, [&] { preview.zoom_in(); });
        menu.add_shortcut({"zoom_out", to_translation("Zoom out")}, [&] { preview.zoom_out(); });
    }
#endif
    ime_sentry sentry(ime_sentry::keep);
    menu.run_in_page(host);
    return action;
}

auto confirm_start(avatar& u, const creation_selection& selection, bool cities) -> bool {
    const auto locations = start_locations::available(*g->scen);
    if (!scenario_is_selectable(*g->scen, cities)
        || !profession_compatible(*g->scen, *u.prof, u.male) || locations.empty()
        || (!u.random_start_location && !std::ranges::contains(locations, u.start_location))) {
        popup(_("Select a compatible scenario, starting location, and profession."));
        return false;
    }
    creation_selection checked;
    checked.traits = selection.traits;
    for (const auto& id : selection.experiences) {
        if (!background_compatible(id, *g->scen, *u.prof, u.male, checked)) {
            popup(_("Incompatible background: %s"), id->name.translated());
            return false;
        }
        checked.experiences.push_back(id);
    }
    const auto traits = starting_traits(*g->scen, *u.prof, selection);
    for (const auto& id : traits) {
        if (!u.has_trait(id) || !trait_compatible(id, *g->scen, *u.prof, u.male, traits)) {
            popup(_("Missing or incompatible characteristic: %s"), id->name());
            return false;
        }
    }
    for (const auto* type : appearance_types) {
        if (mutation_type_is_mandatory(type) && !selected_cosmetic_trait(u, type)) {
            popup(_("Choose %s in Identity before starting."), mutation_type_display_name(type));
            return false;
        }
    }
    const auto bios = starting_bionics(*g->scen, *u.prof);
    for (const auto& id : bios) {
        if (std::ranges::any_of(id->required_bionics, [&](const auto& dependency) {
                return !std::ranges::contains(bios, dependency);
            })) {
            popup(_("Missing a required bionic for %s."), id->name.translated());
            return false;
        }
    }
    if (u.name.empty()) { u.pick_name(true); }
    const auto [minimum, maximum] = profession_age_bounds(*u.prof);
    if (u.name.empty() || u.base_age() < minimum || u.base_age() > maximum || u.base_height() < 145
        || u.base_height() > 200) {
        popup(_("Correct the character's name, age, or height in Identity."));
        return false;
    }
    return !world_generator->active_world->info->save_exists(save_t::from_save_id(u.name))
        || query_yn(_("A save named '%s' already exists. Saving will overwrite it. Continue?"),
                    u.name);
}

auto review_character(
    avatar& u, const creation_selection& selection, const draft_status& draft, bool cities)
    -> std::string {
    sectioned_summary::page sheet{
        .context = "NEW_CHAR_DESCRIPTION",
        .title = u.name,
        .subtitle = string_format(
            vgettext("%s · %s · %d year old · %d cm", "%s · %s · %d years old · %d cm",
                     u.base_age()),
            u.prof->gender_appropriate_name(u.male), u.male ? _("Male") : _("Female"), u.base_age(),
            u.base_height()),
    };
    const auto add = [&](std::string label, std::string text, bool right = false) {
        if (!text.empty()) { sheet.sections.push_back({std::move(label), std::move(text), right}); }
    };
    add(_("Starting Circumstances"),
        string_format(
            _("Scenario: %s\nLocation: %s\nStarting difficulty: %s\nStarting advantage: %s"),
            g->scen->gender_appropriate_name(u.male), location_name(u),
            g->scen->creation_difficulty(), u.prof->creation_advantage()));
    add(_("Attributes"), attribute_values(u), true);
    std::string experiences;
    for (const auto& id : selection.experiences) { experiences += id->name.translated() + "\n"; }
    add(_("Backgrounds"), std::move(experiences));
    add(_("Skills"), skill_details(newcharacter::starting_skills(*u.prof, selection.experiences)),
        true);
    std::vector<std::string> characteristics;
    std::string drawbacks = scenario_conditions(*g->scen);
    std::string benefits = other_benefits(*u.prof, g->scen);
    for (const auto& id : starting_traits(*g->scen, *u.prof, selection)) {
        if (cosmetic(id) || !id->player_display || id->creation_category == "aptitude") {
            continue;
        }
        if (id->creation_category == "challenges") {
            drawbacks += id->name() + ": " + id->desc() + "\n";
        } else {
            characteristics.push_back(id->name());
        }
        if (id->initial_ma_styles.size() > 1) {
            benefits += string_format(_("Choose a starting martial art: %s.\n"), id->name());
        } else if (!id->initial_ma_styles.empty()) {
            benefits += string_format(_("Martial arts training: %s.\n"), id->name());
        }
    }
    for (const auto& dep : starting_addictions(*u.prof, selection)) {
        drawbacks += addiction_name(dep) + ": " + addiction_text(dep) + "\n";
    }
    std::ranges::sort(characteristics, [](const auto& a, const auto& b) {
        return localized_compare(a, b);
    });
    std::string traits;
    for (const auto& name : characteristics) { traits += name + "\n"; }
    add(_("Characteristics"), std::move(traits));
    const auto loadout = preview_starting_equipment(*u.prof, u);
    const auto equipment = equipment_summary(loadout);
    add(_("Starting equipment"), equipment, true);
    add(_("Other Benefits"), std::move(benefits));
    add(_("Drawbacks"), std::move(drawbacks), true);
    sheet.actions.push_back(
        {{"CONFIRM", to_translation("Begin Game")},
         [&] { return confirm_start(u, selection, cities); }});
    if (!equipment.empty()) {
        sheet.actions.push_back(
            {{"INSPECT_STARTING_EQUIPMENT", to_translation("Inspect Equipment")}, [&] {
                 sectioned_summary::run({
                     .context = "NEW_CHAR_DESCRIPTION",
                     .title = _("Starting equipment"),
                     .subtitle = _("Example equipment; exact items may vary."),
                     .sections =
                         {{_("Wielded"), loadout.wielded},
                          {_("Worn"), loadout.worn, true},
                          {_("Inventory"), loadout.inventory}},
                 });
                 return false;
             }});
    }
    sheet.actions.push_back({{"PREV_TAB", to_translation("Previous tab")}, [] { return true; }});
    const auto reroll = [&] {
        return !draft.customized || confirm_choice(_("Replace your current character choices?"));
    };
    sheet.actions.push_back({{"REROLL_CHARACTER", to_translation("Reroll character")}, reroll});
    sheet.actions.push_back(
        {{"REROLL_CHARACTER_WITH_SCENARIO", to_translation("Reroll with scenario")}, reroll});
    const auto host = details_host(creation_page::overview, draft);
    sheet.frame_rows = host.header_rows;
    sheet.draw_frame = host.draw_frame;
    sheet.confirm_exit = host.confirm_exit;
#if defined(TILES)
    character_preview_window preview;
    const bool show_preview = get_option<bool>("USE_CHARACTER_PREVIEW");
    const on_out_of_scope cleanup([&] {
        if (show_preview) { preview.clear(); }
    });
    if (show_preview) {
        preview.init(&u);
        sheet.header_panel_width = 16;
        sheet.max_header_text_width = 55;
        sheet.prepare_header = [&] {
            const auto orientation = character_preview_window::
                Orientation{character_preview_window::TOP_LEFT, {59, 0, host.header_rows, 0}};
            preview.prepare(TERMX < 92 ? 3 : 4, 16, &orientation, 0, true);
            return preview.w_preview.height();
        };
        sheet.draw_overlay = [&] { preview.display(); };
        sheet.actions.push_back(
            {{"TOGGLE_CHARACTER_PREVIEW_CLOTHES", to_translation("Outfit")}, [&] {
                 preview.toggle_clothes();
                 return false;
             }});
    }
#endif
    return sectioned_summary::run(sheet);
}

void randomize_character(
    avatar& u, creation_selection& selection, draft_status& draft, bool choose_scenario,
    bool cities) {
    const scenario* scen = g->scen;
    if (choose_scenario) {
        std::vector<const scenario*> eligible;
        for (const auto& candidate : scenario::get_all()) {
            if (scenario_is_selectable(candidate, cities) && !candidate.has_flag(flag_CHALLENGE)
                && default_profession(candidate, u.male)) {
                eligible.push_back(&candidate);
            }
        }
        if (!eligible.empty()) { scen = random_entry(eligible); }
    }
    std::vector<profession_id> weighted;
    for (const auto& id : scen->permitted_professions()) {
        if (profession_compatible(*scen, *id, u.male)) {
            weighted.insert(weighted.end(), id->creation_weight(), id);
        }
    }
    if (weighted.empty()) {
        popup(_("No compatible profession is available for randomization."));
        return;
    }
    const auto prof = random_entry(weighted);
    if (!reconcile(u, selection, *scen, prof, u.male, draft, false)) { return; }
    selection = {};
    draft = {.customized = true};
    const auto add_trait = [&](const trait_id& id) {
        if (trait_available(id, *scen, *prof)
            && trait_compatible(
                id, *scen, *prof, u.male, starting_traits(*scen, *prof, selection))) {
            selection.traits.insert(id);
            return true;
        }
        return false;
    };
    for (const std::string prefix : {"STR", "DEX", "INT", "PER"}) {
        const int roll = rng(1, 100);
        if (roll <= 2) {
            add_trait(trait_id(prefix + "_DOWN_2"));
        } else if (roll <= 15) {
            add_trait(trait_id(prefix + "_DOWN"));
        } else if (roll > 97) {
            add_trait(trait_id(prefix + "_UP_3"));
        } else if (roll > 85) {
            add_trait(trait_id(prefix + "_UP_2"));
        } else if (roll > 65) {
            add_trait(trait_id(prefix + "_UP"));
        }
    }
    std::vector<const background*> eligible;
    for (const auto& bg : backgrounds.get_all()) {
        if (bg.addictions.empty()) { eligible.push_back(&bg); }
    }
    std::shuffle(eligible.begin(), eligible.end(), rng_get_engine());
    const int roll = rng(1, 100);
    const size_t count = roll <= 20 ? 0 : roll <= 65 ? 1 : roll <= 95 ? 2 : 3;
    for (const auto* bg : eligible) {
        if (selection.experiences.size() == count) { break; }
        if (background_compatible(bg->id, *scen, *prof, u.male, selection)) {
            selection.experiences.push_back(bg->id);
        }
    }
    std::array pool{
        "FLEET",       "GOODCARDIO",  "FASTHEALER",   "EASYSLEEPER", "PAINRESIST", "FASTREADER",
        "TOUGH",       "PACKMULE",    "FASTLEARNER",  "OPTIMISTIC",  "SPIRITUAL",  "LOVES_BOOKS",
        "GOODHEARING", "NIGHTVISION", "ANIMALEMPATH", "BADBACK",     "BADKNEES",   "BADHEARING",
        "MYOPIC",      "HYPEROPIC",   "SLOWLEARNER",  "SLOWREADER",  "BADTEMPER",  "DISORGANIZED",
        "LACTOSE",     "THIRST"};
    std::shuffle(pool.begin(), pool.end(), rng_get_engine());
    int remaining = rng(0, 3);
    for (const auto* id : pool) {
        if (remaining == 0) { break; }
        if (add_trait(trait_id(id))) { --remaining; }
    }
    apply_selection(u, selection);
    if (!MAP_SHARING::isSharing()) { u.pick_name(); }
    u.set_base_age(random_age_for_profession(*prof));
    u.set_base_height(rng(145, 200));
    randomize_appearance(u, selection);
}

auto edit_character(avatar& u, creation_selection& selection) -> bool {
    const bool cities =
        world_generator->active_world->info->WORLD_OPTIONS["CITY_SIZE"].getValue() != "0";
    g->scen = scenario::generic();
    if (!scenario_is_selectable(*g->scen, cities)) { g->scen = first_selectable_scenario(cities); }
#if defined(CATA_BROWSER_GAMEPLAY) || !defined(TILES)
#    if defined(CATA_BROWSER_GAMEPLAY)
    const bool playtest_character = browser_gameplay::create_character();
#    else
    const bool playtest_character = headless_input::active();
#    endif
    if (playtest_character) {
        u.male = true;
        u.prof = default_profession(*g->scen, u.male);
        if (!scenario_is_selectable(*g->scen, cities) || !u.prof) { return false; }
        u.name = "Browser Harness Survivor";
        u.start_location = start_locations::available(*g->scen).front();
        u.random_start_location = false;
        u.set_base_age(30);
        apply_selection(u, selection);
        return true;
    }
#endif
    u.male = get_option<std::string>("DEF_CHAR_GENDER") == "male";
    u.prof = default_profession(*g->scen, u.male);
    if (!scenario_is_selectable(*g->scen, cities) || !u.prof) {
        popup(_("No compatible start is available with this world's settings."));
        return false;
    }
    u.name =
        MAP_SHARING::isSharing()
            ? MAP_SHARING::getUsername()
            : get_option<std::string>("DEF_CHAR_NAME");
    if (u.name.empty() && !MAP_SHARING::isSharing()) { u.pick_name(); }
    const auto locations = start_locations::available(*g->scen);
    u.start_location = locations.front();
    u.random_start_location = locations.size() > 1;
    u.set_base_age(random_age_for_profession(*u.prof));
    apply_selection(u, selection);
    randomize_appearance(u, selection);
    draft_status draft;
    auto tabs = creation_tabs();
    for (;;) {
        std::string action;
        switch (static_cast<creation_page>(*tabs.active())) {
            case creation_page::scenario:
                action = browse_scenarios(u, selection, draft, cities);
                break;
            case creation_page::profession:
                action = browse_professions(u, selection, draft);
                break;
            case creation_page::backgrounds:
                action = browse_backgrounds(u, selection, draft);
                break;
            case creation_page::traits:
                action = browse_traits(u, selection, draft);
                break;
            case creation_page::identity:
                action = edit_identity(u, selection, draft);
                break;
            case creation_page::overview:
                action = review_character(u, selection, draft, cities);
                break;
        }
        if (action == "QUIT") { return false; }
        if (action == "NEXT_TAB") { tabs.cycle(true); }
        if (action == "PREV_TAB") { tabs.cycle(false); }
        if (action == "CONFIRM" && tabs.active() == static_cast<int>(creation_page::overview)) {
            return true;
        }
        if (action == "REROLL_CHARACTER" || action == "REROLL_CHARACTER_WITH_SCENARIO") {
            randomize_character(
                u, selection, draft, action == "REROLL_CHARACTER_WITH_SCENARIO", cities);
        } else if (action != "NEXT_TAB" && action != "PREV_TAB" && action != "CONFIRM") {
            debugmsg("Unexpected character creation action: %s", action);
            return false;
        }
    }
}
} // namespace

std::vector<trait_id> Character::get_base_traits() const {
    return std::vector<trait_id>(my_traits.begin(), my_traits.end());
}

std::vector<trait_id> Character::get_mutations(bool include_hidden) const {
    std::vector<trait_id> result;
    for (const std::pair<const trait_id, char_trait_data>& t : my_mutations) {
        if (include_hidden || t.first.obj().player_display) { result.push_back(t.first); }
    }
    for (const trait_id& ench_trait : enchantment_cache->get_mutations()) {
        if (include_hidden || ench_trait->player_display) {
            bool found = false;
            for (const trait_id& exist : result) {
                if (exist == ench_trait) {
                    found = true;
                    break;
                }
            }
            if (!found) { result.push_back(ench_trait); }
        }
    }
    return result;
}

void Character::clear_mutations() {
    while (!my_traits.empty()) { toggle_trait(*my_traits.begin()); }
    while (!my_mutations.empty()) { unset_mutation(my_mutations.begin()->first); }
    cached_mutations.clear();
}

void Character::clear_skills() {
    for (auto& sk : *_skills) { sk.second = SkillLevel{}; }
}

void newcharacter::add_traits(Character& ch) {
    for (const auto& trait : ch.prof->get_locked_traits()) {
        if (!ch.has_trait(trait)) { ch.toggle_trait(trait); }
    }
    for (const auto& trait : g->scen->get_locked_traits()) {
        if (!ch.has_trait(trait)) { ch.toggle_trait(trait); }
    }
}

void newcharacter::add_perks(Character& ch) {
    for (const perk_id& perk : ch.prof->get_perks()) { ch.add_perk(perk); }

    for (const perk_id& perk : g->scen->get_perks()) { ch.add_perk(perk); }
}

trait_id Character::get_random_trait(const std::function<bool(const mutation_branch&)>& func) {
    std::vector<trait_id> vTraits;

    for (const mutation_branch& traits_iter : mutation_branch::get_all()) {
        if (func(traits_iter)) { vTraits.push_back(traits_iter.id); }
    }

    return random_entry(vTraits);
}


auto newcharacter::add_default_mutation_type_traits(Character& ch) -> void {
    for (const auto& default_mutation : get_default_mutations_for_types()) {
        const auto mutations = get_mutations_in_type(default_mutation.type_id);
        const auto has_mutation_type = std::ranges::any_of(mutations, [&](const auto& trait) {
            return ch.has_trait(trait);
        });
        if (!has_mutation_type && default_mutation.trait.is_valid()) {
            if (ch.has_base_trait(default_mutation.trait)) {
                ch.set_mutation(default_mutation.trait);
            } else {
                ch.toggle_trait(default_mutation.trait);
            }
        }
    }
}

void Character::randomize_cosmetic_trait(std::string mutation_type) {
    trait_id trait = get_random_trait([&](const mutation_branch& mb) {
        if (mb.points != 0 || !mb.types.contains(mutation_type)) { return false; }
        if (male) {
            return !mb.flags.contains(flag_FEMALE_EXCLUSIVE)
                && !mb.flags.contains(flag_FEMALE_PREFERRED);
        } else {
            return !mb.flags.contains(flag_MALE_EXCLUSIVE)
                && !mb.flags.contains(flag_MALE_PREFERRED);
        }
    });

    if (trait.is_valid()) {
        clear_cosmetic_traits(mutation_type, trait);

        if (!has_trait(trait)) { toggle_trait(trait); }
    }
}

namespace newcharacter {

bool has_conflicting_trait(const Character& ch, const trait_id& t) {
    return ch.has_opposite_trait(t) || has_lower_trait(ch, t) || has_higher_trait(ch, t)
        || has_same_type_trait(ch, t);
}

bool bionic_has_conflict(const Character& ch, const bionic_id& b) {
    bool has_conflict_mut = false;
    for (const trait_id& mid : b->canceled_mutations) {
        if (ch.has_trait(mid)) { has_conflict_mut = true; }
    }
    bool lacks_needed_bio = false;
    if (!b->required_bionics.empty()) {
        for (const bionic_id& req_bid : b->required_bionics) {
            if (!ch.has_bionic(req_bid)) {
                lacks_needed_bio = true;
                break;
            }
        }
    }

    bool upgrade_issues = false;
    if (!b->available_upgrades.empty()) {
        for (const bionic_id& up_bid : b->available_upgrades) {
            if (ch.has_bionic(up_bid)) { upgrade_issues = true; }
        }
    }

    if (b->upgraded_bionic != bionic_id::NULL_ID()) {
        if (ch.has_bionic(b->upgraded_bionic)) { upgrade_issues = true; }
    }

    return !ch.bionic_installation_issues(b).empty() || has_conflict_mut || lacks_needed_bio
        || upgrade_issues;
}

bool has_lower_trait(const Character& ch, const trait_id& t) {
    for (const trait_id& it : t->prereqs) {
        if (ch.has_trait(it) || has_lower_trait(ch, it)) { return true; }
    }
    return false;
}

bool has_higher_trait(const Character& ch, const trait_id& t) {
    for (const trait_id& it : t->replacements) {
        if (ch.has_trait(it) || has_higher_trait(ch, it)) { return true; }
    }
    return false;
}

bool has_same_type_trait(const Character& ch, const trait_id& t) {
    for (const trait_id& it : get_mutations_in_types(t->types)) {
        if (ch.has_trait(it) && t != it) { return true; }
    }
    return false;
}

auto find_swapped_trait(const Character& ch, const trait_id& t) -> std::optional<trait_id> {
    const auto& new_types = t->types;
    const bool do_swap = std::ranges::any_of(new_types, [](const auto& type) {
        return mutation_type_swaps_on_conflict(type);
    });
    if (!do_swap) { return std::nullopt; }
    const auto base_traits = ch.get_base_traits();
    const auto it = std::ranges::find_if(base_traits, [&](const trait_id& tr) {
        return tr != t && std::ranges::any_of(tr->types, [&](const auto& type) {
                   return new_types.contains(type);
               });
    });
    if (it == base_traits.end()) { return std::nullopt; }
    return *it;
}

} // namespace newcharacter
