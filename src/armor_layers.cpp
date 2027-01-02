#include "armor_layers.h"

#include "ammo.h"
#include "avatar.h"
#include "bodypart.h"
#include "character_display.h"
#include "character_encumbrance.h"
#include "character_functions.h"
#include "clothing_utils.h"
#include "examine_item_menu.h"
#include "flag.h"
#include "game_inventory.h"
#include "input.h"
#include "item.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "line.h"
#include "output.h"
#include "player_activity.h"
#include "safe_reference.h"
#include "string_formatter.h"
#include "translations.h"
#include "ui.h"
#include "ui/action_hints.h"
#include "ui/catalogue_tree.h"
#include "ui/inventory_browser.h"
#include "ui/inventory_frame.h"
#include "ui/tab_navigation.h"
#include "ui_manager.h"
#include "units_utility.h"

#include <algorithm>
#include <climits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {
const activity_id ACT_ARMOR_LAYERS("ACT_ARMOR_LAYERS");
const flag_id hidden("HIDDEN");
const ammotype ammo_battery("battery");

auto layer_name(const item& it) -> std::string {
    switch (it.get_layer()) {
        case PERSONAL_LAYER:
            return _("Personal");
        case UNDERWEAR_LAYER:
            return _("Under");
        case REGULAR_LAYER:
            return _("Normal");
        case WAIST_LAYER:
            return _("Waist");
        case OUTER_LAYER:
            return _("Outer");
        case BELTED_LAYER:
            return _("Strapped");
        case AURA_LAYER:
            return _("Aura");
        case MAX_CLOTHING_LAYER:
            break;
    }
    return {};
}

auto holster(const item& it) -> const holster_actor* {
    const auto* use = it.type->get_use("holster");
    return use ? dynamic_cast<const holster_actor*>(use->get_actor_ptr()) : nullptr;
}

auto storage_text(units::volume volume) -> std::string {
    return format_volume(volume) + " " + volume_units_abbr();
}

auto state(const item& it, bool compact = false) -> std::string {
    if (it.is_bandolier()) {
        int rounds = 0;
        for (const auto* ammo : it.contents.all_items_top()) { rounds += ammo->charges; }
        return string_format(vgettext("%d round", "%d rounds", rounds), rounds);
    }
    if (const auto* actor = holster(it)) {
        const auto side_mark =
            it.is_sided() && it.get_side() != side::BOTH
                ? (it.get_side() == side::LEFT ? _("L ") : _("R "))
                : std::string{};
        const auto& contents = it.contents.all_items_top();
        if (actor->multi == 1 && !contents.empty()) {
            const auto name = contents.front()->label(1);
            if (!compact || utf8_width(name + side_mark) <= 10) { return side_mark + name; }
        }
        return side_mark
             + string_format(compact ? _("%d/%d") : _("%d/%d slots"), contents.size(), actor->multi);
    }
    const int capacity = it.ammo_capacity();
    if (it.is_tool() && it.ammo_types().contains(ammo_battery)) {
        const auto power = it.is_active() ? _("On") : _("Off");
        if (capacity > 0) {
            return string_format(
                _("%s · %d%%"), power, static_cast<int>(100.0 * it.ammo_remaining() / capacity));
        }
        if (it.magazine_default() && !it.magazine_current()) {
            return compact ? _("No battery") : string_format(_("%s · No battery"), power);
        }
        return power;
    }
    if (capacity > 0) {
        const auto count = string_format("%d/%d", it.ammo_remaining(), capacity);
        if (it.is_tool()) { return it.is_active() ? _("On ") + count : count; }
        if (compact) { return count; }
        if (const auto* ammo = it.ammo_data(); ammo && ammo->ammo) {
            return count + " · " + ammo->ammo->type->name();
        }
        const auto& types = it.ammo_types();
        return types.size() == 1 ? count + " · " + (*types.begin())->name() : count;
    }
    if (it.is_gun() && it.magazine_default() && !it.magazine_current()) {
        return compact ? _("No mag") : _("No magazine");
    }
    if (it.is_sided() && it.get_side() != side::BOTH) {
        return it.get_side() == side::LEFT ? _("Left") : _("Right");
    }
    if (it.is_active()) { return _("Active"); }
    if (it.damage_level(4) > 0) { return _("Damaged"); }
    if (compact && it.get_storage() > 0_ml) { return "+" + storage_text(it.get_storage()); }
    if (it.has_flag(flag_VARSIZE)) { return it.has_flag(flag_FIT) ? _("Fitted") : _("Poor fit"); }
    if (it.has_flag(flag_WATERPROOF)) { return _("Waterproof"); }
    if (it.count_by_charges()) { return std::to_string(it.charges); }
    return {};
}

struct conflict {
    const item* first;
    const item* second;
    bool stacking;
    auto involves(const item* it) const -> bool { return first == it || second == it; }
};

struct region {
    bodypart_id bp;
    bool paired = false;
    encumbrance_data enc;
    int warmth;
    int bash;
    int cut;
    int bullet;
    int stab;
    int env;
    int acid;
    int heat;
    int electric;
    std::vector<const item*> layers;
    std::vector<conflict> conflicts;
    bool sort_helps = false;

    auto name() const -> std::string { return body_part_name_as_heading(bp, paired ? 2 : 1); }
    auto matches(bodypart_id part) const -> bool {
        return bp == part || (paired && bp->opposite_part == part.id());
    }
    auto equivalent(const region& other, const Character& who) const -> bool {
        return enc == other.enc && warmth == other.warmth && bash == other.bash && cut == other.cut
            && bullet == other.bullet && stab == other.stab && env == other.env
            && acid == other.acid && heat == other.heat && electric == other.electric
            && layers == other.layers && std::ranges::all_of(layers, [&](const item* it) {
                   return it->get_coverage(bp) == it->get_coverage(other.bp)
                       && it->get_encumber(who, bp) == it->get_encumber(who, other.bp);
               });
    }

