#include "ui.h"

#include "cached_options.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "debug.h"
#include "ime.h"
#include "input.h"
#include "output.h"
#include "string_input_popup.h"
#include "string_utils.h"
#include "translations.h"
#include "ui/action_hints.h"
#include "ui/menu_style.h"
#include "ui/text_viewport.h"
#include "ui_manager.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <ranges>
#include <set>

#if defined(__ANDROID__)
#    include "options.h"

#    include <SDL3/SDL.h>
#endif

text_grid new_centered_win(int nlines, int ncols) {
    int height = std::min(nlines, TERMY);
    int width = std::min(ncols, TERMX);
    point pos((TERMX - width) / 2, (TERMY - height) / 2);
    return text_grid(pos, point(width, height));
}

/**
 * \defgroup UI "The UI Menu."
 * @{
 */

uilist::size_scalar& uilist::size_scalar::operator=(auto_assign) {
    fun = nullptr;
    return *this;
}

uilist::size_scalar& uilist::size_scalar::operator=(const int val) {
    fun = [val]() -> int { return val; };
    return *this;
}

uilist::size_scalar& uilist::size_scalar::operator=(const std::function<int()>& fun) {
    this->fun = fun;
    return *this;
}

uilist::pos_scalar& uilist::pos_scalar::operator=(auto_assign) {
    fun = nullptr;
    return *this;
}

uilist::pos_scalar& uilist::pos_scalar::operator=(const int val) {
    fun = [val](int) -> int { return val; };
    return *this;
}

uilist::pos_scalar& uilist::pos_scalar::operator=(const std::function<int(int)>& fun) {
    this->fun = fun;
    return *this;
}

uilist::uilist() { init(); }

uilist::uilist(const std::string& hotkeys_override) {
    init();
    if (!hotkeys_override.empty()) { hotkeys = hotkeys_override; }
}

uilist::uilist(const std::string& msg, const std::vector<uilist_entry>& opts) {
    init();
    text = msg;
    entries = opts;
    query();
}

uilist::uilist(const std::string& msg, const std::vector<std::string>& opts) {
    init();
    text = msg;
    for (const std::string& opt : opts) { entries.emplace_back(opt); }
    query();
}

uilist::uilist(const std::string& msg, std::initializer_list<const char* const> opts) {
    init();
    text = msg;
    for (const char* const opt : opts) { entries.emplace_back(opt); }
    query();
}

uilist::~uilist() {
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if (current_ui) { current_ui->reset(); }
}

void uilist::color_error(const bool report) {
    if (report) {
        _color_error = report_color_error::yes;
    } else {
        _color_error = report_color_error::no;
    }
}

/*
 * Enables oneshot construction -> running -> exit
 */
uilist::operator int() const { return ret; }

/**
 * Sane defaults on initialization
 */
void uilist::init() {
    if (test_mode) {
        debugmsg("uilist must not be used in test mode");
        return;
    }
    w_x_setup = pos_scalar::auto_assign{};
    w_y_setup = pos_scalar::auto_assign{};
    w_width_setup = size_scalar::auto_assign{};
    w_height_setup = size_scalar::auto_assign{};
    w_x = 0;
    w_y = 0;
    w_width = 0;
    w_height = 0;
    ret = UILIST_WAIT_INPUT;
    text.clear();                // header text, after (maybe) folding, populates:
    textformatted.clear();       // folded to textwidth
    textwidth = MENU_AUTOASSIGN; // if unset, folds according to w_width
    title.clear(); // Makes use of the top border, no folding, sets min width if w_width is auto
    keypress = 0;  // last keypress from (int)getch()
    window = text_grid(); // our window
    keymap.clear();       // keymap[int] == index, for entries[index]
    selected = 0;         // current highlight, for entries[index]
    entries.clear(); // uilist_entry(int returnval, bool enabled, int keycode, std::string text, ...
                     // TODO: submenu stuff)
    started = false; // set to true when width and key calculations are done, and window is
                     // generated.
    pad_left_setup = 0;
    pad_right_setup = 0;
    pad_left = 0;         // make a blank space to the left
    pad_right = 0;        // or right
    desc_enabled = false; // don't show option description by default
    desc_lines_hint = 6;  // default number of lines for description
    desc_lines = 6;
    desc_offset = 0;
    desc_selection = -1;
    desc_max_offset = 0;
    header_lines_visible = 0;
    footer_text.clear(); // takes precedence over per-entry descriptions.
    action_hints.clear();
    action_hint_available = {};
    action_hint_height = 0;
    border_color = BORDER_COLOR;
    text_color = menu_style::text();
    title_color = menu_style::text();
    hilight_color = menu_style::selected();
    hotkey_color = menu_style::hotkey();
    disabled_color = menu_style::disabled();
    allow_disabled = false;   // disallow selecting disabled options
    allow_anykey = false;     // do not return on unbound keys
    allow_cancel = true;      // allow canceling with "QUIT" action
    allow_additional = false; // do not return on unhandled additional actions
    hilight_disabled = false; // if false, hitting 'down' onto a disabled entry will advance
                              // downward to the first enabled entry
    vshift = 0;               // scrolling menu offset
    vmax = 0;                 // max entries area rows
    callback = nullptr;       // * uilist_callback
    filter.clear();           // filter string. If "", show everything
    fentries.clear(); // fentries is the actual display after filtering, and maps displayed entry
                      // number to actual entry number
    fselected = 0;    // selected = fentries[fselected]
    filtering = true; // enable list display filtering via '/' or '.'
    filtering_igncase = true; // ignore case when filtering
    max_column_len = 0;       // for calculating space for second column

    _color_error = report_color_error::yes;
    hotkeys = DEFAULT_HOTKEYS;
    input_category = "UILIST";
    additional_actions.clear();
    groups.clear();
    rendered_rows.clear();
}

