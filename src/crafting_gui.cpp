#include "crafting_gui.h"

#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "catalua_hooks.h"
#include "catalua_sol.h"
#include "character.h"
#include "character_functions.h"
#include "color.h"
#include "crafting.h"
#include "crafting_quality.h"
#include "cursesdef.h"
#include "enums.h"
#include "game/creature_queries.h"
#include "game_inventory.h"
#include "input.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "line.h"
#include "map/map.h"
#include "messages.h"
#include "mod_manager.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "player.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "skill.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "translations.h"
#include "type_id.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/catalogue_requirements.h"
#include "ui/catalogue_tree.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"
#include "uistate.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

static const std::string flag_BLIND_NO_EFFECT("BLIND_NO_EFFECT");
static const std::string flag_BLIND_EASY("BLIND_EASY");
static const std::string flag_BLIND_HARD("BLIND_HARD");
static const std::string flag_BLIND_NEARLY_IMPOSSIBLE("BLIND_NEARLY_IMPOSSIBLE");
static const std::string flag_BLIND_IMPOSSIBLE("BLIND_IMPOSSIBLE");


std::vector<std::string> craft_cat_list;
std::map<std::string, std::vector<std::string>> craft_subcat_list;
std::map<std::string, std::string> normalized_names;

static bool query_is_yes(const std::string& query);
std::string peek_related_recipe(
    const recipe* current, const recipe_subset& available, const Character& crafter);
int related_menu_fill(
    uilist& rmenu, const std::vector<std::pair<itype_id, std::string>>& related_recipes,
    const recipe_subset& available);

static std::string get_cat_unprefixed(const std::string& prefixed_name) {
    return prefixed_name.substr(3, prefixed_name.size() - 3);
}

void load_recipe_category(const JsonObject& jsobj) {
    const std::string category = jsobj.get_string("id");
    const bool is_hidden = jsobj.get_bool("is_hidden", false);

    if (!category.starts_with("CC_")) {
        jsobj.throw_error("Crafting category id has to be prefixed with 'CC_'");
    }

    if (!is_hidden) {
        if (!std::ranges::contains(craft_cat_list, category)) {
            craft_cat_list.push_back(category);
        }
        const std::string cat_name = get_cat_unprefixed(category);

        for (const std::string subcat_id : jsobj.get_array("recipe_subcategories")) {
            if (!subcat_id.starts_with("CSC_" + cat_name + "_") && subcat_id != "CSC_ALL") {
                jsobj.throw_error(
                    "Crafting sub-category id has to be prefixed with CSC_<category_name>_");
            }
            if (std::find(craft_subcat_list[category].begin(), craft_subcat_list[category].end(),
                          subcat_id)
                == craft_subcat_list[category].end()) {
                craft_subcat_list[category].push_back(subcat_id);
            }
        }
    }
}

static std::string get_subcat_unprefixed(const std::string& cat, const std::string& prefixed_name) {
    std::string prefix = "CSC_" + get_cat_unprefixed(cat) + "_";

    if (prefixed_name.starts_with(prefix)) {
        return prefixed_name.substr(prefix.size(), prefixed_name.size() - prefix.size());
    }

    return prefixed_name == "CSC_ALL" ? translate_marker("ALL") : translate_marker("NONCRAFT");
}

static void translate_all() {
    normalized_names.clear();
    const std::map<std::string, std::string> labels{
        {"WEAPON", _("Weapons")},
        {"AMMO", _("Ammunition")},
        {"FOOD", _("Food")},
        {"CHEM", _("Chemicals")},
        {"ELECTRONIC", _("Electronics")},
        {"ARMOR", _("Armor")},
        {"OTHER", _("Other")},
        {"ANIMALS", _("Animals")},
        {"NESTED", _("Recipe groups")},
        {"VEGGI", _("Vegetables")},
        {"CBMS", _("CBMs")}};
    const auto label = [&](const std::string& raw) {
        const auto found = labels.find(raw);
        if (found != labels.end()) { return found->second; }
        std::string translated = _(raw);
        if (translated == raw) {
            translated = to_lower_case(translated);
            std::ranges::replace(translated, '_', ' ');
            capitalize_letter(translated);
        }
        return translated;
    };
    for (const auto& cat : craft_cat_list) {
        normalized_names[cat] = label(get_cat_unprefixed(cat));

        for (const auto& subcat : craft_subcat_list[cat]) {
            normalized_names[subcat] = label(get_subcat_unprefixed(cat, subcat));
        }
    }
}

void reset_recipe_categories() {
    craft_cat_list.clear();
    craft_subcat_list.clear();
}

namespace {
struct availability {
    explicit availability(Character& crafter, const recipe* r, int batch_size, bool known)
        : known(known) {
        if (!known || r->is_nested()) { return; }
        const inventory& inv = crafter.crafting_inventory();
        auto all_items_filter = r->get_component_filter(recipe_filter_flags::none);
        auto no_rotten_filter = r->get_component_filter(recipe_filter_flags::no_rotten);
        const deduped_requirement_data& req = r->deduped_requirements();
        can_craft = req.can_make_with_inventory(
            inv, all_items_filter, batch_size, cost_adjustment::start_only);
        if (can_craft) {
            can_craft_non_rotten = req.can_make_with_inventory(
                inv, no_rotten_filter, batch_size, cost_adjustment::start_only);
        } else {
            apparently_craftable = r->simple_requirements().can_make_with_inventory(
                inv, all_items_filter, batch_size, cost_adjustment::start_only);
        }
    }
    bool can_craft = false;
    bool can_craft_non_rotten = false;
    bool apparently_craftable = false;
    bool known;
};

auto ensure_availability(
    Character& crafter, const recipe* rec,
    std::unordered_map<const recipe*, availability>& availability_cache,
    const recipe_subset& available_recipes) -> availability& {
    if (!availability_cache.contains(rec)) {
        const auto known = available_recipes.contains(*rec);
        availability_cache.emplace(rec, availability(crafter, rec, 1, known));
    }
    return availability_cache.at(rec);
}

auto update_nested_can_craft(
    Character& crafter, const recipe& rec,
    std::unordered_map<const recipe*, availability>& availability_cache,
    std::unordered_map<recipe_id, bool>& nested_can_craft_cache,
    std::unordered_set<recipe_id>& visiting, const recipe_subset& available_recipes,
    bool show_unavailable) -> bool {
    if (!rec.is_nested()) { return availability_cache.at(&rec).can_craft; }

    const auto nested_cache_it = nested_can_craft_cache.find(rec.ident());
    if (nested_cache_it != nested_can_craft_cache.end()) { return nested_cache_it->second; }

    if (!visiting.insert(rec.ident()).second) { return false; }

    const auto can_craft =
        std::ranges::any_of(rec.nested_category_data, [&](const recipe_id& nested_id) {
            const auto* nested_rec = &nested_id.obj();
            auto& nested_avail =
                ensure_availability(crafter, nested_rec, availability_cache, available_recipes);
            if (nested_rec->is_nested()) {
                nested_avail.can_craft = update_nested_can_craft(
                    crafter, *nested_rec, availability_cache, nested_can_craft_cache, visiting,
                    available_recipes, show_unavailable);
            }
            return nested_avail.can_craft;
        });

    visiting.erase(rec.ident());
    nested_can_craft_cache.emplace(rec.ident(), can_craft);
    return can_craft;
}

struct craft_result_hook_options {
    Character& crafter;
    const recipe& rec;
    item& result;
    int batch_size;
};

struct expanded_list_options {
    std::unordered_map<const recipe*, availability>& availability_cache;
    std::unordered_map<recipe_id, bool>& nested_can_craft_cache;
    std::unordered_set<recipe_id>& visiting_nested;
    const recipe_subset& available_recipes;
    Character& crafter;
    bool unread_recipes_first = false;
    bool highlight_unread_recipes = false;
    bool show_unavailable = false;
    bool show_hidden = false;
    const recipe_subset* matches = nullptr;
};

auto apply_craft_result_hooks(const craft_result_hook_options& opts) -> void {
    auto& food_contained =
        (opts.result.is_container() && !opts.result.contents.empty())
            ? opts.result.contents.back()
            : opts.result;
    cata::run_hooks("on_craft_result", [&](auto& params) {
        params["crafter"] = &opts.crafter;
        params["item"] = &food_contained;
        params["recipe"] = &opts.rec;
        params["batch_size"] = opts.batch_size;
        params["hot_result"] = opts.rec.hot_result();
        params["dehydrated_result"] = opts.rec.dehydrate_result();
        params["crafting_menu"] = true;
    });
}

void add_recipe_branch(
    catalogue::tree& tree, std::vector<const recipe*>& recipes, const recipe* recp,
    const std::string& path, int parent, std::unordered_set<recipe_id>& ancestors,
    const expanded_list_options& opts) {
    auto& availability_cache = opts.availability_cache;
    const std::string id = path + "/recipe/" + recp->ident().str();
    const int entry = recipes.size();
    if (!recp->is_nested()) {
        if (opts.matches && !opts.matches->contains(*recp)) { return; }
        recipes.push_back(recp);
        tree.add_entry(id, entry, parent);
        return;
    }
    if (!ancestors.insert(recp->ident()).second) { return; }
    recipes.push_back(recp);
    const int group = tree.add_group(id, recp->result_name(), parent, entry);

    auto children = std::vector<const recipe*>();
    std::ranges::for_each(recp->nested_category_data, [&](const recipe_id& nested_id) {
        const auto* nested_rec = &nested_id.obj();
        if (nested_rec->obsolete
            || (!opts.show_hidden && uistate.hidden_recipes.contains(nested_id))
            || (!nested_rec->is_nested() && !opts.show_unavailable
                && !opts.available_recipes.contains(*nested_rec))) {
            return;
        }
        auto& avail = ensure_availability(
            opts.crafter, nested_rec, availability_cache, opts.available_recipes);
        if (nested_rec->is_nested()) {
            avail.can_craft = update_nested_can_craft(
                opts.crafter, *nested_rec, availability_cache, opts.nested_can_craft_cache,
                opts.visiting_nested, opts.available_recipes, opts.show_unavailable);
        }
        children.push_back(nested_rec);
    });

    std::ranges::stable_sort(
        children,
        [&availability_cache, &crafter = opts.crafter,
         unread_recipes_first = opts.unread_recipes_first,
         highlight_unread_recipes =
             opts.highlight_unread_recipes](const recipe* const a, const recipe* const b) {
            if (highlight_unread_recipes && unread_recipes_first) {
                const auto a_read = uistate.read_recipes.count(a->ident());
                const auto b_read = uistate.read_recipes.count(b->ident());
                if (a_read != b_read) { return !a_read; }
            }
            const auto can_craft_a = availability_cache.at(a).can_craft;
            const auto can_craft_b = availability_cache.at(b).can_craft;
            if (can_craft_a != can_craft_b) { return can_craft_a; }
            if (b->difficulty != a->difficulty) { return b->difficulty < a->difficulty; }
            const auto a_name = a->result_name();
            const auto b_name = b->result_name();
            if (a_name != b_name) { return localized_compare(a_name, b_name); }
            return crafter.expected_time_to_craft(*b) < crafter.expected_time_to_craft(*a);
        });

    std::ranges::for_each(children, [&](const recipe* child) {
        add_recipe_branch(tree, recipes, child, id, group, ancestors, opts);
    });
    ancestors.erase(recp->ident());
}
} // namespace