    auto find_conflicts(const Character& who) -> void {
        if (!enc.layer_penalty) { return; }
        const auto counts = [&](const item* it) {
            return !it->has_flag(flag_SEMITANGIBLE) && !is_compact(*it, who);
        };
        for (auto outer = layers.begin(); outer != layers.end(); ++outer) {
            if (!counts(*outer)) { continue; }
            for (auto inner = layers.begin(); inner != outer; ++inner) {
                const auto level = (*inner)->get_layer();
                if (level < (*outer)->get_layer()) { continue; }
                if (level == (*outer)->get_layer() && !counts(*inner)) { continue; }
                conflicts.push_back({*inner, *outer, level == (*outer)->get_layer()});
            }
        }
    }
    // Report each stack once, even when several pairs contribute to the same penalty.
    auto warnings(const item* focus = nullptr) const -> std::string {
        std::map<layer_level, std::vector<const item*>> stacks;
        std::vector<const item*> misplaced;
        for (const auto& pair : conflicts) {
            if (focus && !pair.involves(focus)) { continue; }
            if (pair.stacking) {
                auto& group = stacks[pair.first->get_layer()];
                for (const auto* it : {pair.first, pair.second}) {
                    if (it != focus && !std::ranges::contains(group, it)) { group.push_back(it); }
                }
            } else {
                for (const auto* it : {pair.first, pair.second}) {
                    if (!std::ranges::contains(misplaced, it)) { misplaced.push_back(it); }
                }
            }
        }
        const auto names = [](const auto& garments) {
            std::vector<std::string> labels;
            for (const auto* it : garments) { labels.push_back(it->label(1)); }
            std::vector<std::string> grouped;
            for (auto it = labels.begin(); it != labels.end(); ++it) {
                if (std::find(labels.begin(), it, *it) != it) { continue; }
                const int count = std::count(it, labels.end(), *it);
                grouped.push_back(count == 1 ? *it : string_format(_("%d × %s"), count, *it));
            }
            return enumerate_as_string(grouped);
        };
        std::string text;
        if (!misplaced.empty()) {
            if (misplaced.size() == 2) {
                text +=
                    string_format(
                        sort_helps ? _("Wear %2$s under %1$s.")
                                   : _("%2$s is out of order over %1$s."),
                        misplaced[0]->label(1), misplaced[1]->label(1))
                    + "\n";
            } else {
                text += string_format(_("Out of order · %s"), names(misplaced)) + "\n";
            }
            if (sort_helps && misplaced.size() > 2) {
                text += _("Natural sort reduces encumbrance.\n");
            }
        }
        for (const auto& [level, stack] : stacks) {
            text +=
                string_format(
                    focus ? _("Shares layer with %s.") : _("%s share a layer."), names(stack))
                + "\n";
        }
        return text;
    }
    auto out_of_order(const item* it) const -> bool {
        return std::ranges::any_of(conflicts, [&](const conflict& pair) {
            return !pair.stacking && pair.second == it;
        });
    }
    auto marked(const item* it) const -> bool {
        return std::ranges::any_of(conflicts, [&](const conflict& pair) {
            return pair.involves(it);
        });
    }
};

enum class group { wielded, worn, ready };
struct row {
    item* target;
    group section;
    item* holder = nullptr;
    int line = 0;
};

enum class preview { none, move, sort };

class equipment_browser: private inventory_browser::tabbed_frame {
    Character& who;
    avatar& you = get_avatar();
    inventory_browser::equipment_position& bookmark;
    input_context context{"SORT_ARMOR"};
    catalogue::tree items;
    catalogue::tree parts;
    std::vector<row> rows;
    std::vector<row> ready;
    std::vector<region> regions;
    bodypart_id part = body_part_torso.id();
    bool filtered = false;
    int offset = 0;
    int region_offset = 0;
    int layer_offset = 0;
    int lines = 0;
    preview mode = preview::none;
    std::vector<item*> order;
    std::string changes;
    auto protection() const -> bool { return tabs.active() == inventory_browser::protection_tab; }
    auto selected() const -> const row* {
        return items.focused() ? &rows[items.selected()] : nullptr;
    }
    auto target() const -> item* { return selected() ? selected()->target : nullptr; }
    auto current() const -> const region& { return regions[parts.selected()]; }
    auto marked(const item* it) const -> bool {
        return filtered ? current().marked(it) : std::ranges::any_of(regions, [&](const region& r) {
            return r.marked(it);
        });
    }
    auto reset_info() -> void {
        details.reset();
        layer_offset = 0;
        scroll = 0;
    }

    auto read_regions(const char_encumbrance_data& enc) -> void {
        const auto body = who.get_all_body_parts();
        std::map<bodypart_id, std::vector<const item*>> clothing;
        for (const auto bp : body) {
            auto& layers = clothing[bp];
            for (const auto* it : order) {
                if (it->covers(bp)) { layers.push_back(it); }
            }
        }
        const auto warmth = who.warmth(clothing);
        auto sorted = order;
        std::ranges::stable_sort(sorted, {}, &item::get_layer);
        const auto natural = sorted == order ? enc : who.preview_encumbrance(sorted);
        regions.clear();
        for (const auto bp : body) {
            const auto rating = [&](damage_type type) { return who.get_armor_type(type, bp); };
            region r{
                bp,
                false,
                enc.elems.at(bp.id()),
                warmth.at(bp),
                rating(DT_BASH),
                rating(DT_CUT),
                rating(DT_BULLET),
                rating(DT_STAB),
                who.get_env_resist(bp),
                rating(DT_ACID),
                rating(DT_HEAT),
                rating(DT_ELECTRIC),
                clothing.at(bp),
                {}};
            auto opposite = std::ranges::find(regions, bp->opposite_part.id(), &region::bp);
            if (opposite != regions.end() && r.equivalent(*opposite, who)) {
                opposite->paired = true;
                continue;
            }
            r.sort_helps = natural.elems.at(bp.id()).encumbrance < r.enc.encumbrance;
            r.find_conflicts(who);
            regions.push_back(std::move(r));
        }
        // Keep asymmetric limbs together even if anatomy sort orders interleave them.
        for (auto left = regions.begin(); left != regions.end(); ++left) {
            if (left->paired || left->bp->opposite_part == left->bp.id()) { continue; }
            const auto right = std::find_if(left + 1, regions.end(), [&](const region& r) {
                return r.bp.id() == left->bp->opposite_part;
            });
            if (right != regions.end()) {
                std::rotate(left + 1, right, right + 1);
                ++left;
            }
        }
        focus_part(part);
    }

    auto focus_part(bodypart_id preferred) -> void {
        parts.clear();
        std::string focus;
        for (int i = 0; i < static_cast<int>(regions.size()); ++i) {
            const auto& r = regions[i];
            parts.add_entry(r.bp.id().str(), i);
            if (r.matches(preferred)) { focus = r.bp.id().str(); }
        }
        parts.refresh(focus, {}, [&](int i) { return regions[i].bp.id().str(); });
        part = focus.empty() ? current().bp : preferred;
    }