namespace {
constexpr auto description_up = "SETTINGS_DESCRIPTION_UP";
constexpr auto description_down = "SETTINGS_DESCRIPTION_DOWN";
} // namespace

input_context uilist::create_main_input_context() const {
    input_context ctxt(input_category);
    ctxt.register_updown();
    ctxt.register_action("PAGE_UP", to_translation("Fast scroll up"));
    ctxt.register_action("PAGE_DOWN", to_translation("Fast scroll down"));
    ctxt.register_action("HOME", to_translation("Go to first entry"));
    ctxt.register_action("END", to_translation("Go to last entry"));
    ctxt.register_action("SCROLL_UP");
    ctxt.register_action("SCROLL_DOWN");
    if (allow_cancel) { ctxt.register_action("QUIT"); }
    ctxt.register_action("SELECT");
    ctxt.register_action("CONFIRM");
    ctxt.register_action("FILTER");
    ctxt.register_action("ANY_INPUT");
    ctxt.register_action("HELP_KEYBINDINGS");
    for (const auto& additional_action : additional_actions) {
        ctxt.register_action(additional_action.first, additional_action.second);
    }
    if (desc_enabled || !action_hints.empty()
        || header_lines_visible < static_cast<int>(textformatted.size())) {
        for (const auto* action : {description_up, description_down}) {
            const auto& bindings = inp_mngr.get_input_for_action(action, input_category);
            if (!bindings.empty() && std::ranges::none_of(bindings, [&](const input_event& event) {
                    const auto existing = ctxt.input_to_action(event);
                    return (existing != "ERROR" && existing != "ANY_INPUT")
                        || (event.type == input_event_t::keyboard
                            && keymap.contains(event.get_first_input()));
                })) {
                ctxt.register_action(action);
            }
        }
    }
    return ctxt;
}

input_context uilist::create_filter_input_context() const {
    input_context ctxt(input_category);
    // string input popup actions
    ctxt.register_action("TEXT.LEFT");
    ctxt.register_action("TEXT.RIGHT");
    ctxt.register_action("TEXT.QUIT");
    ctxt.register_action("TEXT.CONFIRM");
    ctxt.register_action("TEXT.CLEAR");
    ctxt.register_action("TEXT.BACKSPACE");
    ctxt.register_action("TEXT.HOME");
    ctxt.register_action("TEXT.END");
    ctxt.register_action("TEXT.DELETE");
#if defined(TILES)
    ctxt.register_action("TEXT.PASTE");
#endif
    ctxt.register_action("TEXT.INPUT_FROM_FILE");
    ctxt.register_action("HELP_KEYBINDINGS");
    ctxt.register_action("ANY_INPUT");
    // uilist actions
    ctxt.register_updown();
    ctxt.register_action("SCROLL_UP");
    ctxt.register_action("SCROLL_DOWN");
    return ctxt;
}

void uilist::set_action_hints(
    std::vector<action_hint> hints, std::function<bool(const std::string&)> available) {
    action_hints = std::move(hints);
    action_hint_available = std::move(available);
    if (const auto current_ui = ui.lock()) { current_ui->mark_resize(); }
}

auto uilist::action_hint_lines(bool reserve_space, bool scrolling) const
    -> std::vector<std::string> {
    if (!reserve_space && filter_popup) { return {}; }
    const auto context = create_main_input_context();
    const auto registered = context.get_registered_actions_copy();
    auto hints = std::vector<action_hint>{};
    auto ordered = action_hints;
    std::stable_partition(ordered.begin(), ordered.end(), [](const action_hint& hint) {
        return hint.action == "CONFIRM" || hint.action == "QUIT";
    });
    if (scrolling) {
        auto pos = std::ranges::find_if(ordered, [](const action_hint& hint) {
            return hint.action != "CONFIRM" && hint.action != "QUIT";
        });
        const std::array scroll_hints =
            {action_hint{description_up, to_translation("Text up")},
             action_hint{description_down, to_translation("Text down")}};
        ordered.insert(pos, scroll_hints.begin(), scroll_hints.end());
    }
    for (const auto& hint : ordered) {
        if (!std::ranges::contains(registered, hint.action)
            || (hint.action == "FILTER" && !filtering)) {
            continue;
        }
        if (!std::ranges::any_of(
                inp_mngr.get_input_for_action(hint.action, input_category),
                [](const auto& event) { return event.type == input_event_t::keyboard; })) {
            continue;
        }
        if (!reserve_space) {
            if (hint.action == "CONFIRM"
                && (selected < 0 || static_cast<std::size_t>(selected) >= entries.size()
                    || !(entries[selected].enabled || allow_disabled))) {
                continue;
            }
            if (action_hint_available && !action_hint_available(hint.action)) { continue; }
        }
        hints.push_back(hint);
    }
    return format_action_hints(context, hints, w_width - 4);
}

