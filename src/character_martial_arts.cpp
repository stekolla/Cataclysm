#include "character_martial_arts.h"

#include "action.h"
#include "avatar.h"
#include "character.h"
#include "character_display.h"
#include "color.h"
#include "enums.h"
#include "json.h"
#include "martialarts.h"
#include "messages.h"
#include "output.h"
#include "string_id.h"
#include "translations.h"
#include "ui/detail_list.h"


static const bionic_id bio_cqb("bio_cqb");
static const matype_id style_kicks("style_kicks");
static const matype_id style_none("style_none");

// ids of martial art styles that are available with the bio_cqb bionic.
// TODO: this should be unhardcoded probably
static const std::vector<matype_id> bio_cqb_styles{
    {matype_id{"style_aikido"}, matype_id{"style_biojutsu"}, matype_id{"style_boxing"},
     matype_id{"style_capoeira"}, matype_id{"style_crane"}, matype_id{"style_dragon"},
     matype_id{"style_judo"}, matype_id{"style_karate"}, matype_id{"style_krav_maga"},
     matype_id{"style_leopard"}, matype_id{"style_muay_thai"}, matype_id{"style_ninjutsu"},
     matype_id{"style_pankration"}, matype_id{"style_snake"}, matype_id{"style_taekwondo"},
     matype_id{"style_tai_chi"}, matype_id{"style_tiger"}, matype_id{"style_wingchun"},
     matype_id{"style_zui_quan"}}};

character_martial_arts::character_martial_arts() {

    keep_hands_free = false;

    style_selected = style_none;

    ma_styles = {{style_none, style_kicks}};
}

bool character_martial_arts::selected_allow_melee() const { return style_selected->allow_melee; }

bool character_martial_arts::selected_strictly_melee() const {
    return style_selected->strictly_melee;
}

std::set<trait_id> character_martial_arts::selected_mutations() const {
    return style_selected->mutation;
}

bool character_martial_arts::selected_has_weapon(const itype_id& weap) const {
    return style_selected->has_weapon(weap);
}

bool character_martial_arts::selected_force_unarmed() const {
    return style_selected->force_unarmed;
}

bool character_martial_arts::pick_style(const avatar& you) {
    const std::vector<matype_id>& selectable_styles =
        you.has_active_bionic(bio_cqb) ? bio_cqb_styles : ma_styles;

    detail_list::page page{{0, {}}, _("No styles available."), {}};
    std::optional<int> current;
    for (const auto& id : selectable_styles) {
        const auto& style = id.obj();
        const int entry_id = page.entries.size();
        auto label = style.name.translated();
        if (id == style_selected) {
            current = entry_id;
            label = string_format(_("Current: %s"), label);
        }
        auto details = style.description.translated();
        if (const auto reference = style.describe_style(you); !reference.empty()) {
            if (!details.empty()) { details += "\n\n"; }
            details += reference;
        }
        page.entries.push_back(
            {.id = entry_id, .label = label, .detail_title = label, .details = std::move(details)});
    }

    std::vector<detail_list::page> pages;
    pages.push_back(std::move(page));
    detail_list menu(_("Martial arts"), "MELEE_STYLE_PICKER", std::move(pages), {});
    if (current) { menu.select_entry(*current); }
    menu.set_summary(string_format(
        _("STR %d  DEX %d  PER %d  INT %d  |  Unarmed damage %d  |  Dodge %.1f"), you.get_str(),
        you.get_dex(), you.get_per(), you.get_int(),
        character_display::display_empty_handed_base_damage(you), you.get_dodge()));
    menu.add_action(
        {"CONFIRM", to_translation("Use style"), [](std::optional<int>) { return true; },
         [](std::optional<int> id) { return id.has_value(); }});
    menu.add_action(
        {"KEEP_HANDS_FREE",
         keep_hands_free
             ? to_translation("Allow automatic wielding")
             : to_translation("Keep hands free"),
         [](std::optional<int>) { return true; }});

    const auto result = menu.run();
    if (result.action == "CONFIRM" && result.entry_id) {
        style_selected = selectable_styles[*result.entry_id];
        martialart_use_message(you);
    } else if (result.action == "KEEP_HANDS_FREE") {
        keep_hands_free = !keep_hands_free;
    } else {
        return false;
    }

    return true;
}

bool character_martial_arts::knows_selected_style() const { return has_martialart(style_selected); }

bool character_martial_arts::selected_is_none() const { return style_selected == style_none; }

void character_martial_arts::learn_current_style_CQB(bool is_avatar) {
    add_martialart(style_selected);
    if (is_avatar) {
        add_msg(m_good, _("You have learned %s from extensive practice with the CQB Bionic."),
                style_selected->name);
    }
}

void character_martial_arts::learn_style(const matype_id& mastyle, bool is_avatar) {
    add_martialart(mastyle);

    if (is_avatar) {
        add_msg(m_good, _("You learn %s."), mastyle->name);
        add_msg(m_info, _("%s to select martial arts style."), press_x(ACTION_PICK_STYLE));
    }
}

void character_martial_arts::set_style(const matype_id& mastyle, bool force) {
    if (force || has_martialart(mastyle)) { style_selected = mastyle; }
}

void character_martial_arts::reset_style() { style_selected = style_none; }

void character_martial_arts::selected_style_check() {
    // check if player knows current style naturally, otherwise drop them back to style_none
    if (style_selected != style_none && style_selected != style_kicks) {
        bool has_style = false;
        for (const matype_id& elem : ma_styles) {
            if (elem == style_selected) { has_style = true; }
        }
        if (!has_style) { reset_style(); }
    }
}

std::string character_martial_arts::enumerate_known_styles(const itype_id& weap) const {
    return enumerate_as_string(ma_styles.begin(), ma_styles.end(), [weap](const matype_id& mid) {
        return mid->has_weapon(weap) ? colorize(mid->name.translated(), c_cyan) : std::string();
    });
}

std::string character_martial_arts::selected_style_name(const Character& owner) const {
    if (style_selected->force_unarmed || style_selected->weapon_valid(owner.primary_weapon())) {
        return style_selected->name.translated();
    } else if (owner.is_armed()) {
        return _("Normal");
    } else {
        return _("No Style");
    }
}

std::vector<matype_id> character_martial_arts::get_unknown_styles(
    const character_martial_arts& from) const {
    std::vector<matype_id> ret;
    for (const matype_id& i : from.ma_styles) {
        if (!has_martialart(i)) { ret.push_back(i); }
    }
    return ret;
}

std::vector<matype_id> character_martial_arts::get_known_styles() const { return ma_styles; }

void character_martial_arts::serialize(JsonOut& json) const {
    json.start_object();
    json.member("ma_styles", ma_styles);
    json.member("keep_hands_free", keep_hands_free);
    json.member("style_selected", style_selected);
    json.end_object();
}

void character_martial_arts::deserialize(JsonIn& jsin) {
    JsonObject data = jsin.get_object();
    data.read("ma_styles", ma_styles);
    data.read("keep_hands_free", keep_hands_free);
    data.read("style_selected", style_selected);
}