    auto rebuild(item* focus, bool prioritize = false) -> void {
        reset_info();
        rows.clear();
        items.clear();
        lines = 0;
        const auto add = [&](row entry) {
            if (rows.empty() || entry.section != rows.back().section) { ++lines; }
            entry.line = lines++;
            items.add_entry(inventory_browser::item_id(entry.target), rows.size());
            rows.push_back(entry);
        };
        if (!filtered) {
            for (auto* it : who.wielded_items()) { add({it, group::wielded}); }
        }
        for (auto* it : order) {
            if (!filtered || it->covers(part)) { add({it, group::worn}); }
        }
        if (!filtered) {
            for (const auto& entry : ready) { add(entry); }
        }
        if (prioritize && !rows.empty()
            && std::ranges::find(rows, focus, &row::target) == rows.end()) {
            const auto bad = std::ranges::find_if(rows, [&](const row& entry) {
                return marked(entry.target);
            });
            focus = bad == rows.end() ? rows.front().target : bad->target;
        }
        items.refresh(inventory_browser::item_id(focus), {}, [&](int i) {
            return inventory_browser::item_id(rows[i].target);
        });
    }

    auto refresh(item* focus) -> void {
        order.assign(who.worn.begin(), who.worn.end());
        ready.clear();
        for (auto* holder : order) {
            if (!Character::is_ready_holder(*holder)) { continue; }
            for (auto* content : holder->contents.all_items_top()) {
                ready.push_back({content, group::ready, holder});
            }
        }
        read_regions(who.get_encumbrance());
        rebuild(focus);
    }

    auto switch_view(const std::string& action) -> bool {
        const bool manage = action == "CONFIRM";
        const bool back = action == "QUIT";
        auto* it = target();
        const bool was_protection = protection();
        if (manage || back) {
            tabs.select(
                was_protection
                    ? inventory_browser::equipment_tab
                    : inventory_browser::protection_tab);
        } else {
            tabs.cycle(action == "NEXT_TAB");
            if (tabs.active() == inventory_browser::inventory_tab) {
                bookmark =
                    {it ? safe_reference<item>(*it) : safe_reference<item>{}, part.id().str(),
                     filtered, offset, region_offset};
                return false;
            }
        }
        if (!was_protection && !back) {
            auto* garment = selected() && selected()->holder ? selected()->holder : it;
            if (garment && who.is_worn(*garment) && !garment->covers(part)) {
                const auto found = std::ranges::find_if(regions, [&](const region& r) {
                    return garment->covers(r.bp);
                });
                if (found != regions.end()) { focus_part(found->bp); }
            }
        }
        filtered = manage;
        rebuild(it, manage);
        return true;
    }

    auto preview_order() -> void {
        const auto before = who.get_encumbrance();
        const auto after = who.preview_encumbrance(order);
        read_regions(after);
        changes.clear();
        for (const auto bp : who.get_all_body_parts()) {
            const int old = before.elems.at(bp.id()).encumbrance;
            const int next = after.elems.at(bp.id()).encumbrance;
            if (old != next) {
                changes +=
                    string_format(_("%s  %d → %d\n"), body_part_name_as_heading(bp, 1), old, next);
            }
        }
        if (changes.empty()) { changes = _("No encumbrance changes."); }
        rebuild(target());
    }

    auto handle_preview(const std::string& action) -> void {
        if (action == "QUIT" || action == "CONFIRM") {
            if (action == "CONFIRM"
                && std::
                    is_permutation(order.begin(), order.end(), who.worn.begin(), who.worn.end())) {
                std::ranges::copy(order, who.worn.begin());
                who.reset_encumbrance();
            }
            mode = preview::none;
            refresh(target());
        } else if (mode == preview::move && (action == "UP" || action == "DOWN")) {
            const int adjacent = items.selected() + (action == "UP" ? -1 : 1);
            if (adjacent < 0 || adjacent >= items.rows() || rows[adjacent].section != group::worn) {
                return;
            }
            const auto from = std::ranges::find(order, target());
            const auto to = std::ranges::find(order, rows[adjacent].target);
            if (from < to) {
                std::rotate(from, from + 1, to + 1);
            } else {
                std::rotate(to, from, from + 1);
            }
            preview_order();
        }
    }

    auto info_line(const std::string& label, const std::string& amount) const -> std::string {
        const int gap = std::
            max(1, layout->panes[1].content.width - 1 - utf8_width(label, true)
                       - utf8_width(amount, true));
        return label + std::string(gap, ' ') + amount + "\n";
    }

    auto item_lead(const row& entry) const -> std::string {
        const auto& it = *entry.target;
        std::string text;
        std::vector<std::string> covered;
        for (const auto& r : regions) {
            if (!std::ranges::contains(r.layers, &it)) { continue; }
            covered.push_back(r.name());
            if (r.marked(&it)) {
                text +=
                    info_line(colorize(string_format(_("%s penalty"), r.name()), c_yellow),
                              colorize(string_format("+%d", r.enc.layer_penalty), c_yellow))
                    + r.warnings(&it);
            }
        }
        const bool adds_storage = entry.section == group::worn && it.get_storage() > 0_ml;
        const auto remaining =
            adds_storage ? who.volume_capacity_reduced_by(it.get_storage()) : 0_ml;
        if (adds_storage && who.volume_carried() + it.volume() > remaining) {
            text += colorize(_("No room to stow after removal."), c_yellow) + "\n";
        }
        if (it.has_flag(hidden)) { text += _("Hidden on character sprite.\n"); }
        if (entry.section == group::worn) {
            text += info_line(
                enumerate_as_string(covered, enumeration_conjunction::none), layer_name(it));
        }
        const auto cost = [&](const item& content, const holster_actor& actor) {
            return character_funcs::wield_contents_cost(who, content, false, actor.draw_cost);
        };
        const auto draw_cost = [&](int moves) {
            return info_line(_("Draw cost"), string_format(_("%d moves"), moves));
        };
        if (entry.holder) {
            text += string_format(_("Held in %s\n"), entry.holder->label(1));
            if (const auto* actor = holster(*entry.holder)) { text += draw_cost(cost(it, *actor)); }
        }
        if (const auto* actor = holster(it)) {
            const auto& contents = it.contents.all_items_top();
            text += info_line(
                colorize(_("Contents"), c_light_cyan),
                string_format(_("%d/%d slots free"),
                              actor->multi - static_cast<int>(contents.size()), actor->multi));
            if (!contents.empty()) {
                const int first = cost(*contents.front(), *actor);
                const bool same = std::ranges::all_of(contents, [&](const item* content) {
                    return cost(*content, *actor) == first;
                });
                for (const auto* content : contents) {
                    const auto status = state(*content, true);
                    const bool full =
                        content->ammo_capacity() > 0
                        && content->ammo_remaining() == content->ammo_capacity();
                    text += info_line(
                        content->label(1), full ? colorize(status, c_light_green) : status);
                    if (!same) { text += draw_cost(cost(*content, *actor)); }
                }
                if (same) { text += draw_cost(first); }
            }
        } else if (const auto status = state(it); !status.empty()) {
            text += status + "\n";
        }
        if (adds_storage) {
            text += info_line(_("Storage"), storage_text(it.get_storage()));
            text += info_line(
                _("If removed"),
                string_format(
                    _("%s → %s"), format_volume(who.volume_capacity()), storage_text(remaining)));
            if (who.volume_carried() > remaining) {
                text +=
                    colorize(string_format(_("%s over capacity before stowing."),
                                           storage_text(who.volume_carried() - remaining)),
                             c_yellow)
                    + "\n";
            }
        }
        if (entry.section == group::worn && !covered.empty()) {
            text += "\n" + colorize(_("Worn properties"), c_light_cyan) + "\n";
            for (const auto& r : regions) {
                if (std::ranges::contains(r.layers, &it)) {
                    text += string_format(
                        _("%s  %d%% · %d enc.\n"), r.name(), it.get_coverage(r.bp),
                        it.get_encumber(who, r.bp));
                }
            }
            text += info_line(_("Warmth"), std::to_string(it.get_warmth()));
            text += info_line(
                _("Weight"), string_format("%.2f %s", convert_weight(it.weight()), weight_units()));
            text += "\n" + colorize(_("Protection"), c_light_cyan) + "\n";
            text += info_line(_("Bash"), std::to_string(it.bash_resist()));
            text += info_line(_("Cut"), std::to_string(it.cut_resist()));
            text += info_line(_("Ballistic"), std::to_string(it.bullet_resist()));
        }
        return text;
    }