void uilist::filterlist() {
    bool filtering = (this->filtering && !filter.empty());


    // TODO: && is_all_lc( filter )
    bool ignore_case = filtering_igncase;
    fentries.clear();
    fselected = -1;

    int f = 0;
    int num_entries = entries.size();
    // check if string begin by " and finish by ". If that's the case, we only return a result if it
    // matches it exactly
    bool exact_match_only = !filter.empty() && filter.front() == '\"' && filter.back() == '\"';
    if (exact_match_only) {
        filter.erase(std::remove(filter.begin(), filter.end(), '\"'), filter.end());
    }

    for (int i = 0; i < num_entries; i++) {
        if (filtering) {
            if (exact_match_only) {
                if (!(entries[i].txt == filter)) { continue; }
            } else if (ignore_case) {
                if (!lcmatch(entries[i].txt, filter)) { continue; }
            } else if (entries[i].txt.find(filter) == std::string::npos) {
                continue;
            }
        }
        fentries.push_back(i);
        if (i == selected && (hilight_disabled || allow_disabled || entries[i].enabled)) {
            fselected = f;
        } else if (i > selected && fselected == -1
                   && (hilight_disabled || allow_disabled || entries[i].enabled)) {
            // Past the previously selected entry, which has been filtered out,
            // choose another nearby entry instead.
            fselected = f;
        }
        f++;
    }
    if (!groups.empty()) {
        const std::vector<int> matches = std::move(fentries);
        fentries.clear();
        for (const auto& group : groups) {
            for (const int index : group.entries) {
                if (std::ranges::binary_search(matches, index)) { fentries.push_back(index); }
            }
        }
        const auto retained = std::ranges::find_if(fentries, [&](int index) {
            return index == selected
                && (hilight_disabled || allow_disabled || entries[index].enabled);
        });
        fselected = retained == fentries.end() ? -1 : retained - fentries.begin();
    }
    if (fselected == -1) {
        const auto first = std::ranges::find_if(fentries, [&](int entry) {
            return hilight_disabled || allow_disabled || entries[entry].enabled;
        });
        vshift = 0;
        fselected = first == fentries.end() ? -1 : std::distance(fentries.begin(), first);
        selected = fselected < 0 ? -1 : *first;
    } else if (fselected < static_cast<int>(fentries.size())) {
        selected = fentries[fselected];
    } else {
        fselected = selected = -1;
    }
    // scroll to top of screen if all remaining entries fit the screen.
    if (static_cast<int>(fentries.size()) <= vmax) { vshift = 0; }
    if (callback != nullptr) { callback->select(this); }
}

void uilist::filterpredicate(const std::function<bool(int)>& predicate) {
    fentries.clear();
    fselected = -1;

    int num_entries = entries.size();
    for (int i = 0; i < num_entries; i++) {
        if (predicate(i)) { fentries.push_back(i); }
    }
    if (!fentries.empty()) {
        selected = fentries[0];
        fselected = 0;
        vshift = 0;
    }
}

void uilist::clear_filter() {
    filter.clear();
    filterlist();
}

void uilist::set_filter(const std::string& fstr) {
    filter = fstr;
    filterlist();
}

void uilist::set_groups(std::vector<group> value) {
    groups = std::move(value);
    if (started) {
        filterlist();
        if (const auto adaptor = ui.lock()) { adaptor->mark_resize(); }
    }
}

void uilist::rebuild_rendered_rows() {
    rendered_rows.clear();
    if (groups.empty()) {
        for (int index : fentries) { rendered_rows.emplace_back(index, nullptr); }
        return;
    }
    const std::set<int> matches(fentries.begin(), fentries.end());
    for (const auto& group : groups) {
        bool heading = !group.label.empty();
        for (const int index : group.entries) {
            if (!matches.contains(index)) { continue; }
            if (heading) {
                rendered_rows.emplace_back(-1, &group.label);
                heading = false;
            }
            rendered_rows.emplace_back(index, nullptr);
        }
    }
}

void uilist::inputfilter() {
    input_context ctxt = create_filter_input_context();
    filter_popup = std::make_unique<string_input_popup>();
    filter_popup->context(ctxt).text(filter).max_length(256).window(
        window, point(4, w_height - 1), w_width - 4);
    ime_sentry sentry;
    do {
        ui_manager::redraw();
        filter = filter_popup->query_string(false);
        if (!filter_popup->canceled()) {
            const std::string action = ctxt.input_to_action(ctxt.get_raw_input());
            if (filter_popup->handled() || !scrollby(scroll_amount_from_action(action))) {
                filterlist();
            }
        }
    } while (!filter_popup->confirmed() && !filter_popup->canceled());

    if (filter_popup->canceled()) { filterlist(); }

    filter_popup.reset();
}

bool uilist::set_selected(int sel) {
    if (sel < 0 || sel >= static_cast<int>(entries.size())) {
        // Shortcut
        return false;
    }

    for (size_t i = 0; i < fentries.size(); i++) {
        if (fentries[i] == sel) {
            selected = sel;
            fselected = static_cast<int>(i);
            return true;
        }
    }

    return false;
}