static std::vector<std::string> recipe_info(
    const recipe& recp, const availability& avail, Character& crafter, bool show_unavailable,
    const std::string& qry_comps, int batch_size, int fold_width, bool show_alternatives) {
    std::ostringstream oss;
    oss << colorize(recp.result_name(), c_white) << "\n\n";
    const auto speed = crafting_speed_multiplier(crafter, recp, false);
    if (!avail.known) {
        oss << colorize(_("Recipe not known"), c_light_red);
    } else if (lighting_crafting_speed_multiplier(crafter, recp) <= 0.0f) {
        oss << colorize(_("Too dark to craft"), c_light_red);
    } else if (speed <= 0.0f) {
        oss << colorize(_("Morale is too low to craft"), c_light_red);
    } else {
        oss << (avail.can_craft ? colorize(_("Can craft"), c_green)
                                : colorize(_("Not currently craftable"), c_light_red));
    }
    oss << "\n\n";
    const bool primary_skill = !recp.skill_used.is_null() && recp.difficulty > 0;
    if (primary_skill || !recp.required_skills.empty()) {
        oss << colorize(_("Required skills"), c_white) << "\n";
        const auto skill_line = [&](const skill_id& skill, int needed) {
            oss << "  "
                << catalogue::
                       skill_requirement(skill->name(), crafter.get_skill_level(skill), needed)
                << "\n";
        };
        if (primary_skill) { skill_line(recp.skill_used, recp.difficulty); }
        for (const auto& [skill, needed] : recp.required_skills) { skill_line(skill, needed); }
        oss << "\n";
    }
    const int expected_turns =
        crafter.expected_time_to_craft(recp, batch_size) / to_moves<int>(1_turns);
    oss << string_format(_("Time: %s\n"), to_string(time_duration::from_turns(expected_turns)));
    const int makes = recp.makes_amount();
    if (makes > 1 || batch_size > 1) { oss << string_format(_("Makes: %d\n"), makes * batch_size); }
    if (const auto savings = recp.batch_savings_string(); !savings.empty()) {
        oss << string_format(_("Batch time savings: %s\n"), savings);
    }

    {
        const auto verbose_multipliers = get_option<bool>("VERBOSE_CRAFTING_SPEED_MODIFIERS");
        auto multiplier_color = [&](int percent) -> std::string {
            if (percent > 100) { return "green"; }
            if (percent < 100) { return "red"; }
            return verbose_multipliers ? "cyan" : "light_gray";
        };
        auto format_multiplier = [&](const std::string& label, float multiplier) -> std::string {
            const auto percent = static_cast<int>(multiplier * 100);
            return string_format(
                _("> %1$s: <color_%2$s>%3$d%%</color>\n"), label, multiplier_color(percent),
                percent);
        };

        const auto craft_preview = recp.create_result();
        const auto best_bench = find_best_bench(crafter, *craft_preview);
        const auto bench_mult = workbench_crafting_speed_multiplier(*craft_preview, best_bench);
        const auto tools_mult = crafting_tools_speed_multiplier(crafter, recp);
        const auto light_mult = lighting_crafting_speed_multiplier(crafter, recp);
        const auto morale_mult = morale_crafting_speed_multiplier(crafter, recp);
        const auto mutation_mult = crafter.mutation_value("crafting_speed_modifier");
        const auto game_opt_mult =
            get_option<int>("CRAFTING_SPEED_MULT") == 0
                ? 9999
                : 100.0f / get_option<int>("CRAFTING_SPEED_MULT");
        const auto assistants = crafter.available_assistant_count(recp);
        const auto base_total_moves = std::max(1, recp.batch_time(batch_size, 1.0f, 0));
        const auto assist_total_moves = std::max(1, recp.batch_time(batch_size, 1.0f, assistants));
        const auto assist_mult =
            static_cast<float>(base_total_moves) / static_cast<float>(assist_total_moves);
        auto total_mult_without_enchant =
            bench_mult * assist_mult * tools_mult * light_mult * morale_mult * mutation_mult
            * game_opt_mult;

        const auto enchant_mult_add = crafter.bonus_from_enchantments(
            total_mult_without_enchant, enchantment_value_id("CRAFTING_SPEED"));

        const auto total_mult = total_mult_without_enchant + enchant_mult_add;

        const auto enchant_mult =
            total_mult_without_enchant == 0.0f ? 1.0f : total_mult / total_mult_without_enchant;

        const std::array<std::pair<std::string, float>, 9> multipliers = {
            {{_("Total"), total_mult},
             {_("Workbench"), bench_mult},
             {_("Assistants"), assist_mult},
             {_("Tools"), tools_mult},
             {_("Light"), light_mult},
             {_("Morale"), morale_mult},
             {_("Traits"), mutation_mult},
             {_("Misc"), enchant_mult},
             {_("Game option"), game_opt_mult}}};

        auto multiplier_lines = std::vector<std::string>();
        const auto total_percent = static_cast<int>(total_mult * 100);
        std::ranges::for_each(multipliers, [&](const auto& entry) {
            if (entry.first == _("Total")) { return; }
            const auto percent = static_cast<int>(entry.second * 100);
            if (percent == 100 && !verbose_multipliers) { return; }
            multiplier_lines.push_back(format_multiplier(entry.first, entry.second));
        });

        const auto show_total =
            verbose_multipliers || total_percent != 100 || !multiplier_lines.empty();
        if (show_total) {
            multiplier_lines
                .insert(multiplier_lines.begin(), format_multiplier(_("Total"), total_mult));
        }

        if (!multiplier_lines.empty()) {
            oss << _("Speed modifiers:\n");
            std::ranges::for_each(multiplier_lines, [&](const auto& line) { oss << line; });
        }
    }

    const inventory& crafting_inv = crafter.crafting_inventory();
    const auto* darkness =
        recp.has_flag(flag_BLIND_NO_EFFECT)           ? _("Effortless")
        : recp.has_flag(flag_BLIND_EASY)              ? _("Easy")
        : recp.has_flag(flag_BLIND_HARD)              ? _("Awkward")
        : recp.has_flag(flag_BLIND_NEARLY_IMPOSSIBLE) ? _("Very hard")
        : recp.has_flag(flag_BLIND_IMPOSSIBLE)
            ? _("Impossible")
            : nullptr;
    if (darkness) { oss << string_format(_("Crafting in the dark: %s\n"), darkness); }
    if (const int nearby = crafting_inv.count_item(recp.result()); nearby > 0) {
        oss << string_format(_("Nearby: %d\n"), nearby);
    }
    const bool can_craft_this = avail.can_craft;
    if (can_craft_this && !avail.can_craft_non_rotten) {
        oss << _("<color_red>Will use rotten ingredients</color>\n");
    }
    const bool too_complex = recp.deduped_requirements().is_too_complex();
    if (can_craft_this && too_complex) {
        oss << _(
            "Due to the complex overlapping requirements, this "
            "recipe <color_yellow>may appear to be craftable "
            "when it is not</color>.\n");
    }
    if (!can_craft_this && avail.apparently_craftable && avail.known && !recp.is_nested()) {
        oss << _(
            "<color_red>Cannot be crafted because the same item is needed "
            "for multiple components</color>\n");
    }
    std::vector<std::string> result = foldstring(oss.str(), fold_width);
    result.emplace_back();
    const auto& req = recp.simple_requirements();
    req.can_make_with_inventory(
        crafting_inv, recp.get_component_filter(), batch_size, cost_adjustment::start_only);
    catalogue::append_tools(result, fold_width, req, batch_size, show_alternatives);
    catalogue::append_components(
        result, fold_width, req, _("Components"), batch_size, qry_comps, show_alternatives);

    oss = std::ostringstream();
    if (recp.has_byproducts()) {
        oss << colorize(_("Byproducts"), c_white) << "\n";
        for (const std::pair<const itype_id, int>& bp : recp.byproducts) {
            const itype* t = &*bp.first;
            int amount = bp.second * batch_size;
            if (t->count_by_charges()) {
                amount *= t->charges_default();
                oss << string_format("> %s (%d)\n", t->nname(1), amount);
            } else {
                oss << string_format(
                    "> %d %s\n", amount, t->nname(static_cast<unsigned int>(amount)));
            }
        }
    }

    if (!crafter.knows_recipe(&recp)) {
        oss << _("Recipe not memorized yet\n");
        const std::set<itype_id> books_with_recipe =
            show_unavailable
                ? crafting::get_books_for_recipe(&recp)
                : crafting::get_books_for_recipe(crafter, crafting_inv, &recp);
        const std::string enumerated_books = enumerate_as_string(
            books_with_recipe.begin(), books_with_recipe.end(),
            [](const itype_id& type_id) { return item::nname(type_id); });
        if (books_with_recipe.size() != 0) {
            oss << string_format(_("Written in: %s\n"), enumerated_books);
        }
        if (!recp.autolearn_requirements.empty()) {
            oss << _("Autolearn when all are met:\n");
            for (const auto& [skill, level] : recp.autolearn_requirements) {
                oss << string_format(_("  Skill %s at level %s\n"), skill->name(), level);
            }
        }
    }
    std::vector<std::string> tmp = foldstring(oss.str(), fold_width);
    result.insert(result.end(), tmp.begin(), tmp.end());
    while (!result.empty() && result.back().empty()) { result.pop_back(); }

    return result;
}