    auto region_info() const -> std::string {
        const auto& r = current();
        std::string text =
            string_format(vgettext("%s · %d layer", "%s · %d layers", r.layers.size()), r.name(),
                          r.layers.size())
            + "\n";
        const auto heading = [&](const std::string& title) {
            if (page > 18) { text += "\n"; }
            text += colorize(title, c_light_cyan) + "\n";
        };
        const auto value = [&](const std::string& label, int number) {
            text += info_line(label, std::to_string(number));
        };
        heading(_("Encumbrance"));
        value(_("From gear"), r.enc.armor_encumbrance);
        if (r.enc.layer_penalty) {
            text += info_line(
                _("Layer penalty"), colorize(string_format("+%d", r.enc.layer_penalty), c_yellow));
        } else {
            value(_("Layer penalty"), 0);
        }
        const int other = r.enc.encumbrance - r.enc.armor_encumbrance - r.enc.layer_penalty;
        if (other) { value(_("Other modifiers"), other); }
        value(_("Total"), r.enc.encumbrance);
        value(_("Warmth"), r.warmth);
        if (r.layers.empty()) { text += _("No worn protection.\n"); }
        if (!r.conflicts.empty()) {
            heading(_("Layer conflict"));
            text += r.warnings();
        }
        heading(_("Effects"));
        text += character_display::get_encumbrance_description(who, part.id(), r.paired) + "\n";
        if (!r.layers.empty()) {
            const bool ballistic = std::ranges::any_of(r.layers, [](const item* it) {
                return it->bullet_resist() > 0;
            });
            heading(ballistic ? _("Ballistic coverage") : _("Coverage"));
            for (const auto* it : r.layers) {
                if (it->bullet_resist() > 0) {
                    text += info_line(
                        it->label(1),
                        string_format(_("%d at %d%%"), it->bullet_resist(), it->get_coverage(part)));
                }
            }
            if (std::ranges::none_of(r.layers, [&](const item* it) {
                    return it->get_coverage(part) == 100;
                })) {
                text += _("Every layer can miss a hit.\n");
            } else {
                text += _("At least one layer covers the entire region.\n");
            }
        }
        heading(_("Protection"));
        value(_("Bash"), r.bash);
        value(_("Cut"), r.cut);
        value(_("Ballistic"), r.bullet);
        value(_("Stab"), r.stab);
        value(_("Environmental"), r.env);
        value(_("Acid"), r.acid);
        value(_("Heat"), r.heat);
        value(_("Electric"), r.electric);
        text += _("Armor totals assume every layer is hit.\n");
        for (const auto* it : r.layers) {
            heading(it->label(1));
            text += string_format(
                _("Cover %d%%   Enc. %d\n"), it->get_coverage(part), it->get_encumber(who, part));
            text += string_format(
                _("Bash %d · Cut %d · Ball. %d\n"), it->bash_resist(), it->cut_resist(),
                it->bullet_resist());
        }
        return text;
    }

    auto draw_info() -> void {
        if (!protection() && mode == preview::none && selected()) {
            inspect(*target(),
                    details && inspected == target() ? std::string{} : item_lead(*selected()));
            return;
        }
        std::string text;
        if (protection()) {
            text = region_info();
        } else if (mode != preview::none) {
            text = colorize(mode == preview::sort ? _("Natural order preview") : _("Move preview"),
                            c_light_cyan)
                 + "\n";
            if (mode == preview::move) { text += target()->label(1) + "\n"; }
            text += "\n" + std::string(_("Encumbrance")) + "\n" + changes;
        } else {
            text = _("No equipment here. Choose Wear to equip an item.");
        }
        item_info_data data(text, "", {}, {}, scroll);
        data.without_getch = true;
        data.without_border = true;
        data.scrollbar_left = false;
        data.use_full_win = true;
        data.padding = 0;
        draw_item_info(info, data);
    }

    auto highlight(ui_adaptor& ui, int y) const -> void {
        const auto& area = layout->panes[0].content;
        const point pos(area.x, y);
        ui.set_cursor(frame, pos);
        mvwprintz(frame, pos, h_white, std::string(area.width, ' '));
        mvwprintz(frame, pos, h_yellow, mode == preview::move ? "↕" : ">");
    }

    auto bar(int count, int start, int height) const -> void {
        const auto& pane = layout->panes[0];
        if (count > height) {
            scrollbar()
                .offset_x(pane.scrollbar.x)
                .offset_y(pane.content.y)
                .content_size(count)
                .viewport_pos(start)
                .viewport_size(height)
                .apply(frame);
        }
    }

    auto direction(const std::string& action, int code, const std::string& symbol) const
        -> std::string {
        return context.input_to_action(input_event(code, input_event_t::keyboard)) == action
                 ? symbol
                 : context.get_desc(action, 1);
    }