auto uilist::set_entry_hotkey(const std::size_t entry_index, const int hotkey) -> bool {
    if (entry_index >= entries.size() || !std::in_range<int>(entry_index)) { return false; }

    const auto entry = static_cast<int>(entry_index);
    const auto existing = keymap.find(hotkey);
    if (hotkey > 0 && existing != keymap.end() && existing->second != entry) { return false; }

    const auto has_entry = [entry](const auto& mapping) { return mapping.second == entry; };
    std::erase_if(keymap, has_entry);
    entries[entry_index].hotkey = hotkey;
    if (hotkey > 0 && entries[entry_index].enabled) { keymap[hotkey] = entry; }
    return true;
}

/**
 * Find the minimum width between max( min_width, 1 ) and
 * max( max_width, min_width, 1 ) to fold the string to no more than max_lines,
 * or no more than the minimum number of lines possible, assuming that
 * foldstring( width ).size() decreases monotonously with width.
 **/
static int find_minimum_fold_width(
    const std::string& str, int max_lines, int min_width, int max_width) {
    if (str.empty()) { return std::max(min_width, 1); }
    min_width = std::max(min_width, 1);
    // max_width could be further limited by the string width, but utf8_width is
    // not handling linebreaks properly.

    if (min_width < max_width) {
        // If with max_width the string still folds to more than max_lines, find the
        // minimum width that folds the string to such number of lines instead.
        max_lines = std::max<int>(max_lines, foldstring(str, max_width).size());
        while (min_width < max_width) {
            int width = (min_width + max_width) / 2;
            // width may equal min_width, but will always be less than max_width.
            int lines = foldstring(str, width).size();
            // If the current width folds the string to no more than max_lines
            if (lines <= max_lines) {
                // The minimum width is between min_width and width.
                max_width = width;
            } else {
                // The minimum width is between width + 1 and max_width.
                min_width = width + 1;
            }
            // The new interval will always be smaller than the previous one,
            // so the loop is guaranteed to end.
        }
    }
    return min_width;
}

/**
 * Calculate sizes, populate arrays, initialize window
 */