static input_context make_crafting_context(bool highlight_unread_recipes) {
    input_context ctxt("CRAFTING");
    ctxt.register_updown();
    ctxt.register_leftright();
    ctxt.register_action("QUIT");
    ctxt.register_action("CONFIRM");
    ctxt.register_action("SCROLL_RECIPE_INFO_UP");
    ctxt.register_action("SCROLL_RECIPE_INFO_DOWN");
    ctxt.register_action("SCROLL_CRAFT_RESULT_UP");
    ctxt.register_action("SCROLL_CRAFT_RESULT_DOWN");
    ctxt.register_action("SHOW_RECIPE_ALTERNATIVES");
    ctxt.register_action("PAGE_UP");
    ctxt.register_action("PAGE_DOWN");
    ctxt.register_action("HOME");
    ctxt.register_action("END");
    ctxt.register_action("CHOOSE_RECIPE_VIEW", to_translation("Recipe views"));
    ctxt.register_action("FILTER");
    ctxt.register_action("RESET_FILTER");
    ctxt.register_action("TOGGLE_FAVORITE");
    ctxt.register_action("HELP_RECIPE");
    ctxt.register_action("HELP_KEYBINDINGS");
    ctxt.register_action("CYCLE_BATCH");
    ctxt.register_action("RELATED_RECIPES");
    ctxt.register_action("HIDE_SHOW_RECIPE");
    ctxt.register_action("COMPARE");
    ctxt.register_action("TOGGLE_UNAVAILABLE");
    ctxt.register_action("ASSIGN_NPC_CRAFT", to_translation("Assign nearest NPC to craft"));
    if (highlight_unread_recipes) {
        ctxt.register_action("TOGGLE_RECIPE_UNREAD");
        ctxt.register_action("MARK_ALL_RECIPES_READ");
        ctxt.register_action("TOGGLE_UNREAD_RECIPES_FIRST");
    }
    return ctxt;
}

