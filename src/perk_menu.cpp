#include "character.h"
#include "perk.h"
#include "string_utils.h"
#include "translations.h"
#include "type_id.h"
#include "ui/detail_list.h"

#include <algorithm>
#include <iterator>
#include <utility>

void draw_perk_menu(Character& player) {
    detail_list::page page{{0, {}}, _("You have no perks to examine."), {}};
    int id = 0;
    for (const auto& perk : player.get_perks()) {
        if (perk->is_hidden()) { continue; }
        const auto category = perk->get_category();
        auto section = std::ranges::find(page.sections, category, &detail_list::section::label);
        if (section == page.sections.end()) {
            page.sections.push_back({category, {}});
            section = std::prev(page.sections.end());
        }
        const auto name = perk->get_name();
        section->entries.push_back({id++, name, name, replace_colors(perk->get_description())});
    }
    detail_list menu(_("Perks"), "PERKS", {std::move(page)}, {});
    menu.run();
}