void uilist::setup() {
    bool w_auto = !w_width_setup.fun;

    textformatted.clear();
    keymap.clear();
    if (w_auto) {
        w_width = action_hints.empty() ? 4 : 44;
        if (!title.empty()) {
            w_width = std::max(w_width, utf8_width(remove_color_tags(title)) + 5);
        }
    } else {
        w_width = w_width_setup.fun();
    }
    const int max_desc_width = w_auto ? TERMX - 4 : w_width - 4;

    bool h_auto = !w_height_setup.fun;
    if (h_auto) {
        w_height = 4;
    } else {
        w_height = w_height_setup.fun();
    }

    max_column_len = 0;
    desc_lines = desc_lines_hint;
    std::vector<int> autoassign;
    pad_left = pad_left_setup.fun ? pad_left_setup.fun() : 0;
    pad_right = pad_right_setup.fun ? pad_right_setup.fun() : 0;
    int pad = pad_left + pad_right + 2;
    int descwidth_final = 0; // for description width guard
    for (size_t i = 0; i < entries.size(); i++) {
        int txtwidth = utf8_width(remove_color_tags(entries[i].txt));
        int ctxtwidth = utf8_width(remove_color_tags(entries[i].ctxt));
        if (ctxtwidth > max_column_len) { max_column_len = ctxtwidth; }
        int clen = (ctxtwidth > 0) ? ctxtwidth + 2 : 0;
        if (entries[i].enabled) {
            if (entries[i].hotkey > 0) {
                keymap[entries[i].hotkey] = i;
            } else if (entries[i].hotkey == -1 && i < 100) {
                autoassign.push_back(i);
            }
            if (entries[i].retval == -1) { entries[i].retval = i; }
            if (w_auto && w_width < txtwidth + pad + 4 + clen) {
                w_width = txtwidth + pad + 4 + clen;
            }
        } else {
            if (w_auto && w_width < txtwidth + pad + 4 + clen) {
                // TODO: or +5 if header
                w_width = txtwidth + pad + 4 + clen;
            }
        }
        if (desc_enabled) {
            const int min_desc_width =
                std::min(max_desc_width, std::max(w_width, descwidth_final) - 4);
            int descwidth = find_minimum_fold_width(
                footer_text.empty() ? entries[i].desc : footer_text, desc_lines, min_desc_width,
                max_desc_width);
            descwidth += 4; // 2x border + 2x ' ' pad
            if (descwidth_final < descwidth) { descwidth_final = descwidth; }
        }
        if (entries[i].text_color == c_red_red) { entries[i].text_color = text_color; }
    }
    size_t next_free_hotkey = 0;
    for (auto it = autoassign.begin(); it != autoassign.end() && next_free_hotkey < hotkeys.size();
         ++it) {
        while (next_free_hotkey < hotkeys.size()) {
            const int setkey = hotkeys[next_free_hotkey];
            next_free_hotkey++;
            if (!keymap.contains(setkey)) {
                entries[*it].hotkey = setkey;
                keymap[setkey] = *it;
                break;
            }
        }
    }

    if (desc_enabled) {
        if (descwidth_final > TERMX) {
            desc_enabled = false; // give up
        } else if (descwidth_final > w_width) {
            w_width = descwidth_final;
        }
    }

    if (!text.empty()) {
        int twidth = utf8_width(remove_color_tags(text));
        bool formattxt = true;
        int realtextwidth = 0;
        if (textwidth == -1) {
            if (!w_auto) {
                realtextwidth = w_width - 4;
            } else {
                realtextwidth = twidth;
                if (twidth + 4 > w_width) {
                    if (realtextwidth + 4 > TERMX) { realtextwidth = TERMX - 4; }
                    textformatted = foldstring(text, realtextwidth);
                    formattxt = false;
                    realtextwidth = 10;
                    for (auto& l : textformatted) {
                        const int w = utf8_width(remove_color_tags(l));
                        if (w > realtextwidth) { realtextwidth = w; }
                    }
                    if (realtextwidth + 4 > w_width) { w_width = realtextwidth + 4; }
                }
            }
        } else if (textwidth != -1) {
            realtextwidth = textwidth;
            if (realtextwidth + 4 > w_width) { w_width = realtextwidth + 4; }
        }
        if (formattxt) { textformatted = foldstring(text, realtextwidth); }
    }

    if (w_auto && w_width > TERMX) { w_width = TERMX; }

    desc_lines = 0;
    if (desc_enabled) {
        const auto measure = [&](const std::string& desc) {
            if (!desc.empty()) {
                desc_lines = std::max<int>(desc_lines, foldstring(desc, w_width - 4).size());
            }
        };
        if (footer_text.empty()) {
            for (const uilist_entry& ent : entries) { measure(ent.desc); }
        } else {
            measure(footer_text);
        }
    }

    const auto region_height = [](int lines) { return lines > 0 ? lines + 1 : 0; };
    const auto header_lines = static_cast<int>(textformatted.size());
    const auto frame_lines = 2;
    const auto entry_count = static_cast<int>(entries.size() + groups.size());
    const auto desc_limit = std::max(1, std::min(desc_lines_hint, TERMY / 4));
    header_lines_visible = std::min(header_lines, std::max(1, TERMY / 6));
    const auto hint_limit = std::max(2, TERMY / 5);
    action_hint_height = static_cast<int>(action_hint_lines(true, false).size());
    const auto natural_height =
        entry_count + frame_lines + region_height(header_lines) + region_height(desc_lines)
        + region_height(action_hint_height);
    if (desc_lines > desc_limit || header_lines > header_lines_visible
        || action_hint_height > hint_limit
        || (natural_height > (h_auto ? TERMY : w_height) && (desc_lines > 0 || header_lines > 0))) {
        action_hint_height = static_cast<int>(action_hint_lines(true, true).size());
    }
    if (header_lines > header_lines_visible || action_hint_height > hint_limit) {
        desc_lines +=
            std::max(0, header_lines - header_lines_visible)
            + std::max(0, action_hint_height - hint_limit);
    }
    desc_lines = std::min(desc_lines, desc_limit);
    action_hint_height = std::min(action_hint_height, hint_limit);
    if (h_auto) {
        w_height = entry_count + frame_lines + region_height(header_lines_visible)
                 + region_height(desc_lines) + region_height(action_hint_height);
    }
    w_height = std::clamp(w_height, frame_lines + 1, TERMY);
    const auto minimum_entries = std::min(std::max(1, entry_count), std::max(1, w_height / 4));
    auto spare = std::max(0, w_height - frame_lines - minimum_entries);
    action_hint_height = std::min(action_hint_height, std::max(0, spare - 1));
    spare -= region_height(action_hint_height);
    if (header_lines > std::max(0, spare - 1)) { desc_lines = std::max(1, desc_lines); }
    const auto desc_reserve = desc_lines > 0 && spare >= 2 ? 2 : 0;
    header_lines_visible = std::min(header_lines_visible, std::max(0, spare - desc_reserve - 1));
    spare -= region_height(header_lines_visible);
    desc_lines = std::min(desc_lines, std::max(0, spare - 1));
    vmax = std::min(
        entry_count,
        std::max(1, w_height - frame_lines - region_height(action_hint_height)
                        - region_height(header_lines_visible) - region_height(desc_lines)));

    if (!w_x_setup.fun) {
        w_x = ((TERMX - w_width) / 2);
    } else {
        w_x = w_x_setup.fun(w_width);
    }
    if (!w_y_setup.fun) {
        w_y = ((TERMY - w_height) / 2);
    } else {
        w_y = w_y_setup.fun(w_height);
    }

    window = text_grid(point(w_x, w_y), point(w_width, w_height));
    if (!window) { abort(); }

    if (!started) { filterlist(); }

    started = true;
}

void uilist::reposition(ui_adaptor& ui) {
    setup();
    if (filter_popup) { filter_popup->window(window, point(4, w_height - 1), w_width - 4); }
    ui.position_from_window(window);
}