const recipe* select_crafting_recipe(int& batch_size_out, Character& crafter) {
    bool show_alternatives = false;
    static bool show_unavailable = true;
    struct {
        const recipe* recp = nullptr;
        std::string qry_comps;
        int batch_size;
        int fold_width;
        bool show_unavailable;
        bool show_alternatives;
        std::vector<std::string> text;
    } recipe_info_cache;
    int recipe_info_scroll = 0;

    const auto cached_recipe_info =
        [&](const recipe& recp, const availability& avail, bool show_unavailable,
            const std::string& qry_comps, int batch_size, int fold_width)
        -> const std::vector<std::string>& {
        if (recipe_info_cache.recp != &recp || recipe_info_cache.qry_comps != qry_comps
            || recipe_info_cache.batch_size != batch_size
            || recipe_info_cache.fold_width != fold_width
            || recipe_info_cache.show_unavailable != show_unavailable
            || recipe_info_cache.show_alternatives != show_alternatives) {
            recipe_info_cache.recp = &recp;
            recipe_info_cache.qry_comps = qry_comps;
            recipe_info_cache.batch_size = batch_size;
            recipe_info_cache.fold_width = fold_width;
            recipe_info_cache.show_unavailable = show_unavailable;
            recipe_info_cache.show_alternatives = show_alternatives;
            recipe_info_cache.text = recipe_info(
                recp, avail, crafter, show_unavailable, qry_comps, batch_size, fold_width,
                show_alternatives);
        }
        return recipe_info_cache.text;
    };

    struct {
        const recipe* last_recipe = nullptr;
        int batch_size = 0;
        detached_ptr<item> dummy;
    } item_info_cache;
    int item_info_scroll = 0;
    int item_info_scroll_popup = 0;

    const auto item_info_data_from_recipe =
        [&](const recipe* rec, const int count, int& scroll_pos, bool preview = false) {
            if (item_info_cache.last_recipe != rec || item_info_cache.batch_size != count) {
                item_info_cache.last_recipe = rec;
                item_info_cache.batch_size = count;
                item_info_cache.dummy = rec->create_result();
                item_info_cache.dummy->set_var("recipe_exemplar", rec->ident().str());
                apply_craft_result_hooks(
                    {.crafter = crafter,
                     .rec = *rec,
                     .result = *item_info_cache.dummy,
                     .batch_size = count});
                item_info_scroll = 0;
                item_info_scroll_popup = 0;
            }
            static const iteminfo_query description(
                std::vector<iteminfo_parts>{iteminfo_parts::DESCRIPTION});
            static const iteminfo_query statistics([] {
                iteminfo_query_base parts;
                parts.set();
                for (const auto part :
                     {iteminfo_parts::DESCRIPTION, iteminfo_parts::BASE_CATEGORY,
                      iteminfo_parts::BASE_MOD_SRC, iteminfo_parts::BASE_ID,
                      iteminfo_parts::BASE_DEBUG, iteminfo_parts::WEAPON_CATEGORY,
                      iteminfo_parts::BASE_MATERIAL, iteminfo_parts::BASE_PRICE,
                      iteminfo_parts::BASE_BARTER, iteminfo_parts::BASE_THROW}) {
                    parts.reset(static_cast<size_t>(part));
                }
                return parts;
            }());
            std::vector<iteminfo> info;
            if (preview) {
                info =
                    item_info_cache.dummy->info(description, count, temperature_flag::TEMP_NORMAL);
                auto stats =
                    item_info_cache.dummy->info(statistics, count, temperature_flag::TEMP_NORMAL);
                info.insert(info.end(), stats.begin(), stats.end());
            } else {
                info = item_info_cache.dummy->info(count);
            }
            item_info_data
                data(item_info_cache.dummy->tname(count), item_info_cache.dummy->type_name(count),
                     info, {}, scroll_pos);
            return data;
        };

    // Refresh category names after loading updated recipe data.
    translate_all();

    const int headHeight = 4;

    int width = 0;
    int dataLines = 0;
    int dataHeight = 0;
    int list_width = 0;
    int result_x = 0;
    int item_info_width = 0;
    const bool highlight_unread_recipes = get_option<bool>("HIGHLIGHT_UNREAD_RECIPES");
    const bool enable_nested_categories = get_option<bool>("ENABLE_NESTED_CATEGORIES");

    input_context ctxt = make_crafting_context(highlight_unread_recipes);

    catacurses::window w_head;
    catacurses::window w_data;
    catacurses::window w_iteminfo;
    int footer_rows = 0;
    const auto footer = [&](const translation& confirm, bool leaf) {
        std::vector<action_hint> hints;
        if (!confirm.empty()) { hints.push_back({"CONFIRM", confirm}); }
        hints.push_back({"FILTER", to_translation("Search")});
        hints.push_back({"CHOOSE_RECIPE_VIEW", to_translation("Views")});
        if (leaf) {
            hints.push_back({"TOGGLE_FAVORITE", to_translation("Favorite")});
            hints.push_back({"CYCLE_BATCH", to_translation("Batch")});
            hints.push_back({"HELP_RECIPE", to_translation("Inspect")});
            hints.push_back({"SHOW_RECIPE_ALTERNATIVES", to_translation("Alternatives")});
        }
        hints.push_back(
            {"TOGGLE_UNAVAILABLE",
             show_unavailable ? to_translation("Known only") : to_translation("Show unknown")});
        hints.push_back({"HELP_KEYBINDINGS", to_translation("Help")});
        return format_action_hints(ctxt, hints, width - 4);
    };
    ui_adaptor ui;
    ui.on_screen_resize([&](ui_adaptor& ui) {
        width = std::min(TERMX, FULL_SCREEN_WIDTH * 2);
        const int wStart = (TERMX - width) / 2;
        footer_rows = std::max(
            {footer(to_translation("Craft"), true).size(),
             footer(to_translation("Expand"), false).size(),
             footer(to_translation("Collapse"), false).size()});
        dataHeight = TERMY - headHeight;
        dataLines = dataHeight - footer_rows - 2;
        const bool show_result = width >= FULL_SCREEN_WIDTH;
        list_width = width * (show_result ? 30 : 42) / 100;
        result_x = show_result ? list_width + (width - list_width) / 2 : width - 1;
        item_info_width = width - result_x - 2;

        w_head = catacurses::newwin(headHeight, width, point(wStart, 0));
        w_data = catacurses::newwin(dataHeight, width, point(wStart, headHeight));

        if (show_result) {
            w_iteminfo = catacurses::
                newwin(dataLines, item_info_width, point(wStart + result_x + 1, headHeight));
        } else {
            w_iteminfo = {};
        }

        ui.position(point(wStart, 0), point(width, TERMY));
    });
    ui.mark_resize();

    enum recipe_view { all, favorites, recent, hidden, nested };
    const std::array<std::string, 5> views =
        {_("All recipes"), _("Favorites"), _("Recent"), _("Hidden"), _("Recipe groups")};
    static recipe_view view = all;
    static std::array<catalogue::browsing_state, 5> browsing;
    catalogue::tree tree;
    std::set<std::string> search_collapsed;
    std::string previous_filter;
    std::string preferred_focus;
    std::string batch_origin;
    std::vector<const recipe*> current;
    std::vector<availability> available;
    int line = -1;
    bool unread_recipes_first = false;
    bool user_moved_line = false;
    bool recalc = true;
    bool done = false;
    bool batch = false;
    bool show_hidden = false;
    size_t num_hidden = 0;
    const recipe* chosen = nullptr;

    const inventory& crafting_inv = crafter.crafting_inventory();
    const std::vector<npc*> helpers = character_funcs::get_crafting_helpers(crafter);
    std::string filterstring;

    const auto is_displayable = [](const recipe& entry) {
        return !entry.obsolete && (entry || entry.is_nested());
    };
    const auto available_recipes =
        crafter.get_available_recipes(crafting_inv, &helpers, is_displayable);
    std::unordered_map<const recipe*, availability> availability_cache(available_recipes.size());

    std::map<std::string, std::size_t> group_order;
    for (std::size_t i = 0; i < craft_cat_list.size(); ++i) {
        group_order.emplace(craft_cat_list[i], i);
    }
    const auto category_order = [&](const recipe& entry) {
        const auto category = group_order.find(entry.category);
        const auto subcategories = craft_subcat_list.find(entry.category);
        const auto suborder =
            subcategories == craft_subcat_list.end()
                ? 0
                : std::ranges::find(subcategories->second, entry.subcategory)
                      - subcategories->second.begin();
        return std::tuple<std::size_t, std::string, std::ptrdiff_t, std::string>(
            category == group_order.end() ? group_order.size() : category->second, entry.category,
            suborder, entry.subcategory);
    };

    const auto remove_nested_categories =
        [enable_nested_categories](std::vector<const recipe*>& recipes) {
            if (!enable_nested_categories) {
                std::erase_if(recipes, [](const recipe* recp) { return recp->is_nested(); });
            }
        };

    std::vector<const recipe*> all_recipes_flat;
    for (const auto& [id, entry] : recipe_dict) {
        if (is_displayable(entry)) { all_recipes_flat.push_back(&entry); }
    }
    const auto& all_recipes = recipe_subset({}, all_recipes_flat);

    int recipe_scroll_window_min = 0;
    ui.on_redraw([&](ui_adaptor& ui) {
        werase(w_head);
        draw_border(w_head);
        trim_and_print(w_head, point(2, 0), width - 4, c_white,
                       string_format(_("Crafting: %s"), batch ? _("Batch") : views[view]));
        std::string summary =
            batch ? string_format(
                        vgettext("%d batch size", "%d batch sizes", tree.count()), tree.count())
                  : string_format(vgettext("%d recipe", "%d recipes", tree.count()), tree.count());
        if (!show_hidden && !batch && num_hidden > 0 && filterstring.empty()) {
            summary += string_format(_(", %d hidden"), num_hidden);
        }
        if (!filterstring.empty() && !batch) {
            summary = string_format(_("%s matching: %s"), summary, filterstring);
        }
        trim_and_print(w_head, point(2, 1), width - 4, c_light_gray, summary);
        const auto pane_label = [&](const std::string& name, const char* up, const char* down) {
            const auto keyboard = [](const input_event& event) {
                return event.type == input_event_t::keyboard;
            };
            return string_format(
                _("%1$s (%2$s / %3$s)"), name, ctxt.get_desc(up, 1, keyboard),
                ctxt.get_desc(down, 1, keyboard));
        };
        trim_and_print(w_head, point(2, 2), list_width - 3, c_white, _("Recipes"));
        trim_and_print(
            w_head, point(list_width + 2, 2), result_x - list_width - 3, c_white,
            pane_label(_("Requirements"), "SCROLL_RECIPE_INFO_UP", "SCROLL_RECIPE_INFO_DOWN"));
        if (w_iteminfo) {
            trim_and_print(
                w_head, point(result_x + 1, 2), item_info_width - 1, c_white,
                pane_label(_("Result"), "SCROLL_CRAFT_RESULT_UP", "SCROLL_CRAFT_RESULT_DOWN"));
        }
        wnoutrefresh(w_head);

        // Clear the screen of recipe data, and draw it anew
        werase(w_data);

        const auto* focused = tree.focused();
        const bool leaf = focused && !focused->group;
        const auto confirm =
            !focused ? translation{}
            : leaf   ? to_translation("Craft")
            : focused->expanded
                ? to_translation("Collapse")
                : to_translation("Expand");
        draw_action_hints(w_data, point(2, dataLines + 1), footer(confirm, leaf), footer_rows);
        mvwhline(w_data, point(1, dataLines), LINE_OXOX, width - 2);

        // Draw borders
        for (int i = 1; i < width - 1; ++i) { // -
            mvwputch(w_data, point(i, dataHeight - 1), BORDER_COLOR, LINE_OXOX);
        }
        for (int i = 0; i < dataHeight - 1; ++i) { // |
            mvwputch(w_data, point(0, i), BORDER_COLOR, LINE_XOXO);
            mvwputch(w_data, point(width - 1, i), BORDER_COLOR, LINE_XOXO);
        }
        mvwputch(w_data, point(0, dataHeight - 1), BORDER_COLOR, LINE_XXOO);         // |_
        mvwputch(w_data, point(width - 1, dataHeight - 1), BORDER_COLOR, LINE_XOOX); // _|

        mvwvline(w_data, point(list_width, 0), LINE_XOXO, dataLines);
        if (w_iteminfo) { mvwvline(w_data, point(result_x, 0), LINE_XOXO, dataLines); }
        const int max_recipe_name_width = list_width - 3;
        tree.scroll_to_focus(recipe_scroll_window_min, dataLines);
        const int end = std::min(tree.rows(), recipe_scroll_window_min + dataLines);
        for (int y = recipe_scroll_window_min; y < end; ++y) {
            const auto& node = tree.at(y);
            const int i = node.entry;
            const point print_from(2, y - recipe_scroll_window_min);
            const bool highlight = y == tree.selected();
            if (highlight) { ui.set_cursor(w_data, print_from); }
            if (node.group) {
                trim_and_print(w_data, print_from, max_recipe_name_width,
                               highlight ? h_white : c_white, node.heading(max_recipe_name_width));
                continue;
            }
            std::string tmp_name;
            if (batch) {
                tmp_name = string_format(_("%2dx %s"), i + 1, current[i]->result_name());
            } else {
                tmp_name = node.depth > 0 ? node.prefix() : std::string{};
                if (uistate.favorite_recipes.contains(current[i]->ident())) { tmp_name += "* "; }
                tmp_name += current[i]->result_name();
            }
            const bool rcp_known = available_recipes.contains(*current[i]);
            const bool rcp_read =
                !highlight_unread_recipes || !rcp_known
                || uistate.read_recipes.count(current[i]->ident());
            const nc_color col = available[i].can_craft ? c_white : c_light_gray;
            if (!rcp_read) {
                mvwputch(w_data, print_from + point(max_recipe_name_width - 1, 0), c_light_gray,
                         '+');
            }
            trim_and_print(w_data, print_from, max_recipe_name_width - (rcp_read ? 0 : 2),
                           highlight ? hilite(col) : col, tmp_name);
        }

        const int batch_size = batch ? line + 1 : 1;
        const int xpos = list_width + 2;
        const int fold_width = result_x - xpos - 1;
        if (leaf) {
            const recipe& recp = *current[line];
            const std::string qry = trim(filterstring);
            const std::string qry_comps = qry.starts_with("c:") ? qry.substr(2) : "";
            const auto& info = cached_recipe_info(
                recp, available[line], show_unavailable, qry_comps, batch_size, fold_width);
            text_viewport::scroll(recipe_info_scroll, 0, info.size(), dataLines);
            text_viewport::
                draw(w_data, point(xpos, 0), fold_width, dataLines, info, recipe_info_scroll,
                     c_light_gray);
        } else if (focused) {
            std::string description =
                focused->label + "\n\n"
                + string_format(vgettext("%d recipe", "%d recipes", focused->count), focused->count);
            if (line >= 0) { description += "\n\n" + current[line]->description.translated(); }
            const auto lines = foldstring(description, fold_width);
            text_viewport::scroll(recipe_info_scroll, 0, lines.size(), dataLines);
            text_viewport::
                draw(w_data, point(xpos, 0), fold_width, dataLines, lines, recipe_info_scroll,
                     c_light_gray);
        } else {
            trim_and_print(
                w_data, point(2, 0), max_recipe_name_width, c_light_gray, _("No recipes match."));
        }
        scrollbar()
            .offset_x(0)
            .content_size(tree.rows())
            .viewport_pos(recipe_scroll_window_min)
            .viewport_size(dataLines)
            .scroll_to_last(false)
            .apply(w_data);
        wnoutrefresh(w_data);

        if (w_iteminfo) {
            if (!leaf) {
                werase(w_iteminfo);
                wnoutrefresh(w_iteminfo);
            } else {
                item_info_data data =
                    item_info_data_from_recipe(current[line], batch_size, item_info_scroll, true);
                data.without_getch = true;
                data.without_border = true;
                data.scrollbar_left = false;
                data.use_full_win = true;
                draw_item_info(w_iteminfo, data);
            }
        }
    });

    do {
        const auto& shown_recipes = show_unavailable ? all_recipes : available_recipes;
        if (recalc) {
            recalc = false;
            if (filterstring != previous_filter) {
                search_collapsed.clear();
                if (filterstring.empty()) { preferred_focus = browsing[view].focus; }
                previous_filter = filterstring;
            }

            show_hidden = view == hidden;
            available.clear();
            current.clear();
            tree.clear();

            if (batch) {
                for (int i = 1; i <= 50; i++) {
                    current.push_back(chosen);
                    available.emplace_back(crafter, chosen, i, available_recipes.contains(*chosen));
                    tree.add_entry("batch/" + std::to_string(i), i - 1);
                }
            } else {
                recipe_subset filtered_recipes = shown_recipes;
                if (!filterstring.empty()) {
                    auto qry = trim(filterstring);
                    size_t qry_begin = 0;
                    size_t qry_end = 0;
                    do {
                        // Find next ','
                        qry_end = qry.find_first_of(',', qry_begin);
                        auto qry_filter_str = trim(qry.substr(qry_begin, qry_end - qry_begin));
                        qry_begin = qry_end + 1;

                        // If true, we search recipes that match the condition, otherwise we search
                        // recipes that do not match
                        bool mode = true;
                        if (!qry_filter_str.empty() && qry_filter_str[0] == '-') {
                            mode = false;
                            qry_filter_str.erase(0, 1);
                        }

                        // prefix THEN OPTIONAL (:string_to_search) THEN OPTIONAL (><=number); {1,9}
                        // guarantees the number won't overflow int
                        const std::regex filter_pattern(
                            R"(([a-zA-Z]{1,3})(?::(.+?))?(?:(>|>=|<|<=|=)(\d{1,9}))?)");

                        std::smatch filter_match;
                        std::regex_match(qry_filter_str, filter_match, filter_pattern);

                        // If we didn't match the pattern or if we have no string and no number,
                        // it's a name search
                        if (filter_match.empty()
                            || (!filter_match[2].matched && !filter_match[4].matched)) {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::name, qry_filter_str, nullptr, mode);
                            continue;
                        }

                        const std::string prefix = filter_match[1];
                        const std::string txt = filter_match[2];
                        std::function<bool(int)> cond;
                        std::function<bool(int)>* condPtr = nullptr;
                        if (filter_match[3].matched) {
                            const std::string op = filter_match[3];
                            const int num = std::stoi(filter_match[4]);

                            if (op == "=") {
                                cond = [num](int i) { return i == num; };
                            } else if (op == ">") {
                                cond = [num](int i) { return i > num; };
                            } else if (op == ">=") {
                                cond = [num](int i) { return i >= num; };
                            } else if (op == "<") {
                                cond = [num](int i) { return i < num; };
                            } else if (op == "<=") {
                                cond = [num](int i) { return i <= num; };
                            }
                            condPtr = &cond;
                        }

                        if (prefix == "t") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::tool, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "c") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::component, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "Q") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::quality, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "s") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::skill, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "p") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::primary_skill, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "r") {
                            if (!query_is_yes(txt)) { mode = !mode; }
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::reversible, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "m") {
                            auto& learned = crafter.get_learned_recipes();
                            recipe_subset temp_subset;
                            if (query_is_yes(txt) == mode) {
                                temp_subset = shown_recipes.intersection(learned);
                            } else {
                                temp_subset = shown_recipes.difference(learned);
                            }
                            filtered_recipes = filtered_recipes.intersection(temp_subset);
                            break;
                        } else if (prefix == "q") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::quality_result, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "b") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::byproduct, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "dt") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::damage_total, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "db") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::damage_bash, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "dc") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::damage_cut, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "dp") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::damage_pierce, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "pb") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::protection_bash, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "pc") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::protection_cut, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "pbl") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::protection_ballistic, txt, condPtr,
                                mode);
                            continue;
                        } else if (prefix == "pa") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::protection_acid, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "pf") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::protection_fire, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "pe") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::protection_env, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "w") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::warmth, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "st") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::storage, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "en") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::encumbrance, txt, condPtr, mode);
                            continue;
                        } else if (prefix == "d") {
                            filtered_recipes = filtered_recipes.reduce(
                                recipe_subset::search_type::description_result, txt, condPtr, mode);
                            continue;
                        }

                    } while (qry_end != std::string::npos);
                }

                std::vector<const recipe*> picking;
                if (view == favorites) {
                    picking = shown_recipes.favorite();
                } else if (view == recent) {
                    picking = shown_recipes.recent();
                } else if (show_hidden) {
                    picking = shown_recipes.hidden();
                } else if (view == nested) {
                    picking = shown_recipes.nested();
                } else {
                    picking.assign(shown_recipes.begin(), shown_recipes.end());
                }

                remove_nested_categories(picking);
                const auto unfiltered_count = picking.size();
                std::erase_if(picking, [&](const recipe* recp) {
                    return show_hidden != uistate.hidden_recipes.contains(recp->ident());
                });
                num_hidden = unfiltered_count - picking.size();

                if (enable_nested_categories && view != recent) {
                    auto nested_child_ids = std::unordered_set<recipe_id>();
                    std::ranges::for_each(picking, [&](const recipe* recp) {
                        if (recp->is_nested()) {
                            nested_child_ids
                                .insert(recp->nested_category_data.begin(),
                                        recp->nested_category_data.end());
                        }
                    });
                    std::erase_if(picking, [&](const recipe* recp) {
                        return !recp->is_nested() && nested_child_ids.contains(recp->ident());
                    });
                }

                // cache recipe availability on first display
                for (const recipe* e : picking) {
                    if (!availability_cache.contains(e)) {
                        availability_cache.emplace(
                            e, availability(crafter, e, 1, available_recipes.contains(*e)));
                    }
                }

                auto nested_can_craft_cache = std::unordered_map<recipe_id, bool>();
                auto visiting_nested = std::unordered_set<recipe_id>();
                std::ranges::for_each(picking, [&](const recipe* recp) {
                    if (recp->is_nested()) {
                        auto& nested_avail = availability_cache.at(recp);
                        nested_avail.can_craft = update_nested_can_craft(
                            crafter, *recp, availability_cache, nested_can_craft_cache,
                            visiting_nested, available_recipes, show_unavailable);
                    }
                });

                const auto sort_siblings = [&](std::vector<const recipe*>& siblings) {
                    std::ranges::stable_sort(
                        siblings,
                        [&crafter, &availability_cache, &available_recipes, unread_recipes_first,
                         highlight_unread_recipes](const recipe* const a, const recipe* const b) {
                            if (highlight_unread_recipes && unread_recipes_first) {
                                const bool a_known = available_recipes.contains(*a);
                                const bool b_known = available_recipes.contains(*b);
                                const bool a_read =
                                    !a_known || uistate.read_recipes.count(a->ident());
                                const bool b_read =
                                    !b_known || uistate.read_recipes.count(b->ident());
                                if (a_read != b_read) { return !a_read; }
                            }
                            const bool can_craft_a = availability_cache.at(a).can_craft;
                            const bool can_craft_b = availability_cache.at(b).can_craft;
                            if (can_craft_a != can_craft_b) { return can_craft_a; }
                            if (b->difficulty != a->difficulty) {
                                return b->difficulty < a->difficulty;
                            }
                            const std::string a_name = a->result_name();
                            const std::string b_name = b->result_name();
                            if (a_name != b_name) { return localized_compare(a_name, b_name); }
                            return crafter.expected_time_to_craft(*b)
                                 < crafter.expected_time_to_craft(*a);
                        });
                };

                auto expand_opts = expanded_list_options{
                    .availability_cache = availability_cache,
                    .nested_can_craft_cache = nested_can_craft_cache,
                    .visiting_nested = visiting_nested,
                    .available_recipes = available_recipes,
                    .crafter = crafter,
                    .unread_recipes_first = unread_recipes_first,
                    .highlight_unread_recipes = highlight_unread_recipes,
                    .show_unavailable = show_unavailable,
                    .show_hidden = show_hidden,
                    .matches = filterstring.empty() ? nullptr : &filtered_recipes};
                std::unordered_set<recipe_id> ancestors;
                const auto append = [&](const auto& recipes, const std::string& path, int parent) {
                    for (const recipe* recp : recipes) {
                        add_recipe_branch(tree, current, recp, path, parent, ancestors, expand_opts);
                    }
                };
                if (view == recent) {
                    append(picking, "", -1);
                } else {
                    std::map<decltype(category_order(std::declval<const recipe&>())),
                             std::vector<const recipe*>>
                        groups;
                    for (const recipe* recp : picking) {
                        groups[category_order(*recp)].push_back(recp);
                    }
                    const auto label = [](const std::string& id) {
                        const auto found = normalized_names.find(id);
                        return found == normalized_names.end() ? id : found->second;
                    };
                    for (auto& [key, recipes] : groups) {
                        const auto& category = std::get<1>(key);
                        const auto& subcategory = std::get<3>(key);
                        std::string path = "category/" + category;
                        int parent = tree.add_group(
                            path, category.empty() ? _("Other recipes") : label(category));
                        if (!subcategory.empty() && subcategory != "CSC_ALL") {
                            path += "/subcategory/" + subcategory;
                            parent = tree.add_group(path, label(subcategory), parent);
                        }
                        sort_siblings(recipes);
                        append(recipes, path, parent);
                    }
                }

                available.reserve(current.size());
                std::ranges::transform(current, std::back_inserter(available), [&](const recipe* e) {
                    return availability_cache.at(e);
                });
            }

            auto& state = browsing[view];
            if (!batch && filterstring.empty()) {
                tree.open_initial(state, [&](int index) {
                    return available_recipes.contains(*current[index]);
                });
                if (preferred_focus.empty()) { preferred_focus = state.focus; }
            }
            const auto is_expanded = [&](const catalogue::tree::node& node) {
                if (!filterstring.empty()) { return !search_collapsed.contains(node.id); }
                return state.expanded.contains(node.id)
                    || (node.entry >= 0
                        && uistate.expanded_recipes.contains(current[node.entry]->ident()));
            };
            tree.refresh(preferred_focus, is_expanded, [&](int index) {
                return batch ? std::to_string(index) : current[index]->ident().str();
            });
        }

        const auto focused_id = tree.focus_id();
        if (preferred_focus != focused_id) {
            recipe_info_scroll = item_info_scroll = item_info_scroll_popup = 0;
        }
        preferred_focus = focused_id;
        if (!batch && filterstring.empty() && !focused_id.empty()) {
            browsing[view].focus = focused_id;
        }
        line = tree.focused() ? tree.focused()->entry : -1;
        const bool leaf = line >= 0 && !tree.focused()->group;
        if (highlight_unread_recipes && leaf && user_moved_line) {
            // Only automatically mark as read when moving cursor by one line.
            if (available_recipes.contains(*current[line])) {
                uistate.read_recipes.insert(current[line]->ident());
            }
            user_moved_line = false;
        }

        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if (tree.navigate(action, dataLines, [&](const catalogue::tree::node& node) {
                if (!filterstring.empty()) {
                    if (node.expanded) {
                        search_collapsed.insert(node.id);
                    } else {
                        search_collapsed.erase(node.id);
                    }
                } else if (node.entry >= 0) {
                    const auto id = current[node.entry]->ident();
                    browsing[view].expanded.erase(node.id);
                    if (node.expanded) {
                        uistate.expanded_recipes.erase(id);
                    } else {
                        uistate.expanded_recipes.insert(id);
                    }
                } else if (node.expanded) {
                    browsing[view].expanded.erase(node.id);
                } else {
                    browsing[view].expanded.insert(node.id);
                }
                recalc = true;
            })) {
            user_moved_line = action == "UP" || action == "DOWN";
        } else if (action == "SCROLL_RECIPE_INFO_UP") {
            recipe_info_scroll -= dataLines;
        } else if (action == "SCROLL_RECIPE_INFO_DOWN") {
            recipe_info_scroll += dataLines;
        } else if (action == "SCROLL_CRAFT_RESULT_UP" && w_iteminfo && leaf) {
            item_info_scroll -= dataLines;
        } else if (action == "SCROLL_CRAFT_RESULT_DOWN" && w_iteminfo && leaf) {
            item_info_scroll += dataLines;
        } else if (action == "SHOW_RECIPE_ALTERNATIVES" && leaf) {
            show_alternatives = !show_alternatives;
            recipe_info_scroll = 0;
        } else if (action == "CHOOSE_RECIPE_VIEW") {
            uilist choices;
            choices.title = _("Recipe views");
            for (int i = 0; i < static_cast<int>(views.size()); ++i) {
                if (i != nested || enable_nested_categories) {
                    choices.addentry(i, true, 0, views[i]);
                }
            }
            choices.selected = view;
            choices.query();
            if (choices.ret >= 0) {
                view = static_cast<recipe_view>(choices.ret);
                filterstring.clear();
                batch = false;
                preferred_focus = browsing[view].focus;
                recalc = true;
            }
        } else if (action == "CONFIRM") {
            if (!leaf || !available[line].can_craft) {
                popup(_("You can't do that!  Press [<color_yellow>ESC</color>]!"));
            } else if (!crafter.check_eligible_containers_for_crafting(
                           *current[line], (batch) ? line + 1 : 1)) {
                // popup is already inside check
            } else {
                chosen = current[line];
                batch_size_out = (batch) ? line + 1 : 1;
                done = true;
                if (highlight_unread_recipes && available_recipes.contains(*chosen)) {
                    uistate.read_recipes.insert(chosen->ident());
                }
            }
        } else if (action == "ASSIGN_NPC_CRAFT") {
            if (!leaf) {
                popup(_("Select a craftable recipe first."));
            } else {
                const recipe* rec = current[line];
                const int bs = (batch) ? line + 1 : 1;
                std::vector<npc*> nearby = get_npcs_if([&](const npc& guy) {
                    return !guy.in_sleep_state() && guy.is_obeying(crafter)
                        && (!guy.activity || guy.activity->is_null())
                        && rl_dist(guy.bub_pos(), crafter.bub_pos()) <= PICKUP_RANGE
                        && get_map()
                               .clear_path(crafter.bub_pos(), guy.bub_pos(), PICKUP_RANGE, 1, 100);
                });
                std::vector<npc*> candidates;
                bool any_knows = false;
                for (npc* guy : nearby) {
                    if (!guy->knows_recipe(rec)) { continue; }
                    any_knows = true;
                    if (guy->can_make(rec, bs)) { candidates.push_back(guy); }
                }
                if (candidates.empty()) {
                    if (nearby.empty()) {
                        popup(_("No NPC available to craft that nearby."));
                    } else if (!any_knows) {
                        popup(_("No nearby NPC knows how to craft that."));
                    } else {
                        popup(_("No nearby NPC has the necessary components to craft that."));
                    }
                } else {
                    std::sort(candidates.begin(), candidates.end(), [&](const npc* a, const npc* b) {
                        return rl_dist(a->bub_pos(), crafter.bub_pos())
                             < rl_dist(b->bub_pos(), crafter.bub_pos());
                    });
                    npc* target = nullptr;
                    if (candidates.size() == 1) {
                        target = candidates.front();
                    } else {
                        uilist menu;
                        menu.text = _("Assign craft to which NPC?");
                        for (size_t i = 0; i < candidates.size(); i++) {
                            menu.addentry(static_cast<int>(i), true, MENU_AUTOASSIGN,
                                          candidates[i]->get_name());
                        }
                        menu.addentry(static_cast<int>(candidates.size()), true, MENU_AUTOASSIGN,
                                      _("Cancel"));
                        menu.query();
                        if (menu.ret >= 0 && menu.ret < static_cast<int>(candidates.size())) {
                            target = candidates[menu.ret];
                        }
                    }
                    if (target != nullptr) {
                        target->make_craft(rec->ident(), bs, target->bub_pos());
                        add_msg(m_good, _("%s starts crafting %s."), target->get_name(),
                                rec->result_name());
                        chosen = nullptr;
                        done = true;
                    }
                }
            }
        } else if (action == "HELP_RECIPE") {
            if (!leaf) { continue; }
            item_info_data data =
                item_info_data_from_recipe(current[line], 1, item_info_scroll_popup);
            data.handle_scrolling = true;
            draw_item_info(
                []() -> catacurses::window {
                    const int width = std::min(TERMX, FULL_SCREEN_WIDTH);
                    const int height = std::min(TERMY, FULL_SCREEN_HEIGHT);
                    return catacurses::
                        newwin(height, width, point((TERMX - width) / 2, (TERMY - height) / 2));
                },
                data);

        } else if (action == "COMPARE") {
            if (!leaf) { continue; }
            auto crafted_item = current[line]->create_result();
            crafted_item->set_var("recipe_exemplar", current[line]->ident().str());
            const auto compare_batch_size = batch ? line + 1 : 1;
            apply_craft_result_hooks(
                {.crafter = crafter,
                 .rec = *current[line],
                 .result = *crafted_item,
                 .batch_size = compare_batch_size});
            item* selected = game_menus::inv::titled_menu(
                get_avatar(), _("Compare to which item?"), _("Your inventory is empty."));
            if (selected != nullptr) { game_menus::inv::compare(*selected, *crafted_item); }
            recalc = true;
        } else if (action == "FILTER") {
            struct SearchPrefix {
                std::string key;
                std::string sep;
                std::string example;
                std::string description;
            };
            std::vector<SearchPrefix> prefixes = {
                {"", "", _("shirt"), _("<color_cyan>name</color> of resulting item")},
                {"t", ":", _("hotplate"), _("<color_cyan>tool</color> required to craft")},
                {"c", ":", _("plank"), _("<color_cyan>component</color> required to craft")},
                {"Q", ":", _("sewing"),
                 _("<color_cyan>quality</color> required to craft (<color_cyan>text and/or numbers</color>)")},
                {"Q", ":", _("sewing>=3"), _("number use example")},

                {"s", ":", _("mechanics"),
                 _("<color_cyan>any skill</color> used to craft (<color_cyan>text and/or numbers</color>)")},
                {"p", ":", _("tailoring"),
                 _("<color_cyan>primary skill</color> used to craft (<color_cyan>text and/or numbers</color>)")},
                {"r", ":", pgettext("memorized recipe search term", "yes"),
                 _("recipes which are <color_cyan>reversible</color> or not")},
                {"m", ":", pgettext("memorized recipe search term", "yes"),
                 _("recipes which are <color_cyan>memorized</color> or not")},

                {"q", ":", _("metal sawing"),
                 _("<color_cyan>quality</color> of resulting item (<color_cyan>text and/or numbers</color>)")},
                {"b", ":", _("cracklins"), _("recipe <color_cyan>byproduct</color>")},

                {"dt", ">", _("15"),
                 _("total <color_cyan>damage</color>; <color_white>db, dc, dp</color> for bashing, cutting, piercing")},

                {"pb", ">", _("10"),
                 _("bashing <color_cyan>protection</color>; <color_white>pc, pbl, pa, pf, pe</color> for cutting, ballistic, acid, fire, environmental")},
                {"w", "<=", _("20"), _("clothing <color_cyan>warmth</color>")},
                {"st", ">=", _("15"), _("<color_cyan>storage</color> in liters")},
                {"en", "<=", _("1"), _("clothing <color_cyan>encumbrance</color>")},

                {"d", ":", _("reach attack"),
                 _("<color_cyan>full description</color> of resulting item (slow)")},
            };
            int max_example_length = 0;
            for (const auto& prefix : prefixes) {
                max_example_length = std::max(
                    max_example_length,
                    utf8_width(prefix.key) + utf8_width(prefix.sep) + utf8_width(prefix.example));
            }
            std::string spaces(max_example_length, ' ');

            std::string description = _(
                "You can search for result names, or use prefixes to search specific properties.\n"
                "To search text, enter it after a colon <color_red>:</color>.\n"
                "To search for values, enter one of operators <color_red>=, >, <, >=, <=</color> followed by a number.\n"
                "You can search for text, numbers, or both, where applicable. To search both, use <color_red>prefix:text>number</color>.\n"
                "You can prefix any filter with a minus <color_red>-</color> to <color_cyan>exclude</color> matching recipes.\n"
                "Additional filters are separated by commas <color_red>,</color>.\n\n"
                "<color_white>Prefixes:\n</color>");

            for (const auto& prefix : prefixes) {
                auto padding =
                    max_example_length - utf8_width(prefix.key) - utf8_width(prefix.sep)
                    - utf8_width(prefix.example);
                description += string_format(
                    _(" <color_yellow>%s</color><color_white>%s%s</color>%.*s  %s\n"), prefix.key,
                    prefix.sep, prefix.example, padding, spaces, prefix.description);
            }

            description += _(
                "\nFilters can be as complex as you'd like. For example,"
                "\n<color_cyan>s:tailoring<6,st>20</color>"
                "\n<color_cyan>p:electronics>=2,s>4,r:yes,-t:soldering iron</color>");
            description += _(
                "\nUse <color_red>up/down arrow</color> to go through your search history.");

            string_input_popup()
                .title(_("Search:"))
                .width(160)
                .description(description)
                .desc_color(c_light_gray)
                .identifier("craft_recipe_filter")
                .hist_use_uilist(true)
                .edit(filterstring);
            filterstring = trim(filterstring);
            if (batch) { preferred_focus = batch_origin; }
            batch = false;
            recalc = true;
        } else if (action == "QUIT") {
            chosen = nullptr;
            done = true;
        } else if (action == "RESET_FILTER") {
            filterstring.clear();
            recalc = true;
        } else if (action == "CYCLE_BATCH") {
            if (!leaf) { continue; }
            batch = !batch;
            if (batch) {
                batch_origin = focused_id;
                preferred_focus = "batch/1";
                chosen = current[line];
                if (highlight_unread_recipes && available_recipes.contains(*chosen)) {
                    uistate.read_recipes.insert(chosen->ident());
                }
            } else {
                preferred_focus = batch_origin;
            }
            recalc = true;
        } else if (action == "TOGGLE_FAVORITE") {
            if (line < 0) { continue; }
            recalc = view == favorites;
            if (uistate.favorite_recipes.contains(current[line]->ident())) {
                uistate.favorite_recipes.erase(current[line]->ident());
            } else {
                uistate.favorite_recipes.insert(current[line]->ident());
            }
        } else if (action == "HIDE_SHOW_RECIPE") {
            if (line < 0) { continue; }
            if (show_hidden) {
                uistate.hidden_recipes.erase(current[line]->ident());
            } else {
                uistate.hidden_recipes.insert(current[line]->ident());
            }

            recalc = true;
        } else if (action == "TOGGLE_RECIPE_UNREAD") {
            if (line < 0) { continue; }
            if (!available_recipes.contains(*current[line])) { continue; }
            const recipe_id rcp = current[line]->ident();
            if (uistate.read_recipes.count(rcp)) {
                uistate.read_recipes.erase(rcp);
            } else {
                uistate.read_recipes.insert(rcp);
            }
        } else if (action == "MARK_ALL_RECIPES_READ") {
            bool current_list_has_unread = false;
            for (const recipe* const rcp : current) {
                if (!available_recipes.contains(*rcp)) { continue; }
                if (!uistate.read_recipes.count(rcp->ident())) {
                    current_list_has_unread = true;
                    break;
                }
            }
            std::string query_str;
            if (!current_list_has_unread) {
                query_str = _(
                    "<color_yellow>/!\\</color> Mark all recipes as read?  "
                    // NOLINTNEXTLINE(cata-text-style): single spaced for symmetry
                    "This cannot be undone. <color_yellow>/!\\</color>");
            } else if (filterstring.empty()) {
                query_str = string_format(
                    _("Mark recipes in this list as read?  This cannot be undone.  "
                      "You can mark all recipes by choosing yes and pressing %s again."),
                    ctxt.get_desc("MARK_ALL_RECIPES_READ"));
            } else {
                query_str = string_format(
                    _("Mark filtered recipes as read?  This cannot be undone.  "
                      "You can mark all recipes by choosing yes and pressing %s again."),
                    ctxt.get_desc("MARK_ALL_RECIPES_READ"));
            }
            if (query_yn(query_str)) {
                if (current_list_has_unread) {
                    for (const recipe* const rcp : current) {
                        if (!available_recipes.contains(*rcp)) { continue; }
                        uistate.read_recipes.insert(rcp->ident());
                    }
                } else {
                    for (const recipe* const rcp : available_recipes) {
                        uistate.read_recipes.insert(rcp->ident());
                    }
                }
            }
        } else if (action == "TOGGLE_UNREAD_RECIPES_FIRST") {
            unread_recipes_first = !unread_recipes_first;
            recalc = true;
        } else if (action == "RELATED_RECIPES") {
            if (!leaf) { continue; }
            std::string recipe_name = peek_related_recipe(current[line], shown_recipes, crafter);
            if (!recipe_name.empty()) {
                filterstring = recipe_name;
                if (batch) { preferred_focus = batch_origin; }
                batch = false;
            }

            recalc = true;
        } else if (action == "HELP_KEYBINDINGS") {
            // Regenerate keybinding tips
            ui.mark_resize();

        } else if (action == "TOGGLE_UNAVAILABLE") {
            show_unavailable = !show_unavailable;

            recalc = true;
            ui.mark_resize();
        }
    } while (!done);

    return chosen;
}