    auto draw_equipment(ui_adaptor& ui) -> void {
        const auto& pane = layout->panes[0];
        const auto& area = pane.content;
        const bool wide = area.width >= 64;
        const int status_width = wide ? 19 : 10;
        const int layer_width = wide ? 16 : 10;
        const int name_width = area.width - layer_width - status_width - (wide ? 8 : 0);
        const auto columns =
            [&](int y, const std::string& layer, const std::string& status,
                const std::string& storage, nc_color color, bool warn = false) {
                const int x = area.x + name_width;
                trim_and_print(frame, point(x, y), layer_width - 1, color, layer);
                const int pad = wide ? 0 : std::max(0, status_width - utf8_width(status));
                trim_and_print(frame, point(x + layer_width + pad, y), status_width - pad,
                               warn ? (color == h_white ? h_yellow : c_yellow) : color, status);
                if (wide && !storage.empty()) {
                    const int length = std::min(8, utf8_width(storage));
                    trim_and_print(
                        frame, point(area.x + area.width - length, y), length, color, storage);
                }
            };
        trim_and_print(
            frame, point(area.x, pane.heading.y), name_width - 1,
            filtered ? c_yellow : c_light_gray,
            filtered ? string_format(_("%s only"), current().name()) : _("Item"));
        columns(pane.heading.y, wide ? _("Layer / holder") : _("Layer"),
                wide ? _("Status") : _("State"), _("Storage"), c_light_gray);
        if (!selected()) {
            trim_and_print(frame, menu_style::origin(area), area.width, c_light_gray,
                           _("No items worn here."));
            return;
        }
        offset = std::clamp(offset, 0, std::max(0, lines - page));
        const int focus = selected()->line;
        const bool first =
            items.selected() == 0 || rows[items.selected() - 1].section != selected()->section;
        offset = std::
            clamp(offset, std::max(0, focus - page + 1), first && page > 1 ? focus - 1 : focus);
        for (int index = 0; index < items.rows(); ++index) {
            const auto& entry = rows[index];
            const int y = area.y + entry.line - offset;
            if ((index == 0 || rows[index - 1].section != entry.section) && y > area.y
                && y <= area.y + page) {
                const auto title =
                    entry.section == group::wielded ? _("Wielded")
                    : entry.section == group::worn
                        ? _("Worn")
                        : _("Ready");
                const int count = std::ranges::count(rows, entry.section, &row::section);
                trim_and_print(frame, point(area.x, y - 1), area.width, c_light_cyan,
                               string_format("%s  (%d)", title, count));
                if (entry.section == group::worn && area.width > 30) {
                    trim_and_print(frame, point(area.x + area.width - 15, y - 1), 15, c_light_gray,
                                   _("Inner → outer"));
                }
            }
            if (y < area.y || y >= area.y + page) { continue; }
            const auto& it = *entry.target;
            const bool active = focus == entry.line;
            if (active) { highlight(ui, y); }
            const bool conflict = entry.section == group::worn && marked(&it);
            const auto key =
                who.is_avatar() ? inventory_browser::shortcut(context, it.invlet) : std::string{};
            const auto color = active ? h_white : c_white;
            if (conflict) {
                mvwprintz(frame, point(area.x + 1, y), active ? h_yellow : c_yellow, "!");
            }
            const int key_width = std::min(utf8_width(key), std::max(0, name_width - 5));
            const int key_start = area.x + 2;
            if (key_width > 0) {
                trim_and_print(
                    frame, point(key_start, y), key_width, active ? h_yellow : c_yellow, key);
            }
            int start = key_start + std::max(1, key_width);
            if (it.has_flag(hidden)) {
                mvwprintz(frame, point(start++, y), active ? h_yellow : c_yellow, "*");
            }
            ++start;
            const int room = area.x + name_width - start - 1;
            const auto label = it.label(1);
            const auto condition = remove_color_tags(it.durability_indicator());
            // Keep the identifying noun when fit and contents are already in other columns.
            const bool show_condition = it.damage() != 0 || utf8_width(condition + label) <= room;
            trim_and_print(
                frame, point(start, y), room, color, show_condition ? condition + label : label);
            auto layer =
                entry.holder ? entry.holder->label(1)
                : entry.section == group::worn
                    ? layer_name(it)
                    : _("In hand");
            if (entry.holder && utf8_width(layer) >= layer_width) {
                const auto last = layer.find_last_of(' ');
                if (last != std::string::npos && last + 1 < layer.size()) {
                    layer = layer.substr(last + 1);
                }
            }
            const bool misplaced =
                conflict
                && (filtered ? current().out_of_order(&it)
                             : std::ranges::any_of(regions, [&](const region& r) {
                                   return r.out_of_order(&it);
                               }));
            const auto status =
                misplaced ? (wide ? _("Out of order") : _("Order")) : state(it, !wide);
            columns(y, layer, status,
                    it.get_storage() > 0_ml ? storage_text(it.get_storage()) : std::string{},
                    active ? h_white : c_light_gray, misplaced);
        }
        bar(lines, offset, page);
    }