void uilist::apply_scrollbar(int rendered_count) {
    if (vmax < 3 || rendered_count <= vmax) { return; }
    int sbside = (pad_left <= 0 ? 0 : w_width - 1);
    int estart = header_lines_visible;
    if (estart > 0) {
        estart += 2;
    } else {
        estart = 1;
    }

    scrollbar()
        .offset_x(sbside)
        .offset_y(estart)
        .content_size(rendered_count)
        .viewport_pos(vshift)
        .viewport_size(vmax)
        .border_color(border_color)
        .scroll_to_last(false)
        .apply(window);
}

/**
 * Generate and refresh output
 */
void uilist::show(ui_adaptor& ui) {
    if (!started) { setup(); }

    window.clear();
    menu_style::
        draw_frame(window, title, border_color, title_color, _color_error, pad_left, pad_right);

    const int text_lines = header_lines_visible;
    int estart = 1;
    if (text_lines > 0) {
        for (int i = 0; i < text_lines; i++) {
            trim_and_print(window, point(2, 1 + i), window.width() - 4, text_color, _color_error,
                           "%s", textformatted[i]);
        }

        menu_style::draw_divider(window, text_lines + 1, border_color);
        estart += text_lines + 1; // +1 for the horizontal line.
    }

    rebuild_rendered_rows();
    const int rendered_count = rendered_rows.size();
    const auto focused = std::ranges::find_if(rendered_rows, [&](const auto& row) {
        return !row.second && row.first == selected;
    });
    calcStartPos(vshift, focused == rendered_rows.end() ? 0 : focused - rendered_rows.begin(), vmax,
                 rendered_count);

    const int pad_size = std::max(0, w_width - 2 - pad_left - pad_right);
    const std::string padspaces = std::string(pad_size, ' ');

    for (uilist_entry& entry : entries) { entry.drawn_rect = std::nullopt; }

    for (int fei = vshift, si = 0; si < vmax; fei++, si++) {
        if (fei < rendered_count) {
            const auto& [ei, heading] = rendered_rows[fei];
            if (heading) {
                menu_style::draw_section(
                    window, point(pad_left + 2, estart + si), pad_size - 2, *heading, _color_error);
                continue;
            }
            nc_color co;
            nc_color hk_co;
            if (ei == selected) {
                if (!entries[ei].enabled && !allow_disabled) {
                    co = hilite(disabled_color);
                } else if (entries[ei].override_hilite_color) {
                    co = entries[ei].hilite_color;
                } else {
                    co = hilight_color;
                }
                hk_co = co;
            } else {
                if (entries[ei].enabled || entries[ei].force_color) {
                    co = entries[ei].text_color;
                } else {
                    co = disabled_color;
                }
                hk_co = entries[ei].enabled ? hotkey_color : co;
            }

            if (ei == selected && co == menu_style::selected() && pad_size > 1) {
                menu_style::draw_selection(window, point(pad_left + 2, estart + si), pad_size - 1);
            } else {
                mvwprintz(window, point(pad_left + 1, estart + si), co, padspaces);
            }
            if (entries[ei].hotkey >= 33 && entries[ei].hotkey < 126) {
                mvwprintz(window, point(pad_left + 2, estart + si), hk_co, "%c", entries[ei].hotkey);
            }
            if (pad_size > 3) {
                // pad_size indicates the maximal width of the entry, it is used above to
                // activate the highlighting, it is used to override previous text there, but in
                // both cases printing starts at pad_left+1, here it starts at pad_left+4, so 3
                // cells less to be used.
                const auto entry = utf8_wrapper(
                    ei == selected ? remove_color_tags(entries[ei].txt) : entries[ei].txt);
                const int indent = groups.empty() ? 0 : 2;
                const auto available = std::max(0, pad_size - 4 - indent);
                const auto column_width = std::min(max_column_len, std::max(0, available / 2 - 1));
                const auto primary_width = available - (column_width > 0 ? column_width + 1 : 0);
                trim_and_print(window, point(pad_left + 4 + indent, estart + si), primary_width, co,
                               _color_error, "%s", entry.c_str());

                if (column_width > 0 && !entries[ei].ctxt.empty()) {
                    const auto centry = utf8_wrapper(
                        ei == selected ? remove_color_tags(entries[ei].ctxt) : entries[ei].ctxt);
                    trim_and_print(
                        window, point(w_width - pad_right - column_width - 2, estart + si),
                        column_width, co, _color_error, "%s", centry.str());
                }
            }
            mvwzstr menu_entry_extra_text = entries[ei].extratxt;
            if (!menu_entry_extra_text.txt.empty()) {
                mvwprintz(window, point(pad_left + 1 + menu_entry_extra_text.left, estart + si),
                          menu_entry_extra_text.color, menu_entry_extra_text.txt);
            }
            if (menu_entry_extra_text.sym != 0) {
                mvwputch(window, point(pad_left + 1 + menu_entry_extra_text.left, estart + si),
                         menu_entry_extra_text.color, menu_entry_extra_text.sym);
            }
        } else {
            mvwprintz(window, point(pad_left + 1, estart + si), c_light_gray, padspaces);
        }
    }

    const auto y = w_height - 1 - (action_hint_height > 0 ? action_hint_height + 1 : 0);
    if (desc_selection != selected) {
        desc_selection = selected;
        desc_offset = 0;
    }
    desc_max_offset = 0;
    auto hints = action_hint_lines(false, false);
    if (desc_lines > 0) {
        const auto first_line = y - desc_lines;
        menu_style::draw_divider(window, first_line - 1, border_color);
        std::vector<std::string> lines;
        if (desc_enabled) {
            const auto& desc =
                footer_text.empty() && static_cast<size_t>(selected) < entries.size()
                    ? entries[selected].desc
                    : footer_text;
            if (!desc.empty()) { lines = foldstring(desc, w_width - 4); }
        }
        lines
            .insert(lines.end(), textformatted.begin() + header_lines_visible, textformatted.end());
        const int supplemental_hints =
            std::max(0, static_cast<int>(hints.size()) - action_hint_height);
        if (static_cast<int>(lines.size()) + supplemental_hints > desc_lines) {
            hints = action_hint_lines(false, true);
        }
        if (static_cast<int>(hints.size()) > action_hint_height) {
            lines.insert(lines.end(), hints.begin() + action_hint_height, hints.end());
        }
        desc_max_offset = text_viewport::max_offset(lines.size(), desc_lines);
        desc_offset = std::clamp(desc_offset, 0, desc_max_offset);
        const auto description_color =
            text_color == menu_style::text() ? menu_style::description() : text_color;
        text_viewport::
            draw(window, point(2, first_line), w_width - 4, desc_lines, lines, desc_offset,
                 description_color, _color_error);
    }
    if (action_hint_height > 0) {
        menu_style::draw_divider(window, y, border_color);
        draw_action_hints(window, point(2, y + 1), hints, action_hint_height);
    }

    std::optional<point> cursor_pos;
    if (filter_popup) {
        mvwprintz(window, point(2, w_height - 1), border_color, "< ");
        mvwprintz(window, point(w_width - 3, w_height - 1), border_color, " >");
        filter_popup->query(/*loop=*/false, /*draw_only=*/true);
        // Record cursor immediately after filter_popup drawing
        ui.record_term_cursor();
    } else {
        if (!filter.empty()) {
            mvwprintz(window, point(2, w_height - 1), border_color, "< %s >", filter);
            mvwprintz(window, point(4, w_height - 1), text_color, filter);
        }
    }
    if (!groups.empty() && rendered_count == 0) {
        trim_and_print(window, point(pad_left + 2, estart), pad_size - 2, c_light_gray,
                       _color_error, "%s", _("No entries match."));
    }
    apply_scrollbar(rendered_count);

    window.present();
    if (callback != nullptr) { callback->refresh(this); }

    if (cursor_pos) {
        window.set_cursor(cursor_pos.value());
        window.present();
    }
}