std::string peek_related_recipe(
    const recipe* current, const recipe_subset& available, const Character& crafter) {
    auto compare_second =
        [](const std::pair<itype_id, std::string>& a, const std::pair<itype_id, std::string>& b) {
            return localized_compare(a.second, b.second);
        };

    // current recipe components
    std::vector<std::pair<itype_id, std::string>> related_components;
    const requirement_data& req = current->simple_requirements();
    for (const std::vector<item_comp>& comp_list : req.get_components()) {
        for (const item_comp& a : comp_list) {
            related_components.emplace_back(a.type, item::nname(a.type, 1));
        }
    }
    std::ranges::sort(related_components, compare_second);
    // current recipe result
    std::vector<std::pair<itype_id, std::string>> related_results;
    detached_ptr<item> tmp = current->create_result();
    itype_id tid;
    if (tmp->contents.empty()) { // use this item
        tid = tmp->typeId();
    } else { // use the contained item
        tid = tmp->contents.front().typeId();
    }
    const std::set<const recipe*>& known_recipes = crafter.get_learned_recipes().of_component(tid);
    for (const auto* b : known_recipes) {
        if (available.contains(*b)) {
            related_results.emplace_back(b->result(), b->result_name(/*decorated=*/true));
        }
    }
    std::ranges::stable_sort(related_results, compare_second);

    uilist rel_menu;
    int np_last = -1;
    if (!related_components.empty()) { rel_menu.addentry(++np_last, false, -1, _("COMPONENTS")); }
    np_last = related_menu_fill(rel_menu, related_components, available);
    if (!related_results.empty()) { rel_menu.addentry(++np_last, false, -1, _("RESULTS")); }

    related_menu_fill(rel_menu, related_results, available);

    rel_menu.settext(_("Related recipes:"));
    rel_menu.query();
    if (rel_menu.ret != UILIST_CANCEL) {
        return rel_menu.entries[rel_menu.ret].txt.substr(strlen("─ "));
    }

    return "";
}