    auto draw_protection(ui_adaptor& ui) -> void {
        const auto& pane = layout->panes[0];
        const auto& area = pane.content;
        const bool wide = area.width >= 64;
        const int width = wide ? 9 : 6;
        const int final_gap = wide ? 2 : 0;
        const auto table =
            [&](int y, const std::string& label, const std::vector<std::string>& values,
                nc_color color, bool warning = false) {
                int x = area.x + area.width - width * static_cast<int>(values.size()) - final_gap;
                trim_and_print(frame, point(area.x + 2, y), x - area.x - 3, color, label);
                int i = 0;
                for (const auto& value : values) {
                    if (i + 1 == static_cast<int>(values.size())) { x += final_gap; }
                    const int pad = std::max(0, width - utf8_width(value));
                    trim_and_print(
                        frame, point(x + pad, y), width - pad,
                        warning && i == 1 ? (color == h_white ? h_yellow : c_yellow) : color,
                        value);
                    x += width;
                    ++i;
                }
            };
        std::vector<std::string> headers = {_("Enc."), wide ? _("Penalty") : _("Extra")};
        if (wide) { headers.push_back(_("Warmth")); }
        headers.insert(headers.end(), {_("Bash"), _("Cut"), wide ? _("Ballistic") : _("Ball.")});
        table(pane.heading.y, _("Region"), headers, c_light_gray);
        const bool inline_header = !wide;
        const int height = std::min(parts.rows(), std::max(1, page - (inline_header ? 5 : 6)));
        parts.scroll_to_focus(region_offset, height);
        int y = area.y;
        for (int i = region_offset; i < region_offset + height; ++i, ++y) {
            const auto& r = regions[i];
            const bool active = i == parts.selected();
            if (active) { highlight(ui, y); }
            std::vector<std::string> values =
                {std::to_string(r.enc.encumbrance),
                 r.enc.layer_penalty ? string_format("+%d", r.enc.layer_penalty) : "—"};
            if (wide) { values.push_back(std::to_string(r.warmth)); }
            for (const auto n : {r.bash, r.cut, r.bullet}) { values.push_back(std::to_string(n)); }
            table(y, r.name(), values, active ? h_white : c_white, r.enc.layer_penalty > 0);
        }
        bar(parts.rows(), region_offset, height);
        const auto& r = current();
        const int end = area.y + page;
        if (y + (inline_header ? 1 : 2) >= end) { return; }
        if (!inline_header && end - y >= 9) {
            trim_and_print(frame, point(area.x, ++y), area.width, c_light_gray,
                           _("Enc. includes penalties. Armor assumes every layer is hit."));
            y += 2;
        }
        const int count = r.layers.size();
        const int visible = end - y - (inline_header ? 1 : 2);
        layer_offset = std::clamp(layer_offset, 0, std::max(0, count - visible));
        const int start = layer_offset;
        auto title = string_format(_("%s · Inner → outer"), r.name());
        if (count > visible) {
            const auto range = string_format(
                _(" %d–%d/%d %s%s"), start + 1, start + visible, count,
                direction("LEFT", KEY_LEFT, "←"), direction("RIGHT", KEY_RIGHT, "→"));
            if (wide || utf8_width(title + range) > area.width - 15) { title = r.name(); }
            title += range;
        }
        std::vector<std::string> labels = {_("Cover"), _("Enc.")};
        if (wide) { labels.insert(labels.end(), {_("Bash"), _("Cut"), _("Ballistic")}); }
        if (inline_header) {
            table(y++, title, labels, c_light_cyan);
        } else {
            trim_and_print(
                frame, point(area.x, y), area.width - 16, c_light_cyan,
                count > visible ? title : string_format(_("%s · Worn layers"), r.name()));
            trim_and_print(
                frame, point(area.x + area.width - 14, y++), 14, c_light_gray, _("Inner → outer"));
            table(y++, _("Garment"), labels, c_light_gray);
        }
        for (int index = start; index < count && y < end; ++index) {
            const auto* it = r.layers[index];
            std::vector<std::string> values =
                {string_format("%d%%", it->get_coverage(part)),
                 std::to_string(it->get_encumber(who, part))};
            if (wide) {
                for (int n : {it->bash_resist(), it->cut_resist(), it->bullet_resist()}) {
                    values.push_back(std::to_string(n));
                }
            }
            if (r.marked(it)) { mvwprintz(frame, point(area.x, y), c_yellow, "!"); }
            table(y++, it->label(1), values, c_white);
        }
        if (r.layers.empty()) {
            trim_and_print(frame, point(area.x, y), area.width, c_light_gray, _("Uncovered"));
        } else if (wide && y + 2 < end) {
            if (r.enc.layer_penalty) {
                table(y + 1, _("Layer penalty"),
                      {"", string_format("+%d", r.enc.layer_penalty), "", "", ""}, c_yellow);
            }
            table(y + 2, _("Combined"),
                  {"", std::to_string(r.enc.encumbrance), std::to_string(r.bash),
                   std::to_string(r.cut), std::to_string(r.bullet)},
                  c_white);
        }
    }

    auto configure() -> void {
        context = input_context("SORT_ARMOR");
        context.register_action(
            "QUIT",
            mode == preview::none ? to_translation("Back") : to_translation("Cancel preview"));
        context.register_action("HELP_KEYBINDINGS");
        context.register_action(
            "CONFIRM",
            mode != preview::none ? to_translation("Apply order")
            : protection()
                ? to_translation("Manage layers")
                : to_translation("Show actions"));
        if (mode == preview::move) {
            context.register_action("UP", to_translation("Move inward"));
            context.register_action("DOWN", to_translation("Move outward"));
        } else if (mode == preview::none) {
            context.register_action("UP", to_translation("Previous row"));
            context.register_action("DOWN", to_translation("Next row"));
        }
        context.register_action("TEXT_SCROLL_UP", to_translation("Scroll details up"));
        context.register_action("TEXT_SCROLL_DOWN", to_translation("Scroll details down"));
        if (mode != preview::none) { return; }
        for (const auto* action : {"PAGE_UP", "PAGE_DOWN", "NEXT_TAB", "PREV_TAB"}) {
            context.register_action(action);
        }
        context.register_action("HOME", to_translation("First row"));
        context.register_action("END", to_translation("Last row"));
        if (protection()) {
            context.register_action("LEFT", to_translation("Scroll toward inner layers"));
            context.register_action("RIGHT", to_translation("Scroll toward outer layers"));
            return;
        }
        for (const auto* action :
             {"EQUIP_ARMOR", "REMOVE_ARMOR", "MOVE_ARMOR", "SORT_ARMOR", "CHANGE_SIDE",
              "TOGGLE_CLOTH", "EXAMINE"}) {
            context.register_action(action);
        }
        if (who.is_avatar()) {
            context.register_action("MEND", to_translation("Repair & Modify"));
            context.register_action("WIELD");
            context.register_action("RELOAD", to_translation("Reload"));
            context.register_action("ACTIVATE", to_translation("Activate"));
            context.register_action("REASSIGN", to_translation("Assign hotkey"));
            context.register_action("LOOKUP_HOTKEY", to_translation("Focus by hotkey"));
            context.register_action("ANY_INPUT");
        }
    }