int uilist::scroll_amount_from_action(const std::string& action) {
    if (!groups.empty() && (action == "PAGE_UP" || action == "PAGE_DOWN") && !fentries.empty()) {
        rebuild_rendered_rows();
        const auto current =
            std::ranges::find(rendered_rows, selected, &std::pair<int, const std::string*>::first);
        const int direction = action == "PAGE_UP" ? -1 : 1;
        const int last = static_cast<int>(rendered_rows.size()) - 1;
        int row = std::clamp(
            static_cast<int>(current - rendered_rows.begin()) + direction * std::max(1, vmax - 1),
            0, last);
        while (row > 0 && rendered_rows[row].second && direction < 0) { --row; }
        while (rendered_rows[row].second) { ++row; }
        const auto entry = std::ranges::find(fentries, rendered_rows[row].first);
        return static_cast<int>(entry - fentries.begin()) - fselected;
    }
    if (action == "UP") {
        return -1;
    } else if (action == "PAGE_UP") {
        return -std::max(1, vmax - 1);
    } else if (action == "SCROLL_UP") {
        return -3;
    } else if (action == "DOWN") {
        return 1;
    } else if (action == "PAGE_DOWN") {
        return std::max(1, vmax - 1);
    } else if (action == "SCROLL_DOWN") {
        return +3;
    } else {
        return 0;
    }
}

/**
 * check for valid scrolling keypress and handle. return false if invalid keypress
 */
bool uilist::scrollby(const int scrollby) {
    if (scrollby == 0) { return false; }
    if (fentries.empty()) {
        fselected = -1;
        selected = -1;
        vshift = 0;
        return true;
    }

    bool looparound = (scrollby == -1 || scrollby == 1);
    bool backwards = (scrollby < 0);

    fselected += scrollby;
    if (!looparound) {
        if (backwards && fselected < 0) {
            fselected = 0;
        } else if (fselected >= static_cast<int>(fentries.size())) {
            fselected = fentries.size() - 1;
        }
    }

    if (backwards) {
        if (fselected < 0) { fselected = fentries.size() - 1; }
        for (size_t i = 0; i < fentries.size(); ++i) {
            if (hilight_disabled || allow_disabled || entries[fentries[fselected]].enabled) {
                break;
            }
            --fselected;
            if (fselected < 0) { fselected = fentries.size() - 1; }
        }
    } else {
        if (fselected >= static_cast<int>(fentries.size())) { fselected = 0; }
        for (size_t i = 0; i < fentries.size(); ++i) {
            if (hilight_disabled || allow_disabled || entries[fentries[fselected]].enabled) {
                break;
            }
            ++fselected;
            if (fselected >= static_cast<int>(fentries.size())) { fselected = 0; }
        }
    }
    if (static_cast<size_t>(fselected) < fentries.size()) {
        selected = fentries[fselected];
        if (!hilight_disabled && !allow_disabled && !entries[selected].enabled) {
            fselected = selected = -1;
        }
        if (callback != nullptr) { callback->select(this); }
    }
    return true;
}