int related_menu_fill(
    uilist& rmenu, const std::vector<std::pair<itype_id, std::string>>& related_recipes,
    const recipe_subset& available) {
    const std::vector<uilist_entry>& entries = rmenu.entries;
    int np_last = entries.empty() ? -1 : entries.back().retval;

    if (related_recipes.empty()) { return np_last; }

    std::string recipe_name_prev;
    for (const std::pair<itype_id, std::string>& p : related_recipes) {

        // we have different recipes with the same names
        // list only one of them as we show and filter by name only
        std::string recipe_name = p.second;
        if (recipe_name == recipe_name_prev) { continue; }
        recipe_name_prev = recipe_name;

        std::vector<const recipe*> current_part = available.search_result(p.first);
        if (!current_part.empty()) {

            bool defferent_recipes = false;

            // 1st pass: check if we need to add group
            for (size_t recipe_n = 0; recipe_n < current_part.size(); recipe_n++) {
                if (current_part[recipe_n]->result_name(/*decorated=*/true) != recipe_name) {
                    // add group
                    rmenu.addentry(++np_last, false, -1, recipe_name);
                    defferent_recipes = true;
                    break;
                } else if (recipe_n == current_part.size() - 1) {
                    // only one result
                    rmenu.addentry(++np_last, true, -1, "─ " + recipe_name);
                }
            }

            if (defferent_recipes) {
                std::string prev_item_name;
                // 2nd pass: add defferent recipes
                for (size_t recipe_n = 0; recipe_n < current_part.size(); recipe_n++) {
                    std::string cur_item_name = current_part[recipe_n]->result_name(
                        /*decorated=*/true);
                    if (cur_item_name != prev_item_name) {
                        std::string sym = recipe_n == current_part.size() - 1 ? "└ " : "├ ";
                        rmenu.addentry(++np_last, true, -1, sym + cur_item_name);
                    }
                    prev_item_name = cur_item_name;
                }
            }
        }
    }

    return np_last;
}

static bool query_is_yes(const std::string& query) {
    return query == "yes" || query == "y" || query == "1" || query == "true" || query == "t"
        || query == "on" || query == pgettext("memorized recipe search term", "yes");
}

template <typename T>
bool lcmatch_any(const std::vector<std::vector<T>>& list_of_list, const std::string& filter) {
    for (auto& list : list_of_list) {
        for (auto& comp : list) {
            if (lcmatch(item::nname(comp.type), filter)) { return true; }
        }
    }
    return false;
}