    auto hints(int width) const -> std::vector<std::string> {
        std::vector<action_hint> actions;
        if (mode != preview::none) {
            actions.push_back({"CONFIRM", to_translation("Apply")});
            actions.push_back({"QUIT", to_translation("Cancel")});
        } else {
            if (protection()) {
                actions.push_back({"CONFIRM", to_translation("Manage layers")});
            } else {
                if (selected() && selected()->section == group::worn) {
                    actions.push_back({"MOVE_ARMOR", to_translation("Move")});
                }
                if (order.size() > 1) { actions.push_back({"SORT_ARMOR", to_translation("Sort")}); }
                if (selected() && selected()->holder && who.is_avatar()) {
                    actions.push_back({"WIELD", to_translation("Draw")});
                }
                if (selected() && selected()->section == group::worn && target()->is_sided()) {
                    actions.push_back({"CHANGE_SIDE", to_translation("Side")});
                } else if (target() && who.is_avatar() && target()->is_transformable()) {
                    actions.push_back({"ACTIVATE", to_translation("Use")});
                }
                actions.push_back({"EQUIP_ARMOR", to_translation("Wear")});
                actions.push_back({"CONFIRM", to_translation("Actions")});
            }
        }
        const auto navigation =
            mode == preview::sort
                ? std::string{}
                : string_format(
                      _("[%s%s] %s   "), direction("UP", KEY_UP, "↑"),
                      direction("DOWN", KEY_DOWN, "↓"),
                      mode == preview::move ? _("Move")
                      : protection()        ? _("Region")
                                            : _("Browse"));
        auto result =
            format_action_hints(context, actions, std::max(1, width - utf8_width(navigation)));
        if (!result.empty()) { result.front() = navigation + result.front(); }
        std::vector<action_hint> secondary;
        if (mode == preview::none) {
            if (!protection() && who.is_avatar()) {
                secondary.push_back({"LOOKUP_HOTKEY", to_translation("Find")});
            }
            secondary.push_back({"HELP_KEYBINDINGS", to_translation("Help")});
            secondary.push_back(
                {"QUIT", filtered ? to_translation("Back to region") : to_translation("Back")});
        }
        const auto info_hint = string_format(
            _("%s / %s Scroll   "), context.get_desc("TEXT_SCROLL_UP", 1),
            context.get_desc("TEXT_SCROLL_DOWN", 1));
        auto extra =
            format_action_hints(context, secondary, std::max(1, width - utf8_width(info_hint)));
        if (extra.empty()) { extra.emplace_back(); }
        extra.front() = info_hint + extra.front();
        if (protection() && (width < 100 || TERMY < 30)) {
            const auto note = _("Armor assumes all layers hit.");
            if (utf8_width(result.front()) + utf8_width(note) + 1 <= width) {
                result.front() +=
                    std::string(width - utf8_width(result.front()) - utf8_width(note), ' ') + note;
            }
        }
        result.insert(result.end(), extra.begin(), extra.end());
        return result;
    }

    auto draw(ui_adaptor& ui) -> void {
        if (!layout) { return menu_style::draw_unavailable(frame); }
        frame.clear();
        draw_tabs(context, mode == preview::none);
        const int count = std::ranges::count_if(regions, [](const region& r) {
            return r.enc.layer_penalty > 0;
        });
        capacity(
            who,
            colorize(
                string_format(vgettext("%d layer conflict", "%d layer conflicts", count), count),
                count ? c_yellow : c_light_gray));
        if (protection()) {
            draw_protection(ui);
        } else {
            draw_equipment(ui);
        }
        menu_style::draw_heading(
            frame, layout->panes[1],
            protection() ? _("Region details")
            : mode != preview::none
                ? _("Preview")
                : _("Inspection"));
        draw_action_hints(frame, menu_style::origin(layout->footer), hints(layout->footer.width),
                          layout->footer.height);
        frame.present();
        draw_info();
    }

    auto actions() const -> std::vector<action_hint> {
        std::vector<action_hint> result;
        const auto* entry = selected();
        if (entry) {
            result.push_back({"EXAMINE", to_translation("Examine")});
            if (who.is_avatar()) {
                result.push_back(
                    {"WIELD",
                     entry->holder ? to_translation("Draw")
                     : entry->section == group::wielded
                         ? to_translation("Unwield")
                         : to_translation("Wield")});
                if (examine_item_menu::applicable(you, *target(), "MEND")) {
                    result.push_back({"MEND", to_translation("Repair & Modify")});
                }
                if (examine_item_menu::applicable(you, *target(), "RELOAD")) {
                    result.push_back({"RELOAD", to_translation("Reload")});
                }
                if (examine_item_menu::applicable(you, *target(), "ACTIVATE")) {
                    result.push_back({"ACTIVATE", to_translation("Activate")});
                }
                result.push_back({"REASSIGN", to_translation("Assign hotkey")});
            }
            if (entry->section == group::worn) {
                result.push_back({"MOVE_ARMOR", to_translation("Move layer")});
                result.push_back({"EQUIP_ARMOR_HERE", to_translation("Wear at this position")});
                result.push_back({"REMOVE_ARMOR", to_translation("Take off")});
                if (target()->is_sided()) {
                    result.push_back({"CHANGE_SIDE", to_translation("Change side")});
                }
                result.push_back(
                    {"TOGGLE_CLOTH",
                     target()->has_flag(hidden)
                         ? to_translation("Show on sprite")
                         : to_translation("Hide on sprite")});
            }
        }
        result.push_back({"EQUIP_ARMOR", to_translation("Wear from inventory")});
        if (order.size() > 1) {
            result.push_back({"SORT_ARMOR", to_translation("Sort all layers")});
        }
        return result;
    }

    auto choose(const std::vector<action_hint>& options) const -> std::string {
        uilist menu;
        menu.text = target() ? target()->tname() : _("Equipment");
        for (int i = 0; i < static_cast<int>(options.size()); ++i) {
            menu.addentry(i, true, 0, options[i].label.translated());
        }
        menu.query();
        return menu.ret < 0 ? std::string{} : options[menu.ret].action;
    }

    auto accessible() const -> bool {
        if (who.is_avatar()) { return true; }
        if (rl_dist(you.bub_pos(), who.bub_pos()) > 1) {
            popup(_("%s is too far to sort armor."), who.name);
            return false;
        }
        if (who.attitude_to(you) != Attitude::A_FRIENDLY) {
            popup(_("%s is not friendly!"), who.name);
            return false;
        }
        return true;
    }

    auto resume_layers() const -> void {
        you.assign_activity(ACT_ARMOR_LAYERS, 0);
        you.activity->auto_resume = true;
        you.activity->moves_left = INT_MAX;
        you.activity->values = {items.selected(), filtered};
        you.activity->str_values = {part.id().str()};
        if (target()) { you.activity->targets.emplace_back(*target()); }
    }

    auto restore() -> void {
        if (!who.is_avatar() || !you.has_activity(ACT_ARMOR_LAYERS)) {
            if (!bookmark.region.empty()) {
                part = bodypart_str_id(bookmark.region).id();
                filtered = bookmark.filtered;
                offset = bookmark.offset;
                region_offset = bookmark.region_offset;
            }
            refresh(bookmark.focus ? bookmark.focus.get() : nullptr);
            return;
        }
        const auto& activity = *you.activity;
        const int fallback = activity.get_value(0);
        filtered = activity.get_value(1) != 0;
        const auto saved = bodypart_str_id(activity.get_str_value(0, body_part_torso.str()));
        if (saved.is_valid()) { part = saved.id(); }
        const auto focus =
            activity.targets.empty() ? safe_reference<item>{} : activity.targets.front();
        you.cancel_activity();
        refresh(focus ? focus.get() : nullptr);
        if (!rows.empty() && (!focus || target() != focus.get())) {
            rebuild(rows[std::clamp(fallback, 0, items.rows() - 1)].target);
        }
    }