shared_ptr_fast<ui_adaptor> uilist::create_or_get_ui_adaptor() {
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if (!current_ui) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_redraw([this](ui_adaptor& ui) { show(ui); });
        current_ui->on_screen_resize([this](ui_adaptor& ui) { reposition(ui); });
        current_ui->mark_resize();
    }
    return current_ui;
}

/**
 * Handle input and update display
 *
 */
void uilist::query(bool loop, int timeout) {
    if (test_mode) {
        debugmsg("Tried to open UI in test mode");
        ret = UILIST_ERROR;
        return;
    }
    keypress = 0;
    if (entries.empty()) {
        ret = UILIST_ERROR;
        return;
    }
    ret = UILIST_WAIT_INPUT;

    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();

    ui_manager::redraw();

    input_context ctxt = create_main_input_context();
#if defined(__ANDROID__)
    for (const auto& entry : entries) {
        if (entry.hotkey > 0 && entry.enabled) {
            ctxt.register_manual_key(entry.hotkey, entry.txt);
        }
    }
#endif

    do {
        ret_act = ctxt.handle_input(timeout);
        const auto event = ctxt.get_raw_input();
        keypress = event.get_first_input();
        const auto iter = keymap.find(keypress);

        if (scrollby(scroll_amount_from_action(ret_act))) {
            /* nothing */
        } else if (ret_act == "HOME" || ret_act == "END") {
            const auto select_edge = [&](auto&& list) {
                const auto edge = std::ranges::find_if(list, [&](int entry) {
                    return hilight_disabled || allow_disabled || entries[entry].enabled;
                });
                if (edge != list.end() && set_selected(*edge) && callback != nullptr) {
                    callback->select(this);
                }
            };
            if (ret_act == "HOME") {
                select_edge(fentries);
            } else {
                select_edge(fentries | std::views::reverse);
            }
        } else if (filtering && ret_act == "FILTER") {
            inputfilter();
        } else if (ret_act == "ANY_INPUT" && iter != keymap.end()) {
            // only handle "ANY_INPUT" since "HELP_KEYBINDINGS" is already
            // handled by the input context and the caller might want to handle
            // its custom actions
            const auto it = std::find(fentries.begin(), fentries.end(), iter->second);
            if (it != fentries.end()) {
                const bool enabled = entries[*it].enabled;
                if (enabled || allow_disabled || hilight_disabled) {
                    // Change the selection to display correctly when this function
                    // is called again.
                    fselected = std::distance(fentries.begin(), it);
                    selected = *it;
                    if (enabled || allow_disabled) { ret = entries[selected].retval; }
                    if (callback != nullptr) { callback->select(this); }
                }
            }
        } else if (ret_act == description_up || ret_act == description_down) {
            desc_offset =
                std::clamp(desc_offset + (ret_act == description_up ? -1 : 1), 0, desc_max_offset);
        } else if (!fentries.empty() && ret_act == "CONFIRM") {
            if (static_cast<size_t>(selected) < entries.size()
                && (entries[selected].enabled || allow_disabled)) {
                ret = entries[selected].retval;
            }
        } else if (allow_cancel && ret_act == "QUIT") {
            ret = UILIST_CANCEL;
        } else if (ret_act == "TIMEOUT") {
            ret = UILIST_TIMEOUT;
        } else {
            // including HELP_KEYBINDINGS, in case the caller wants to refresh their contents
            bool unhandled = callback == nullptr || !callback->key(ctxt, event, selected, this);
            if (unhandled && allow_anykey) {
                ret = UILIST_UNBOUND;
            } else if (unhandled && allow_additional) {
                for (const auto& it : additional_actions) {
                    if (it.first == ret_act) {
                        ret = UILIST_ADDITIONAL;
                        break;
                    }
                }
            }
        }

        if (ret_act == "HELP_KEYBINDINGS" && !action_hints.empty()) { ui->mark_resize(); }
        ui_manager::redraw();
    } while (loop && ret == UILIST_WAIT_INPUT);
}

///@}
/**
 * cleanup
 */
void uilist::reset() {
    window = text_grid();
    init();
}

void uilist::addentry(const std::string& str) { entries.emplace_back(str); }

void uilist::addentry(int r, bool e, int k, const std::string& str) {
    entries.emplace_back(r, e, k, str);
}

void uilist::addentry_desc(const std::string& str, const std::string& desc) {
    entries.emplace_back(str, desc);
}

void uilist::addentry_desc(int r, bool e, int k, const std::string& str, const std::string& desc) {
    entries.emplace_back(r, e, k, str, desc);
}

void uilist::addentry_col(
    int r, bool e, int k, const std::string& str, const std::string& column,
    const std::string& desc) {
    entries.emplace_back(r, e, k, str, desc, column);
}

void uilist::settext(const std::string& str) { text = str; }