    auto perform(const std::string& action) -> bool {
        auto* it = target();
        auto focus = it ? safe_reference<item>(*it) : safe_reference<item>{};
        if (it && !who.has_item(*it)) {
            refresh(nullptr);
            return true;
        }
        if (action == "EQUIP_ARMOR" || action == "EQUIP_ARMOR_HERE") {
            if (auto* loc = game_menus::inv::wear(*who.as_player())) {
                loc->obtain(who);
                std::optional<location_vector<item>::iterator> position;
                if (action == "EQUIP_ARMOR_HERE" && focus && who.is_worn(*focus)) {
                    position = std::find(who.worn.begin(), who.worn.end(), focus.get());
                }
                auto garment = safe_reference<item>(*loc);
                if (who.as_player()->wear_possessed(*loc, true, position)) {
                    focus = garment;
                } else if (who.is_npc()) {
                    popup(_("Can't put this on!"));
                }
            }
        } else if (it && action == "REMOVE_ARMOR") {
            if (you.query_yn(_("Take off %s?"), it->tname())) {
                if (who.is_avatar()) { resume_layers(); }
                who.as_player()->takeoff(*it);
                if (who.is_avatar()) {
                    if (!you.has_activity(ACT_ARMOR_LAYERS)) { return false; }
                    you.cancel_activity();
                }
            }
        } else if (it && action == "CHANGE_SIDE") {
            if (you.query_yn(_("Swap side for %s?"), it->tname())) { who.change_side(it); }
        } else if (it && action == "TOGGLE_CLOTH") {
            if (it->has_flag(hidden)) {
                it->unset_flag(hidden);
            } else {
                it->set_flag(hidden);
            }
        } else if (it && who.is_avatar()) {
            auto* holder = selected()->holder;
            if (action == "WIELD" && holder) {
                if (who.is_worn(*holder)) {
                    if (const auto* actor = holster(*holder)) { actor->draw(you, *holder, *it); }
                }
            } else {
                examine_item_menu::dispatch(*it, action);
            }
        }
        if (who.activity) { return false; }
        refresh(focus ? focus.get() : nullptr);
        return true;
    }

    auto browse(ui_adaptor& ui) -> std::string {
        configure();
        ui.on_screen_resize([&](ui_adaptor& adaptor) {
            // The item summary aligns values to the current inspector width.
            details.reset();
            resize_frame(
                adaptor,
                std::max(
                    2,
                    static_cast<int>(
                        hints(menu_style::menu_text_width(std::min(TERMX, 2 * FULL_SCREEN_WIDTH)))
                            .size())));
        });
        ui.on_redraw([&](ui_adaptor& adaptor) { draw(adaptor); });
        ui.mark_resize();
        while (true) {
            ui.invalidate_ui();
            ui_manager::redraw();
            auto action = context.handle_input();
            if (action == "HELP_KEYBINDINGS") {
                ui.mark_resize();
                continue;
            }
            if (!layout) {
                if (action == "QUIT") { return action; }
                continue;
            }
            if (scroll_details(action)) { continue; }
            if (mode != preview::none) {
                handle_preview(action);
                if (mode == preview::none) {
                    configure();
                    ui.mark_resize();
                }
                continue;
            }
            if (action == "QUIT" || action == "NEXT_TAB" || action == "PREV_TAB"
                || (protection() && action == "CONFIRM")) {
                if (action == "QUIT" && !filtered && !protection()) { return action; }
                if (!switch_view(action)) { return action; }
                configure();
                ui.mark_resize();
                continue;
            }
            if (protection()) {
                if (action == "LEFT" || action == "RIGHT") {
                    layer_offset += action == "LEFT" ? -1 : 1;
                    continue;
                }
                if (parts.navigate(action, std::max(1, page - 5), {})) {
                    part = current().bp;
                    reset_info();
                }
                continue;
            }
            if (items.navigate(action, page, {})) {
                if (static_cast<int>(hints(layout->footer.width).size()) != layout->footer.height) {
                    ui.mark_resize();
                }
                reset_info();
                continue;
            }
            if (action == "LOOKUP_HOTKEY" || action == "ANY_INPUT") {
                const int key = inventory_browser::lookup_key(context, action);
                if (!key) { continue; }
                auto* found = who.manual_hotkey_owner(key);
                if (found
                    && (who.is_worn(*found) || who.is_wielding(*found)
                        || std::ranges::find(ready, found, &row::target) != ready.end())) {
                    if (std::ranges::find(rows, found, &row::target) == rows.end()) {
                        filtered = false;
                    }
                    rebuild(found);
                    ui.mark_resize();
                }
                continue;
            }
            const auto options = actions();
            if (action == "CONFIRM") { action = choose(options); }
            if (std::ranges::find(options, action, &action_hint::action) == options.end()) {
                continue;
            }
            if (action == "MOVE_ARMOR" || action == "SORT_ARMOR") {
                mode = action == "MOVE_ARMOR" ? preview::move : preview::sort;
                if (mode == preview::sort) {
                    std::ranges::stable_sort(order, {}, &item::get_layer);
                }
                preview_order();
                configure();
                ui.mark_resize();
            } else if (action == "EXAMINE") {
                examine(*target());
            } else {
                return action;
            }
        }
    }

public:
    equipment_browser(
        Character& wearer, tab_navigation& navigation, inventory_browser::equipment_position& saved)
        : tabbed_frame(navigation),
          who(wearer),
          bookmark(saved) {}
    auto run() -> bool {
        restore();
        while (accessible()) {
            if (who.is_avatar() && you.moves < 0) {
                resume_layers();
                return false;
            }
            ui_adaptor ui;
            const auto action = browse(ui);
            ui.reset();
            if (action == "NEXT_TAB" || action == "PREV_TAB") { return true; }
            if (action == "QUIT" || !accessible() || !perform(action)) { return false; }
        }
        return false;
    }
};
} // namespace

auto inventory_browser::show_equipment(
    Character& who, tab_navigation& tabs, equipment_position& position) -> bool {
    return equipment_browser(who, tabs, position).run();
}

void show_armor_layers_ui(Character& who) {
    if (who.is_avatar()) {
        inventory_browser::open(get_avatar(), inventory_browser::equipment_tab);
        return;
    }
    tab_navigation tabs(
        {{inventory_browser::equipment_tab, _("Equipment")},
         {inventory_browser::protection_tab, _("Protection")}});
    inventory_browser::equipment_position position;
    inventory_browser::show_equipment(who, tabs, position);
}
